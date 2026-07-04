#pragma once

#include <cstdint>
#include <string>

#include "data_constants.h"

namespace pvz {

// 按植物 ID 查询内置植物名称；找不到时返回 nullptr。
const wchar_t* FindPlantName(std::uint32_t id);

// 按卡牌 ID 查询内置卡牌名称；找不到时返回 nullptr。
const wchar_t* FindCardName(std::uint32_t id);

// 名称含斜杠别名时取第一个名称。
std::wstring FirstAliasName(const std::wstring& name);

// 根据卡牌类别生成显示名称，植物隐藏“卡片”后缀。
std::wstring DisplayCardName(std::uint32_t id, const std::wstring& name);

// 返回地址表中的名称，缺失时使用统一占位文字。
std::wstring DisplayName(const AddressName& item);

} // namespace pvz
