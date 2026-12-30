#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <string_view>

#include "subida/error.hpp"
#include "subida/uploader.hpp"

namespace {

using subida::Error;
using subida::ErrorKind;

constexpr std::string_view kUsage = R"(Uso:
  subir revisar  <video.mp4> <texto.txt> [opciones]   muestra qué se publicaría, sin conectarse
  subir publicar <video.mp4> <texto.txt> [opciones]   sube el video a YouTube

  --visibilidad V        privado (por defecto), oculto o publico
  --publicar-a HORA      YouTube lo pasa solo a público: "AAAA-MM-DD HH:MM", en hora de Bogotá.
                         Si al subirlo faltan 15 minutos o menos, queda en privado y sin hora
  --categoria N          número de categoría de YouTube (por defecto 28, Ciencia y tecnología)
  --idioma CODIGO        idioma del video y del texto (por defecto, es)
  --para-ninos           marca el video como hecho para niños (por defecto, no)
  --contenido-alterado   declara contenido realista alterado o sintético (por defecto, no)
  --resultado ARCHIVO    publicar: escribe el número y el enlace en JSON

Solo para las pruebas
  --api URL              en lugar de https://www.googleapis.com
  --token-url URL        en lugar de https://oauth2.googleapis.com/token
  --espera-ms N          primera espera entre reintentos (por defecto, 1000)
  --margen-s N           en lugar de los 15 minutos de --publicar-a

`publicar` lee el permiso de las variables YT_CLIENT_ID, YT_CLIENT_SECRET y YT_REFRESH_TOKEN.
Códigos de salida: 2 datos, 3 permiso, 4 cupo, 5 red o YouTube, 6 sin confirmar (mirar en Studio).
)";

struct Arguments {
    bool publish = false;
    std::filesystem::path video;
    std::filesystem::path text;
    std::filesystem::path result;
    subida::VideoSettings settings;
    subida::RetryPolicy retry;
    std::string api = "https://www.googleapis.com";
    std::string token_url = "https://oauth2.googleapis.com/token";
};

std::string parse_privacy(std::string_view text) {
    if (text == "privado") return "private";
    if (text == "oculto") return "unlisted";
    if (text == "publico" || text == "público") return "public";
    throw Error(ErrorKind::Data, "--visibilidad debe ser privado, oculto o publico");
}

std::string describe_privacy(std::string_view privacy) {
    if (privacy == "private") return "PRIVADO";
    if (privacy == "unlisted") return "OCULTO (solo con el enlace)";
    return privacy == "public" ? "PÚBLICO" : std::string(privacy);
}

int parse_number(std::string_view flag, const std::string& text) {
    if (text.empty() || text.size() > 6 || text.find_first_not_of("0123456789") != std::string::npos) {
        throw Error(ErrorKind::Data, std::string(flag) + " necesita un número");
    }
    return std::stoi(text);
}

Arguments parse_arguments(std::span<char*> args) {
    if (args.size() < 4) throw Error(ErrorKind::Data, "faltan argumentos\n\n" + std::string(kUsage));
    Arguments result;
    const std::string_view command = args[1];
    if (command != "revisar" && command != "publicar") {
        throw Error(ErrorKind::Data, "orden desconocida\n\n" + std::string(kUsage));
    }
    result.publish = command == "publicar";
    result.video = args[2];
    result.text = args[3];

    for (std::size_t i = 4; i < args.size(); ++i) {
        const std::string_view flag = args[i];
        const auto value = [&]() -> std::string {
            if (++i >= args.size()) throw Error(ErrorKind::Data, std::string(flag) + " necesita un valor");
            return args[i];
        };
        if (flag == "--visibilidad") {
            result.settings.privacy = parse_privacy(value());
        } else if (flag == "--publicar-a") {
            result.settings.publish_at = subida::parse_bogota_time(value());
        } else if (flag == "--categoria") {
            result.settings.category = std::to_string(parse_number(flag, value()));
        } else if (flag == "--idioma") {
            result.settings.language = value();
        } else if (flag == "--para-ninos") {
            result.settings.made_for_kids = true;
        } else if (flag == "--contenido-alterado") {
            result.settings.synthetic_media = true;
        } else if (flag == "--resultado") {
            result.result = value();
        } else if (flag == "--api") {
            result.api = value();
        } else if (flag == "--token-url") {
            result.token_url = value();
        } else if (flag == "--espera-ms") {
            result.retry.first_wait = std::chrono::milliseconds(parse_number(flag, value()));
        } else if (flag == "--margen-s") {
            result.settings.schedule_margin = std::chrono::seconds(parse_number(flag, value()));
        } else {
            throw Error(ErrorKind::Data, "opción desconocida: " + std::string(flag));
        }
    }
    if (result.settings.publish_at && result.settings.privacy != "private") {
        throw Error(ErrorKind::Data, "--publicar-a solo sirve con --visibilidad privado: YouTube lo pasa a público a esa hora");
    }
    return result;
}

