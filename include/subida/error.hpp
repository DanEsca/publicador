#pragma once

#include <stdexcept>
#include <string>

namespace subida {

// Qué debe hacer la persona ante el error. El número es el código de salida del programa.
enum class ErrorKind {
    Data = 2,        // corregir el texto, el video o las opciones
    Permission = 3,  // volver a conectar la cuenta
    Quota = 4,       // esperar a que se renueve el cupo
    Service = 5,     // la red o YouTube fallaron; se puede repetir
    Uncertain = 6,   // el video pudo quedar subido: mirar en Studio antes de repetir
};

class Error : public std::runtime_error {
public:
    Error(ErrorKind kind, const std::string& message) : std::runtime_error(message), kind_(kind) {}

    [[nodiscard]] ErrorKind kind() const noexcept { return kind_; }

private:
    ErrorKind kind_;
};

}  // namespace subida
