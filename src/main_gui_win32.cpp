#ifdef _WIN32

#include "sparc/Simulator.hpp"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

constexpr int IdProgramEdit = 1001;
constexpr int IdInitialEdit = 1002;
constexpr int IdTraceEdit = 1003;
constexpr int IdRegistersEdit = 1004;
constexpr int IdRunButton = 2001;
constexpr int IdStepButton = 2002;
constexpr int IdResetButton = 2003;
constexpr int IdExampleButton = 2004;

sparc::Simulator gSimulator;
bool gProgramLoaded = false;

HWND gProgramEdit = nullptr;
HWND gInitialEdit = nullptr;
HWND gTraceEdit = nullptr;
HWND gRegistersEdit = nullptr;
HWND gRunButton = nullptr;
HWND gStepButton = nullptr;
HWND gResetButton = nullptr;
HWND gExampleButton = nullptr;
HWND gProgramLabel = nullptr;
HWND gInitialLabel = nullptr;
HWND gTraceLabel = nullptr;
HWND gRegistersLabel = nullptr;

const char* kDefaultProgram =
    "! Suma dos valores y guarda el resultado en memoria[0]\r\n"
    "inicio:\r\n"
    "    mov 5, %g1\r\n"
    "    mov 7, %g2\r\n"
    "    addcc %g1, %g2, %g3\r\n"
    "    st %g3, [%g0 + 0]\r\n"
    "    halt\r\n";

const char* kDefaultInitialValues =
    "! Valores iniciales opcionales\r\n"
    "! %g1 = 10\r\n"
    "! mem[4] = 123\r\n";

std::string getWindowText(HWND hwnd) {
    const int length = GetWindowTextLengthA(hwnd);
    std::vector<char> buffer(static_cast<std::size_t>(length) + 1, '\0');
    GetWindowTextA(hwnd, buffer.data(), length + 1);
    return std::string(buffer.data());
}

void setWindowText(HWND hwnd, const std::string& text) {
    SetWindowTextA(hwnd, text.c_str());
}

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

std::string removeComment(const std::string& line) {
    const std::size_t bang = line.find('!');
    const std::size_t hash = line.find('#');
    const std::size_t cut = std::min(bang == std::string::npos ? line.size() : bang,
                                     hash == std::string::npos ? line.size() : hash);
    return line.substr(0, cut);
}

sparc::Word parseWord(const std::string& text) {
    std::size_t used = 0;
    const unsigned long value = std::stoul(trim(text), &used, 0);
    if (used != trim(text).size()) {
        throw std::runtime_error("Numero invalido: " + text);
    }
    return static_cast<sparc::Word>(value);
}

// Aplica valores iniciales escritos como "%g1 = 5" o "mem[0] = 123".
void applyInitialValues() {
    std::istringstream input(getWindowText(gInitialEdit));
    std::string line;

    while (std::getline(input, line)) {
        line = trim(removeComment(line));
        if (line.empty()) {
            continue;
        }

        const std::size_t equals = line.find('=');
        if (equals == std::string::npos) {
            throw std::runtime_error("Valor inicial sin '=': " + line);
        }

        const std::string left = trim(line.substr(0, equals));
        const std::string right = trim(line.substr(equals + 1));

        if (!left.empty() && left.rfind("mem[", 0) == 0 && left.back() == ']') {
            const std::string addressText = left.substr(4, left.size() - 5);
            gSimulator.setMemoryWord(parseWord(addressText), parseWord(right));
            continue;
        }

        const auto reg = sparc::parseRegisterName(left);
        if (!reg.has_value()) {
            throw std::runtime_error("Destino inicial invalido: " + left);
        }

        gSimulator.setRegister(*reg, parseWord(right));
    }
}

void loadProgramFromEditor() {
    gSimulator.loadProgram(getWindowText(gProgramEdit));
    applyInitialValues();
    gProgramLoaded = true;
}

