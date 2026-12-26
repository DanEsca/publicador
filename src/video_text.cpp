#include "subida/video_text.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <sstream>

#include "subida/error.hpp"

namespace subida {
namespace {

// Límites de https://developers.google.com/youtube/v3/docs/videos
constexpr std::size_t kMaxTitle = 100;         // caracteres
constexpr std::size_t kMaxDescription = 5000;  // la página dice caracteres y otra dice bytes: se usa el más estricto

std::string trim(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\n");
    if (first == std::string_view::npos) return "";
    return std::string(text.substr(first, text.find_last_not_of(" \t\n") - first + 1));
}

[[noreturn]] void reject(const std::string& message) { throw Error(ErrorKind::Data, message); }

// Caracteres de un texto UTF-8; lanza si los bytes no forman UTF-8, porque el JSON no los aceptaría.
std::size_t count_characters(std::string_view text) {
    std::size_t characters = 0;
    for (std::size_t i = 0; i < text.size(); ++characters) {
        const auto lead = static_cast<unsigned char>(text[i]);
        const std::size_t length = lead < 0x80 ? 1 : lead >= 0xC2 && lead < 0xE0 ? 2 : (lead & 0xF0) == 0xE0 ? 3
                                   : lead >= 0xF0 && lead < 0xF5                 ? 4
                                                                                 : 0;
        if (length == 0 || i + length > text.size()) reject("el texto no está en UTF-8");
        for (std::size_t k = 1; k < length; ++k) {
            if ((static_cast<unsigned char>(text[i + k]) & 0xC0) != 0x80) reject("el texto no está en UTF-8");
        }
        i += length;
    }
    return characters;
}

void check_characters(const std::string& name, const std::string& text) {
    if (text.find_first_of("<>") != std::string::npos) reject(name + ": YouTube no acepta los signos < y >");
    const bool control = std::ranges::any_of(
        text, [](unsigned char c) { return (c < 0x20 && c != '\n' && c != '\t') || c == 0x7F; });
    if (control) reject(name + ": hay un carácter invisible que YouTube no acepta");
}

}  // namespace

VideoText parse_video_text(std::string_view content) {
    if (content.starts_with("\xEF\xBB\xBF")) content.remove_prefix(3);  // marca que agrega el Bloc de notas

    enum class Section { None, Title, Description } section = Section::None;
    std::string title, description;
    bool has_title = false, has_description = false;

    std::istringstream lines{std::string(content)};
    for (std::string line; std::getline(lines, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string word = trim(line);
        if (word == "---") break;
        if (word == "TÍTULO" || word == "DESCRIPCIÓN") {
            bool& seen = word == "TÍTULO" ? has_title : has_description;
            if (seen) reject(word + " aparece dos veces");
            seen = true;
            section = word == "TÍTULO" ? Section::Title : Section::Description;
            continue;
        }
        // Sin la línea "---", las notas internas terminarían publicadas.
        if (word.starts_with("NOTAS")) reject("las notas deben ir debajo de una línea con ---");
        if (section == Section::None) {
            if (!word.empty()) reject("el texto debe empezar con la línea TÍTULO");
            continue;
        }
        (section == Section::Title ? title : description) += line + '\n';
    }

    VideoText text{trim(title), trim(description)};
    if (text.title.empty()) reject("falta el título: no se sube un video sin título");
    if (text.title.find('\n') != std::string::npos) reject("el título debe ir en una sola línea");
    if (text.description.empty()) reject("falta la descripción");
    check_characters("el título", text.title);
    check_characters("la descripción", text.description);
    if (const auto length = count_characters(text.title); length > kMaxTitle) {
        reject("el título tiene " + std::to_string(length) + " caracteres y el máximo es " + std::to_string(kMaxTitle));
    }
    static_cast<void>(count_characters(text.description));
    if (text.description.size() > kMaxDescription) {
        reject("la descripción ocupa " + std::to_string(text.description.size()) + " bytes y el máximo es " +
               std::to_string(kMaxDescription));
    }
    return text;
}

VideoText read_video_text(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) reject("no se puede leer " + path.string());
    return parse_video_text(std::string(std::istreambuf_iterator<char>(file), {}));
}

}  // namespace subida
