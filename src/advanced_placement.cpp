#include "advanced_placement.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <sstream>

#include "binary_utils.h"
#include "parser_names.h"

namespace pvz {
namespace {

constexpr std::size_t kAdvancedPlacementBegin = 0x5000;
// 内存 0x880000～0x888EFF 对应文件 0x5000～0xDEFF。
constexpr std::size_t kAdvancedPlacementEnd = 0xDF00;
constexpr std::size_t kAdvancedPlacementRecordSize = 0x50;

constexpr const wchar_t* kZombieNames[] = {
    L"普通僵尸", L"旗帜僵尸", L"路障僵尸", L"撑杆僵尸", L"铁桶僵尸",
    L"读报僵尸", L"铁栅门僵尸", L"橄榄球僵尸", L"舞王僵尸", L"伴舞僵尸",
    L"鸭子救生圈僵尸", L"潜水僵尸", L"雪橇车僵尸", L"雪橇僵尸小队",
    L"海豚僵尸", L"小丑僵尸", L"气球僵尸", L"矿工僵尸", L"跳跳僵尸",
    L"雪人僵尸", L"蹦极僵尸", L"扶梯僵尸", L"篮球僵尸", L"巨人僵尸",
    L"小鬼僵尸", L"僵王博士", L"豌豆僵尸", L"坚果僵尸", L"辣椒僵尸",
    L"机枪僵尸", L"窝瓜僵尸", L"高坚果僵尸", L"红眼巨人"
};

std::wstring NumberText(std::uint32_t value) {
    std::wostringstream output;
    output << value;
    return output.str();
}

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

std::wstring VaseTypeName(std::uint8_t type) {
    switch (type) {
        case 3: return L"问号罐";
        case 4: return L"植物罐";
        case 5: return L"僵尸罐";
        default: return L"未知罐子类型 " + NumberText(type);
    }
}

std::wstring ZombieName(std::uint32_t id) {
    if (id < std::size(kZombieNames)) {
        return kZombieNames[id];
    }
    return L"未知僵尸ID " + NumberText(id);
}

std::wstring CardName(std::uint32_t id) {
    const wchar_t* name = FindCardName(id);
    return name != nullptr
        ? FirstAliasName(name)
        : (L"未知卡片ID " + NumberText(id));
}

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

std::wstring ArrowWhitelistText(const AdvancedFieldObject& object) {
    if (object.vaseZombieOrArrowWhitelist > 32) {
        return L"全部僵尸";
    }
    return ZombieName(object.vaseZombieOrArrowWhitelist);
}

std::vector<AdvancedFieldObject> ReadAdvancedFieldObjects(
    const std::vector<std::uint8_t>& data) {
    std::vector<AdvancedFieldObject> result;
    for (std::size_t offset = kAdvancedPlacementBegin;
         offset + kAdvancedPlacementRecordSize <= data.size() &&
         offset + kAdvancedPlacementRecordSize <= kAdvancedPlacementEnd;
         offset += kAdvancedPlacementRecordSize) {
        const std::uint8_t recordType = data[offset];
        if (recordType == 0) {
            break;
        }
        // +01 为 FF 的记录是编辑器遗留的禁用项，不参与生成。
        if (recordType != 3 || data[offset + 1] == 0xFF) {
            continue;
        }
        // 场地物品 ID 0x30 是编辑器缓存数据，不属于实际关卡放置内容。
        if (ReadDword(data, offset + 0x04) == 0x30) {
            continue;
        }
        result.push_back({
            data[offset + 1],
            data[offset + 2],
            data[offset + 3],
            ReadDword(data, offset + 0x04),
            ReadDword(data, offset + 0x08),
            ReadDword(data, offset + 0x0C),
            data[offset + 0x10],
            data[offset + 0x11],
            ReadDword(data, offset + 0x14),
            ReadDword(data, offset + 0x18),
            ReadDword(data, offset + 0x1C),
        });
    }
    return result;
}

std::wstring BuildNormalText(
    const std::vector<AdvancedFieldObject>& objects) {
    if (objects.empty()) {
        return {};
    }

    std::map<std::uint8_t, std::vector<const AdvancedFieldObject*>> byWave;
    for (const auto& object : objects) {
        byWave[object.wave].push_back(&object);
    }

    std::wostringstream output;
    output << L"\r\n高级放置相关 :\r\n";
    for (const auto& [wave, waveObjects] : byWave) {
        output << L"第" << static_cast<std::uint32_t>(wave) << L"波 :\r\n";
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
    }
    return output.str();
}

void AppendGraveCall(
    std::wostringstream& output,
    const AdvancedFieldObject& object) {
    output << L"// 生成墓碑\r\npushad\r\n";
    output << L"push #" << object.row << L"\r\n";
    output << L"push #" << object.column << L"\r\n";
    output << L"call 0082C3CB\r\npopad\r\n";
}

void AppendCraterCall(
    std::wostringstream& output,
    const AdvancedFieldObject& object) {
    output << L"// 生成弹坑\r\npushad\r\n";
    output << L"push #" << object.row << L"\r\n";
    output << L"push #" << object.column << L"\r\n";
    output << L"push #" << object.craterTimer << L"\r\n";
    output << L"call 0082C3A3\r\npopad\r\n";
}

void AppendForbiddenCall(
    std::wostringstream& output,
    const AdvancedFieldObject& object) {
    output << L"// 生成禁区\r\npushad\r\n";
    output << L"push #" << object.row << L"\r\n";
    output << L"push #" << object.column << L"\r\n";
    output << L"call 008DA500\r\npopad\r\n";
}

void AppendLadderCall(
    std::wostringstream& output,
    const AdvancedFieldObject& object) {
    output << L"// 生成梯子\r\npushad\r\n";
    output << L"mov eax,[006A9EC0]\r\nmov eax,[eax+768]\r\n";
    output << L"mov edi,#" << object.row << L"\r\n";
    output << L"push #" << object.column << L"\r\n";
    output << L"call 00408F40\r\npopad\r\n";
}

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

void AppendRakeCall(
    std::wostringstream& output,
    const AdvancedFieldObject& object) {
    output << L"// 生成钉耙\r\npushad\r\n";
    output << L"mov dword ptr [007F893A],#" << object.row << L"\r\n";
    output << L"mov dword ptr [007F893E],#" << object.column << L"\r\n";
    output << L"call 007F8900\r\npopad\r\n";
}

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

bool CanGenerateFieldObject(const AdvancedFieldObject& object) {
    if (object.objectType >= 1 && object.objectType <= 5) {
        return true;
    }
    return object.objectType == 7 || object.objectType == 11 ||
           (object.objectType >= 13 && object.objectType <= 16);
}

// 多条记录共用一个分派循环，记录压缩为 0x0C 字节，避免重复生成完整 Call。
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

std::wstring BuildDeveloperText(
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
    output << L"WaveForCall:\r\n";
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

} // namespace

AdvancedPlacementOutput BuildAdvancedPlacementOutput(
    const std::vector<std::uint8_t>& data) {
    AdvancedPlacementOutput result;
    result.fieldObjects = ReadAdvancedFieldObjects(data);
    result.normalText = BuildNormalText(result.fieldObjects);
    result.developerText = BuildDeveloperText(result.fieldObjects);
    return result;
}

} // namespace pvz
