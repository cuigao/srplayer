param(
    [string]$Archive = '',
    [string]$OutDir = ''
)

$ErrorActionPreference = 'Stop'
$Win31Root = Split-Path -Parent $PSScriptRoot
$RepoRoot = Split-Path -Parent (Split-Path -Parent $Win31Root)
if (-not $OutDir) { $OutDir = Join-Path $RepoRoot 'local\win31\images\english' }
if (-not $Archive) {
    if ($env:WIN31_ARCHIVE) {
        $Archive = $env:WIN31_ARCHIVE
    } else {
        $Archive = 'D:\迅雷下载\ibm-os2-v2.x-windows-3.1-source-code\archive\retail\Microsoft Windows 3.1 (3.10.103) (3.5).7z'
    }
}
if (-not (Test-Path -LiteralPath $Archive)) {
    throw "Win3.1 archive not found: $Archive"
}
$seven = 'C:\Program Files\7-Zip\7z.exe'
if (-not (Test-Path -LiteralPath $seven)) {
    throw '7-Zip not found at C:\Program Files\7-Zip\7z.exe'
}
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
& $seven x -y "-o$OutDir" $Archive | Select-Object -Last 8
if ($LASTEXITCODE -ne 0) { throw '7-Zip extraction failed' }
Get-ChildItem -LiteralPath $OutDir -Recurse -Filter '*.img' |
    Select-Object FullName, Length | Format-Table -AutoSize
