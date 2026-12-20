#Requires -Version 5.1
<# .SYNOPSIS Compila el ejecutable del juego (objetivo BlackVeil, Win64). #>
param(
    [string]$EngineRoot = "",
    [ValidateSet("Development", "Shipping")]
    [string]$Configuration = "Development"
)
$ErrorActionPreference = "Stop"

$repoRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$uproject = Join-Path $repoRoot "BlackVeil.uproject"
if (-not (Test-Path $uproject)) { throw "No se encuentra BlackVeil.uproject" }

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
        if ($candidate -and (Test-Path (Join-Path $candidate "Engine\Build\BatchFiles\Build.bat"))) {
            return $candidate
        }
    }
    return ""
}

$engine = Find-EngineRoot -Requested $EngineRoot
if (-not $engine) {
    throw "No se encontro Unreal Engine. Instala UE 5.4 o usa -EngineRoot <ruta> / variable UE_ROOT."
}
$buildBat = Join-Path $engine "Engine\Build\BatchFiles\Build.bat"
$logsDir = Join-Path $repoRoot "Tools\Logs"
New-Item -ItemType Directory -Force -Path $logsDir | Out-Null
$logFile = Join-Path $logsDir ("build-game-{0}.log" -f $Configuration.ToLowerInvariant())

Write-Host "Compilando BlackVeil Win64 $Configuration ..."
Write-Host "Log: $logFile"
& $buildBat BlackVeil Win64 $Configuration "-project=$uproject" -WaitMutex -NoHotReload 2>&1 | Tee-Object -FilePath $logFile
if ($LASTEXITCODE -ne 0) {
    Write-Host "COMPILACION DEL JUEGO FALLIDA (codigo $LASTEXITCODE). Primeros errores:" -ForegroundColor Red
    Select-String -Path $logFile -Pattern "error C|error :|fatal error" | Select-Object -First 20 | ForEach-Object { Write-Host $_.Line }
    exit $LASTEXITCODE
}
Write-Host "Compilacion del juego ($Configuration) correcta." -ForegroundColor Green
