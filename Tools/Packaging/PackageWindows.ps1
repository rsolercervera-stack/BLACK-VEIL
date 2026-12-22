#Requires -Version 5.1
<# .SYNOPSIS Empaqueta el juego para Windows con RunUAT BuildCookRun (build+cook+stage+pak+archive). #>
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

$labMap = Join-Path $repoRoot "Content\BlackVeil\Maps\Development\L_PhysicsLab.umap"
if (-not (Test-Path $labMap)) {
    throw "Falta L_PhysicsLab.umap. Genera primero el contenido prototipo con Tools\Editor\GeneratePrototypeContent.ps1"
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
        if ($candidate -and (Test-Path (Join-Path $candidate "Engine\Build\BatchFiles\RunUAT.bat"))) {
            return $candidate
        }
    }
    return ""
}

$engine = Find-EngineRoot -Requested $EngineRoot
if (-not $engine) {
    throw "No se encontro Unreal Engine (RunUAT.bat). Usa -EngineRoot <ruta> o la variable UE_ROOT."
}
$runUat = Join-Path $engine "Engine\Build\BatchFiles\RunUAT.bat"
$archiveDir = Join-Path $repoRoot "Saved\Packages\Windows"
New-Item -ItemType Directory -Force -Path $archiveDir | Out-Null
$logsDir = Join-Path $repoRoot "Tools\Logs"
New-Item -ItemType Directory -Force -Path $logsDir | Out-Null
$logFile = Join-Path $logsDir ("package-windows-{0}.log" -f $Configuration.ToLowerInvariant())

Write-Host "Empaquetando BLACK VEIL ($Configuration) para Win64..."
Write-Host "Destino: $archiveDir"
$cmdExe = Join-Path $env:SystemRoot "System32\cmd.exe"
# HOTFIX 015: delimitacion cmd.exe centralizada (ver Get-BVCmdBatchRawArguments).
$rawArgs = Get-BVCmdBatchRawArguments -BatchPath $runUat -Arguments @("BuildCookRun", ("-project=" + $uproject), "-platform=Win64", ("-clientconfig=" + $Configuration), "-build", "-cook", "-stage", "-pak", "-archive", ("-archivedirectory=" + $archiveDir), "-unattended", "-nopause")
$res = Invoke-BVExternalProcess -FilePath $cmdExe -RawArguments $rawArgs `
    -StdoutLogFile $logFile -StderrLogFile ((Get-BVLogStem -LogFile $logFile) + ".stderr.log") `
    -Label "RunUAT BuildCookRun" -WorkingDirectory $repoRoot -TimeoutSeconds 7200
if (-not (Test-BVProcessSucceeded -Result $res)) {
    Write-Host "Empaquetado FALLIDO ($(Format-BVProcessOutcome -Result $res)). Ver $logFile y su .stderr.log" -ForegroundColor Red
    if ($res.ExitCodeAvailable) { exit ([int]$res.ExitCode) }
    exit 1
}

$exe = Get-ChildItem -Path $archiveDir -Recurse -Filter "BlackVeil*.exe" -ErrorAction SilentlyContinue | Select-Object -First 1
if ($exe) {
    Write-Host "Empaquetado correcto. Ejecutable: $($exe.FullName)" -ForegroundColor Green
} else {
    Write-Host "BuildCookRun termino sin error pero no se encontro el .exe en $archiveDir. Revisa $logFile antes de darlo por bueno." -ForegroundColor Yellow
    exit 2
}
