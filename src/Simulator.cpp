#include "sparc/Simulator.hpp"

#include "sparc/Parser.hpp"

#include <algorithm>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace sparc {
namespace {

// Crea mensajes de error uniformes para problemas detectados al ejecutar.
std::runtime_error runtimeError(const Instruction& instruction, const std::string& message) {
    return std::runtime_error("Linea " + std::to_string(instruction.lineNumber) + " (" +
                              instruction.originalText + "): " + message);
}

// Interpreta una palabra de 32 bits como entero firmado sin cambiar sus bits.
SignedWord asSigned(Word value) {
    return static_cast<SignedWord>(value);
}

// Convierte un booleano a 0/1 para mostrar banderas en una sola linea.
int flag(bool value) {
    return value ? 1 : 0;
}

} // namespace

Simulator::Simulator(std::size_t memorySizeBytes)
    : m_memory(memorySizeBytes, 0) {
    reset();
}

void Simulator::loadProgram(const std::string& source) {
    Parser parser;
    ParseResult parsed = parser.parse(source);

    if (!parsed.ok()) {
        std::ostringstream message;
        message << "No se pudo cargar el programa:\n";
        for (const auto& error : parsed.errors) {
            message << "  - " << error << '\n';
        }
        throw std::runtime_error(message.str());
    }

    m_program = std::move(parsed.program);
    reset();
}

void Simulator::reset() {
    m_state = CpuState{};
    m_state.npc = 1;
    std::fill(m_memory.begin(), m_memory.end(), 0);
}