// En Markdown, para que GitHub lo muestre en la página donde se aprueba.
void print_review(const Arguments& arguments, std::int64_t size) {
    const auto& settings = arguments.settings;
    // Pedir una hora que ya no alcanza es un error del pedido: mejor avisar antes de la aprobación.
    if (settings.publish_at && !subida::schedule_in_time(settings)) {
        throw Error(ErrorKind::Data, "ya no alcanza para programarlo: " +
                                         subida::describe_bogota_time(*settings.publish_at) +
                                         ". Escoge otra hora o súbelo sin hora");
    }
    std::cout << "## " << settings.text.title << "\n\n";
    if (settings.publish_at) {
        std::cout << "**Si lo apruebas, YouTube lo publica solo: "
                  << subida::describe_bogota_time(*settings.publish_at) << ".**\n\n"
                  << "Tienes hasta el " << subida::describe_bogota_time(*settings.publish_at - settings.schedule_margin)
                  << ". Si lo apruebas más tarde, se sube en privado y no se publica solo.\n\n";
    }
    std::cout << "- **Visibilidad:** " << describe_privacy(settings.privacy)
              << (settings.publish_at ? " hasta esa hora; después, PÚBLICO" : "") << '\n'
              << "- **Hecho para niños:** " << (settings.made_for_kids ? "sí" : "no") << '\n'
              << "- **Contenido realista alterado:** " << (settings.synthetic_media ? "sí" : "no") << '\n'
              << "- **Categoría:** " << settings.category << '\n'
              << "- **Idioma:** " << settings.language << '\n'
              << "- **Archivo:** " << static_cast<double>(size / 100'000) / 10.0 << " MB\n\n"
              << settings.text.description << '\n';
}

// Cuenta en qué quedó la hora. Devuelve true solo si YouTube confirmó la que se pidió.
bool report_schedule(const subida::VideoSettings& settings, const subida::UploadedVideo& video) {
    if (!settings.publish_at) return false;
    const std::string wanted = subida::describe_bogota_time(*settings.publish_at);
    if (video.schedule_dropped) {
        std::cout << "Atención: NO quedó programado. Ya no alcanzaba para el " << wanted
                  << ". Está en privado y no se publicará solo: publícalo o ponle otra hora en Studio.\n";
        return false;
    }
    // YouTube puede agregar milésimas ("...:00.000Z"): se compara hasta los segundos.
    if (video.publish_at.substr(0, 19) != subida::to_utc_text(*settings.publish_at).substr(0, 19)) {
        std::cout << "Atención: se pidió publicarlo el " << wanted << " y YouTube no confirmó esa hora"
                  << (video.publish_at.empty() ? "" : " (contestó " + video.publish_at + ")")
                  << ". Revísala en Studio.\n";
        return false;
    }
    std::cout << "Programado: YouTube lo publica solo el " << wanted << '\n';
    return true;
}

void publish(const Arguments& arguments) {
    subida::HttpClient http;
    subida::TokenSource tokens(http, subida::Credentials::from_environment(), arguments.token_url);
    subida::Uploader uploader(http, tokens, arguments.api, arguments.retry,
                              [](const std::string& line) { std::cerr << line << '\n'; });

    const auto video = uploader.upload(arguments.video, arguments.settings);
    const std::string url = "https://www.youtube.com/watch?v=" + video.id;
    std::cout << "Subido: " << url << "\nVisibilidad: " << describe_privacy(video.privacy) << '\n';
    if (video.privacy != arguments.settings.privacy) {
        std::cout << "Atención: se pidió " << describe_privacy(arguments.settings.privacy)
                  << " y YouTube lo dejó distinto. Revísalo en Studio.\n";
    }
    const bool scheduled = report_schedule(arguments.settings, video);
    if (!arguments.result.empty()) {
        nlohmann::json result{{"id", video.id}, {"url", url}, {"visibilidad", video.privacy}};
        if (scheduled) result["publicar_a"] = subida::to_utc_text(*arguments.settings.publish_at);
        std::ofstream file(arguments.result);
        file << result.dump() << '\n';
        if (!file.flush()) std::cerr << "aviso: no se pudo escribir " << arguments.result.string() << '\n';
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        auto arguments = parse_arguments({argv, static_cast<std::size_t>(argc)});
        arguments.settings.text = subida::read_video_text(arguments.text);
        const std::int64_t size = subida::check_video(arguments.video);
        if (arguments.publish) {
            publish(arguments);
        } else {
            print_review(arguments, size);
        }
        return EXIT_SUCCESS;
    } catch (const Error& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return static_cast<int>(error.kind());
    } catch (const std::exception& error) {
        std::cerr << "Error inesperado: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
