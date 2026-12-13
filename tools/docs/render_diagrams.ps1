param(
    [string]$Mermaid = 'npx'
)

$ErrorActionPreference = 'Stop'
# tools/docs -> repo root
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$diagrams = Join-Path $root 'docs\diagrams'
$config = Join-Path $diagrams 'mermaid-config.json'

# Prefer an installed Chrome/Edge over downloading Chromium.
$browsers = @(
    'C:\Program Files\Google\Chrome\Application\chrome.exe',
    'C:\Program Files (x86)\Google\Chrome\Application\chrome.exe',
    'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe',
    'C:\Program Files\Microsoft\Edge\Application\msedge.exe'
)
foreach ($browser in $browsers) {
    if (Test-Path $browser) {
        $env:PUPPETEER_EXECUTABLE_PATH = $browser
        $env:PUPPETEER_SKIP_DOWNLOAD = '1'
        break
    }
}

foreach ($name in 'timer-loop', 'main-loop', 'render-layers', 'timeline-overview', 'freeplay-flow', 'continue-countdown') {
    $inFile = Join-Path $diagrams ($name + '.mmd')
    $outFile = Join-Path $diagrams ($name + '.svg')
    Write-Output "render $inFile -> $outFile"
    & $Mermaid --yes '@mermaid-js/mermaid-cli' `
        -i $inFile `
        -o $outFile `
        -c $config `
        -b transparent
    if ($LASTEXITCODE -ne 0) {
        throw "mermaid-cli failed for $name (exit $LASTEXITCODE)"
    }
}
Write-Output 'diagrams updated'
