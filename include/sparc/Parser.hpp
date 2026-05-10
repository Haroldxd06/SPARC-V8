#pragma once

#include "sparc/Instruction.hpp"

#include <string>
#include <vector>

namespace sparc {

// Resultado de parseo. En vez de lanzar una excepcion por cada error, el parser
// junta todos los errores encontrados para mostrarlos juntos al usuario.
struct ParseResult {
    Program program;
    std::vector<std::string> errors;

    bool ok() const {
        return errors.empty();
    }
};

// Parser de un subconjunto de ensamblador SPARC V8. Acepta comentarios con !
// o #, etiquetas con ":" y operandos separados por comas.
class Parser {
public:
    ParseResult parse(const std::string& source) const;

private:
    Instruction parseInstruction(const std::string& text,
                                 std::size_t lineNumber,
                                 std::vector<std::string>& errors) const;
};

} // namespace sparc
