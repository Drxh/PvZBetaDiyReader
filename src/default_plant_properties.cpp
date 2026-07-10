#include "default_plant_properties.h"

#include <windows.h>

#include "resource.h"

namespace pvz {
namespace {

// 从 EXE 资源加载默认植物属性文件，发布后不依赖外部 DIY 文件。
std::vector<std::uint8_t> LoadDefaultPlantPropertyData() {
    const HMODULE module = GetModuleHandleW(nullptr);
    const HRSRC resource = FindResourceW(
        module, MAKEINTRESOURCEW(IDR_DEFAULT_PLANT_PROPERTIES),
        MAKEINTRESOURCEW(10));
    if (resource == nullptr) return {};

    const HGLOBAL loaded = LoadResource(module, resource);
    const auto* bytes =
        static_cast<const std::uint8_t*>(LockResource(loaded));
    const DWORD size = SizeofResource(module, resource);
    if (bytes == nullptr || size == 0) return {};
    return {bytes, bytes + size};
}

} // namespace

const std::vector<std::uint8_t> gDefaultPlantPropertyData =
    LoadDefaultPlantPropertyData();

} // namespace pvz
