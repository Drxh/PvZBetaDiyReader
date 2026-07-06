#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace pvz {

// 高级放置场地物品记录。当前只解析对象类型 03，其他高级放置类型后续补充。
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

// 保存高级放置场地物品的普通说明与开发者按波 Call。
struct AdvancedPlacementOutput {
    std::vector<AdvancedFieldObject> fieldObjects;
    std::wstring normalText;
    std::wstring developerText;
};

// 读取文件 0x5000～0xDEFF 中每项 0x50 字节的高级放置记录。
AdvancedPlacementOutput BuildAdvancedPlacementOutput(
    const std::vector<std::uint8_t>& data);

} // namespace pvz
