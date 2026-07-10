#include "advanced_placement_reader.h"

#include "binary_utils.h"

namespace pvz {
namespace {

constexpr std::size_t kAdvancedPlacementBegin = 0x5000;
// 内存 0x880000～0x888EFF 对应文件 0x5000～0xDEFF。
constexpr std::size_t kAdvancedPlacementEnd = 0xDF00;
constexpr std::size_t kAdvancedPlacementRecordSize = 0x50;

}  // namespace

std::vector<AdvancedFieldObject> ReadAdvancedFieldObjects(
    const std::vector<std::uint8_t>& data) {
    std::vector<AdvancedFieldObject> result;
    for (std::size_t offset = kAdvancedPlacementBegin;
         offset + kAdvancedPlacementRecordSize <= data.size() &&
         offset + kAdvancedPlacementRecordSize <= kAdvancedPlacementEnd;
         offset += kAdvancedPlacementRecordSize) {
        const std::uint8_t recordType = data[offset];
        if (recordType == 0) break;
        if (recordType != 3 || data[offset + 1] == 0xFF) continue;
        // 场地物品 ID 0x30 是编辑器缓存数据，不属于实际放置内容。
        if (ReadDword(data, offset + 0x04) == 0x30) continue;
        result.push_back({
            data[offset + 1], data[offset + 2], data[offset + 3],
            ReadDword(data, offset + 0x04),
            ReadDword(data, offset + 0x08),
            ReadDword(data, offset + 0x0C),
            data[offset + 0x10], data[offset + 0x11],
            ReadDword(data, offset + 0x14),
            ReadDword(data, offset + 0x18),
            ReadDword(data, offset + 0x1C),
        });
    }
    return result;
}

std::vector<AdvancedPlant> ReadAdvancedPlants(
    const std::vector<std::uint8_t>& data) {
    std::vector<AdvancedPlant> result;
    for (std::size_t offset = kAdvancedPlacementBegin;
         offset + kAdvancedPlacementRecordSize <= data.size() &&
         offset + kAdvancedPlacementRecordSize <= kAdvancedPlacementEnd;
         offset += kAdvancedPlacementRecordSize) {
        if (data[offset] == 0) break;
        if (data[offset] != 1 || data[offset + 1] == 0xFF) continue;
        result.push_back({
            data[offset + 1], data[offset + 2], data[offset + 3],
            ReadDword(data, offset + 0x04),
            static_cast<std::int32_t>(ReadDword(data, offset + 0x08)),
            static_cast<std::int32_t>(ReadDword(data, offset + 0x0C)),
            data[offset + 0x10], data[offset + 0x11],
            data[offset + 0x12], data[offset + 0x13],
            ReadDword(data, offset + 0x14),
            ReadDword(data, offset + 0x20),
            data[offset + 0x25],
            ReadDword(data, offset + 0x28),
            ReadDword(data, offset + 0x2C),
        });
    }
    return result;
}

std::vector<AdvancedZombie> ReadAdvancedZombies(
    const std::vector<std::uint8_t>& data) {
    std::vector<AdvancedZombie> result;
    for (std::size_t offset = kAdvancedPlacementBegin;
         offset + kAdvancedPlacementRecordSize <= data.size() &&
         offset + kAdvancedPlacementRecordSize <= kAdvancedPlacementEnd;
         offset += kAdvancedPlacementRecordSize) {
        if (data[offset] == 0) break;
        if (data[offset] != 2 || data[offset + 1] == 0xFF) continue;
        result.push_back({
            data[offset + 1], data[offset + 2], data[offset + 3],
            ReadDword(data, offset + 0x04),
            ReadFloat(data, offset + 0x08),
            ReadDword(data, offset + 0x0C),
            data[offset + 0x10], data[offset + 0x11],
            data[offset + 0x12], data[offset + 0x13],
            ReadDword(data, offset + 0x14),
            ReadDword(data, offset + 0x18),
            ReadDword(data, offset + 0x1C),
            ReadDword(data, offset + 0x20),
            ReadDword(data, offset + 0x24),
            ReadDword(data, offset + 0x28),
            ReadDword(data, offset + 0x2C),
            data[offset + 0x30], data[offset + 0x31],
            data[offset + 0x32], data[offset + 0x33],
            data[offset + 0x34], data[offset + 0x35],
        });
    }
    return result;
}

std::vector<AdvancedItem> ReadAdvancedItems(
    const std::vector<std::uint8_t>& data) {
    std::vector<AdvancedItem> result;
    for (std::size_t offset = kAdvancedPlacementBegin;
         offset + kAdvancedPlacementRecordSize <= data.size() &&
         offset + kAdvancedPlacementRecordSize <= kAdvancedPlacementEnd;
         offset += kAdvancedPlacementRecordSize) {
        if (data[offset] == 0) break;
        if (data[offset] != 4 || data[offset + 1] == 0xFF) continue;
        result.push_back({
            data[offset + 1], data[offset + 2], data[offset + 3],
            ReadDword(data, offset + 0x04),
            ReadFloat(data, offset + 0x08),
            ReadFloat(data, offset + 0x0C),
            ReadDword(data, offset + 0x10),
        });
    }
    return result;
}

}  // namespace pvz
