param(
    [string]$Message = "refactor(ProjectStructure): 拆分源码并整理工程目录"
)

$ErrorActionPreference = "Stop"
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)

git add --all
git commit -m $Message
git push
