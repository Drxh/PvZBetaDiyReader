#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace pvz {

// 将 βdiy 文件数据解析为普通说明或开发者汇编矩阵。
std::wstring BuildOutput(const std::vector<std::uint8_t>& data, bool includeMatrix);

} // namespace pvz
