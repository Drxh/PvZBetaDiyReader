param(
    [string]$Message = ""
)

$ErrorActionPreference = "Stop"
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)

# Build the Chinese default from character codes for Windows PowerShell 5 compatibility.
if ([string]::IsNullOrWhiteSpace($Message)) {
    $Message = "refactor(ParserUtils): " +
        [string]::Concat([char[]](25286,20998,20108,36827,21046,35835,21462,19982,25991,26412,24037,20855,27169,22359))
}

git add --all
git commit -m $Message
git push
