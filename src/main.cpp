/******************************************************************************
 * β版DIY文件读取器
 *
 * 功能说明：
 * 1. 使用 Windows API 读取 βdiy 文件，并将缺失的旧版数据按零处理。
 * 2. 调用 diy_parser 模块解析各类 DIY 数据并生成输出。
 * 3. 负责配置、文件读写、命令行与 Win32 桌面界面。
 * 4. 每次读取前清空文件缓冲与上一次解析结果，避免旧数据形成 ABA 事件。
 ******************************************************************************/

#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0501
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

#include "app_config.h"
#include "diy_parser.h"
#include "file_io.h"
#include "resource.h"

namespace {

using pvz::BuildOutput;
using pvz::ReadWholeFile;
using pvz::SaveUtf8;

constexpr wchar_t kWindowClass[] = L"DiyMatrixGeneratorWindow";
constexpr wchar_t kWindowTitle[] = L"β版DIY文件读取器";
constexpr wchar_t kVersion[] = L"v1.02";
constexpr int kOpenButton = 1001;
constexpr int kExportButton = 1002;
constexpr int kResultEdit = 1003;
constexpr int kPathText = 1004;
constexpr int kAboutButton = 1005;
constexpr int kDeveloperButtonLeft = 1098;
constexpr int kDeveloperButtonRight = 1099;

HWND g_result = nullptr;
HWND g_export = nullptr;
std::wstring g_detailsOutput;
std::wstring g_developerOutput;
std::wstring g_loadedPath;
pvz::AppConfig g_config;
std::wstring& g_lastDirectory = g_config.lastDirectory;
std::wstring& g_lastFile = g_config.lastFile;
bool& g_developerMode = g_config.developerMode;
int g_developerClickCount = 0;

// 将无符号整数转换为普通十进制文本，供错误代码、ID 和配置值输出。
std::wstring NumberText(std::uint32_t value) {
    std::wostringstream stream;
    stream << value;
    return stream.str();
}

// 将命令行结果以 UTF-8 写回父控制台；error 为 true 时写入标准错误流。
void PrintCommandLine(const std::wstring& message, bool error = false) {
    AttachConsole(ATTACH_PARENT_PROCESS);
    const HANDLE output = GetStdHandle(error ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
    if (output != nullptr && output != INVALID_HANDLE_VALUE) {
        const std::wstring line = message + L"\r\n";
        const int byteCount = WideCharToMultiByte(
            CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()),
            nullptr, 0, nullptr, nullptr);
        std::string utf8(static_cast<std::size_t>(byteCount), '\0');
        WideCharToMultiByte(CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()),
                            utf8.data(), byteCount, nullptr, nullptr);
        DWORD written = 0;
        WriteFile(output, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
    }
}

// 清空旧状态、读取并解析指定 DIY，同时缓存普通输出和开发者输出供界面切换。
void LoadDiyFile(HWND window, const std::wstring& path) {
    // 选择新文件后立即清空上一次解析缓存，读取失败时也不会继续显示旧数据。
    g_loadedPath.clear();
    g_detailsOutput.clear();
    g_developerOutput.clear();
    SetDlgItemTextW(window, kPathText, L"");
    SetWindowTextW(g_result, L"");
    EnableWindow(g_export, FALSE);

    std::vector<std::uint8_t> data;
    std::wstring error;
    if (!ReadWholeFile(path, data, error)) {
        MessageBoxW(window, error.c_str(), L"读取失败", MB_ICONERROR);
        return;
    }
    g_loadedPath = path;
    pvz::SaveLastFile(g_config, path);
    g_detailsOutput = BuildOutput(data, false);
    g_developerOutput = BuildOutput(data, true);
    SetDlgItemTextW(window, kPathText, path.c_str());
    SetWindowTextW(g_result, (g_developerMode ? g_developerOutput : g_detailsOutput).c_str());
    EnableWindow(g_export, TRUE);
}

// 显示 Windows 打开文件对话框，并从上次保存的目录开始选择 DIY 文件。
void OpenDiyFile(HWND window) {
    wchar_t path[MAX_PATH] = {};
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner = window;
    dialog.lpstrFilter = L"βDIY 文件 (*.βdiy)\0*.βdiy\0所有文件 (*.*)\0*.*\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrInitialDir = g_lastDirectory.empty() ? nullptr : g_lastDirectory.c_str();
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    dialog.lpstrTitle = L"打开 DIY 文件";
    if (GetOpenFileNameW(&dialog)) {
        LoadDiyFile(window, path);
    }
}

// 根据当前开发者模式选择输出内容，弹出保存对话框并导出 UTF-8 TXT。
void ExportText(HWND window) {
    const std::wstring& exportText =
        g_developerMode ? g_developerOutput : g_detailsOutput;
    if (g_loadedPath.empty() || exportText.empty()) {
        return;
    }
    wchar_t path[MAX_PATH] = L"DIY读取结果.txt";
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner = window;
    dialog.lpstrFilter = L"文本文件 (*.txt)\0*.txt\0所有文件 (*.*)\0*.*\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    dialog.lpstrDefExt = L"txt";
    dialog.lpstrTitle = g_developerMode ? L"保存汇编矩阵" : L"保存读取结果";
    if (!GetSaveFileNameW(&dialog)) {
        return;
    }
    if (!SaveUtf8(path, exportText)) {
        MessageBoxW(window, L"TXT 文件保存失败。", L"保存失败", MB_ICONERROR);
    }
}

// 统计两个隐藏按钮的累计点击次数；达到5次后切换并保存开发者模式。
void HandleDeveloperClick(HWND window) {
    ++g_developerClickCount;
    if (g_developerClickCount < 5) {
        return;
    }
    g_developerClickCount = 0;
    g_developerMode = !g_developerMode;
    pvz::SaveDeveloperMode(g_config);
    if (!g_loadedPath.empty()) {
        SetWindowTextW(g_result, (g_developerMode ? g_developerOutput : g_detailsOutput).c_str());
    }
    EnableWindow(g_export, !g_loadedPath.empty() ? TRUE : FALSE);
    MessageBoxW(window,
                g_developerMode ? L"开发者模式已开启。" : L"开发者模式已关闭。",
                L"β版DIY文件读取器", MB_ICONINFORMATION);
}

// “关于”窗口消息处理：加载并显示 48×48 程序图标，处理确认和关闭操作。
INT_PTR CALLBACK AboutDialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM) {
    switch (message) {
    case WM_INITDIALOG: {
        // 显式请求 48×48 图标，避免静态控件退回系统默认的信息感叹号图标。
        const HICON icon = static_cast<HICON>(LoadImageW(
            GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APP_ICON),
            IMAGE_ICON, 48, 48, LR_DEFAULTCOLOR));
        SendDlgItemMessageW(
            dialog, IDC_ABOUT_ICON, STM_SETICON,
            reinterpret_cast<WPARAM>(icon), 0);
        return TRUE;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL) {
            EndDialog(dialog, LOWORD(wParam));
            return TRUE;
        }
        break;
    case WM_CLOSE:
        EndDialog(dialog, IDCANCEL);
        return TRUE;
    default:
        break;
    }
    return FALSE;
}

