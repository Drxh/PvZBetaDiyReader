#pragma once

#include <cstdint>

#include "advanced_placement.h"

namespace pvz {

// 将矿工聪明原始值归一为游戏实际使用的5（聪明）或15（不聪明）。
std::uint8_t NormalizedMinerSmart(std::uint8_t value);

// 比较两条高级放置僵尸记录的有效属性，忽略位置、波数、精英值等字段。
bool ZombiePropertiesEqual(
    const AdvancedZombie& zombie,
    const AdvancedZombie& defaults);

// 按僵尸ID返回属性差异最少的内置默认记录；未收录时返回nullptr。
const AdvancedZombie* FindDefaultZombieProperties(
    const AdvancedZombie& zombie);

} // namespace pvz
