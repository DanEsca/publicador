#include "subida/uploader.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <nlohmann/json.hpp>
#include <thread>
#include <utility>

#include "subida/error.hpp"

namespace subida {
namespace {

using Json = nlohmann::json;

std::string text_at(const Json& json, const char* pointer) {
    const Json::json_pointer path(pointer);
    return json.is_object() && json.contains(path) && json.at(path).is_string() ? json.at(path).get<std::string>() : "";
}

std::string reason_of(const HttpResponse& response) {
    return text_at(Json::parse(response.body, nullptr, false), "/error/errors/0/reason");
}

// Un tropiezo pasajero: vale la pena repetir el mismo pedido.
bool is_temporary(const HttpResponse& response) {
    return response.status == 0 || response.status == 408 || response.status == 429 || response.status >= 500 ||
           (response.status == 403 && reason_of(response) == "rateLimitExceeded");
}

// Traduce una negativa de YouTube a algo que se pueda resolver.
[[noreturn]] void raise_refusal(const HttpResponse& response) {
    const std::string reason = reason_of(response);
    if (reason == "quotaExceeded" || reason == "uploadLimitExceeded") {
        throw Error(ErrorKind::Quota, "se agotó el cupo de subidas de YouTube por hoy (" + reason + ")");
    }
    if (reason == "youtubeSignupRequired") {
        throw Error(ErrorKind::Permission,
                    "la cuenta conectada no tiene canal: conecta otra vez y escoge el canal correcto");
    }
    if (response.status == 401 || reason == "insufficientPermissions") {
        throw Error(ErrorKind::Permission, "el permiso no alcanza para subir videos: hay que conectar la cuenta otra vez");
    }
    std::string message = "YouTube rechazó la subida (HTTP " + std::to_string(response.status);
    if (!reason.empty()) message += ", " + reason;
    message += ")";
    if (const auto detail = text_at(Json::parse(response.body, nullptr, false), "/error/message"); !detail.empty()) {
        message += ": " + detail;
    }
    throw Error(response.status == 400 ? ErrorKind::Data : ErrorKind::Service, message);
}

// "bytes=0-999999" significa que llegaron 1.000.000 bytes. Sin cabecera, no llegó nada.
std::int64_t received_bytes(const HttpResponse& response, std::int64_t size) {
    const std::string range = response.header("range");
    if (range.empty()) return 0;
    std::int64_t last = -1;
    if (const auto dash = range.rfind('-'); range.starts_with("bytes=0-") && dash != std::string::npos) {
        const char* const end = range.data() + range.size();
        const auto [stop, error] = std::from_chars(range.data() + dash + 1, end, last);
        if (error != std::errc{} || stop != end) last = -1;
    }
    if (last < 0 || last >= size) throw Error(ErrorKind::Service, "YouTube devolvió un avance que no se entiende");
    return last + 1;
}

UploadedVideo read_video(const HttpResponse& response) {
    const auto json = Json::parse(response.body, nullptr, false);
    UploadedVideo video{text_at(json, "/id"), text_at(json, "/status/privacyStatus"), text_at(json, "/status/publishAt")};
    if (video.id.empty()) {
        throw Error(ErrorKind::Uncertain, "YouTube recibió el video pero no devolvió su número: revisa en Studio");
    }
    if (const auto status = text_at(json, "/status/uploadStatus"); status == "failed" || status == "rejected") {
        const auto why = text_at(json, status == "failed" ? "/status/failureReason" : "/status/rejectionReason");
        throw Error(ErrorKind::Data, "YouTube recibió el video " + video.id + " y lo descartó (" + why + ")");
    }
    return video;
}

}  // namespace

bool schedule_in_time(const VideoSettings& settings) {
    return settings.publish_at && *settings.publish_at - std::chrono::system_clock::now() > settings.schedule_margin;
}

std::string to_json(const VideoSettings& settings, bool scheduled) {
    Json video{
        {"snippet",
         {{"title", settings.text.title},
          {"description", settings.text.description},
          {"categoryId", settings.category},
          {"defaultLanguage", settings.language},
          {"defaultAudioLanguage", settings.language}}},
        {"status",
         {{"privacyStatus", settings.privacy},
          {"selfDeclaredMadeForKids", settings.made_for_kids},
          {"containsSyntheticMedia", settings.synthetic_media}}}};
    if (scheduled) video["status"]["publishAt"] = to_utc_text(settings.publish_at.value());
    return video.dump();
}

std::int64_t check_video(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::string start(12, '\0');
    if (!file) throw Error(ErrorKind::Data, "no se puede leer " + path.string());
    if (!file.read(start.data(), static_cast<std::streamsize>(start.size())) || start.substr(4, 4) != "ftyp") {
        throw Error(ErrorKind::Data, path.string() + " no es un video MP4");
    }
    return static_cast<std::int64_t>(std::filesystem::file_size(path));
}

Uploader::Uploader(HttpClient& http, TokenSource& tokens, std::string api_base, RetryPolicy retry, Log log)
    : http_(http), tokens_(tokens), api_base_(std::move(api_base)), retry_(retry), log_(std::move(log)) {}

// Agrega el permiso y, si YouTube dice que venció, pide otro y repite una vez. Un envío de
// archivo no se repite a ciegas: upload() pregunta primero cuánto llegó.
HttpResponse Uploader::authorized(HttpRequest request) {
    request.headers.push_back("Authorization: Bearer " + tokens_.token());
    HttpResponse response = http_.send(request);
    if (response.status == 401 && !request.file) {
        tokens_.discard();
        request.headers.back() = "Authorization: Bearer " + tokens_.token();
        response = http_.send(request);
    }
    return response;
}

// Espera 1, 2, 4... segundos, o lo que pida YouTube. Al llegar al límite de intentos, lanza.
void Uploader::wait_or_give_up(int failures, const HttpResponse& response, const std::string& what) {
    const std::string cause =
        response.status == 0 ? response.transport_error : "HTTP " + std::to_string(response.status);
    if (failures >= retry_.attempts) {
        throw Error(ErrorKind::Service, what + " falló " + std::to_string(failures) + " veces seguidas (" + cause + ")");
    }
    auto wait = retry_.first_wait * (1 << std::min(failures - 1, 6));
    const std::string requested = response.header("retry-after");
    int seconds = 0;
    if (std::from_chars(requested.data(), requested.data() + requested.size(), seconds).ec == std::errc{}) {
        wait = std::max<std::chrono::milliseconds>(wait, std::chrono::seconds(std::clamp(seconds, 0, 300)));
    }
    log_(what + ": " + cause + ". Reintento en " + std::to_string(wait.count()) + " ms");
    std::this_thread::sleep_for(wait);
}

Uploader::Session Uploader::open_session(const VideoSettings& settings, std::int64_t size) {
    HttpRequest request;
    request.method = "POST";
    request.url = api_base_ + "/upload/youtube/v3/videos?uploadType=resumable&part=snippet,status";
    request.headers = {"Content-Type: application/json; charset=UTF-8", "X-Upload-Content-Type: video/mp4",
                       "X-Upload-Content-Length: " + std::to_string(size)};

    for (int failures = 1;; ++failures) {
        // Se decide en cada intento: entre uno y otro pueden pasar minutos.
        const bool scheduled = schedule_in_time(settings);
        request.body = to_json(settings, scheduled);
        const HttpResponse response = authorized(request);
        if (response.ok()) {
            const std::string session = response.header("location");
            // El permiso viaja a esta dirección, así que debe ser de Google.
            const std::string host = host_of(session);
            if (!is_safe_url(session) || (host != host_of(api_base_) && !host.ends_with(".googleapis.com"))) {
                throw Error(ErrorKind::Service, "YouTube no devolvió una dirección de subida válida");
            }
            return {session, scheduled};
        }
        if (!is_temporary(response)) raise_refusal(response);
        wait_or_give_up(failures, response, "abrir la subida");
    }
}

UploadedVideo Uploader::upload(const std::filesystem::path& video, const VideoSettings& settings) {
    const std::int64_t size = check_video(video);

    Session session = open_session(settings, size);
    std::int64_t received = 0;    // lo que YouTube confirmó
    bool ask = false;             // tras un fallo hay que preguntar antes de enviar
    bool all_sent = false;        // alguna vez salió el último byte: el video podría existir ya
    bool renewed = false;         // ya se cambió el permiso desde el último avance
    int failures = 0;
    int sessions = 1;

    const auto retry_later = [&](const HttpResponse& response, const std::string& what) {
        try {
            wait_or_give_up(++failures, response, what);
        } catch (const Error& error) {
            if (!all_sent) throw;
            throw Error(ErrorKind::Uncertain, std::string(error.what()) +
                                                  ". El video pudo quedar subido: revisa en Studio antes de repetir");
        }
    };

    for (;;) {
        // Sin `ask`, YouTube ya dijo que le faltan bytes: el video no existe y se puede abandonar la sesión.
        if (!ask && session.scheduled && !schedule_in_time(settings)) {
            log_("la hora de publicación está encima; empieza de nuevo sin programarlo");
            session = open_session(settings, size);
            received = 0;
        }
        HttpRequest request;
        request.method = "PUT";
        request.url = session.url;
        const FileRange rest{video, received, size - received};
        if (ask) {
            request.headers = {"Content-Range: bytes */" + std::to_string(size)};
        } else {
            log_("enviando desde el byte " + std::to_string(received) + " de " + std::to_string(size));
            request.headers = {"Content-Type: video/mp4"};
            if (received > 0) {
                request.headers.push_back("Content-Range: bytes " + std::to_string(received) + "-" +
                                          std::to_string(size - 1) + "/" + std::to_string(size));
            }
            request.file = &rest;
        }

        const HttpResponse response = authorized(std::move(request));
        if (!ask && response.sent >= rest.length) all_sent = true;

        if (response.ok()) {
            UploadedVideo uploaded = read_video(response);
            uploaded.schedule_dropped = settings.publish_at && !session.scheduled;
            return uploaded;
        }

        if (response.status == 308) {  // incompleto: la respuesta dice cuánto llegó
            const std::int64_t now = received_bytes(response, size);
            if (now > received) {
                failures = 0;
                renewed = false;
            } else if (!ask) {  // se envió algo y no avanzó
                retry_later(response, "enviar el video");
            }
            received = now;
            ask = received == size;  // llegó todo pero falta la respuesta final
            if (ask) retry_later(response, "confirmar la subida");
            continue;
        }
        if (response.status == 404 || response.status == 410) {  // la sesión caducó
            if (all_sent) {
                throw Error(ErrorKind::Uncertain,
                            "la subida se cerró sin confirmar: revisa en Studio si el video está antes de repetir");
            }
            if (++sessions > 3) throw Error(ErrorKind::Service, "YouTube cerró la subida tres veces");
            log_("la subida caducó; empieza de nuevo");
            session = open_session(settings, size);
            received = 0;
            ask = false;
            continue;
        }
        if (response.status == 401 && !ask && !renewed) {  // el permiso de una hora venció a mitad del envío
            log_("el permiso venció durante la subida; se renueva");
            tokens_.discard();
            renewed = true;
        } else if (is_temporary(response)) {
            retry_later(response, ask ? "consultar el avance" : "enviar el video");
        } else {
            raise_refusal(response);
        }
        ask = true;
    }
}

}  // namespace subida
