#include "subida/schedule.hpp"

#include <array>
#include <cstdio>

#include "subida/error.hpp"

namespace subida {
namespace {

using namespace std::chrono_literals;

// Colombia no cambia la hora durante el año, así que basta una resta fija. Un país con horario
// de verano necesitaría std::chrono::zoned_time y la base de datos de zonas del sistema.
constexpr auto kBogotaOffset = -5h;

constexpr std::array<const char*, 7> kWeekdays{"domingo", "lunes",   "martes", "miércoles",
                                               "jueves",  "viernes", "sábado"};
constexpr std::array<const char*, 12> kMonths{"enero", "febrero", "marzo",      "abril",   "mayo",      "junio",
                                              "julio", "agosto",  "septiembre", "octubre", "noviembre", "diciembre"};

// Dígitos fijos y separadores fijos: así "30/12", "8 am" o "2026-12-30T08:00Z" no se malinterpretan.
bool has_expected_shape(std::string_view text) {
    constexpr std::string_view shape = "dddd-dd-dd dd:dd";
    if (text.size() != shape.size()) return false;
    for (std::size_t i = 0; i < shape.size(); ++i) {
        const bool digit = text[i] >= '0' && text[i] <= '9';
        if (shape[i] == 'd' ? !digit : text[i] != shape[i]) return false;
    }
    return true;
}

int number_at(std::string_view text, std::size_t start, std::size_t length) {
    int value = 0;
    for (const char digit : text.substr(start, length)) value = value * 10 + (digit - '0');
    return value;
}

}  // namespace

Instant parse_bogota_time(std::string_view text) {
    if (has_expected_shape(text)) {
        const std::chrono::year_month_day date{std::chrono::year{number_at(text, 0, 4)},
                                               std::chrono::month{static_cast<unsigned>(number_at(text, 5, 2))},
                                               std::chrono::day{static_cast<unsigned>(number_at(text, 8, 2))}};
        const std::chrono::hours hour{number_at(text, 11, 2)};
        const std::chrono::minutes minute{number_at(text, 14, 2)};
        if (date.ok() && hour < 24h && minute < 60min) {
            return std::chrono::sys_days{date} + hour + minute - kBogotaOffset;
        }
    }
    throw Error(ErrorKind::Data, "la hora de publicación debe ser \"AAAA-MM-DD HH:MM\", de 00:00 a 23:59 y en hora de "
                                 "Bogotá; llegó \"" + std::string(text) + "\"");
}

std::string to_utc_text(Instant instant) {
    const auto day = std::chrono::floor<std::chrono::days>(instant);
    const std::chrono::year_month_day date{day};
    const std::chrono::hh_mm_ss time{instant - day};
    std::array<char, 64> text{};
    std::snprintf(text.data(), text.size(), "%04d-%02u-%02uT%02d:%02d:%02dZ", static_cast<int>(date.year()),
                  static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()),
                  static_cast<int>(time.hours().count()), static_cast<int>(time.minutes().count()),
                  static_cast<int>(time.seconds().count()));
    return text.data();
}

std::string describe_bogota_time(Instant instant) {
    const auto local = instant + kBogotaOffset;
    const auto day = std::chrono::floor<std::chrono::days>(local);
    const std::chrono::year_month_day date{day};
    const std::chrono::hh_mm_ss time{local - day};
    const auto minute = std::to_string(time.minutes().count());
    return std::string(kWeekdays[std::chrono::weekday{day}.c_encoding()]) + " " +
           std::to_string(static_cast<unsigned>(date.day())) + " de " +
           kMonths[static_cast<unsigned>(date.month()) - 1] + " de " + std::to_string(static_cast<int>(date.year())) +
           ", " + std::to_string(std::chrono::make12(time.hours()).count()) + ":" +
           (minute.size() == 1 ? "0" : "") + minute + (std::chrono::is_am(time.hours()) ? " a. m." : " p. m.") +
           " (hora de Bogotá)";
}

}  // namespace subida
