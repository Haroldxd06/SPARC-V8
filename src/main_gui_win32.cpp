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

// Paleta "HUD": base oscura neutra con acentos electricos. Los controles
// siguen siendo Win32 puro, pero se dibujan con GDI para verse mas actuales.
constexpr COLORREF kBackground = RGB(7, 10, 12);
constexpr COLORREF kHeader = RGB(14, 18, 20);
constexpr COLORREF kPanel = RGB(15, 20, 22);
constexpr COLORREF kPanelAlt = RGB(12, 17, 19);
constexpr COLORREF kEditor = RGB(5, 10, 12);
constexpr COLORREF kBorder = RGB(47, 67, 68);
constexpr COLORREF kBorderDim = RGB(29, 42, 44);
constexpr COLORREF kText = RGB(220, 236, 232);
constexpr COLORREF kMutedText = RGB(126, 151, 151);
constexpr COLORREF kCyan = RGB(0, 214, 222);
constexpr COLORREF kGreen = RGB(91, 232, 161);
constexpr COLORREF kAmber = RGB(245, 183, 89);
constexpr COLORREF kButton = RGB(18, 27, 29);
constexpr COLORREF kButtonPressed = RGB(32, 48, 50);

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
HWND gTitleLabel = nullptr;
HWND gSubtitleLabel = nullptr;
HWND gStatusLabel = nullptr;
HWND gProgramLabel = nullptr;
HWND gInitialLabel = nullptr;
HWND gTraceLabel = nullptr;
HWND gRegistersLabel = nullptr;

HFONT gTitleFont = nullptr;
HFONT gUiFont = nullptr;
HFONT gSmallFont = nullptr;
HFONT gCodeFont = nullptr;
HBRUSH gBackgroundBrush = nullptr;
HBRUSH gEditorBrush = nullptr;
HBRUSH gPanelBrush = nullptr;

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

struct UiLayout {
    RECT title{};
    RECT subtitle{};
    RECT status{};
    RECT programPanel{};
    RECT initialPanel{};
    RECT tracePanel{};
    RECT registersPanel{};
    RECT programLabel{};
    RECT initialLabel{};
    RECT traceLabel{};
    RECT registersLabel{};
    RECT programEdit{};
    RECT initialEdit{};
    RECT traceEdit{};
    RECT registersEdit{};
    RECT runButton{};
    RECT stepButton{};
    RECT resetButton{};
    RECT exampleButton{};
};

RECT makeRect(int x, int y, int width, int height) {
    return RECT{x, y, x + width, y + height};
}

int rectWidth(const RECT& rect) {
    return rect.right - rect.left;
}

int rectHeight(const RECT& rect) {
    return rect.bottom - rect.top;
}

