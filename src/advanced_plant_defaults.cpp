#include "advanced_plant_defaults.h"

#include <cstddef>
#include <tuple>
#include <vector>

#include "advanced_placement_reader.h"
#include "coordinate_utils.h"
#include "default_plant_properties.h"

namespace pvz {
namespace {

// 隐藏判定1必须同时满足本体植物和判定值，否则该隐藏值视为无效并忽略。
bool IsValidHiddenFlag1(std::uint32_t plantId, std::uint32_t hiddenFlag1) {
    switch (hiddenFlag1) {
        case 1: return plantId == 0;   // 火豌豆
        case 2: return plantId == 9;   // 僵尸菇
        case 3: return plantId == 8;   // 小盆菇
        case 4: return plantId == 27;  // 冰叶草
        case 5: return plantId == 22;  // 反弹树桩
        case 6: return plantId == 3;   // 雪人头
        case 7: return plantId == 3;   // 留声机
        case 8: return plantId == 17;  // 窝窝瓜
        case 9: return plantId == 35;  // 魔术豆
        case 11: return plantId == 2;  // 双生樱桃
        case 12: return plantId == 2;  // 迷你樱桃
        case 13: return plantId == 35; // 迷转豆
        default: return false;
    }
}

// 隐藏判定3目前只对魅惑菇和寒冰菇有效。
bool IsValidHiddenFlag3(std::uint32_t plantId, std::uint8_t hiddenFlag3) {
    if (hiddenFlag3 != 1) return false;
    return plantId == 14 || plantId == 12;
}

// 隐藏判定1已经拥有独立植物ID时，直接使用独立ID生成，不再写回+D8。
std::uint32_t HiddenFlag1PlantId(std::uint32_t hiddenFlag1) {
    switch (hiddenFlag1) {
        case 1: return 93;   // 火焰豌豆
        case 2: return 94;   // 僵尸菇
        case 3: return 95;   // 小盆菇
        case 4: return 96;   // 冰叶草
        case 5: return 97;   // 反弹树桩
        case 6: return 98;   // 雪人头
        case 7: return 99;   // 留声机
        case 8: return 100;  // 窝窝瓜
        case 9: return 101;  // 魔术豆
        case 11: return 103; // 双生樱桃
        case 12: return 104; // 迷你樱桃
        case 13: return 110; // 迷转豆
        default: return 0;
    }
}

// 隐藏判定3已经拥有独立植物ID时，直接使用独立ID生成，不再写回+160。
std::uint32_t HiddenFlag3PlantId(std::uint32_t plantId, std::uint8_t hiddenFlag3) {
    if (hiddenFlag3 != 1) return 0;
    if (plantId == 14) return 115; // 黄金魅惑菇
    if (plantId == 12) return 114; // 反应菇
    return 0;
}

// 默认匹配身份：隐藏判定2优先，其次有效隐藏判定1/3，最后回到本体植物。
std::tuple<std::uint8_t, std::uint32_t, std::uint32_t> PlantIdentity(
    const AdvancedPlant& plant) {
    const AdvancedPlant normalized = NormalizePlantPropertiesForDefault(plant);
    if (normalized.hiddenFlag2 != 0) {
        return {2, normalized.hiddenFlag2, 0};
    }
    if (normalized.hiddenFlag1 != 0) {
        return {1, normalized.plantId, normalized.hiddenFlag1};
    }
    if (normalized.hiddenFlag3 != 0) {
        return {3, normalized.plantId, normalized.hiddenFlag3};
    }
    return {0, normalized.plantId, 0};
}

// 统计参与默认判断的有效属性差异数量。
std::size_t DifferenceCount(
    const AdvancedPlant& plant,
    const AdvancedPlant& defaults) {
    const AdvancedPlant left = NormalizePlantPropertiesForDefault(plant);
    const AdvancedPlant right = NormalizePlantPropertiesForDefault(defaults);
    std::size_t count = 0;
    const auto different = [&count](const auto& a, const auto& b) {
        if (a != b) ++count;
    };
    different(left.invisible, right.invisible);
    different(left.invincible, right.invincible);
    different(left.reverse, right.reverse);
    different(left.flattened, right.flattened);
    different(left.wsad, right.wsad);
    different(left.protectedFlag, right.protectedFlag);
    different(left.bodyHp, right.bodyHp);
    different(left.propertyTimer, right.propertyTimer);
    different(left.hiddenFlag3, right.hiddenFlag3);
    different(left.hiddenFlag1, right.hiddenFlag1);
    different(left.hiddenFlag2, right.hiddenFlag2);
    return count;
}

// 只解析内置基准文件中的高级放置植物记录。
std::vector<AdvancedPlant> ReadDefaultPlants() {
    return ReadAdvancedPlants(gDefaultPlantPropertyData);
}

} // namespace

AdvancedPlant NormalizePlantPropertiesForDefault(
    const AdvancedPlant& plant) {
    AdvancedPlant normalized = plant;
    if (normalized.hiddenFlag2 != 0) {
        // 隐藏判定2拥有数值时按该数值对应植物处理，隐藏判定1让位。
        normalized.plantId = normalized.hiddenFlag2;
        normalized.hiddenFlag1 = 0;
        normalized.hiddenFlag3 = 0;
        return normalized;
    }
    const std::uint32_t hiddenFlag1Id =
        HiddenFlag1PlantId(normalized.hiddenFlag1);
    if (hiddenFlag1Id != 0) {
        normalized.plantId = hiddenFlag1Id;
        normalized.hiddenFlag1 = 0;
    }
    const std::uint32_t hiddenFlag3Id =
        HiddenFlag3PlantId(normalized.plantId, normalized.hiddenFlag3);
    if (hiddenFlag3Id != 0) {
        normalized.plantId = hiddenFlag3Id;
        normalized.hiddenFlag3 = 0;
    }
    if (!IsValidHiddenFlag1(normalized.plantId, normalized.hiddenFlag1)) {
        normalized.hiddenFlag1 = 0;
    }
    if (!IsValidHiddenFlag3(normalized.plantId, normalized.hiddenFlag3)) {
        normalized.hiddenFlag3 = 0;
    }
    return normalized;
}

bool PlantPropertiesEqual(
    const AdvancedPlant& plant,
    const AdvancedPlant& defaults) {
    return DifferenceCount(plant, defaults) == 0;
}

const AdvancedPlant* FindDefaultPlantProperties(
    const AdvancedPlant& plant) {
    static const std::vector<AdvancedPlant> defaults = ReadDefaultPlants();
    const auto identity = PlantIdentity(plant);
    const AdvancedPlant* best = nullptr;
    std::size_t bestDifference = static_cast<std::size_t>(-1);
    for (const auto& candidate : defaults) {
        if (PlantIdentity(candidate) != identity) continue;
        const std::size_t difference = DifferenceCount(plant, candidate);
        if (difference < bestDifference) {
            best = &candidate;
            bestDifference = difference;
        }
    }
    return best;
}

bool PlantCoordinateMatchesCallDefault(
    const AdvancedPlant& plant,
    std::uint32_t scene) {
    const std::int32_t column = ColumnFromX(plant.x);
    const std::int32_t row = RowFromCoordinates(scene, plant.x, plant.y);
    return plant.x == XFromColumn(column) &&
           plant.y == YFromRowColumn(scene, row, column);
}

} // namespace pvz
