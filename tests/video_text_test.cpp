#include <cstdio>
#include <string>

#include "subida/error.hpp"
#include "subida/video_text.hpp"

namespace {

int failures = 0;

void expect(bool condition, const char* what, int line) {
    if (condition) return;
    std::printf("línea %d: falló %s\n", line, what);
    ++failures;
}
#define EXPECT(condition) expect((condition), #condition, __LINE__)

bool rejects(const std::string& content) {
    try {
        static_cast<void>(subida::parse_video_text(content));
        return false;
    } catch (const subida::Error& error) {
        return error.kind() == subida::ErrorKind::Data;
    }
}

std::string with(const std::string& title, const std::string& description = "Hola") {
    return "TÍTULO\n" + title + "\n\nDESCRIPCIÓN\n" + description + "\n---\nNOTAS\nsecreto\n";
}

std::string repeat(const std::string& text, int times) {
    std::string result;
    for (int i = 0; i < times; ++i) result += text;
    return result;
}

}  // namespace

int main() {
    const auto text = subida::parse_video_text(with("  Dos pueblos  ", "Uno.\n\nCRÉDITOS\nGeoNames\n\n#Shorts"));
    EXPECT(text.title == "Dos pueblos");
    EXPECT(text.description == "Uno.\n\nCRÉDITOS\nGeoNames\n\n#Shorts");

    const auto windows = subida::parse_video_text("\xEF\xBB\xBFTÍTULO\r\nHola\r\nDESCRIPCIÓN\r\nA\r\nB\r\n");
    EXPECT(windows.title == "Hola");
    EXPECT(windows.description == "A\nB");

    EXPECT(rejects(""));
    EXPECT(rejects(with("")));             // el error del primer video: subir sin título
    EXPECT(rejects(with("   ")));
    EXPECT(rejects("DESCRIPCIÓN\nHola\n"));
    EXPECT(rejects(with("Uno\nDos")));
    EXPECT(rejects(with("Hola", "")));
    EXPECT(rejects(with("a < b")));
    EXPECT(rejects(with("Hola", "a > b")));
    EXPECT(rejects(with("Hola\x01")));
    EXPECT(rejects(with("Hola \xFF")));
    EXPECT(rejects(with("Hola \xC3")));
    EXPECT(rejects("TÍTULO\nA\nTÍTULO\nB\nDESCRIPCIÓN\nC\n"));
    EXPECT(rejects("TÍTULO\nA\nDESCRIPCIÓN\nB\nNOTAS, NO SE PEGAN\nsecreto\n"));  // falta la línea ---

    EXPECT(!rejects(with(repeat("ñ", 100))));  // se cuentan caracteres, no bytes
    EXPECT(rejects(with(repeat("ñ", 101))));
    EXPECT(!rejects(with("Hola", repeat("a", 5000))));
    EXPECT(rejects(with("Hola", repeat("a", 5001))));

    if (failures == 0) std::puts("ok");
    return failures == 0 ? 0 : 1;
}
