#pragma once

#include <chrono>
#include <string>
#include <string_view>

namespace subida {

// Un instante exacto, sin zona horaria: segundos desde 1970 en UTC.
using Instant = std::chrono::sys_seconds;

// Lee "AAAA-MM-DD HH:MM" como hora de Bogotá. Lanza Error si no es una fecha y una hora que existan.
[[nodiscard]] Instant parse_bogota_time(std::string_view text);

// Como la pide YouTube: "2026-12-30T13:00:00Z".
[[nodiscard]] std::string to_utc_text(Instant instant);

// Como la lee una persona: "miércoles 30 de diciembre de 2026, 8:00 a. m. (hora de Bogotá)".
[[nodiscard]] std::string describe_bogota_time(Instant instant);

}  // namespace subida
