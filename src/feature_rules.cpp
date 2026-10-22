#include "feature_rules.h"

#include <algorithm>
#include <iterator>

namespace pvz {
namespace {

// 这些地址由卡槽、出怪、波长等专用解析器处理，不能再次进入通用扫描。
constexpr std::uint32_t kDiyFeatureBlacklist[] = {
    0x70023C, 0x70027C, 0x700280, 0x7002BC, 0x7002D0, 0x70030C,
    0x70032C, 0x70035C, 0x700450, 0x700454, 0x7004A4, 0x7002C0,
    // 以下关卡附加状态已由初始化控制、文本或红线专用流程读取，避免重复显示。
    0x7B4086, 0x7B408C, 0x7B40EA, 0x7B4138, 0x7B413E,
    0x7B414A, 0x7B4360, 0x7B442C, 0x7B4430};

// 这些功能可出现在普通说明中，但不能写入通用开发者矩阵。
constexpr std::uint32_t kDiyMatrixBlacklist[] = {
    0x700240, 0x700244, 0x700260, 0x700268,
    0x7002CC, 0x7002D8, 0x700A70};

} // namespace

// 隐藏 DIY 编辑器自身使用的状态位，避免将其报告为关卡功能。
bool IsInternalDiyAddress(std::uint32_t address) {
    return address == 0x7003EC || address == 0x700410;
}

// 特定地址即使非零也可能只是默认值，默认值不算用户修改。
bool IsDefaultDiyValue(std::uint32_t address, std::uint32_t value) {
    return (address == 0x700434 && value == 1) ||
           (address == 0x700454 && value == 1800) ||
           (address == 0x7004AC && value == 1);
}

// 查询地址是否已经交由专用数据结构解析。
bool IsDiyFeatureBlacklisted(std::uint32_t address) {
    return std::find(
               std::begin(kDiyFeatureBlacklist),
               std::end(kDiyFeatureBlacklist),
               address) != std::end(kDiyFeatureBlacklist);
}

// 查询地址是否应从通用开发者矩阵中排除。
bool IsDiyMatrixBlacklisted(std::uint32_t address) {
    return std::find(
               std::begin(kDiyMatrixBlacklist),
               std::end(kDiyMatrixBlacklist),
               address) != std::end(kDiyMatrixBlacklist);
}

} // namespace pvz
