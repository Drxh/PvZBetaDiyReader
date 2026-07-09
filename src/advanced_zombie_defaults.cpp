#include "advanced_zombie_defaults.h"

#include <cstddef>
#include <vector>

#include "binary_utils.h"
#include "default_zombie_properties.h"

namespace pvz {
namespace {

constexpr std::size_t kRecordBegin = 0x5000;
constexpr std::size_t kRecordEnd = 0xDF00;
constexpr std::size_t kRecordSize = 0x50;

// 只解析内置基准文件中的高级放置僵尸记录。
std::vector<AdvancedZombie> ReadDefaultZombies() {
    const auto& data = gDefaultZombiePropertyData;
    std::vector<AdvancedZombie> result;
    for (std::size_t offset = kRecordBegin;
         offset + kRecordSize <= data.size() && offset + kRecordSize <= kRecordEnd;
         offset += kRecordSize) {
        if (data[offset] == 0) break;
        if (data[offset] != 2 || data[offset + 1] == 0xFF) continue;
        result.push_back({
            data[offset + 1], data[offset + 2], data[offset + 3],
            ReadDword(data, offset + 0x04), ReadFloat(data, offset + 0x08),
            ReadDword(data, offset + 0x0C), data[offset + 0x10],
            data[offset + 0x11], data[offset + 0x12], data[offset + 0x13],
            ReadDword(data, offset + 0x14), ReadDword(data, offset + 0x18),
            ReadDword(data, offset + 0x1C), ReadDword(data, offset + 0x20),
            ReadDword(data, offset + 0x24), ReadDword(data, offset + 0x28),
            ReadDword(data, offset + 0x2C), data[offset + 0x30],
            data[offset + 0x31], data[offset + 0x32], data[offset + 0x33],
            data[offset + 0x34], data[offset + 0x35],
        });
    }
    return result;
}

// 统计参与默认判断的属性差异数量。
std::size_t DifferenceCount(
    const AdvancedZombie& zombie,
    const AdvancedZombie& defaults) {
    std::size_t count = 0;
    const auto different = [&count](const auto& left, const auto& right) {
        if (left != right) ++count;
    };
    different(zombie.invisible, defaults.invisible);
    different(zombie.charmed, defaults.charmed);
    different(zombie.reverse, defaults.reverse);
    different(zombie.advancedCharm, defaults.advancedCharm);
    different(zombie.bodyHp, defaults.bodyHp);
    different(zombie.accessory1Hp, defaults.accessory1Hp);
    different(zombie.accessory2Hp, defaults.accessory2Hp);
    different(zombie.propertyTimer, defaults.propertyTimer);
    different(zombie.butterTimer, defaults.butterTimer);
    different(zombie.freezeTimer, defaults.freezeTimer);
    different(zombie.moveMode, defaults.moveMode);
    different(zombie.noSpawnEffect, defaults.noSpawnEffect);
    different(zombie.protectedFlag, defaults.protectedFlag);
    different(zombie.invincible, defaults.invincible);
    different(zombie.lostProtectRounds, defaults.lostProtectRounds);
    different(zombie.lostGodRounds, defaults.lostGodRounds);
    if (zombie.zombieId == 17) {
        different(NormalizedMinerSmart(zombie.minerSmart),
                  NormalizedMinerSmart(defaults.minerSmart));
    }
    if (zombie.zombieId == 16) different(zombie.balloonHp, defaults.balloonHp);
    return count;
}

} // namespace

// 将矿工聪明原始值统一转换为生成代码使用的5或15。
std::uint8_t NormalizedMinerSmart(std::uint8_t value) {
    return value < 10 ? 5 : 15;
}

// 判断高级放置僵尸的所有有效属性是否与指定默认记录一致。
bool ZombiePropertiesEqual(
    const AdvancedZombie& zombie,
    const AdvancedZombie& defaults) {
    return DifferenceCount(zombie, defaults) == 0;
}

// 从同ID默认记录中选择有效属性差异最少的一条。
const AdvancedZombie* FindDefaultZombieProperties(
    const AdvancedZombie& zombie) {
    static const std::vector<AdvancedZombie> defaults = ReadDefaultZombies();
    const AdvancedZombie* best = nullptr;
    std::size_t bestDifference = static_cast<std::size_t>(-1);
    for (const auto& candidate : defaults) {
        if (candidate.zombieId != zombie.zombieId) continue;
        const std::size_t difference = DifferenceCount(zombie, candidate);
        if (difference < bestDifference) {
            best = &candidate;
            bestDifference = difference;
        }
    }
    return best;
}

} // namespace pvz
