#pragma once

#include <curl/curl.h>

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace subida {

// Un pedazo de archivo que se envía como cuerpo sin cargarlo en memoria.
struct FileRange {
    std::filesystem::path path;
    std::int64_t offset = 0;
    std::int64_t length = 0;
};

struct HttpRequest {
    std::string method = "GET";
    std::string url;
    std::vector<std::string> headers;
    std::string body;                 // se ignora si hay `file`
    const FileRange* file = nullptr;  // no es dueño: debe vivir durante send()
};

struct HttpResponse {
    long status = 0;                             // 0: no hubo respuesta completa
    std::map<std::string, std::string> headers;  // nombres en minúscula
    std::string body;
    std::string transport_error;  // texto de libcurl cuando status es 0
    std::int64_t sent = 0;        // bytes del cuerpo que salieron

    [[nodiscard]] bool ok() const noexcept { return status >= 200 && status < 300; }
    [[nodiscard]] std::string header(const std::string& lowercase_name) const;
};

// Cliente HTTP sobre un handle de libcurl, que reutiliza la conexión.
class HttpClient {
public:
    HttpClient();

    // Lanza Error si el pedido no se puede armar. Un fallo de red no lanza: vuelve con status 0.
    [[nodiscard]] HttpResponse send(const HttpRequest& request);

    [[nodiscard]] std::string escape(const std::string& text);

private:
    struct Cleanup {
        void operator()(CURL* handle) const noexcept { curl_easy_cleanup(handle); }
    };
    std::unique_ptr<CURL, Cleanup> handle_;
};

// Solo https, o http hacia esta misma máquina (las pruebas). Protege el permiso.
[[nodiscard]] bool is_safe_url(const std::string& url);

// El servidor de una dirección, en minúscula; vacío si no se puede leer.
[[nodiscard]] std::string host_of(const std::string& url);

}  // namespace subida