StepResult Simulator::step() {
    if (m_state.halted) {
        return {true, true, "CPU detenida."};
    }

    if (m_state.pc >= m_program.instructions.size()) {
        m_state.halted = true;
        return {true, true, "Fin del programa."};
    }

    const std::size_t currentPc = m_state.pc;
    const Instruction& instruction = m_program.instructions[currentPc];

    // Modelo pc/npc: primero se calcula el avance normal. Una rama cambia npc,
    // por lo que la instruccion en el delay slot todavia puede ejecutarse.
    m_state.pc = m_state.npc;
    m_state.npc = m_state.npc + 1;

    try {
        switch (instruction.opcode) {
        case OpCode::Nop:
            break;

        case OpCode::Halt:
            m_state.halted = true;
            break;

        case OpCode::Mov: {
            checkOperandCount(instruction, 2);
            const Word value = evalValue(instruction.operands[0]);
            writeRegister(registerOperand(instruction, 1), value);
            break;
        }

        case OpCode::Add:
        case OpCode::Addcc: {
            checkOperandCount(instruction, 3);
            const Word left = evalValue(instruction.operands[0]);
            const Word right = evalValue(instruction.operands[1]);
            const Word result = left + right;
            writeRegister(registerOperand(instruction, 2), result);
            if (instruction.opcode == OpCode::Addcc) {
                updateAddFlags(left, right, result);
            }
            break;
        }

        case OpCode::Sub:
        case OpCode::Subcc: {
            checkOperandCount(instruction, 3);
            const Word left = evalValue(instruction.operands[0]);
            const Word right = evalValue(instruction.operands[1]);
            const Word result = left - right;
            writeRegister(registerOperand(instruction, 2), result);
            if (instruction.opcode == OpCode::Subcc) {
                updateSubFlags(left, right, result);
            }
            break;
        }

        case OpCode::And:
        case OpCode::Andcc:
        case OpCode::Or:
        case OpCode::Orcc:
        case OpCode::Xor:
        case OpCode::Xorcc: {
            checkOperandCount(instruction, 3);
            const Word left = evalValue(instruction.operands[0]);
            const Word right = evalValue(instruction.operands[1]);
            Word result = 0;

            if (instruction.opcode == OpCode::And || instruction.opcode == OpCode::Andcc) {
                result = left & right;
            } else if (instruction.opcode == OpCode::Or || instruction.opcode == OpCode::Orcc) {
                result = left | right;
            } else {
                result = left ^ right;
            }

            writeRegister(registerOperand(instruction, 2), result);

            if (instruction.opcode == OpCode::Andcc ||
                instruction.opcode == OpCode::Orcc ||
                instruction.opcode == OpCode::Xorcc) {
                updateLogicFlags(result);
            }
            break;
        }

        case OpCode::Sll:
        case OpCode::Srl:
        case OpCode::Sra: {
            checkOperandCount(instruction, 3);
            const Word value = evalValue(instruction.operands[0]);
            const Word shift = evalValue(instruction.operands[1]) & 0x1fU;
            Word result = 0;

            if (instruction.opcode == OpCode::Sll) {
                result = value << shift;
            } else if (instruction.opcode == OpCode::Srl) {
                result = value >> shift;
            } else {
                result = static_cast<Word>(asSigned(value) >> shift);
            }

            writeRegister(registerOperand(instruction, 2), result);
            break;
        }

        case OpCode::Sethi: {
            checkOperandCount(instruction, 2);
            const Word imm22 = evalValue(instruction.operands[0]) & 0x003fffffU;
            writeRegister(registerOperand(instruction, 1), imm22 << 10);
            break;
        }

        case OpCode::Ld: {
            checkOperandCount(instruction, 2);
            const std::size_t address = evalAddress(addressOperand(instruction, 0));
            const Word value = getMemoryWord(address);
            writeRegister(registerOperand(instruction, 1), value);
            break;
        }

        case OpCode::St: {
            checkOperandCount(instruction, 2);
            const Word value = evalValue(instruction.operands[0]);
            const std::size_t address = evalAddress(addressOperand(instruction, 1));
            setMemoryWord(address, value);
            break;
        }

        case OpCode::Cmp: {
            checkOperandCount(instruction, 2);
            const Word left = evalValue(instruction.operands[0]);
            const Word right = evalValue(instruction.operands[1]);
            updateSubFlags(left, right, left - right);
            break;
        }

        case OpCode::Ba:
        case OpCode::Bn:
        case OpCode::Be:
        case OpCode::Bne:
        case OpCode::Bg:
        case OpCode::Bge:
        case OpCode::Bl:
        case OpCode::Ble: {
            checkOperandCount(instruction, 1);
            if (branchCondition(instruction.opcode)) {
                branchTo(resolveLabel(instruction.operands[0]));
            }
            break;
        }

        case OpCode::Call: {
            checkOperandCount(instruction, 1);
            writeRegister(15, static_cast<Word>(currentPc + 2)); // %o7 recibe retorno despues del delay slot.
            branchTo(resolveLabel(instruction.operands[0]));
            break;
        }

        case OpCode::Jmpl: {
            checkOperandCount(instruction, 2);
            const std::size_t target = evalAddress(addressOperand(instruction, 0));
            writeRegister(registerOperand(instruction, 1), static_cast<Word>(currentPc + 2));
            branchTo(target);
            break;
        }
        }
    } catch (const std::exception& error) {
        m_state.halted = true;
        return {false, true, error.what()};
    }

    std::ostringstream trace;
    trace << "pc=" << currentPc << "  " << instruction.originalText;
    if (m_state.halted) {
        trace << "  -> halt";
    }

    return {true, m_state.halted, trace.str()};
}

std::vector<StepResult> Simulator::run(std::size_t maxSteps) {
    std::vector<StepResult> results;

    for (std::size_t stepIndex = 0; stepIndex < maxSteps; ++stepIndex) {
        StepResult result = step();
        results.push_back(result);

        if (!result.ok || result.halted) {
            return results;
        }
    }

    m_state.halted = true;
    results.push_back({false, true, "Limite de pasos alcanzado; posible ciclo infinito."});
    return results;
}

const CpuState& Simulator::state() const {
    return m_state;
}

const Program& Simulator::program() const {
    return m_program;
}

const std::vector<std::uint8_t>& Simulator::memory() const {
    return m_memory;
}

void Simulator::setRegister(int index, Word value) {
    writeRegister(index, value);
}

