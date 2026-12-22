#Requires -Version 5.1
<#
.SYNOPSIS
    Compila BLACK VEIL (UE 5.4.4, Win64). Punto de entrada unico de compilacion.
.DESCRIPTION
    Delega en Tools\Build\BuildEditor.ps1 (Target=Editor) o BuildGame.ps1 (Target=Game),
    que ya resuelven el motor y guardan el log en Tools\Logs.
    Este wrapper exige UE 5.4 por defecto: si solo encuentra otra version (5.3/5.5/5.6),
    avisa en amarillo porque el proyecto esta fijado a la linea 5.4.
.EXAMPLE
    .\Scripts\Build.ps1                            # Editor, Development
    .\Scripts\Build.ps1 -Target Game -Configuration Shipping
    .\Scripts\Build.ps1 -EngineRoot "D:\UE_5.4"
#>
param(
    [ValidateSet("Editor", "Game")]
    [string]$Target = "Editor",
    [ValidateSet("Development", "Shipping")]
    [string]$Configuration = "Development",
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
    $paths += @(
        "C:\Program Files\Epic Games\UE_5.4",
        "C:\Program Files\Epic Games\UE_5.3",
        "C:\Program Files\Epic Games\UE_5.5",
        "C:\Program Files\Epic Games\UE_5.6"
    )
    foreach ($candidate in $paths) {
        if ($candidate -and (Test-Path (Join-Path $candidate "Engine\Build\BatchFiles\Build.bat"))) {
            if ($candidate -match "UE_5\.4$") { return $candidate }
            Write-Warning "Motor encontrado en '$candidate' pero el proyecto esta fijado a UE 5.4.x. Revisa Documentation\ENGINE_VERSION.md antes de compilar."
            return $candidate
        }
    }
    return ""
}

$engine = Find-EngineRoot54 -Requested $EngineRoot
if (-not $engine) {
    throw "No se encontro Unreal Engine. Instala UE 5.4.4 o pasa -EngineRoot <ruta> (o define UE_ROOT)."
}

$script = if ($Target -eq "Editor") { "Tools\Build\BuildEditor.ps1" } else { "Tools\Build\BuildGame.ps1" }
$full = Join-Path $repoRoot $script
if (-not (Test-Path $full)) { throw "Falta el script de compilacion existente: $full" }

Write-Host "== BLACK VEIL Build ($Target / $Configuration) ==" -ForegroundColor Cyan
Write-Host "Motor: $engine"
& $full -EngineRoot $engine -Configuration $Configuration
Write-Host "== Fin ($Target $Configuration) exit=$LASTEXITCODE ==" -ForegroundColor Cyan
exit $LASTEXITCODE
