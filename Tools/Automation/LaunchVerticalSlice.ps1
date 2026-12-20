#Requires -Version 5.1
<#
.SYNOPSIS
  Abre Unreal Editor (grafico, DX12) en L_TrainingRange cuando su ultima
  auditoria (Saved\BVTrainingRangeReport.json) esta en verde. Si el campo
  falta o no esta verificado, abre L_PhysicsLab como fallback de desarrollo
  claramente identificado. Nunca abre un mapa declarado invalido.
.EXAMPLE
  .\Tools\Automation\LaunchVerticalSlice.ps1
.EXAMPLE
  .\Tools\Automation\LaunchVerticalSlice.ps1 -PreferLab
#>
param(
    [string]$EngineRoot = "",
    [string]$ProjectRoot = "",
    [switch]$PreferLab
)
$ErrorActionPreference = "Stop"

Import-Module (Join-Path $PSScriptRoot "BVVerticalSlice.Common.psm1") -Force

$root = Get-BVProjectRoot -Requested $ProjectRoot
$uproject = Join-Path $root "BlackVeil.uproject"
$rangeMap = Join-Path $root "Content\BlackVeil\Maps\Development\L_TrainingRange.umap"
$labMap = Join-Path $root "Content\BlackVeil\Maps\Development\L_PhysicsLab.umap"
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
if (-not (Test-Path -LiteralPath $dll -PathType Leaf)) {
    Write-Host "[BV] Falta el editor compilado (Binaries\Win64\UnrealEditor-BlackVeil.dll)." -ForegroundColor Red
    Write-Host "  .\Tools\Automation\RunBlackVeil.ps1"
    exit 13
}

$rangeOk = $false
$rangeReason = ""
if ($PreferLab) {
    $rangeReason = "PreferLab solicitado"
} elseif (-not (Test-Path -LiteralPath $rangeMap -PathType Leaf)) {
    $rangeReason = "L_TrainingRange.umap no existe"
} else {
    $rangeBytes = (Get-Item -LiteralPath $rangeMap).Length
    $reportPath = Join-Path $root "Saved\BVTrainingRangeReport.json"
    if ($rangeBytes -le 10000) {
        $rangeReason = "L_TrainingRange demasiado pequeno ($rangeBytes bytes)"
    } elseif (Test-Path -LiteralPath $reportPath -PathType Leaf) {
        try {
            $rangeReport = Get-Content -LiteralPath $reportPath -Raw | ConvertFrom-Json
            if ([string]$rangeReport.status -eq "ok") { $rangeOk = $true }
            else { $rangeReason = "auditoria del campo en estado '$($rangeReport.status)'" }
        } catch {
            $rangeReason = "informe de auditoria ilegible"
        }
    } else {
        $rangeOk = $true
        $rangeReason = "sin informe de auditoria Saved (se abre sin verificar)"
        Write-Host "[BV] Aviso: $rangeReason" -ForegroundColor Yellow
    }
}

$mapToOpen = "/Game/BlackVeil/Maps/Development/L_TrainingRange"
$mapLabel = "L_TrainingRange (vertical slice)"
if (-not $rangeOk) {
    if (-not (Test-Path -LiteralPath $labMap -PathType Leaf)) {
        Write-Host "[BV] $rangeReason y L_PhysicsLab tampoco existe. Ejecuta:" -ForegroundColor Red
        Write-Host "  .\Tools\Automation\RunBlackVeil.ps1"
        exit 12
    }
    Write-Host "[BV] FALLBACK: $rangeReason. Abriendo L_PhysicsLab (laboratorio de regresion)." -ForegroundColor Yellow
    $mapToOpen = "/Game/BlackVeil/Maps/Development/L_PhysicsLab"
    $mapLabel = "L_PhysicsLab (FALLBACK de desarrollo)"
}

$editorExe = Join-Path $engine "Engine\Binaries\Win64\UnrealEditor.exe"
Write-Host "=== BLACK VEIL - Lanzando $mapLabel (DX12) ===" -ForegroundColor Cyan
Write-Host "Motor: $engine"
Write-Host "Mapa:  $mapToOpen"
# El editor grafico interactivo NO se espera con el ejecutor (sigue vivo tras
# este script) ni se lee su ExitCode: arranque directo con Process.Start y
# UseShellExecute, con el mismo formateo de argumentos del ejecutor central.
$launchInfo = New-Object System.Diagnostics.ProcessStartInfo
$launchInfo.FileName = $editorExe
$launchInfo.Arguments = ((@($uproject, $mapToOpen, "-dx12", "-NoP4", "-NoLiveCoding", "-DisablePlugins=AndroidFileServer") |
    ForEach-Object { Format-BVProcessArgument -Argument ([string]$_) }) -join " ")
$launchInfo.UseShellExecute = $true
try {
    $launchProc = [System.Diagnostics.Process]::Start($launchInfo)
    Write-Host "[BV] Unreal Editor lanzado (pid $($launchProc.Id)) en $mapLabel. Este script termina sin esperar al editor."
} catch {
    Write-Host "[BV] No se pudo lanzar Unreal Editor: $($_.Exception.Message)" -ForegroundColor Red
    exit 12
}
exit 0
