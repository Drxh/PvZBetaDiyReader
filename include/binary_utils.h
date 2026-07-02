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

} // namespace pvz
