#Requires -Version 5.1
<# .SYNOPSIS Prepara el proyecto: comprueba el entorno y genera los archivos de Visual Studio. No instala programas. #>
param([string]$EngineRoot = "")
$ErrorActionPreference = "Stop"

$repoRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
Write-Host "=== BLACK VEIL - Preparacion del proyecto ===" -ForegroundColor Cyan

Write-Host ""
Write-Host "[1/2] Comprobando el ordenador..."
& (Join-Path $PSScriptRoot "CheckEnvironment.ps1") -EngineRoot $EngineRoot
if ($LASTEXITCODE -ne 0) {
    Write-Host "La comprobacion encontro problemas criticos. Resuelvelos antes de continuar." -ForegroundColor Red
    exit $LASTEXITCODE
}

Write-Host ""
Write-Host "[2/2] Generando archivos de proyecto de Visual Studio..."
& (Join-Path $repoRoot "Tools\Build\GenerateProjectFiles.ps1") -EngineRoot $EngineRoot
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

Write-Host ""
Write-Host "Proyecto preparado. Siguiente paso recomendado: Tools\Build\BuildEditor.ps1" -ForegroundColor Green
exit 0
