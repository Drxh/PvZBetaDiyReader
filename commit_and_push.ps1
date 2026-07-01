param(
    [string]$Message = "chore(Project): Update PvZ Beta DIY Reader"
)

$ErrorActionPreference = "Stop"
Set-Location -LiteralPath $PSScriptRoot

git add --all
git commit -m $Message
git push