// 打开自定义“关于”窗口，避免使用固定布局和系统提示图标的 MessageBox。
void ShowAboutDialog(HWND owner) {
    DialogBoxParamW(
        GetModuleHandleW(nullptr),
        MAKEINTRESOURCEW(IDD_ABOUT_DIALOG),
        owner,
        AboutDialogProc,
        0);
}

// 按窗口客户区大小重新排列按钮、路径、结果框和两个隐藏按钮。
void ResizeControls(HWND window) {
    RECT client{};
    GetClientRect(window, &client);
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    MoveWindow(GetDlgItem(window, kOpenButton), 12, 12, 110, 32, TRUE);
    MoveWindow(g_export, 132, 12, 110, 32, TRUE);
    MoveWindow(GetDlgItem(window, kAboutButton), 252, 12, 90, 32, TRUE);
    MoveWindow(GetDlgItem(window, kPathText), 354, 17, std::max(100, width - 366), 24, TRUE);
    MoveWindow(g_result, 12, 56, std::max(100, width - 24), std::max(100, height - 68), TRUE);
    MoveWindow(GetDlgItem(window, kDeveloperButtonLeft), 3,
               std::max(0, height - 15), 12, 12, TRUE);
    MoveWindow(GetDlgItem(window, kDeveloperButtonRight), std::max(0, width - 15),
               std::max(0, height - 15), 12, 12, TRUE);
}