UiLayout calculateLayout(HWND hwnd) {
    RECT client{};
    GetClientRect(hwnd, &client);

    const int width = std::max(920, rectWidth(client));
    const int height = std::max(620, rectHeight(client));
    const int margin = 18;
    const int gap = 14;
    const int headerHeight = 78;
    const int labelHeight = 22;
    const int buttonHeight = 38;
    const int buttonWidth = 116;
    const int contentTop = headerHeight + margin;
    const int buttonTop = height - margin - buttonHeight;
    const int contentBottom = buttonTop - gap;
    const int contentHeight = std::max(360, contentBottom - contentTop);
    const int leftWidth = std::max(420, (width - margin * 3) * 53 / 100);
    const int rightX = margin + leftWidth + gap;
    const int rightWidth = std::max(320, width - rightX - margin);
    const int initialHeight = std::max(118, contentHeight / 5);
    const int programHeight = std::max(220, contentHeight - initialHeight - gap);
    const int traceHeight = std::max(180, (contentHeight - gap) / 2);
    const int registersHeight = std::max(160, contentHeight - traceHeight - gap);

    UiLayout layout;
    layout.title = makeRect(margin, 14, 360, 28);
    layout.subtitle = makeRect(margin + 2, 45, 420, 20);
    layout.status = makeRect(width - margin - 300, 28, 300, 22);

    layout.programPanel = makeRect(margin, contentTop, leftWidth, programHeight);
    layout.initialPanel = makeRect(margin, contentTop + programHeight + gap, leftWidth, initialHeight);
    layout.tracePanel = makeRect(rightX, contentTop, rightWidth, traceHeight);
    layout.registersPanel = makeRect(rightX, contentTop + traceHeight + gap, rightWidth, registersHeight);

    auto labelIn = [&](const RECT& panel) {
        return makeRect(panel.left + 14, panel.top + 10, rectWidth(panel) - 28, labelHeight);
    };
    auto editIn = [&](const RECT& panel) {
        return makeRect(panel.left + 12, panel.top + 38, rectWidth(panel) - 24, rectHeight(panel) - 50);
    };

    layout.programLabel = labelIn(layout.programPanel);
    layout.initialLabel = labelIn(layout.initialPanel);
    layout.traceLabel = labelIn(layout.tracePanel);
    layout.registersLabel = labelIn(layout.registersPanel);
    layout.programEdit = editIn(layout.programPanel);
    layout.initialEdit = editIn(layout.initialPanel);
    layout.traceEdit = editIn(layout.tracePanel);
    layout.registersEdit = editIn(layout.registersPanel);

    layout.runButton = makeRect(margin, buttonTop, buttonWidth, buttonHeight);
    layout.stepButton = makeRect(margin + buttonWidth + 10, buttonTop, buttonWidth, buttonHeight);
    layout.resetButton = makeRect(margin + (buttonWidth + 10) * 2, buttonTop, buttonWidth, buttonHeight);
    layout.exampleButton = makeRect(margin + (buttonWidth + 10) * 3, buttonTop, buttonWidth, buttonHeight);

    return layout;
}

std::string getWindowText(HWND hwnd) {
    const int length = GetWindowTextLengthA(hwnd);
    std::vector<char> buffer(static_cast<std::size_t>(length) + 1, '\0');
    GetWindowTextA(hwnd, buffer.data(), length + 1);
    return std::string(buffer.data());
}

void setWindowText(HWND hwnd, const std::string& text) {
    SetWindowTextA(hwnd, text.c_str());
}

void setStatus(const std::string& text) {
    if (gStatusLabel) {
        setWindowText(gStatusLabel, text);
    }
}

void setFont(HWND hwnd, HFONT font) {
    SendMessageA(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
}

void createGdiResources() {
    gTitleFont = CreateFontA(-24, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, ANSI_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH | FF_SWISS, "Segoe UI");
    gUiFont = CreateFontA(-15, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, ANSI_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH | FF_SWISS, "Segoe UI");
    gSmallFont = CreateFontA(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, ANSI_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH | FF_SWISS, "Segoe UI");
    gCodeFont = CreateFontA(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, ANSI_CHARSET,
                            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                            FIXED_PITCH | FF_MODERN, "Consolas");

    gBackgroundBrush = CreateSolidBrush(kBackground);
    gEditorBrush = CreateSolidBrush(kEditor);
    gPanelBrush = CreateSolidBrush(kPanel);
}

void deleteGdiResources() {
    DeleteObject(gTitleFont);
    DeleteObject(gUiFont);
    DeleteObject(gSmallFont);
    DeleteObject(gCodeFont);
    DeleteObject(gBackgroundBrush);
    DeleteObject(gEditorBrush);
    DeleteObject(gPanelBrush);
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
    const long long value = std::stoll(trim(text), &used, 0);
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
    const std::string next = current + text;
    setWindowText(gTraceEdit, next);
    SendMessageA(gTraceEdit, EM_SETSEL, next.size(), next.size());
    SendMessageA(gTraceEdit, EM_SCROLLCARET, 0, 0);
}

void refreshStateViews() {
    std::ostringstream registers;
    registers << gSimulator.formatRegisters() << "\r\nMemoria desde 0:\r\n" << gSimulator.formatMemory(0, 12);
    setWindowText(gRegistersEdit, registers.str());
}

void showError(const std::string& message) {
    setStatus("ERROR DETECTADO");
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
        setStatus("EJECUCION COMPLETA");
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
        setStatus(result.halted ? "CPU DETENIDA" : "PASO EJECUTADO");
    } catch (const std::exception& error) {
        showError(error.what());
    }
}

