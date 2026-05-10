#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace sparc {

// SPARC V8 trabaja con palabras de 32 bits. Usamos aliases para que el codigo
// exprese claramente cuando un valor es firmado o no firmado.
using Word = std::uint32_t;
using SignedWord = std::int32_t;

// Banderas enteras ICC. En SPARC forman parte del PSR, pero aqui se separan
// para que el simulador educativo sea mas facil de leer.
struct ConditionCodes {
    bool negative = false; // N: el bit 31 del resultado quedo encendido.
    bool zero = false;     // Z: el resultado fue cero.
    bool overflow = false; // V: hubo overflow aritmetico firmado.
    bool carry = false;    // C: hubo carry/borrow no firmado simplificado.
};

// Direccion efectiva para instrucciones de memoria y saltos indirectos.
// Una direccion puede ser base + inmediato o base + otro registro.
struct AddressOperand {
    int baseRegister = 0;
    bool hasOffsetRegister = false;
    int offsetRegister = 0;
    SignedWord immediateOffset = 0;
};

// Tipo de operando que entiende el simulador.
enum class OperandKind {
    Register,
    Immediate,
    Label,
    Address
};

// Representa un operando ya parseado. Para mantener el nucleo simple, todos
// los operandos viajan en esta estructura y se interpreta el campo segun kind.
struct Operand {
    OperandKind kind = OperandKind::Immediate;
    int registerIndex = 0;
    SignedWord immediate = 0;
    std::string label;
    AddressOperand address;

    static Operand reg(int index);
    static Operand imm(SignedWord value);
    static Operand labelRef(std::string name);
    static Operand addr(AddressOperand value);
};

// Subconjunto de instrucciones soportadas. Es deliberadamente pequeno, pero
// cubre aritmetica, memoria, saltos y banderas para practicar SPARC V8.
enum class OpCode {
    Nop,
    Halt,
    Mov,
    Add,
    Addcc,
    Sub,
    Subcc,
    And,
    Andcc,
    Or,
    Orcc,
    Xor,
    Xorcc,
    Sll,
    Srl,
    Sra,
    Sethi,
    Ld,
    St,
    Cmp,
    Ba,
    Bn,
    Be,
    Bne,
    Bg,
    Bge,
    Bl,
    Ble,
    Call,
    Jmpl
};

// Una instruccion conserva el opcode, sus operandos y el texto original. El
// texto original se usa para trazas amigables en CLI/GUI.
struct Instruction {
    OpCode opcode = OpCode::Nop;
    std::vector<Operand> operands;
    std::string originalText;
    std::size_t lineNumber = 0;
};

// Programa ya parseado. Las etiquetas apuntan a indices de instruccion, no a
// direcciones byte a byte; esto simplifica el modelo pc/npc educativo.
struct Program {
    std::vector<Instruction> instructions;
    std::unordered_map<std::string, std::size_t> labels;
};

// Convierte un indice 0..31 a su nombre SPARC canonico.
std::string registerName(int index);

// Convierte un nombre de registro como %g1, %o7 o %r31 a indice 0..31.
std::optional<int> parseRegisterName(const std::string& text);

// Nombre corto del opcode para mensajes y trazas.
std::string opcodeName(OpCode opcode);

} // namespace sparc
