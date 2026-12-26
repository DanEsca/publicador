#include "subida/http.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>

#include "subida/error.hpp"

namespace subida {
namespace {

// curl_global_init/cleanup una sola vez en todo el programa.
struct CurlLibrary {
    CurlLibrary() {
        if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
            throw Error(ErrorKind::Service, "no se pudo iniciar libcurl");
        }
    }
    ~CurlLibrary() { curl_global_cleanup(); }
    CurlLibrary(const CurlLibrary&) = delete;
    CurlLibrary& operator=(const CurlLibrary&) = delete;
};

struct FreeList {
    void operator()(curl_slist* list) const noexcept { curl_slist_free_all(list); }
};
using HeaderList = std::unique_ptr<curl_slist, FreeList>;

struct FreeUrl {
    void operator()(CURLU* url) const noexcept { curl_url_cleanup(url); }
};

std::string lowercase(std::string text) {
    std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

HeaderList make_headers(const std::vector<std::string>& headers) {
    HeaderList list;
    for (const auto& header : headers) {
        // append devuelve la cabeza de la lista; si falla, la anterior sigue siendo nuestra.
        curl_slist* extended = curl_slist_append(list.get(), header.c_str());
        if (!extended) throw Error(ErrorKind::Service, "sin memoria para las cabeceras HTTP");
        static_cast<void>(list.release());
        list.reset(extended);
    }
    return list;
}

// Estado del archivo que se está enviando.
struct FileReader {
    std::ifstream stream;
    std::int64_t offset = 0;
    std::int64_t length = 0;
    std::int64_t position = 0;  // relativa a offset
};

// Los callbacks los llama C: no pueden dejar salir excepciones.
std::size_t on_read(char* buffer, std::size_t size, std::size_t count, void* user) noexcept {
    auto& reader = *static_cast<FileReader*>(user);
    const auto wanted = std::min(static_cast<std::int64_t>(size * count), reader.length - reader.position);
    if (wanted <= 0) return 0;
    if (!reader.stream.read(buffer, wanted)) return CURL_READFUNC_ABORT;
    reader.position += wanted;
    return static_cast<std::size_t>(wanted);
}

int on_seek(void* user, curl_off_t offset, int origin) noexcept {
    auto& reader = *static_cast<FileReader*>(user);
    if (origin != SEEK_SET || offset < 0 || offset > reader.length) return CURL_SEEKFUNC_CANTSEEK;
    reader.stream.clear();
    if (!reader.stream.seekg(reader.offset + offset)) return CURL_SEEKFUNC_FAIL;
    reader.position = offset;
    return CURL_SEEKFUNC_OK;
}

std::size_t on_body(char* data, std::size_t size, std::size_t count, void* user) noexcept {
    try {
        static_cast<std::string*>(user)->append(data, size * count);
        return size * count;
    } catch (...) {
        return 0;  // libcurl lo convierte en un error de escritura
    }
}

std::size_t on_header(char* data, std::size_t size, std::size_t count, void* user) noexcept {
    try {
        auto& headers = *static_cast<std::map<std::string, std::string>*>(user);
        std::string line(data, size * count);
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (line.starts_with("HTTP/")) headers.clear();  // empieza otra respuesta (100 Continue, proxy)
        if (const auto colon = line.find(':'); colon != std::string::npos) {
            const auto start = line.find_first_not_of(' ', colon + 1);
            headers[lowercase(line.substr(0, colon))] = start == std::string::npos ? "" : line.substr(start);
        }
        return size * count;
    } catch (...) {
        return 0;
    }
}

template <typename Value>
void set(CURL* handle, CURLoption option, Value value) {
    if (const CURLcode code = curl_easy_setopt(handle, option, value); code != CURLE_OK) {
        throw Error(ErrorKind::Service, std::string("libcurl: ") + curl_easy_strerror(code));
    }
}

std::string url_part(const std::string& url, CURLUPart part) {
    const std::unique_ptr<CURLU, FreeUrl> parsed(curl_url());
    char* text = nullptr;
    if (!parsed || curl_url_set(parsed.get(), CURLUPART_URL, url.c_str(), 0) != CURLUE_OK ||
        curl_url_get(parsed.get(), part, &text, 0) != CURLUE_OK) {
        return "";
    }
    const std::unique_ptr<char, decltype(&curl_free)> owned(text, curl_free);
    return lowercase(owned.get());
}

}  // namespace

std::string HttpResponse::header(const std::string& lowercase_name) const {
    const auto found = headers.find(lowercase_name);
    return found == headers.end() ? "" : found->second;
}

HttpClient::HttpClient() {
    static const CurlLibrary library;
    handle_.reset(curl_easy_init());
    if (!handle_) throw Error(ErrorKind::Service, "no se pudo iniciar libcurl");
}

HttpResponse HttpClient::send(const HttpRequest& request) {
    if (!is_safe_url(request.url)) throw Error(ErrorKind::Data, "solo se permiten direcciones https");

    CURL* const curl = handle_.get();
    curl_easy_reset(curl);  // borra las opciones y conserva las conexiones abiertas

    HttpResponse response;
    const HeaderList headers = make_headers(request.headers);
    FileReader reader;
    char detail[CURL_ERROR_SIZE] = "";

    set(curl, CURLOPT_URL, request.url.c_str());
    set(curl, CURLOPT_HTTPHEADER, headers.get());
    set(curl, CURLOPT_ERRORBUFFER, detail);
    set(curl, CURLOPT_NOSIGNAL, 1L);
    set(curl, CURLOPT_FOLLOWLOCATION, 0L);  // el permiso no debe viajar a otra dirección
    set(curl, CURLOPT_CONNECTTIMEOUT, 30L);
    set(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);  // dos minutos sin mover un byte: se da por cortado
    set(curl, CURLOPT_LOW_SPEED_TIME, 120L);
    set(curl, CURLOPT_WRITEFUNCTION, on_body);
    set(curl, CURLOPT_WRITEDATA, &response.body);
    set(curl, CURLOPT_HEADERFUNCTION, on_header);
    set(curl, CURLOPT_HEADERDATA, &response.headers);

    if (request.file) {
        reader.stream.open(request.file->path, std::ios::binary);
        reader.offset = request.file->offset;
        reader.length = request.file->length;
        if (!reader.stream.seekg(reader.offset)) throw Error(ErrorKind::Data, "no se puede leer el video");
        set(curl, CURLOPT_UPLOAD, 1L);
        set(curl, CURLOPT_READFUNCTION, on_read);
        set(curl, CURLOPT_READDATA, &reader);
        set(curl, CURLOPT_SEEKFUNCTION, on_seek);
        set(curl, CURLOPT_SEEKDATA, &reader);
        set(curl, CURLOPT_INFILESIZE_LARGE, static_cast<curl_off_t>(reader.length));
    } else if (request.method != "GET") {
        set(curl, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(request.body.size()));
        set(curl, CURLOPT_POSTFIELDS, request.body.c_str());
    }
    set(curl, CURLOPT_CUSTOMREQUEST, request.method.c_str());

    const CURLcode code = curl_easy_perform(curl);
    curl_off_t sent = 0;
    curl_easy_getinfo(curl, CURLINFO_SIZE_UPLOAD_T, &sent);
    response.sent = sent;
    if (code == CURLE_OK) {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response.status);
    } else {
        response.transport_error = *detail ? detail : curl_easy_strerror(code);
    }
    return response;
}

std::string HttpClient::escape(const std::string& text) {
    const std::unique_ptr<char, decltype(&curl_free)> escaped(
        curl_easy_escape(handle_.get(), text.c_str(), static_cast<int>(text.size())), curl_free);
    if (!escaped) throw Error(ErrorKind::Service, "sin memoria para codificar el pedido");
    return escaped.get();
}

std::string host_of(const std::string& url) { return url_part(url, CURLUPART_HOST); }

bool is_safe_url(const std::string& url) {
    const auto scheme = url_part(url, CURLUPART_SCHEME);
    return scheme == "https" || (scheme == "http" && host_of(url) == "127.0.0.1");
}

}  // namespace subida
