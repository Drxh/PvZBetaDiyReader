/******************************************************************************
 * β版DIY文件读取器
 *
 * 功能说明：
 * 1. 使用 Windows API 读取 βdiy 文件，并将缺失的旧版数据按零处理。
 * 2. 解析关卡名称、开局提示、卡牌、出怪及各类 DIY 功能数据。
 * 3. 在开发者模式下生成可用于 CE/汇编开发的数据矩阵。
 * 4. 每次读取前清空文件缓冲与上一次解析结果，避免旧数据形成 ABA 事件。
 *
 * 非数值类地址黑名单配置：Ctrl+G 跳转至第 34 行。
 ******************************************************************************/

#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0501
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <wincrypt.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

#include "data_constants.h"
#include "resource.h"

namespace {

// ==================== 非数值类地址黑名单配置 ====================
// 后续需要排除的地址可直接添加到此数组。
constexpr std::uint32_t kDiyFeatureBlacklist[] = {
    0x70023C, // 无限阳光（由关卡初始属性和整体特性矩阵单独处理）
    0x70027C, // 固定选卡（由卡槽控制矩阵单独处理）
    0x700280, // 旧固定选卡卡槽数量（不再读取）
    0x7002BC, // DIY编辑界面的ban卡模式标记（不读取）
    0x7002D0, // 难度颜色（由关卡初始属性和场景矩阵单独处理）
    0x70030C, // BGM（由关卡初始属性和整体特性矩阵单独处理）
    0x70032C, // 修改出怪权重（由出怪权重矩阵单独处理）
    0x70035C, // 马上出怪（由关卡初始属性单独处理）
    0x700450, // 设置波长开关（仅用于决定是否读取开局波长）
    0x700454, // 开局波长（由关卡初始属性和整体特性矩阵单独处理）
    0x7004A4, // 修改出怪级别（由出怪级别矩阵单独处理）
    0x7002C0  // 卡槽数量（由卡槽控制矩阵单独处理）
};

// 仅禁止进入通用矩阵，仍会显示在“开启的功能”中。
constexpr std::uint32_t kDiyMatrixBlacklist[] = {
    0x700240, // 卡片无冷却
    0x700244, // 禁止降落阳光
    0x700260, // 开局无车
    0x700268, // 强制降落阳光
    0x7002CC, // 夜晚开局无碑
    0x7002D8, // 晴天
    0x700A70  // 关闭精英
};

constexpr wchar_t kWindowClass[] = L"DiyMatrixGeneratorWindow";
constexpr wchar_t kWindowTitle[] = L"β版DIY文件读取器";
constexpr wchar_t kVersion[] = L"v1.0";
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
std::wstring g_lastDirectory;
std::wstring g_lastFile;
std::wstring g_configPath;
bool g_developerMode = false;
int g_developerClickCount = 0;

// 将无符号整数转换为普通十进制文本，供错误代码、ID 和配置值输出。
std::wstring NumberText(std::uint32_t value) {
    std::wostringstream stream;
    stream << value;
    return stream.str();
}

// 将整数转换为至少两位的十进制文本，主要用于场景、波数和难度矩阵。
std::wstring TwoDigitNumber(std::uint32_t value) {
    std::wostringstream stream;
    stream << std::setw(2) << std::setfill(L'0') << value;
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

// 从完整路径中截取父目录；路径不含分隔符时返回空字符串。
std::wstring ParentDirectory(const std::wstring& path) {
    const auto separator = path.find_last_of(L"\\/");
    return separator == std::wstring::npos ? L"" : path.substr(0, separator);
}

// 将 DPAPI 返回的二进制密文编码为可安全写入 INI 的 Base64 文本。
std::wstring Base64Encode(const BYTE* data, DWORD size) {
    constexpr wchar_t alphabet[] =
        L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::wstring output;
    for (DWORD i = 0; i < size; i += 3) {
        const std::uint32_t block =
            (static_cast<std::uint32_t>(data[i]) << 16) |
            (i + 1 < size ? static_cast<std::uint32_t>(data[i + 1]) << 8 : 0) |
            (i + 2 < size ? static_cast<std::uint32_t>(data[i + 2]) : 0);
        output.push_back(alphabet[(block >> 18) & 0x3F]);
        output.push_back(alphabet[(block >> 12) & 0x3F]);
        output.push_back(i + 1 < size ? alphabet[(block >> 6) & 0x3F] : L'=');
        output.push_back(i + 2 < size ? alphabet[block & 0x3F] : L'=');
    }
    return output;
}

// 把单个 Base64 字符转换为 0～63；非法字符返回 -1。
int Base64Value(wchar_t character) {
    if (character >= L'A' && character <= L'Z') return character - L'A';
    if (character >= L'a' && character <= L'z') return character - L'a' + 26;
    if (character >= L'0' && character <= L'9') return character - L'0' + 52;
    if (character == L'+') return 62;
    if (character == L'/') return 63;
    return -1;
}

// 将 INI 中的 Base64 文本还原成二进制密文，并严格检查长度和字符合法性。
bool Base64Decode(const std::wstring& text, std::vector<BYTE>& output) {
    if (text.empty() || text.size() % 4 != 0) {
        return false;
    }
    output.clear();
    for (std::size_t i = 0; i < text.size(); i += 4) {
        const int a = Base64Value(text[i]);
        const int b = Base64Value(text[i + 1]);
        const int c = text[i + 2] == L'=' ? 0 : Base64Value(text[i + 2]);
        const int d = text[i + 3] == L'=' ? 0 : Base64Value(text[i + 3]);
        if (a < 0 || b < 0 || c < 0 || d < 0) {
            return false;
        }
        const std::uint32_t block =
            (static_cast<std::uint32_t>(a) << 18) |
            (static_cast<std::uint32_t>(b) << 12) |
            (static_cast<std::uint32_t>(c) << 6) |
            static_cast<std::uint32_t>(d);
        output.push_back(static_cast<BYTE>((block >> 16) & 0xFF));
        if (text[i + 2] != L'=') output.push_back(static_cast<BYTE>((block >> 8) & 0xFF));
        if (text[i + 3] != L'=') output.push_back(static_cast<BYTE>(block & 0xFF));
    }
    return true;
}

// 使用当前 Windows 用户的 DPAPI 加密开发者模式状态，再返回 Base64 文本。
std::wstring ProtectDeveloperMode(bool enabled) {
    const wchar_t value[] = {enabled ? L'1' : L'0', L'\0'};
    DATA_BLOB source{
        static_cast<DWORD>(sizeof(value)),
        reinterpret_cast<BYTE*>(const_cast<wchar_t*>(value))
    };
    DATA_BLOB protectedData{};
    if (!CryptProtectData(&source, L"PVZ Beta DIY Developer Mode", nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &protectedData)) {
        return L"";
    }

    std::wstring encoded = Base64Encode(protectedData.pbData, protectedData.cbData);
    LocalFree(protectedData.pbData);
    return encoded;
}

// 解码并使用 DPAPI 解密开发者模式状态；失败时不修改可信状态并返回 false。
bool UnprotectDeveloperMode(const std::wstring& encoded, bool& enabled) {
    if (encoded.empty()) {
        return false;
    }
    std::vector<BYTE> binary;
    if (!Base64Decode(encoded, binary)) {
        return false;
    }
    DATA_BLOB source{static_cast<DWORD>(binary.size()), binary.data()};
    DATA_BLOB plain{};
    if (!CryptUnprotectData(&source, nullptr, nullptr, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &plain)) {
        return false;
    }
    const bool valid = plain.cbData >= sizeof(wchar_t);
    if (valid) {
        enabled = *reinterpret_cast<const wchar_t*>(plain.pbData) == L'1';
    }
    LocalFree(plain.pbData);
    return valid;
}

// 把当前开发者模式状态加密后写入程序目录下的 config.ini。
void SaveDeveloperMode() {
    const std::wstring encrypted = ProtectDeveloperMode(g_developerMode);
    if (!encrypted.empty()) {
        WritePrivateProfileStringW(L"Security", L"DeveloperMode",
                                   encrypted.c_str(), g_configPath.c_str());
    }
}

// 初始化配置路径、上次读取目录/文件和加密的开发者模式，并确保配置文件存在。
void InitializeConfig() {
    wchar_t executablePath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, executablePath, MAX_PATH);
    g_configPath = ParentDirectory(executablePath) + L"\\config.ini";

    wchar_t lastDirectory[MAX_PATH] = {};
    GetPrivateProfileStringW(L"Reader", L"LastDirectory", L"", lastDirectory,
                             MAX_PATH, g_configPath.c_str());
    g_lastDirectory = lastDirectory;
    if (g_lastDirectory.empty()) {
        g_lastDirectory = ParentDirectory(executablePath);
    }
    wchar_t lastFile[MAX_PATH] = {};
    GetPrivateProfileStringW(L"Reader", L"LastFile", L"", lastFile,
                             MAX_PATH, g_configPath.c_str());
    g_lastFile = lastFile;

    wchar_t encryptedMode[2048] = {};
    GetPrivateProfileStringW(L"Security", L"DeveloperMode", L"", encryptedMode,
                             2048, g_configPath.c_str());
    if (!UnprotectDeveloperMode(encryptedMode, g_developerMode)) {
        g_developerMode = false;
    }

    // 确保程序每次启动时配置文件都存在。
    WritePrivateProfileStringW(L"Reader", L"LastDirectory",
                               g_lastDirectory.c_str(), g_configPath.c_str());
    WritePrivateProfileStringW(L"Reader", L"LastFile",
                               g_lastFile.c_str(), g_configPath.c_str());
    SaveDeveloperMode();
}

// 在成功读取文件后记录文件路径和父目录，供下次打开及省略命令行输入时使用。
void SaveLastFile(const std::wstring& filePath) {
    g_lastFile = filePath;
    g_lastDirectory = ParentDirectory(filePath);
    WritePrivateProfileStringW(L"Reader", L"LastDirectory",
                               g_lastDirectory.c_str(), g_configPath.c_str());
    WritePrivateProfileStringW(L"Reader", L"LastFile",
                               g_lastFile.c_str(), g_configPath.c_str());
}

struct FileHandle {
    HANDLE value = INVALID_HANDLE_VALUE;
    // RAII 清理函数：离开作用域时自动关闭有效的 Windows 文件句柄。
    ~FileHandle() {
        if (value != INVALID_HANDLE_VALUE) {
            CloseHandle(value);
        }
    }
};

// 使用 CreateFileW 和 ReadFile 完整读取文件；每次开始前先丢弃旧缓冲以避免 ABA 残留。
bool ReadWholeFile(const std::wstring& path, std::vector<std::uint8_t>& data, std::wstring& error) {
    // 每次读取均丢弃旧缓冲，防止新旧文件数据交替时复用残留内容。
    std::vector<std::uint8_t>().swap(data);
    error.clear();

    FileHandle file;
    file.value = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file.value == INVALID_HANDLE_VALUE) {
        error = L"无法打开文件，错误代码：" + NumberText(GetLastError());
        return false;
    }

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file.value, &size) || size.QuadPart <= 0 ||
        size.QuadPart > static_cast<LONGLONG>(0x7FFFFFFF)) {
        error = L"文件大小无效。";
        return false;
    }

    data.resize(static_cast<std::size_t>(size.QuadPart));
    DWORD total = 0;
    while (total < data.size()) {
        DWORD chunk = 0;
        const DWORD requested = static_cast<DWORD>(
            std::min<std::size_t>(data.size() - total, static_cast<std::size_t>(0x40000000)));
        if (!ReadFile(file.value, data.data() + total, requested, &chunk, nullptr)) {
            error = L"ReadFile 读取失败，错误代码：" + NumberText(GetLastError());
            return false;
        }
        if (chunk == 0) {
            break;
        }
        total += chunk;
    }
    if (total != data.size()) {
        error = L"文件没有被完整读取。";
        return false;
    }
    return true;
}