// 主窗口消息处理函数：创建控件，处理按钮、拖放、缩放和程序退出。
LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_CREATE: {
        // 创建普通操作控件、只读结果框和左右对称的开发者隐藏按钮。
        const auto font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
        HWND open = CreateWindowW(L"BUTTON", L"打开文件", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                  0, 0, 0, 0, window, reinterpret_cast<HMENU>(kOpenButton), nullptr, nullptr);
        g_export = CreateWindowW(L"BUTTON", L"导出 TXT", WS_CHILD | WS_VISIBLE | WS_DISABLED | BS_PUSHBUTTON,
                                 0, 0, 0, 0, window, reinterpret_cast<HMENU>(kExportButton), nullptr, nullptr);
        HWND about = CreateWindowW(L"BUTTON", L"关于", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                   0, 0, 0, 0, window, reinterpret_cast<HMENU>(kAboutButton), nullptr, nullptr);
        HWND path = CreateWindowW(L"STATIC", L"尚未打开文件", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                  0, 0, 0, 0, window, reinterpret_cast<HMENU>(kPathText), nullptr, nullptr);
        g_result = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                   WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL |
                                       ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_READONLY,
                                   0, 0, 0, 0, window, reinterpret_cast<HMENU>(kResultEdit), nullptr, nullptr);
        CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_FLAT,
                      0, 0, 0, 0, window, reinterpret_cast<HMENU>(kDeveloperButtonLeft), nullptr, nullptr);
        CreateWindowW(L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_FLAT,
                      0, 0, 0, 0, window, reinterpret_cast<HMENU>(kDeveloperButtonRight), nullptr, nullptr);
        SendMessageW(open, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        SendMessageW(g_export, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        SendMessageW(about, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        SendMessageW(path, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        SendMessageW(g_result, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        DragAcceptFiles(window, TRUE);
        return 0;
    }
    case WM_SIZE:
        // 窗口尺寸变化后保持主要控件自适应铺满客户区。
        ResizeControls(window);
        return 0;
    case WM_COMMAND:
        // 将按钮命令分派到打开、导出和开发者模式切换流程。
        if (LOWORD(wParam) == kOpenButton) {
            OpenDiyFile(window);
        } else if (LOWORD(wParam) == kExportButton) {
            ExportText(window);
        } else if (LOWORD(wParam) == kAboutButton) {
            ShowAboutDialog(window);
        } else if (LOWORD(wParam) == kDeveloperButtonLeft ||
                   LOWORD(wParam) == kDeveloperButtonRight) {
            HandleDeveloperClick(window);
        }
        return 0;
    case WM_DROPFILES: {
        // 支持把 DIY 文件拖入窗口，读取第一个被拖入的文件。
        const HDROP drop = reinterpret_cast<HDROP>(wParam);
        wchar_t path[MAX_PATH] = {};
        if (DragQueryFileW(drop, 0, path, MAX_PATH) != 0) {
            LoadDiyFile(window, path);
        }
        DragFinish(drop);
        return 0;
    }
    case WM_DESTROY:
        // 主窗口关闭后结束消息循环。
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, wParam, lParam);
    }
}

} // namespace

