#include "sparc/Parser.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace sparc {
namespace {

// Quita espacios al inicio y al final. El parser usa esta funcion en muchos
// puntos para aceptar codigo con indentacion libre.
std::string trim(const std::string& text) {
    std::size_t begin = 0;
    while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin]))) {
        ++begin;
    }

    std::size_t end = text.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }

    return text.substr(begin, end - begin);
}

// Normaliza mnemonics, registros y etiquetas a minusculas para que el usuario
// pueda escribir ADD, Add o add sin cambiar el significado.
std::string toLower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char value) {
        return static_cast<char>(std::tolower(value));
    });
    return text;
}

// El ensamblador SPARC usa "!" como comentario. Tambien aceptamos "#" porque
// resulta comodo para usuarios que vienen de otros ensambladores.
std::string removeComment(const std::string& line) {
    const std::size_t bang = line.find('!');
    const std::size_t hash = line.find('#');
    const std::size_t cut = std::min(bang == std::string::npos ? line.size() : bang,
                                    hash == std::string::npos ? line.size() : hash);
    return line.substr(0, cut);
}

// Divide operandos por comas, pero respeta corchetes. Asi "ld [%g1 + 4], %g2"
// produce dos operandos y no rompe la direccion efectiva.
std::vector<std::string> splitOperands(const std::string& text) {
    std::vector<std::string> operands;
    std::string current;
    int bracketDepth = 0;

    for (char ch : text) {
        if (ch == '[') {
            ++bracketDepth;
        } else if (ch == ']') {
            --bracketDepth;
        }

        if (ch == ',' && bracketDepth == 0) {
            operands.push_back(trim(current));
            current.clear();
        } else {
            current.push_back(ch);
        }
    }

    if (!trim(current).empty()) {
        operands.push_back(trim(current));
    }

    return operands;
}

