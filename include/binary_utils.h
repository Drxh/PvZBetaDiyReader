#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace pvz {

// 按小端序读取 DWORD；旧版短文件越界时返回 0。
std::uint32_t ReadDword(
    const std::vector<std::uint8_t>& data,
    std::size_t offset);

// 按 IEEE-754 小端格式读取 FLOAT；越界时返回 0。
float ReadFloat(
    const std::vector<std::uint8_t>& data,
    std::size_t offset);

// 把 FLOAT 原样转为 DWORD 位模式，供开发者汇编保留浮点坐标。
std::uint32_t FloatBits(float value);

// 按小端序把 WORD 写入字节向量。
void AppendWordBytes(
    std::vector<std::uint8_t>& bytes,
    std::uint16_t value);

// 按小端序把 DWORD 写入字节向量。
void AppendDwordBytes(
    std::vector<std::uint8_t>& bytes,
    std::uint32_t value);

} // namespace pvz
