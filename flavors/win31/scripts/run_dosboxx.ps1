param(
    [string]$Win31Dir = '',
    [string]$DeployDir = '',
    [string]$DosboxExe = '',
    [switch]$GenerateOnly
)

$ErrorActionPreference = 'Stop'
$Win31Root = Split-Path -Parent $PSScriptRoot
$RepoRoot = Split-Path -Parent (Split-Path -Parent $Win31Root)
$OutRoot = Join-Path $RepoRoot 'out\win31'

if (-not $DeployDir) { $DeployDir = Join-Path $OutRoot 'deploy' }
if (-not $Win31Dir) {
    $candidates = @(
        (Join-Path $RepoRoot 'local\win31\c'),
        (Join-Path $RepoRoot 'local\win31\win31')
    )
    foreach ($c in $candidates) {
        if (Test-Path -LiteralPath $c) { $Win31Dir = $c; break }
    }
}
if (-not $Win31Dir -or -not (Test-Path -LiteralPath $Win31Dir)) {
    throw 'Win31Dir not found. Install Win3.1 into local\win31\c (or pass -Win31Dir). See flavors\win31\docs\03-runtime-environment.md.'
}
if (-not (Test-Path -LiteralPath $DeployDir)) {
    throw "DeployDir not found: $DeployDir. Run flavors\win31\scripts\stage.ps1 first."
}

if (-not $DosboxExe) {
    $candidates = @(
        (Join-Path $RepoRoot 'local\tools\dosbox-x\bin\x64\Release\dosbox-x.exe'),
        (Join-Path $RepoRoot 'local\tools\dosbox-x\bin\x64\Release SDL2\dosbox-x.exe')
    )
    foreach ($c in $candidates) {
        if (Test-Path -LiteralPath $c) { $DosboxExe = $c; break }
    }
}
if (-not $DosboxExe -or -not (Test-Path -LiteralPath $DosboxExe)) {
    throw 'dosbox-x.exe not found. Extract the DOSBox-X portable zip to local\tools\dosbox-x or pass -DosboxExe.'
}

$confPath = Join-Path $OutRoot 'dosbox-x.generated.conf'
$winDir = (Resolve-Path -LiteralPath $Win31Dir).Path
$depDir = (Resolve-Path -LiteralPath $DeployDir).Path
$conf = @"
[sdl]
fullscreen=false
autolock=true

[dosbox]
machine=svga_s3
memsize=16
vmemsize=2

[render]
aspect=true
frameskip=0

[cpu]
core=auto
cycles=max

[sblaster]
sbtype=sb16
sbbase=220
irq=5
dma=1
hdma=5

[autoexec]
mount c "$winDir"
mount d "$depDir"
c:
cd \WINDOWS
win
"@
$conf | Set-Content -LiteralPath $confPath -Encoding ASCII
Write-Host ("wrote {0}" -f $confPath)
if ($GenerateOnly) { return }
Write-Host ("launching {0} -conf {1}" -f $DosboxExe, $confPath)
& $DosboxExe -conf $confPath
