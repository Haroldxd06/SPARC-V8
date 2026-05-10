#include "sparc/Simulator.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

// Lee un archivo completo a string para pasarlo directamente al parser.
std::string readFile(const std::string& path) {
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("No se pudo abrir el archivo: " + path);
    }

    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

// Convierte numeros escritos por el usuario en decimal o hexadecimal.
sparc::Word parseWord(const std::string& text) {
    std::size_t used = 0;
    const unsigned long value = std::stoul(text, &used, 0);
    if (used != text.size()) {
        throw std::runtime_error("Numero invalido: " + text);
    }
    return static_cast<sparc::Word>(value);
}

void printHelp() {
    std::cout
        << "Simulador SPARC V8\n"
        << "Uso:\n"
        << "  sparc_cli --run archivo.s\n"
        << "  sparc_cli --step archivo.s\n"
        << "  sparc_cli\n\n"
        << "Comandos interactivos:\n"
        << "  program          Escribir programa hasta una linea .end\n"
        << "  load <ruta>      Cargar programa desde archivo\n"
        << "  run              Ejecutar hasta halt o fin\n"
        << "  step             Ejecutar una instruccion\n"
        << "  regs             Mostrar registros y banderas\n"
        << "  set <reg> <val>  Cambiar registro, ejemplo: set %g1 10\n"
        << "  poke <dir> <val> Escribir palabra de memoria\n"
        << "  mem <dir> <n>    Mostrar n palabras de memoria\n"
        << "  reset            Reiniciar CPU y memoria\n"
        << "  help             Mostrar esta ayuda\n"
        << "  quit             Salir\n";
}

void printRunResults(const std::vector<sparc::StepResult>& results) {
    for (const auto& result : results) {
        std::cout << (result.ok ? "OK  " : "ERR ") << result.message << '\n';
    }
}

// Permite escribir un programa desde consola sin crear archivo.
std::string readProgramFromConsole() {
    std::cout << "Escribe el programa. Termina con una linea .end\n";

    std::ostringstream source;
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line == ".end") {
            break;
        }
        source << line << '\n';
    }

    return source.str();
}

void interactiveShell() {
    sparc::Simulator simulator;
    std::string currentSource;

    printHelp();

    for (;;) {
        std::cout << "\nsparc> ";

        std::string line;
        if (!std::getline(std::cin, line)) {
            break;
        }

        std::istringstream command(line);
        std::string name;
        command >> name;

        try {
            if (name.empty()) {
                continue;
            } else if (name == "quit" || name == "exit") {
                break;
            } else if (name == "help") {
                printHelp();
            } else if (name == "program") {
                currentSource = readProgramFromConsole();
                simulator.loadProgram(currentSource);
                std::cout << "Programa cargado con " << simulator.program().instructions.size() << " instrucciones.\n";
            } else if (name == "load") {
                std::string path;
                command >> path;
                currentSource = readFile(path);
                simulator.loadProgram(currentSource);
                std::cout << "Programa cargado con " << simulator.program().instructions.size() << " instrucciones.\n";
            } else if (name == "run") {
                printRunResults(simulator.run());
                std::cout << simulator.formatRegisters();
            } else if (name == "step") {
                const auto result = simulator.step();
                std::cout << (result.ok ? "OK  " : "ERR ") << result.message << '\n';
                std::cout << simulator.formatRegisters();
            } else if (name == "regs") {
                std::cout << simulator.formatRegisters();
            } else if (name == "set") {
                std::string registerText;
                std::string valueText;
                command >> registerText >> valueText;
                const auto reg = sparc::parseRegisterName(registerText);
                if (!reg.has_value()) {
                    throw std::runtime_error("Registro invalido: " + registerText);
                }
                simulator.setRegister(*reg, parseWord(valueText));
            } else if (name == "poke") {
                std::string addressText;
                std::string valueText;
                command >> addressText >> valueText;
                simulator.setMemoryWord(parseWord(addressText), parseWord(valueText));
            } else if (name == "mem") {
                std::string addressText;
                std::string wordsText;
                command >> addressText >> wordsText;
                const std::size_t words = wordsText.empty() ? 8 : static_cast<std::size_t>(parseWord(wordsText));
                std::cout << simulator.formatMemory(parseWord(addressText), words);
            } else if (name == "reset") {
                simulator.reset();
                std::cout << "CPU y memoria reiniciadas.\n";
            } else {
                std::cout << "Comando desconocido. Usa help.\n";
            }
        } catch (const std::exception& error) {
            std::cout << "Error: " << error.what() << '\n';
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 1) {
            interactiveShell();
            return 0;
        }

        const std::string option = argv[1];
        if (option == "--help" || option == "-h") {
            printHelp();
            return 0;
        }

        if (argc < 3) {
            printHelp();
            return 1;
        }

        sparc::Simulator simulator;
        simulator.loadProgram(readFile(argv[2]));

        if (option == "--run") {
            printRunResults(simulator.run());
            std::cout << '\n' << simulator.formatRegisters();
            std::cout << "\nMemoria desde 0:\n" << simulator.formatMemory(0, 8);
            return 0;
        }

        if (option == "--step") {
            const auto result = simulator.step();
            std::cout << (result.ok ? "OK  " : "ERR ") << result.message << "\n\n";
            std::cout << simulator.formatRegisters();
            return result.ok ? 0 : 1;
        }

        printHelp();
        return 1;
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }
}
