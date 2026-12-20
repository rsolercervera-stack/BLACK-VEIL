#Requires -Version 5.1
<#
.SYNOPSIS
  Descubre recursos de personaje utilizables SIN inventar rutas:
  escanea Engine\Templates y Engine\FeaturePacks en disco y, si el editor
  esta cerrado, pregunta a UnrealEditor-Cmd que assets /Engine estan
  realmente montados. Nunca copia assets de Epic al proyecto ni modifica
  la instalacion del motor.
.EXAMPLE
  .\Tools\Automation\DiscoverCharacterAssets.ps1
.EXAMPLE
  .\Tools\Automation\DiscoverCharacterAssets.ps1 -SkipEditor
#>
param(
    [string]$EngineRoot = "",
    [string]$ProjectRoot = "",
    [switch]$SkipEditor
)
$ErrorActionPreference = "Stop"

Import-Module (Join-Path $PSScriptRoot "BVVerticalSlice.Common.psm1") -Force

$root = Get-BVProjectRoot -Requested $ProjectRoot
$engine = Find-BVEngineRoot -Requested $EngineRoot
if (-not $engine) {
    Write-Host "[BV] No se encontro UE 5.4.x; usa -EngineRoot <ruta>." -ForegroundColor Red
    exit 10
}
Write-Host "=== BLACK VEIL - Descubrimiento de personajes ===" -ForegroundColor Cyan
Write-Host "Motor: $engine ($(Get-BVEngineVersion -EngineRoot $engine))"

$found = @()
foreach ($sub in @("Templates", "FeaturePacks")) {
    $base = Join-Path $engine ("Engine\" + $sub)
    if (-not (Test-Path -LiteralPath $base -PathType Container)) {
        Write-Host "[BV] Sin carpeta $base" -ForegroundColor Yellow
        continue
    }
    $files = Get-ChildItem -LiteralPath $base -Recurse -File -Filter "*.uasset" -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match "(?i)manny|quinn|mannequin" -and $_.Name -match "^(SK_|PA_|ABP_|.*Mannequin.*|.*Manny.*|.*Quinn.*)" }
    foreach ($file in $files) {
        $rel = $file.FullName.Substring($engine.Length).TrimStart("\")
        $found += $rel
    }
}
Write-Host "[BV] Archivos de plantilla en disco: $($found.Count)"
foreach ($rel in ($found | Select-Object -First 30)) { Write-Host "  $rel" }
if ($found.Count -gt 30) { Write-Host "  ... (+$($found.Count - 30) mas en el informe)" }

$editorStatus = "not-run"
$uproject = Join-Path $root "BlackVeil.uproject"
$savedReport = Join-Path $root "Saved\BVCharacterDiscovery.json"
if ($SkipEditor) {
    $editorStatus = "skipped by flag"
} else {
    $running = Test-BVEditorRunning
    if ($running.Count -gt 0) {
        $editorStatus = "editor abierto: $(($running) -join ', ') (no se mata nada; cierra y repite)"
        Write-Host "[BV] $editorStatus" -ForegroundColor Yellow
    } else {
        $logsDir = Join-Path $root "Tools\Logs\vertical-slice"
        New-Item -ItemType Directory -Force -Path $logsDir | Out-Null
        $stamp = Get-Date -Format "yyyyMMdd-HHmmss"
        $logFile = Join-Path $logsDir "discover-characters-${stamp}.log"
        $res = Invoke-BVEditorPython -EngineRoot $engine -ProjectFile $uproject `
            -ScriptPath (Join-Path $root "Tools\Editor\bv_discover_character_assets.py") `
            -Mode "DISCOVER" -LogFile $logFile -TimeoutSeconds 900
        $editorStatus = "editor $(Format-BVProcessOutcome -Result $res) log=$logFile"
        Write-Host "[BV] Editor: $editorStatus"
    }
}

$mounted = $null
if (Test-Path -LiteralPath $savedReport -PathType Leaf) {
    try { $mounted = Get-Content -LiteralPath $savedReport -Raw | ConvertFrom-Json } catch { $mounted = $null }
}
$usable = $false
if ($mounted -and $mounted.usable_skeletal) { $usable = $true }
Write-Host ""
if ($usable) {
    Write-Host "[BV] Hay SkeletalMesh montado y usable: $($mounted.mounted_assets.skeletal_mesh -join ', ')" -ForegroundColor Green
} else {
    Write-Host "[BV] Sin skeletal montado utilizable: se usaran figuras geometricas proxy visibles" -ForegroundColor Yellow
    Write-Host "[BV] Los archivos de Templates/FeaturePacks NO estan montados como /Engine; importarlos requiere accion manual minima (o aceptar el proxy)."
}

$logsDirOut = Join-Path $root "Tools\Logs"
New-Item -ItemType Directory -Force -Path $logsDirOut | Out-Null
$jsonPath = Join-Path $logsDirOut "BVCharacterDiscovery.json"
$txtPath = Join-Path $logsDirOut "BVCharacterDiscovery.txt"
@{
    engine = $engine
    engine_version = Get-BVEngineVersion -EngineRoot $engine
    editor_status = $editorStatus
    template_files = @($found)
    mounted = $mounted
    usable_skeletal = $usable
} | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $jsonPath -Encoding UTF8
@(
    "BLACK VEIL - descubrimiento de personajes",
    "Motor: $engine",
    "Editor: $editorStatus",
    "Usable skeletal montado: $usable",
    "Archivos plantilla: $($found.Count)"
    $found
) | Set-Content -LiteralPath $txtPath -Encoding UTF8
Write-Host "Informe: $jsonPath"
Write-Host "Informe legible: $txtPath"
exit 0