// 程序主入口：处理命令行模式或创建 Win32 图形界面并运行消息循环。
int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int showCommand) {
    pvz::InitializeConfig(g_config);

    // 优先识别不需要创建窗口的版本查询、开发者切换和 TXT 导出命令。
    int argumentCount = 0;
    LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount);
    std::wstring startupFile;
    if (arguments && argumentCount == 2 && std::wstring(arguments[1]) == L"-v") {
        // -v：输出固定版本；仅在开发者模式开启时附加状态。
        PrintCommandLine(std::wstring(L"PvZBetaDiyReader ") + kVersion);
        if (g_developerMode) {
            PrintCommandLine(L"Developer mode: enabled");
        }
        LocalFree(arguments);
        return 0;
    }
    if (arguments && argumentCount == 3 &&
        std::wstring(arguments[1]) == L"-ddtql" &&
        std::wstring(arguments[2]) == L"-xhtql") {
        // 受限命令：开启开发者模式并通过 DPAPI 配置持久化。
        g_developerMode = true;
        pvz::SaveDeveloperMode(g_config);
        PrintCommandLine(L"Developer mode enabled.");
        LocalFree(arguments);
        return 0;
    }
    if (arguments && argumentCount == 3 &&
        std::wstring(arguments[1]) == L"-ddtrl" &&
        std::wstring(arguments[2]) == L"-xhtrl") {
        // 受限命令：关闭开发者模式并持久化。
        g_developerMode = false;
        pvz::SaveDeveloperMode(g_config);
        PrintCommandLine(L"Developer mode disabled.");
        LocalFree(arguments);
        return 0;
    }
    if (arguments && argumentCount >= 2 &&
        (std::wstring(arguments[1]) == L"-p" || std::wstring(arguments[1]) == L"-pq")) {
        // -p 导出普通信息；-pq 仅在开发者模式开启时导出地址和汇编矩阵。
        const bool developerExport = std::wstring(arguments[1]) == L"-pq";
        if (developerExport && !g_developerMode) {
            PrintCommandLine(
                L"Error: -pq is unavailable in the current mode.",
                true);
            LocalFree(arguments);
            return 4;
        }
        const std::wstring inputPath = argumentCount >= 3 ? arguments[2] : g_lastFile;
        wchar_t currentDirectory[MAX_PATH] = {};
        GetCurrentDirectoryW(MAX_PATH, currentDirectory);
        const std::wstring defaultName = developerExport
            ? L"DIY_Developer_Output.txt"
            : L"DIY_Info_Output.txt";
        const std::wstring outputPath = argumentCount >= 4
            ? arguments[3]
            : (std::wstring(currentDirectory) + L"\\" + defaultName);
        if (inputPath.empty()) {
            PrintCommandLine(L"Error: no input file was specified or remembered.", true);
            LocalFree(arguments);
            return 3;
        }
        std::vector<std::uint8_t> data;
        std::wstring error;
        const bool readOk = ReadWholeFile(inputPath, data, error);
        if (readOk) {
            pvz::SaveLastFile(g_config, inputPath);
        }
        const bool saveOk = readOk &&
                            SaveUtf8(outputPath, BuildOutput(data, developerExport));
        if (saveOk) {
            PrintCommandLine(L"Exported: " + outputPath);
        } else {
            PrintCommandLine(L"Error: export failed.", true);
        }
        LocalFree(arguments);
        return saveOk ? 0 : 2;
    }
    if (arguments && argumentCount == 2 && arguments[1][0] != L'-') {
        // 将直接拖到 EXE 图标上的单个文件记录为 GUI 启动后自动读取的文件。
        startupFile = arguments[1];
    }
    if (arguments) {
        LocalFree(arguments);
    }

    // 无命令行参数时进入桌面模式，并隐藏控制台窗口。
    FreeConsole();

    WNDCLASSEXW windowClass{sizeof(windowClass)};
    // 注册原生 Win32 窗口类，不依赖第三方 GUI 运行库。
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APP_ICON));
    windowClass.hIconSm = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APP_ICON));
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    windowClass.lpszClassName = kWindowClass;
    RegisterClassExW(&windowClass);

    HWND window = CreateWindowExW(0, kWindowClass, kWindowTitle,
                                  WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                  900, 650, nullptr, nullptr, instance, nullptr);
    if (!window) {
        return 1;
    }
    ShowWindow(window, showCommand);
    UpdateWindow(window);
    if (!startupFile.empty()) {
        LoadDiyFile(window, startupFile);
    }

    MSG message{};
    // 标准消息循环负责键鼠输入、窗口重绘、拖放和控件通知。
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}

// MinGW 控制台入口适配：统一转交 WinMain，使命令行调用能够等待并返回退出码。
int main() {
    return WinMain(GetModuleHandleW(nullptr), nullptr, nullptr, SW_SHOWNORMAL);
}
