#Requires -Version 5.1
<#
.SYNOPSIS
    Lanza el benchmark de rendimiento de un mapa y guarda la salida en Tools\Logs.
.DESCRIPTION
    Ejecuta el ejecutable del juego (Binaries\Win64\BlackVeil.exe) con el mapa indicado y el
    comando de consola "Benchmark.Run" (recorrido automatico de camara + captura CSV).
    IMPORTANTE: el comando Benchmark.Run lo implementa la Fase U1 (marco de rendimiento);
    hasta entonces el motor registrara "unknown command" en el log y el script lo muestra
    sin fingir resultados. Requiere compilacion Game previa (.\Scripts\Build.ps1 -Target Game).
    Con -Editor usa UnrealEditor-Cmd -game en su lugar.
.EXAMPLE
    .\Scripts\Benchmark.ps1 -Map "/Game/BlackVeil/Maps/Development/L_PhysicsLab"
    .\Scripts\Benchmark.ps1 -Editor -Map "/Game/BlackVeil/Maps/Development/L_PhysicsLab"
#>
param(
    [string]$Map = "/Game/BlackVeil/Maps/Development/L_PhysicsLab",
    [string]$EngineRoot = "",
    [switch]$Editor
)
$ErrorActionPreference = "Stop"

$repoRoot = Split-Path $PSScriptRoot -Parent
$uproject = Join-Path $repoRoot "BlackVeil.uproject"
if (-not (Test-Path $uproject)) { throw "No se encuentra BlackVeil.uproject en $repoRoot" }
$logsDir = Join-Path $repoRoot "Tools\Logs"
New-Item -ItemType Directory -Force -Path $logsDir | Out-Null
$logFile = Join-Path $logsDir "benchmark.log"

function Find-EngineRoot54 {
    param([string]$Requested)
    $paths = @()
    if ($Requested) { $paths += $Requested }
    if ($env:UE_ROOT) { $paths += $env:UE_ROOT }
    $paths += "C:\Program Files\Epic Games\UE_5.4"
    foreach ($candidate in $paths) {
        if ($candidate -and (Test-Path (Join-Path $candidate "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"))) {
            return $candidate
        }
    }
    return ""
}

Write-Host "== BLACK VEIL Benchmark: $Map ==" -ForegroundColor Cyan
Write-Host "Salida en: $logFile"

if (-not $Editor) {
    $exe = Join-Path $repoRoot "Binaries\Win64\BlackVeil.exe"
    if (-not (Test-Path $exe)) {
        throw "No existe $exe. Compila primero: .\Scripts\Build.ps1 -Target Game (o usa -Editor)."
    }
    & $exe $Map -execcmds="Benchmark.Run" -stdout -unattended 2>&1 | Tee-Object -FilePath $logFile
    $code = $LASTEXITCODE
} else {
    $engine = Find-EngineRoot54 -Requested $EngineRoot
    if (-not $engine) { throw "No se encontro UE 5.4 para el modo -Editor." }
    $editorCmd = Join-Path $engine "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
    & $editorCmd $uproject $Map -game -execcmds="Benchmark.Run" -unattended 2>&1 | Tee-Object -FilePath $logFile
    $code = $LASTEXITCODE
}
Write-Host "== Fin Benchmark exit=$code ==" -ForegroundColor Cyan
exit $code
