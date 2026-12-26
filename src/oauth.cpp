#include "subida/oauth.hpp"

#include <cstdlib>
#include <nlohmann/json.hpp>
#include <utility>

#include "subida/error.hpp"

namespace subida {
namespace {

std::string require_variable(const char* name) {
    const char* value = std::getenv(name);
    if (!value || !*value) {
        throw Error(ErrorKind::Permission, std::string("falta ") + name + " (ver CONECTAR-CUENTA.md)");
    }
    // Al copiar en el teléfono es fácil arrastrar un espacio o un salto de línea.
    const std::string text(value);
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) throw Error(ErrorKind::Permission, std::string(name) + " está vacía");
    return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

}  // namespace

Credentials Credentials::from_environment() {
    return {require_variable("YT_CLIENT_ID"), require_variable("YT_CLIENT_SECRET"),
            require_variable("YT_REFRESH_TOKEN")};
}

TokenSource::TokenSource(HttpClient& http, Credentials credentials, std::string token_url)
    : http_(http), credentials_(std::move(credentials)), token_url_(std::move(token_url)) {}

const std::string& TokenSource::token() {
    if (!access_token_.empty()) return access_token_;

    HttpRequest request;
    request.method = "POST";
    request.url = token_url_;
    request.headers = {"Content-Type: application/x-www-form-urlencoded"};
    request.body = "grant_type=refresh_token&client_id=" + http_.escape(credentials_.client_id) +
                   "&client_secret=" + http_.escape(credentials_.client_secret) +
                   "&refresh_token=" + http_.escape(credentials_.refresh_token);

    HttpResponse response;
    for (int attempt = 0; attempt < 3; ++attempt) {  // Google casi nunca falla aquí: basta repetir en seguida
        response = http_.send(request);
        if (response.status != 0 && response.status < 500) break;
    }
    if (response.status == 0 || response.status >= 500) {
        throw Error(ErrorKind::Service, "Google no respondió al pedir el permiso de una hora");
    }

    // El cuerpo puede traer el permiso, así que nunca se copia en un mensaje.
    const auto json = nlohmann::json::parse(response.body, nullptr, false);
    if (response.ok() && json.is_object() && json.contains("access_token") && json["access_token"].is_string()) {
        access_token_ = json["access_token"].get<std::string>();
        return access_token_;
    }
    const std::string reason =
        json.is_object() && json.contains("error") && json["error"].is_string() ? json["error"].get<std::string>() : "";
    if (reason == "invalid_grant") {
        throw Error(ErrorKind::Permission,
                    "el permiso de Google venció o fue retirado: hay que conectar la cuenta otra vez "
                    "(CONECTAR-CUENTA.md, parte 3)");
    }
    if (reason == "invalid_client" || reason == "unauthorized_client") {
        throw Error(ErrorKind::Permission, "Google no reconoce YT_CLIENT_ID o YT_CLIENT_SECRET: revisa que estén completos");
    }
    throw Error(ErrorKind::Permission, "Google rechazó el permiso (HTTP " + std::to_string(response.status) + ")");
}

}  // namespace subida
