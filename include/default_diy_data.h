#pragma once

#include <cstdint>
#include <vector>

namespace pvz {

// 保存内置“默认DIY.βdiy”的完整原始数据，供后续解析规则作为基准使用。
extern const std::vector<std::uint8_t> gDefaultDiyData;

} // namespace pvz
