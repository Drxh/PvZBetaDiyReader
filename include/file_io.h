#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace pvz {

// 返回完整路径的父目录；路径不含目录分隔符时返回空字符串。
std::wstring ParentDirectory(const std::wstring& path);

// 使用Windows API完整读取文件，并在读取前清空旧缓冲。
bool ReadWholeFile(
    const std::wstring& path,
    std::vector<std::uint8_t>& data,
    std::wstring& error);

// 将宽字符文本以带BOM的UTF-8格式写入文件。
bool SaveUtf8(const std::wstring& path, const std::wstring& text);

} // namespace pvz