// Parsea enteros decimales o hexadecimales usando la misma base automatica de
// C/C++: 10, 0x10, -4, etc.
std::optional<SignedWord> parseInteger(const std::string& text) {
    try {
        std::size_t used = 0;
        const long long value = std::stoll(trim(text), &used, 0);
        if (used != trim(text).size()) {
            return std::nullopt;
        }
        return static_cast<SignedWord>(value);
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

// Reconoce la forma %hi(valor), comun con sethi. El parser devuelve los 22 bits
// altos; Simulator::sethi los desplaza de nuevo a su posicion final.
std::optional<SignedWord> parseHiImmediate(const std::string& text) {
    const std::string lowered = toLower(trim(text));
    const std::string prefix = "%hi(";

    if (lowered.rfind(prefix, 0) != 0 || lowered.back() != ')') {
        return std::nullopt;
    }

    const std::string inner = lowered.substr(prefix.size(), lowered.size() - prefix.size() - 1);
    const auto value = parseInteger(inner);
    if (!value.has_value()) {
        return std::nullopt;
    }

    return static_cast<SignedWord>((static_cast<Word>(*value) >> 10) & 0x003fffffU);
}

// Quita todos los espacios internos de una expresion de direccion para aceptar
// tanto "[%g1+4]" como "[ %g1 + 4 ]".
std::string removeSpaces(std::string text) {
    text.erase(std::remove_if(text.begin(), text.end(), [](unsigned char value) {
        return std::isspace(value) != 0;
    }), text.end());
    return text;
}

// Encuentra el + o - que separa base y desplazamiento. Se empieza en 1 para no
// confundir signos iniciales, aunque una direccion valida debe comenzar por %.
std::size_t findAddressOperator(const std::string& text) {
    for (std::size_t index = 1; index < text.size(); ++index) {
        if (text[index] == '+' || text[index] == '-') {
            return index;
        }
    }

    return std::string::npos;
}

// Parsea expresiones como %g1, %g1+4, %g1-4 o %g1+%g2. El mismo formato se usa
// dentro de corchetes para ld/st y sin corchetes para jmpl.
std::optional<AddressOperand> parseAddressExpression(const std::string& text) {
    const std::string compact = removeSpaces(text);
    const std::size_t opIndex = findAddressOperator(compact);
    const std::string baseText = opIndex == std::string::npos ? compact : compact.substr(0, opIndex);
    const auto base = parseRegisterName(baseText);

    if (!base.has_value()) {
        return std::nullopt;
    }

    AddressOperand address;
    address.baseRegister = *base;

    if (opIndex == std::string::npos) {
        return address;
    }

    const char op = compact[opIndex];
    const std::string offsetText = compact.substr(opIndex + 1);

    if (offsetText.empty()) {
        return std::nullopt;
    }

    if (const auto offsetRegister = parseRegisterName(offsetText); offsetRegister.has_value()) {
        address.hasOffsetRegister = true;
        address.offsetRegister = *offsetRegister;
        return address;
    }

    const auto immediate = parseInteger(offsetText);
    if (!immediate.has_value()) {
        return std::nullopt;
    }

    address.immediateOffset = op == '-' ? -*immediate : *immediate;
    return address;
}

// Convierte texto de operando a la representacion interna.
Operand parseOperand(const std::string& text, std::size_t lineNumber, std::vector<std::string>& errors) {
    const std::string cleaned = trim(text);

    if (cleaned.empty()) {
        errors.push_back("Linea " + std::to_string(lineNumber) + ": operando vacio.");
        return Operand::imm(0);
    }

    if (cleaned.front() == '[' && cleaned.back() == ']') {
        const std::string inner = cleaned.substr(1, cleaned.size() - 2);
        const auto address = parseAddressExpression(inner);
        if (!address.has_value()) {
            errors.push_back("Linea " + std::to_string(lineNumber) + ": direccion invalida '" + cleaned + "'.");
            return Operand::imm(0);
        }
        return Operand::addr(*address);
    }

    // jmpl usa una expresion de direccion sin corchetes: jmpl %o7 + 8, %g0.
    if (cleaned.front() == '%' && findAddressOperator(removeSpaces(cleaned)) != std::string::npos) {
        const auto address = parseAddressExpression(cleaned);
        if (address.has_value()) {
            return Operand::addr(*address);
        }
    }

    if (const auto reg = parseRegisterName(cleaned); reg.has_value()) {
        return Operand::reg(*reg);
    }

    if (const auto high = parseHiImmediate(cleaned); high.has_value()) {
        return Operand::imm(*high);
    }

    if (const auto immediate = parseInteger(cleaned); immediate.has_value()) {
        return Operand::imm(*immediate);
    }

    return Operand::labelRef(toLower(cleaned));
}

OpCode parseOpCode(const std::string& mnemonic, std::size_t lineNumber, std::vector<std::string>& errors) {
    const std::string op = toLower(mnemonic);

    if (op == "nop") return OpCode::Nop;
    if (op == "halt") return OpCode::Halt;
    if (op == "mov") return OpCode::Mov;
    if (op == "add") return OpCode::Add;
    if (op == "addcc") return OpCode::Addcc;
    if (op == "sub") return OpCode::Sub;
    if (op == "subcc") return OpCode::Subcc;
    if (op == "and") return OpCode::And;
    if (op == "andcc") return OpCode::Andcc;
    if (op == "or") return OpCode::Or;
    if (op == "orcc") return OpCode::Orcc;
    if (op == "xor") return OpCode::Xor;
    if (op == "xorcc") return OpCode::Xorcc;
    if (op == "sll") return OpCode::Sll;
    if (op == "srl") return OpCode::Srl;
    if (op == "sra") return OpCode::Sra;
    if (op == "sethi") return OpCode::Sethi;
    if (op == "ld") return OpCode::Ld;
    if (op == "st") return OpCode::St;
    if (op == "cmp") return OpCode::Cmp;
    if (op == "ba") return OpCode::Ba;
    if (op == "bn") return OpCode::Bn;
    if (op == "be") return OpCode::Be;
    if (op == "bne") return OpCode::Bne;
    if (op == "bg") return OpCode::Bg;
    if (op == "bge") return OpCode::Bge;
    if (op == "bl") return OpCode::Bl;
    if (op == "ble") return OpCode::Ble;
    if (op == "call") return OpCode::Call;
    if (op == "jmpl") return OpCode::Jmpl;

    errors.push_back("Linea " + std::to_string(lineNumber) + ": instruccion desconocida '" + mnemonic + "'.");
    return OpCode::Nop;
}

void validateOperandCount(const Instruction& instruction, std::vector<std::string>& errors) {
    const auto count = instruction.operands.size();
    const auto fail = [&](std::size_t expected) {
        errors.push_back("Linea " + std::to_string(instruction.lineNumber) + ": '" +
                         opcodeName(instruction.opcode) + "' espera " + std::to_string(expected) +
                         " operandos y recibio " + std::to_string(count) + ".");
    };

    switch (instruction.opcode) {
    case OpCode::Nop:
    case OpCode::Halt:
        if (count != 0) fail(0);
        break;
    case OpCode::Mov:
    case OpCode::Sethi:
    case OpCode::Ld:
    case OpCode::St:
    case OpCode::Cmp:
    case OpCode::Call:
    case OpCode::Jmpl:
        if ((instruction.opcode == OpCode::Call && count != 1) ||
            (instruction.opcode != OpCode::Call && count != 2)) {
            fail(instruction.opcode == OpCode::Call ? 1 : 2);
        }
        break;
    case OpCode::Ba:
    case OpCode::Bn:
    case OpCode::Be:
    case OpCode::Bne:
    case OpCode::Bg:
    case OpCode::Bge:
    case OpCode::Bl:
    case OpCode::Ble:
        if (count != 1) fail(1);
        break;
    default:
        if (count != 3) fail(3);
        break;
    }
}

bool isValidLabel(const std::string& label) {
    if (label.empty()) {
        return false;
    }

    const auto first = static_cast<unsigned char>(label.front());
    if (!std::isalpha(first) && label.front() != '_') {
        return false;
    }

    return std::all_of(label.begin(), label.end(), [](unsigned char ch) {
        return std::isalnum(ch) || ch == '_';
    });
}

} // namespace

Operand Operand::reg(int index) {
    Operand operand;
    operand.kind = OperandKind::Register;
    operand.registerIndex = index;
    return operand;
}

Operand Operand::imm(SignedWord value) {
    Operand operand;
    operand.kind = OperandKind::Immediate;
    operand.immediate = value;
    return operand;
}

Operand Operand::labelRef(std::string name) {
    Operand operand;
    operand.kind = OperandKind::Label;
    operand.label = std::move(name);
    return operand;
}

Operand Operand::addr(AddressOperand value) {
    Operand operand;
    operand.kind = OperandKind::Address;
    operand.address = value;
    return operand;
}

std::string registerName(int index) {
    static const char* groups[] = {"g", "o", "l", "i"};

    if (index < 0 || index >= 32) {
        return "%r?";
    }

    const int group = index / 8;
    const int number = index % 8;
    return "%" + std::string(groups[group]) + std::to_string(number);
}

std::optional<int> parseRegisterName(const std::string& text) {
    const std::string cleaned = toLower(trim(text));

    if (cleaned.size() < 3 || cleaned.front() != '%') {
        return std::nullopt;
    }

    const char family = cleaned[1];
    const std::string numberText = cleaned.substr(2);

    if (!std::all_of(numberText.begin(), numberText.end(), [](unsigned char ch) {
            return std::isdigit(ch) != 0;
        })) {
        return std::nullopt;
    }

    int number = 0;
    try {
        number = std::stoi(numberText);
    } catch (const std::exception&) {
        return std::nullopt;
    }

    if (family == 'r') {
        if (number >= 0 && number < 32) {
            return number;
        }
        return std::nullopt;
    }

    if (number < 0 || number > 7) {
        return std::nullopt;
    }

    if (family == 'g') return number;
    if (family == 'o') return 8 + number;
    if (family == 'l') return 16 + number;
    if (family == 'i') return 24 + number;

    return std::nullopt;
}

std::string opcodeName(OpCode opcode) {
    switch (opcode) {
    case OpCode::Nop: return "nop";
    case OpCode::Halt: return "halt";
    case OpCode::Mov: return "mov";
    case OpCode::Add: return "add";
    case OpCode::Addcc: return "addcc";
    case OpCode::Sub: return "sub";
    case OpCode::Subcc: return "subcc";
    case OpCode::And: return "and";
    case OpCode::Andcc: return "andcc";
    case OpCode::Or: return "or";
    case OpCode::Orcc: return "orcc";
    case OpCode::Xor: return "xor";
    case OpCode::Xorcc: return "xorcc";
    case OpCode::Sll: return "sll";
    case OpCode::Srl: return "srl";
    case OpCode::Sra: return "sra";
    case OpCode::Sethi: return "sethi";
    case OpCode::Ld: return "ld";
    case OpCode::St: return "st";
    case OpCode::Cmp: return "cmp";
    case OpCode::Ba: return "ba";
    case OpCode::Bn: return "bn";
    case OpCode::Be: return "be";
    case OpCode::Bne: return "bne";
    case OpCode::Bg: return "bg";
    case OpCode::Bge: return "bge";
    case OpCode::Bl: return "bl";
    case OpCode::Ble: return "ble";
    case OpCode::Call: return "call";
    case OpCode::Jmpl: return "jmpl";
    }

    return "unknown";
}

ParseResult Parser::parse(const std::string& source) const {
    ParseResult result;
    std::istringstream input(source);
    std::string rawLine;
    std::size_t lineNumber = 0;

    while (std::getline(input, rawLine)) {
        ++lineNumber;
        std::string line = trim(removeComment(rawLine));

        if (line.empty()) {
            continue;
        }

        // Permite una o varias etiquetas antes de la instruccion:
        // etiqueta1: etiqueta2: add %g1, %g2, %g3
        while (true) {
            const std::size_t colon = line.find(':');
            if (colon == std::string::npos) {
                break;
            }

            const std::string label = toLower(trim(line.substr(0, colon)));
            if (!isValidLabel(label)) {
                result.errors.push_back("Linea " + std::to_string(lineNumber) + ": etiqueta invalida '" + label + "'.");
            } else if (result.program.labels.find(label) != result.program.labels.end()) {
                result.errors.push_back("Linea " + std::to_string(lineNumber) + ": etiqueta repetida '" + label + "'.");
            } else {
                result.program.labels[label] = result.program.instructions.size();
            }

            line = trim(line.substr(colon + 1));
            if (line.empty()) {
                break;
            }
        }

        if (line.empty()) {
            continue;
        }

        Instruction instruction = parseInstruction(line, lineNumber, result.errors);
        validateOperandCount(instruction, result.errors);
        result.program.instructions.push_back(std::move(instruction));
    }

    return result;
}

Instruction Parser::parseInstruction(const std::string& text,
                                     std::size_t lineNumber,
                                     std::vector<std::string>& errors) const {
    Instruction instruction;
    instruction.originalText = trim(text);
    instruction.lineNumber = lineNumber;

    std::istringstream stream(text);
    std::string mnemonic;
    stream >> mnemonic;

    instruction.opcode = parseOpCode(mnemonic, lineNumber, errors);

    std::string operandsText;
    std::getline(stream, operandsText);
    operandsText = trim(operandsText);

    if (!operandsText.empty()) {
        for (const auto& operandText : splitOperands(operandsText)) {
            instruction.operands.push_back(parseOperand(operandText, lineNumber, errors));
        }
    }

    return instruction;
}

} // namespace sparc
