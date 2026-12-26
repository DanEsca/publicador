#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace subida {

// Lo que se publica junto al video.
struct VideoText {
    std::string title;
    std::string description;
};

// Lee el archivo con TÍTULO y DESCRIPCIÓN; lo que sigue a la línea "---" son notas y no se publica.
// Lanza Error si falta algo o si YouTube lo rechazaría.
[[nodiscard]] VideoText parse_video_text(std::string_view content);
[[nodiscard]] VideoText read_video_text(const std::filesystem::path& path);

}  // namespace subida
