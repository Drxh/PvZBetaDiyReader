#include "level_records.h"

#include <sstream>

#include "binary_utils.h"

namespace pvz {

// 解析文件 0x2500～0x33FF 的植物记录，每项 0x14 字节。
std::vector<PlacedPlant> ReadPlacedPlants(
    const std::vector<std::uint8_t>& data) {
    constexpr std::size_t baseOffset = 0x2500;
    constexpr std::size_t endOffset = 0x3400;
    constexpr std::size_t recordSize = 0x14;
    std::vector<PlacedPlant> plants;
    for (std::size_t offset = baseOffset;
         offset + recordSize <= data.size() && offset < endOffset;
         offset += recordSize) {
        const std::uint32_t id = ReadDword(data, offset);
        // FFFFFFFF 是记录表的正式结束标志。
        if (id == 0xFFFFFFFF) break;
        const std::uint32_t row = ReadDword(data, offset + 4);
        const std::uint32_t column = ReadDword(data, offset + 8);
        const std::uint32_t extra = ReadDword(data, offset + 12);
        const std::uint32_t reserved = ReadDword(data, offset + 16);
        // 兼容未写入结束标志的旧文件：连续空记录视为表尾。
        if (id == 0 && row == 0 && column == 0 && extra == 0 &&
            reserved == 0 &&
            ReadDword(data, offset + recordSize) != 0xFFFFFFFF) {
            break;
        }
        plants.push_back({id, row, column});
    }
    return plants;
}

// 解析文件 0x1500～0x24FF 的僵尸记录，位置使用行号和 FLOAT X 坐标。
std::vector<PlacedZombie> ReadPlacedZombies(
    const std::vector<std::uint8_t>& data) {
    constexpr std::size_t baseOffset = 0x1500;
    constexpr std::size_t endOffset = 0x2500;
    constexpr std::size_t recordSize = 0x14;
    std::vector<PlacedZombie> zombies;
    for (std::size_t offset = baseOffset;
         offset + recordSize <= data.size() && offset < endOffset;
         offset += recordSize) {
        const std::uint32_t id = ReadDword(data, offset);
        // FFFFFFFF 是记录表的正式结束标志。
        if (id == 0xFFFFFFFF) break;
        const std::uint32_t row = ReadDword(data, offset + 4);
        const std::uint32_t xBits = ReadDword(data, offset + 8);
        const std::uint32_t extra = ReadDword(data, offset + 12);
        const std::uint32_t reserved = ReadDword(data, offset + 16);
        // 旧文件可能只有全零尾部，不能把它误认成一只有效僵尸。
        if (id == 0 && row == 0 && xBits == 0 && extra == 0 &&
            reserved == 0 &&
            ReadDword(data, offset + recordSize) != 0xFFFFFFFF) {
            break;
        }
        zombies.push_back(
            {id, row, xBits, ReadFloat(data, offset + 8), extra, reserved});
    }
    return zombies;
}

// 解析文件 0x3500～0x44FF 的场地物品记录，每项 0x0C 字节。
std::vector<FieldObjectRecord> ReadFieldObjects(
    const std::vector<std::uint8_t>& data) {
    constexpr std::size_t baseOffset = 0x3500;
    constexpr std::size_t endOffset = 0x4500;
    constexpr std::size_t recordSize = 0x0C;
    std::vector<FieldObjectRecord> objects;
    for (std::size_t offset = baseOffset;
         offset + recordSize <= data.size() && offset < endOffset;
         offset += recordSize) {
        // 场地物品表同样使用 FFFFFFFF 作为正式结尾。
        if (ReadDword(data, offset) == 0xFFFFFFFF) break;
        FieldObjectRecord object{
            data[offset], data[offset + 1], data[offset + 2], data[offset + 3],
            ReadDword(data, offset + 4), ReadDword(data, offset + 8)};
        // 全零项是旧版文件的空尾部，不应输出为场地物品。
        if (object.row == 0 && object.column == 0 &&
            object.contentType == 0 && object.style == 0 &&
            object.objectType == 0 && object.value == 0) {
            break;
        }
        objects.push_back(object);
    }
    return objects;
}

// 整数坐标去掉“.0”，非整数坐标保留其 FLOAT 显示值。
std::wstring CoordinateText(float value) {
    std::wostringstream stream;
    if (value == static_cast<float>(static_cast<std::int32_t>(value))) {
        stream << static_cast<std::int32_t>(value);
    } else {
        stream << value;
    }
    return stream.str();
}

} // namespace pvz
