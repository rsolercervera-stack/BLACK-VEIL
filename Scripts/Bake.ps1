#Requires -Version 5.1
<#
.SYNOPSIS
    Hornea la iluminacion de un mapa con UnrealEditor-Cmd (sin abrir el editor grafico).
.DESCRIPTION
    Ejecuta Tools\Editor\bv_bake_lighting.py dentro del editor en modo comando.
    El mapa se pasa por la variable de entorno BV_BAKE_MAP y como argumento de nivel.
    NOTA UE 5.4: el exterior del bosque usa Lumen+VSM en tiempo real (ver PORTING_MAP);
    el horneado con Lightmass/GPU Lightmass aplica a interiores (Fase U7) y niveles pequenos.
    Si la API Python de build_lighting difiere en tu 5.4.4, el log lo dira y el script
    Python indica la linea a ajustar (busca "BV-BAKE" en Tools\Logs\bake.log).
.EXAMPLE
    .\Scripts\Bake.ps1 -Map "/Game/BlackVeil/Maps/Campaign/L_CasaSegura"
#>
param(
    [Parameter(Mandatory = $true)]
    [string]$Map,
    [string]$EngineRoot = ""
)
$ErrorActionPreference = "Stop"

$repoRoot = Split-Path $PSScriptRoot -Parent
$uproject = Join-Path $repoRoot "BlackVeil.uproject"
if (-not (Test-Path $uproject)) { throw "No se encuentra BlackVeil.uproject en $repoRoot" }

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

$engine = Find-EngineRoot54 -Requested $EngineRoot
if (-not $engine) { throw "No se encontro UE 5.4 (UnrealEditor-Cmd.exe). Instala UE 5.4.4 o usa -EngineRoot / UE_ROOT." }

$editorCmd = Join-Path $engine "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$bakeScript = Join-Path $repoRoot "Tools\Editor\bv_bake_lighting.py"
if (-not (Test-Path $bakeScript)) { throw "Falta $bakeScript" }
$logsDir = Join-Path $repoRoot "Tools\Logs"
New-Item -ItemType Directory -Force -Path $logsDir | Out-Null
$logFile = Join-Path $logsDir "bake.log"

$env:BV_BAKE_MAP = $Map
Write-Host "== BLACK VEIL Bake: $Map ==" -ForegroundColor Cyan
Write-Host "Log del editor: $logFile"
& $editorCmd $uproject $Map -run=pythonscript "-script=$bakeScript" -unattended -nopause 2>&1 |
    Tee-Object -FilePath $logFile
Write-Host "== Fin Bake exit=$LASTEXITCODE (busca 'BV-BAKE' en el log) ==" -ForegroundColor Cyan
exit $LASTEXITCODE
