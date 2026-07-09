#include "level_text.h"

namespace pvz {
namespace {

// 从指定偏移读取定长区域，遇到 00 提前结束，并保证结果始终带结束符。
std::vector<std::uint8_t> ReadTerminatedBytes(
    const std::vector<std::uint8_t>& data,
    std::size_t offset,
    std::size_t capacity) {
    std::vector<std::uint8_t> bytes;
    for (std::size_t index = 0; index < capacity; ++index) {
        const std::size_t current = offset + index;
        const std::uint8_t value = current < data.size() ? data[current] : 0;
        bytes.push_back(value);
        if (value == 0) {
            break;
        }
    }
    if (bytes.empty() || bytes.back() != 0) {
        bytes.push_back(0);
    }
    return bytes;
}

} // namespace

// 读取关卡名称的原始GBK字节，并保证末尾包含零终止符。
std::vector<std::uint8_t> ReadLevelNameBytes(
    const std::vector<std::uint8_t>& data) {
    // 文件 0x14A 对应关卡名称，最大容量为 0x20 字节。
    return ReadTerminatedBytes(data, 0x14A, 0x20);
}

// 读取开局提示的原始GBK字节，并保证末尾包含零终止符。
std::vector<std::uint8_t> ReadStartLevelMessageBytes(
    const std::vector<std::uint8_t>& data) {
    // 文件 0x360 对应开局提示，最大容量为 0xCC 字节。
    return ReadTerminatedBytes(data, 0x360, 0xCC);
}

} // namespace pvz
