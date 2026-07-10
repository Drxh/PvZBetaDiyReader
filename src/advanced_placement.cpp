#include "advanced_placement.h"
#include "advanced_placement_reader.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <sstream>

#include "binary_utils.h"
#include "coordinate_utils.h"
#include "parser_names.h"
#include "text_utils.h"

#include "advanced_plant_defaults.h"
#include "advanced_zombie_defaults.h"
namespace pvz {
namespace {

constexpr const wchar_t* kZombieNames[] = {
    L"普通僵尸", L"旗帜僵尸", L"路障僵尸", L"撑杆僵尸", L"铁桶僵尸",
    L"读报僵尸", L"铁栅门僵尸", L"橄榄球僵尸", L"舞王僵尸", L"伴舞僵尸",
    L"鸭子救生圈僵尸", L"潜水僵尸", L"雪橇车僵尸", L"雪橇僵尸小队",
    L"海豚僵尸", L"小丑僵尸", L"气球僵尸", L"矿工僵尸", L"跳跳僵尸",
    L"雪人僵尸", L"蹦极僵尸", L"扶梯僵尸", L"篮球僵尸", L"巨人僵尸",
    L"小鬼僵尸", L"僵王博士", L"豌豆僵尸", L"坚果僵尸", L"辣椒僵尸",
    L"机枪僵尸", L"窝瓜僵尸", L"高坚果僵尸", L"红眼巨人"
};

// 将紧凑记录按单行 BYTE 输出，减少大量高级放置数据占用的文本行数。
void AppendByteRecord(
    std::wostringstream& output,
    const std::vector<std::uint8_t>& bytes,
    const std::wstring& comment) {
    output << L"db ";
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        if (index != 0) output << L" ";
        output << std::uppercase << std::hex;
        output.width(2);
        output.fill(L'0');
        output << static_cast<std::uint32_t>(bytes[index]);
    }
    output << std::dec << L" //" << comment << L"\r\n";
}

// 写入 byte 修改项：WORD 目标偏移 + BYTE 目标值。
// 运行时读取 offset 到 EBX 后，用 [eax+ebx] 写入刚生成对象。
void AppendByteModifier(
    std::vector<std::uint8_t>& bytes,
    std::uint16_t offset,
    std::uint8_t value) {
    AppendWordBytes(bytes, offset);
    bytes.push_back(value);
}

// 写入 dword 修改项：WORD 目标偏移 + DWORD 目标值。
// 用独立 dword 表，避免 byte 字段被 dword 写入覆盖相邻状态。
void AppendDwordModifier(
    std::vector<std::uint8_t>& bytes,
    std::uint16_t offset,
    std::uint32_t value) {
    AppendWordBytes(bytes, offset);
    AppendDwordBytes(bytes, value);
}

// 按最新编号表把高级放置场地物品 ID 转为普通显示名称。
std::wstring FieldObjectName(std::uint32_t type) {
    switch (type) {
        case 1: return L"墓碑";
        case 2: return L"弹坑";
        case 3: return L"梯子";
        case 4: return L"传送门(白)";
        case 5: return L"传送门(黑)";
        case 6: return L"脑子(水族馆)";
        case 7: return L"罐子";
        case 8: return L"未知场地物品";
        case 9: return L"浇水/施肥/放歌/杀虫";
        case 10: return L"蜗牛";
        case 11: return L"钉耙";
        case 12: return L"脑子(IZ)";
        case 13: return L"向上箭头";
        case 14: return L"向下箭头";
        case 15: return L"向左箭头";
        case 16: return L"向右箭头";
        case 17: return L"僵尸恶心器(隐藏场地物品)";
        default: return L"未知场地物品ID " + NumberText(type);
    }
}

// 罐子类型只在 GridItemType=7 时有效，其他场地物品会复用这些字节。
std::wstring VaseTypeName(std::uint8_t type) {
    switch (type) {
        case 3: return L"问号罐";
        case 4: return L"植物罐";
        case 5: return L"僵尸罐";
        default: return L"未知罐子类型 " + NumberText(type);
    }
}

// 按僵尸 ID 返回高级放置普通显示名称；未知 ID 保留数字，避免误判。
std::wstring ZombieName(std::uint32_t id) {
    if (id < std::size(kZombieNames)) {
        return kZombieNames[id];
    }
    return L"未知僵尸ID " + NumberText(id);
}

// 按卡片 ID 返回罐子内容显示名称；找不到时输出未知卡片 ID。
std::wstring CardName(std::uint32_t id) {
    const wchar_t* name = FindCardName(id);
    return name != nullptr
        ? FirstAliasName(name)
        : (L"未知卡片ID " + NumberText(id));
}

// 按 beta地址记录 的“物品”表把原版物品 ID 转为显示名称。
std::wstring ItemName(std::uint32_t id) {
    switch (id) {
        case 1: return L"硬币";
        case 2: return L"金币";
        case 3: return L"钻石";
        case 4: return L"中等阳光";
        case 5: return L"小阳光";
        case 6: return L"大阳光";
        case 7: return L"冒险冲关掉落植物卡片";
        case 8: return L"奖杯";
        case 9: return L"铲子";
        case 10: return L"图鉴";
        case 11: return L"车钥匙";
        case 12: return L"罐子";
        case 13: return L"水壶";
        case 14: return L"玉米卷";
        case 15: return L"纸条";
        case 16: return L"植物卡片";
        case 17: return L"礼物(盆栽)";
        case 18: return L"钱袋";
        case 19: return L"礼物(盆栽2)";
        case 20: return L"钱袋2";
        case 21: return L"银向日葵";
        case 22: return L"金向日葵";
        case 23: return L"巧克力";
        case 24: return L"巧克力2";
        case 25: return L"礼物(解锁迷你游戏)";
        case 26: return L"礼物(解锁解谜模式)";
        case 27: return L"礼物(解锁生存模式)";
        default: return L"未知物品ID " + NumberText(id);
    }
}

// 按 beta地址记录 的“物品状态”表把高级放置物品的运动方式转为显示名称。
std::wstring ItemMotionStateName(std::uint8_t motionState) {
    switch (motionState) {
        case 0: return L"快速下落";
        case 1: return L"缓慢下落";
        case 2: return L"缓慢弹出";
        case 3: return L"快速弹出";
        case 4: return L"立刻收集";
        case 5: return L"停留一会后收集";
        case 6: return L"飞过来";
        case 7: return L"上方停留";
        default: return L"未知运动方式 " + NumberText(motionState);
    }
}

// 原版物品中只有卡片类物品才允许读取 +68 的卡片类型字段。
bool IsCardItem(std::uint32_t itemType) {
    return itemType == 7 || itemType == 16;
}

// 按植物 ID 返回高级放置普通显示名称；多别名只取第一个类别名。
std::wstring PlantName(std::uint32_t id) {
    const wchar_t* name = FindPlantName(id);
    return name != nullptr
        ? FirstAliasName(name)
        : (L"未知植物ID " + NumberText(id));
}

// 高级隐藏植物的普通显示名；隐藏判定2直接按对应植物ID显示。
std::wstring AdvancedPlantName(const AdvancedPlant& plant) {
    const AdvancedPlant normalized = NormalizePlantPropertiesForDefault(plant);
    if (normalized.hiddenFlag2 != 0) {
        return PlantName(normalized.hiddenFlag2);
    }
    if (normalized.hiddenFlag1 != 0) {
        switch (normalized.hiddenFlag1) {
            case 1: return L"火豌豆";
            case 2: return L"僵尸菇";
            case 3: return L"小盆菇";
            case 4: return L"冰叶草";
            case 5: return L"反弹树桩";
            case 6: return L"雪人头";
            case 7: return L"留声机";
            case 8: return L"窝窝瓜";
            case 9: return L"魔术豆";
            case 11: return L"双生樱桃";
            case 12: return L"迷你樱桃";
            case 13: return L"迷转豆";
        }
    }
    if (normalized.hiddenFlag3 != 0) {
        if (plant.plantId == 14) return L"黄金魅惑菇";
        if (plant.plantId == 12) return L"反应菇";
    }
    return PlantName(normalized.plantId);
}

// 隐藏判定2拥有数值时可直接作为植物ID调用内部植物Call。
std::uint32_t AdvancedPlantCallId(const AdvancedPlant& plant) {
    const AdvancedPlant normalized = NormalizePlantPropertiesForDefault(plant);
    return normalized.plantId;
}

// 高级放置的隐形字段中 0 和 1 都表示默认状态，只有其它值需要还原。
bool IsInvisibleModified(std::uint8_t invisible) {
    return invisible != 0 && invisible != 1;
}

// 读取默认植物属性后判断字段是否需要展示或写回；无默认记录时沿用0/1默认规则。
template <typename Member>
bool PlantFieldChanged(
    const AdvancedPlant& plant,
    const AdvancedPlant* defaults,
    Member member) {
    const AdvancedPlant normalized = NormalizePlantPropertiesForDefault(plant);
    if (defaults == nullptr) {
        return normalized.*member != 0;
    }
    const AdvancedPlant normalizedDefault =
        NormalizePlantPropertiesForDefault(*defaults);
    return normalized.*member != normalizedDefault.*member;
}

// 根据罐子内容类型生成普通输出文本，只有 GridItemType=7 时该字段组才按罐子解释。
std::wstring VaseContentText(const AdvancedFieldObject& object) {
    switch (object.vaseContentType) {
        case 0:
            return L"空";
        case 1:
            return CardName(object.vaseCardId);
        case 2:
            return ZombieName(object.vaseZombieOrArrowWhitelist);
        case 3:
            return NumberText(object.vaseSunCount) + L"阳光";
        default:
            return L"未知内容类型 " + NumberText(object.vaseContentType);
    }
}

// 箭头白名单字段大于 32 时表示全部僵尸，否则按僵尸 ID 显示。
std::wstring ArrowWhitelistText(const AdvancedFieldObject& object) {
    if (object.vaseZombieOrArrowWhitelist > 32) {
        return L"全部僵尸";
    }
    return ZombieName(object.vaseZombieOrArrowWhitelist);
}

// 普通输出中追加植物的非默认高级属性说明。
// 矿工聪明值只对矿工僵尸有效，并按游戏实际语义归一为聪明5、不聪明15。

void AppendPlantProperties(
    std::wostringstream& output,
    const AdvancedPlant& plant) {
    std::vector<std::wstring> properties;
    const AdvancedPlant* defaults = FindDefaultPlantProperties(plant);
    if (defaults != nullptr && PlantPropertiesEqual(plant, *defaults)) return;
    const AdvancedPlant normalized = NormalizePlantPropertiesForDefault(plant);
    const auto changed = [&plant, defaults](auto member) {
        return PlantFieldChanged(plant, defaults, member);
    };
    if (defaults == nullptr
            ? IsInvisibleModified(normalized.invisible)
            : changed(&AdvancedPlant::invisible)) {
        properties.emplace_back(
            L"隐形判定:" + NumberText(normalized.invisible));
    }
    if (changed(&AdvancedPlant::invincible) && normalized.invincible == 1) {
        properties.emplace_back(L"无敌");
    }
    if (changed(&AdvancedPlant::reverse) && normalized.reverse == 1) {
        properties.emplace_back(L"反向");
    }
    if (changed(&AdvancedPlant::flattened)) {
        properties.emplace_back(
            normalized.flattened == 2 ? L"战术压扁" : L"压扁");
    }
    if (changed(&AdvancedPlant::wsad) && normalized.wsad == 1) {
        properties.emplace_back(L"允许WSAD移动");
    }
    if (changed(&AdvancedPlant::protectedFlag) &&
        normalized.protectedFlag == 1) {
        properties.emplace_back(L"需要保护");
    }
    if (changed(&AdvancedPlant::bodyHp)) {
        properties.emplace_back(L"本体血量:" + NumberText(normalized.bodyHp));
    }
    if (changed(&AdvancedPlant::propertyTimer)) {
        properties.emplace_back(
            L"属性倒计时:" + NumberText(normalized.propertyTimer));
    }
    if (changed(&AdvancedPlant::hiddenFlag3) && normalized.hiddenFlag3 != 0) {
        properties.emplace_back(
            L"隐藏判定3:" + NumberText(normalized.hiddenFlag3));
    }
    if (changed(&AdvancedPlant::hiddenFlag1) && normalized.hiddenFlag1 != 0) {
        properties.emplace_back(
            L"隐藏判定1:" + NumberText(normalized.hiddenFlag1));
    }
    if (changed(&AdvancedPlant::hiddenFlag2) && normalized.hiddenFlag2 != 0) {
        properties.emplace_back(
            L"隐藏判定2:" + NumberText(normalized.hiddenFlag2));
    }
    if (properties.empty()) return;
    output << L" (";
    for (std::size_t index = 0; index < properties.size(); ++index) {
        if (index != 0) output << L"/";
        output << properties[index];
    }
    output << L")";
}

// 普通输出中追加僵尸的非默认高级属性说明。
void AppendZombieProperties(
    std::wostringstream& output,
    const AdvancedZombie& zombie) {
    std::vector<std::wstring> properties;
    const AdvancedZombie* defaults = FindDefaultZombieProperties(zombie);
    if (defaults != nullptr && ZombiePropertiesEqual(zombie, *defaults)) return;
    const auto changed = [&zombie, defaults](auto member) {
        return defaults != nullptr ? zombie.*member != defaults->*member : zombie.*member != 0;
    };

    if (changed(&AdvancedZombie::invisible)) {
        properties.emplace_back(
            L"隐形判定:" + NumberText(zombie.invisible));
    }
    if (zombie.charmed == 1) properties.emplace_back(L"魅惑");
    if (zombie.charmed >= 2) properties.emplace_back(L"反向不魅惑");
    if (zombie.reverse == 1) properties.emplace_back(L"反向");
    if (defaults == nullptr) {
    if (zombie.elite == 1) properties.emplace_back(L"精英");
    }
    if (zombie.advancedCharm == 1) properties.emplace_back(L"高级魅惑");
    if (zombie.zombieId == 17 && (defaults == nullptr ||
        NormalizedMinerSmart(zombie.minerSmart) != NormalizedMinerSmart(defaults->minerSmart))) {
    if (zombie.zombieId == 17 && zombie.minerSmart < 10) properties.emplace_back(L"矿工聪明");
    if (zombie.zombieId == 17 && zombie.minerSmart >= 10) properties.emplace_back(L"矿工不聪明");
    }
    if (changed(&AdvancedZombie::bodyHp)) {
        properties.emplace_back(L"本体血量:" + NumberText(zombie.bodyHp));
    }
    if (changed(&AdvancedZombie::accessory1Hp)) {
        properties.emplace_back(
            L"一类饰品血量:" + NumberText(zombie.accessory1Hp));
    }
    if (changed(&AdvancedZombie::accessory2Hp)) {
        properties.emplace_back(
            L"二类饰品血量:" + NumberText(zombie.accessory2Hp));
    }
    if (changed(&AdvancedZombie::propertyTimer)) {
        properties.emplace_back(
            L"属性倒计时:" + NumberText(zombie.propertyTimer));
    }
    if (zombie.zombieId == 16 && (defaults == nullptr ||
        zombie.balloonHp != defaults->balloonHp)) {
        properties.emplace_back(L"气球血量:" + NumberText(zombie.balloonHp));
    }
    if (changed(&AdvancedZombie::butterTimer)) {
        properties.emplace_back(
            L"黄油倒计时:" + NumberText(zombie.butterTimer));
    }
    if (changed(&AdvancedZombie::freezeTimer)) {
        properties.emplace_back(
            L"冻结倒计时:" + NumberText(zombie.freezeTimer));
    }
    if (changed(&AdvancedZombie::moveMode)) {
        properties.emplace_back(L"移动方式:" + NumberText(zombie.moveMode));
    }
    if (zombie.noSpawnEffect != 0) properties.emplace_back(L"不产生出场特效");
    if (zombie.protectedFlag == 1) properties.emplace_back(L"需要保护");
    if (zombie.invincible == 1) properties.emplace_back(L"无敌");
    if (changed(&AdvancedZombie::lostProtectRounds)) {
        properties.emplace_back(
            L"丢失保护轮数:" + NumberText(zombie.lostProtectRounds));
    }
    if (changed(&AdvancedZombie::lostGodRounds)) {
        properties.emplace_back(
            L"丢失无敌轮数:" + NumberText(zombie.lostGodRounds));
    }
    if (properties.empty()) return;
    output << L" (";
    for (std::size_t index = 0; index < properties.size(); ++index) {
        if (index != 0) output << L"/";
        output << properties[index];
    }
    output << L")";
}

// 汇总高级放置植物、僵尸、场地物品和物品的普通文本，按波数分组显示。
std::wstring BuildNormalText(
    const std::vector<AdvancedPlant>& plants,
    const std::vector<AdvancedZombie>& zombies,
    const std::vector<AdvancedFieldObject>& objects,
    const std::vector<AdvancedItem>& items,
    std::uint32_t scene) {
    if (plants.empty() && zombies.empty() && objects.empty() && items.empty()) {
        return {};
    }

    std::map<std::uint8_t, bool> waves;
    for (const auto& plant : plants) waves[plant.wave] = true;
    for (const auto& zombie : zombies) waves[zombie.wave] = true;
    for (const auto& object : objects) waves[object.wave] = true;
    for (const auto& item : items) waves[item.wave] = true;

    std::wostringstream output;
    output << L"\r\n高级放置相关 :\r\n";
    for (const auto& [wave, unused] : waves) {
        output << L"第" << static_cast<std::uint32_t>(wave) << L"波 :\r\n";
        std::vector<const AdvancedPlant*> wavePlants;
        std::vector<const AdvancedZombie*> waveZombies;
        std::vector<const AdvancedFieldObject*> waveObjects;
        std::vector<const AdvancedItem*> waveItems;
        for (const auto& plant : plants) {
            if (plant.wave == wave) wavePlants.push_back(&plant);
        }
        for (const auto& zombie : zombies) {
            if (zombie.wave == wave) waveZombies.push_back(&zombie);
        }
        for (const auto& object : objects) {
            if (object.wave == wave) waveObjects.push_back(&object);
        }
        for (const auto& item : items) {
            if (item.wave == wave) waveItems.push_back(&item);
        }
        // 同一波内先保持植物、僵尸、场地物品、物品优先级，再按行从低到高、列从低到高显示。
        std::sort(
            wavePlants.begin(),
            wavePlants.end(),
            [scene](const AdvancedPlant* left, const AdvancedPlant* right) {
                const auto leftKey = std::make_pair(
                    RowFromCoordinates(scene, left->x, left->y),
                    ColumnFromX(left->x));
                const auto rightKey = std::make_pair(
                    RowFromCoordinates(scene, right->x, right->y),
                    ColumnFromX(right->x));
                return leftKey < rightKey;
            });
        std::sort(
            waveZombies.begin(),
            waveZombies.end(),
            [](const AdvancedZombie* left, const AdvancedZombie* right) {
                const auto leftX =
                    static_cast<std::int32_t>(std::lround(left->x));
                const auto rightX =
                    static_cast<std::int32_t>(std::lround(right->x));
                return std::make_pair(left->row, ColumnFromX(leftX)) <
                       std::make_pair(right->row, ColumnFromX(rightX));
            });
        std::sort(
            waveObjects.begin(),
            waveObjects.end(),
            [](const AdvancedFieldObject* left,
               const AdvancedFieldObject* right) {
                return std::make_pair(left->row, left->column) <
                       std::make_pair(right->row, right->column);
            });
        std::sort(
            waveItems.begin(),
            waveItems.end(),
            [scene](const AdvancedItem* left, const AdvancedItem* right) {
                const auto leftKey = std::make_pair(
                    RowFromCoordinates(scene, left->x, left->y),
                    ColumnFromX(left->x));
                const auto rightKey = std::make_pair(
                    RowFromCoordinates(scene, right->x, right->y),
                    ColumnFromX(right->x));
                return leftKey < rightKey;
            });
        for (const auto* plant : wavePlants) {
            const std::int32_t column = ColumnFromX(plant->x);
            const std::int32_t row =
                RowFromCoordinates(scene, plant->x, plant->y);
            output << row + 1 << L"行" << column + 1
                   << L"列 放置:" << AdvancedPlantName(*plant);
            AppendPlantProperties(output, *plant);
            output << L"\r\n";
        }
        for (const auto* zombie : waveZombies) {
            const auto x = static_cast<std::int32_t>(std::lround(zombie->x));
            const std::int32_t column = ColumnFromX(x);
            output << zombie->row + 1 << L"行" << column + 1
                   << L"列 放置:" << ZombieName(zombie->zombieId);
            AppendZombieProperties(output, *zombie);
            output << L"\r\n";
        }
        for (const auto* object : waveObjects) {
            output << object->row + 1 << L"行" << object->column + 1 << L"列 放置:";
            const bool isForbidden =
                object->objectType == 2 && object->forbiddenMarker == 1437;
            if (isForbidden) {
                output << L"禁区\r\n";
                continue;
            }

            output << FieldObjectName(object->objectType);
            if (object->objectType == 1 && object->craterTimer <= 100) {
                output << L"(可能生成无效)";
            } else if (object->objectType == 2) {
                output << L" 弹坑消失倒计时: " << object->craterTimer;
            } else if (object->objectType == 7) {
                output << L" 罐子类型: " << VaseTypeName(object->vaseType)
                       << L" 罐子内容: " << VaseContentText(*object);
            } else if (object->objectType >= 13 && object->objectType <= 16) {
                output << L" 箭头白名单: " << ArrowWhitelistText(*object);
            }
            output << L"\r\n";
        }
        for (const auto* item : waveItems) {
            const std::int32_t column = ColumnFromX(item->x);
            const std::int32_t row =
                RowFromCoordinates(scene, item->x, item->y);
            output << row + 1 << L"行" << column + 1
                   << L"列 放置:" << ItemName(item->itemType);
            output << L" 运动方式:" << ItemMotionStateName(item->motionState);
            if (IsCardItem(item->itemType)) {
                output << L" 卡片类型: " << CardName(item->cardType);
            }
            output << L"\r\n";
        }
    }
    return output.str();
}

// 生成墓碑的开发者汇编片段。
void AppendGraveCall(
    std::wostringstream& output,
    const AdvancedFieldObject& object) {
    output << L"// 生成墓碑\r\npushad\r\n";
    output << L"push #" << object.row << L"\r\n";
    output << L"push #" << object.column << L"\r\n";
    output << L"call 0082C3CB\r\npopad\r\n";
}

// 生成弹坑的开发者汇编片段，第三个参数为弹坑消失倒计时。
void AppendCraterCall(
    std::wostringstream& output,
    const AdvancedFieldObject& object) {
    output << L"// 生成弹坑\r\npushad\r\n";
    output << L"push #" << object.row << L"\r\n";
    output << L"push #" << object.column << L"\r\n";
    output << L"push #" << object.craterTimer << L"\r\n";
    output << L"call 0082C3A3\r\npopad\r\n";
}

// 生成禁区的开发者汇编片段；禁区由 GridItemType=2 且 forbiddenMarker=1437 特判得到。
void AppendForbiddenCall(
    std::wostringstream& output,
    const AdvancedFieldObject& object) {
    output << L"// 生成禁区\r\npushad\r\n";
    output << L"push #" << object.row << L"\r\n";
    output << L"push #" << object.column << L"\r\n";
    output << L"call 008DA500\r\npopad\r\n";
}

// 生成梯子的开发者汇编片段，调用 Board::AddALadder。
void AppendLadderCall(
    std::wostringstream& output,
    const AdvancedFieldObject& object) {
    output << L"// 生成梯子\r\npushad\r\n";
    output << L"mov eax,[006A9EC0]\r\nmov eax,[eax+768]\r\n";
    output << L"mov edi,#" << object.row << L"\r\n";
    output << L"push #" << object.column << L"\r\n";
    output << L"call 00408F40\r\npopad\r\n";
}

// 生成白/黑传送门的开发者汇编片段，objectType 4/5 直接传给传送门 CALL。
void AppendPortalCall(
    std::wostringstream& output,
    const AdvancedFieldObject& object) {
    output << L"// 生成"
           << (object.objectType == 4 ? L"白色" : L"黑色")
           << L"传送门\r\npushad\r\n";
    output << L"push #" << object.row << L"\r\n";
    output << L"push #" << object.column << L"\r\n";
    output << L"push #" << object.objectType << L"\r\n";
    output << L"call 008F3040\r\npopad\r\n";
}

// 生成罐子的开发者汇编片段，根据内容类型拆分阳光、卡片和僵尸参数。
void AppendVaseCall(
    std::wostringstream& output,
    const AdvancedFieldObject& object) {
    const std::uint32_t sun =
        object.vaseContentType == 3 ? object.vaseSunCount : 0;
    const std::uint32_t card =
        object.vaseContentType == 1 ? object.vaseCardId : 0;
    const std::uint32_t zombie =
        object.vaseContentType == 2
            ? object.vaseZombieOrArrowWhitelist
            : 0;

    output << L"// 生成罐子\r\npushad\r\n";
    output << L"push #" << static_cast<std::uint32_t>(object.vaseContentType)
           << L" //罐子内容类型\r\n";
    output << L"push #" << sun << L" //阳光数量\r\n";
    output << L"push #" << card << L" //卡片ID\r\n";
    output << L"push #" << zombie << L" //僵尸ID\r\n";
    output << L"push #" << object.row << L" //行\r\n";
    output << L"push #" << object.column << L" //列\r\n";
    output << L"push #" << static_cast<std::uint32_t>(object.vaseType)
           << L" //罐子类型\r\n";
    output << L"call 0082C33B\r\npopad\r\n";
}

// 生成钉耙的开发者汇编片段，通过固定全局参数地址传入行列。
void AppendRakeCall(
    std::wostringstream& output,
    const AdvancedFieldObject& object) {
    output << L"// 生成钉耙\r\npushad\r\n";
    output << L"mov dword ptr [007F893A],#" << object.row << L"\r\n";
    output << L"mov dword ptr [007F893E],#" << object.column << L"\r\n";
    output << L"call 007F8900\r\npopad\r\n";
}

// 生成方向箭头的开发者汇编片段，手动初始化 GridItem 结构字段。
void AppendArrowCall(
    std::wostringstream& output,
    const AdvancedFieldObject& object) {
    output << L"// 生成" << FieldObjectName(object.objectType)
           << L"\r\npushad\r\n";
    output << L"mov edx,[006A9EC0]\r\n";
    output << L"mov edx,[edx+768]\r\n";
    output << L"lea esi,[edx+11C]\r\n";
    output << L"call 0041E1C0\r\n";
    output << L"mov esi,eax //eax为新建箭头的指针\r\n";
    output << L"mov dword ptr [esi+08],#" << object.objectType << L"\r\n";
    output << L"mov dword ptr [esi+0C],#3\r\n";
    output << L"mov dword ptr [esi+10],#" << object.column << L"\r\n";
    output << L"mov dword ptr [esi+14],#" << object.row << L"\r\n";
    output << L"mov eax,#" << object.row << L"\r\n";
    output << L"imul eax,eax,2710\r\n";
    output << L"add eax,49BB0\r\n";
    output << L"mov [esi+1C],eax\r\n";
    output << L"mov dword ptr [esi+3C],#"
           << static_cast<std::uint32_t>(object.vaseZombieOrArrowWhitelist)
           << L"\r\npopad\r\n";
}

// 单个场地物品分派入口：按类型选择具体 CALL，无法生成的类型只输出待补充备注。
void AppendFieldObjectCall(
    std::wostringstream& output,
    const AdvancedFieldObject& object) {
    if (object.objectType == 2 && object.forbiddenMarker == 1437) {
        AppendForbiddenCall(output, object);
        return;
    }
    switch (object.objectType) {
        case 1: AppendGraveCall(output, object); break;
        case 2: AppendCraterCall(output, object); break;
        case 3: AppendLadderCall(output, object); break;
        case 4:
        case 5: AppendPortalCall(output, object); break;
        case 7: AppendVaseCall(output, object); break;
        case 11: AppendRakeCall(output, object); break;
        case 13:
        case 14:
        case 15:
        case 16: AppendArrowCall(output, object); break;
        default:
            output << L"// " << FieldObjectName(object.objectType)
                   << L"的高级放置Call待补充\r\n";
            break;
    }
}

// 判断某个高级场地物品当前是否已有可靠生成逻辑。
bool CanGenerateFieldObject(const AdvancedFieldObject& object) {
    if (object.objectType >= 1 && object.objectType <= 5) {
        return true;
    }
    return object.objectType == 7 || object.objectType == 11 ||
           (object.objectType >= 13 && object.objectType <= 16);
}

// 多条记录共用一个分派循环，记录压缩为 0x0C 字节，避免重复生成完整 Call。
// 多个场地物品共用的按波分派器，记录固定为 0x0C 字节以压缩重复 CALL。
void AppendCompactFieldObjectDispatcher(
    std::wostringstream& output,
    const std::vector<AdvancedFieldObject>& objects) {
    const auto hasType = [&objects](std::uint32_t type) {
        return std::any_of(
            objects.begin(),
            objects.end(),
            [type](const AdvancedFieldObject& object) {
                return object.objectType == type;
            });
    };
    const bool hasForbidden = std::any_of(
        objects.begin(),
        objects.end(),
        [](const AdvancedFieldObject& object) {
            return object.objectType == 2 && object.forbiddenMarker == 1437;
        });
    const bool hasCrater = std::any_of(
        objects.begin(),
        objects.end(),
        [](const AdvancedFieldObject& object) {
            return object.objectType == 2 && object.forbiddenMarker != 1437;
        });
    const bool hasArrow =
        hasType(13) || hasType(14) || hasType(15) || hasType(16);

    output << L"mov ebx,eax //当前波数\r\n";
    output << L"mov esi,WaveFieldObjectCallData\r\n";
    output << L"WaveFieldObjectCallLoop:\r\n";
    output << L"cmp esi,WaveFieldObjectCallDataEnd\r\n";
    output << L"jae WaveFieldObjectCallDone\r\n";
    output << L"movzx eax,byte ptr [esi] //记录波数\r\n";
    output << L"cmp eax,ebx\r\n";
    output << L"jne WaveFieldObjectCallNext\r\n";
    output << L"movzx eax,byte ptr [esi+1] //场地物品类型\r\n";
    if (hasType(1)) {
        output << L"cmp eax,01\r\nje WaveFieldObjectGrave\r\n";
    }
    if (hasCrater) {
        output << L"cmp eax,02\r\nje WaveFieldObjectCrater\r\n";
    }
    if (hasForbidden) {
        output << L"cmp eax,12\r\nje WaveFieldObjectForbidden\r\n";
    }
    if (hasType(3)) {
        output << L"cmp eax,03\r\nje WaveFieldObjectLadder\r\n";
    }
    if (hasType(4) || hasType(5)) {
        output << L"cmp eax,04\r\nje WaveFieldObjectPortal\r\n";
        output << L"cmp eax,05\r\nje WaveFieldObjectPortal\r\n";
    }
    if (hasType(7)) {
        output << L"cmp eax,07\r\nje WaveFieldObjectVase\r\n";
    }
    if (hasType(11)) {
        output << L"cmp eax,0B\r\nje WaveFieldObjectRake\r\n";
    }
    if (hasArrow) {
        output << L"cmp eax,0D\r\nje WaveFieldObjectArrow\r\n";
        output << L"cmp eax,0E\r\nje WaveFieldObjectArrow\r\n";
        output << L"cmp eax,0F\r\nje WaveFieldObjectArrow\r\n";
        output << L"cmp eax,10\r\nje WaveFieldObjectArrow\r\n";
    }
    output << L"jmp WaveFieldObjectCallNext\r\n";

    if (hasType(1)) {
        output << L"// 生成墓碑\r\n";
        output << L"WaveFieldObjectGrave:\r\npushad\r\n";
        output << L"movzx eax,byte ptr [esi+3]\r\npush eax //行\r\n";
        output << L"movzx eax,byte ptr [esi+2]\r\npush eax //列\r\n";
        output << L"call 0082C3CB\r\npopad\r\n";
        output << L"jmp WaveFieldObjectCallNext\r\n";
    }
    if (hasForbidden) {
        output << L"// 生成禁区\r\n";
        output << L"WaveFieldObjectForbidden:\r\npushad\r\n";
        output << L"movzx eax,byte ptr [esi+3]\r\npush eax //行\r\n";
        output << L"movzx eax,byte ptr [esi+2]\r\npush eax //列\r\n";
        output << L"call 008DA500\r\npopad\r\n";
        output << L"jmp WaveFieldObjectCallNext\r\n";
    }
    if (hasCrater) {
        output << L"// 生成弹坑\r\n";
        output << L"WaveFieldObjectCrater:\r\npushad\r\n";
        output << L"movzx eax,byte ptr [esi+3]\r\npush eax //行\r\n";
        output << L"movzx eax,byte ptr [esi+2]\r\npush eax //列\r\n";
        output << L"push dword ptr [esi+08] //消失倒计时\r\n";
        output << L"call 0082C3A3\r\npopad\r\n";
        output << L"jmp WaveFieldObjectCallNext\r\n";
    }
    if (hasType(3)) {
        output << L"// 生成梯子\r\n";
        output << L"WaveFieldObjectLadder:\r\npushad\r\n";
        output << L"mov eax,[006A9EC0]\r\nmov eax,[eax+768]\r\n";
        output << L"movzx edi,byte ptr [esi+3] //行\r\n";
        output << L"movzx ecx,byte ptr [esi+2]\r\npush ecx //列\r\n";
        output << L"call 00408F40\r\npopad\r\n";
        output << L"jmp WaveFieldObjectCallNext\r\n";
    }
    if (hasType(4) || hasType(5)) {
        output << L"// 生成白色或黑色传送门\r\n";
        output << L"WaveFieldObjectPortal:\r\npushad\r\n";
        output << L"movzx eax,byte ptr [esi+3]\r\npush eax //行\r\n";
        output << L"movzx eax,byte ptr [esi+2]\r\npush eax //列\r\n";
        output << L"movzx eax,byte ptr [esi+1]\r\npush eax //4白5黑\r\n";
        output << L"call 008F3040\r\npopad\r\n";
        output << L"jmp WaveFieldObjectCallNext\r\n";
    }
    if (hasType(7)) {
        output << L"// 生成罐子\r\n";
        output << L"WaveFieldObjectVase:\r\npushad\r\n";
        output << L"xor ebx,ebx //阳光数量\r\n";
        output << L"xor ecx,ecx //卡片ID\r\n";
        output << L"xor edx,edx //僵尸ID\r\n";
        output << L"movzx edi,byte ptr [esi+5] //罐子内容类型\r\n";
        output << L"cmp edi,01\r\nje WaveFieldObjectVaseCard\r\n";
        output << L"cmp edi,02\r\nje WaveFieldObjectVaseZombie\r\n";
        output << L"cmp edi,03\r\nje WaveFieldObjectVaseSun\r\n";
        output << L"jmp WaveFieldObjectVaseArguments\r\n";
        output << L"WaveFieldObjectVaseCard:\r\n";
        output << L"mov ecx,[esi+08]\r\n";
        output << L"jmp WaveFieldObjectVaseArguments\r\n";
        output << L"WaveFieldObjectVaseZombie:\r\n";
        output << L"movzx edx,byte ptr [esi+6]\r\n";
        output << L"jmp WaveFieldObjectVaseArguments\r\n";
        output << L"WaveFieldObjectVaseSun:\r\n";
        output << L"movzx ebx,byte ptr [esi+7]\r\n";
        output << L"WaveFieldObjectVaseArguments:\r\n";
        output << L"push edi //罐子内容类型\r\n";
        output << L"push ebx //阳光数量\r\n";
        output << L"push ecx //卡片ID\r\n";
        output << L"push edx //僵尸ID\r\n";
        output << L"movzx eax,byte ptr [esi+3]\r\npush eax //行\r\n";
        output << L"movzx eax,byte ptr [esi+2]\r\npush eax //列\r\n";
        output << L"movzx eax,byte ptr [esi+4]\r\npush eax //罐子类型\r\n";
        output << L"call 0082C33B\r\npopad\r\n";
        output << L"jmp WaveFieldObjectCallNext\r\n";
    }
    if (hasType(11)) {
        output << L"// 生成钉耙\r\n";
        output << L"WaveFieldObjectRake:\r\npushad\r\n";
        output << L"movzx eax,byte ptr [esi+3]\r\n";
        output << L"mov [007F893A],eax //行\r\n";
        output << L"movzx eax,byte ptr [esi+2]\r\n";
        output << L"mov [007F893E],eax //列\r\n";
        output << L"call 007F8900\r\npopad\r\n";
        output << L"jmp WaveFieldObjectCallNext\r\n";
    }
    if (hasArrow) {
        output << L"// 生成上下左右箭头\r\n";
        output << L"WaveFieldObjectArrow:\r\npushad\r\n";
        output << L"mov [WaveFieldObjectCurrentRecord],esi\r\n";
        output << L"mov edx,[006A9EC0]\r\nmov edx,[edx+768]\r\n";
        output << L"lea esi,[edx+11C]\r\ncall 0041E1C0\r\n";
        output << L"mov esi,eax //eax为新建箭头的指针\r\n";
        output << L"mov edi,[WaveFieldObjectCurrentRecord]\r\n";
        output << L"movzx eax,byte ptr [edi+1]\r\nmov [esi+08],eax\r\n";
        output << L"mov dword ptr [esi+0C],#3\r\n";
        output << L"movzx eax,byte ptr [edi+2]\r\nmov [esi+10],eax\r\n";
        output << L"movzx eax,byte ptr [edi+3]\r\nmov [esi+14],eax\r\n";
        output << L"imul eax,eax,2710\r\nadd eax,49BB0\r\n";
        output << L"mov [esi+1C],eax\r\n";
        output << L"movzx eax,byte ptr [edi+6]\r\nmov [esi+3C],eax\r\n";
        output << L"popad\r\njmp WaveFieldObjectCallNext\r\n";
    }

    output << L"WaveFieldObjectCallNext:\r\n";
    output << L"add esi,0C\r\n";
    output << L"jmp WaveFieldObjectCallLoop\r\n";
    output << L"WaveFieldObjectCallDone:\r\n";
}

// 输出场地物品紧凑数据表；禁区用内部类型 0x12 与普通弹坑区分。
void AppendCompactFieldObjectData(
    std::wostringstream& output,
    const std::vector<AdvancedFieldObject>& objects) {
    output << L"WaveFieldObjectCallData:\r\n";
    for (const auto& object : objects) {
        const bool isForbidden =
            object.objectType == 2 && object.forbiddenMarker == 1437;
        const std::uint32_t generatedType =
            isForbidden ? 0x12 : object.objectType;
        const std::uint32_t generatedValue =
            object.objectType == 2 && !isForbidden
                ? object.craterTimer
                : (object.objectType == 7 ? object.vaseCardId : 0);
        const std::wstring generatedName =
            isForbidden ? L"禁区" : FieldObjectName(object.objectType);
        output << L"db #" << static_cast<std::uint32_t>(object.wave)
               << L",#" << generatedType
               << L",#" << object.column
               << L",#" << object.row
               << L",#" << static_cast<std::uint32_t>(object.vaseType)
               << L",#" << static_cast<std::uint32_t>(object.vaseContentType)
               << L",#"
               << static_cast<std::uint32_t>(
                      object.vaseZombieOrArrowWhitelist)
               << L",#" << static_cast<std::uint32_t>(object.vaseSunCount)
               << L"\r\n";
        output << L"dd #" << generatedValue
               << L" // 第" << static_cast<std::uint32_t>(object.wave)
               << L"波 " << generatedName
               << L"，" << object.row + 1 << L"行"
               << object.column + 1 << L"列\r\n";
    }
    output << L"WaveFieldObjectCallDataEnd:\r\n";
    const bool hasArrow = std::any_of(
        objects.begin(),
        objects.end(),
        [](const AdvancedFieldObject& object) {
            return object.objectType >= 13 && object.objectType <= 16;
        });
    if (hasArrow) {
        output << L"WaveFieldObjectCurrentRecord:\r\ndd 00000000\r\n";
    }
}

// 生成高级场地物品开发者汇编；单条直接生成，多条使用紧凑分派循环。
std::wstring BuildFieldDeveloperText(
    const std::vector<AdvancedFieldObject>& objects) {
    std::vector<AdvancedFieldObject> generatedObjects;
    std::copy_if(
        objects.begin(),
        objects.end(),
        std::back_inserter(generatedObjects),
        CanGenerateFieldObject);
    if (generatedObjects.empty()) {
        return {};
    }

    std::wostringstream output;
    output << L"\r\n// 高级放置场地物品按波生成\r\n";
    output << L"AdvancedFieldObjectWaveCall:\r\n";
    output << L"pushad\r\n";
    output << L"mov eax,[006A9EC0]\r\n";
    output << L"mov eax,[eax+768]\r\n";
    output << L"mov eax,[eax+557C]\r\n";
    if (generatedObjects.size() == 1) {
        output << L"cmp eax,#"
               << static_cast<std::uint32_t>(generatedObjects.front().wave)
               << L"\r\n";
        output << L"jne WaveFieldObjectCallDone\r\n";
        AppendFieldObjectCall(output, generatedObjects.front());
        output << L"WaveFieldObjectCallDone:\r\n";
    } else {
        AppendCompactFieldObjectDispatcher(output, generatedObjects);
    }
    output << L"popad\r\n";
    output << L"ret\r\n";
    if (generatedObjects.size() > 1) {
        AppendCompactFieldObjectData(output, generatedObjects);
    }
    return output.str();
}

// 生成单条高级放置植物。严格保留内部植物 CALL 的参数顺序和保护方式。
// 生成单条高级植物开发者汇编；默认属性和默认坐标均不写入，节省代码空间。
void AppendAdvancedPlantCall(
    std::wostringstream& output,
    const AdvancedPlant& plant,
    std::uint32_t scene) {
    const std::int32_t column = ColumnFromX(plant.x);
    const std::int32_t row = RowFromCoordinates(scene, plant.x, plant.y);
    const AdvancedPlant normalized = NormalizePlantPropertiesForDefault(plant);
    const AdvancedPlant* defaults = FindDefaultPlantProperties(plant);
    const auto changed = [&plant, defaults](auto member) {
        return PlantFieldChanged(plant, defaults, member);
    };
    output << L"pushad\r\n";
    output << L"push #-1 //是否为模仿者[该段默认]\r\n";
    output << L"push #" << AdvancedPlantCallId(plant) << L" //植物类型\r\n";
    output << L"mov eax,#" << row << L" //行\r\n";
    output << L"push #" << column << L" //列\r\n";
    output << L"mov ecx,[006A9EC0] //请勿修改该段\r\n";
    output << L"mov ecx,[ecx+768] //请勿修改该段\r\n";
    output << L"push ecx //请勿修改该段\r\n";
    output << L"call 0040D120\r\n";
    if (!PlantCoordinateMatchesCallDefault(plant, scene)) {
        output << L"mov dword ptr [eax+08],#" << plant.x << L" //X坐标\r\n";
        output << L"mov dword ptr [eax+0C],#" << plant.y << L" //Y坐标\r\n";
    }
    if (defaults == nullptr
            ? IsInvisibleModified(normalized.invisible)
            : changed(&AdvancedPlant::invisible)) {
        output << L"mov byte ptr [eax+18],#"
               << static_cast<std::uint32_t>(normalized.invisible)
               << L" //隐形判定\r\n";
    }
    if (changed(&AdvancedPlant::invincible)) {
        output << L"mov byte ptr [eax+154],#"
               << static_cast<std::uint32_t>(normalized.invincible)
               << L" //无敌判定\r\n";
    }
    if (changed(&AdvancedPlant::reverse)) {
        output << L"mov byte ptr [eax+150],#"
               << static_cast<std::uint32_t>(normalized.reverse)
               << L" //反向判定\r\n";
    }
    if (changed(&AdvancedPlant::flattened)) {
        output << L"mov byte ptr [eax+142],#"
               << static_cast<std::uint32_t>(normalized.flattened)
               << L" //压扁判定\r\n";
    }
    if (changed(&AdvancedPlant::wsad)) {
        output << L"mov byte ptr [eax+155],#"
               << static_cast<std::uint32_t>(normalized.wsad)
               << L" //WSAD判定\r\n";
    }
    if (changed(&AdvancedPlant::protectedFlag)) {
        output << L"mov byte ptr [eax+153],#"
               << static_cast<std::uint32_t>(normalized.protectedFlag)
               << L" //保护判定\r\n";
    }
    if (changed(&AdvancedPlant::bodyHp)) {
        output << L"mov dword ptr [eax+40],#" << normalized.bodyHp
               << L" //本体血量\r\n";
    }
    if (changed(&AdvancedPlant::propertyTimer)) {
        output << L"mov dword ptr [eax+5C],#" << normalized.propertyTimer
               << L" //属性倒计时\r\n";
    }
    if (normalized.hiddenFlag3 != 0) {
        output << L"mov byte ptr [eax+160],#"
               << static_cast<std::uint32_t>(normalized.hiddenFlag3)
               << L" //隐藏判定3\r\n";
    }
    if (normalized.hiddenFlag1 != 0) {
        output << L"mov dword ptr [eax+D8],#" << normalized.hiddenFlag1
               << L" //隐藏判定1\r\n";
    }
    output << L"popad\r\n";
}

// 生成单条高级放置僵尸；CALL 后从 00700078 获取刚生成僵尸的指针。
// 生成单条高级僵尸开发者汇编；CALL 后从 00700078 获取刚生成僵尸指针并写回属性。
void AppendAdvancedZombieCall(
    std::wostringstream& output,
    const AdvancedZombie& zombie) {
    const std::int32_t x = static_cast<std::int32_t>(std::lround(zombie.x));
    const std::int32_t column = ColumnFromX(x);
    output << L"pushad\r\n";
    output << L"mov ecx,[006A9EC0]\r\n";
    output << L"mov ecx,[ecx+768]\r\n";
    output << L"mov ecx,[ecx+160]\r\n";
    output << L"mov eax,#" << zombie.row << L" //行\r\n";
    output << L"push #" << column << L" //列\r\n";
    output << L"push #" << zombie.zombieId << L" //僵尸类型\r\n";
    output << L"call 0042A0F0\r\n";
    const AdvancedZombie* defaults = FindDefaultZombieProperties(zombie);
    const bool useDefaultCallOnly =
        defaults != nullptr && ZombiePropertiesEqual(zombie, *defaults);
    if (useDefaultCallOnly) {
        output << L"popad\r\n";
        return;
    }
    output << L"mov eax,[00700078] //刚生成僵尸的指针\r\n";
    const auto changed = [&zombie, defaults](auto member) {
        return defaults != nullptr ? zombie.*member != defaults->*member : zombie.*member != 0;
    };
    output << L"mov dword ptr [eax+2C]," << HexAddress(FloatBits(zombie.x))
           << L" //X坐标(FLOAT)\r\n";
    if (changed(&AdvancedZombie::invisible)) {
        output << L"mov byte ptr [eax+18],#"
               << static_cast<std::uint32_t>(zombie.invisible)
               << L" //隐形判定\r\n";
    }
    if (changed(&AdvancedZombie::charmed)) {
        output << L"mov byte ptr [eax+B8],#"
               << static_cast<std::uint32_t>(zombie.charmed)
               << L" //魅惑判定\r\n";
    }
    output << L"mov byte ptr [eax+160],#"
           << static_cast<std::uint32_t>(zombie.reverse)
           << L" //反向判定\r\n";
    if (defaults == nullptr && zombie.elite != 0) {
        output << L"mov byte ptr [eax+128],#"
               << static_cast<std::uint32_t>(zombie.elite)
               << L" //精英判定\r\n";
    }
    if (changed(&AdvancedZombie::advancedCharm)) {
        output << L"mov byte ptr [eax+161],#"
               << static_cast<std::uint32_t>(zombie.advancedCharm)
               << L" //高级魅惑判定\r\n";
    }
    if (zombie.zombieId == 17 && (defaults == nullptr ||
        NormalizedMinerSmart(zombie.minerSmart) != NormalizedMinerSmart(defaults->minerSmart))) {
        output << L"mov byte ptr [eax+174],#"
               << static_cast<std::uint32_t>(NormalizedMinerSmart(zombie.minerSmart))
               << L" //矿工聪明判定\r\n";
    }
    const std::pair<std::uint32_t, std::uint32_t> dwords[] = {
        {0xC8, zombie.bodyHp}, {0xD0, zombie.accessory1Hp},
        {0xDC, zombie.accessory2Hp}, {0x68, zombie.propertyTimer},
        {0xB0, zombie.butterTimer},
        {0xB4, zombie.freezeTimer},
    };
    for (const auto& [offset, value] : dwords) {
    const auto defaultDword = [defaults](std::uint32_t offset) {
        if (defaults == nullptr) return std::uint32_t{0};
        switch (offset) {
            case 0xC8: return defaults->bodyHp;
            case 0xD0: return defaults->accessory1Hp;
            case 0xDC: return defaults->accessory2Hp;
            case 0x68: return defaults->propertyTimer;
            case 0xB0: return defaults->butterTimer;
            case 0xB4: return defaults->freezeTimer;
            default: return std::uint32_t{0};
        }
    };
        if (value != defaultDword(offset)) {
            output << L"mov dword ptr [eax+" << std::uppercase << std::hex
                   << offset << std::dec << L"],#" << value
                   << L" //高级放置属性\r\n";
        }
    }
    if (zombie.zombieId == 16 && (defaults == nullptr ||
        zombie.balloonHp != defaults->balloonHp)) {
        output << L"mov dword ptr [eax+E4],#" << zombie.balloonHp
               << L" //气球血量\r\n";
    }
    if (changed(&AdvancedZombie::moveMode)) {
        output << L"mov byte ptr [eax+189],#"
               << static_cast<std::uint32_t>(zombie.moveMode)
               << L" //移动方式\r\n";
    }
    if (changed(&AdvancedZombie::noSpawnEffect)) {
        output << L"mov byte ptr [eax+18A],#"
               << static_cast<std::uint32_t>(zombie.noSpawnEffect)
               << L" //是否产生特效\r\n";
    }
    if (changed(&AdvancedZombie::protectedFlag)) {
        output << L"mov byte ptr [eax+18B],#"
               << static_cast<std::uint32_t>(zombie.protectedFlag)
               << L" //保护判定\r\n";
    }
    if (changed(&AdvancedZombie::invincible)) {
        output << L"mov byte ptr [eax+18C],#"
               << static_cast<std::uint32_t>(zombie.invincible)
               << L" //无敌判定\r\n";
    }
    if (changed(&AdvancedZombie::lostProtectRounds)) {
        output << L"mov byte ptr [eax+191],#"
               << static_cast<std::uint32_t>(zombie.lostProtectRounds)
               << L" //丢失保护轮数\r\n";
    }
    if (changed(&AdvancedZombie::lostGodRounds)) {
        output << L"mov byte ptr [eax+192],#"
               << static_cast<std::uint32_t>(zombie.lostGodRounds)
               << L" //丢失无敌轮数\r\n";
    }
    output << L"popad\r\n";
}

// 多条植物共用一次内部植物 CALL。
// 记录采用“核心字段 + 可变修改表”：
// - 核心字段仅保留波数、类型、行列、修改数量。
// - 反向、X/Y 和其它属性仅在不同于默认属性或默认坐标时加入修改表。
// - 修改表用目标偏移 + 值保存，运行时通过 [eax+ebx] 写入刚生成的植物指针。
void AppendCompactPlantDispatcher(
    std::wostringstream& output,
    const std::vector<AdvancedPlant>& plants,
    std::uint32_t scene) {
    output << L"pushad\r\n";
    output << L"mov ebx,[006A9EC0]\r\nmov ebx,[ebx+768]\r\n";
    output << L"mov ebx,[ebx+557C] //当前波\r\n";
    output << L"mov esi,AdvancedPlantCallData\r\n";
    output << L"AdvancedPlantCallLoop:\r\n";
    output << L"cmp esi,AdvancedPlantCallDataEnd\r\n";
    output << L"jae AdvancedPlantCallDone\r\n";
    output << L"movzx eax,byte ptr [esi] //记录波数\r\ncmp eax,ebx\r\n";
    output << L"jne AdvancedPlantCallNext\r\n";
    output << L"// 生成一株高级放置植物\r\npushad\r\n";
    output << L"mov edi,esi //保存当前记录指针\r\n";
    output << L"// 植物记录格式：wave,id,row,column,byteCount,dwordCount,mods...\r\n";
    output << L"push #-1 //是否为模仿者[该段默认]\r\n";
    output << L"movzx eax,byte ptr [edi+1]\r\npush eax //植物类型\r\n";
    output << L"movzx eax,byte ptr [edi+2] //行\r\n";
    output << L"movzx ecx,byte ptr [edi+3]\r\npush ecx //列\r\n";
    output << L"mov ecx,[006A9EC0] //请勿修改该段\r\n";
    output << L"mov ecx,[ecx+768] //请勿修改该段\r\n";
    output << L"push ecx //请勿修改该段\r\n";
    output << L"call 0040D120\r\n";
    output << L"lea ecx,[edi+06] //byte修改表起点，单项=WORD偏移+BYTE值\r\n";
    output << L"movzx ebp,byte ptr [edi+04] //byte修改数量\r\n";
    output << L"AdvancedPlantByteModifyLoop:\r\n";
    output << L"test ebp,ebp\r\nje AdvancedPlantDwordModifyBegin\r\n";
    output << L"movzx ebx,word ptr [ecx] //目标偏移\r\n";
    output << L"mov dl,[ecx+2] //目标值\r\n";
    output << L"mov [eax+ebx],dl\r\n";
    output << L"add ecx,03\r\n";
    output << L"dec ebp\r\n";
    output << L"jmp AdvancedPlantByteModifyLoop\r\n";
    output << L"AdvancedPlantDwordModifyBegin:\r\n";
    output << L"// dword修改表紧跟在byte修改表后，单项=WORD偏移+DWORD值\r\n";
    output << L"movzx ebp,byte ptr [edi+05] //dword修改数量\r\n";
    output << L"AdvancedPlantDwordModifyLoop:\r\n";
    output << L"test ebp,ebp\r\nje AdvancedPlantRecordDone\r\n";
    output << L"movzx ebx,word ptr [ecx] //目标偏移\r\n";
    output << L"mov edx,[ecx+2] //目标值\r\n";
    output << L"mov [eax+ebx],edx\r\n";
    output << L"add ecx,06\r\n";
    output << L"dec ebp\r\n";
    output << L"jmp AdvancedPlantDwordModifyLoop\r\n";
    output << L"AdvancedPlantRecordDone:\r\npopad\r\n";
    output << L"AdvancedPlantCallNext:\r\n";
    output << L"movzx eax,byte ptr [esi+04]\r\n";
    output << L"lea eax,[eax+eax*2] //byte修改表长度=count*3\r\n";
    output << L"movzx ecx,byte ptr [esi+05]\r\n";
    output << L"lea ecx,[ecx+ecx*2]\r\n";
    output << L"lea ecx,[ecx+ecx] //dword修改表长度=count*6\r\n";
    output << L"add esi,06\r\nadd esi,eax\r\nadd esi,ecx\r\n";
    output << L"jmp AdvancedPlantCallLoop\r\n";
    output << L"AdvancedPlantCallDone:\r\npopad\r\nret\r\n";

    output << L"AdvancedPlantCallData:\r\n";
    for (const auto& plant : plants) {
        const std::int32_t column = ColumnFromX(plant.x);
        const std::int32_t row =
            RowFromCoordinates(scene, plant.x, plant.y);
        // 除类型和行列外，植物默认属性和默认坐标均不写入修改表。
        std::vector<std::uint8_t> byteModifiers;
        std::vector<std::uint8_t> dwordModifiers;
        const AdvancedPlant normalized =
            NormalizePlantPropertiesForDefault(plant);
        const AdvancedPlant* defaults = FindDefaultPlantProperties(plant);
        const auto changed = [&plant, defaults](auto member) {
            return PlantFieldChanged(plant, defaults, member);
        };
        if (defaults == nullptr
                ? IsInvisibleModified(normalized.invisible)
                : changed(&AdvancedPlant::invisible)) {
            AppendByteModifier(byteModifiers, 0x18, normalized.invisible);
        }
        if (changed(&AdvancedPlant::invincible)) {
            AppendByteModifier(byteModifiers, 0x154, normalized.invincible);
        }
        if (changed(&AdvancedPlant::reverse)) {
            AppendByteModifier(byteModifiers, 0x150, normalized.reverse);
        }
        if (changed(&AdvancedPlant::flattened)) {
            AppendByteModifier(byteModifiers, 0x142, normalized.flattened);
        }
        if (changed(&AdvancedPlant::wsad)) {
            AppendByteModifier(byteModifiers, 0x155, normalized.wsad);
        }
        if (changed(&AdvancedPlant::protectedFlag)) {
            AppendByteModifier(byteModifiers, 0x153, normalized.protectedFlag);
        }
        if (normalized.hiddenFlag3 != 0) {
            AppendByteModifier(byteModifiers, 0x160, normalized.hiddenFlag3);
        }
        if (!PlantCoordinateMatchesCallDefault(plant, scene)) {
            AppendDwordModifier(
                dwordModifiers, 0x08, static_cast<std::uint32_t>(plant.x));
            AppendDwordModifier(
                dwordModifiers, 0x0C, static_cast<std::uint32_t>(plant.y));
        }
        if (changed(&AdvancedPlant::bodyHp)) {
            AppendDwordModifier(dwordModifiers, 0x40, normalized.bodyHp);
        }
        if (changed(&AdvancedPlant::propertyTimer)) {
            AppendDwordModifier(
                dwordModifiers, 0x5C, normalized.propertyTimer);
        }
        if (normalized.hiddenFlag1 != 0) {
            AppendDwordModifier(dwordModifiers, 0xD8, normalized.hiddenFlag1);
        }
        std::vector<std::uint8_t> record = {
            plant.wave,
            static_cast<std::uint8_t>(AdvancedPlantCallId(plant)),
            static_cast<std::uint8_t>(row),
            static_cast<std::uint8_t>(column),
            static_cast<std::uint8_t>(byteModifiers.size() / 3),
            static_cast<std::uint8_t>(dwordModifiers.size() / 6),
        };
        record.insert(record.end(), byteModifiers.begin(), byteModifiers.end());
        record.insert(
            record.end(), dwordModifiers.begin(), dwordModifiers.end());
        AppendByteRecord(
            output,
            record,
            L"第" + NumberText(plant.wave) + L"波 " +
                AdvancedPlantName(plant));
    }
    output << L"AdvancedPlantCallDataEnd:\r\n";
}

// 多条僵尸共用一次僵尸 CALL。
// 与植物相同，类型、行列、X、反向作为核心字段，其余非 0 属性进入可变修改表。
void AppendCompactZombieDispatcher(
    std::wostringstream& output,
    const std::vector<AdvancedZombie>& zombies) {
    output << L"pushad\r\n";
    output << L"mov ebx,[006A9EC0]\r\nmov ebx,[ebx+768]\r\n";
    output << L"mov ebx,[ebx+557C] //当前波\r\n";
    output << L"mov esi,AdvancedZombieCallData\r\n";
    output << L"AdvancedZombieCallLoop:\r\n";
    output << L"cmp esi,AdvancedZombieCallDataEnd\r\n";
    output << L"jae AdvancedZombieCallDone\r\n";
    output << L"movzx eax,byte ptr [esi]\r\ncmp eax,ebx\r\n";
    output << L"jne AdvancedZombieCallNext\r\n";
    output << L"// 生成一只高级放置僵尸\r\npushad\r\n";
    output << L"mov edi,esi //保存当前记录指针\r\n";
    output << L"// 僵尸记录格式：wave,id,row,column,reverse,byteCount,dwordCount,floatX,mods...\r\n";
    output << L"mov ecx,[006A9EC0]\r\nmov ecx,[ecx+768]\r\n";
    output << L"mov ecx,[ecx+160]\r\n";
    output << L"movzx eax,byte ptr [edi+2] //行\r\n";
    output << L"movzx edx,byte ptr [edi+3]\r\npush edx //列\r\n";
    output << L"movzx edx,byte ptr [edi+1]\r\npush edx //僵尸类型\r\n";
    output << L"call 0042A0F0\r\n";
    output << L"test byte ptr [edi+04],80 //默认属性只调用生成Call\r\n";
    output << L"jne short AdvancedZombieRecordDone\r\n";
    output << L"mov eax,[00700078] //刚生成僵尸的指针\r\n";
    output << L"mov edx,[edi+07]\r\nmov [eax+2C],edx //X坐标(FLOAT)\r\n";
    output << L"mov dl,[edi+04]\r\nmov [eax+160],dl //反向判定\r\n";
    output << L"lea ecx,[edi+0B] //byte修改表起点，单项=WORD偏移+BYTE值\r\n";
    output << L"movzx ebp,byte ptr [edi+05] //byte修改数量\r\n";
    output << L"AdvancedZombieByteModifyLoop:\r\n";
    output << L"test ebp,ebp\r\nje AdvancedZombieDwordModifyBegin\r\n";
    output << L"movzx ebx,word ptr [ecx] //目标偏移\r\n";
    output << L"mov dl,[ecx+2] //目标值\r\n";
    output << L"mov [eax+ebx],dl\r\n";
    output << L"add ecx,03\r\n";
    output << L"dec ebp\r\n";
    output << L"jmp AdvancedZombieByteModifyLoop\r\n";
    output << L"AdvancedZombieDwordModifyBegin:\r\n";
    output << L"// dword修改表紧跟在byte修改表后，单项=WORD偏移+DWORD值\r\n";
    output << L"movzx ebp,byte ptr [edi+06] //dword修改数量\r\n";
    output << L"AdvancedZombieDwordModifyLoop:\r\n";
    output << L"test ebp,ebp\r\nje AdvancedZombieRecordDone\r\n";
    output << L"movzx ebx,word ptr [ecx] //目标偏移\r\n";
    output << L"mov edx,[ecx+2] //目标值\r\n";
    output << L"mov [eax+ebx],edx\r\n";
    output << L"add ecx,06\r\n";
    output << L"dec ebp\r\n";
    output << L"jmp AdvancedZombieDwordModifyLoop\r\n";
    output << L"AdvancedZombieRecordDone:\r\n";
    output << L"popad\r\n";
    output << L"AdvancedZombieCallNext:\r\n";
    output << L"movzx eax,byte ptr [esi+05]\r\n";
    output << L"lea eax,[eax+eax*2] //byte修改表长度=count*3\r\n";
    output << L"movzx ecx,byte ptr [esi+06]\r\n";
    output << L"lea ecx,[ecx+ecx*2]\r\n";
    output << L"lea ecx,[ecx+ecx] //dword修改表长度=count*6\r\n";
    output << L"add esi,0B\r\nadd esi,eax\r\nadd esi,ecx\r\n";
    output << L"jmp AdvancedZombieCallLoop\r\n";
    output << L"AdvancedZombieCallDone:\r\npopad\r\nret\r\n";

    output << L"AdvancedZombieCallData:\r\n";
    for (const auto& zombie : zombies) {
        const auto x = static_cast<std::int32_t>(std::lround(zombie.x));
        const std::int32_t column = ColumnFromX(x);
        // 除类型、行列、X和反向外，僵尸默认属性不写入修改表。
        std::vector<std::uint8_t> byteModifiers;
        std::vector<std::uint8_t> dwordModifiers;
        const AdvancedZombie* defaults = FindDefaultZombieProperties(zombie);
        const bool useDefaultCallOnly =
            defaults != nullptr && ZombiePropertiesEqual(zombie, *defaults);
        const auto changed = [&zombie, defaults](auto member) {
            return defaults != nullptr ? zombie.*member != defaults->*member : zombie.*member != 0;
        };
        if (!useDefaultCallOnly) {
        if (changed(&AdvancedZombie::invisible)) {
            AppendByteModifier(byteModifiers, 0x18, zombie.invisible);
        }
        if (changed(&AdvancedZombie::charmed)) {
            AppendByteModifier(byteModifiers, 0xB8, zombie.charmed);
        }
        if (defaults == nullptr && zombie.elite != 0) {
            AppendByteModifier(byteModifiers, 0x128, zombie.elite);
        }
        if (changed(&AdvancedZombie::advancedCharm)) {
            AppendByteModifier(byteModifiers, 0x161, zombie.advancedCharm);
        }
        if (zombie.zombieId == 17 && (defaults == nullptr ||
            NormalizedMinerSmart(zombie.minerSmart) != NormalizedMinerSmart(defaults->minerSmart))) {
            AppendByteModifier(byteModifiers, 0x174, NormalizedMinerSmart(zombie.minerSmart));
        }
        if (changed(&AdvancedZombie::moveMode)) {
            AppendByteModifier(byteModifiers, 0x189, zombie.moveMode);
        }
        if (changed(&AdvancedZombie::noSpawnEffect)) {
            AppendByteModifier(byteModifiers, 0x18A, zombie.noSpawnEffect);
        }
        if (changed(&AdvancedZombie::protectedFlag)) {
            AppendByteModifier(byteModifiers, 0x18B, zombie.protectedFlag);
        }
        if (changed(&AdvancedZombie::invincible)) {
            AppendByteModifier(byteModifiers, 0x18C, zombie.invincible);
        }
        if (changed(&AdvancedZombie::lostProtectRounds)) {
            AppendByteModifier(byteModifiers, 0x191, zombie.lostProtectRounds);
        }
        if (changed(&AdvancedZombie::lostGodRounds)) {
            AppendByteModifier(byteModifiers, 0x192, zombie.lostGodRounds);
        }
        if (changed(&AdvancedZombie::bodyHp)) {
            AppendDwordModifier(dwordModifiers, 0xC8, zombie.bodyHp);
        }
        if (changed(&AdvancedZombie::accessory1Hp)) {
            AppendDwordModifier(dwordModifiers, 0xD0, zombie.accessory1Hp);
        }
        if (changed(&AdvancedZombie::accessory2Hp)) {
            AppendDwordModifier(dwordModifiers, 0xDC, zombie.accessory2Hp);
        }
        if (changed(&AdvancedZombie::propertyTimer)) {
            AppendDwordModifier(dwordModifiers, 0x68, zombie.propertyTimer);
        }
        if (zombie.zombieId == 16 && (defaults == nullptr ||
            zombie.balloonHp != defaults->balloonHp)) {
            AppendDwordModifier(dwordModifiers, 0xE4, zombie.balloonHp);
        }
        if (changed(&AdvancedZombie::butterTimer)) {
            AppendDwordModifier(dwordModifiers, 0xB0, zombie.butterTimer);
        }
        if (changed(&AdvancedZombie::freezeTimer)) {
            AppendDwordModifier(dwordModifiers, 0xB4, zombie.freezeTimer);
        }
        }
        std::vector<std::uint8_t> record = {
            zombie.wave,
            static_cast<std::uint8_t>(zombie.zombieId),
            static_cast<std::uint8_t>(zombie.row),
            static_cast<std::uint8_t>(column),
            static_cast<std::uint8_t>(
                zombie.reverse |
                (useDefaultCallOnly ? 0x80 : 0x00)),
            static_cast<std::uint8_t>(byteModifiers.size() / 3),
            static_cast<std::uint8_t>(dwordModifiers.size() / 6),
        };
        AppendDwordBytes(record, FloatBits(zombie.x));
        record.insert(record.end(), byteModifiers.begin(), byteModifiers.end());
        record.insert(
            record.end(), dwordModifiers.begin(), dwordModifiers.end());
        AppendByteRecord(
            output,
            record,
            L"第" + NumberText(zombie.wave) + L"波 " +
                ZombieName(zombie.zombieId));
    }
    output << L"AdvancedZombieCallDataEnd:\r\n";
}

// 生成高级植物按波调用入口；多条植物使用可变修改表压缩。
std::wstring BuildPlantDeveloperText(
    const std::vector<AdvancedPlant>& plants,
    std::uint32_t scene) {
    if (plants.empty()) return {};
    if (plants.size() > 1) {
        std::wostringstream output;
        output << L"\r\nAdvancedPlantWaveCall:\r\n";
        AppendCompactPlantDispatcher(output, plants, scene);
        return output.str();
    }
    std::map<std::uint8_t, std::vector<const AdvancedPlant*>> byWave;
    for (const auto& plant : plants) byWave[plant.wave].push_back(&plant);
    std::wostringstream output;
    output << L"\r\nAdvancedPlantWaveCall:\r\n";
    output << L"mov edx,[006A9EC0]\r\nmov edx,[edx+768]\r\n";
    output << L"mov edx,[edx+557C] //当前波\r\n";
    std::size_t waveIndex = 0;
    for (const auto& [wave, wavePlants] : byWave) {
        output << L"cmp edx,#" << static_cast<std::uint32_t>(wave)
               << L"\r\njne AdvancedPlantNextWave" << waveIndex << L"\r\n";
        // 同波只比较一次波数，随后连续生成该波全部植物，减少重复判断代码。
        for (const auto* plant : wavePlants) {
            output << L"// 生成高级放置植物：" << AdvancedPlantName(*plant)
                   << L"\r\n";
            AppendAdvancedPlantCall(output, *plant, scene);
        }
        if (waveIndex + 1 < byWave.size()) {
            output << L"jmp AdvancedPlantWaveDone\r\n";
        }
        output << L"AdvancedPlantNextWave" << waveIndex++ << L":\r\n";
    }
    output << L"AdvancedPlantWaveDone:\r\n";
    output << L"ret\r\n";
    return output.str();
}

// 生成高级僵尸按波调用入口；多条僵尸使用可变修改表压缩。
std::wstring BuildZombieDeveloperText(
    const std::vector<AdvancedZombie>& zombies) {
    if (zombies.empty()) return {};
    if (zombies.size() > 1) {
        std::wostringstream output;
        output << L"\r\nAdvancedZombieWaveCall:\r\n";
        AppendCompactZombieDispatcher(output, zombies);
        return output.str();
    }
    std::map<std::uint8_t, std::vector<const AdvancedZombie*>> byWave;
    for (const auto& zombie : zombies) byWave[zombie.wave].push_back(&zombie);
    std::wostringstream output;
    output << L"\r\nAdvancedZombieWaveCall:\r\n";
    output << L"mov edx,[006A9EC0]\r\nmov edx,[edx+768]\r\n";
    output << L"mov edx,[edx+557C] //当前波\r\n";
    std::size_t waveIndex = 0;
    for (const auto& [wave, waveZombies] : byWave) {
        output << L"cmp edx,#" << static_cast<std::uint32_t>(wave)
               << L"\r\njne AdvancedZombieNextWave" << waveIndex << L"\r\n";
        // 同波只比较一次波数，属性为默认值时不生成写入指令。
        for (const auto* zombie : waveZombies) {
            output << L"// 生成高级放置僵尸："
                   << ZombieName(zombie->zombieId) << L"\r\n";
            AppendAdvancedZombieCall(output, *zombie);
        }
        if (waveIndex + 1 < byWave.size()) {
            output << L"jmp AdvancedZombieWaveDone\r\n";
        }
        output << L"AdvancedZombieNextWave" << waveIndex++ << L":\r\n";
    }
    output << L"AdvancedZombieWaveDone:\r\n";
    output << L"ret\r\n";
    return output.str();
}

// 生成单个高级放置物品，按原版物品 ID 调用 0040CB10，卡片物品才写入 +68 卡片类型。
void AppendAdvancedItemCall(
    std::wostringstream& output,
    const AdvancedItem& item) {
    output << L"// 生成高级放置物品：" << ItemName(item.itemType) << L"\r\n";
    output << L"pushad\r\n";
    output << L"push #" << static_cast<std::uint32_t>(item.motionState)
           << L" //运动方式：" << ItemMotionStateName(item.motionState) << L"\r\n";
    output << L"push #" << item.itemType << L" //物品ID：" << ItemName(item.itemType) << L"\r\n";
    output << L"push #" << static_cast<std::int32_t>(std::lround(item.y))
           << L" //Y\r\n";
    output << L"push #" << static_cast<std::int32_t>(std::lround(item.x))
           << L" //X\r\n";
    output << L"mov ecx,[006A9EC0]\r\n";
    output << L"mov ecx,[ecx+768]\r\n";
    output << L"call 0040CB10\r\n";
    if (IsCardItem(item.itemType)) {
        output << L"mov [eax+68],#" << item.cardType
               << L" //卡片类型：" << CardName(item.cardType) << L"\r\n";
    }
    output << L"popad\r\n";
}

// 生成高级物品按波调用入口；物品 CALL 参数较短，直接按波分组输出。
std::wstring BuildItemDeveloperText(
    const std::vector<AdvancedItem>& items) {
    if (items.empty()) return {};
    std::map<std::uint8_t, std::vector<const AdvancedItem*>> byWave;
    for (const auto& item : items) byWave[item.wave].push_back(&item);
    std::wostringstream output;
    output << L"\r\nAdvancedItemWaveCall:\r\n";
    output << L"mov edx,[006A9EC0]\r\nmov edx,[edx+768]\r\n";
    output << L"mov edx,[edx+557C] //当前波\r\n";
    std::size_t waveIndex = 0;
    for (const auto& [wave, waveItems] : byWave) {
        output << L"cmp edx,#" << static_cast<std::uint32_t>(wave)
               << L"\r\njne AdvancedItemNextWave" << waveIndex << L"\r\n";
        for (const auto* item : waveItems) {
            AppendAdvancedItemCall(output, *item);
        }
        if (waveIndex + 1 < byWave.size()) {
            output << L"jmp AdvancedItemWaveDone\r\n";
        }
        output << L"AdvancedItemNextWave" << waveIndex++ << L":\r\n";
    }
    output << L"AdvancedItemWaveDone:\r\n";
    output << L"ret\r\n";
    return output.str();
}

// 汇总植物、僵尸、场地物品和物品四个高级放置入口，生成统一 WaveForCall。
std::wstring BuildDeveloperText(
    const std::vector<AdvancedPlant>& plants,
    const std::vector<AdvancedZombie>& zombies,
    const std::vector<AdvancedFieldObject>& objects,
    const std::vector<AdvancedItem>& items,
    std::uint32_t scene) {
    const std::wstring plantText = BuildPlantDeveloperText(plants, scene);
    const std::wstring zombieText = BuildZombieDeveloperText(zombies);
    const std::wstring fieldText = BuildFieldDeveloperText(objects);
    const std::wstring itemText = BuildItemDeveloperText(items);
    if (plantText.empty() && zombieText.empty() && fieldText.empty() &&
        itemText.empty()) {
        return {};
    }
    const auto hasWaveZero = [](const auto& records) {
        return std::any_of(records.begin(), records.end(),
            [](const auto& record) { return record.wave == 0; });
    };
    const auto hasLaterWave = [](const auto& records) {
        return std::any_of(records.begin(), records.end(),
            [](const auto& record) { return record.wave != 0; });
    };
    const bool plantAtStart = !plantText.empty() && hasWaveZero(plants);
    const bool zombieAtStart = !zombieText.empty() && hasWaveZero(zombies);
    const bool fieldAtStart = !fieldText.empty() && hasWaveZero(objects);
    const bool itemAtStart = !itemText.empty() && hasWaveZero(items);
    const bool plantByWave = !plantText.empty() && hasLaterWave(plants);
    const bool zombieByWave = !zombieText.empty() && hasLaterWave(zombies);
    const bool fieldByWave = !fieldText.empty() && hasLaterWave(objects);
    const bool itemByWave = !itemText.empty() && hasLaterWave(items);


    std::wostringstream output;
    if (plantAtStart || zombieAtStart || fieldAtStart || itemAtStart) {
        output << L"\r\n// 高级放置第0波在关卡开始时触发\r\nStartLevelCall:\r\n";
        if (plantAtStart) output << L"call AdvancedPlantWaveCall\r\n";
        if (zombieAtStart) output << L"call AdvancedZombieWaveCall\r\n";
        if (fieldAtStart) output << L"call AdvancedFieldObjectWaveCall\r\n";
        if (itemAtStart) output << L"call AdvancedItemWaveCall\r\n";
        output << L"ret\r\n";
    }

    output << L"\r\n// 高级放置按波生成总入口\r\nWaveForCall:\r\n";
    if (plantByWave) output << L"call AdvancedPlantWaveCall\r\n";
    if (zombieByWave) output << L"call AdvancedZombieWaveCall\r\n";
    if (fieldByWave) output << L"call AdvancedFieldObjectWaveCall\r\n";
    if (itemByWave) output << L"call AdvancedItemWaveCall\r\n";
    output << L"ret\r\n";
    output << plantText << zombieText << fieldText << itemText;
    return output.str();
}

} // namespace

// 高级放置模块总入口：读取记录、生成普通输出和开发者汇编输出。
AdvancedPlacementOutput BuildAdvancedPlacementOutput(
    const std::vector<std::uint8_t>& data) {
    AdvancedPlacementOutput result;
    const std::uint32_t scene = ReadDword(data, 0x86);
    result.plants = ReadAdvancedPlants(data);
    result.zombies = ReadAdvancedZombies(data);
    result.fieldObjects = ReadAdvancedFieldObjects(data);
    result.items = ReadAdvancedItems(data);
    result.normalText =
        BuildNormalText(
            result.plants,
            result.zombies,
            result.fieldObjects,
            result.items,
            scene);
    result.developerText =
        BuildDeveloperText(
            result.plants,
            result.zombies,
            result.fieldObjects,
            result.items,
            scene);
    return result;
}

} // namespace pvz
