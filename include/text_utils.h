#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace pvz {

// 将无符号整数转换为普通十进制文本。
std::wstring NumberText(std::uint32_t value);

// 将无符号整数转换为至少两位、左侧补零的十进制文本。
std::wstring TwoDigitNumber(std::uint32_t value);

// 将地址转换为不带 0x 前缀的八位大写十六进制文本。
std::wstring HexAddress(std::uint32_t value);

// 将单字节转换为两位大写十六进制文本。
std::wstring HexByte(std::uint8_t value);

// 将零结尾的 CP936/GBK 字节转换为宽字符文本。
std::wstring DecodeGbk(const std::vector<std::uint8_t>& bytes);

} // namespace pvz
