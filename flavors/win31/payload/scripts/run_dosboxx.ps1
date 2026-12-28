# Compatibility wrapper: forwards to run.ps1 in the same release payload.
& (Join-Path $PSScriptRoot 'run.ps1') @PSBoundParameters
exit $LASTEXITCODE
