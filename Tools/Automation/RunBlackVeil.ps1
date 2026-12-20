#Requires -Version 5.1
<#
.SYNOPSIS
  Unico punto de entrada recomendado para preparar y abrir BLACK VEIL.
  Ejecuta el pipeline por fases (SetupVerticalSlice.ps1) con -Resume por
  defecto y genera el diagnostico automatico si algo falla. No hace pull,
  no commitea, no toca configuracion global de Windows.
.EXAMPLE
  powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1
.EXAMPLE
  .\Tools\Automation\RunBlackVeil.ps1 -FromStage GenerateTrainingRange -Repair
.EXAMPLE
  .\Tools\Automation\RunBlackVeil.ps1 -DiagnoseOnly
#>
param(
    [string]$EngineRoot = "",
    [string]$ProjectRoot = "",
    [string]$FromStage = "",
    [string]$OnlyStage = "",
    [double]$MaxDownloadGB = 5.0,
    [switch]$Offline,
    [switch]$SkipDownloads,
    [switch]$SkipBuild,
    [switch]$SkipTests,
    [switch]$VerifyOnly,
    [switch]$Repair,
    [switch]$DiagnoseOnly,
    [switch]$NoResume,
    [switch]$NoLaunch
)
$ErrorActionPreference = "Stop"

Import-Module (Join-Path $PSScriptRoot "BVVerticalSlice.Common.psm1") -Force

$root = Get-BVProjectRoot -Requested $ProjectRoot
$setupScript = Join-Path $PSScriptRoot "SetupVerticalSlice.ps1"
$diagScript = Join-Path $PSScriptRoot "DiagnoseBlackVeil.ps1"

$logsDir = Join-Path $root "Tools\Logs\vertical-slice"
New-Item -ItemType Directory -Force -Path $logsDir | Out-Null

if ($DiagnoseOnly) {
    if (-not (Test-Path -LiteralPath $diagScript -PathType Leaf)) {
        Write-Host "[BV] Falta DiagnoseBlackVeil.ps1" -ForegroundColor Red
        exit 2
    }
    $psExeDiag = (Get-Command powershell -ErrorAction SilentlyContinue).Source
    if (-not $psExeDiag) { $psExeDiag = Join-Path $PSHOME "powershell.exe" }
    $diagStamp = Get-Date -Format "yyyyMMdd-HHmmss"
    $diagOut = Join-Path $logsDir "run-diagnose-${diagStamp}.log"
    $diagErr = Join-Path $logsDir "run-diagnose-${diagStamp}.stderr.log"
    $codeDiag = Invoke-BVExternalProcess -FilePath $psExeDiag `
        -Arguments @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $diagScript, "-ProjectRoot", $root) `
        -StdoutLogFile $diagOut `
        -StderrLogFile $diagErr `
        -Label "DiagnoseBlackVeil"
    exit $codeDiag
}

$setupArgs = @(
    "-NoProfile", "-ExecutionPolicy", "Bypass",
    "-File", $setupScript,
    "-ProjectRoot", $root,
    "-MaxDownloadGB", [string]$MaxDownloadGB
)
if ($EngineRoot) { $setupArgs += @("-EngineRoot", $EngineRoot) }
if ($FromStage) { $setupArgs += @("-FromStage", $FromStage) }
if ($OnlyStage) { $setupArgs += @("-OnlyStage", $OnlyStage) }
if ($Offline) { $setupArgs += "-Offline" }
if ($SkipDownloads) { $setupArgs += "-SkipDownloads" }
if ($SkipBuild) { $setupArgs += "-SkipBuild" }
if ($SkipTests) { $setupArgs += "-SkipTests" }
if ($VerifyOnly) { $setupArgs += "-VerifyOnly" }
if ($Repair) { $setupArgs += "-Repair" }
if (-not $NoResume) { $setupArgs += "-Resume" }
if (-not $NoLaunch) { $setupArgs += "-Launch" }

Write-Host "=== BLACK VEIL - RunBlackVeil (punto unico de entrada) ===" -ForegroundColor Cyan
Write-Host "Proyecto: $root"
$psExe = (Get-Command powershell -ErrorAction SilentlyContinue).Source
if (-not $psExe) { $psExe = Join-Path $PSHOME "powershell.exe" }
$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
$code = Invoke-BVExternalProcess -FilePath $psExe -Arguments $setupArgs `
    -StdoutLogFile (Join-Path $logsDir "run-blackveil-${stamp}.log") `
    -StderrLogFile (Join-Path $logsDir "run-blackveil-${stamp}.stderr.log") `
    -Label "SetupVerticalSlice (fases)" -WorkingDirectory $root

if ($code -ne 0) {
    Write-Host ""
    Write-Host "[BV] El pipeline termino con codigo $code. Diagnostico:" -ForegroundColor Red
    $diagTxt = Join-Path $root "Tools\Logs\BV_LastDiagnostic.txt"
    if (Test-Path -LiteralPath $diagTxt -PathType Leaf) {
        Get-Content -LiteralPath $diagTxt | Select-Object -First 40
    } else {
        Write-Host "[BV] Generando diagnostico..." -ForegroundColor Yellow
        try {
            $null = Invoke-BVExternalProcess -FilePath $psExe `
                -Arguments @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $diagScript, "-ProjectRoot", $root) `
                -StdoutLogFile (Join-Path $logsDir "run-diagnose-fail-${stamp}.log") `
                -StderrLogFile (Join-Path $logsDir "run-diagnose-fail-${stamp}.stderr.log") `
                -Label "DiagnoseBlackVeil (tras fallo)"
        } catch { Write-Host "[BV] Diagnostico no disponible: $($_.Exception.Message)" -ForegroundColor Yellow }
    }
    Write-Host ""
    Write-Host "Siguiente paso habitual: corrije segun el diagnostico y repite el mismo comando con -Resume (las fases validas no se repiten)." -ForegroundColor Cyan
}
exit $code
