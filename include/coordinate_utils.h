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

// 根据零基列还原高级放置默认 X 坐标，用于判断是否需要额外写回 X。
std::int32_t XFromColumn(std::int32_t column);

// 根据场景、零基行列还原高级放置默认 Y 坐标，用于判断是否需要额外写回 Y。
std::int32_t YFromRowColumn(
    std::uint32_t scene,
    std::int32_t row,
    std::int32_t column);

} // namespace pvz