void appendTrace(const std::string& text) {
    const std::string current = getWindowText(gTraceEdit);
    setWindowText(gTraceEdit, current + text);
}

void refreshStateViews() {
    std::ostringstream registers;
    registers << gSimulator.formatRegisters() << "\r\nMemoria desde 0:\r\n" << gSimulator.formatMemory(0, 12);
    setWindowText(gRegistersEdit, registers.str());
}

void showError(const std::string& message) {
    MessageBoxA(nullptr, message.c_str(), "Simulador SPARC V8", MB_ICONERROR | MB_OK);
}

void runProgram() {
    try {
        loadProgramFromEditor();
        setWindowText(gTraceEdit, "");

        for (const auto& result : gSimulator.run()) {
            appendTrace(std::string(result.ok ? "OK  " : "ERR ") + result.message + "\r\n");
        }

        refreshStateViews();
    } catch (const std::exception& error) {
        showError(error.what());
    }
}

void stepProgram() {
    try {
        if (!gProgramLoaded) {
            loadProgramFromEditor();
            setWindowText(gTraceEdit, "");
        }

        const auto result = gSimulator.step();
        appendTrace(std::string(result.ok ? "OK  " : "ERR ") + result.message + "\r\n");
        refreshStateViews();
    } catch (const std::exception& error) {
        showError(error.what());
    }
}

void resetProgram() {
    try {
        loadProgramFromEditor();
        setWindowText(gTraceEdit, "Programa reiniciado.\r\n");
        refreshStateViews();
    } catch (const std::exception& error) {
        showError(error.what());
    }
}

HWND createLabel(HWND parent, const char* text, int x, int y, int w, int h) {
    return CreateWindowExA(0, "STATIC", text, WS_CHILD | WS_VISIBLE,
                           x, y, w, h, parent, nullptr, GetModuleHandleA(nullptr), nullptr);
}

HWND createEdit(HWND parent, int id, const char* text) {
    return CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", text,
                           WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE |
                               ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN,
                           0, 0, 100, 100, parent, reinterpret_cast<HMENU>(id),
                           GetModuleHandleA(nullptr), nullptr);
}

HWND createButton(HWND parent, int id, const char* text) {
    return CreateWindowExA(0, "BUTTON", text, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                           0, 0, 100, 28, parent, reinterpret_cast<HMENU>(id),
                           GetModuleHandleA(nullptr), nullptr);
}

void layoutControls(HWND hwnd) {
    RECT rect{};
    GetClientRect(hwnd, &rect);

    const int margin = 12;
    const int buttonHeight = 30;
    const int labelHeight = 18;
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    const int leftWidth = std::max(360, width / 2 - margin);
    const int rightX = margin + leftWidth + margin;
    const int rightWidth = std::max(260, width - rightX - margin);
    const int editorTop = margin + labelHeight;
    const int initialHeight = std::max(90, height / 5);
    const int buttonsTop = height - margin - buttonHeight;
    const int editorHeight = buttonsTop - editorTop - margin - labelHeight - initialHeight - margin;
    const int initialTop = editorTop + editorHeight + margin + labelHeight;
    const int rightHalf = std::max(100, (height - margin * 3 - labelHeight * 2) / 2);

    MoveWindow(gProgramLabel, margin, margin, leftWidth, labelHeight, TRUE);
    MoveWindow(gInitialLabel, margin, initialTop - labelHeight, leftWidth, labelHeight, TRUE);
    MoveWindow(gTraceLabel, rightX, margin, rightWidth, labelHeight, TRUE);
    MoveWindow(gRegistersLabel, rightX, editorTop + rightHalf + margin, rightWidth, labelHeight, TRUE);

    MoveWindow(gProgramEdit, margin, editorTop, leftWidth, std::max(80, editorHeight), TRUE);
    MoveWindow(gInitialEdit, margin, initialTop, leftWidth, initialHeight, TRUE);

    MoveWindow(gRunButton, margin, buttonsTop, 90, buttonHeight, TRUE);
    MoveWindow(gStepButton, margin + 98, buttonsTop, 90, buttonHeight, TRUE);
    MoveWindow(gResetButton, margin + 196, buttonsTop, 90, buttonHeight, TRUE);
    MoveWindow(gExampleButton, margin + 294, buttonsTop, 110, buttonHeight, TRUE);

    MoveWindow(gTraceEdit, rightX, editorTop, rightWidth, rightHalf, TRUE);
    MoveWindow(gRegistersEdit, rightX, editorTop + rightHalf + margin + labelHeight,
               rightWidth,
               std::max(100, height - (editorTop + rightHalf + margin + labelHeight) - margin),
               TRUE);
}

