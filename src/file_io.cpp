#include "file_io.h"

#include <windows.h>

#include <algorithm>
#include <sstream>

namespace pvz {
namespace {

// 将Windows错误代码转换为普通十进制文本。
std::wstring NumberText(std::uint32_t value) {
    std::wostringstream stream;
    stream << value;
    return stream.str();
}

// 自动关闭Windows文件句柄，避免异常返回时泄漏资源。
struct FileHandle {
    HANDLE value = INVALID_HANDLE_VALUE;
    ~FileHandle() {
        if (value != INVALID_HANDLE_VALUE) CloseHandle(value);
    }
};

} // namespace

// 提取完整路径的父目录。
std::wstring ParentDirectory(const std::wstring& path) {
    const auto separator = path.find_last_of(L"\\/");
    return separator == std::wstring::npos ? L"" : path.substr(0, separator);
}

// 使用CreateFileW和ReadFile完整读取文件，并清空旧缓冲。
bool ReadWholeFile(
    const std::wstring& path,
    std::vector<std::uint8_t>& data,
    std::wstring& error) {
    std::vector<std::uint8_t>().swap(data);
    error.clear();
    FileHandle file;
    file.value = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                             OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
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
        const DWORD requested = static_cast<DWORD>(std::min<std::size_t>(
            data.size() - total, static_cast<std::size_t>(0x40000000)));
        if (!ReadFile(file.value, data.data() + total, requested, &chunk, nullptr)) {
            error = L"ReadFile 读取失败，错误代码：" + NumberText(GetLastError());
            return false;
        }
        if (chunk == 0) break;
        total += chunk;
    }
    if (total != data.size()) {
        error = L"文件没有被完整读取。";
        return false;
    }
    return true;
}

// 将宽字符文本转换为带BOM的UTF-8文件。
bool SaveUtf8(const std::wstring& path, const std::wstring& text) {
    const int bytesNeeded = WideCharToMultiByte(
        CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
        nullptr, 0, nullptr, nullptr);
    if (bytesNeeded <= 0) return false;
    std::string utf8(static_cast<std::size_t>(bytesNeeded), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
                        utf8.data(), bytesNeeded, nullptr, nullptr);
    FileHandle output;
    output.value = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (output.value == INVALID_HANDLE_VALUE) return false;
    const unsigned char bom[] = {0xEF, 0xBB, 0xBF};
    DWORD written = 0;
    if (!WriteFile(output.value, bom, sizeof(bom), &written, nullptr) ||
        written != sizeof(bom)) return false;
    written = 0;
    return WriteFile(output.value, utf8.data(), static_cast<DWORD>(utf8.size()),
                     &written, nullptr) && written == utf8.size();
}

} // namespace pvz
