#include "coordinate_utils.h"

namespace pvz {

// PVZ 普通棋盘列宽为 80，高级放置保存的是像素 X。
std::int32_t ColumnFromX(std::int32_t x) {
    return (x - 40) / 80;
}

// 不同场景的行高和基准 Y 不同；屋顶需要额外按列补偿斜坡。
std::int32_t RowFromCoordinates(
    std::uint32_t scene,
    std::int32_t x,
    std::int32_t y) {
    const std::int32_t column = ColumnFromX(x);
    if (scene == 2 || scene == 3) {
        return (y - 80) / 85;
    }
    if (scene == 4 || scene == 5) {
        return column <= 4
            ? (y - 170 + 20 * column) / 85
            : (y - 70) / 85;
    }
    return (y - 80) / 100;
}

} // namespace pvz
