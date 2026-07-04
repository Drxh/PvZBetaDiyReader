#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace pvz {

struct PlacedPlant {
    std::uint32_t id;
    std::uint32_t row;
    std::uint32_t column;
};

struct PlacedZombie {
    std::uint32_t id;
    std::uint32_t row;
    std::uint32_t xBits;
    float x;
    std::uint32_t extra;
    std::uint32_t reserved;
};

struct FieldObjectRecord {
    std::uint8_t row;
    std::uint8_t column;
    std::uint8_t contentType;
    std::uint8_t style;
    std::uint32_t objectType;
    std::uint32_t value;
};

// 读取开局放置的植物记录。
std::vector<PlacedPlant> ReadPlacedPlants(
    const std::vector<std::uint8_t>& data);

// 读取开局放置的僵尸记录。
std::vector<PlacedZombie> ReadPlacedZombies(
    const std::vector<std::uint8_t>& data);

// 读取罐子、墓碑、传送门等场地物品记录。
std::vector<FieldObjectRecord> ReadFieldObjects(
    const std::vector<std::uint8_t>& data);

// 将 FLOAT X 坐标转换为紧凑显示文本。
std::wstring CoordinateText(float value);

} // namespace pvz