LRESULT CALLBACK windowProcedure(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_CREATE:
        gProgramLabel = createLabel(hwnd, "Programa SPARC V8", 12, 8, 200, 18);
        gInitialLabel = createLabel(hwnd, "Valores iniciales", 12, 0, 200, 18);
        gTraceLabel = createLabel(hwnd, "Traza", 0, 8, 100, 18);
        gRegistersLabel = createLabel(hwnd, "Registros y memoria", 0, 0, 200, 18);

        gProgramEdit = createEdit(hwnd, IdProgramEdit, kDefaultProgram);
        gInitialEdit = createEdit(hwnd, IdInitialEdit, kDefaultInitialValues);
        gTraceEdit = createEdit(hwnd, IdTraceEdit, "");
        gRegistersEdit = createEdit(hwnd, IdRegistersEdit, "");
        gRunButton = createButton(hwnd, IdRunButton, "Ejecutar");
        gStepButton = createButton(hwnd, IdStepButton, "Paso");
        gResetButton = createButton(hwnd, IdResetButton, "Reiniciar");
        gExampleButton = createButton(hwnd, IdExampleButton, "Ejemplo");

        resetProgram();
        return 0;

    case WM_SIZE:
        layoutControls(hwnd);
        return 0;

    case WM_COMMAND:
        if ((LOWORD(wParam) == IdProgramEdit || LOWORD(wParam) == IdInitialEdit) &&
            HIWORD(wParam) == EN_CHANGE) {
            gProgramLoaded = false;
            return 0;
        }

        switch (LOWORD(wParam)) {
        case IdRunButton:
            runProgram();
            return 0;
        case IdStepButton:
            stepProgram();
            return 0;
        case IdResetButton:
            resetProgram();
            return 0;
        case IdExampleButton:
            setWindowText(gProgramEdit, kDefaultProgram);
            setWindowText(gInitialEdit, kDefaultInitialValues);
            resetProgram();
            return 0;
        default:
            break;
        }
        break;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;

    default:
        break;
    }

    return DefWindowProcA(hwnd, message, wParam, lParam);
}

} // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int showCommand) {
    const char* className = "SPARCV8SimulatorWindow";

    WNDCLASSEXA windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = windowProcedure;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    windowClass.lpszClassName = className;

    if (!RegisterClassExA(&windowClass)) {
        MessageBoxA(nullptr, "No se pudo registrar la ventana.", "Simulador SPARC V8", MB_ICONERROR | MB_OK);
        return 1;
    }

    HWND hwnd = CreateWindowExA(0, className, "Simulador de instrucciones SPARC V8",
                                WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                980, 680, nullptr, nullptr, instance, nullptr);

    if (!hwnd) {
        MessageBoxA(nullptr, "No se pudo crear la ventana.", "Simulador SPARC V8", MB_ICONERROR | MB_OK);
        return 1;
    }

    ShowWindow(hwnd, showCommand);
    UpdateWindow(hwnd);

    MSG message{};
    while (GetMessageA(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }

    return static_cast<int>(message.wParam);
}

#endif
