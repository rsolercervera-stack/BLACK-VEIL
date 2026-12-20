#Requires -Version 5.1
<# .SYNOPSIS Ejecuta el generador Python del laboratorio dentro de UnrealEditor (headless). Idempotente: no sobrescribe contenido existente. #>
param([string]$EngineRoot = "")
$ErrorActionPreference = "Stop"

$repoRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$uproject = Join-Path $repoRoot "BlackVeil.uproject"
$scriptPath = Join-Path $repoRoot "Tools\Editor\generate_prototype_content.py"
if (-not (Test-Path $uproject)) { throw "No se encuentra BlackVeil.uproject" }
if (-not (Test-Path $scriptPath)) { throw "No se encuentra generate_prototype_content.py" }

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
if (-not $engine) {
    throw "No se encontro UnrealEditor-Cmd.exe. Compila antes el editor (BuildEditor.ps1) y verifica la instalacion de UE."
}
$editorCmd = Join-Path $engine "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$logsDir = Join-Path $repoRoot "Tools\Logs"
New-Item -ItemType Directory -Force -Path $logsDir | Out-Null
$logFile = Join-Path $logsDir "generate-prototype-content.log"

Write-Host "Generando contenido prototipo (L_PhysicsLab, inputs, definiciones de arma)..."
Write-Host "Esto puede tardar unos minutos la primera vez. Log: $logFile"
& $editorCmd "$uproject" -run=pythonscript "-script=$scriptPath" -unattended -nopause -stdout 2>&1 | Tee-Object -FilePath $logFile
if ($LASTEXITCODE -ne 0) {
    Write-Host "El generador termino con codigo $LASTEXITCODE. Revisa $logFile y la seccion de pasos manuales en Documentation/Tutorials/GETTING_STARTED.md." -ForegroundColor Yellow
    exit $LASTEXITCODE
}
Write-Host "Generacion terminada. Revisa el log: puede contener pasos manuales pendientes (buscar BV_GENERATOR)." -ForegroundColor Green
