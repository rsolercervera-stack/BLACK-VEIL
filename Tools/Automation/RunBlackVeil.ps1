#Requires -Version 5.1
<#
.SYNOPSIS
  Unico punto de entrada recomendado para preparar y abrir BLACK VEIL.
  Ejecuta el pipeline por fases (SetupVerticalSlice.ps1) con -Resume por
  defecto y genera el diagnostico automatico si algo falla. No hace pull,
  no commitea, no toca configuracion global de Windows.
  Los codigos de salida viajan SIEMPRE separados: NativeExitCode (proceso
  hijo), PipelineExitCode (Setup) y DiagnosticExitCode (diagnostico). Un
  codigo desconocido NUNCA se convierte en 0.
.EXAMPLE
  powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1
.EXAMPLE
  .\Tools\Automation\RunBlackVeil.ps1 -FromStage GenerateTrainingRange -Repair
.EXAMPLE
  .\Tools\Automation\RunBlackVeil.ps1 -DiagnoseOnly
.EXAMPLE
  .\Tools\Automation\RunBlackVeil.ps1 -SelfTest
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
    [switch]$NoLaunch,
    [switch]$SelfTest,
    [switch]$SkipSelfTest
)
$ErrorActionPreference = "Stop"

$bvSyntaxValidator = Join-Path $PSScriptRoot "..\Validation\ValidatePowerShell.ps1"
if (Test-Path -LiteralPath $bvSyntaxValidator -PathType Leaf) {
    try {
        & $bvSyntaxValidator
        if ($LASTEXITCODE -ne 0) {
            Write-Host "[BV] Sintaxis PowerShell invalida (codigo $LASTEXITCODE). Abortando ANTES de importar modulos; corrige los errores de arriba." -ForegroundColor Red
            exit 2
        }
    } catch {
        Write-Host "[BV] No se pudo validar la sintaxis PowerShell: $($_.Exception.Message). Abortando." -ForegroundColor Red
        exit 2
    }
}

Import-Module (Join-Path $PSScriptRoot "BVVerticalSlice.Common.psm1") -Force

$runStartedAt = Get-Date
$root = Get-BVProjectRoot -Requested $ProjectRoot
$setupScript = Join-Path $PSScriptRoot "SetupVerticalSlice.ps1"
$diagScript = Join-Path $PSScriptRoot "DiagnoseBlackVeil.ps1"
$runnerTestScript = Join-Path $PSScriptRoot "TestProcessRunner.ps1"
$runStamp = Get-Date -Format "yyyyMMdd-HHmmss"
$runId = "BV-$runStamp-" + [Guid]::NewGuid().ToString("N").Substring(0, 8)
$env:BV_RUN_ID = $runId

$logsDir = Join-Path $root "Tools\Logs\vertical-slice"
New-Item -ItemType Directory -Force -Path $logsDir | Out-Null

$psExe = (Get-Command powershell -ErrorAction SilentlyContinue).Source
if (-not $psExe) { $psExe = Join-Path $PSHOME "powershell.exe" }

function Exit-WithProcessResult {
    param($Result, [string]$What)
    if ($null -ne $Result -and $Result.ExitCodeAvailable) {
        exit ([int]$Result.ExitCode)
    }
    $statusText = "ProcessExecutionFailed"
    if ($null -ne $Result) { $statusText = $Result.ExecutionStatus }
    Write-Host "[BV] $What termino SIN codigo de salida disponible ($statusText); se propaga 1 (desconocido nunca es exito)." -ForegroundColor Red
    exit 1
}

