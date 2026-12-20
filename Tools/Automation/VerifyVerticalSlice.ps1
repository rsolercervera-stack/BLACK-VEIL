#Requires -Version 5.1
<#
.SYNOPSIS
  Verifica el vertical slice ya preparado: validacion estatica, persistencia
  de configuracion (loadout/BP) y assets visuales en una instancia de editor
  independiente, mas las pruebas Unreal. No modifica contenido del proyecto.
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
$uproject = Join-Path $root "BlackVeil.uproject"
$logsDir = Join-Path $root "Tools\Logs\vertical-slice"
New-Item -ItemType Directory -Force -Path $logsDir | Out-Null

$report = [ordered]@{
    date = (Get-Date).ToString("o")
    project_version = Get-BVProjectVersion -ProjectRoot $root
    git_commit = Get-BVGitCommit -ProjectRoot $root
    engine_version = ""
    engine_path = ""
    result = "failed"
    phases = @()
    build_result = "not-run (verify)"
    tests_result = "not-run"
    assets_result = "not-run"
    backup_path = ""
    logs_path = $logsDir
    report_json = ""
    next_step = ""
}

function Add-Phase {
    param([string]$Name)
    $record = New-BVPhaseRecord -Name $Name
    $report.phases = @($report.phases) + $record
    return $record
}

function Stop-WithReport {
    param([int]$Code, [string]$NextStep)
    $report.next_step = $NextStep
    $report.result = "failed (codigo $Code)"
    Write-BVReport -ProjectRoot $root -Data $report -Tag "vertical-slice-verify" | Out-Null
    exit $Code
}

Write-Host "=== BLACK VEIL - Verificacion vertical slice ===" -ForegroundColor Cyan

$detect = Add-Phase "01-deteccion"
Invoke-BVPhase $detect {
    if (-not (Test-Path -LiteralPath $uproject -PathType Leaf)) {
        throw "No se encuentra BlackVeil.uproject en $root"
    }
    $running = Test-BVEditorRunning
    if ($running.Count -gt 0) {
        throw "EDITOR_ABIERTO: cierra Unreal Editor y vuelve a ejecutar (procesos: $($running -join ', '))."
    }
    $report.engine_path = Find-BVEngineRoot -Requested $EngineRoot
    if (-not $report.engine_path) { throw "No se encontro Unreal Engine 5.4.x (-EngineRoot)." }
    $report.engine_version = Get-BVEngineVersion -EngineRoot $report.engine_path
    "UE $($report.engine_version) en $($report.engine_path)"
} | Out-Null
if ($detect.status -ne "ok") {
    if ($detect.detail -like "EDITOR_ABIERTO*") { Stop-WithReport 3 "Cierra Unreal Editor y reejecuta." }
    Stop-WithReport 10 "Revisa la deteccion (UE 5.4.4) y reejecuta."
}
$engine = $report.engine_path
$python = Find-BVPython -EngineRoot $engine
if (-not $python) { Stop-WithReport 10 "No se encontro Python en el sistema ni en UE." }

$staticPhase = Add-Phase "02-validacion-estatica"
Invoke-BVPhase $staticPhase {
    $code = Invoke-BVPythonScript -Python $python -Arguments @((Join-Path $root "Tools\Validation\validate_project.py")) `
        -LogFile (Join-Path $logsDir "verify-validate.log")
    if ($code -ne 0) { throw "Validador estatico codigo $code. Ver verify-validate.log" }
    "OK"
} | Out-Null

$visualPhase = Add-Phase "03-persistencia-y-assets-visuales"
Invoke-BVPhase $visualPhase {
    $code1 = Invoke-BVEditorPython -EngineRoot $engine -ProjectFile $uproject `
        -ScriptPath (Join-Path $root "Tools\Editor\bv_configure_vertical_slice.py") -Mode "VERIFY" `
        -LogFile (Join-Path $logsDir "verify-configure.log")
    if ($code1 -ne 0) { throw "bv_configure VERIFY codigo $code1. Ver verify-configure.log" }
    $code2 = Invoke-BVEditorPython -EngineRoot $engine -ProjectFile $uproject `
        -ScriptPath (Join-Path $root "Tools\Editor\bv_verify_visual_assets.py") -Mode "VERIFY" `
        -LogFile (Join-Path $logsDir "verify-visual.log")
    if ($code2 -ne 0) { throw "bv_verify_visual codigo $code2. Ver verify-visual.log" }
    "OK (instancia independiente)"
} | Out-Null

$testsPhase = Add-Phase "04-pruebas-unreal"
if ($SkipTests) {
    $testsPhase.status = "skipped"
    $report.tests_result = "skipped by flag"
} else {
    Invoke-BVPhase $testsPhase {
        & (Join-Path $root "Tools\Testing\RunTests.ps1") -EngineRoot $engine 2>&1 |
            Tee-Object -FilePath (Join-Path $logsDir "run-tests.log") | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "RunTests.ps1 codigo $LASTEXITCODE. Ver run-tests.log" }
        "OK"
    } | Out-Null
    if ($testsPhase.status -eq "ok") { $report.tests_result = "ok" } else { $report.tests_result = "failed" }
}

if ($staticPhase.status -ne "ok" -or $visualPhase.status -ne "ok" -or $report.tests_result -eq "failed") {
    Stop-WithReport 20 "Revisa Tools\Logs\vertical-slice (verify-*.log) y pega el resumen corto al agente."
}
$report.result = "ok"
$report.next_step = "Abre el campo: .\Tools\Automation\LaunchVerticalSlice.ps1"
Write-BVReport -ProjectRoot $root -Data $report -Tag "vertical-slice-verify" | Out-Null
exit 0
