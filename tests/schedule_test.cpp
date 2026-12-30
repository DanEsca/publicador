#include <cstdio>
#include <string>

#include "subida/error.hpp"
#include "subida/schedule.hpp"

namespace {

int failures = 0;

void expect(bool condition, const char* what, int line) {
    if (condition) return;
    std::printf("línea %d: falló %s\n", line, what);
    ++failures;
}
#define EXPECT(condition) expect((condition), #condition, __LINE__)

std::string utc(const std::string& text) { return subida::to_utc_text(subida::parse_bogota_time(text)); }
std::string spoken(const std::string& text) { return subida::describe_bogota_time(subida::parse_bogota_time(text)); }

bool rejects(const std::string& text) {
    try {
        static_cast<void>(subida::parse_bogota_time(text));
        return false;
    } catch (const subida::Error& error) {
        return error.kind() == subida::ErrorKind::Data;
    }
}

}  // namespace

int main() {
    EXPECT(utc("2026-12-30 08:00") == "2026-12-30T13:00:00Z");
    EXPECT(utc("2026-12-31 19:30") == "2027-01-01T00:30:00Z");  // en UTC ya es otro año
    EXPECT(utc("2028-02-29 00:00") == "2028-02-29T05:00:00Z");
    EXPECT(utc("2027-07-01 08:00") == "2027-07-01T13:00:00Z");  // sin horario de verano

    EXPECT(spoken("2026-12-30 08:00") == "miércoles 30 de diciembre de 2026, 8:00 a. m. (hora de Bogotá)");
    EXPECT(spoken("2027-01-01 00:05") == "viernes 1 de enero de 2027, 12:05 a. m. (hora de Bogotá)");
    EXPECT(spoken("2027-01-04 12:00") == "lunes 4 de enero de 2027, 12:00 p. m. (hora de Bogotá)");
    EXPECT(spoken("2027-01-03 23:59") == "domingo 3 de enero de 2027, 11:59 p. m. (hora de Bogotá)");

    for (const char* bad : {"", "8:00", "2026-12-30", "2026-12-30 8:00", "2026-12-30T08:00", "2026-12-30 08:00Z",
                            "30-12-2026 08:00", "2026-13-01 08:00", "2026-02-29 08:00", "2026-12-32 08:00",
                            "2026-00-10 08:00", "2026-12-30 24:00", "2026-12-30 08:60", " 2026-12-30 08:00",
                            "2026-12-30 -8:00", "2026-12-30 08:00 "}) {
        expect(rejects(bad), bad, __LINE__);
    }

    if (failures == 0) std::puts("ok");
    return failures == 0 ? 0 : 1;
}
