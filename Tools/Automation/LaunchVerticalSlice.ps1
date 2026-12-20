#Requires -Version 5.1
<#
.SYNOPSIS
  Abre Unreal Editor (grafico, DX12) directamente en L_TrainingRange.
  No compila ni genera nada: si falta el mapa o el editor compilado,
  indica ejecutar antes SetupVerticalSlice.ps1.
.EXAMPLE
  .\Tools\Automation\LaunchVerticalSlice.ps1
#>
param(
    [string]$EngineRoot = "",
    [string]$ProjectRoot = ""
)
$ErrorActionPreference = "Stop"

Import-Module (Join-Path $PSScriptRoot "BVVerticalSlice.Common.psm1") -Force

$root = Get-BVProjectRoot -Requested $ProjectRoot
$uproject = Join-Path $root "BlackVeil.uproject"
$rangeMap = Join-Path $root "Content\BlackVeil\Maps\Development\L_TrainingRange.umap"
$dll = Join-Path $root "Binaries\Win64\UnrealEditor-BlackVeil.dll"

if (-not (Test-Path -LiteralPath $uproject -PathType Leaf)) {
    Write-Host "[BV] No se encuentra BlackVeil.uproject en $root" -ForegroundColor Red
    exit 10
}
$running = Test-BVEditorRunning
if ($running.Count -gt 0) {
    Write-Host "[BV] Unreal Editor ya esta abierto ($($running -join ', ')). Cierralo o usa esa ventana." -ForegroundColor Yellow
    exit 3
}
$engine = Find-BVEngineRoot -Requested $EngineRoot
if (-not $engine) {
    Write-Host "[BV] No se encontro Unreal Engine 5.4.x. Usa -EngineRoot <ruta>." -ForegroundColor Red
    exit 10
}
if (-not (Test-Path -LiteralPath $rangeMap -PathType Leaf)) {
    Write-Host "[BV] Falta L_TrainingRange.umap. Ejecuta primero:" -ForegroundColor Red
    Write-Host "  .\Tools\Automation\SetupVerticalSlice.ps1"
    exit 12
}
if (-not (Test-Path -LiteralPath $dll -PathType Leaf)) {
    Write-Host "[BV] Falta el editor compilado (Binaries\Win64\UnrealEditor-BlackVeil.dll)." -ForegroundColor Red
    Write-Host "  .\Tools\Automation\SetupVerticalSlice.ps1   (o Tools\Build\BuildEditor.ps1)"
    exit 13
}

$editorExe = Join-Path $engine "Engine\Binaries\Win64\UnrealEditor.exe"
Write-Host "=== BLACK VEIL - Lanzando L_TrainingRange (DX12) ===" -ForegroundColor Cyan
Write-Host "Motor: $engine"
Write-Host "Mapa:  /Game/BlackVeil/Maps/Development/L_TrainingRange"
$argumentList = @(
    "`"$uproject`"",
    "/Game/BlackVeil/Maps/Development/L_TrainingRange",
    "-dx12", "-NoP4", "-NoLiveCoding",
    "-DisablePlugins=AndroidFileServer"
)
Start-Process -FilePath $editorExe -ArgumentList $argumentList
exit 0
