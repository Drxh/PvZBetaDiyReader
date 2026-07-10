#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace pvz {

// 高级放置植物记录，对应 0x50 字节记录中的类型 01。
struct AdvancedPlant {
    std::uint8_t wave;
    std::uint8_t invisible;
    std::uint8_t invincible;
    std::uint32_t plantId;
    std::int32_t x;
    std::int32_t y;
    std::uint8_t reverse;
    std::uint8_t flattened;
    std::uint8_t wsad;
    std::uint8_t protectedFlag;
    std::uint32_t bodyHp;
    std::uint32_t propertyTimer;
    std::uint8_t hiddenFlag3;
    std::uint32_t hiddenFlag1;
    std::uint32_t hiddenFlag2;
};

// 高级放置僵尸记录，对应 0x50 字节记录中的类型 02。
struct AdvancedZombie {
    std::uint8_t wave;
    std::uint8_t invisible;
    std::uint8_t charmed;
    std::uint32_t zombieId;
    float x;
    std::uint32_t row;
    std::uint8_t reverse;
    std::uint8_t elite;
    std::uint8_t advancedCharm;
    std::uint8_t minerSmart;
    std::uint32_t bodyHp;
    std::uint32_t accessory1Hp;
    std::uint32_t accessory2Hp;
    std::uint32_t propertyTimer;
    std::uint32_t balloonHp;
    std::uint32_t butterTimer;
    std::uint32_t freezeTimer;
    std::uint8_t moveMode;
    std::uint8_t noSpawnEffect;
    std::uint8_t protectedFlag;
    std::uint8_t invincible;
    std::uint8_t lostProtectRounds;
    std::uint8_t lostGodRounds;
};

// 高级放置场地物品记录，对应 0x50 字节记录中的类型 03。
struct AdvancedFieldObject {
    std::uint8_t wave;
    std::uint8_t vaseType;
    std::uint8_t vaseContentType;
    std::uint32_t objectType;
    std::uint32_t column;
    std::uint32_t row;
    std::uint8_t vaseZombieOrArrowWhitelist;
    std::uint8_t vaseSunCount;
    std::uint32_t forbiddenMarker;
    std::uint32_t craterTimer;
    std::uint32_t vaseCardId;
};

// 高级放置物品记录，对应 0x50 字节记录中的类型 04。
struct AdvancedItem {
    std::uint8_t wave;
    std::uint8_t invisible;
    std::uint8_t motionState;
    std::uint32_t itemType;
    float x;
    float y;
    std::uint32_t cardType;
};

// 保存高级放置记录的普通说明与开发者按波 Call。
struct AdvancedPlacementOutput {
    std::vector<AdvancedPlant> plants;
    std::vector<AdvancedZombie> zombies;
    std::vector<AdvancedFieldObject> fieldObjects;
    std::vector<AdvancedItem> items;
    std::wstring normalText;
    std::wstring developerText;
};

// 读取文件 0x5000～0xDEFF 中每项 0x50 字节的高级放置记录。
AdvancedPlacementOutput BuildAdvancedPlacementOutput(
    const std::vector<std::uint8_t>& data);

} // namespace pvz
