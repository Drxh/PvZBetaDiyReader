#pragma once

#include <string>

namespace pvz {

// 保存读取器配置，包括最近文件位置和受 DPAPI 保护的开发者模式状态。
struct AppConfig {
    std::wstring configPath;
    std::wstring lastDirectory;
    std::wstring lastFile;
    bool developerMode = false;
};

// 从程序目录的 config.ini 加载配置；缺失时创建默认配置。
void InitializeConfig(AppConfig& config);

// 加密并保存开发者模式状态。
void SaveDeveloperMode(const AppConfig& config);

// 记录最近成功读取的 DIY 文件及其目录。
void SaveLastFile(AppConfig& config, const std::wstring& filePath);

}  // namespace pvz
