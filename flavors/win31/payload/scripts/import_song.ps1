param(
    [Parameter(Mandatory = $true)][string]$Song,
    [string]$UiDir = '',
    [string]$OutDir = '',
    [double]$MaxSeconds = 0,
    [string]$Python = 'python'
)

$ErrorActionPreference = 'Stop'
$RelRoot = Split-Path -Parent $PSScriptRoot
if (-not $OutDir) { $OutDir = Join-Path $RelRoot 'deploy_single' }
$OutDir = [System.IO.Path]::GetFullPath($OutDir)
$Song = [System.IO.Path]::GetFullPath($Song)
if (-not (Test-Path -LiteralPath (Join-Path $Song 'song.json'))) {
    throw "not a sr-song/1 package: $Song"
}
$importer = Join-Path $RelRoot 'importer\win31_import.py'
$exe = Join-Path $RelRoot 'SR.EXE'
if (-not (Test-Path -LiteralPath $exe)) { throw "SR.EXE missing in release package: $exe" }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$argsList = @($importer, '--song', $Song, '--out', $OutDir,
              '--max-seconds', $MaxSeconds)
if ($UiDir) {
    $UiDir = [System.IO.Path]::GetFullPath($UiDir)
    if (Test-Path -LiteralPath $UiDir) { $argsList += @('--ui-dir', $UiDir) }
}
& $Python @argsList
if ($LASTEXITCODE -ne 0) { throw 'song import failed' }
Remove-Item -LiteralPath (Join-Path $OutDir 'LIBRARY.INI') -ErrorAction SilentlyContinue
Copy-Item -LiteralPath $exe -Destination (Join-Path $OutDir 'SR.EXE') -Force
Write-Host ("imported single song -> {0}" -f $OutDir)