void resetProgram() {
    try {
        loadProgramFromEditor();
        setWindowText(gTraceEdit, "Programa reiniciado.\r\n");
        refreshStateViews();
        setStatus("SISTEMA LISTO");
    } catch (const std::exception& error) {
        showError(error.what());
    }
}

HWND createLabel(HWND parent, const char* text) {
    return CreateWindowExA(0, "STATIC", text, WS_CHILD | WS_VISIBLE | SS_NOPREFIX,
                           0, 0, 100, 20, parent, nullptr, GetModuleHandleA(nullptr), nullptr);
}

HWND createEdit(HWND parent, int id, const char* text, bool readOnly) {
    DWORD style = WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE |
                  ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN;
    if (readOnly) {
        style |= ES_READONLY;
    }

    HWND edit = CreateWindowExA(0, "EDIT", text, style, 0, 0, 100, 100, parent,
                                reinterpret_cast<HMENU>(id), GetModuleHandleA(nullptr), nullptr);
    SendMessageA(edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(10, 10));
    return edit;
}

HWND createButton(HWND parent, int id, const char* text) {
    return CreateWindowExA(0, "BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                           0, 0, 100, 36, parent, reinterpret_cast<HMENU>(id),
                           GetModuleHandleA(nullptr), nullptr);
}

void moveWindow(HWND hwnd, const RECT& rect) {
    MoveWindow(hwnd, rect.left, rect.top, rectWidth(rect), rectHeight(rect), TRUE);
}

void layoutControls(HWND hwnd) {
    const UiLayout layout = calculateLayout(hwnd);

    moveWindow(gTitleLabel, layout.title);
    moveWindow(gSubtitleLabel, layout.subtitle);
    moveWindow(gStatusLabel, layout.status);
    moveWindow(gProgramLabel, layout.programLabel);
    moveWindow(gInitialLabel, layout.initialLabel);
    moveWindow(gTraceLabel, layout.traceLabel);
    moveWindow(gRegistersLabel, layout.registersLabel);
    moveWindow(gProgramEdit, layout.programEdit);
    moveWindow(gInitialEdit, layout.initialEdit);
    moveWindow(gTraceEdit, layout.traceEdit);
    moveWindow(gRegistersEdit, layout.registersEdit);
    moveWindow(gRunButton, layout.runButton);
    moveWindow(gStepButton, layout.stepButton);
    moveWindow(gResetButton, layout.resetButton);
    moveWindow(gExampleButton, layout.exampleButton);
}

void drawRoundRect(HDC hdc, const RECT& rect, COLORREF fill, COLORREF border) {
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ oldBrush = SelectObject(hdc, brush);
    HGDIOBJ oldPen = SelectObject(hdc, pen);

    RoundRect(hdc, rect.left, rect.top, rect.right, rect.bottom, 8, 8);

    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
}

void drawAccentLine(HDC hdc, int x1, int y1, int x2, int y2, COLORREF color) {
    HPEN pen = CreatePen(PS_SOLID, 1, color);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    MoveToEx(hdc, x1, y1, nullptr);
    LineTo(hdc, x2, y2);
    SelectObject(hdc, oldPen);
    DeleteObject(pen);
}