Word Simulator::getRegister(int index) const {
    return readRegister(index);
}

void Simulator::setMemoryWord(std::size_t address, Word value) {
    if (address % 4 != 0) {
        throw std::runtime_error("Direccion de memoria no alineada: " + std::to_string(address));
    }

    if (m_memory.size() < 4 || address > m_memory.size() - 4) {
        throw std::runtime_error("Direccion de memoria fuera de rango: " + std::to_string(address));
    }

    // SPARC es big-endian. Guardamos el byte mas significativo primero.
    m_memory[address] = static_cast<std::uint8_t>((value >> 24) & 0xffU);
    m_memory[address + 1] = static_cast<std::uint8_t>((value >> 16) & 0xffU);
    m_memory[address + 2] = static_cast<std::uint8_t>((value >> 8) & 0xffU);
    m_memory[address + 3] = static_cast<std::uint8_t>(value & 0xffU);
}

Word Simulator::getMemoryWord(std::size_t address) const {
    if (address % 4 != 0) {
        throw std::runtime_error("Direccion de memoria no alineada: " + std::to_string(address));
    }

    if (m_memory.size() < 4 || address > m_memory.size() - 4) {
        throw std::runtime_error("Direccion de memoria fuera de rango: " + std::to_string(address));
    }

    return (static_cast<Word>(m_memory[address]) << 24) |
           (static_cast<Word>(m_memory[address + 1]) << 16) |
           (static_cast<Word>(m_memory[address + 2]) << 8) |
           static_cast<Word>(m_memory[address + 3]);
}

std::string Simulator::formatRegisters() const {
    std::ostringstream out;
    out << "PC=" << m_state.pc << "  nPC=" << m_state.npc
        << "  N=" << flag(m_state.icc.negative)
        << " Z=" << flag(m_state.icc.zero)
        << " V=" << flag(m_state.icc.overflow)
        << " C=" << flag(m_state.icc.carry)
        << "\n\n";

    for (int row = 0; row < 8; ++row) {
        for (int group = 0; group < 4; ++group) {
            const int index = group * 8 + row;
            out << std::left << std::setw(4) << registerName(index)
                << "=0x" << std::right << std::hex << std::setw(8) << std::setfill('0')
                << readRegister(index) << std::dec << std::setfill(' ') << "  ";
        }
        out << '\n';
    }

    return out.str();
}

std::string Simulator::formatMemory(std::size_t startAddress, std::size_t words) const {
    std::ostringstream out;

    for (std::size_t index = 0; index < words; ++index) {
        const std::size_t address = startAddress + index * 4;
        if (m_memory.size() < 4 || address > m_memory.size() - 4) {
            break;
        }

        out << "[" << std::setw(4) << address << "] 0x"
            << std::hex << std::setw(8) << std::setfill('0') << getMemoryWord(address)
            << std::dec << std::setfill(' ') << '\n';
    }

    return out.str();
}

Word Simulator::readRegister(int index) const {
    if (index < 0 || index >= static_cast<int>(m_state.registers.size())) {
        throw std::runtime_error("Registro fuera de rango: " + std::to_string(index));
    }

    return index == 0 ? 0 : m_state.registers[static_cast<std::size_t>(index)];
}

void Simulator::writeRegister(int index, Word value) {
    if (index < 0 || index >= static_cast<int>(m_state.registers.size())) {
        throw std::runtime_error("Registro fuera de rango: " + std::to_string(index));
    }

    // %g0 siempre lee como cero y descarta escrituras.
    if (index != 0) {
        m_state.registers[static_cast<std::size_t>(index)] = value;
    }
}

Word Simulator::evalValue(const Operand& operand) const {
    if (operand.kind == OperandKind::Register) {
        return readRegister(operand.registerIndex);
    }

    if (operand.kind == OperandKind::Immediate) {
        return static_cast<Word>(operand.immediate);
    }

    throw std::runtime_error("Se esperaba registro o inmediato.");
}

