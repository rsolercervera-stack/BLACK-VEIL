#Requires -Version 5.1
<#
.SYNOPSIS
    Empaqueta BLACK VEIL con RunUAT BuildCookRun (Win64, Shipping por defecto).
.DESCRIPTION
    Cocina + stage + pak + archivo en Saved\CowedPackages\<Configuration> (fuera del control
    de versiones). Requiere una compilacion Game previa (.\Scripts\Build.ps1 -Target Game).
.EXAMPLE
    .\Scripts\Cook.ps1
    .\Scripts\Cook.ps1 -Configuration Development
#>
param(
    [ValidateSet("Development", "Shipping")]
    [string]$Configuration = "Shipping",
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
        if ($candidate -and (Test-Path (Join-Path $candidate "Engine\Build\BatchFiles\RunUAT.bat"))) {
            return $candidate
        }
    }
    return ""
}

$engine = Find-EngineRoot54 -Requested $EngineRoot
if (-not $engine) { throw "No se encontro UE 5.4 (RunUAT.bat). Instala UE 5.4.4 o usa -EngineRoot / UE_ROOT." }

$uat = Join-Path $engine "Engine\Build\BatchFiles\RunUAT.bat"
$archiveDir = Join-Path $repoRoot "Saved\CowedPackages\$Configuration"
$logsDir = Join-Path $repoRoot "Tools\Logs"
New-Item -ItemType Directory -Force -Path $logsDir, $archiveDir | Out-Null

Write-Host "== BLACK VEIL Cook (Win64 $Configuration) ==" -ForegroundColor Cyan
Write-Host "Archivo final en: $archiveDir"
& $uat BuildCookRun "-project=$uproject" -platform=Win64 "-clientconfig=$Configuration" `
    -cook -stage -pak -archive "-archivedirectory=$archiveDir"
Write-Host "== Fin Cook exit=$LASTEXITCODE ==" -ForegroundColor Cyan
exit $LASTEXITCODE
