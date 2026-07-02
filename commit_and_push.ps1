param(
    [string]$Message = "refactor(InitLevelCall): 整合关卡初始化代码入口"
)

$ErrorActionPreference = "Stop"
Set-Location -LiteralPath $PSScriptRoot

git add --all
git commit -m $Message
git push
