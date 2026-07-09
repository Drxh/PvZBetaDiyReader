#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0501
#include <windows.h>
#include <wincrypt.h>

#include "app_config.h"

#include <cstdint>
#include <vector>

#include "file_io.h"

namespace pvz {
namespace {

// 将 DPAPI 返回的二进制密文编码为可安全写入 INI 的 Base64 文本。
std::wstring Base64Encode(const BYTE* data, DWORD size) {
    constexpr wchar_t alphabet[] =
        L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::wstring output;
    for (DWORD index = 0; index < size; index += 3) {
        const std::uint32_t block =
            (static_cast<std::uint32_t>(data[index]) << 16) |
            (index + 1 < size ? static_cast<std::uint32_t>(data[index + 1]) << 8 : 0) |
            (index + 2 < size ? static_cast<std::uint32_t>(data[index + 2]) : 0);
        output.push_back(alphabet[(block >> 18) & 0x3F]);
        output.push_back(alphabet[(block >> 12) & 0x3F]);
        output.push_back(index + 1 < size ? alphabet[(block >> 6) & 0x3F] : L'=');
        output.push_back(index + 2 < size ? alphabet[block & 0x3F] : L'=');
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

// 将 INI 中的 Base64 文本还原为二进制密文，并检查长度及字符合法性。
bool Base64Decode(const std::wstring& text, std::vector<BYTE>& output) {
    if (text.empty() || text.size() % 4 != 0) return false;
    output.clear();
    for (std::size_t index = 0; index < text.size(); index += 4) {
        const int a = Base64Value(text[index]);
        const int b = Base64Value(text[index + 1]);
        const int c = text[index + 2] == L'=' ? 0 : Base64Value(text[index + 2]);
        const int d = text[index + 3] == L'=' ? 0 : Base64Value(text[index + 3]);
        if (a < 0 || b < 0 || c < 0 || d < 0) return false;
        const std::uint32_t block =
            (static_cast<std::uint32_t>(a) << 18) |
            (static_cast<std::uint32_t>(b) << 12) |
            (static_cast<std::uint32_t>(c) << 6) |
            static_cast<std::uint32_t>(d);
        output.push_back(static_cast<BYTE>((block >> 16) & 0xFF));
        if (text[index + 2] != L'=') output.push_back(static_cast<BYTE>((block >> 8) & 0xFF));
        if (text[index + 3] != L'=') output.push_back(static_cast<BYTE>(block & 0xFF));
    }
    return true;
}

// 使用当前 Windows 用户的 DPAPI 加密开发者模式状态。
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

// 解码并使用 DPAPI 解密开发者模式状态。
bool UnprotectDeveloperMode(const std::wstring& encoded, bool& enabled) {
    std::vector<BYTE> binary;
    if (!Base64Decode(encoded, binary)) return false;
    DATA_BLOB source{static_cast<DWORD>(binary.size()), binary.data()};
    DATA_BLOB plain{};
    if (!CryptUnprotectData(&source, nullptr, nullptr, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &plain)) {
        return false;
    }
    const bool valid = plain.cbData >= sizeof(wchar_t);
    if (valid) enabled = *reinterpret_cast<const wchar_t*>(plain.pbData) == L'1';
    LocalFree(plain.pbData);
    return valid;
}

}  // namespace

void SaveDeveloperMode(const AppConfig& config) {
    const std::wstring encrypted = ProtectDeveloperMode(config.developerMode);
    if (!encrypted.empty()) {
        WritePrivateProfileStringW(
            L"Security", L"DeveloperMode", encrypted.c_str(), config.configPath.c_str());
    }
}

void InitializeConfig(AppConfig& config) {
    wchar_t executablePath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, executablePath, MAX_PATH);
    config.configPath = ParentDirectory(executablePath) + L"\\config.ini";

    wchar_t lastDirectory[MAX_PATH] = {};
    GetPrivateProfileStringW(
        L"Reader", L"LastDirectory", L"", lastDirectory, MAX_PATH, config.configPath.c_str());
    config.lastDirectory = lastDirectory;
    if (config.lastDirectory.empty()) config.lastDirectory = ParentDirectory(executablePath);

    wchar_t lastFile[MAX_PATH] = {};
    GetPrivateProfileStringW(
        L"Reader", L"LastFile", L"", lastFile, MAX_PATH, config.configPath.c_str());
    config.lastFile = lastFile;

    wchar_t encryptedMode[2048] = {};
    GetPrivateProfileStringW(
        L"Security", L"DeveloperMode", L"", encryptedMode, 2048, config.configPath.c_str());
    if (!UnprotectDeveloperMode(encryptedMode, config.developerMode)) {
        config.developerMode = false;
    }

    WritePrivateProfileStringW(
        L"Reader", L"LastDirectory", config.lastDirectory.c_str(), config.configPath.c_str());
    WritePrivateProfileStringW(
        L"Reader", L"LastFile", config.lastFile.c_str(), config.configPath.c_str());
    SaveDeveloperMode(config);
}

void SaveLastFile(AppConfig& config, const std::wstring& filePath) {
    config.lastFile = filePath;
    config.lastDirectory = ParentDirectory(filePath);
    WritePrivateProfileStringW(
        L"Reader", L"LastDirectory", config.lastDirectory.c_str(), config.configPath.c_str());
    WritePrivateProfileStringW(
        L"Reader", L"LastFile", config.lastFile.c_str(), config.configPath.c_str());
}

}  // namespace pvz