void paintInterface(HWND hwnd) {
    PAINTSTRUCT paint{};
    HDC hdc = BeginPaint(hwnd, &paint);

    RECT client{};
    GetClientRect(hwnd, &client);
    FillRect(hdc, &client, gBackgroundBrush);

    RECT header = makeRect(0, 0, rectWidth(client), 78);
    HBRUSH headerBrush = CreateSolidBrush(kHeader);
    FillRect(hdc, &header, headerBrush);
    DeleteObject(headerBrush);

    // Lineas finas tipo HUD: aportan estructura sin meter imagenes ni efectos pesados.
    drawAccentLine(hdc, 18, 76, rectWidth(client) - 18, 76, kBorderDim);
    drawAccentLine(hdc, 18, 77, 260, 77, kCyan);
    drawAccentLine(hdc, 270, 77, 420, 77, kGreen);
    drawAccentLine(hdc, rectWidth(client) - 210, 77, rectWidth(client) - 18, 77, kAmber);

    const UiLayout layout = calculateLayout(hwnd);
    drawRoundRect(hdc, layout.programPanel, kPanel, kBorder);
    drawRoundRect(hdc, layout.initialPanel, kPanelAlt, kBorderDim);
    drawRoundRect(hdc, layout.tracePanel, kPanelAlt, kBorder);
    drawRoundRect(hdc, layout.registersPanel, kPanel, kBorderDim);

    drawAccentLine(hdc, layout.programPanel.left + 14, layout.programPanel.top + 34,
                   layout.programPanel.right - 14, layout.programPanel.top + 34, kCyan);
    drawAccentLine(hdc, layout.initialPanel.left + 14, layout.initialPanel.top + 34,
                   layout.initialPanel.right - 14, layout.initialPanel.top + 34, kAmber);
    drawAccentLine(hdc, layout.tracePanel.left + 14, layout.tracePanel.top + 34,
                   layout.tracePanel.right - 14, layout.tracePanel.top + 34, kGreen);
    drawAccentLine(hdc, layout.registersPanel.left + 14, layout.registersPanel.top + 34,
                   layout.registersPanel.right - 14, layout.registersPanel.top + 34, kCyan);

    EndPaint(hwnd, &paint);
}

