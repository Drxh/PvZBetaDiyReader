param(
    [string]$Message = "feat(FieldObjects): 读取并生成罐子与场地物品"
)

$ErrorActionPreference = "Stop"
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)

git add --all
git commit -m $Message
git push
