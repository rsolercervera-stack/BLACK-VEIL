#Requires -Version 5.1
<# .SYNOPSIS Genera los archivos de proyecto de Visual Studio (.sln) con Unreal Build Tool. #>
param([string]$EngineRoot = "")
$ErrorActionPreference = "Stop"

Import-Module (Join-Path $PSScriptRoot "..\Automation\BVVerticalSlice.Common.psm1") -Force

$repoRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$uproject = Join-Path $repoRoot "BlackVeil.uproject"
if (-not (Test-Path $uproject)) { throw "No se encuentra BlackVeil.uproject en $repoRoot" }

# Reutilizar la busqueda de motor de CheckEnvironment cargando el script en modo informativo no es
# directo (devuelve codigo de salida); aqui repetimos una busqueda minima y conocida.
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
    throw "No se encontro Unreal Engine. Instala UE 5.4 o ejecuta este script con -EngineRoot <ruta> (o define UE_ROOT)."
}
$buildBat = Join-Path $engine "Engine\Build\BatchFiles\Build.bat"
Write-Host "Generando archivos de proyecto con $buildBat ..."
# HOTFIX 015: ejecutor compartido + delimitacion cmd.exe centralizada
# (sustituye a la invocacion directa con & y $LASTEXITCODE).
$rawArgs = Get-BVCmdBatchRawArguments -BatchPath $buildBat -Arguments @("-projectfiles", ("-project=" + $uproject), "-game", "-rocket", "-progress")
$logsDir = Join-Path $repoRoot "Tools\Logs"
New-Item -ItemType Directory -Force -Path $logsDir | Out-Null
$logFile = Join-Path $logsDir "generate-project-files.log"
$cmdExe = Join-Path $env:SystemRoot "System32\cmd.exe"
$genRes = Invoke-BVExternalProcess -FilePath $cmdExe -RawArguments $rawArgs `
    -StdoutLogFile $logFile -StderrLogFile ((Get-BVLogStem -LogFile $logFile) + ".stderr.log") `
    -Label "GenerateProjectFiles" -WorkingDirectory $repoRoot -TimeoutSeconds 1800
if (-not (Test-BVProcessSucceeded -Result $genRes)) {
    throw "GenerateProjectFiles termino con codigo $(Format-BVProcessOutcome -Result $genRes). Revisa $logFile."
}
Write-Host "Archivos de proyecto generados correctamente."
exit 0