// 以小端序读取一个 DWORD；旧版短文件越界时按需求返回 0。
std::uint32_t ReadDword(const std::vector<std::uint8_t>& data, std::size_t offset) {
    if (offset + 4 > data.size()) {
        return 0;
    }
    return static_cast<std::uint32_t>(data[offset]) |
           (static_cast<std::uint32_t>(data[offset + 1]) << 8) |
           (static_cast<std::uint32_t>(data[offset + 2]) << 16) |
           (static_cast<std::uint32_t>(data[offset + 3]) << 24);
}

// 按 IEEE-754 小端格式读取 FLOAT；越界时按旧版缺失数据返回 0。
float ReadFloat(const std::vector<std::uint8_t>& data, std::size_t offset) {
    const std::uint32_t bits = ReadDword(data, offset);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// 将地址格式化为8位大写十六进制文本，不添加 0x 前缀。
std::wstring HexAddress(std::uint32_t value) {
    std::wostringstream stream;
    stream << std::uppercase << std::hex << std::setw(8) << std::setfill(L'0') << value;
    return stream.str();
}

// 将单字节格式化为2位大写十六进制文本，供 db 矩阵使用。
std::wstring HexByte(std::uint8_t value) {
    std::wostringstream stream;
    stream << std::uppercase << std::hex << std::setw(2) << std::setfill(L'0')
           << static_cast<unsigned int>(value);
    return stream.str();
}

// 从文件偏移 0x360 读取零结尾的开局提示原始字节，最长 0xCC 字节。
std::vector<std::uint8_t> ReadStartLevelMessageBytes(
    const std::vector<std::uint8_t>& data) {
    constexpr std::size_t messageOffset = 0x360;
    constexpr std::size_t messageCapacity = 0xCC;
    std::vector<std::uint8_t> bytes;
    for (std::size_t index = 0; index < messageCapacity; ++index) {
        const std::size_t offset = messageOffset + index;
        const std::uint8_t value = offset < data.size() ? data[offset] : 0;
        bytes.push_back(value);
        if (value == 0) {
            break;
        }
    }
    if (bytes.empty() || bytes.back() != 0) {
        bytes.push_back(0);
    }
    return bytes;
}

// 从文件偏移 0x14A 读取零结尾的关卡名称原始字节，最长 0x20 字节。
std::vector<std::uint8_t> ReadLevelNameBytes(
    const std::vector<std::uint8_t>& data) {
    constexpr std::size_t nameOffset = 0x14A;
    constexpr std::size_t nameCapacity = 0x20;
    std::vector<std::uint8_t> bytes;
    for (std::size_t index = 0; index < nameCapacity; ++index) {
        const std::size_t offset = nameOffset + index;
        const std::uint8_t value = offset < data.size() ? data[offset] : 0;
        bytes.push_back(value);
        if (value == 0) {
            break;
        }
    }
    if (bytes.empty() || bytes.back() != 0) {
        bytes.push_back(0);
    }
    return bytes;
}

// 将零结尾的 CP936/GBK 字节转换为 Windows 宽字符文本。
std::wstring DecodeGbk(const std::vector<std::uint8_t>& bytes) {
    if (bytes.empty() || bytes.front() == 0) {
        return L"";
    }
    std::size_t textLength = 0;
    while (textLength < bytes.size() && bytes[textLength] != 0) {
        ++textLength;
    }
    const int wideLength = MultiByteToWideChar(
        936, 0, reinterpret_cast<const char*>(bytes.data()),
        static_cast<int>(textLength), nullptr, 0);
    if (wideLength <= 0) {
        return L"";
    }
    std::wstring text(static_cast<std::size_t>(wideLength), L'\0');
    MultiByteToWideChar(
        936, 0, reinterpret_cast<const char*>(bytes.data()),
        static_cast<int>(textLength), text.data(), wideLength);
    return text;
}

// 按植物 ID 查询内置植物名称表；未找到时返回 nullptr。
const wchar_t* FindPlantName(std::uint32_t id) {
    for (const auto& item : kPlantNames) {
        if (item.id == id) {
            return item.name;
        }
    }
    return nullptr;
}

// 按卡牌 ID 查询内置卡牌名称表；未找到时返回 nullptr。
const wchar_t* FindCardName(std::uint32_t id) {
    for (const auto& item : kCardNames) {
        if (item.id == id) {
            return item.name;
        }
    }
    return nullptr;
}

// 名称包含多个斜杠别名时取第一个名称，并维持卡片名称后缀的一致性。
std::wstring FirstAliasName(const std::wstring& name) {
    const bool isCardName =
        name.size() >= 2 && name.compare(name.size() - 2, 2, L"卡片") == 0;
    const auto separator = name.find(L'/');
    std::wstring first = separator == std::wstring::npos
        ? name
        : name.substr(0, separator);
    if (isCardName &&
        (first.size() < 2 || first.compare(first.size() - 2, 2, L"卡片") != 0)) {
        first += L"卡片";
    }
    return first;
}

// 根据卡牌类别生成显示名称：植物隐藏“卡片”后缀，僵尸卡保留。
std::wstring DisplayCardName(std::uint32_t id, const std::wstring& name) {
    std::wstring display = name;
    const bool zombieCard = id >= 60 && id <= 92;
    constexpr wchar_t suffix[] = L"卡片";
    constexpr std::size_t suffixLength = 2;
    if (!zombieCard && display.size() >= suffixLength &&
        display.compare(display.size() - suffixLength, suffixLength, suffix) == 0) {
        display.erase(display.size() - suffixLength);
    }
    return display;
}

// 返回地址表中的中文名称；名称缺失时提供统一的“未命名地址”占位。
std::wstring DisplayName(const AddressName& item) {
    if (item.name && item.name[0] != L'\0') {
        return item.name;
    }
    return L"未命名地址";
}

// 判断地址是否只供 DIY 内部控制，避免把内部标志误报为用户功能。
bool IsInternalDiyAddress(std::uint32_t address) {
    return address == 0x7003EC || // Hide：内部显示标志
           address == 0x700410;   // 额外功能：内部控制标志
}

// 判断地址值是否等于游戏默认值，默认项不应列为用户修改。
bool IsDefaultDiyValue(std::uint32_t address, std::uint32_t value) {
    return (address == 0x700434 && value == 1) ||    // 默认字幕波数
           (address == 0x700454 && value == 1800) || // 默认开局波长
           (address == 0x7004AC && value == 1);      // 默认卡槽冷却倍率
}

// 判断地址是否由专用解析流程接管，从通用功能扫描中排除。
bool IsDiyFeatureBlacklisted(std::uint32_t address) {
    return std::find(std::begin(kDiyFeatureBlacklist),
                     std::end(kDiyFeatureBlacklist),
                     address) != std::end(kDiyFeatureBlacklist);
}

// 判断功能是否只应显示说明而不能进入通用开发者矩阵。
bool IsDiyMatrixBlacklisted(std::uint32_t address) {
    return std::find(std::begin(kDiyMatrixBlacklist),
                     std::end(kDiyMatrixBlacklist),
                     address) != std::end(kDiyMatrixBlacklist);
}

constexpr const wchar_t* kZombieShortNames[] = {
    L"普僵", L"旗帜", L"路障", L"撑杆", L"铁桶", L"读报", L"铁门",
    L"橄榄", L"舞王", L"伴舞", L"鸭子", L"潜水", L"冰车", L"雪橇",
    L"海豚", L"小丑", L"气球", L"矿工", L"跳跳", L"雪人", L"蹦极",
    L"扶梯", L"篮球", L"白眼", L"小鬼", L"僵王", L"豌豆", L"坚果",
    L"辣椒", L"机枪", L"窝瓜", L"高坚果", L"红眼"
};

constexpr const wchar_t* kZombiePlacementNames[] = {
    L"普通僵尸", L"旗帜僵尸", L"路障僵尸", L"撑杆僵尸", L"铁桶僵尸",
    L"读报僵尸", L"铁门僵尸", L"橄榄球僵尸", L"舞王僵尸", L"伴舞僵尸",
    L"鸭子僵尸", L"潜水僵尸", L"冰车僵尸", L"雪橇僵尸", L"海豚僵尸",
    L"小丑僵尸", L"气球僵尸", L"矿工僵尸", L"跳跳僵尸", L"雪人僵尸",
    L"蹦极僵尸", L"扶梯僵尸", L"篮球僵尸", L"白眼巨人僵尸", L"小鬼僵尸",
    L"僵王博士", L"豌豆僵尸", L"坚果僵尸", L"辣椒僵尸", L"机枪僵尸",
    L"窝瓜僵尸", L"高坚果僵尸", L"红眼巨人僵尸"
};

struct PlacedPlant {
    std::uint32_t id;
    std::uint32_t row;
    std::uint32_t column;
};

struct PlacedZombie {
    std::uint32_t id;
    std::uint32_t row;
    std::uint32_t xBits;
    float x;
    std::uint32_t extra;
    std::uint32_t reserved;
};

// 读取 0x836000–0x836EFF 对应的文件 0x2500 段，每项0x14字节，以 FFFFFFFF 结束。
std::vector<PlacedPlant> ReadPlacedPlants(const std::vector<std::uint8_t>& data) {
    constexpr std::size_t baseOffset = 0x2500;
    constexpr std::size_t endOffset = 0x3400;
    constexpr std::size_t recordSize = 0x14;
    std::vector<PlacedPlant> plants;
    for (std::size_t offset = baseOffset;
         offset + recordSize <= data.size() && offset < endOffset;
         offset += recordSize) {
        const std::uint32_t id = ReadDword(data, offset);
        if (id == 0xFFFFFFFF) {
            break;
        }
        const std::uint32_t row = ReadDword(data, offset + 4);
        const std::uint32_t column = ReadDword(data, offset + 8);
        const std::uint32_t extra = ReadDword(data, offset + 12);
        const std::uint32_t reserved = ReadDword(data, offset + 16);
        if (id == 0 && row == 0 && column == 0 && extra == 0 && reserved == 0 &&
            ReadDword(data, offset + recordSize) != 0xFFFFFFFF) {
            break;
        }
        plants.push_back({id, row, column});
    }
    return plants;
}

// 读取 0x835000–0x835FFF 对应的文件 0x1500 段；僵尸位置保存行为行号和 FLOAT X坐标。
std::vector<PlacedZombie> ReadPlacedZombies(const std::vector<std::uint8_t>& data) {
    constexpr std::size_t baseOffset = 0x1500;
    constexpr std::size_t endOffset = 0x2500;
    constexpr std::size_t recordSize = 0x14;
    std::vector<PlacedZombie> zombies;
    for (std::size_t offset = baseOffset;
         offset + recordSize <= data.size() && offset < endOffset;
         offset += recordSize) {
        const std::uint32_t id = ReadDword(data, offset);
        if (id == 0xFFFFFFFF) {
            break;
        }
        const std::uint32_t row = ReadDword(data, offset + 4);
        const std::uint32_t xBits = ReadDword(data, offset + 8);
        const std::uint32_t extra = ReadDword(data, offset + 12);
        const std::uint32_t reserved = ReadDword(data, offset + 16);
        if (id == 0 && row == 0 && xBits == 0 && extra == 0 && reserved == 0 &&
            ReadDword(data, offset + recordSize) != 0xFFFFFFFF) {
            break;
        }
        zombies.push_back({id, row, xBits, ReadFloat(data, offset + 8), extra, reserved});
    }
    return zombies;
}

// 将 FLOAT X坐标输出为紧凑文本；整数坐标不显示无意义的小数部分。
std::wstring CoordinateText(float value) {
    std::wostringstream stream;
    if (value == static_cast<float>(static_cast<std::int32_t>(value))) {
        stream << static_cast<std::int32_t>(value);
    } else {
        stream << value;
    }
    return stream.str();
}

constexpr const wchar_t* kBgmNames[] = {
    L"跟随场景", L"白天", L"黑夜", L"泳池", L"浓雾", L"屋顶", L"选卡",
    L"主菜单", L"花园", L"解谜", L"小游戏", L"奖励关", L"僵王", L"主题曲"
};

constexpr std::uint32_t kDefaultZombieWeights[33] = {
    4000, 0, 4000, 2000, 3000, 1000, 3500, 2000, 1000, 0, 0,
    2000, 2000, 2000, 1500, 1000, 2000, 1000, 1000, 1, 1000, 1000,
    1500, 1500, 0, 0, 4000, 3000, 1000, 2000, 2000, 2000, 6000
};

constexpr std::uint32_t kDefaultZombieLevels[33] = {
    1, 1, 2, 2, 4, 2, 4, 7, 5, 1, 1, 3, 7, 3, 3, 3, 2,
    4, 4, 4, 3, 4, 5, 10, 10, 10, 2, 4, 3, 3, 3, 4, 10
};

// 核心解析函数：把 DIY 二进制转换为普通说明；includeMatrix 为 true 时附加开发矩阵。
std::wstring BuildOutput(const std::vector<std::uint8_t>& data, bool includeMatrix) {
    std::vector<std::pair<std::uint32_t, std::wstring>> enabled;
    struct ValueItem {
        std::uint32_t address;
        std::uint32_t value;
        std::wstring description;
    };
    struct CardItem {
        std::uint32_t id;
        std::uint32_t weight;
        std::uint32_t index;
        std::wstring name;
    };
    struct SeedCardValueItem {
        std::uint32_t id;
        std::int32_t sun;
        std::int32_t cooldown;
    };
    std::vector<ValueItem> values;
    std::vector<ValueItem> unmarked;
    std::vector<CardItem> cards;
    std::vector<SeedCardValueItem> seedCardValues;
    std::vector<std::uint32_t> banCardIds;
    std::vector<std::uint32_t> developerBanCardIds;
    std::vector<std::pair<std::uint32_t, std::wstring>> optimizedBanFeatures;
    std::vector<bool> zombieSpawnFlags(33, false);
    std::vector<std::uint32_t> zombieWeights(33, 0);
    std::vector<std::uint32_t> zombieLevels(33, 0);
    // 文件 0x3436–0x343B 对应 DIY 地址 0x836F36–0x836F3B，每字节控制一行出怪类型。
    // 文件值：0 默认、1 不出怪、2 陆地、3 水路；写入游戏对象时需分别转换为 0、1、2。
    std::vector<std::uint8_t> rowSpawnTypes(6, 0);
    constexpr std::size_t rowSpawnTypeOffset = 0x3436;
    for (std::size_t row = 0; row < rowSpawnTypes.size(); ++row) {
        if (rowSpawnTypeOffset + row < data.size()) {
            rowSpawnTypes[row] = data[rowSpawnTypeOffset + row];
        }
    }
    const auto levelNameBytes = ReadLevelNameBytes(data);
    const std::wstring levelName = DecodeGbk(levelNameBytes);
    const auto startLevelMessageBytes = ReadStartLevelMessageBytes(data);
    const std::wstring startLevelMessage = DecodeGbk(startLevelMessageBytes);
    auto placedPlants = ReadPlacedPlants(data);
    auto placedZombies = ReadPlacedZombies(data);
    std::stable_sort(
        placedPlants.begin(), placedPlants.end(),
        [](const PlacedPlant& left, const PlacedPlant& right) {
            if (left.row != right.row) return left.row < right.row;
            if (left.column != right.column) return left.column < right.column;
            return left.id < right.id;
        });
    std::stable_sort(
        placedZombies.begin(), placedZombies.end(),
        [](const PlacedZombie& left, const PlacedZombie& right) {
            if (left.row != right.row) return left.row < right.row;
            if (left.x != right.x) return left.x < right.x;
            return left.id < right.id;
        });

    // 读取关卡级别的基础属性和由专用矩阵接管的整体功能开关。
    constexpr std::size_t bgmOffset = 0x500 + (0x70030C - 0x700000);
    constexpr std::size_t difficultyOffset = 0x500 + (0x7002D0 - 0x700000);
    constexpr std::size_t instantSpawnOffset = 0x500 + (0x70035C - 0x700000);
    constexpr std::size_t infiniteSunOffset = 0x500 + (0x70023C - 0x700000);
    constexpr std::size_t waveLengthEnabledOffset = 0x500 + (0x700450 - 0x700000);
    constexpr std::size_t waveLengthOffset = 0x500 + (0x700454 - 0x700000);
    constexpr std::size_t eliteOffOffset = 0x500 + (0x700A70 - 0x700000);
    constexpr std::size_t noCarOffset = 0x500 + (0x700260 - 0x700000);
    constexpr std::size_t noCooldownOffset = 0x500 + (0x700240 - 0x700000);
    constexpr std::size_t noGraveOffset = 0x500 + (0x7002CC - 0x700000);
    constexpr std::size_t forceSunOffset = 0x500 + (0x700268 - 0x700000);
    constexpr std::size_t prohibitSunOffset = 0x500 + (0x700244 - 0x700000);
    constexpr std::size_t sunnyOffset = 0x500 + (0x7002D8 - 0x700000);
    const std::uint32_t scene = ReadDword(data, 0x86);
    const std::uint32_t totalWaves = ReadDword(data, 0x8C);
    const std::uint32_t spawnMultiplier = ReadDword(data, 0x13E);
    const std::uint32_t initialSun = ReadDword(data, 0xEA);
    const std::uint32_t bgm = ReadDword(data, bgmOffset);
    const std::uint32_t difficulty = ReadDword(data, difficultyOffset);
    const bool waveLengthEnabled = ReadDword(data, waveLengthEnabledOffset) == 1;
    const std::uint32_t waveLength =
        waveLengthEnabled ? ReadDword(data, waveLengthOffset) : 0;
    const bool instantSpawn = ReadDword(data, instantSpawnOffset) == 1;
    const bool infiniteSun = ReadDword(data, infiniteSunOffset) == 1;
    const bool eliteOff = ReadDword(data, eliteOffOffset) == 1;
    const bool noCar = ReadDword(data, noCarOffset) == 1;
    const bool noCooldown = ReadDword(data, noCooldownOffset) == 1;
    const bool noGrave = ReadDword(data, noGraveOffset) == 1;
    const bool forceSun = ReadDword(data, forceSunOffset) == 1;
    const bool prohibitSun = ReadDword(data, prohibitSunOffset) == 1;
    const bool sunny = ReadDword(data, sunnyOffset) == 1;
    const std::uint32_t sunFallControl = sunny ? 3 : (prohibitSun ? 2 : (forceSun ? 1 : 0));

    // 读取33类僵尸的可选权重与级别；控制开关关闭时只保留原值而不视为修改。
    constexpr std::size_t zombieWeightOffset = 0x4504;
    constexpr std::size_t zombieLevelOffset = 0x4588;
    constexpr std::size_t modifyZombieWeightOffset = 0x500 + (0x70032C - 0x700000);
    constexpr std::size_t modifyZombieLevelOffset = 0x500 + (0x7004A4 - 0x700000);
    const bool modifyZombieWeights = ReadDword(data, modifyZombieWeightOffset) == 1;
    const bool modifyZombieLevels = ReadDword(data, modifyZombieLevelOffset) == 1;
    for (std::size_t zombieId = 0; zombieId < zombieWeights.size(); ++zombieId) {
        zombieWeights[zombieId] = ReadDword(data, zombieWeightOffset + zombieId * 4);
        zombieLevels[zombieId] = ReadDword(data, zombieLevelOffset + zombieId * 4);
    }

    // 文件起始 0x84 字节映射到 0x7B4000+ZID*4 的出怪开关。
    for (std::uint32_t zombieId = 0; zombieId < zombieSpawnFlags.size(); ++zombieId) {
        zombieSpawnFlags[zombieId] = ReadDword(data, zombieId * 4) == 1;
    }

    constexpr std::size_t fixedCardOffset = 0x500 + (0x70027C - 0x700000);
    constexpr std::size_t slotCountOffset = 0x500 + (0x7002C0 - 0x700000);
    const bool fixedCardMode = ReadDword(data, fixedCardOffset) == 1;
    const std::uint32_t conveyorCardCount =
        std::min<std::uint32_t>(ReadDword(data, 0x92), 64);
    const bool conveyorMode = !fixedCardMode && conveyorCardCount != 0;
    const std::uint32_t configuredSlotCount = ReadDword(data, slotCountOffset);
    const std::uint32_t slotCount = std::min<std::uint32_t>(
        configuredSlotCount == 0 ? 10 : configuredSlotCount, 64);
    const std::uint32_t cardCount =
        fixedCardMode ? slotCount : (conveyorMode ? conveyorCardCount : 0);
    // 固定卡读取卡片 ID；传送带在相同结构中额外读取每张卡的权重。
    for (std::uint32_t index = 0; index < cardCount; ++index) {
        const std::uint32_t id = ReadDword(data, 0x98 + index * 8);
        const std::uint32_t weight =
            conveyorMode ? ReadDword(data, 0x9C + index * 8) : 0;
        const wchar_t* knownName = FindCardName(id);
        const std::wstring name = knownName
            ? DisplayCardName(id, FirstAliasName(knownName))
            : (L"未知卡牌ID " + NumberText(id));
        cards.push_back({id, weight, index, name});
    }

    constexpr std::size_t banCardOffset = 0x15C;
    constexpr std::size_t banCardCapacity = 129;
    // Ban 卡存储值比真实 ID 大1，遇到0立即结束，随后排序去重供显示和矩阵使用。
    for (std::size_t index = 0; index < banCardCapacity; ++index) {
        const std::uint32_t storedId = ReadDword(data, banCardOffset + index * 4);
        if (storedId == 0) {
            break;
        }
        const std::uint32_t cardId = storedId - 1;
        if (cardId <= 155) {
            banCardIds.push_back(cardId);
        }
    }
    std::sort(banCardIds.begin(), banCardIds.end());
    banCardIds.erase(std::unique(banCardIds.begin(), banCardIds.end()), banCardIds.end());
    developerBanCardIds = banCardIds;
    constexpr std::size_t banCategoryOptimizationPercent = 80;
    // 开发者矩阵中，某类卡片被禁比例达到80%时压缩为对应的插件功能地址。
    const auto shouldOptimizeBanCategory =
        [&developerBanCardIds](std::uint32_t first, std::uint32_t last) {
            std::size_t bannedCount = 0;
            for (std::uint32_t id = first; id <= last; ++id) {
                if (std::binary_search(
                        developerBanCardIds.begin(), developerBanCardIds.end(), id)) {
                    ++bannedCount;
                }
            }
            const std::size_t categoryCount =
                static_cast<std::size_t>(last - first + 1);
            return bannedCount * 100 >=
                   categoryCount * banCategoryOptimizationPercent;
        };
    const auto removeBanCardRange =
        [&developerBanCardIds](std::uint32_t first, std::uint32_t last) {
            developerBanCardIds.erase(
                std::remove_if(
                    developerBanCardIds.begin(), developerBanCardIds.end(),
                    [first, last](std::uint32_t id) {
                        return id >= first && id <= last;
                    }),
                developerBanCardIds.end());
        };
    if (shouldOptimizeBanCategory(60, 92)) {
        optimizedBanFeatures.emplace_back(
            0x7003F4, L"(开发者模式添加)ban僵尸卡");
        removeBanCardRange(60, 92);
    }
    if (shouldOptimizeBanCategory(93, 155)) {
        optimizedBanFeatures.emplace_back(
            0x7003F8, L"(开发者模式添加)ban礼盒卡");
        removeBanCardRange(93, 155);
    }

    constexpr std::size_t seedCardValueOffset = 0x500 + (0x7004DC - 0x700000);
    constexpr std::uint32_t seedCardValueCount = 156;
    // 每张卡占9字节：启用标记、阳光 DWORD、冷却 DWORD；0值按“默认”显示。
    for (std::uint32_t id = 0; id < seedCardValueCount; ++id) {
        const std::size_t itemOffset = seedCardValueOffset + id * 9;
        const std::uint8_t enabledFlag =
            itemOffset < data.size() ? data[itemOffset] : 0;
        if (enabledFlag == 0) {
            continue;
        }
        const auto sun = static_cast<std::int32_t>(
            ReadDword(data, itemOffset + 1));
        const auto cooldown = static_cast<std::int32_t>(
            ReadDword(data, itemOffset + 5));
        seedCardValues.push_back({
            id,
            sun == 0 ? -1 : sun,
            cooldown == 0 ? -1 : cooldown
        });
    }
    const auto findSeedCardValue =
        [&seedCardValues](std::uint32_t id) -> const SeedCardValueItem* {
            const auto found = std::find_if(
                seedCardValues.begin(), seedCardValues.end(),
                [id](const SeedCardValueItem& item) { return item.id == id; });
            return found == seedCardValues.end() ? nullptr : &*found;
        };
    std::stable_sort(
        cards.begin(), cards.end(),
        [&findSeedCardValue](const CardItem& left, const CardItem& right) {
            return findSeedCardValue(left.id) != nullptr &&
                   findSeedCardValue(right.id) == nullptr;
        });

    // 扫描内置地址表：数值类、布尔功能和未标记非零值分别收集，避免混入错误矩阵。
    // 文件 0x0000~0x04FF 映射到 0x7B4000~0x7B44FF。
    for (const auto& item : kDiyAddresses) {
        std::size_t fileOffset = 0;
        bool mapped = false;
        if (item.address >= 0x700200 && item.address < 0x701000) {
            // 文件 0x0500~0x14FF 映射到 0x700000~0x700FFF。
            fileOffset = 0x500 + (item.address - 0x700000);
            mapped = true;
        }
        if (!mapped || fileOffset + 4 > data.size()) {
            continue;
        }

        const std::uint32_t value = ReadDword(data, fileOffset);
        if (value == 0) {
            continue;
        }
        if (IsInternalDiyAddress(item.address) || IsDefaultDiyValue(item.address, value)) {
            continue;
        }

        if (IsDiyFeatureBlacklisted(item.address)) {
            continue;
        } else if (item.isValue) {
            values.push_back({item.address, value, DisplayName(item)});
        } else if (value == 1) {
            enabled.emplace_back(item.address, DisplayName(item));
        } else {
            unmarked.push_back({item.address, value, DisplayName(item)});
        }
    }
    for (const auto& item : optimizedBanFeatures) {
        // 插件优化项只在开发者输出可见，并与 DIY 原本已经开启的同地址功能去重。
        const bool alreadyEnabled = std::any_of(
            enabled.begin(), enabled.end(),
            [&item](const auto& enabledItem) {
                return enabledItem.first == item.first;
            });
        if (!alreadyEnabled) {
            enabled.push_back(item);
        }
    }

    // 读取植物自定义血量、消失时间和更新速度三个扩展数组。
    // 文件 0xF000 起依次映射自定义血量、消失时间和更新速度。
    constexpr std::size_t healthOffset = 0xF000;
    constexpr std::size_t disappearOffset = 0xF300;
    constexpr std::size_t speedOffset = 0xF600;
    constexpr std::uint32_t healthAddress = 0x8E4E00;
    constexpr std::uint32_t disappearAddress = 0x8E5100;
    constexpr std::uint32_t speedAddress = 0x8E5400;

    for (std::uint32_t id = 0; id <= 0xBC; ++id) {
        const wchar_t* plant = FindPlantName(id);
        const std::wstring plantName = plant
            ? FirstAliasName(plant)
            : (L"植物ID " + NumberText(id));

        const std::size_t healthAt = healthOffset + id * 4;
        const std::size_t disappearAt = disappearOffset + id * 4;
        if (healthAt + 4 <= data.size()) {
            const auto value = ReadDword(data, healthAt);
            if (value != 0) {
                values.push_back({healthAddress + id * 4, value, plantName + L"的血量"});
            }
        }
        if (disappearAt + 4 <= data.size()) {
            const auto value = ReadDword(data, disappearAt);
            if (value != 0) {
                values.push_back({disappearAddress + id * 4, value, plantName + L"的消失时间"});
            }
        }
    }

    // 0x8E5400~0x8E54F0 为 Byte 类型。
    for (std::uint32_t id = 0; id <= 0xF0; ++id) {
        const std::size_t speedAt = speedOffset + id;
        if (speedAt >= data.size() || data[speedAt] == 0) {
            continue;
        }
        const wchar_t* plant = FindPlantName(id);
        const std::wstring plantName = plant
            ? FirstAliasName(plant)
            : (L"植物ID " + NumberText(id));
        values.push_back({speedAddress + id, data[speedAt], plantName + L"的更新速度"});
    }

    std::wostringstream output;
    // 以下先生成普通用户可读说明；includeMatrix 只控制地址和开发矩阵的附加输出。
    output << L"DIY文件分析结果\r\n\r\n";
    output << L"关卡名称\r\n";
    if (levelName.empty()) {
        output << L"无\r\n";
    } else {
        output << levelName << L"\r\n";
    }
    output << L"\r\n";
    output << L"开局提示\r\n";
    if (startLevelMessage.empty()) {
        output << L"无\r\n";
    } else {
        output << startLevelMessage << L"\r\n";
    }

    output << L"\r\n关卡初始属性\r\n";
    constexpr const wchar_t* difficultyNames[] = {
        L"未定", L"简单", L"一般", L"困难", L"地狱"
    };
    if (difficulty < std::size(difficultyNames)) {
        output << difficultyNames[difficulty] << L"难度的关卡\r\n";
    } else {
        output << L"未知难度的关卡\r\n";
    }
    output << L"出怪" << totalWaves << L"轮\r\n";
    if (spawnMultiplier == 0) {
        output << L"出怪倍率默认\r\n";
    } else {
        output << L"出怪倍率" << spawnMultiplier << L"倍\r\n";
    }
    if (instantSpawn) {
        output << L"开局马上出怪\r\n";
    } else if (waveLength == 0 || waveLength == 1800) {
        output << L"开局波长默认\r\n";
    } else {
        output << L"开局波长" << waveLength << L"\r\n";
    }
    if (infiniteSun) {
        output << L"全局无限阳光\r\n";
    } else if (initialSun == 0 || initialSun == 50) {
        output << L"开局阳光默认\r\n";
    } else {
        output << L"开局阳光" << initialSun << L"\r\n";
    }
    if (bgm == 0) {
        output << L"BGM跟随场景\r\n";
    } else if (bgm < std::size(kBgmNames)) {
        output << L"BGM修改为" << kBgmNames[bgm] << L"\r\n";
    } else {
        output << L"BGM修改为" << bgm << L"\r\n";
    }

    const auto modifiedRowSpawnTypeCount = static_cast<std::size_t>(std::count_if(
        rowSpawnTypes.begin(), rowSpawnTypes.end(),
        [](std::uint8_t type) { return type != 0; }));
    if (modifiedRowSpawnTypeCount != 0) {
        constexpr const wchar_t* rowSpawnTypeNames[] = {
            L"默认出怪", L"禁用出怪", L"陆地出怪", L"水路出怪"
        };
        output << L"\r\n已修改出怪类型\r\n";
        for (std::size_t row = 0; row < rowSpawnTypes.size(); ++row) {
            const std::uint8_t type = rowSpawnTypes[row];
            if (type == 0) {
                continue;
            }
            output << L"第" << row + 1 << L"行出怪类型为\"";
            if (type < std::size(rowSpawnTypeNames)) {
                output << rowSpawnTypeNames[type];
            } else {
                output << L"未知类型" << static_cast<std::uint32_t>(type);
            }
            output << L"\"\r\n";
        }
    }

    if (!placedPlants.empty()) {
        output << L"\r\n开局种植的植物:\r\n";
        for (std::size_t index = 0; index < placedPlants.size();) {
            const auto& plant = placedPlants[index];
            std::size_t end = index + 1;
            while (end < placedPlants.size() &&
                   placedPlants[end].row == plant.row &&
                   placedPlants[end].column == plant.column &&
                   placedPlants[end].id == plant.id) {
                ++end;
            }
            const wchar_t* knownName = FindPlantName(plant.id);
            const std::wstring name = knownName != nullptr
                ? FirstAliasName(knownName)
                : (L"未知植物ID " + NumberText(plant.id));
            output << plant.row + 1 << L"行" << plant.column + 1 << L"列 "
                   << name << L" * " << end - index << L"\r\n";
            index = end;
        }
    }

    if (!placedZombies.empty()) {
        output << L"\r\n开局放置的僵尸:\r\n";
        for (std::size_t index = 0; index < placedZombies.size();) {
            const auto& zombie = placedZombies[index];
            std::size_t end = index + 1;
            while (end < placedZombies.size() &&
                   placedZombies[end].row == zombie.row &&
                   placedZombies[end].xBits == zombie.xBits &&
                   placedZombies[end].id == zombie.id) {
                ++end;
            }
            const std::wstring name = zombie.id < std::size(kZombiePlacementNames)
                ? kZombiePlacementNames[zombie.id]
                : (L"未知僵尸ID " + NumberText(zombie.id));
            output << zombie.row + 1 << L"行 X坐标为" << CoordinateText(zombie.x)
                   << L" " << name << L" * " << end - index << L"\r\n";
            index = end;
        }
    }

    output << L"\r\n";
    if (!fixedCardMode && !conveyorMode) {
        output << L"卡牌配置（卡槽数量：" << slotCount << L"，自选卡模式）\r\n";
    } else {
        output << L"卡牌配置（卡槽数量：" << slotCount << L"，"
               << (fixedCardMode ? L"固定卡模式" : L"传送带模式") << L"）\r\n";
        for (const auto& card : cards) {
            const SeedCardValueItem* modifiedValue = findSeedCardValue(card.id);
            output << L"(ID:" << card.id << L")(SUN:";
            if (modifiedValue != nullptr && modifiedValue->sun != -1) {
                output << modifiedValue->sun;
            } else {
                output << L"默认";
            }
            output << L")(CD:";
            if (modifiedValue != nullptr && modifiedValue->cooldown != -1) {
                output << modifiedValue->cooldown;
            } else {
                output << L"默认";
            }
            output << L") " << card.name;
            if (conveyorMode) {
                output << L" (权重:" << card.weight << L")";
            }
            output << L"\r\n";
        }
    }

    output << L"\r\nban卡列表\r\n";
    const auto banCardName = [](std::uint32_t id) {
        const wchar_t* knownName = FindCardName(id);
        return knownName != nullptr
            ? DisplayCardName(id, FirstAliasName(knownName))
            : (L"ID " + NumberText(id));
    };
    std::vector<std::pair<std::uint32_t, std::uint32_t>> banCardRanges;
    std::vector<std::uint32_t> singleBanCards;
    for (std::size_t index = 0; index < banCardIds.size();) {
        const std::uint32_t start = banCardIds[index];
        std::uint32_t end = start;
        while (index + 1 < banCardIds.size() &&
               banCardIds[index + 1] == end + 1) {
            ++index;
            end = banCardIds[index];
        }
        if (end > start) {
            banCardRanges.emplace_back(start, end);
        } else {
            singleBanCards.push_back(start);
        }
        ++index;
    }
    for (const auto& range : banCardRanges) {
        output << L"从\"" << banCardName(range.first) << L"\" 到 \""
               << banCardName(range.second) << L"\"\r\n";
    }
    for (const std::uint32_t id : singleBanCards) {
        output << L"\"" << banCardName(id) << L"\"\r\n";
    }
    if (banCardIds.empty()) {
        output << L"无\r\n";
    }

    output << L"\r\n";
    const auto zombieCount = static_cast<std::size_t>(
        std::count(zombieSpawnFlags.begin(), zombieSpawnFlags.end(), true));
    output << L"出场僵尸（" << zombieCount << L"项）\r\n";
    for (std::size_t zombieId = 0; zombieId < zombieSpawnFlags.size(); ++zombieId) {
        if (!zombieSpawnFlags[zombieId]) {
            continue;
        }
        output << kZombieShortNames[zombieId];
        output << L"（级别:";
        if (modifyZombieLevels && zombieLevels[zombieId] != kDefaultZombieLevels[zombieId]) {
            output << zombieLevels[zombieId];
        } else {
            output << L"未修改";
        }
        output << L"/权重:";
        if (modifyZombieWeights && zombieWeights[zombieId] != kDefaultZombieWeights[zombieId]) {
            output << zombieWeights[zombieId];
        } else {
            output << L"未修改";
        }
        output << L"）";
        output << L"\r\n";
    }
    if (zombieCount == 0) {
        output << L"无\r\n";
    }

    output << L"\r\n";
    const auto isDeveloperAddedFeature =
        [](const std::wstring& description) {
            return description.rfind(L"(开发者模式添加)", 0) == 0;
        };
    const auto visibleEnabledCount = static_cast<std::size_t>(std::count_if(
        enabled.begin(), enabled.end(),
        [includeMatrix, &isDeveloperAddedFeature](const auto& item) {
            return includeMatrix || !isDeveloperAddedFeature(item.second);
        }));
    output << L"开启的功能（" << visibleEnabledCount << L"项）\r\n";
    for (const auto& item : enabled) {
        if (!includeMatrix && isDeveloperAddedFeature(item.second)) {
            continue;
        }
        output << item.second;
        if (includeMatrix) {
            output << L"  [0x" << HexAddress(item.first) << L"]";
        }
        output << L"\r\n";
    }
    if (visibleEnabledCount == 0) {
        output << L"无\r\n";
    }

    output << L"\r\n修改的数值（" << values.size() << L"项）\r\n";
    for (const auto& item : values) {
        output << item.description << L" = " << item.value;
        if (includeMatrix) {
            output << L"  [0x" << HexAddress(item.address) << L"]";
        }
        output << L"\r\n";
    }
    if (values.empty()) {
        output << L"无\r\n";
    }

    if (includeMatrix) {
        output << L"\r\n未标记的非零数据（" << unmarked.size()
               << L"项，暂不加入矩阵）\r\n";
    } else {
        output << L"\r\n其他数据（" << unmarked.size() << L"项）\r\n";
    }
    for (const auto& item : unmarked) {
        output << item.description << L" = " << item.value;
        if (includeMatrix) {
            output << L"  [0x" << HexAddress(item.address) << L"]";
        }
        output << L"\r\n";
    }
    if (unmarked.empty()) {
        output << L"无\r\n";
    }

    if (includeMatrix) {
        // 开发者模式矩阵按用途分组，格式保持可直接复制到 CE/汇编项目。
        output << L"\r\n// 数值类地址\r\n";
        output << L"diyValueAddress:\r\n";
        for (const auto& item : values) {
            if (IsDiyMatrixBlacklisted(item.address)) {
                continue;
            }
            output << L"dd " << HexAddress(item.address) << L"  // " << item.description << L"\r\n";
            output << L"dd #" << item.value << L"\r\n";
        }
        output << L"dd 00000000\r\ndd 00000000\r\n";

        output << L"\r\n// 非数值类地址\r\n";
        output << L"diyFeatureAddress:\r\n";
        for (const auto& item : enabled) {
            if (IsDiyMatrixBlacklisted(item.first)) {
                continue;
            }
            output << L"dd " << HexAddress(item.first) << L"  // " << item.second << L"\r\n";
        }
        output << L"dd 00000000\r\ndd 00000000\r\n";

        output << L"\r\n//整体特性控制\r\n";
        output << L"8E0700 + 23 * NEXTID:\r\n";
        output << (bgm == 0 ? L"db #-1" : (L"db #" + NumberText(bgm)))
               << L"  //bgm 默认则为-1\r\n";
        output << L"db #" << spawnMultiplier << L" //出怪倍率 默认则为0\r\n";
        output << (eliteOff ? L"db 01" : L"db 00") << L"  //关闭精英\r\n";
        output << (noCar ? L"db 01" : L"db 00") << L"  //开局无车\r\n";
        output << (noCooldown ? L"db 01" : L"db 00") << L"  //卡槽无冷却\r\n";
        output << (noGrave ? L"db 01" : L"db 00") << L"  //开局无墓\r\n";
        output << L"db " << HexByte(static_cast<std::uint8_t>(sunFallControl))
               << L"  //天降阳光控制 0为默认,1为强制降落,2为禁止降落,3为晴天\r\n";
        output << L"dd #" << (infiniteSun ? -1 : static_cast<std::int32_t>(
            initialSun == 0 ? 50 : initialSun)) << L" //初始阳光 -1则无限阳光\r\n";
        output << L"dd #" << (waveLength == 0 ? 1800 : waveLength)
               << L" //开局出怪时长 默认1800\r\n";
        output << L"dd 00000000 //游戏开始call --- 7FC为2时调用1次该call\r\n";
        output << L"dd 00000000 //关卡开始call --- 7FC为3时调用1次该call\r\n";
        output << L"dd 00000000 //波数事件call --- 557C增加时调用一次该call\r\n";
        output << L"dd 00000000 //diy杂项矩阵1 --- 输入对应diy地址则激活对应的diy功能\r\n";
        output << L"dd 00000000 //diy杂项矩阵1 --- 输入对应diy地址并修改对应的diy数值\r\n";

        if (fixedCardMode) {
            output << L"\r\n//卡槽控制\r\n";
            output << L"8DF800 + C * NEXTID: \r\n";
            output << L"//卡槽数量 + 0\r\n";
            output << L"db #" << slotCount << L"\r\n";
            output << L"//是否固定选卡 + 1\r\n";
            output << L"db 01\r\n";
            output << L"//选卡内容 + 2\r\n";
            for (std::size_t lineStart = 0; lineStart < cards.size(); lineStart += 5) {
                output << L"db";
                const std::size_t lineEnd = std::min(lineStart + 5, cards.size());
                for (std::size_t index = lineStart; index < lineEnd; ++index) {
                    output << L" #" << cards[index].id;
                }
                output << L"\r\n";
            }
        } else if (conveyorMode) {
            output << L"\r\n//传送带卡片\r\n";
            output << L"conveyorCard:\r\n";
            for (const auto& card : cards) {
                output << L"dd #" << card.id << L"\r\n";
                if (card.weight == 0) {
                    output << L"dd 00000000\r\n";
                } else {
                    output << L"dd #" << card.weight << L"\r\n";
                }
            }
            output << L"dd FFFFFFFF\r\n";
        }

        output << L"\r\nBanCardId://ban卡表\r\n";
        for (const std::uint32_t id : developerBanCardIds) {
            if (id == 0) {
                output << L"dd #-1\r\n";
            } else {
                output << L"dd #" << id << L"\r\n";
            }
        }
        output << L"dd 00000000\r\n";

        if (!seedCardValues.empty()) {
            output << L"\r\n//卡片阳光冷却表\r\n";
            output << L"SeedCardValue:\r\n";
            for (const auto& item : seedCardValues) {
                output << L"dd #" << item.id << L"\r\n";
                output << L"dd #" << item.sun << L"\r\n";
                output << L"dd #" << item.cooldown << L"\r\n";
            }
            output << L"dd FFFFFFFF\r\n";
        }

        if (modifyZombieWeights) {
            output << L"\r\n// 出怪权重\r\n";
            output << L"zombieWeight:\r\n";
            for (std::size_t zombieId = 0; zombieId < zombieWeights.size(); ++zombieId) {
                if (zombieWeights[zombieId] == kDefaultZombieWeights[zombieId]) {
                    continue;
                }
                output << L"dd #" << (zombieId == 0 ? 33 : zombieId) << L"\r\n";
                if (zombieWeights[zombieId] == 0) {
                    output << L"dd 00000000\r\n";
                } else {
                    output << L"dd #" << zombieWeights[zombieId] << L"\r\n";
                }
            }
            output << L"dd 00000000\r\n";
        }

        if (modifyZombieLevels) {
            output << L"\r\n// 出怪级别\r\n";
            output << L"zombieLevel:\r\n";
            for (std::size_t zombieId = 0; zombieId < zombieLevels.size(); ++zombieId) {
                if (zombieLevels[zombieId] == kDefaultZombieLevels[zombieId]) {
                    continue;
                }
                output << L"dd #" << (zombieId == 0 ? 33 : zombieId) << L"\r\n";
                if (zombieLevels[zombieId] == 0) {
                    output << L"dd 00000000\r\n";
                } else {
                    output << L"dd #" << zombieLevels[zombieId] << L"\r\n";
                }
            }
            output << L"dd 00000000\r\n";
        }

        output << L"\r\n// 开局提示\r\n";
        output << L"startLevelMessage:\r\n";
        const std::size_t messageTextSize =
            startLevelMessageBytes.empty() ? 0 : startLevelMessageBytes.size() - 1;
        for (std::size_t lineStart = 0; lineStart < messageTextSize; lineStart += 20) {
            const std::size_t lineEnd = std::min(lineStart + 20, messageTextSize);
            output << L"db ";
            for (std::size_t index = lineStart; index < lineEnd; ++index) {
                if (index != lineStart) {
                    output << L" ";
                }
                output << HexByte(startLevelMessageBytes[index]);
            }
            output << L"\r\n";
        }
        output << L"db 00\r\n";

        output << L"\r\n810000+40*ZID:  // 名称\r\n";
        output << L"db";
        const std::size_t levelNameTextSize =
            levelNameBytes.empty() ? 0 : levelNameBytes.size() - 1;
        for (std::size_t index = 0; index < levelNameTextSize; ++index) {
            output << L" " << HexByte(levelNameBytes[index]);
        }
        output << L" 00 00\r\n";
        output << L"810012+40* ZID:  //场景,波数,难度\r\n";
        output << L"db #" << TwoDigitNumber(scene) << L" //场景\r\n";
        output << L"db #" << TwoDigitNumber(totalWaves) << L" //波数\r\n";
        output << L"db #" << TwoDigitNumber(difficulty) << L" //关卡名称颜色\r\n";
        output << L"81001D+40*ZID:// 出怪列表\r\n";
        for (std::size_t zombieId = 0; zombieId < zombieSpawnFlags.size(); ++zombieId) {
            output << (zombieSpawnFlags[zombieId] ? L"db 01" : L"db 00")
                   << L"  // " << kZombieShortNames[zombieId] << L"\r\n";
        }

        if (modifiedRowSpawnTypeCount != 0) {
            output << L"\r\n// 设置每行出怪类型：主动读取关卡对象指针并检查两层空指针\r\n";
            output << L"SetRowSpawnTypeCall:\r\n";
            output << L"push eax\r\n";
            output << L"mov eax,[006A9EC0]\r\n";
            output << L"test eax,eax\r\n";
            output << L"je short SetRowSpawnTypeRestore\r\n";
            output << L"mov eax,[eax+768]\r\n";
            output << L"test eax,eax\r\n";
            output << L"je short SetRowSpawnTypeRestore\r\n";
            for (std::size_t row = 0; row < rowSpawnTypes.size(); ++row) {
                const std::uint8_t fileType = rowSpawnTypes[row];
                if (fileType == 0 || fileType > 3) {
                    continue;
                }
                const std::uint32_t gameType = fileType - 1;
                output << L"mov dword ptr [eax+" << std::uppercase << std::hex
                       << (0x5D8 + row * 4) << std::dec << L"],#"
                       << gameType << L" // 第" << row + 1 << L"行：";
                if (fileType == 1) {
                    output << L"禁用出怪";
                } else if (fileType == 2) {
                    output << L"陆地出怪";
                } else {
                    output << L"水路出怪";
                }
                output << L"\r\n";
            }
            output << L"SetRowSpawnTypeRestore:\r\n";
            output << L"pop eax\r\n";
            output << L"ret\r\n";
        }

        // 放置 Call 位于开发者文本尾部；每条记录使用三个字节，减少注入空间。
        if (!placedPlants.empty()) {
            const bool useBytePlantData = std::all_of(
                placedPlants.begin(), placedPlants.end(), [](const PlacedPlant& plant) {
                    return plant.row <= 0xFF && plant.column <= 0xFF;
                });
            output << L"\r\n// 开局种植植物：共用一个植物 Call 循环\r\n";
            output << L"PlantCall:\r\n";
            output << L"pushad\r\n";
            output << L"mov esi,PlantCallData\r\n";
            output << L"PlantCallLoop:\r\n";
            if (useBytePlantData) {
                output << L"cmp esi,PlantCallDataEnd\r\n";
                output << L"jae short PlantCallDone\r\n";
            } else {
                output << L"cmp esi,PlantCallDataEnd\r\n";
                output << L"jae short PlantCallDone\r\n";
            }
            if (useBytePlantData) {
                output << L"movzx eax,byte ptr [esi] //植物ID\r\n";
                output << L"push eax\r\n";
                output << L"movzx eax,byte ptr [esi+1] //行\r\n";
                output << L"push eax\r\n";
                output << L"movzx eax,byte ptr [esi+2] //列\r\n";
                output << L"push eax\r\n";
            } else {
                output << L"movzx eax,byte ptr [esi] //植物ID\r\n";
                output << L"push eax\r\n";
                output << L"push dword ptr [esi+1] //行\r\n";
                output << L"push dword ptr [esi+5] //列\r\n";
            }
            output << L"call 0082B4DD\r\n";
            output << (useBytePlantData ? L"add esi,03\r\n" : L"add esi,09\r\n");
            output << L"jmp short PlantCallLoop\r\n";
            output << L"PlantCallDone:\r\n";
            output << L"popad\r\n";
            output << L"ret\r\n";
            output << L"PlantCallData:\r\n";
            for (const auto& plant : placedPlants) {
                const wchar_t* knownName = FindPlantName(plant.id);
                const std::wstring name = knownName != nullptr
                    ? FirstAliasName(knownName)
                    : (L"未知植物ID " + NumberText(plant.id));
                if (useBytePlantData) {
                    output << L"db #" << plant.id << L",#"
                           << plant.row << L",#" << plant.column;
                } else {
                    output << L"db #" << plant.id << L"\r\n";
                    output << L"dd #" << plant.row << L",#" << plant.column;
                }
                output << L" // " << name << L"，" << plant.row + 1 << L"行"
                       << plant.column + 1 << L"列\r\n";
            }
            output << L"PlantCallDataEnd:\r\n";
        }

        if (!placedZombies.empty()) {
            const bool useByteZombieData = std::all_of(
                placedZombies.begin(), placedZombies.end(), [](const PlacedZombie& zombie) {
                    const std::int32_t column = std::max<std::int32_t>(0,
                        static_cast<std::int32_t>((zombie.x - 10.0f) / 80.0f));
                    return zombie.row <= 0xFF && column <= 0xFF;
                });
            output << L"\r\n// 开局放置僵尸：共用一个僵尸 Call 循环\r\n";
            output << L"ZombieCall:\r\n";
            output << L"pushad\r\n";
            output << L"mov esi,ZombieCallData\r\n";
            output << L"ZombieCallLoop:\r\n";
            if (useByteZombieData) {
                output << L"cmp esi,ZombieCallDataEnd\r\n";
                output << L"jae short ZombieCallDone\r\n";
            } else {
                output << L"cmp esi,ZombieCallDataEnd\r\n";
                output << L"jae short ZombieCallDone\r\n";
            }
            output << L"mov ecx,[006A9EC0]\r\n";
            output << L"mov ecx,[ecx+768]\r\n";
            output << L"mov ecx,[ecx+160]\r\n";
            if (useByteZombieData) {
                output << L"movzx eax,byte ptr [esi+1] //行\r\n";
                output << L"movzx edx,byte ptr [esi+2] //列\r\n";
                output << L"push edx\r\n";
                output << L"movzx edx,byte ptr [esi] //僵尸类型\r\n";
                output << L"push edx\r\n";
            } else {
                output << L"mov eax,[esi+1] //行\r\n";
                output << L"push dword ptr [esi+5] //列\r\n";
                output << L"movzx edx,byte ptr [esi] //僵尸类型\r\n";
                output << L"push edx\r\n";
            }
            output << L"call 0042A0F0\r\n";
            output << (useByteZombieData ? L"add esi,03\r\n" : L"add esi,09\r\n");
            output << L"jmp short ZombieCallLoop\r\n";
            output << L"ZombieCallDone:\r\n";
            output << L"popad\r\n";
            output << L"ret\r\n";
            output << L"ZombieCallData:\r\n";
            for (const auto& zombie : placedZombies) {
                const std::int32_t column = std::max<std::int32_t>(0,
                    static_cast<std::int32_t>((zombie.x - 10.0f) / 80.0f));
                const std::wstring name = zombie.id < std::size(kZombiePlacementNames)
                    ? kZombiePlacementNames[zombie.id]
                    : (L"未知僵尸ID " + NumberText(zombie.id));
                if (useByteZombieData) {
                    output << L"db #" << zombie.id << L",#" << zombie.row
                           << L",#" << column;
                } else {
                    output << L"db #" << zombie.id << L"\r\n";
                    output << L"dd #" << zombie.row << L",#" << column;
                }
                output << L" // " << name << L"，"
                       << zombie.row + 1 << L"行，X坐标"
                       << CoordinateText(zombie.x) << L"\r\n";
            }
            output << L"ZombieCallDataEnd:\r\n";
        }
    }
    return output.str();
}

// 将宽字符结果转换为带 UTF-8 BOM 的 TXT，并使用 Windows API 完整写入。
bool SaveUtf8(const std::wstring& path, const std::wstring& text) {
    const int bytesNeeded = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
                                                nullptr, 0, nullptr, nullptr);
    if (bytesNeeded <= 0) {
        return false;
    }
    std::string utf8(static_cast<std::size_t>(bytesNeeded), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
                        utf8.data(), bytesNeeded, nullptr, nullptr);
    FileHandle output;
    output.value = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
    if (output.value == INVALID_HANDLE_VALUE) {
        return false;
    }
    const unsigned char bom[] = {0xEF, 0xBB, 0xBF};
    DWORD written = 0;
    if (!WriteFile(output.value, bom, sizeof(bom), &written, nullptr) || written != sizeof(bom)) {
        return false;
    }
    written = 0;
    return WriteFile(output.value, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr) &&
           written == utf8.size();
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
    SaveLastFile(path);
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
    SaveDeveloperMode();
    if (!g_loadedPath.empty()) {
        SetWindowTextW(g_result, (g_developerMode ? g_developerOutput : g_detailsOutput).c_str());
    }
    EnableWindow(g_export, !g_loadedPath.empty() ? TRUE : FALSE);
    MessageBoxW(window,
                g_developerMode ? L"开发者模式已开启。" : L"开发者模式已关闭。",
                L"β版DIY文件读取器", MB_ICONINFORMATION);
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
            MessageBoxW(window,
                        L"β版DIY文件读取器\r\n"
                        L"版本：v1.0\r\n\r\n"
                        L"项目开发：Dr_xh\r\n"
                        L"协作开发：Codex",
                        L"关于 β版DIY文件读取器",
                        MB_OK | MB_ICONINFORMATION);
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
    InitializeConfig();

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
        SaveDeveloperMode();
        PrintCommandLine(L"Developer mode enabled.");
        LocalFree(arguments);
        return 0;
    }
    if (arguments && argumentCount == 3 &&
        std::wstring(arguments[1]) == L"-ddtrl" &&
        std::wstring(arguments[2]) == L"-xhtrl") {
        // 受限命令：关闭开发者模式并持久化。
        g_developerMode = false;
        SaveDeveloperMode();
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
            SaveLastFile(inputPath);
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