void drawOwnerButton(const DRAWITEMSTRUCT& item) {
    const bool pressed = (item.itemState & ODS_SELECTED) != 0;
    const bool focused = (item.itemState & ODS_FOCUS) != 0;
    RECT rect = item.rcItem;

    COLORREF accent = kBorder;
    if (item.CtlID == IdRunButton) {
        accent = kCyan;
    } else if (item.CtlID == IdStepButton) {
        accent = kGreen;
    } else if (item.CtlID == IdResetButton) {
        accent = kAmber;
    }

    drawRoundRect(item.hDC, rect, pressed ? kButtonPressed : kButton, focused ? kText : accent);

    char text[64]{};
    GetWindowTextA(item.hwndItem, text, static_cast<int>(sizeof(text)));

    SetBkMode(item.hDC, TRANSPARENT);
    SetTextColor(item.hDC, item.CtlID == IdExampleButton ? kMutedText : kText);
    HFONT oldFont = reinterpret_cast<HFONT>(SelectObject(item.hDC, gUiFont));
    DrawTextA(item.hDC, text, -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(item.hDC, oldFont);
}

bool isEditControl(HWND hwnd) {
    return hwnd == gProgramEdit || hwnd == gInitialEdit || hwnd == gTraceEdit || hwnd == gRegistersEdit;
}

bool isTitleControl(HWND hwnd) {
    return hwnd == gTitleLabel || hwnd == gSubtitleLabel || hwnd == gStatusLabel;
}

LRESULT handleControlColor(HDC hdc, HWND control) {
    if (isEditControl(control)) {
        SetBkColor(hdc, kEditor);
        SetTextColor(hdc, control == gInitialEdit ? kGreen : kText);
        return reinterpret_cast<LRESULT>(gEditorBrush);
    }

    SetBkMode(hdc, TRANSPARENT);
    if (control == gTitleLabel) {
        SetTextColor(hdc, kText);
    } else if (control == gStatusLabel) {
        SetTextColor(hdc, kGreen);
    } else if (isTitleControl(control)) {
        SetTextColor(hdc, kMutedText);
    } else {
        SetTextColor(hdc, kCyan);
    }

    return reinterpret_cast<LRESULT>(GetStockObject(NULL_BRUSH));
}

LRESULT CALLBACK windowProcedure(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_CREATE:
        createGdiResources();

        gTitleLabel = createLabel(hwnd, "SPARC V8 // SIMULADOR");
        gSubtitleLabel = createLabel(hwnd, "Nucleo educativo de instrucciones, registros y memoria");
        gStatusLabel = createLabel(hwnd, "SISTEMA LISTO");
        gProgramLabel = createLabel(hwnd, "EDITOR DE PROGRAMA");
        gInitialLabel = createLabel(hwnd, "VALORES INICIALES");
        gTraceLabel = createLabel(hwnd, "TRAZA DE EJECUCION");
        gRegistersLabel = createLabel(hwnd, "REGISTROS / MEMORIA");

        gProgramEdit = createEdit(hwnd, IdProgramEdit, kDefaultProgram, false);
        gInitialEdit = createEdit(hwnd, IdInitialEdit, kDefaultInitialValues, false);
        gTraceEdit = createEdit(hwnd, IdTraceEdit, "", true);
        gRegistersEdit = createEdit(hwnd, IdRegistersEdit, "", true);
        gRunButton = createButton(hwnd, IdRunButton, "EJECUTAR");
        gStepButton = createButton(hwnd, IdStepButton, "PASO");
        gResetButton = createButton(hwnd, IdResetButton, "REINICIAR");
        gExampleButton = createButton(hwnd, IdExampleButton, "EJEMPLO");

        setFont(gTitleLabel, gTitleFont);
        setFont(gSubtitleLabel, gSmallFont);
        setFont(gStatusLabel, gUiFont);
        setFont(gProgramLabel, gUiFont);
        setFont(gInitialLabel, gUiFont);
        setFont(gTraceLabel, gUiFont);
        setFont(gRegistersLabel, gUiFont);
        setFont(gProgramEdit, gCodeFont);
        setFont(gInitialEdit, gCodeFont);
        setFont(gTraceEdit, gCodeFont);
        setFont(gRegistersEdit, gCodeFont);

        layoutControls(hwnd);
        resetProgram();
        return 0;

    case WM_GETMINMAXINFO: {
        auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
        info->ptMinTrackSize.x = 920;
        info->ptMinTrackSize.y = 620;
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
        paintInterface(hwnd);
        return 0;

    case WM_SIZE:
        layoutControls(hwnd);
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;

    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC:
        return handleControlColor(reinterpret_cast<HDC>(wParam), reinterpret_cast<HWND>(lParam));

    case WM_DRAWITEM:
        drawOwnerButton(*reinterpret_cast<DRAWITEMSTRUCT*>(lParam));
        return TRUE;

    case WM_COMMAND:
        if ((LOWORD(wParam) == IdProgramEdit || LOWORD(wParam) == IdInitialEdit) &&
            HIWORD(wParam) == EN_CHANGE) {
            gProgramLoaded = false;
            setStatus("CAMBIOS SIN EJECUTAR");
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
        deleteGdiResources();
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
    windowClass.hbrBackground = nullptr;
    windowClass.lpszClassName = className;

    if (!RegisterClassExA(&windowClass)) {
        MessageBoxA(nullptr, "No se pudo registrar la ventana.", "Simulador SPARC V8", MB_ICONERROR | MB_OK);
        return 1;
    }

    HWND hwnd = CreateWindowExA(0, className, "Simulador de instrucciones SPARC V8",
                                WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                1100, 740, nullptr, nullptr, instance, nullptr);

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
