param(
    [string]$Message = "fix(WaveLength): 仅在波长开关启用时读取波长"
)

$ErrorActionPreference = "Stop"
Set-Location -LiteralPath $PSScriptRoot

git add --all
git commit -m $Message
git push
