# PvZ Beta DIY Reader

用于读取《植物大战僵尸》β版改版的 `.βdiy` 关卡文件，并输出普通分析文本或供
CE/汇编开发使用的矩阵。

## 功能

- Win32 GUI 打开、拖放和导出文件。
- 命令行批量读取。
- 旧版短文件缺失区域按零处理。
- 内置地址、编号和名称常量，发布后不依赖 Excel。
- 静态编译，不依赖 MinGW 运行库。
- 解析关卡名称、提示、卡牌、出怪、Ban 卡、开局放置、罐子及场地物品等数据。
- 覆盖文件 `0x0000–0x04FF` 映射的关卡附加状态，包括黄油爆米花、击弹、谁笑到最后及僵尸速度倍率等基础功能。
- 解析 `700AA8–700C84` 的植物 DIY 数值；伤害、时间、数量、权重与自定 ID 均归入“修改的数值”。
- 开发者矩阵固定保留 `810016+40*ZID` 的提示文本地址占位，空提示写入 `00000000`。
- 开发者矩阵将 Ban 卡与卡片阳光/冷却表置于整体特性控制块之前，便于直接粘贴使用。

详细二进制结构参见 [DIY_FILE_MAPPING.md](docs/DIY_FILE_MAPPING.md)，跨工具共用的读取结果展示规则参见
[DIY_READ_RULES.md](docs/DIY_READ_RULES.md)，网页端特性分类与编辑数据模型参见
[DIY_FEATURE_CATALOG.md](docs/DIY_FEATURE_CATALOG.md)。

## 工程结构

```text
assets/       图标等静态资源
docs/         DIY 文件映射文档
include/      公共头文件与内置常量
resources/    Windows 资源脚本
scripts/      提交辅助脚本
src/          程序入口与 DIY 解析模块
TestDiy/      本地测试关卡（Git 忽略）
build.bat     Windows 一键构建脚本
```

- `src/binary_utils.cpp`：读取/写入小端二进制数值，并处理 FLOAT 原始位。
- `src/coordinate_utils.cpp`：负责像素坐标与行列坐标换算。
- `src/diy_parser.cpp`：组织 βdiy 整体解析与开发者矩阵生成。
- `src/feature_rules.cpp`：维护内部地址、默认值和矩阵黑名单规则。
- `src/file_io.cpp`：封装Windows文件读取、UTF-8导出和父目录解析。
- `src/level_records.cpp`：读取开局植物、僵尸和场地物品记录。
- `src/advanced_placement.cpp`：解析高级放置植物、僵尸、场地物品和物品，并生成按波执行的开发者 Call。
- `src/advanced_zombie_defaults.cpp`：解析并匹配高级放置专用的默认僵尸属性基准。
- `src/default_diy_data.cpp`：从程序资源中读取并保留默认 DIY 原始数据。
- `src/default_zombie_properties.cpp`：从程序资源中加载默认僵尸属性文件。
- `src/level_text.cpp`：读取关卡名称与开局提示原始字节。
- `src/main.cpp`：负责程序入口、命令调度和 Win32 界面。
- `src/app_config.cpp`：负责最近文件配置及开发者状态加密。
- `src/advanced_placement_reader.cpp`：负责遍历和解析高级放置多类原始记录。
- `src/parser_names.cpp`：解析植物、卡牌和地址名称。
- `src/text_utils.cpp`：负责数值格式化与 GBK 文本解码。

## 构建

运行 `build.bat`，或使用：

```powershell
build.bat
```

## 命令行

```text
PvZBetaDiyReader.exe -p ["输入.βdiy"] ["输出.txt"]
PvZBetaDiyReader.exe -pq ["输入.βdiy"] ["输出.txt"]
PvZBetaDiyReader.exe -v
```

`-p` 导出普通信息；`-pq` 仅供已授权的开发环境使用；`-v` 显示版本。

## 提交

`scripts/commit_and_push.ps1` 会提交当前项目变更并推送当前分支：

```powershell
.\scripts\commit_and_push.ps1 -Message "feat(Feature): 中文说明"
```
