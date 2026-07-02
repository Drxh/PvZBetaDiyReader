#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0501
#include <windows.h>

#include "text_utils.h"

#include <iomanip>
#include <sstream>

namespace pvz {

// 生成不补位的十进制文本，供普通数值说明使用。
std::wstring NumberText(std::uint32_t value) {
    std::wostringstream stream;
    stream << value;
    return stream.str();
}

// 生成至少两位的十进制文本，供场景、波数和难度矩阵使用。
std::wstring TwoDigitNumber(std::uint32_t value) {
    std::wostringstream stream;
    stream << std::setw(2) << std::setfill(L'0') << value;
    return stream.str();
}

// 生成固定八位的大写十六进制地址，保持开发者矩阵地址格式一致。
std::wstring HexAddress(std::uint32_t value) {
    std::wostringstream stream;
    stream << std::uppercase << std::hex << std::setw(8)
           << std::setfill(L'0') << value;
    return stream.str();
}

// 生成固定两位的大写十六进制字节，供 db 数据行使用。
std::wstring HexByte(std::uint8_t value) {
    std::wostringstream stream;
    stream << std::uppercase << std::hex << std::setw(2)
           << std::setfill(L'0') << static_cast<unsigned int>(value);
    return stream.str();
}

// 使用 Windows CP936 转码，将 DIY 文件里的零结尾 GBK 字节还原为宽字符文本。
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

} // namespace pvz
