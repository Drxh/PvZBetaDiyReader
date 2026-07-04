#include "parser_names.h"

namespace pvz {

// 遍历内置植物常量表，以植物 ID 返回统一的第一类别名称。
const wchar_t* FindPlantName(std::uint32_t id) {
    for (const auto& item : kPlantNames) {
        if (item.id == id) {
            return item.name;
        }
    }
    return nullptr;
}

// 遍历内置卡牌常量表，为卡槽、传送带及 Ban 卡输出提供名称。
const wchar_t* FindCardName(std::uint32_t id) {
    for (const auto& item : kCardNames) {
        if (item.id == id) {
            return item.name;
        }
    }
    return nullptr;
}

// 只保留斜杠前的首个别名；原名称属于卡牌时补回“卡片”后缀。
std::wstring FirstAliasName(const std::wstring& name) {
    const bool isCardName =
        name.size() >= 2 && name.compare(name.size() - 2, 2, L"卡片") == 0;
    const auto separator = name.find(L'/');
    std::wstring first =
        separator == std::wstring::npos ? name : name.substr(0, separator);
    if (isCardName &&
        (first.size() < 2 ||
         first.compare(first.size() - 2, 2, L"卡片") != 0)) {
        first += L"卡片";
    }
    return first;
}

// 普通显示中植物名称不带“卡片”，ID 60～92 的僵尸卡仍保留后缀。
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

// 地址常量没有配置名称时，返回稳定占位文本，避免输出空行。
std::wstring DisplayName(const AddressName& item) {
    return item.name && item.name[0] != L'\0' ? item.name : L"未命名地址";
}

} // namespace pvz
