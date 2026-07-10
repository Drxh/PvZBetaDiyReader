#pragma once

#include <cstdint>

#include "advanced_placement.h"

namespace pvz {

// 归一化高级放置植物隐藏判定：无效隐藏判定清零，隐藏判定2优先作为实际植物类型。
AdvancedPlant NormalizePlantPropertiesForDefault(
    const AdvancedPlant& plant);

// 比较两条高级放置植物记录的有效属性，忽略波数、原始ID、坐标等生成核心字段。
bool PlantPropertiesEqual(
    const AdvancedPlant& plant,
    const AdvancedPlant& defaults);

// 按归一化后的植物身份返回属性差异最少的内置默认记录；未收录时返回nullptr。
const AdvancedPlant* FindDefaultPlantProperties(
    const AdvancedPlant& plant);

// 判断高级放置植物的坐标是否正好等于内部植物Call按行列生成的默认坐标。
bool PlantCoordinateMatchesCallDefault(
    const AdvancedPlant& plant,
    std::uint32_t scene);

} // namespace pvz
