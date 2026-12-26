#pragma once

#include <string>

#include "subida/http.hpp"

namespace subida {

// Lo que el dueño del canal guarda en GitHub. Nunca se imprime ni entra en un mensaje de error.
struct Credentials {
    std::string client_id;
    std::string client_secret;
    std::string refresh_token;

    // Lee YT_CLIENT_ID, YT_CLIENT_SECRET y YT_REFRESH_TOKEN; lanza Error si falta alguna.
    [[nodiscard]] static Credentials from_environment();
};

// Cambia el permiso duradero (refresh token) por uno de una hora (access token) cuando hace falta.
class TokenSource {
public:
    TokenSource(HttpClient& http, Credentials credentials, std::string token_url);

    [[nodiscard]] const std::string& token();
    void discard() noexcept { access_token_.clear(); }

private:
    HttpClient& http_;
    Credentials credentials_;
    std::string token_url_;
    std::string access_token_;
};

}  // namespace subida
