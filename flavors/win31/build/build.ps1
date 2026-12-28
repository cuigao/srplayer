param(
    [string]$WatcomDir = '',
    [string]$OutDir = ''
)

$ErrorActionPreference = 'Stop'
$Win31Root = Split-Path -Parent $PSScriptRoot
$RepoRoot = Split-Path -Parent (Split-Path -Parent $Win31Root)
if (-not $OutDir) {
    $OutDir = Join-Path $RepoRoot 'out\win31\build'
}

function Find-Watcom {
    param([string]$Explicit)
    $candidates = @()
    if ($Explicit) { $candidates += $Explicit }
    if ($env:WATCOM) { $candidates += $env:WATCOM }
    $candidates += (Join-Path $RepoRoot 'local\tools\watcom')
    $candidates += 'C:\WATCOM'
    foreach ($dir in $candidates) {
        if ($dir -and (Test-Path -LiteralPath (Join-Path $dir 'binnt64\wcl.exe'))) {
            return (Resolve-Path -LiteralPath $dir).Path
        }
    }
    throw 'Open Watcom not found. Install Open Watcom v2 (win-x64) or extract it to local\tools\watcom, or pass -WatcomDir / set WATCOM.'
}

$Watcom = Find-Watcom -Explicit $WatcomDir
$env:WATCOM = $Watcom
$env:PATH = "$Watcom\binnt64;$Watcom\binnt;$env:PATH"
$env:INCLUDE = "$Watcom\h;$Watcom\h\win"

$SrcDir = Join-Path $Win31Root 'src'
$MmsLib = Join-Path $Watcom 'lib286\win\mmsystem.lib'
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

$Sources = @(
    (Join-Path $SrcDir 'main.c'),
    (Join-Path $SrcDir 'game.c'),
    (Join-Path $SrcDir 'render.c'),
    (Join-Path $SrcDir 'audio.c')
)

Push-Location $OutDir
try {
    Get-ChildItem -Filter '*.obj' -ErrorAction SilentlyContinue | Remove-Item -Force
    & (Join-Path $Watcom 'binnt64\wcl.exe') @Sources `
        -bt=windows -l=windows -ml -zq -w4 -fe=SR $MmsLib
    if ($LASTEXITCODE -ne 0) {
        throw "Open Watcom build failed (exit $LASTEXITCODE)"
    }
    if (-not (Test-Path -LiteralPath (Join-Path $OutDir 'SR.EXE'))) {
        throw 'SR.EXE was not produced'
    }
    $exe = Get-Item -LiteralPath (Join-Path $OutDir 'SR.EXE')
    Write-Host ("built {0} ({1} bytes)" -f $exe.FullName, $exe.Length)
} finally {
    Pop-Location
}
