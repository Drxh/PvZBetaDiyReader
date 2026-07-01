# PvZ Beta DIY Reader

用于读取《植物大战僵尸》β版改版的 `.βdiy` 关卡文件，并输出普通分析文本或供
CE/汇编开发使用的矩阵。

## 功能

- Win32 GUI 打开、拖放和导出文件。
- 命令行批量读取。
- 旧版短文件缺失区域按零处理。
- 内置地址、编号和名称常量，发布后不依赖 Excel。
- 静态编译，不依赖 MinGW 运行库。
- 解析关卡名称、提示、卡牌、出怪、Ban 卡及开局放置等数据。

详细二进制结构参见 [DIY_FILE_MAPPING.md](DIY_FILE_MAPPING.md)。

## 构建

运行 `build.bat`，或使用：

```powershell
g++ -std=c++17 -O2 -static -static-libgcc -static-libstdc++ main.cpp -o PvZBetaDiyReader.exe -lcomdlg32 -lshell32 -lcrypt32 -lgdi32
```

## 命令行

```text
PvZBetaDiyReader.exe -p ["输入.βdiy"] ["输出.txt"]
PvZBetaDiyReader.exe -pq ["输入.βdiy"] ["输出.txt"]
PvZBetaDiyReader.exe -v
```

`-p` 导出普通信息；`-pq` 仅供已授权的开发环境使用；`-v` 显示版本。

## 提交

`commit_and_push.ps1` 会提交当前项目变更并推送当前分支：

```powershell
.\commit_and_push.ps1 -Message "feat(Feature): 中文说明"
```