# ---- Modo -SelfTest: suite completa del ejecutor de procesos ----
if ($SelfTest) {
    if (-not (Test-Path -LiteralPath $runnerTestScript -PathType Leaf)) {
        Write-Host "[BV] Falta TestProcessRunner.ps1 junto a este script." -ForegroundColor Red
        exit 2
    }
    Write-Host "=== BLACK VEIL - Self-test del ejecutor de procesos (RunId $runId) ===" -ForegroundColor Cyan
    $selfOutLog = Join-Path $logsDir "run-selftest-${runStamp}.log"
    $selfErrLog = Join-Path $logsDir "run-selftest-${runStamp}.stderr.log"
    $selfRes = Invoke-BVExternalProcess -FilePath $psExe `
        -Arguments @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $runnerTestScript, "-ProjectRoot", $root) `
        -StdoutLogFile $selfOutLog `
        -StderrLogFile $selfErrLog `
        -Label "TestProcessRunner (completo)" -WorkingDirectory $root -TimeoutSeconds 1800
    # HOTFIX 014: mostrar el veredicto por prueba en esta misma consola,
    # leido del log ya capturado (no se toca el objeto de retorno del
    # ejecutor). Cada linea [NN/20] va seguida de su detalle indentado.
    Write-Host ""
    Write-Host "=== Resultados TestProcessRunner (veredicto por prueba) ===" -ForegroundColor Cyan
    if (Test-Path -LiteralPath $selfOutLog -PathType Leaf) {
        $selfLines = [System.IO.File]::ReadAllLines($selfOutLog, [System.Text.Encoding]::UTF8)
        $shownCount = 0
        for ($lineIndex = 0; $lineIndex -lt $selfLines.Count; $lineIndex++) {
            $selfLine = [string]$selfLines[$lineIndex]
            if ($selfLine -match '^\[\d{2}/20\]') {
                Write-Host $selfLine
                $shownCount++
                if ($lineIndex + 1 -lt $selfLines.Count -and ([string]$selfLines[$lineIndex + 1]) -match '^    ') {
                    Write-Host ([string]$selfLines[$lineIndex + 1])
                }
            } elseif ($selfLine -match '^TESTS=' -or $selfLine -match 'ARGUMENT_INDEX=') {
                Write-Host $selfLine
            }
        }
        if ($shownCount -eq 0) {
            Write-Host "[BV] (sin lineas de resultado en $selfOutLog; revisalo directamente)" -ForegroundColor Yellow
        }
    }
    Exit-WithProcessResult -Result $selfRes -What "TestProcessRunner"
}

# ---- Puerta rapida: valida el ejecutor cuando cambia su implementacion ----
if (-not $SkipSelfTest -and -not $DiagnoseOnly) {
    $statePath = Join-Path $root "Tools\Logs\process-runner-state.json"
    $fingerprint = Get-BVProcessRunnerFingerprint
    $cachedOk = $false
    if (Test-Path -LiteralPath $statePath -PathType Leaf) {
        try {
            $state = Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
            $cachedOk = ([string]$state.fingerprint -eq $fingerprint -and [string]$state.fast_result -eq "OK")
        } catch { $cachedOk = $false }
    }
    if (-not $cachedOk) {
        Write-Host "[BV] Huella del ejecutor nueva o sin validar; ejecutando fast self-test..." -ForegroundColor Yellow
        if (-not (Test-Path -LiteralPath $runnerTestScript -PathType Leaf)) {
            Write-Host "[BV] Falta TestProcessRunner.ps1; abortando antes del pipeline (usa -SkipSelfTest para omitir)." -ForegroundColor Red
            exit 2
        }
        $fastRes = Invoke-BVExternalProcess -FilePath $psExe `
            -Arguments @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $runnerTestScript, "-ProjectRoot", $root, "-Fast") `
            -StdoutLogFile (Join-Path $logsDir "run-selftest-fast-${runStamp}.log") `
            -StderrLogFile (Join-Path $logsDir "run-selftest-fast-${runStamp}.stderr.log") `
            -Label "TestProcessRunner (fast)" -WorkingDirectory $root -TimeoutSeconds 900
        if (-not (Test-BVProcessSucceeded -Result $fastRes)) {
            Write-Host "[BV] Fast self-test del ejecutor FALLIDO: $(Format-BVProcessOutcome -Result $fastRes). No se ejecuta el pipeline con un ejecutor no fiable." -ForegroundColor Red
            Write-Host "[BV] Log: $($fastRes.StdOutPath)"
            Exit-WithProcessResult -Result $fastRes -What "Fast self-test"
        }
        @{
            fingerprint = $fingerprint
            tested_at = (Get-Date).ToString("o")
            fast_result = "OK"
            fast_exit_code = $fastRes.ExitCode
        } | ConvertTo-Json | Set-Content -LiteralPath $statePath -Encoding UTF8
        Write-Host "[BV] Fast self-test OK. Huella guardada en $statePath"
    }
}

if ($DiagnoseOnly) {
    if (-not (Test-Path -LiteralPath $diagScript -PathType Leaf)) {
        Write-Host "[BV] Falta DiagnoseBlackVeil.ps1" -ForegroundColor Red
        exit 2
    }
    $diagStamp = Get-Date -Format "yyyyMMdd-HHmmss"
    $diagOut = Join-Path $logsDir "run-diagnose-${diagStamp}.log"
    $diagErr = Join-Path $logsDir "run-diagnose-${diagStamp}.stderr.log"
    $diagRes = Invoke-BVExternalProcess -FilePath $psExe `
        -Arguments @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $diagScript, "-ProjectRoot", $root,
            "-RunId", $runId, "-NoClipboard") `
        -StdoutLogFile $diagOut `
        -StderrLogFile $diagErr `
        -Label "DiagnoseBlackVeil" -TimeoutSeconds 300
    Exit-WithProcessResult -Result $diagRes -What "DiagnoseBlackVeil"
}

