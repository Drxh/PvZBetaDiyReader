/******************************************************************************
 * βdiy 二进制解析与开发矩阵生成模块
 *
 * 非数值类地址黑名单位于本文件顶部，后续可直接补充。
 ******************************************************************************/

#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0501
#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

#include "data_constants.h"
#include "diy_parser.h"

namespace pvz {
namespace {

constexpr std::uint32_t kDiyFeatureBlacklist[] = {
    0x70023C, // 无限阳光（由关卡初始属性和整体特性矩阵单独处理）
    0x70027C, // 固定选卡（由卡槽控制矩阵单独处理）
    0x700280, // 旧固定选卡卡槽数量（不再读取）
    0x7002BC, // DIY编辑界面的ban卡模式标记（不读取）
    0x7002D0, // 难度颜色（由关卡初始属性和场景矩阵单独处理）
    0x70030C, // BGM（由关卡初始属性和整体特性矩阵单独处理）
    0x70032C, // 修改出怪权重（由出怪权重矩阵单独处理）
    0x70035C, // 马上出怪（由关卡初始属性单独处理）
    0x700450, // 设置波长开关（仅用于决定是否读取开局波长）
    0x700454, // 开局波长（由关卡初始属性和整体特性矩阵单独处理）
    0x7004A4, // 修改出怪级别（由出怪级别矩阵单独处理）
    0x7002C0  // 卡槽数量（由卡槽控制矩阵单独处理）
};

// 仅禁止进入通用矩阵，仍会显示在“开启的功能”中。
constexpr std::uint32_t kDiyMatrixBlacklist[] = {
    0x700240, // 卡片无冷却
    0x700244, // 禁止降落阳光
    0x700260, // 开局无车
    0x700268, // 强制降落阳光
    0x7002CC, // 夜晚开局无碑
    0x7002D8, // 晴天
    0x700A70  // 关闭精英
};


std::wstring NumberText(std::uint32_t value) {
    std::wostringstream stream;
    stream << value;
    return stream.str();
}

// 将整数转换为至少两位的十进制文本，主要用于场景、波数和难度矩阵。
std::wstring TwoDigitNumber(std::uint32_t value) {
    std::wostringstream stream;
    stream << std::setw(2) << std::setfill(L'0') << value;
    return stream.str();
}


// 以小端序读取一个 DWORD；旧版短文件越界时按需求返回 0。
std::uint32_t ReadDword(const std::vector<std::uint8_t>& data, std::size_t offset) {
    if (offset + 4 > data.size()) {
        return 0;
    }
    return static_cast<std::uint32_t>(data[offset]) |
           (static_cast<std::uint32_t>(data[offset + 1]) << 8) |
           (static_cast<std::uint32_t>(data[offset + 2]) << 16) |
           (static_cast<std::uint32_t>(data[offset + 3]) << 24);
}

// 按 IEEE-754 小端格式读取 FLOAT；越界时按旧版缺失数据返回 0。
float ReadFloat(const std::vector<std::uint8_t>& data, std::size_t offset) {
    const std::uint32_t bits = ReadDword(data, offset);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// 将地址格式化为8位大写十六进制文本，不添加 0x 前缀。
std::wstring HexAddress(std::uint32_t value) {
    std::wostringstream stream;
    stream << std::uppercase << std::hex << std::setw(8) << std::setfill(L'0') << value;
    return stream.str();
}

// 将单字节格式化为2位大写十六进制文本，供 db 矩阵使用。
std::wstring HexByte(std::uint8_t value) {
    std::wostringstream stream;
    stream << std::uppercase << std::hex << std::setw(2) << std::setfill(L'0')
           << static_cast<unsigned int>(value);
    return stream.str();
}

// 从文件偏移 0x360 读取零结尾的开局提示原始字节，最长 0xCC 字节。
std::vector<std::uint8_t> ReadStartLevelMessageBytes(
    const std::vector<std::uint8_t>& data) {
    constexpr std::size_t messageOffset = 0x360;
    constexpr std::size_t messageCapacity = 0xCC;
    std::vector<std::uint8_t> bytes;
    for (std::size_t index = 0; index < messageCapacity; ++index) {
        const std::size_t offset = messageOffset + index;
        const std::uint8_t value = offset < data.size() ? data[offset] : 0;
        bytes.push_back(value);
        if (value == 0) {
            break;
        }
    }
    if (bytes.empty() || bytes.back() != 0) {
        bytes.push_back(0);
    }
    return bytes;
}

// 从文件偏移 0x14A 读取零结尾的关卡名称原始字节，最长 0x20 字节。
std::vector<std::uint8_t> ReadLevelNameBytes(
    const std::vector<std::uint8_t>& data) {
    constexpr std::size_t nameOffset = 0x14A;
    constexpr std::size_t nameCapacity = 0x20;
    std::vector<std::uint8_t> bytes;
    for (std::size_t index = 0; index < nameCapacity; ++index) {
        const std::size_t offset = nameOffset + index;
        const std::uint8_t value = offset < data.size() ? data[offset] : 0;
        bytes.push_back(value);
        if (value == 0) {
            break;
        }
    }
    if (bytes.empty() || bytes.back() != 0) {
        bytes.push_back(0);
    }
    return bytes;
}

// 将零结尾的 CP936/GBK 字节转换为 Windows 宽字符文本。
std::wstring DecodeGbk(const std::vector<std::uint8_t>& bytes) {
    if (bytes.empty() || bytes.front() == 0) {
        return L"";
    }
    std::size_t textLength = 0;
    while (textLength < bytes.size() && bytes[textLength] != 0) {
        ++textLength;
    }
    const int wideLength = MultiByteToWideChar(
        936, 0, reinterpret_cast<const char*>(bytes.data()),
        static_cast<int>(textLength), nullptr, 0);
    if (wideLength <= 0) {
        return L"";
    }
    std::wstring text(static_cast<std::size_t>(wideLength), L'\0');
    MultiByteToWideChar(
        936, 0, reinterpret_cast<const char*>(bytes.data()),
        static_cast<int>(textLength), text.data(), wideLength);
    return text;
}

// 按植物 ID 查询内置植物名称表；未找到时返回 nullptr。
const wchar_t* FindPlantName(std::uint32_t id) {
    for (const auto& item : kPlantNames) {
        if (item.id == id) {
            return item.name;
        }
    }
    return nullptr;
}

// 按卡牌 ID 查询内置卡牌名称表；未找到时返回 nullptr。
const wchar_t* FindCardName(std::uint32_t id) {
    for (const auto& item : kCardNames) {
        if (item.id == id) {
            return item.name;
        }
    }
    return nullptr;
}

// 名称包含多个斜杠别名时取第一个名称，并维持卡片名称后缀的一致性。
std::wstring FirstAliasName(const std::wstring& name) {
    const bool isCardName =
        name.size() >= 2 && name.compare(name.size() - 2, 2, L"卡片") == 0;
    const auto separator = name.find(L'/');
    std::wstring first = separator == std::wstring::npos
        ? name
        : name.substr(0, separator);
    if (isCardName &&
        (first.size() < 2 || first.compare(first.size() - 2, 2, L"卡片") != 0)) {
        first += L"卡片";
    }
    return first;
}

// 根据卡牌类别生成显示名称：植物隐藏“卡片”后缀，僵尸卡保留。
std::wstring DisplayCardName(std::uint32_t id, const std::wstring& name) {
    std::wstring display = name;
    const bool zombieCard = id >= 60 && id <= 92;
    constexpr wchar_t suffix[] = L"卡片";
    constexpr std::size_t suffixLength = 2;
    if (!zombieCard && display.size() >= suffixLength &&
        display.compare(display.size() - suffixLength, suffixLength, suffix) == 0) {
        display.erase(display.size() - suffixLength);
    }
    return display;
}

// 返回地址表中的中文名称；名称缺失时提供统一的“未命名地址”占位。
std::wstring DisplayName(const AddressName& item) {
    if (item.name && item.name[0] != L'\0') {
        return item.name;
    }
    return L"未命名地址";
}

// 判断地址是否只供 DIY 内部控制，避免把内部标志误报为用户功能。
bool IsInternalDiyAddress(std::uint32_t address) {
    return address == 0x7003EC || // Hide：内部显示标志
           address == 0x700410;   // 额外功能：内部控制标志
}

// 判断地址值是否等于游戏默认值，默认项不应列为用户修改。
bool IsDefaultDiyValue(std::uint32_t address, std::uint32_t value) {
    return (address == 0x700434 && value == 1) ||    // 默认字幕波数
           (address == 0x700454 && value == 1800) || // 默认开局波长
           (address == 0x7004AC && value == 1);      // 默认卡槽冷却倍率
}

// 判断地址是否由专用解析流程接管，从通用功能扫描中排除。
bool IsDiyFeatureBlacklisted(std::uint32_t address) {
    return std::find(std::begin(kDiyFeatureBlacklist),
                     std::end(kDiyFeatureBlacklist),
                     address) != std::end(kDiyFeatureBlacklist);
}

// 判断功能是否只应显示说明而不能进入通用开发者矩阵。
bool IsDiyMatrixBlacklisted(std::uint32_t address) {
    return std::find(std::begin(kDiyMatrixBlacklist),
                     std::end(kDiyMatrixBlacklist),
                     address) != std::end(kDiyMatrixBlacklist);
}

constexpr const wchar_t* kZombieShortNames[] = {
    L"普僵", L"旗帜", L"路障", L"撑杆", L"铁桶", L"读报", L"铁门",
    L"橄榄", L"舞王", L"伴舞", L"鸭子", L"潜水", L"冰车", L"雪橇",
    L"海豚", L"小丑", L"气球", L"矿工", L"跳跳", L"雪人", L"蹦极",
    L"扶梯", L"篮球", L"白眼", L"小鬼", L"僵王", L"豌豆", L"坚果",
    L"辣椒", L"机枪", L"窝瓜", L"高坚果", L"红眼"
};

constexpr const wchar_t* kZombiePlacementNames[] = {
    L"普通僵尸", L"旗帜僵尸", L"路障僵尸", L"撑杆僵尸", L"铁桶僵尸",
    L"读报僵尸", L"铁门僵尸", L"橄榄球僵尸", L"舞王僵尸", L"伴舞僵尸",
    L"鸭子僵尸", L"潜水僵尸", L"冰车僵尸", L"雪橇僵尸", L"海豚僵尸",
    L"小丑僵尸", L"气球僵尸", L"矿工僵尸", L"跳跳僵尸", L"雪人僵尸",
    L"蹦极僵尸", L"扶梯僵尸", L"篮球僵尸", L"白眼巨人僵尸", L"小鬼僵尸",
    L"僵王博士", L"豌豆僵尸", L"坚果僵尸", L"辣椒僵尸", L"机枪僵尸",
    L"窝瓜僵尸", L"高坚果僵尸", L"红眼巨人僵尸"
};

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

// 读取 0x836000–0x836EFF 对应的文件 0x2500 段，每项0x14字节，以 FFFFFFFF 结束。
std::vector<PlacedPlant> ReadPlacedPlants(const std::vector<std::uint8_t>& data) {
    constexpr std::size_t baseOffset = 0x2500;
    constexpr std::size_t endOffset = 0x3400;
    constexpr std::size_t recordSize = 0x14;
    std::vector<PlacedPlant> plants;
    for (std::size_t offset = baseOffset;
         offset + recordSize <= data.size() && offset < endOffset;
         offset += recordSize) {
        const std::uint32_t id = ReadDword(data, offset);
        if (id == 0xFFFFFFFF) {
            break;
        }
        const std::uint32_t row = ReadDword(data, offset + 4);
        const std::uint32_t column = ReadDword(data, offset + 8);
        const std::uint32_t extra = ReadDword(data, offset + 12);
        const std::uint32_t reserved = ReadDword(data, offset + 16);
        if (id == 0 && row == 0 && column == 0 && extra == 0 && reserved == 0 &&
            ReadDword(data, offset + recordSize) != 0xFFFFFFFF) {
            break;
        }
        plants.push_back({id, row, column});
    }
    return plants;
}

// 读取 0x835000–0x835FFF 对应的文件 0x1500 段；僵尸位置保存行为行号和 FLOAT X坐标。
std::vector<PlacedZombie> ReadPlacedZombies(const std::vector<std::uint8_t>& data) {
    constexpr std::size_t baseOffset = 0x1500;
    constexpr std::size_t endOffset = 0x2500;
    constexpr std::size_t recordSize = 0x14;
    std::vector<PlacedZombie> zombies;
    for (std::size_t offset = baseOffset;
         offset + recordSize <= data.size() && offset < endOffset;
         offset += recordSize) {
        const std::uint32_t id = ReadDword(data, offset);
        if (id == 0xFFFFFFFF) {
            break;
        }
        const std::uint32_t row = ReadDword(data, offset + 4);
        const std::uint32_t xBits = ReadDword(data, offset + 8);
        const std::uint32_t extra = ReadDword(data, offset + 12);
        const std::uint32_t reserved = ReadDword(data, offset + 16);
        if (id == 0 && row == 0 && xBits == 0 && extra == 0 && reserved == 0 &&
            ReadDword(data, offset + recordSize) != 0xFFFFFFFF) {
            break;
        }
        zombies.push_back({id, row, xBits, ReadFloat(data, offset + 8), extra, reserved});
    }
    return zombies;
}

// 读取 0x837000–0x837FFF 对应的文件 0x3500 段，每项 0x0C 字节。
std::vector<FieldObjectRecord> ReadFieldObjects(const std::vector<std::uint8_t>& data) {
    constexpr std::size_t baseOffset = 0x3500;
    constexpr std::size_t endOffset = 0x4500;
    constexpr std::size_t recordSize = 0x0C;
    std::vector<FieldObjectRecord> objects;
    for (std::size_t offset = baseOffset;
         offset + recordSize <= data.size() && offset < endOffset;
         offset += recordSize) {
        if (ReadDword(data, offset) == 0xFFFFFFFF) {
            break;
        }
        FieldObjectRecord object{
            data[offset],
            data[offset + 1],
            data[offset + 2],
            data[offset + 3],
            ReadDword(data, offset + 4),
            ReadDword(data, offset + 8)
        };
        if (object.row == 0 && object.column == 0 && object.contentType == 0 &&
            object.style == 0 && object.objectType == 0 && object.value == 0) {
            break;
        }
        objects.push_back(object);
    }
    return objects;
}

// 将 FLOAT X坐标输出为紧凑文本；整数坐标不显示无意义的小数部分。
std::wstring CoordinateText(float value) {
    std::wostringstream stream;
    if (value == static_cast<float>(static_cast<std::int32_t>(value))) {
        stream << static_cast<std::int32_t>(value);
    } else {
        stream << value;
    }
    return stream.str();
}

constexpr const wchar_t* kBgmNames[] = {
    L"跟随场景", L"白天", L"黑夜", L"泳池", L"浓雾", L"屋顶", L"选卡",
    L"主菜单", L"花园", L"解谜", L"小游戏", L"奖励关", L"僵王", L"主题曲"
};

constexpr std::uint32_t kDefaultZombieWeights[33] = {
    4000, 0, 4000, 2000, 3000, 1000, 3500, 2000, 1000, 0, 0,
    2000, 2000, 2000, 1500, 1000, 2000, 1000, 1000, 1, 1000, 1000,
    1500, 1500, 0, 0, 4000, 3000, 1000, 2000, 2000, 2000, 6000
};

constexpr std::uint32_t kDefaultZombieLevels[33] = {
    1, 1, 2, 2, 4, 2, 4, 7, 5, 1, 1, 3, 7, 3, 3, 3, 2,
    4, 4, 4, 3, 4, 5, 10, 10, 10, 2, 4, 3, 3, 3, 4, 10
};

// 核心解析函数：把 DIY 二进制转换为普通说明；includeMatrix 为 true 时附加开发矩阵。

} // namespace

std::wstring BuildOutput(const std::vector<std::uint8_t>& data, bool includeMatrix) {
    std::vector<std::pair<std::uint32_t, std::wstring>> enabled;
    struct ValueItem {
        std::uint32_t address;
        std::uint32_t value;
        std::wstring description;
    };
    struct CardItem {
        std::uint32_t id;
        std::uint32_t weight;
        std::uint32_t index;
        std::wstring name;
    };
    struct SeedCardValueItem {
        std::uint32_t id;
        std::int32_t sun;
        std::int32_t cooldown;
    };
    std::vector<ValueItem> values;
    std::vector<ValueItem> unmarked;
    std::vector<CardItem> cards;
    std::vector<SeedCardValueItem> seedCardValues;
    std::vector<std::uint32_t> banCardIds;
    std::vector<std::uint32_t> developerBanCardIds;
    std::vector<std::pair<std::uint32_t, std::wstring>> optimizedBanFeatures;
    std::vector<bool> zombieSpawnFlags(33, false);
    std::vector<std::uint32_t> zombieWeights(33, 0);
    std::vector<std::uint32_t> zombieLevels(33, 0);
    // 文件 0x3436–0x343B 对应 DIY 地址 0x836F36–0x836F3B，每字节控制一行出怪类型。
    // 文件值：0 默认、1 不出怪、2 陆地、3 水路；写入游戏对象时需分别转换为 0、1、2。
    std::vector<std::uint8_t> rowSpawnTypes(6, 0);
    constexpr std::size_t rowSpawnTypeOffset = 0x3436;
    for (std::size_t row = 0; row < rowSpawnTypes.size(); ++row) {
        if (rowSpawnTypeOffset + row < data.size()) {
            rowSpawnTypes[row] = data[rowSpawnTypeOffset + row];
        }
    }
    const auto levelNameBytes = ReadLevelNameBytes(data);
    const std::wstring levelName = DecodeGbk(levelNameBytes);
    const auto startLevelMessageBytes = ReadStartLevelMessageBytes(data);
    const std::wstring startLevelMessage = DecodeGbk(startLevelMessageBytes);
    auto placedPlants = ReadPlacedPlants(data);
    auto placedZombies = ReadPlacedZombies(data);
    auto fieldObjects = ReadFieldObjects(data);
    std::stable_sort(
        placedPlants.begin(), placedPlants.end(),
        [](const PlacedPlant& left, const PlacedPlant& right) {
            if (left.row != right.row) return left.row < right.row;
            if (left.column != right.column) return left.column < right.column;
            return left.id < right.id;
        });
    std::stable_sort(
        placedZombies.begin(), placedZombies.end(),
        [](const PlacedZombie& left, const PlacedZombie& right) {
            if (left.row != right.row) return left.row < right.row;
            if (left.x != right.x) return left.x < right.x;
            return left.id < right.id;
        });
    std::stable_sort(
        fieldObjects.begin(), fieldObjects.end(),
        [](const FieldObjectRecord& left, const FieldObjectRecord& right) {
            if (left.row != right.row) return left.row < right.row;
            if (left.column != right.column) return left.column < right.column;
            if (left.objectType != right.objectType) return left.objectType < right.objectType;
            if (left.contentType != right.contentType) return left.contentType < right.contentType;
            if (left.style != right.style) return left.style < right.style;
            return left.value < right.value;
        });

    // 读取关卡级别的基础属性和由专用矩阵接管的整体功能开关。
    constexpr std::size_t bgmOffset = 0x500 + (0x70030C - 0x700000);
    constexpr std::size_t difficultyOffset = 0x500 + (0x7002D0 - 0x700000);
    constexpr std::size_t instantSpawnOffset = 0x500 + (0x70035C - 0x700000);
    constexpr std::size_t infiniteSunOffset = 0x500 + (0x70023C - 0x700000);
    constexpr std::size_t waveLengthEnabledOffset = 0x500 + (0x700450 - 0x700000);
    constexpr std::size_t waveLengthOffset = 0x500 + (0x700454 - 0x700000);
    constexpr std::size_t eliteOffOffset = 0x500 + (0x700A70 - 0x700000);
    constexpr std::size_t noCarOffset = 0x500 + (0x700260 - 0x700000);
    constexpr std::size_t noCooldownOffset = 0x500 + (0x700240 - 0x700000);
    constexpr std::size_t noGraveOffset = 0x500 + (0x7002CC - 0x700000);
    constexpr std::size_t forceSunOffset = 0x500 + (0x700268 - 0x700000);
    constexpr std::size_t prohibitSunOffset = 0x500 + (0x700244 - 0x700000);
    constexpr std::size_t sunnyOffset = 0x500 + (0x7002D8 - 0x700000);
    const std::uint32_t scene = ReadDword(data, 0x86);
    const std::uint32_t totalWaves = ReadDword(data, 0x8C);
    const std::uint32_t spawnMultiplier = ReadDword(data, 0x13E);
    const std::uint32_t initialSun = ReadDword(data, 0xEA);
    const std::uint32_t bgm = ReadDword(data, bgmOffset);
    const std::uint32_t difficulty = ReadDword(data, difficultyOffset);
    const bool waveLengthEnabled = ReadDword(data, waveLengthEnabledOffset) == 1;
    const std::uint32_t waveLength =
        waveLengthEnabled ? ReadDword(data, waveLengthOffset) : 0;
    const bool instantSpawn = ReadDword(data, instantSpawnOffset) == 1;
    const bool infiniteSun = ReadDword(data, infiniteSunOffset) == 1;
    const bool eliteOff = ReadDword(data, eliteOffOffset) == 1;
    const bool noCar = ReadDword(data, noCarOffset) == 1;
    const bool noCooldown = ReadDword(data, noCooldownOffset) == 1;
    const bool noGrave = ReadDword(data, noGraveOffset) == 1;
    const bool forceSun = ReadDword(data, forceSunOffset) == 1;
    const bool prohibitSun = ReadDword(data, prohibitSunOffset) == 1;
    const bool sunny = ReadDword(data, sunnyOffset) == 1;
    const std::uint32_t sunFallControl = sunny ? 3 : (prohibitSun ? 2 : (forceSun ? 1 : 0));

    // 读取33类僵尸的可选权重与级别；控制开关关闭时只保留原值而不视为修改。
    constexpr std::size_t zombieWeightOffset = 0x4504;
    constexpr std::size_t zombieLevelOffset = 0x4588;
    constexpr std::size_t modifyZombieWeightOffset = 0x500 + (0x70032C - 0x700000);
    constexpr std::size_t modifyZombieLevelOffset = 0x500 + (0x7004A4 - 0x700000);
    const bool modifyZombieWeights = ReadDword(data, modifyZombieWeightOffset) == 1;
    const bool modifyZombieLevels = ReadDword(data, modifyZombieLevelOffset) == 1;
    for (std::size_t zombieId = 0; zombieId < zombieWeights.size(); ++zombieId) {
        zombieWeights[zombieId] = ReadDword(data, zombieWeightOffset + zombieId * 4);
        zombieLevels[zombieId] = ReadDword(data, zombieLevelOffset + zombieId * 4);
    }

    // 文件起始 0x84 字节映射到 0x7B4000+ZID*4 的出怪开关。
    for (std::uint32_t zombieId = 0; zombieId < zombieSpawnFlags.size(); ++zombieId) {
        zombieSpawnFlags[zombieId] = ReadDword(data, zombieId * 4) == 1;
    }

    constexpr std::size_t fixedCardOffset = 0x500 + (0x70027C - 0x700000);
    constexpr std::size_t slotCountOffset = 0x500 + (0x7002C0 - 0x700000);
    const bool fixedCardMode = ReadDword(data, fixedCardOffset) == 1;
    const std::uint32_t conveyorCardCount =
        std::min<std::uint32_t>(ReadDword(data, 0x92), 64);
    const bool conveyorMode = !fixedCardMode && conveyorCardCount != 0;
    const std::uint32_t configuredSlotCount = ReadDword(data, slotCountOffset);
    const std::uint32_t slotCount = std::min<std::uint32_t>(
        configuredSlotCount == 0 ? 10 : configuredSlotCount, 64);
    const std::uint32_t cardCount =
        fixedCardMode ? slotCount : (conveyorMode ? conveyorCardCount : 0);
    // 固定卡读取卡片 ID；传送带在相同结构中额外读取每张卡的权重。
    for (std::uint32_t index = 0; index < cardCount; ++index) {
        const std::uint32_t id = ReadDword(data, 0x98 + index * 8);
        const std::uint32_t weight =
            conveyorMode ? ReadDword(data, 0x9C + index * 8) : 0;
        const wchar_t* knownName = FindCardName(id);
        const std::wstring name = knownName
            ? DisplayCardName(id, FirstAliasName(knownName))
            : (L"未知卡牌ID " + NumberText(id));
        cards.push_back({id, weight, index, name});
    }

    constexpr std::size_t banCardOffset = 0x15C;
    constexpr std::size_t banCardCapacity = 129;
    // Ban 卡存储值比真实 ID 大1，遇到0立即结束，随后排序去重供显示和矩阵使用。
    for (std::size_t index = 0; index < banCardCapacity; ++index) {
        const std::uint32_t storedId = ReadDword(data, banCardOffset + index * 4);
        if (storedId == 0) {
            break;
        }
        const std::uint32_t cardId = storedId - 1;
        if (cardId <= 155) {
            banCardIds.push_back(cardId);
        }
    }
    std::sort(banCardIds.begin(), banCardIds.end());
    banCardIds.erase(std::unique(banCardIds.begin(), banCardIds.end()), banCardIds.end());
    developerBanCardIds = banCardIds;
    constexpr std::size_t banCategoryOptimizationPercent = 80;
    // 开发者矩阵中，某类卡片被禁比例达到80%时压缩为对应的插件功能地址。
    const auto shouldOptimizeBanCategory =
        [&developerBanCardIds](std::uint32_t first, std::uint32_t last) {
            std::size_t bannedCount = 0;
            for (std::uint32_t id = first; id <= last; ++id) {
                if (std::binary_search(
                        developerBanCardIds.begin(), developerBanCardIds.end(), id)) {
                    ++bannedCount;
                }
            }
            const std::size_t categoryCount =
                static_cast<std::size_t>(last - first + 1);
            return bannedCount * 100 >=
                   categoryCount * banCategoryOptimizationPercent;
        };
    const auto removeBanCardRange =
        [&developerBanCardIds](std::uint32_t first, std::uint32_t last) {
            developerBanCardIds.erase(
                std::remove_if(
                    developerBanCardIds.begin(), developerBanCardIds.end(),
                    [first, last](std::uint32_t id) {
                        return id >= first && id <= last;
                    }),
                developerBanCardIds.end());
        };
    if (shouldOptimizeBanCategory(60, 92)) {
        optimizedBanFeatures.emplace_back(
            0x7003F4, L"(开发者模式添加)ban僵尸卡");
        removeBanCardRange(60, 92);
    }
    if (shouldOptimizeBanCategory(93, 155)) {
        optimizedBanFeatures.emplace_back(
            0x7003F8, L"(开发者模式添加)ban礼盒卡");
        removeBanCardRange(93, 155);
    }

    constexpr std::size_t seedCardValueOffset = 0x500 + (0x7004DC - 0x700000);
    constexpr std::uint32_t seedCardValueCount = 156;
    // 每张卡占9字节：启用标记、阳光 DWORD、冷却 DWORD；0值按“默认”显示。
    for (std::uint32_t id = 0; id < seedCardValueCount; ++id) {
        const std::size_t itemOffset = seedCardValueOffset + id * 9;
        const std::uint8_t enabledFlag =
            itemOffset < data.size() ? data[itemOffset] : 0;
        if (enabledFlag == 0) {
            continue;
        }
        const auto sun = static_cast<std::int32_t>(
            ReadDword(data, itemOffset + 1));
        const auto cooldown = static_cast<std::int32_t>(
            ReadDword(data, itemOffset + 5));
        seedCardValues.push_back({
            id,
            sun == 0 ? -1 : sun,
            cooldown == 0 ? -1 : cooldown
        });
    }
    const auto findSeedCardValue =
        [&seedCardValues](std::uint32_t id) -> const SeedCardValueItem* {
            const auto found = std::find_if(
                seedCardValues.begin(), seedCardValues.end(),
                [id](const SeedCardValueItem& item) { return item.id == id; });
            return found == seedCardValues.end() ? nullptr : &*found;
        };
    std::stable_sort(
        cards.begin(), cards.end(),
        [&findSeedCardValue](const CardItem& left, const CardItem& right) {
            return findSeedCardValue(left.id) != nullptr &&
                   findSeedCardValue(right.id) == nullptr;
        });

    // 扫描内置地址表：数值类、布尔功能和未标记非零值分别收集，避免混入错误矩阵。
    // 文件 0x0000~0x04FF 映射到 0x7B4000~0x7B44FF。
    for (const auto& item : kDiyAddresses) {
        std::size_t fileOffset = 0;
        bool mapped = false;
        if (item.address >= 0x700200 && item.address < 0x701000) {
            // 文件 0x0500~0x14FF 映射到 0x700000~0x700FFF。
            fileOffset = 0x500 + (item.address - 0x700000);
            mapped = true;
        }
        if (!mapped || fileOffset + 4 > data.size()) {
            continue;
        }

        const std::uint32_t value = ReadDword(data, fileOffset);
        if (value == 0) {
            continue;
        }
        if (IsInternalDiyAddress(item.address) || IsDefaultDiyValue(item.address, value)) {
            continue;
        }

        if (IsDiyFeatureBlacklisted(item.address)) {
            continue;
        } else if (item.isValue) {
            values.push_back({item.address, value, DisplayName(item)});
        } else if (value == 1) {
            enabled.emplace_back(item.address, DisplayName(item));
        } else {
            unmarked.push_back({item.address, value, DisplayName(item)});
        }
    }
    for (const auto& item : optimizedBanFeatures) {
        // 插件优化项只在开发者输出可见，并与 DIY 原本已经开启的同地址功能去重。
        const bool alreadyEnabled = std::any_of(
            enabled.begin(), enabled.end(),
            [&item](const auto& enabledItem) {
                return enabledItem.first == item.first;
            });
        if (!alreadyEnabled) {
            enabled.push_back(item);
        }
    }

    // 读取植物自定义血量、消失时间和更新速度三个扩展数组。
    // 文件 0xF000 起依次映射自定义血量、消失时间和更新速度。
    constexpr std::size_t healthOffset = 0xF000;
    constexpr std::size_t disappearOffset = 0xF300;
    constexpr std::size_t speedOffset = 0xF600;
    constexpr std::uint32_t healthAddress = 0x8E4E00;
    constexpr std::uint32_t disappearAddress = 0x8E5100;
    constexpr std::uint32_t speedAddress = 0x8E5400;

    for (std::uint32_t id = 0; id <= 0xBC; ++id) {
        const wchar_t* plant = FindPlantName(id);
        const std::wstring plantName = plant
            ? FirstAliasName(plant)
            : (L"植物ID " + NumberText(id));

        const std::size_t healthAt = healthOffset + id * 4;
        const std::size_t disappearAt = disappearOffset + id * 4;
        if (healthAt + 4 <= data.size()) {
            const auto value = ReadDword(data, healthAt);
            if (value != 0) {
                values.push_back({healthAddress + id * 4, value, plantName + L"的血量"});
            }
        }
        if (disappearAt + 4 <= data.size()) {
            const auto value = ReadDword(data, disappearAt);
            if (value != 0) {
                values.push_back({disappearAddress + id * 4, value, plantName + L"的消失时间"});
            }
        }
    }

    // 0x8E5400~0x8E54F0 为 Byte 类型。
    for (std::uint32_t id = 0; id <= 0xF0; ++id) {
        const std::size_t speedAt = speedOffset + id;
        if (speedAt >= data.size() || data[speedAt] == 0) {
            continue;
        }
        const wchar_t* plant = FindPlantName(id);
        const std::wstring plantName = plant
            ? FirstAliasName(plant)
            : (L"植物ID " + NumberText(id));
        values.push_back({speedAddress + id, data[speedAt], plantName + L"的更新速度"});
    }

    std::wostringstream output;
    // 以下先生成普通用户可读说明；includeMatrix 只控制地址和开发矩阵的附加输出。
    output << L"DIY文件分析结果\r\n\r\n";
    output << L"关卡名称\r\n";
    if (levelName.empty()) {
        output << L"无\r\n";
    } else {
        output << levelName << L"\r\n";
    }
    output << L"\r\n";
    output << L"开局提示\r\n";
    if (startLevelMessage.empty()) {
        output << L"无\r\n";
    } else {
        output << startLevelMessage << L"\r\n";
    }

    output << L"\r\n关卡初始属性\r\n";
    constexpr const wchar_t* difficultyNames[] = {
        L"未定", L"简单", L"一般", L"困难", L"地狱"
    };
    if (difficulty < std::size(difficultyNames)) {
        output << difficultyNames[difficulty] << L"难度的关卡\r\n";
    } else {
        output << L"未知难度的关卡\r\n";
    }
    output << L"出怪" << totalWaves << L"轮\r\n";
    if (spawnMultiplier == 0) {
        output << L"出怪倍率默认\r\n";
    } else {
        output << L"出怪倍率" << spawnMultiplier << L"倍\r\n";
    }
    if (instantSpawn) {
        output << L"开局马上出怪\r\n";
    } else if (waveLength == 0 || waveLength == 1800) {
        output << L"开局波长默认\r\n";
    } else {
        output << L"开局波长" << waveLength << L"\r\n";
    }
    if (infiniteSun) {
        output << L"全局无限阳光\r\n";
    } else if (initialSun == 0 || initialSun == 50) {
        output << L"开局阳光默认\r\n";
    } else {
        output << L"开局阳光" << initialSun << L"\r\n";
    }
    if (bgm == 0) {
        output << L"BGM跟随场景\r\n";
    } else if (bgm < std::size(kBgmNames)) {
        output << L"BGM修改为" << kBgmNames[bgm] << L"\r\n";
    } else {
        output << L"BGM修改为" << bgm << L"\r\n";
    }

    const auto modifiedRowSpawnTypeCount = static_cast<std::size_t>(std::count_if(
        rowSpawnTypes.begin(), rowSpawnTypes.end(),
        [](std::uint8_t type) { return type != 0; }));
    if (modifiedRowSpawnTypeCount != 0) {
        constexpr const wchar_t* rowSpawnTypeNames[] = {
            L"默认出怪", L"禁用出怪", L"陆地出怪", L"水路出怪"
        };
        output << L"\r\n已修改出怪类型\r\n";
        for (std::size_t row = 0; row < rowSpawnTypes.size(); ++row) {
            const std::uint8_t type = rowSpawnTypes[row];
            if (type == 0) {
                continue;
            }
            output << L"第" << row + 1 << L"行出怪类型为\"";
            if (type < std::size(rowSpawnTypeNames)) {
                output << rowSpawnTypeNames[type];
            } else {
                output << L"未知类型" << static_cast<std::uint32_t>(type);
            }
            output << L"\"\r\n";
        }
    }

    if (!placedPlants.empty()) {
        output << L"\r\n开局种植的植物:\r\n";
        for (std::size_t index = 0; index < placedPlants.size();) {
            const auto& plant = placedPlants[index];
            std::size_t end = index + 1;
            while (end < placedPlants.size() &&
                   placedPlants[end].row == plant.row &&
                   placedPlants[end].column == plant.column &&
                   placedPlants[end].id == plant.id) {
                ++end;
            }
            const wchar_t* knownName = FindPlantName(plant.id);
            const std::wstring name = knownName != nullptr
                ? FirstAliasName(knownName)
                : (L"未知植物ID " + NumberText(plant.id));
            output << plant.row + 1 << L"行" << plant.column + 1 << L"列 "
                   << name << L" * " << end - index << L"\r\n";
            index = end;
        }
    }

    if (!placedZombies.empty()) {
        output << L"\r\n开局放置的僵尸:\r\n";
        for (std::size_t index = 0; index < placedZombies.size();) {
            const auto& zombie = placedZombies[index];
            std::size_t end = index + 1;
            while (end < placedZombies.size() &&
                   placedZombies[end].row == zombie.row &&
                   placedZombies[end].xBits == zombie.xBits &&
                   placedZombies[end].id == zombie.id) {
                ++end;
            }
            const std::wstring name = zombie.id < std::size(kZombiePlacementNames)
                ? kZombiePlacementNames[zombie.id]
                : (L"未知僵尸ID " + NumberText(zombie.id));
            output << zombie.row + 1 << L"行 X坐标为" << CoordinateText(zombie.x)
                   << L" " << name << L" * " << end - index << L"\r\n";
            index = end;
        }
    }

    if (!fieldObjects.empty()) {
        const auto fieldObjectDescription = [](const FieldObjectRecord& object) {
            if (object.objectType == 7) {
                constexpr const wchar_t* vaseStyles[] = {
                    L"未知罐", L"未知罐", L"未知罐", L"普通罐", L"植物罐", L"僵尸罐"
                };
                const std::wstring styleName = object.style < std::size(vaseStyles)
                    ? vaseStyles[object.style]
                    : (L"未知罐样式" + NumberText(object.style));
                std::wstring content;
                if (object.contentType == 0) {
                    content = L"空";
                } else if (object.contentType == 1) {
                    const wchar_t* name = FindPlantName(object.value);
                    content = L"植物：" + (name != nullptr
                        ? FirstAliasName(name)
                        : (L"未知植物ID " + NumberText(object.value)));
                } else if (object.contentType == 2) {
                    content = L"僵尸：" + (object.value < std::size(kZombiePlacementNames)
                        ? std::wstring(kZombiePlacementNames[object.value])
                        : (L"未知僵尸ID " + NumberText(object.value)));
                } else if (object.contentType == 3) {
                    content = L"阳光：" + NumberText(object.value);
                } else {
                    content = L"未知内容类型 " + NumberText(object.contentType) +
                              L"，值 " + NumberText(object.value);
                }
                return styleName + L"（" + content + L"）";
            }
            switch (object.objectType) {
                case 1: return std::wstring(L"墓碑");
                case 2: return std::wstring(L"弹坑");
                case 3: return std::wstring(L"扶梯");
                case 4: return std::wstring(L"禁止种植区（禁区）");
                case 5: return std::wstring(L"钉耙");
                case 8: return std::wstring(L"蓝色传送门");
                case 9: return std::wstring(L"黑色传送门");
                case 13: return std::wstring(L"向上箭头");
                case 14: return std::wstring(L"向下箭头");
                case 15: return std::wstring(L"向左箭头");
                case 16: return std::wstring(L"向右箭头");
                default:
                    return L"未知场地物品类型 " + NumberText(object.objectType);
            }
        };
        output << L"\r\n开局布置的罐子和场地物品:\r\n";
        for (std::size_t index = 0; index < fieldObjects.size();) {
            const auto& object = fieldObjects[index];
            std::size_t end = index + 1;
            while (end < fieldObjects.size() &&
                   fieldObjects[end].row == object.row &&
                   fieldObjects[end].column == object.column &&
                   fieldObjects[end].contentType == object.contentType &&
                   fieldObjects[end].style == object.style &&
                   fieldObjects[end].objectType == object.objectType &&
                   fieldObjects[end].value == object.value) {
                ++end;
            }
            output << static_cast<std::uint32_t>(object.row) + 1 << L"行"
                   << static_cast<std::uint32_t>(object.column) + 1 << L"列 "
                   << fieldObjectDescription(object) << L" * " << end - index << L"\r\n";
            index = end;
        }
    }

    output << L"\r\n";
    if (!fixedCardMode && !conveyorMode) {
        output << L"卡牌配置（卡槽数量：" << slotCount << L"，自选卡模式）\r\n";
    } else {
        output << L"卡牌配置（卡槽数量：" << slotCount << L"，"
               << (fixedCardMode ? L"固定卡模式" : L"传送带模式") << L"）\r\n";
        for (const auto& card : cards) {
            const SeedCardValueItem* modifiedValue = findSeedCardValue(card.id);
            output << L"(ID:" << card.id << L")(SUN:";
            if (modifiedValue != nullptr && modifiedValue->sun != -1) {
                output << modifiedValue->sun;
            } else {
                output << L"默认";
            }
            output << L")(CD:";
            if (modifiedValue != nullptr && modifiedValue->cooldown != -1) {
                output << modifiedValue->cooldown;
            } else {
                output << L"默认";
            }
            output << L") " << card.name;
            if (conveyorMode) {
                output << L" (权重:" << card.weight << L")";
            }
            output << L"\r\n";
        }
    }

    output << L"\r\nban卡列表\r\n";
    const auto banCardName = [](std::uint32_t id) {
        const wchar_t* knownName = FindCardName(id);
        return knownName != nullptr
            ? DisplayCardName(id, FirstAliasName(knownName))
            : (L"ID " + NumberText(id));
    };
    std::vector<std::pair<std::uint32_t, std::uint32_t>> banCardRanges;
    std::vector<std::uint32_t> singleBanCards;
    for (std::size_t index = 0; index < banCardIds.size();) {
        const std::uint32_t start = banCardIds[index];
        std::uint32_t end = start;
        while (index + 1 < banCardIds.size() &&
               banCardIds[index + 1] == end + 1) {
            ++index;
            end = banCardIds[index];
        }
        if (end > start) {
            banCardRanges.emplace_back(start, end);
        } else {
            singleBanCards.push_back(start);
        }
        ++index;
    }
    for (const auto& range : banCardRanges) {
        output << L"从\"" << banCardName(range.first) << L"\" 到 \""
               << banCardName(range.second) << L"\"\r\n";
    }
    for (const std::uint32_t id : singleBanCards) {
        output << L"\"" << banCardName(id) << L"\"\r\n";
    }
    if (banCardIds.empty()) {
        output << L"无\r\n";
    }

    output << L"\r\n";
    const auto zombieCount = static_cast<std::size_t>(
        std::count(zombieSpawnFlags.begin(), zombieSpawnFlags.end(), true));
    output << L"出场僵尸（" << zombieCount << L"项）\r\n";
    for (std::size_t zombieId = 0; zombieId < zombieSpawnFlags.size(); ++zombieId) {
        if (!zombieSpawnFlags[zombieId]) {
            continue;
        }
        output << kZombieShortNames[zombieId];
        output << L"（级别:";
        if (modifyZombieLevels && zombieLevels[zombieId] != kDefaultZombieLevels[zombieId]) {
            output << zombieLevels[zombieId];
        } else {
            output << L"未修改";
        }
        output << L"/权重:";
        if (modifyZombieWeights && zombieWeights[zombieId] != kDefaultZombieWeights[zombieId]) {
            output << zombieWeights[zombieId];
        } else {
            output << L"未修改";
        }
        output << L"）";
        output << L"\r\n";
    }
    if (zombieCount == 0) {
        output << L"无\r\n";
    }

    output << L"\r\n";
    const auto isDeveloperAddedFeature =
        [](const std::wstring& description) {
            return description.rfind(L"(开发者模式添加)", 0) == 0;
        };
    const auto visibleEnabledCount = static_cast<std::size_t>(std::count_if(
        enabled.begin(), enabled.end(),
        [includeMatrix, &isDeveloperAddedFeature](const auto& item) {
            return includeMatrix || !isDeveloperAddedFeature(item.second);
        }));
    output << L"开启的功能（" << visibleEnabledCount << L"项）\r\n";
    for (const auto& item : enabled) {
        if (!includeMatrix && isDeveloperAddedFeature(item.second)) {
            continue;
        }
        output << item.second;
        if (includeMatrix) {
            output << L"  [0x" << HexAddress(item.first) << L"]";
        }
        output << L"\r\n";
    }
    if (visibleEnabledCount == 0) {
        output << L"无\r\n";
    }

    output << L"\r\n修改的数值（" << values.size() << L"项）\r\n";
    for (const auto& item : values) {
        output << item.description << L" = " << item.value;
        if (includeMatrix) {
            output << L"  [0x" << HexAddress(item.address) << L"]";
        }
        output << L"\r\n";
    }
    if (values.empty()) {
        output << L"无\r\n";
    }

    if (includeMatrix) {
        output << L"\r\n未标记的非零数据（" << unmarked.size()
               << L"项，暂不加入矩阵）\r\n";
    } else {
        output << L"\r\n其他数据（" << unmarked.size() << L"项）\r\n";
    }
    for (const auto& item : unmarked) {
        output << item.description << L" = " << item.value;
        if (includeMatrix) {
            output << L"  [0x" << HexAddress(item.address) << L"]";
        }
        output << L"\r\n";
    }
    if (unmarked.empty()) {
        output << L"无\r\n";
    }

    if (includeMatrix) {
        // 开发者模式矩阵按用途分组，格式保持可直接复制到 CE/汇编项目。
        output << L"\r\n// 数值类地址\r\n";
        output << L"diyValueAddress:\r\n";
        for (const auto& item : values) {
            if (IsDiyMatrixBlacklisted(item.address)) {
                continue;
            }
            output << L"dd " << HexAddress(item.address) << L"  // " << item.description << L"\r\n";
            output << L"dd #" << item.value << L"\r\n";
        }
        output << L"dd 00000000\r\ndd 00000000\r\n";

        output << L"\r\n// 非数值类地址\r\n";
        output << L"diyFeatureAddress:\r\n";
        for (const auto& item : enabled) {
            if (IsDiyMatrixBlacklisted(item.first)) {
                continue;
            }
            output << L"dd " << HexAddress(item.first) << L"  // " << item.second << L"\r\n";
        }
        output << L"dd 00000000\r\ndd 00000000\r\n";

        output << L"\r\n//整体特性控制\r\n";
        output << L"8E0700 + 23 * NEXTID:\r\n";
        output << (bgm == 0 ? L"db #-1" : (L"db #" + NumberText(bgm)))
               << L"  //bgm 默认则为-1\r\n";
        output << L"db #" << spawnMultiplier << L" //出怪倍率 默认则为0\r\n";
        output << (eliteOff ? L"db 01" : L"db 00") << L"  //关闭精英\r\n";
        output << (noCar ? L"db 01" : L"db 00") << L"  //开局无车\r\n";
        output << (noCooldown ? L"db 01" : L"db 00") << L"  //卡槽无冷却\r\n";
        output << (noGrave ? L"db 01" : L"db 00") << L"  //开局无墓\r\n";
        output << L"db " << HexByte(static_cast<std::uint8_t>(sunFallControl))
               << L"  //天降阳光控制 0为默认,1为强制降落,2为禁止降落,3为晴天\r\n";
        output << L"dd #" << (infiniteSun ? -1 : static_cast<std::int32_t>(
            initialSun == 0 ? 50 : initialSun)) << L" //初始阳光 -1则无限阳光\r\n";
        output << L"dd #" << (waveLength == 0 ? 1800 : waveLength)
               << L" //开局出怪时长 默认1800\r\n";
        output << L"dd 00000000 //游戏开始call --- 7FC为2时调用1次该call\r\n";
        output << L"dd 00000000 //关卡开始call --- 7FC为3时调用1次该call\r\n";
        output << L"dd 00000000 //波数事件call --- 557C增加时调用一次该call\r\n";
        output << L"dd 00000000 //diy杂项矩阵1 --- 输入对应diy地址则激活对应的diy功能\r\n";
        output << L"dd 00000000 //diy杂项矩阵1 --- 输入对应diy地址并修改对应的diy数值\r\n";

        if (fixedCardMode) {
            output << L"\r\n//卡槽控制\r\n";
            output << L"8DF800 + C * NEXTID: \r\n";
            output << L"//卡槽数量 + 0\r\n";
            output << L"db #" << slotCount << L"\r\n";
            output << L"//是否固定选卡 + 1\r\n";
            output << L"db 01\r\n";
            output << L"//选卡内容 + 2\r\n";
            for (std::size_t lineStart = 0; lineStart < cards.size(); lineStart += 5) {
                output << L"db";
                const std::size_t lineEnd = std::min(lineStart + 5, cards.size());
                for (std::size_t index = lineStart; index < lineEnd; ++index) {
                    output << L" #" << cards[index].id;
                }
                output << L"\r\n";
            }
        } else if (conveyorMode) {
            output << L"\r\n//传送带卡片\r\n";
            output << L"conveyorCard:\r\n";
            for (const auto& card : cards) {
                output << L"dd #" << card.id << L"\r\n";
                if (card.weight == 0) {
                    output << L"dd 00000000\r\n";
                } else {
                    output << L"dd #" << card.weight << L"\r\n";
                }
            }
            output << L"dd FFFFFFFF\r\n";
        }

        output << L"\r\nBanCardId://ban卡表\r\n";
        for (const std::uint32_t id : developerBanCardIds) {
            if (id == 0) {
                output << L"dd #-1\r\n";
            } else {
                output << L"dd #" << id << L"\r\n";
            }
        }
        output << L"dd 00000000\r\n";

        if (!seedCardValues.empty()) {
            output << L"\r\n//卡片阳光冷却表\r\n";
            output << L"SeedCardValue:\r\n";
            for (const auto& item : seedCardValues) {
                output << L"dd #" << item.id << L"\r\n";
                output << L"dd #" << item.sun << L"\r\n";
                output << L"dd #" << item.cooldown << L"\r\n";
            }
            output << L"dd FFFFFFFF\r\n";
        }

        if (modifyZombieWeights) {
            output << L"\r\n// 出怪权重\r\n";
            output << L"zombieWeight:\r\n";
            for (std::size_t zombieId = 0; zombieId < zombieWeights.size(); ++zombieId) {
                if (zombieWeights[zombieId] == kDefaultZombieWeights[zombieId]) {
                    continue;
                }
                output << L"dd #" << (zombieId == 0 ? 33 : zombieId) << L"\r\n";
                if (zombieWeights[zombieId] == 0) {
                    output << L"dd 00000000\r\n";
                } else {
                    output << L"dd #" << zombieWeights[zombieId] << L"\r\n";
                }
            }
            output << L"dd 00000000\r\n";
        }

        if (modifyZombieLevels) {
            output << L"\r\n// 出怪级别\r\n";
            output << L"zombieLevel:\r\n";
            for (std::size_t zombieId = 0; zombieId < zombieLevels.size(); ++zombieId) {
                if (zombieLevels[zombieId] == kDefaultZombieLevels[zombieId]) {
                    continue;
                }
                output << L"dd #" << (zombieId == 0 ? 33 : zombieId) << L"\r\n";
                if (zombieLevels[zombieId] == 0) {
                    output << L"dd 00000000\r\n";
                } else {
                    output << L"dd #" << zombieLevels[zombieId] << L"\r\n";
                }
            }
            output << L"dd 00000000\r\n";
        }

        output << L"\r\n// 开局提示\r\n";
        output << L"startLevelMessage:\r\n";
        const std::size_t messageTextSize =
            startLevelMessageBytes.empty() ? 0 : startLevelMessageBytes.size() - 1;
        for (std::size_t lineStart = 0; lineStart < messageTextSize; lineStart += 20) {
            const std::size_t lineEnd = std::min(lineStart + 20, messageTextSize);
            output << L"db ";
            for (std::size_t index = lineStart; index < lineEnd; ++index) {
                if (index != lineStart) {
                    output << L" ";
                }
                output << HexByte(startLevelMessageBytes[index]);
            }
            output << L"\r\n";
        }
        output << L"db 00\r\n";

        output << L"\r\n810000+40*ZID:  // 名称\r\n";
        output << L"db";
        const std::size_t levelNameTextSize =
            levelNameBytes.empty() ? 0 : levelNameBytes.size() - 1;
        for (std::size_t index = 0; index < levelNameTextSize; ++index) {
            output << L" " << HexByte(levelNameBytes[index]);
        }
        output << L" 00 00\r\n";
        output << L"810012+40* ZID:  //场景,波数,难度\r\n";
        output << L"db #" << TwoDigitNumber(scene) << L" //场景\r\n";
        output << L"db #" << TwoDigitNumber(totalWaves) << L" //波数\r\n";
        output << L"db #" << TwoDigitNumber(difficulty) << L" //关卡名称颜色\r\n";
        output << L"81001D+40*ZID:// 出怪列表\r\n";
        for (std::size_t zombieId = 0; zombieId < zombieSpawnFlags.size(); ++zombieId) {
            output << (zombieSpawnFlags[zombieId] ? L"db 01" : L"db 00")
                   << L"  // " << kZombieShortNames[zombieId] << L"\r\n";
        }

        const bool useBytePlantData = !placedPlants.empty() && std::all_of(
            placedPlants.begin(), placedPlants.end(), [](const PlacedPlant& plant) {
                return plant.row <= 0xFF && plant.column <= 0xFF;
            });
        const bool useByteZombieData = !placedZombies.empty() && std::all_of(
            placedZombies.begin(), placedZombies.end(), [](const PlacedZombie& zombie) {
                const std::int32_t column = std::max<std::int32_t>(0,
                    static_cast<std::int32_t>((zombie.x - 10.0f) / 80.0f));
                return zombie.row <= 0xFF && column <= 0xFF;
            });
        const auto hasFieldObjectType = [&fieldObjects](std::uint32_t type) {
            return std::any_of(
                fieldObjects.begin(), fieldObjects.end(),
                [type](const FieldObjectRecord& object) {
                    return object.objectType == type;
                });
        };
        const bool hasInitLevelCall =
            modifiedRowSpawnTypeCount != 0 || !fieldObjects.empty() ||
            !placedPlants.empty() || !placedZombies.empty();

        if (hasInitLevelCall) {
            output << L"\r\n// 关卡初始化Call\r\n";
            output << L"InitLevelCall:\r\n";
            output << L"pushad\r\n";
        }

        if (modifiedRowSpawnTypeCount != 0) {
            output << L"// 设置每行出怪类型：主动读取关卡对象指针并检查两层空指针\r\n";
            output << L"mov eax,[006A9EC0]\r\n";
            output << L"test eax,eax\r\n";
            output << L"je short InitLevelRowSpawnTypeDone\r\n";
            output << L"mov eax,[eax+768]\r\n";
            output << L"test eax,eax\r\n";
            output << L"je short InitLevelRowSpawnTypeDone\r\n";
            for (std::size_t row = 0; row < rowSpawnTypes.size(); ++row) {
                const std::uint8_t fileType = rowSpawnTypes[row];
                if (fileType == 0 || fileType > 3) {
                    continue;
                }
                const std::uint32_t gameType = fileType - 1;
                output << L"mov dword ptr [eax+" << std::uppercase << std::hex
                       << (0x5D8 + row * 4) << std::dec << L"],#"
                       << gameType << L" // 第" << row + 1 << L"行：";
                if (fileType == 1) {
                    output << L"禁用出怪";
                } else if (fileType == 2) {
                    output << L"陆地出怪";
                } else {
                    output << L"水路出怪";
                }
                output << L"\r\n";
            }
            output << L"InitLevelRowSpawnTypeDone:\r\n";
        }

        if (!fieldObjects.empty()) {
            if (fieldObjects.size() == 1) {
                const auto& object = fieldObjects.front();
                const std::uint32_t row = object.row;
                const std::uint32_t column = object.column;
                output << L"// 开局布置单个场地物品：直接调用\r\n";
                if (object.objectType >= 13 && object.objectType <= 16) {
                    constexpr const wchar_t* arrowNames[] = {
                        L"向上箭头", L"向下箭头", L"向左箭头", L"向右箭头"
                    };
                    output << L"//此处应该生成"
                           << arrowNames[object.objectType - 13]
                           << L" --- 预留代码\r\n";
                } else {
                    output << L"pushad\r\n";
                    switch (object.objectType) {
                        case 1:
                            output << L"// 生成墓碑\r\n";
                            output << L"push #" << row << L"\r\n";
                            output << L"push #" << column << L"\r\n";
                            output << L"call 0082C3CB\r\n";
                            break;
                        case 2:
                            output << L"// 生成弹坑\r\n";
                            output << L"push #" << row << L"\r\n";
                            output << L"push #" << column << L"\r\n";
                            output << L"push #" << object.value << L"\r\n";
                            output << L"call 0082C3A3\r\n";
                            break;
                        case 3:
                            output << L"// 生成扶梯\r\n";
                            output << L"mov eax,[006A9EC0]\r\n";
                            output << L"mov eax,[eax+768]\r\n";
                            output << L"mov edi,#" << row << L"\r\n";
                            output << L"push #" << column << L"\r\n";
                            output << L"call 00408F40\r\n";
                            break;
                        case 4:
                            output << L"// 生成禁止种植区（禁区）\r\n";
                            output << L"push #" << row << L"\r\n";
                            output << L"push #" << column << L"\r\n";
                            output << L"call 008DA500\r\n";
                            break;
                        case 5:
                            output << L"// 生成钉耙\r\n";
                            output << L"mov dword ptr [007F893A],#" << row << L"\r\n";
                            output << L"mov dword ptr [007F893E],#" << column << L"\r\n";
                            output << L"call 007F8900\r\n";
                            break;
                        case 7:
                            output << L"// 生成普通罐、植物罐或僵尸罐\r\n";
                            output << L"push #" << static_cast<std::uint32_t>(object.contentType)
                                   << L" //罐子内容id\r\n";
                            output << L"push #" << (object.contentType == 3 ? object.value : 0)
                                   << L" //阳光数量\r\n";
                            output << L"push #" << (object.contentType == 1 ? object.value : 0)
                                   << L" //植物id\r\n";
                            output << L"push #" << (object.contentType == 2 ? object.value : 0)
                                   << L" //僵尸id\r\n";
                            output << L"push #" << row << L" //行\r\n";
                            output << L"push #" << column << L" //列\r\n";
                            output << L"push #" << static_cast<std::uint32_t>(object.style)
                                   << L" //罐子id\r\n";
                            output << L"call 0082C33B\r\n";
                            break;
                        case 8:
                        case 9:
                            output << L"// 生成"
                                   << (object.objectType == 8 ? L"蓝色" : L"黑色")
                                   << L"传送门\r\n";
                            output << L"push #" << row << L"\r\n";
                            output << L"push #" << column << L"\r\n";
                            output << L"push #" << (object.objectType == 8 ? 4 : 5) << L"\r\n";
                            output << L"call 008F3040\r\n";
                            break;
                        default:
                            output << L"//此处应该生成未知场地物品类型 "
                                   << object.objectType << L" --- 预留代码\r\n";
                            break;
                    }
                    output << L"popad\r\n";
                }
            } else {
            output << L"// 开局布置罐子和场地物品：共用一个 Call 分派循环\r\n";
            if (hasFieldObjectType(13)) {
                output << L"//此处应该生成向上箭头 --- 预留代码\r\n";
            }
            if (hasFieldObjectType(14)) {
                output << L"//此处应该生成向下箭头 --- 预留代码\r\n";
            }
            if (hasFieldObjectType(15)) {
                output << L"//此处应该生成向左箭头 --- 预留代码\r\n";
            }
            if (hasFieldObjectType(16)) {
                output << L"//此处应该生成向右箭头 --- 预留代码\r\n";
            }
            output << L"mov esi,FieldObjectCallData\r\n";
            output << L"FieldObjectCallLoop:\r\n";
            output << L"cmp esi,FieldObjectCallDataEnd\r\n";
            output << L"jae FieldObjectCallDone\r\n";
            output << L"mov eax,[esi+4] //场地物品类型\r\n";
            if (hasFieldObjectType(1)) {
                output << L"cmp eax,01\r\nje FieldObjectCallGrave\r\n";
            }
            if (hasFieldObjectType(2)) {
                output << L"cmp eax,02\r\nje FieldObjectCallCrater\r\n";
            }
            if (hasFieldObjectType(3)) {
                output << L"cmp eax,03\r\nje FieldObjectCallLadder\r\n";
            }
            if (hasFieldObjectType(4)) {
                output << L"cmp eax,04\r\nje FieldObjectCallForbidden\r\n";
            }
            if (hasFieldObjectType(5)) {
                output << L"cmp eax,05\r\nje FieldObjectCallRake\r\n";
            }
            if (hasFieldObjectType(7)) {
                output << L"cmp eax,07\r\nje FieldObjectCallVase\r\n";
            }
            if (hasFieldObjectType(8) || hasFieldObjectType(9)) {
                output << L"cmp eax,08\r\nje FieldObjectCallPortal\r\n";
                output << L"cmp eax,09\r\nje FieldObjectCallPortal\r\n";
            }
            output << L"jmp FieldObjectCallNext\r\n";

            if (hasFieldObjectType(1)) {
                output << L"// 生成墓碑\r\n";
                output << L"FieldObjectCallGrave:\r\n";
                output << L"pushad\r\n";
                output << L"movzx eax,byte ptr [esi]\r\npush eax //行\r\n";
                output << L"movzx eax,byte ptr [esi+1]\r\npush eax //列\r\n";
                output << L"call 0082C3CB\r\n";
                output << L"popad\r\n";
                output << L"jmp FieldObjectCallNext\r\n";
            }
            if (hasFieldObjectType(2)) {
                output << L"// 生成弹坑\r\n";
                output << L"FieldObjectCallCrater:\r\n";
                output << L"pushad\r\n";
                output << L"movzx eax,byte ptr [esi]\r\npush eax //行\r\n";
                output << L"movzx eax,byte ptr [esi+1]\r\npush eax //列\r\n";
                output << L"push dword ptr [esi+8] //时间\r\n";
                output << L"call 0082C3A3\r\n";
                output << L"popad\r\n";
                output << L"jmp FieldObjectCallNext\r\n";
            }
            if (hasFieldObjectType(3)) {
                output << L"// 生成扶梯\r\n";
                output << L"FieldObjectCallLadder:\r\n";
                output << L"pushad\r\n";
                output << L"mov eax,[006A9EC0]\r\n";
                output << L"mov eax,[eax+768]\r\n";
                output << L"movzx edi,byte ptr [esi] //行\r\n";
                output << L"movzx ecx,byte ptr [esi+1]\r\npush ecx //列\r\n";
                output << L"call 00408F40\r\n";
                output << L"popad\r\n";
                output << L"jmp FieldObjectCallNext\r\n";
            }
            if (hasFieldObjectType(4)) {
                output << L"// 生成禁止种植区（禁区）\r\n";
                output << L"FieldObjectCallForbidden:\r\n";
                output << L"pushad\r\n";
                output << L"movzx eax,byte ptr [esi]\r\npush eax //行\r\n";
                output << L"movzx eax,byte ptr [esi+1]\r\npush eax //列\r\n";
                output << L"call 008DA500\r\n";
                output << L"popad\r\n";
                output << L"jmp FieldObjectCallNext\r\n";
            }
            if (hasFieldObjectType(5)) {
                output << L"// 生成钉耙\r\n";
                output << L"FieldObjectCallRake:\r\n";
                output << L"pushad\r\n";
                output << L"movzx eax,byte ptr [esi]\r\n";
                output << L"mov [007F893A],eax //行\r\n";
                output << L"movzx eax,byte ptr [esi+1]\r\n";
                output << L"mov [007F893E],eax //列\r\n";
                output << L"call 007F8900\r\n";
                output << L"popad\r\n";
                output << L"jmp FieldObjectCallNext\r\n";
            }
            if (hasFieldObjectType(7)) {
                output << L"// 生成普通罐、植物罐或僵尸罐\r\n";
                output << L"FieldObjectCallVase:\r\n";
                output << L"pushad\r\n";
                output << L"xor ebx,ebx //阳光数量\r\n";
                output << L"xor ecx,ecx //植物id\r\n";
                output << L"xor edx,edx //僵尸id\r\n";
                output << L"mov eax,[esi+8]\r\n";
                output << L"cmp byte ptr [esi+2],01\r\n";
                output << L"je short FieldObjectVasePlant\r\n";
                output << L"cmp byte ptr [esi+2],02\r\n";
                output << L"je short FieldObjectVaseZombie\r\n";
                output << L"cmp byte ptr [esi+2],03\r\n";
                output << L"je short FieldObjectVaseSun\r\n";
                output << L"jmp short FieldObjectVaseArguments\r\n";
                output << L"FieldObjectVasePlant:\r\nmov ecx,eax\r\n";
                output << L"jmp short FieldObjectVaseArguments\r\n";
                output << L"FieldObjectVaseZombie:\r\nmov edx,eax\r\n";
                output << L"jmp short FieldObjectVaseArguments\r\n";
                output << L"FieldObjectVaseSun:\r\nmov ebx,eax\r\n";
                output << L"FieldObjectVaseArguments:\r\n";
                output << L"movzx eax,byte ptr [esi+2]\r\npush eax //罐子内容id\r\n";
                output << L"push ebx //阳光数量\r\n";
                output << L"push ecx //植物id\r\n";
                output << L"push edx //僵尸id\r\n";
                output << L"movzx eax,byte ptr [esi]\r\npush eax //行\r\n";
                output << L"movzx eax,byte ptr [esi+1]\r\npush eax //列\r\n";
                output << L"movzx eax,byte ptr [esi+3]\r\npush eax //罐子id\r\n";
                output << L"call 0082C33B\r\n";
                output << L"popad\r\n";
                output << L"jmp FieldObjectCallNext\r\n";
            }
            if (hasFieldObjectType(8) || hasFieldObjectType(9)) {
                output << L"// 生成蓝色或黑色传送门\r\n";
                output << L"FieldObjectCallPortal:\r\n";
                output << L"pushad\r\n";
                output << L"movzx eax,byte ptr [esi]\r\npush eax //行\r\n";
                output << L"movzx eax,byte ptr [esi+1]\r\npush eax //列\r\n";
                output << L"mov eax,[esi+4]\r\nsub eax,04\r\npush eax //4蓝5黑\r\n";
                output << L"call 008F3040\r\n";
                output << L"popad\r\n";
                output << L"jmp FieldObjectCallNext\r\n";
            }
            output << L"FieldObjectCallNext:\r\n";
            output << L"add esi,0C\r\n";
            output << L"jmp FieldObjectCallLoop\r\n";
            output << L"FieldObjectCallDone:\r\n";
            }
        }

        if (!placedPlants.empty()) {
            if (placedPlants.size() == 1) {
                const auto& plant = placedPlants.front();
                output << L"// 开局种植单个植物：直接调用\r\n";
                output << L"pushad\r\n";
                output << L"push #" << plant.id << L" //植物ID\r\n";
                output << L"push #" << plant.row << L" //行\r\n";
                output << L"push #" << plant.column << L" //列\r\n";
                output << L"call 0082B4DD\r\n";
                output << L"popad\r\n";
            } else {
                output << L"// 开局种植多个植物：共用一个植物 Call 循环\r\n";
                output << L"mov esi,PlantCallData\r\n";
                output << L"PlantCallLoop:\r\n";
                output << L"cmp esi,PlantCallDataEnd\r\n";
                output << L"jae short PlantCallDone\r\n";
                output << L"pushad\r\n";
                if (useBytePlantData) {
                    output << L"movzx eax,byte ptr [esi] //植物ID\r\n";
                    output << L"push eax\r\n";
                    output << L"movzx eax,byte ptr [esi+1] //行\r\n";
                    output << L"push eax\r\n";
                    output << L"movzx eax,byte ptr [esi+2] //列\r\n";
                    output << L"push eax\r\n";
                } else {
                    output << L"movzx eax,byte ptr [esi] //植物ID\r\n";
                    output << L"push eax\r\n";
                    output << L"push dword ptr [esi+1] //行\r\n";
                    output << L"push dword ptr [esi+5] //列\r\n";
                }
                output << L"call 0082B4DD\r\n";
                output << L"popad\r\n";
                output << (useBytePlantData ? L"add esi,03\r\n" : L"add esi,09\r\n");
                output << L"jmp short PlantCallLoop\r\n";
                output << L"PlantCallDone:\r\n";
            }
        }

        if (!placedZombies.empty()) {
            if (placedZombies.size() == 1) {
                const auto& zombie = placedZombies.front();
                const std::int32_t column = std::max<std::int32_t>(0,
                    static_cast<std::int32_t>((zombie.x - 10.0f) / 80.0f));
                output << L"// 开局放置单个僵尸：直接调用\r\n";
                output << L"pushad\r\n";
                output << L"mov ecx,[006A9EC0]\r\n";
                output << L"mov ecx,[ecx+768]\r\n";
                output << L"mov ecx,[ecx+160]\r\n";
                output << L"mov eax,#" << zombie.row << L" //行\r\n";
                output << L"push #" << column << L" //列\r\n";
                output << L"push #" << zombie.id << L" //僵尸类型\r\n";
                output << L"call 0042A0F0\r\n";
                output << L"popad\r\n";
            } else {
                output << L"// 开局放置多个僵尸：共用一个僵尸 Call 循环\r\n";
                output << L"mov esi,ZombieCallData\r\n";
                output << L"ZombieCallLoop:\r\n";
                output << L"cmp esi,ZombieCallDataEnd\r\n";
                output << L"jae short ZombieCallDone\r\n";
                output << L"pushad\r\n";
                output << L"mov ecx,[006A9EC0]\r\n";
                output << L"test ecx,ecx\r\n";
                output << L"je short ZombieCallAbort\r\n";
                output << L"mov ecx,[ecx+768]\r\n";
                output << L"test ecx,ecx\r\n";
                output << L"je short ZombieCallAbort\r\n";
                output << L"mov ecx,[ecx+160]\r\n";
                output << L"test ecx,ecx\r\n";
                output << L"je short ZombieCallAbort\r\n";
                if (useByteZombieData) {
                    output << L"movzx eax,byte ptr [esi+1] //行\r\n";
                    output << L"movzx edx,byte ptr [esi+2] //列\r\n";
                    output << L"push edx\r\n";
                    output << L"movzx edx,byte ptr [esi] //僵尸类型\r\n";
                    output << L"push edx\r\n";
                } else {
                    output << L"mov eax,[esi+1] //行\r\n";
                    output << L"push dword ptr [esi+5] //列\r\n";
                    output << L"movzx edx,byte ptr [esi] //僵尸类型\r\n";
                    output << L"push edx\r\n";
                }
                output << L"call 0042A0F0\r\n";
                output << L"popad\r\n";
                output << (useByteZombieData ? L"add esi,03\r\n" : L"add esi,09\r\n");
                output << L"jmp short ZombieCallLoop\r\n";
                output << L"ZombieCallAbort:\r\n";
                output << L"popad\r\n";
                output << L"ZombieCallDone:\r\n";
            }
        }

        if (hasInitLevelCall) {
            output << L"popad\r\n";
            output << L"ret\r\n";
        }

        // 数据表统一放在 InitLevelCall 的 ret 后，避免正常执行流进入数据。
        if (fieldObjects.size() > 1) {
            const auto fieldTypeName = [](std::uint32_t type) {
                switch (type) {
                    case 1: return L"墓碑";
                    case 2: return L"弹坑";
                    case 3: return L"扶梯";
                    case 4: return L"禁止种植区";
                    case 5: return L"钉耙";
                    case 7: return L"罐子";
                    case 8: return L"蓝色传送门";
                    case 9: return L"黑色传送门";
                    case 13: return L"向上箭头";
                    case 14: return L"向下箭头";
                    case 15: return L"向左箭头";
                    case 16: return L"向右箭头";
                    default: return L"未知场地物品";
                }
            };
            output << L"FieldObjectCallData:\r\n";
            for (const auto& object : fieldObjects) {
                output << L"db #" << static_cast<std::uint32_t>(object.row)
                       << L",#" << static_cast<std::uint32_t>(object.column)
                       << L",#" << static_cast<std::uint32_t>(object.contentType)
                       << L",#" << static_cast<std::uint32_t>(object.style) << L"\r\n";
                output << L"dd #" << object.objectType << L",#" << object.value
                       << L" // " << fieldTypeName(object.objectType) << L"，"
                       << static_cast<std::uint32_t>(object.row) + 1 << L"行"
                       << static_cast<std::uint32_t>(object.column) + 1 << L"列\r\n";
            }
            output << L"FieldObjectCallDataEnd:\r\n";
        }

        if (placedPlants.size() > 1) {
            output << L"PlantCallData:\r\n";
            for (const auto& plant : placedPlants) {
                const wchar_t* knownName = FindPlantName(plant.id);
                const std::wstring name = knownName != nullptr
                    ? FirstAliasName(knownName)
                    : (L"未知植物ID " + NumberText(plant.id));
                if (useBytePlantData) {
                    output << L"db #" << plant.id << L",#"
                           << plant.row << L",#" << plant.column;
                } else {
                    output << L"db #" << plant.id << L"\r\n";
                    output << L"dd #" << plant.row << L",#" << plant.column;
                }
                output << L" // " << name << L"，" << plant.row + 1 << L"行"
                       << plant.column + 1 << L"列\r\n";
            }
            output << L"PlantCallDataEnd:\r\n";
        }

        if (placedZombies.size() > 1) {
            output << L"ZombieCallData:\r\n";
            for (const auto& zombie : placedZombies) {
                const std::int32_t column = std::max<std::int32_t>(0,
                    static_cast<std::int32_t>((zombie.x - 10.0f) / 80.0f));
                const std::wstring name = zombie.id < std::size(kZombiePlacementNames)
                    ? kZombiePlacementNames[zombie.id]
                    : (L"未知僵尸ID " + NumberText(zombie.id));
                if (useByteZombieData) {
                    output << L"db #" << zombie.id << L",#" << zombie.row
                           << L",#" << column;
                } else {
                    output << L"db #" << zombie.id << L"\r\n";
                    output << L"dd #" << zombie.row << L",#" << column;
                }
                output << L" // " << name << L"，"
                       << zombie.row + 1 << L"行，X坐标"
                       << CoordinateText(zombie.x) << L"\r\n";
            }
            output << L"ZombieCallDataEnd:\r\n";
        }
    }
    return output.str();
}


} // namespace pvz
