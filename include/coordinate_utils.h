#pragma once

#include <cstdint>

namespace pvz {

// 把高级放置和放置记录使用的像素 X 坐标换算为零基列。
std::int32_t ColumnFromX(std::int32_t x);

// 根据场景类型，把像素坐标换算为零基行；屋顶场景会按列修正斜坡偏移。
std::int32_t RowFromCoordinates(
    std::uint32_t scene,
    std::int32_t x,
    std::int32_t y);

} // namespace pvz