$setupArgs = @(
    "-NoProfile", "-ExecutionPolicy", "Bypass",
    "-File", $setupScript,
    "-ProjectRoot", $root,
    "-MaxDownloadGB", [string]$MaxDownloadGB,
    "-RunId", $runId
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
Write-Host "RunId: $runId"
Write-Host "Proyecto: $root"
$setupRes = Invoke-BVExternalProcess -FilePath $psExe -Arguments $setupArgs `
    -StdoutLogFile (Join-Path $logsDir "run-blackveil-${runStamp}.log") `
    -StderrLogFile (Join-Path $logsDir "run-blackveil-${runStamp}.stderr.log") `
    -Label "SetupVerticalSlice (fases)" -WorkingDirectory $root

$pipelineCode = $null
if ($setupRes.ExitCodeAvailable) { $pipelineCode = [int]$setupRes.ExitCode }
$exitToPropagate = 1
if ($null -ne $pipelineCode) { $exitToPropagate = $pipelineCode }

if ($null -ne $pipelineCode -and $pipelineCode -eq 0) {
    Write-Host "[BV] Pipeline completado OK (PipelineExitCode=0, RunId=$runId)" -ForegroundColor Green
    exit 0
}

Write-Host ""
Write-Host "[BV] El pipeline FALLO: PipelineExitCode=$(if ($null -eq $pipelineCode) { 'UNAVAILABLE' } else { $pipelineCode }) ExecutionStatus=$($setupRes.ExecutionStatus) (RunId=$runId)" -ForegroundColor Red

# El diagnostico nunca sustituye al codigo del pipeline.
$diagnosticExitText = "UNAVAILABLE"
$diagTxt = Join-Path $root "Tools\Logs\BV_LastDiagnostic.txt"
$diagJson = Join-Path $root "Tools\Logs\BV_LastDiagnostic.json"
$diagFresh = $false
if (Test-Path -LiteralPath $diagJson -PathType Leaf) {
    $diagFresh = ((Get-Item -LiteralPath $diagJson).LastWriteTime -ge $runStartedAt.AddSeconds(-120))
}
if ($diagFresh -and (Test-Path -LiteralPath $diagTxt -PathType Leaf)) {
    Write-Host "[BV] Diagnostico de esta corrida (generado por Setup):"
    Get-Content -LiteralPath $diagTxt | Select-Object -First 40
    try {
        $diagData = Get-Content -LiteralPath $diagJson -Raw | ConvertFrom-Json
        if ($null -ne $diagData.diagnostic_exit_code) { $diagnosticExitText = [string]$diagData.diagnostic_exit_code }
        Write-Host "[BV] NativeExitCode=$($diagData.native_exit_code) PipelineExitCode=$($diagData.pipeline_exit_code) DiagnosticExitCode=$diagnosticExitText FaseFallida=$($diagData.failed_stage)"
    } catch { }
} else {
    Write-Host "[BV] Generando diagnostico..." -ForegroundColor Yellow
    $diagArgs = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $diagScript, "-ProjectRoot", $root,
        "-RunId", $runId, "-NoClipboard", "-FailedStage", "Pipeline",
        "-PipelineExitCode", [string]$exitToPropagate)
    if ($null -ne $pipelineCode) { $diagArgs += @("-NativeExitCode", [string]$pipelineCode) }
    if ($setupRes.ExecutionStatus) { $diagArgs += @("-ExecutionStatus", [string]$setupRes.ExecutionStatus) }
    $diagRes2 = Invoke-BVExternalProcess -FilePath $psExe `
        -Arguments $diagArgs `
        -StdoutLogFile (Join-Path $logsDir "run-diagnose-fail-${runStamp}.log") `
        -StderrLogFile (Join-Path $logsDir "run-diagnose-fail-${runStamp}.stderr.log") `
        -Label "DiagnoseBlackVeil (tras fallo)" -TimeoutSeconds 300
    if ($diagRes2.ExitCodeAvailable) { $diagnosticExitText = [string]$diagRes2.ExitCode }
    Write-Host "[BV] Diagnostico: $diagTxt (DiagnosticExitCode=$diagnosticExitText; PipelineExitCode=$exitToPropagate se conserva)"
    if (Test-Path -LiteralPath $diagTxt -PathType Leaf) {
        Get-Content -LiteralPath $diagTxt | Select-Object -First 40
    }
}
Write-Host ""
Write-Host "Siguiente paso habitual: corrije segun el diagnostico y repite el mismo comando (Resume continua donde fallo; las fases validas no se repiten)." -ForegroundColor Cyan
exit $exitToPropagate
