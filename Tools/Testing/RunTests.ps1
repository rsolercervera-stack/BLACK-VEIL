#Requires -Version 5.1
<# .SYNOPSIS Ejecuta el validador estatico del proyecto y, si existe el editor compilado, las pruebas de automatizacion de Unreal. Distingue ausencia de fallo. #>
param(
    [string]$EngineRoot = "",
    [switch]$SkipUnrealTests
)
$ErrorActionPreference = "Stop"

$repoRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$uproject = Join-Path $repoRoot "BlackVeil.uproject"
$logsDir = Join-Path $repoRoot "Tools\Logs"
New-Item -ItemType Directory -Force -Path $logsDir | Out-Null

Write-Host "=== BLACK VEIL - Pruebas ===" -ForegroundColor Cyan

# 1) Validador estatico (no necesita Unreal). Reporta disponibilidad por separado.
$validator = Join-Path $repoRoot "Tools\Validation\validate_project.py"
$python = Get-Command python -ErrorAction SilentlyContinue
if (-not $python) { $python = Get-Command py -ErrorAction SilentlyContinue }
if ($python -and (Test-Path $validator)) {
    Write-Host "[1/2] Validador estatico..."
    if ($python.Name -eq "py.exe") {
        & $python.Source -3 $validator
    } else {
        & $python.Source $validator
    }
    $validatorExit = $LASTEXITCODE
    if ($validatorExit -ne 0) {
        Write-Host "Validador estatico: FALLO (codigo $validatorExit)." -ForegroundColor Red
    } else {
        Write-Host "Validador estatico: OK." -ForegroundColor Green
    }
} else {
    Write-Host "[1/2] Validador estatico: NO DISPONIBLE (Python no encontrado o falta validate_project.py). No es un fallo del juego." -ForegroundColor Yellow
    $validatorExit = 0
}

# 2) Pruebas de automatizacion de Unreal (solo si el editor esta compilado).
if ($SkipUnrealTests) {
    Write-Host "[2/2] Pruebas Unreal: omitidas por parametro."
    exit $validatorExit
}

function Find-EngineRoot {
    param([string]$Requested)
    $paths = @()
    if ($Requested) { $paths += $Requested }
    if ($env:UE_ROOT) { $paths += $env:UE_ROOT }
    if ($env:UNREAL_ENGINE_ROOT) { $paths += $env:UNREAL_ENGINE_ROOT }
    $paths += @(
        "C:\Program Files\Epic Games\UE_5.6",
        "C:\Program Files\Epic Games\UE_5.5",
        "C:\Program Files\Epic Games\UE_5.4",
        "C:\Program Files\Epic Games\UE_5.3"
    )
    foreach ($candidate in $paths) {
        if ($candidate -and (Test-Path (Join-Path $candidate "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"))) {
            return $candidate
        }
    }
    return ""
}

$engine = Find-EngineRoot -Requested $EngineRoot
$editorBinary = Join-Path $repoRoot "Binaries\Win64\UnrealEditor.exe"
if (-not $engine -or -not (Test-Path $editorBinary)) {
    Write-Host "[2/2] Pruebas Unreal: NO DISPONIBLES (sin editor compilado en Binaries\Win64\UnrealEditor.exe). Ejecuta BuildEditor.ps1 primero. Esto NO es un fallo de las pruebas." -ForegroundColor Yellow
    exit $validatorExit
}

$editorCmd = Join-Path $engine "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$logFile = Join-Path $logsDir "unreal-automation-tests.log"
Write-Host "[2/2] Ejecutando pruebas de automatizacion BLACK VEIL..."
& $editorCmd "$uproject" -unattended -nopause -stdout -ExecCmds="Automation RunTests BLACK VEIL" -TestExit="Automation Test Queue Empty" 2>&1 | Tee-Object -FilePath $logFile
$ueExit = $LASTEXITCODE
if ($ueExit -ne 0) {
    Write-Host "Pruebas Unreal: FALLO (codigo $ueExit). Ver $logFile" -ForegroundColor Red
    exit $ueExit
}
Write-Host "Pruebas Unreal: sin errores de ejecucion (revisa el log para el detalle por prueba)." -ForegroundColor Green
exit $validatorExit
