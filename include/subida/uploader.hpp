#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>

#include "subida/http.hpp"
#include "subida/oauth.hpp"
#include "subida/schedule.hpp"
#include "subida/video_text.hpp"

namespace subida {

struct VideoSettings {
    VideoText text;
    std::string privacy = "private";  // private, unlisted o public
    std::string category = "28";      // Ciencia y tecnología
    std::string language = "es";
    bool made_for_kids = false;
    bool synthetic_media = false;  // contenido realista alterado, no una animación
    std::optional<Instant> publish_at;  // cuándo lo publica YouTube solo; exige privacy == "private"
    std::chrono::seconds schedule_margin = std::chrono::minutes{15};
};

struct UploadedVideo {
    std::string id;
    std::string privacy;     // la que quedó de verdad según YouTube
    std::string publish_at;  // la hora que YouTube confirmó, en UTC; vacía si no quedó programado
    bool schedule_dropped = false;  // había una hora, pero ya no alcanzaba y se subió sin ella
};

struct RetryPolicy {
    int attempts = 8;  // fallos seguidos sin que avance ni un byte
    std::chrono::milliseconds first_wait{1000};
};

// YouTube publica de inmediato un video programado para una hora que ya pasó. Por eso la hora solo
// se manda si falta más que el margen; si no, el video se queda en privado.
[[nodiscard]] bool schedule_in_time(const VideoSettings& settings);

// El recurso `video` que pide videos.insert, en JSON. Con `scheduled`, incluye la hora.
[[nodiscard]] std::string to_json(const VideoSettings& settings, bool scheduled);

// Lanza Error si el archivo no existe, está vacío o no es un MP4. Devuelve su tamaño.
std::int64_t check_video(const std::filesystem::path& path);

// Subida reanudable de YouTube: abre una sesión, envía el archivo y, si se corta,
// pregunta cuánto llegó y sigue desde ahí.
class Uploader {
public:
    using Log = std::function<void(const std::string&)>;

    Uploader(HttpClient& http, TokenSource& tokens, std::string api_base, RetryPolicy retry, Log log);

    [[nodiscard]] UploadedVideo upload(const std::filesystem::path& video, const VideoSettings& settings);

private:
    struct Session {
        std::string url;
        bool scheduled = false;  // los datos con que se abrió llevan la hora, y ya no se pueden cambiar
    };

    [[nodiscard]] Session open_session(const VideoSettings& settings, std::int64_t size);
    [[nodiscard]] HttpResponse authorized(HttpRequest request);
    void wait_or_give_up(int failures, const HttpResponse& response, const std::string& what);

    HttpClient& http_;
    TokenSource& tokens_;
    std::string api_base_;
    RetryPolicy retry_;
    Log log_;
};

}  // namespace subida
