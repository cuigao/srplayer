param(
    [string]$Dest = "local/deps",
    [string]$Proxy = ""
)

$ErrorActionPreference = "Stop"

$root = (Resolve-Path ".").Path
$destPath = Join-Path $root $Dest
$downloads = Join-Path $destPath "downloads"
New-Item -ItemType Directory -Force -Path $downloads | Out-Null

function Download-File {
    param(
        [Parameter(Mandatory = $true)][string]$Url,
        [Parameter(Mandatory = $true)][string]$Output
    )

    if ((Test-Path $Output) -and ((Get-Item $Output).Length -gt 0)) {
        Write-Host "already present: $Output"
        return
    }

    $curlArgs = @(
        "-L", "--fail", "--retry", "5", "--retry-delay", "2",
        "--max-time", "600", "-o", $Output, $Url
    )
    if ($Proxy -ne "") {
        $curlArgs = @("--proxy", $Proxy) + $curlArgs
    }

    Write-Host "downloading: $Url"
    & curl.exe @curlArgs
    if ($LASTEXITCODE -ne 0) {
        throw "download failed: $Url"
    }
}

function Expand-IfMissing {
    param(
        [Parameter(Mandatory = $true)][string]$Zip,
        [Parameter(Mandatory = $true)][string]$Target,
        [Parameter(Mandatory = $true)][string]$TopDirectory
    )

    if (Test-Path $Target) {
        Write-Host "already extracted: $Target"
        return
    }

    $tmp = Join-Path $destPath ("extract-" + [System.IO.Path]::GetFileNameWithoutExtension($Zip))
    if (Test-Path $tmp) {
        Remove-Item -LiteralPath $tmp -Recurse -Force
    }
    Expand-Archive -LiteralPath $Zip -DestinationPath $tmp -Force
    $source = Join-Path $tmp $TopDirectory
    if (!(Test-Path $source)) {
        throw "unexpected archive layout: $Zip (missing $TopDirectory)"
    }
    Move-Item -LiteralPath $source -Destination $Target
    Remove-Item -LiteralPath $tmp -Recurse -Force
}

$sdlZip = Join-Path $downloads "SDL2-devel-2.30.11-VC.zip"
$imageZip = Join-Path $downloads "SDL2_image-devel-2.8.2-VC.zip"
$imguiZip = Join-Path $downloads "imgui-1.91.8.zip"

Download-File `
    -Url "https://www.libsdl.org/release/SDL2-devel-2.30.11-VC.zip" `
    -Output $sdlZip
Download-File `
    -Url "https://www.libsdl.org/projects/SDL_image/release/SDL2_image-devel-2.8.2-VC.zip" `
    -Output $imageZip
Download-File `
    -Url "https://codeload.github.com/ocornut/imgui/zip/refs/tags/v1.91.8" `
    -Output $imguiZip

Expand-IfMissing -Zip $sdlZip -Target (Join-Path $destPath "SDL2") -TopDirectory "SDL2-2.30.11"
Expand-IfMissing -Zip $imageZip -Target (Join-Path $destPath "SDL2_image") -TopDirectory "SDL2_image-2.8.2"
Expand-IfMissing -Zip $imguiZip -Target (Join-Path $destPath "imgui") -TopDirectory "imgui-1.91.8"

Write-Host ""
Write-Host "dependencies ready:"
Write-Host "  SDL2:       $(Join-Path $destPath 'SDL2')"
Write-Host "  SDL2_image: $(Join-Path $destPath 'SDL2_image')"
Write-Host "  imgui:      $(Join-Path $destPath 'imgui')"
Write-Host ""
Write-Host "Configure with:"
Write-Host "  cmake -S . -B build-cmake -DSR_DEPS_DIR=$destPath"
