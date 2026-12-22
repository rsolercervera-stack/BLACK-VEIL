#Requires -Version 5.1
<# .SYNOPSIS Compila el ejecutable del juego (objetivo BlackVeil, Win64). #>
param(
    [string]$EngineRoot = "",
    [ValidateSet("Development", "Shipping")]
    [string]$Configuration = "Development"
)
$ErrorActionPreference = "Stop"

Import-Module (Join-Path $PSScriptRoot "..\Automation\BVVerticalSlice.Common.psm1") -Force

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
        # UE 5.4.x primero: el proyecto esta fijado a la linea 5.4 (decision U1).
        "C:\Program Files\Epic Games\UE_5.4",
        "C:\Program Files\Epic Games\UE_5.3",
        "C:\Program Files\Epic Games\UE_5.5",
        "C:\Program Files\Epic Games\UE_5.6"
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
$cmdExe = Join-Path $env:SystemRoot "System32\cmd.exe"
# HOTFIX 015: delimitacion cmd.exe centralizada (ver Get-BVCmdBatchRawArguments).
$rawArgs = Get-BVCmdBatchRawArguments -BatchPath $buildBat -Arguments @("BlackVeil", "Win64", $Configuration, ("-Project=" + $uproject), "-WaitMutex", "-NoHotReload")
$res = Invoke-BVExternalProcess -FilePath $cmdExe -RawArguments $rawArgs `
    -StdoutLogFile $logFile -StderrLogFile ((Get-BVLogStem -LogFile $logFile) + ".stderr.log") `
    -Label "Compilacion BlackVeil (juego)" -WorkingDirectory $repoRoot -TimeoutSeconds 3600
if (-not (Test-BVProcessSucceeded -Result $res)) {
    Write-Host "COMPILACION DEL JUEGO FALLIDA ($(Format-BVProcessOutcome -Result $res)). Primeros errores:" -ForegroundColor Red
    Select-String -Path $logFile, ((Get-BVLogStem -LogFile $logFile) + ".stderr.log") -Pattern "error C|error :|fatal error" -ErrorAction SilentlyContinue | Select-Object -First 20 | ForEach-Object { Write-Host $_.Line }
    if ($res.ExitCodeAvailable) { exit ([int]$res.ExitCode) }
    exit 1
}
Write-Host "Compilacion del juego ($Configuration) correcta." -ForegroundColor Green
exit 0
