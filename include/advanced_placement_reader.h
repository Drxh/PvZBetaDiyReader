#pragma once

#include <cstdint>
#include <vector>

#include "advanced_placement.h"

namespace pvz {

// 在 0x880000～0x888EFF 对应文件区域内读取高级放置植物记录。
std::vector<AdvancedPlant> ReadAdvancedPlants(
    const std::vector<std::uint8_t>& data);

// 在同一区域读取高级放置僵尸记录。
std::vector<AdvancedZombie> ReadAdvancedZombies(
    const std::vector<std::uint8_t>& data);

// 在同一区域读取高级放置场地物品，并过滤禁用项和 0x30 缓存记录。
std::vector<AdvancedFieldObject> ReadAdvancedFieldObjects(
    const std::vector<std::uint8_t>& data);

// 在同一区域读取高级放置物品记录。
std::vector<AdvancedItem> ReadAdvancedItems(
    const std::vector<std::uint8_t>& data);

}  // namespace pvz
