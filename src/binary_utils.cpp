#include "binary_utils.h"

#include <cstring>

namespace pvz {

// 从指定文件偏移读取小端 DWORD；数据不足四字节时按旧版兼容规则返回 0。
std::uint32_t ReadDword(
    const std::vector<std::uint8_t>& data,
    std::size_t offset) {
    if (offset + 4 > data.size()) {
        return 0;
    }
    return static_cast<std::uint32_t>(data[offset]) |
           (static_cast<std::uint32_t>(data[offset + 1]) << 8) |
           (static_cast<std::uint32_t>(data[offset + 2]) << 16) |
           (static_cast<std::uint32_t>(data[offset + 3]) << 24);
}

// 复用 ReadDword 取得原始位模式，再按 IEEE-754 解释为单精度浮点数。
float ReadFloat(
    const std::vector<std::uint8_t>& data,
    std::size_t offset) {
    const std::uint32_t bits = ReadDword(data, offset);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

} // namespace pvz
