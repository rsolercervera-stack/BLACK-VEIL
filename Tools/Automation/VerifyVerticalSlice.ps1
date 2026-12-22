#Requires -Version 5.1
<#
.SYNOPSIS
  Verificacion independiente del vertical slice ya preparado. Delega en el
  pipeline por fases (SetupVerticalSlice.ps1 -VerifyOnly): validacion
  estatica + VerifyAssets + VerifyMap + AutomationTests, sin modificar
  contenido del proyecto. Si algo falla se genera el diagnostico automatico.
.EXAMPLE
  .\Tools\Automation\VerifyVerticalSlice.ps1
.EXAMPLE
  .\Tools\Automation\VerifyVerticalSlice.ps1 -SkipTests
#>
param(
    [string]$EngineRoot = "",
    [string]$ProjectRoot = "",
    [switch]$SkipTests
)
$ErrorActionPreference = "Stop"

Import-Module (Join-Path $PSScriptRoot "BVVerticalSlice.Common.psm1") -Force

$root = Get-BVProjectRoot -Requested $ProjectRoot
$setupScript = Join-Path $PSScriptRoot "SetupVerticalSlice.ps1"
$psExe = (Get-Command powershell -ErrorAction SilentlyContinue).Source
if (-not $psExe) { $psExe = Join-Path $PSHOME "powershell.exe" }

$logsDir = Join-Path $root "Tools\Logs\vertical-slice"
New-Item -ItemType Directory -Force -Path $logsDir | Out-Null
$stamp = Get-Date -Format "yyyyMMdd-HHmmss"

$setupArgs = @(
    "-NoProfile", "-ExecutionPolicy", "Bypass",
    "-File", $setupScript,
    "-ProjectRoot", $root,
    "-VerifyOnly", "-Offline"
)
if ($EngineRoot) { $setupArgs += @("-EngineRoot", $EngineRoot) }
if ($SkipTests) { $setupArgs += "-SkipTests" }

Write-Host "=== BLACK VEIL - Verificacion vertical slice ===" -ForegroundColor Cyan
$res = Invoke-BVExternalProcess -FilePath $psExe -Arguments $setupArgs `
    -StdoutLogFile (Join-Path $logsDir "verify-only-${stamp}.log") `
    -StderrLogFile (Join-Path $logsDir "verify-only-${stamp}.stderr.log") `
    -Label "VerifyVerticalSlice (VerifyOnly)" -WorkingDirectory $root -TimeoutSeconds 1800
if ($res.ExitCodeAvailable) { exit ([int]$res.ExitCode) }
Write-Host "[BV] Verificacion sin codigo de salida disponible ($($res.ExecutionStatus)); se propaga 1 (desconocido nunca es exito)." -ForegroundColor Red
exit 1
