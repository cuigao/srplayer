param(
    [string]$Win31Dir = '',
    [string]$DeployDir = '',
    [string]$DosboxExe = '',
    [string]$ConfPath = '',
    [switch]$GenerateOnly
)

$ErrorActionPreference = 'Stop'
$RelRoot = Split-Path -Parent $PSScriptRoot
if (-not $DeployDir) { $DeployDir = Join-Path $RelRoot 'deploy' }
$DeployDir = [System.IO.Path]::GetFullPath($DeployDir)
if (-not (Test-Path -LiteralPath $DeployDir)) {
    throw "DeployDir not found: $DeployDir (run import_library.ps1 or import_song.ps1 first)"
}
$hasExe = Test-Path -LiteralPath (Join-Path $DeployDir 'SR.EXE')
$hasLibrary = Test-Path -LiteralPath (Join-Path $DeployDir 'LIBRARY.INI')
$hasPack = Test-Path -LiteralPath (Join-Path $DeployDir 'PACK.INI')
if (-not $hasExe -or (-not $hasLibrary -and -not $hasPack)) {
    throw "DeployDir lacks SR.EXE + LIBRARY.INI/PACK.INI: $DeployDir"
}

if (-not $Win31Dir) {
    foreach ($c in @($env:WIN31_DIR, (Join-Path $RelRoot 'win31-c'),
                     (Join-Path $RelRoot 'local\win31\c'),
                     (Join-Path (Get-Location) 'local\win31\c'))) {
        if ($c -and (Test-Path -LiteralPath (Join-Path $c 'WINDOWS\WIN.COM'))) {
            $Win31Dir = $c
            break
        }
    }
}
if (-not $Win31Dir -or -not (Test-Path -LiteralPath (Join-Path $Win31Dir 'WINDOWS\WIN.COM'))) {
    throw 'Win31Dir not found or missing WINDOWS\WIN.COM. Pass -Win31Dir <installed Win3.1 dir>.'
}
$Win31Dir = (Resolve-Path -LiteralPath $Win31Dir).Path

if (-not $DosboxExe) {
    foreach ($c in @($env:DOSBOX_X, (Join-Path $RelRoot 'dosbox-x\bin\x64\Release\dosbox-x.exe'),
                     (Join-Path (Get-Location) 'local\tools\dosbox-x\bin\x64\Release\dosbox-x.exe'))) {
        if ($c -and (Test-Path -LiteralPath $c)) { $DosboxExe = $c; break }
    }
    if (-not $DosboxExe) {
        $cmd = Get-Command dosbox-x -ErrorAction SilentlyContinue
        if ($cmd) { $DosboxExe = $cmd.Source }
    }
}
if (-not (Test-Path -LiteralPath $DosboxExe)) {
    throw 'dosbox-x.exe not found. Pass -DosboxExe <path> or set DOSBOX_X.'
}
$DosboxExe = (Resolve-Path -LiteralPath $DosboxExe).Path

if (-not $ConfPath) { $ConfPath = Join-Path $RelRoot 'dosbox-x.generated.conf' }
$ConfPath = [System.IO.Path]::GetFullPath($ConfPath)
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
sbtype=sb2
sbbase=220
irq=5
dma=1

[autoexec]
mount c "$Win31Dir"
mount d "$DeployDir"
c:
cd \WINDOWS
win
"@
$conf | Set-Content -LiteralPath $ConfPath -Encoding ASCII
Write-Host ("wrote {0}" -f $ConfPath)
if ($GenerateOnly) { return }
Write-Host ("launching {0} -conf {1}" -f $DosboxExe, $ConfPath)
& $DosboxExe -conf $ConfPath
