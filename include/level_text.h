#pragma once

#include <cstdint>
#include <vector>

namespace pvz {

// 读取零结尾的关卡名称原始字节。
std::vector<std::uint8_t> ReadLevelNameBytes(
    const std::vector<std::uint8_t>& data);

// 读取零结尾的开局提示原始字节。
std::vector<std::uint8_t> ReadStartLevelMessageBytes(
    const std::vector<std::uint8_t>& data);

} // namespace pvz
