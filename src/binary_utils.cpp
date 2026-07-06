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

// 将 FLOAT 按原始 IEEE-754 位模式导出为 DWORD，不改变任何二进制位。
std::uint32_t FloatBits(float value) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

// 按小端序写入 WORD，供各模块生成紧凑二进制数据表。
void AppendWordBytes(
    std::vector<std::uint8_t>& bytes,
    std::uint16_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value));
    bytes.push_back(static_cast<std::uint8_t>(value >> 8));
}

// 按小端序写入 DWORD，供各模块生成紧凑二进制数据表。
void AppendDwordBytes(
    std::vector<std::uint8_t>& bytes,
    std::uint32_t value) {
    for (std::uint32_t shift = 0; shift < 32; shift += 8) {
        bytes.push_back(static_cast<std::uint8_t>(value >> shift));
    }
}

} // namespace pvz
