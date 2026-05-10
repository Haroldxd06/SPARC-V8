#pragma once

#include "sparc/Instruction.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace sparc {

// Estado visible de la CPU simulada. Los registros son los 32 registros
// enteros visibles de SPARC: g, o, l, i. Este modelo no implementa ventanas
// rotativas de registros todavia.
struct CpuState {
    std::array<Word, 32> registers{};
    ConditionCodes icc{};
    std::size_t pc = 0;
    std::size_t npc = 1;
    bool halted = false;
};

// Resultado de ejecutar una instruccion o una corrida completa.
struct StepResult {
    bool ok = true;
    bool halted = false;
    std::string message;
};

// Motor de simulacion. Contiene el programa, la memoria y la CPU. La CLI y la
// GUI usan esta misma clase para evitar duplicar reglas de ejecucion.
class Simulator {
public:
    explicit Simulator(std::size_t memorySizeBytes = 4096);

    void loadProgram(const std::string& source);
    void reset();

    StepResult step();
    std::vector<StepResult> run(std::size_t maxSteps = 1000);

    const CpuState& state() const;
    const Program& program() const;
    const std::vector<std::uint8_t>& memory() const;

    void setRegister(int index, Word value);
    Word getRegister(int index) const;

    void setMemoryWord(std::size_t address, Word value);
    Word getMemoryWord(std::size_t address) const;

    std::string formatRegisters() const;
    std::string formatMemory(std::size_t startAddress, std::size_t words) const;

private:
    Program m_program;
    CpuState m_state;
    std::vector<std::uint8_t> m_memory;

    Word readRegister(int index) const;
    void writeRegister(int index, Word value);

    Word evalValue(const Operand& operand) const;
    std::size_t evalAddress(const AddressOperand& address) const;
    std::size_t resolveLabel(const Operand& operand) const;
    int registerOperand(const Instruction& instruction, std::size_t operandIndex) const;
    const AddressOperand& addressOperand(const Instruction& instruction, std::size_t operandIndex) const;

    void updateLogicFlags(Word result);
    void updateAddFlags(Word left, Word right, Word result);
    void updateSubFlags(Word left, Word right, Word result);

    bool branchCondition(OpCode opcode) const;
    void branchTo(std::size_t target);
    void checkOperandCount(const Instruction& instruction, std::size_t expected) const;
};

} // namespace sparc
