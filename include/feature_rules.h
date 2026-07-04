#pragma once

#include <cstdint>

namespace pvz {

// 判断地址是否仅供 DIY 内部控制。
bool IsInternalDiyAddress(std::uint32_t address);

// 判断数值是否等于该地址的游戏默认值。
bool IsDefaultDiyValue(std::uint32_t address, std::uint32_t value);

// 判断地址是否由专用解析流程接管。
bool IsDiyFeatureBlacklisted(std::uint32_t address);

// 判断功能是否只显示说明、不进入通用开发者矩阵。
bool IsDiyMatrixBlacklisted(std::uint32_t address);

} // namespace pvz
