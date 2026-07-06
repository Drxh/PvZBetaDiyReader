#include "default_diy_data.h"

#include <windows.h>

#include "resource.h"

namespace pvz {
namespace {

// 从 EXE 的 RCDATA 资源中读取默认 DIY，不接触当前文件的任何解析区段。
std::vector<std::uint8_t> LoadDefaultDiyData() {
    const HMODULE module = GetModuleHandleW(nullptr);
    const HRSRC resource =
        FindResourceW(
            module,
            MAKEINTRESOURCEW(IDR_DEFAULT_DIY),
            MAKEINTRESOURCEW(10));
    if (resource == nullptr) {
        return {};
    }

    const HGLOBAL loaded = LoadResource(module, resource);
    const auto* bytes =
        static_cast<const std::uint8_t*>(LockResource(loaded));
    const DWORD size = SizeofResource(module, resource);
    if (bytes == nullptr || size == 0) {
        return {};
    }
    return {bytes, bytes + size};
}

} // namespace

const std::vector<std::uint8_t> gDefaultDiyData = LoadDefaultDiyData();

} // namespace pvz