std::size_t Simulator::evalAddress(const AddressOperand& address) const {
    const Word base = readRegister(address.baseRegister);
    const SignedWord offset = address.hasOffsetRegister
        ? static_cast<SignedWord>(readRegister(address.offsetRegister))
        : address.immediateOffset;

    return static_cast<std::size_t>(static_cast<SignedWord>(base) + offset);
}

std::size_t Simulator::resolveLabel(const Operand& operand) const {
    if (operand.kind == OperandKind::Immediate) {
        return static_cast<std::size_t>(operand.immediate);
    }

    if (operand.kind != OperandKind::Label) {
        throw std::runtime_error("Se esperaba etiqueta o indice de instruccion.");
    }

    const auto found = m_program.labels.find(operand.label);
    if (found == m_program.labels.end()) {
        throw std::runtime_error("Etiqueta no encontrada: " + operand.label);
    }

    return found->second;
}

int Simulator::registerOperand(const Instruction& instruction, std::size_t operandIndex) const {
    if (operandIndex >= instruction.operands.size() ||
        instruction.operands[operandIndex].kind != OperandKind::Register) {
        throw runtimeError(instruction, "se esperaba un registro en el operando " +
                                        std::to_string(operandIndex + 1) + ".");
    }

    return instruction.operands[operandIndex].registerIndex;
}

const AddressOperand& Simulator::addressOperand(const Instruction& instruction, std::size_t operandIndex) const {
    if (operandIndex >= instruction.operands.size() ||
        instruction.operands[operandIndex].kind != OperandKind::Address) {
        throw runtimeError(instruction, "se esperaba una direccion en el operando " +
                                        std::to_string(operandIndex + 1) + ".");
    }

    return instruction.operands[operandIndex].address;
}

void Simulator::updateLogicFlags(Word result) {
    m_state.icc.negative = (result & 0x80000000U) != 0;
    m_state.icc.zero = result == 0;
    m_state.icc.overflow = false;
    m_state.icc.carry = false;
}

void Simulator::updateAddFlags(Word left, Word right, Word result) {
    updateLogicFlags(result);
    m_state.icc.carry = static_cast<std::uint64_t>(left) + static_cast<std::uint64_t>(right) >
                        std::numeric_limits<Word>::max();

    const bool leftNegative = (left & 0x80000000U) != 0;
    const bool rightNegative = (right & 0x80000000U) != 0;
    const bool resultNegative = (result & 0x80000000U) != 0;
    m_state.icc.overflow = leftNegative == rightNegative && resultNegative != leftNegative;
}

void Simulator::updateSubFlags(Word left, Word right, Word result) {
    updateLogicFlags(result);
    m_state.icc.carry = left < right;

    const bool leftNegative = (left & 0x80000000U) != 0;
    const bool rightNegative = (right & 0x80000000U) != 0;
    const bool resultNegative = (result & 0x80000000U) != 0;
    m_state.icc.overflow = leftNegative != rightNegative && resultNegative != leftNegative;
}

bool Simulator::branchCondition(OpCode opcode) const {
    const bool n = m_state.icc.negative;
    const bool z = m_state.icc.zero;
    const bool v = m_state.icc.overflow;

    switch (opcode) {
    case OpCode::Ba: return true;
    case OpCode::Bn: return false;
    case OpCode::Be: return z;
    case OpCode::Bne: return !z;
    case OpCode::Bg: return !z && (n == v);
    case OpCode::Bge: return n == v;
    case OpCode::Bl: return n != v;
    case OpCode::Ble: return z || (n != v);
    default: return false;
    }
}

void Simulator::branchTo(std::size_t target) {
    if (target >= m_program.instructions.size()) {
        throw std::runtime_error("Destino de salto fuera de programa: " + std::to_string(target));
    }

    m_state.npc = target;
}

void Simulator::checkOperandCount(const Instruction& instruction, std::size_t expected) const {
    if (instruction.operands.size() != expected) {
        throw runtimeError(instruction, "numero de operandos invalido.");
    }
}

} // namespace sparc
