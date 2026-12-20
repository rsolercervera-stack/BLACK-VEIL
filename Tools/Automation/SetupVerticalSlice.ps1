#Requires -Version 5.1
<#
.SYNOPSIS
  Orquestador por fases del vertical slice de BLACK VEIL (session 003).
  Fases: 01 Environment, 02 Backup, 03 StaticValidation, 04 ResolveAssets,
  05 DownloadAssets, 06 ProceduralTextures, 07 ProceduralAudio, 08 Build,
  09 ImportTextures, 10 GenerateMaterials, 11 ImportAudio,
  12 GenerateTrainingRange, 13 ConfigurePlayer, 14 ConfigureCharacters,
  15 VerifyAssets, 16 VerifyMap, 17 AutomationTests, 18 Launch.
  -Resume reutiliza fases con entradas/salidas validas (huellas SHA256).
  -FromStage/-OnlyStage continuan desde una fase. -Repair fuerza las fases
  de importacion/materiales/rango/personajes. Si una fase falla se genera
  automaticamente Tools\Logs\BV_LastDiagnostic.txt. Nunca mata el editor.
.EXAMPLE
  powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\SetupVerticalSlice.ps1 -Resume -Launch
.EXAMPLE
  .\Tools\Automation\SetupVerticalSlice.ps1 -FromStage GenerateTrainingRange -Repair
#>
param(
    [string]$EngineRoot = "",
    [string]$ProjectRoot = "",
    [double]$MaxDownloadGB = 5.0,
    [string]$FromStage = "",
    [string]$OnlyStage = "",
    [switch]$DryRun,
    [switch]$Offline,
    [switch]$SkipDownloads,
    [switch]$SkipBuild,
    [switch]$SkipTests,
    [switch]$VerifyOnly,
    [switch]$Resume,
    [switch]$Repair,
    [switch]$DiagnoseOnly,
    [switch]$Launch,
    [string]$RunId = ""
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

$root = Get-BVProjectRoot -Requested $ProjectRoot
$uproject = Join-Path $root "BlackVeil.uproject"
$logsDir = Join-Path $root "Tools\Logs\vertical-slice"
New-Item -ItemType Directory -Force -Path $logsDir | Out-Null
$runStamp = Get-Date -Format "yyyyMMdd-HHmmss"
if (-not $RunId) { $RunId = "BV-$runStamp-" + [Guid]::NewGuid().ToString("N").Substring(0, 8) }
$runId = $RunId
$env:BV_RUN_ID = $runId
$statePath = Join-Path $logsDir "stage-state.json"
$diagnosticTxt = Join-Path $root "Tools\Logs\BV_LastDiagnostic.txt"

$script:engine = ""
$script:python = $null
$script:cacheDir = Get-BVAssetCacheDir -ProjectRoot $root
$script:assetsResult = "not-run"
$script:buildResult = "not-run"
$script:testsResult = "not-run"
$script:backupPath = ""
$script:failedStageId = ""
$script:failedNativeExit = $null
$script:failedExecStatus = ""
$script:failedStageLogs = $null
$script:diagnosticExit = $null
$script:diagnosticExecStatus = "no-run"

$report = [ordered]@{
    date = (Get-Date).ToString("o")
    project_version = Get-BVProjectVersion -ProjectRoot $root
    git_commit = Get-BVGitCommit -ProjectRoot $root
    engine_version = ""
    engine_path = ""
    result = "failed"
    phases = @()
    build_result = "not-run"
    tests_result = "not-run"
    assets_result = "not-run"
    backup_path = ""
    logs_path = $logsDir
    report_json = ""
    diagnostic_path = $diagnosticTxt
    stage_state_path = $statePath
    next_step = ""
    run_id = $runId
    run_stamp = $runStamp
    pipeline_exit_code = $null
    failed_stage = ""
    failed_native_exit_code = $null
    failed_execution_status = ""
    diagnostic_exit_code = $null
    diagnostic_execution_status = "no-run"
}

$STAGES = @(
    @{ Num = 1;  Id = "Environment";           Title = "Detectando Unreal Engine y herramientas" },
    @{ Num = 2;  Id = "Backup";                Title = "Copia de seguridad del contenido" },
    @{ Num = 3;  Id = "StaticValidation";      Title = "Validando proyecto (estatico)" },
    @{ Num = 4;  Id = "ResolveAssets";         Title = "Resolviendo texturas CC0 (API PolyHaven)" },
    @{ Num = 5;  Id = "DownloadAssets";        Title = "Descargando / reutilizando cache CC0" },
    @{ Num = 6;  Id = "ProceduralTextures";    Title = "Generando texturas procedurales (fallback)" },
    @{ Num = 7;  Id = "ProceduralAudio";       Title = "Generando audio procedural (fallback)" },
    @{ Num = 8;  Id = "Build";                 Title = "Compilando BlackVeilEditor" },
    @{ Num = 9;  Id = "ImportTextures";        Title = "Importando texturas reales PolyHaven" },
    @{ Num = 10; Id = "GenerateMaterials";     Title = "Generando materiales MI_BV" },
    @{ Num = 11; Id = "ImportAudio";           Title = "Importando audio y asignandolo a armas" },
    @{ Num = 12; Id = "GenerateTrainingRange"; Title = "Generando/verificando L_TrainingRange" },
    @{ Num = 13; Id = "ConfigurePlayer";       Title = "Configurando jugador (loadout real)" },
    @{ Num = 14; Id = "ConfigureCharacters";   Title = "Configurando personajes de prueba" },
    @{ Num = 15; Id = "VerifyAssets";          Title = "Verificando assets en instancia independiente" },
    @{ Num = 16; Id = "VerifyMap";            Title = "Auditando el campo de entrenamiento" },
    @{ Num = 17; Id = "AutomationTests";       Title = "Ejecutando pruebas Unreal" },
    @{ Num = 18; Id = "Launch";                Title = "Abriendo el editor en el campo" }
)
$TOTAL_STAGES = $STAGES.Count
$REPAIR_FORCED = @("ImportTextures", "GenerateMaterials", "GenerateTrainingRange", "ConfigureCharacters")
$RESUMABLE = @("ResolveAssets", "DownloadAssets", "ProceduralTextures", "ProceduralAudio", "Build",
               "ImportTextures", "GenerateMaterials", "ImportAudio", "GenerateTrainingRange",
               "ConfigurePlayer", "ConfigureCharacters")

function Normalize-BVStageKey {
    param([string]$Value)
    if ($null -eq $Value) { return "" }
    return (($Value.ToLowerInvariant()) -replace "[^a-z0-9]", "")
}

function Resolve-BVStageNumber {
    param([string]$Value)
    if (-not $Value) { return 0 }
    $trimmed = $Value.Trim()
    $leading = ""
    if ($trimmed -match "^(\d+)") { $leading = $Matches[1] }
    $key = Normalize-BVStageKey -Value $trimmed
    foreach ($stage in $STAGES) {
        if ($leading -ne "" -and [int]$leading -eq [int]$stage.Num) { return [int]$stage.Num }
        $stageKeyNum = "{0:D2}" -f [int]$stage.Num
        $stageKeyFull = "{0:D2}{1}" -f [int]$stage.Num, [string]$stage.Id
        if ($key -eq (Normalize-BVStageKey -Value ([string]$stage.Num)) -or
            $key -eq (Normalize-BVStageKey -Value ([string]$stage.Id)) -or
            $key -eq (Normalize-BVStageKey -Value $stageKeyNum) -or
            $key -eq (Normalize-BVStageKey -Value $stageKeyFull)) {
            return [int]$stage.Num
        }
    }
    if ($leading -ne "") { return [int]$leading }
    return -1
}

$fromNum = Resolve-BVStageNumber -Value $FromStage
$onlyNum = Resolve-BVStageNumber -Value $OnlyStage
if ($fromNum -eq -1) { Write-Host "[BV] -FromStage no reconocido: $FromStage" -ForegroundColor Red; exit 2 }
if ($onlyNum -eq -1) { Write-Host "[BV] -OnlyStage no reconocido: $OnlyStage" -ForegroundColor Red; exit 2 }

function Test-BVStageSelected {
    param([int]$Num)
    if ($VerifyOnly) {
        if ($Num -eq 1) { return $true }
        if ($Num -in @(3, 15, 16, 17)) { return $true }
        if ($Launch -and $Num -eq 18) { return $true }
        return $false
    }
    if ($onlyNum -gt 0) {
        if ($Num -eq 1 -or $Num -eq $onlyNum) { return $true }
        return $false
    }
    if ($fromNum -gt 0 -and $Num -lt $fromNum -and $Num -ne 1) { return $false }
    return $true
}

# ---- estado de fases (resume) ----
function Read-BVStageStateLocal {
    $state = @{ version = 1; updated = ""; stages = @{} }
    $raw = Read-BVStageState -Path $statePath
    if ($null -ne $raw -and $raw.stages) {
        foreach ($prop in $raw.stages.PSObject.Properties) {
            $value = $prop.Value
            $state.stages[$prop.Name] = @{
                status = [string]$value.status
                fingerprint = [string]$value.fingerprint
                detail = [string]$value.detail
                finished = [string]$value.finished
            }
        }
        $state.updated = [string]$raw.updated
    }
    return $state
}
$script:stageState = Read-BVStageStateLocal

function Save-BVStageStateLocal {
    $script:stageState.updated = (Get-Date).ToString("o")
    Save-BVStageState -Path $statePath -State $script:stageState
}

function Get-BVStageFingerprint {
    param([string]$Id)
    $paths = @()
    switch ($Id) {
        "Environment" { $paths = @("BlackVeil.uproject", "Config\DefaultEngine.ini") }
        "StaticValidation" { $paths = @("Tools\Validation\validate_project.py") }
        "ResolveAssets" { $paths = @("Tools\Assets\asset_manifest.json", "Tools\Assets\resolve_assets.py") }
        "DownloadAssets" { $paths = @("Tools\Assets\asset_manifest.json", "Tools\Assets\download_assets.py", "Tools\Assets\cache\resolved.json") }
        "ProceduralTextures" { $paths = @("Tools\Assets\generate_procedural_textures.py") }
        "ProceduralAudio" { $paths = @("Tools\Audio\generate_provisional_audio.py") }
        "Build" {
            $paths = @("Source\BlackVeil\BlackVeil.Build.cs", "Source\BlackVeilEditor\BlackVeilEditor.Build.cs")
            $latest = Get-ChildItem -LiteralPath (Join-Path $root "Source") -Recurse -File -ErrorAction SilentlyContinue |
                Where-Object { $_.Extension -in @(".cpp", ".h", ".cs", ".hpp") } |
                Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1
            if ($latest) { $paths += $latest.FullName.Substring($root.Length).TrimStart("\") }
        }
        "ImportTextures" { $paths = @("Tools\Editor\bv_import_textures.py", "Tools\Assets\asset_manifest.json", "Tools\Assets\cache\resolved.json") }
        "GenerateMaterials" { $paths = @("Tools\Editor\bv_generate_materials.py", "Saved\BVTextureReport.json") }
        "ImportAudio" { $paths = @("Tools\Editor\bv_import_audio.py") }
        "GenerateTrainingRange" { $paths = @("Tools\Editor\bv_generate_training_range.py") }
        "ConfigurePlayer" { $paths = @("Tools\Editor\bv_configure_vertical_slice.py") }
        "ConfigureCharacters" { $paths = @("Tools\Editor\bv_configure_characters.py") }
        default { $paths = @() }
    }
    if ($Id -eq "ImportAudio") {
        $wavDir = Join-Path $root "Tools\Audio\Generated"
        if (Test-Path -LiteralPath $wavDir -PathType Container) {
            foreach ($wav in (Get-ChildItem -LiteralPath $wavDir -File -Filter "*.wav" -ErrorAction SilentlyContinue)) {
                $paths += $wav.FullName.Substring($root.Length).TrimStart("\")
            }
        }
    }
    return Get-BVFingerprint -ProjectRoot $root -RelativePaths $paths
}

function Get-BVImageCount {
    param([string]$Dir)
    if (-not (Test-Path -LiteralPath $Dir -PathType Container)) { return 0 }
    return @(Get-ChildItem -LiteralPath $Dir -Recurse -File -ErrorAction SilentlyContinue |
        Where-Object { $_.Extension -in @(".jpg", ".jpeg", ".png") }).Count
}

function Test-BVReportFresh {
    param([string]$ReportRelative, [string]$ScriptRelative)
    $reportFull = Join-Path $root $ReportRelative
    if (-not (Test-Path -LiteralPath $reportFull -PathType Leaf)) { return $false }
    try {
        $payload = Get-Content -LiteralPath $reportFull -Raw | ConvertFrom-Json
        $current = Get-BVFileSha256 -Path (Join-Path $root $ScriptRelative)
        return ([string]$payload.script_sha256 -eq $current -and $current -ne "")
    } catch { return $false }
}

function Test-BVStageFresh {
    param([string]$Id)
    try {
        switch ($Id) {
            "ResolveAssets" {
                $resolvedPath = Join-Path $root "Tools\Assets\cache\resolved.json"
                if (-not (Test-Path -LiteralPath $resolvedPath -PathType Leaf)) { return $false }
                $payload = Get-Content -LiteralPath $resolvedPath -Raw | ConvertFrom-Json
                return (@($payload.entries).Count -ge 12)
            }
            "DownloadAssets" {
                $staged = Get-BVImageCount -Dir (Join-Path $root "Tools\Assets\Downloads")
                $cached = Get-BVImageCount -Dir $script:cacheDir
                return ($staged -gt 0 -or $cached -eq 0)
            }
            "ProceduralTextures" {
                return ((Get-BVImageCount -Dir (Join-Path $root "Tools\Assets\Generated\Textures")) -ge 12)
            }
            "ProceduralAudio" {
                $wavDir = Join-Path $root "Tools\Audio\Generated"
                if (-not (Test-Path -LiteralPath $wavDir -PathType Container)) { return $false }
                return (@(Get-ChildItem -LiteralPath $wavDir -File -Filter "*.wav").Count -ge 6)
            }
            "Build" {
                $dll = Join-Path $root "Binaries\Win64\UnrealEditor-BlackVeil.dll"
                if (-not (Test-Path -LiteralPath $dll -PathType Leaf)) { return $false }
                $dllTime = (Get-Item -LiteralPath $dll).LastWriteTimeUtc
                $latest = Get-ChildItem -LiteralPath (Join-Path $root "Source") -Recurse -File -ErrorAction SilentlyContinue |
                    Where-Object { $_.Extension -in @(".cpp", ".h", ".cs", ".hpp") } |
                    Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1
                if ($latest -and $latest.LastWriteTimeUtc -gt $dllTime) { return $false }
                return $true
            }
            "ImportTextures" {
                if (-not (Test-BVReportFresh -ReportRelative "Saved\BVTextureReport.json" -ScriptRelative "Tools\Editor\bv_import_textures.py")) { return $false }
                $payload = Get-Content -LiteralPath (Join-Path $root "Saved\BVTextureReport.json") -Raw | ConvertFrom-Json
                $ph = @(Get-ChildItem -LiteralPath (Join-Path $root "Content\BlackVeil\Textures") -File -Filter "T_BV_PH_*.uasset" -ErrorAction SilentlyContinue).Count
                if ([int]$payload.real_count -gt 0 -and $ph -lt [int]$payload.real_count) { return $false }
                if ((Get-BVImageCount -Dir $script:cacheDir) -gt 0 -and [int]$payload.real_count -eq 0) { return $false }
                return $true
            }
            "GenerateMaterials" {
                if (-not (Test-BVReportFresh -ReportRelative "Saved\BVMaterialReport.json" -ScriptRelative "Tools\Editor\bv_generate_materials.py")) { return $false }
                return (Test-Path -LiteralPath (Join-Path $root "Content\BlackVeil\Materials\Instances\MI_BV_Fabric.uasset") -PathType Leaf)
            }
            "ImportAudio" {
                if (-not (Test-BVReportFresh -ReportRelative "Saved\BVAudioReport.json" -ScriptRelative "Tools\Editor\bv_import_audio.py")) { return $false }
                return (@(Get-ChildItem -LiteralPath (Join-Path $root "Content\BlackVeil\Audio") -File -Filter "S_*.uasset" -ErrorAction SilentlyContinue).Count -ge 6)
            }
            "GenerateTrainingRange" {
                if (-not (Test-BVReportFresh -ReportRelative "Saved\BVTrainingRangeReport.json" -ScriptRelative "Tools\Editor\bv_generate_training_range.py")) { return $false }
                $payload = Get-Content -LiteralPath (Join-Path $root "Saved\BVTrainingRangeReport.json") -Raw | ConvertFrom-Json
                return ([string]$payload.status -eq "ok")
            }
            "ConfigurePlayer" {
                return (Test-BVReportFresh -ReportRelative "Saved\BVConfigureReport.json" -ScriptRelative "Tools\Editor\bv_configure_vertical_slice.py")
            }
            "ConfigureCharacters" {
                if (-not (Test-BVReportFresh -ReportRelative "Saved\BVCharacterConfigReport.json" -ScriptRelative "Tools\Editor\bv_configure_characters.py")) { return $false }
                $payload = Get-Content -LiteralPath (Join-Path $root "Saved\BVCharacterConfigReport.json") -Raw | ConvertFrom-Json
                return ([string]$payload.status -in @("skeletal", "proxy_only"))
            }
            default { return $false }
        }
    } catch { return $false }
    return $false
}

function Add-PhaseRecord {
    param([string]$Id)
    $record = New-BVPhaseRecord -Name $Id
    $report.phases = @($report.phases) + $record
    return $record
}

function Assert-BVProcOk {
    <# Fails the current stage unless the executor result is a real success
       (started, completed, exit code available and 0, no timeout). Stashes
       the native code/status/log paths for the report and the diagnostic. #>
    param($Result, [string]$What)
    if ($null -eq $Result) {
        $script:failedExecStatus = "ProcessExecutionFailed"
        throw "$What sin objeto de resultado del ejecutor (inesperado)"
    }
    if (-not (Test-BVProcessSucceeded -Result $Result)) {
        $script:failedNativeExit = $Result.ExitCode
        $script:failedExecStatus = $Result.ExecutionStatus
        $script:failedStageLogs = @{ stdout = $Result.StdOutPath; stderr = $Result.StdErrPath }
        throw "$What fallo: $(Format-BVProcessOutcome -Result $Result); stdout=$($Result.StdOutPath); stderr=$($Result.StdErrPath); $($Result.ErrorMessage)"
    }
}

function Get-BVReportOrThrow {
    param([string]$Relative, [string]$What)
    $full = Join-Path $root $Relative
    if (-not (Test-Path -LiteralPath $full -PathType Leaf)) {
        $script:failedExecStatus = "OutputValidationFailed"
        throw "${What}: falta el informe $Relative (el proceso termino sin escribirlo)"
    }
    try { return (Get-Content -LiteralPath $full -Raw | ConvertFrom-Json) }
    catch {
        $script:failedExecStatus = "OutputValidationFailed"
        throw "${What}: informe $Relative ilegible: $($_.Exception.Message)"
    }
}

function Assert-BVReportCondition {
    param([bool]$Ok, [string]$Message, $NativeCode)
    if (-not $Ok) {
        $script:failedExecStatus = "OutputValidationFailed"
        $script:failedNativeExit = $NativeCode
        throw $Message
    }
}

function Stop-WithReport {
    param([int]$Code, [string]$NextStep)
    $report.next_step = $NextStep
    $report.result = "failed (pipeline codigo $Code)"
    $report.pipeline_exit_code = $Code
    $report.failed_stage = $script:failedStageId
    $report.failed_native_exit_code = $script:failedNativeExit
    $report.failed_execution_status = $script:failedExecStatus
    $report.build_result = $script:buildResult
    $report.tests_result = $script:testsResult
    $report.assets_result = $script:assetsResult
    $report.backup_path = $script:backupPath

    # El diagnostico recibe punteros EXACTOS y nunca sustituye el codigo del
    # pipeline: DiagnosticExitCode viaja separado en el informe.
    $diagScript = Join-Path $PSScriptRoot "DiagnoseBlackVeil.ps1"
    if ((Test-Path -LiteralPath $diagScript -PathType Leaf) -and -not $DiagnoseOnly) {
        Write-Host "[BV] Generando diagnostico automatico..." -ForegroundColor Yellow
        $psExe = (Get-Command powershell -ErrorAction SilentlyContinue).Source
        if (-not $psExe) { $psExe = Join-Path $PSHOME "powershell.exe" }
        $diagArgs = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $diagScript,
            "-ProjectRoot", $root, "-NoClipboard", "-RunId", $runId,
            "-FailedStage", [string]$script:failedStageId,
            "-PipelineExitCode", [string]$Code,
            "-NextStep", $NextStep)
        if ($null -ne $script:failedNativeExit) { $diagArgs += @("-NativeExitCode", [string]$script:failedNativeExit) }
        if ($script:failedExecStatus) { $diagArgs += @("-ExecutionStatus", [string]$script:failedExecStatus) }
        if ($null -ne $script:failedStageLogs) {
            $diagArgs += @("-StageLog", [string]$script:failedStageLogs["stdout"],
                           "-StageErrLog", [string]$script:failedStageLogs["stderr"])
            $absCandidate = (Get-BVLogStem -LogFile ([string]$script:failedStageLogs["stdout"])) + ".abs.log"
            if (Test-Path -LiteralPath $absCandidate -PathType Leaf) { $diagArgs += @("-AbsLog", $absCandidate) }
        }
        try {
            $diagRes = Invoke-BVExternalProcess -FilePath $psExe -Arguments $diagArgs `
                -StdoutLogFile (Join-Path $logsDir "diagnose-${runStamp}.log") `
                -StderrLogFile (Join-Path $logsDir "diagnose-${runStamp}.stderr.log") `
                -Label "DiagnoseBlackVeil" -TimeoutSeconds 300
            $script:diagnosticExit = $diagRes.ExitCode
            $script:diagnosticExecStatus = $diagRes.ExecutionStatus
            Write-Host "[BV] Diagnostico: $diagnosticTxt (DiagnosticExitCode=$($diagRes.ExitCode) $($diagRes.ExecutionStatus))" -ForegroundColor Cyan
        } catch {
            $script:diagnosticExecStatus = "ProcessExecutionFailed"
            Write-Host "[BV] No se pudo generar el diagnostico: $($_.Exception.Message) (el codigo del pipeline sigue siendo $Code)" -ForegroundColor Yellow
        }
    }
    $report.diagnostic_exit_code = $script:diagnosticExit
    $report.diagnostic_execution_status = $script:diagnosticExecStatus
    Write-BVReport -ProjectRoot $root -Data $report -Tag "vertical-slice" | Out-Null
    exit $Code
}

function Invoke-BVStage {
    param(
        [hashtable]$Stage,
        [scriptblock]$Body
    )
    $num = [int]$Stage.Num
    $id = [string]$Stage.Id
    $record = Add-PhaseRecord -Id $id
    $prefix = "[{0:D2}/{1}] {2}" -f $num, $TOTAL_STAGES, $id
    if (-not (Test-BVStageSelected -Num $num)) {
        $record.status = "skipped"
        $record.detail = "fuera de la seleccion (FromStage/OnlyStage/VerifyOnly)"
        Write-Host "$prefix ... SKIPPED" -ForegroundColor DarkGray
        return $record
    }
    if ($DryRun -and $id -ne "Environment") {
        $record.status = "skipped"
        $record.detail = "DryRun"
        Write-Host "$prefix ... SKIPPED (DryRun)" -ForegroundColor DarkGray
        return $record
    }
    $forced = ($Repair -and ($id -in $REPAIR_FORCED))
    if ($Resume -and -not $forced -and ($id -in $RESUMABLE)) {
        $previous = $script:stageState.stages[$id]
        if ($null -ne $previous -and $previous.status -eq "ok") {
            $currentFp = Get-BVStageFingerprint -Id $id
            if ($currentFp -eq $previous.fingerprint -and (Test-BVStageFresh -Id $id)) {
                $record.status = "ok"
                $record.detail = "Resume-skip: entradas validas (sin repetir)"
                Write-Host "$prefix ... OK (resume-skip)" -ForegroundColor Green
                return $record
            }
        }
    }
    $script:failedNativeExit = $null
    $script:failedExecStatus = ""
    $script:failedStageLogs = $null
    Write-Host ""
    Write-Host "$prefix ... RUNNING" -ForegroundColor Cyan
    Invoke-BVPhase -Record $record -Body $Body -DisplayName $prefix | Out-Null
    if ($record.detail -like "SKIPPED:*") {
        $record.status = "skipped"
        $record.detail = $record.detail.Substring(8)
        Write-Host "$prefix ... SKIPPED ($($record.detail))" -ForegroundColor DarkGray
        return $record
    }
    if ($record.status -eq "ok") {
        Write-Host "$prefix ... OK ($($record.duration_s)s)" -ForegroundColor Green
        if ($record.detail) { Write-Host "    $($record.detail)" -ForegroundColor DarkGray }
        if ($id -in $RESUMABLE) {
            $script:stageState.stages[$id] = @{
                status = "ok"
                fingerprint = (Get-BVStageFingerprint -Id $id)
                detail = [string]$record.detail
                finished = (Get-Date).ToString("o")
            }
            Save-BVStageStateLocal
        }
    } else {
        $record.native_exit_code = $script:failedNativeExit
        $record.execution_status = $script:failedExecStatus
        $script:failedStageId = $id
        $codeText = "UNAVAILABLE"
        if ($null -ne $script:failedNativeExit) { $codeText = [string]$script:failedNativeExit }
        Write-Host "$prefix ... FAILED (native=$codeText $($script:failedExecStatus)) ($($record.duration_s)s)" -ForegroundColor Red
    }
    return $record
}

function Assert-StageOk {
    param([hashtable]$Record, [int]$Code, [string]$NextStep)
    if ($Record.status -ne "ok" -and $Record.status -ne "skipped") {
        Stop-WithReport -Code $Code -NextStep $NextStep
    }
}

function New-BVRunLog {
    param([string]$Stem)
    $logName = "{0}-{1}.log" -f $Stem, $runStamp
    return (Join-Path $logsDir $logName)
}

function Copy-BVResolvedToDownloads {
    $assetsDir = Join-Path $root "Tools\Assets"
    $resolvedPath = Join-Path $assetsDir "cache\resolved.json"
    $downloadsRoot = Join-Path $assetsDir "Downloads"
    $copied = 0
    if (Test-Path -LiteralPath $resolvedPath -PathType Leaf) {
        try {
            $resolved = Get-Content -LiteralPath $resolvedPath -Raw | ConvertFrom-Json
            foreach ($entry in @($resolved.entries)) {
                $destEntry = Join-Path $downloadsRoot ([string]$entry.id)
                New-Item -ItemType Directory -Force -Path $destEntry | Out-Null
                if ($entry.files) {
                    foreach ($prop in $entry.files.PSObject.Properties) {
                        $srcFile = Join-Path $script:cacheDir (Join-Path ([string]$entry.resolved_id) ([string]$prop.Value.filename))
                        if (Test-Path -LiteralPath $srcFile -PathType Leaf) {
                            Copy-Item -LiteralPath $srcFile -Destination $destEntry -Force
                            $copied += 1
                        }
                    }
                }
            }
        } catch {
            Write-Host "[BV] Aviso: staging desde resolved.json: $($_.Exception.Message)" -ForegroundColor Yellow
        }
    }
    if (Test-Path -LiteralPath $script:cacheDir -PathType Container) {
        foreach ($sub in (Get-ChildItem -LiteralPath $script:cacheDir -Directory -ErrorAction SilentlyContinue)) {
            $destEntry = Join-Path $downloadsRoot $sub.Name
            New-Item -ItemType Directory -Force -Path $destEntry | Out-Null
            foreach ($img in (Get-ChildItem -LiteralPath $sub.FullName -File -ErrorAction SilentlyContinue |
                Where-Object { $_.Extension -in @(".jpg", ".jpeg", ".png") })) {
                Copy-Item -LiteralPath $img.FullName -Destination $destEntry -Force
                $copied += 1
            }
        }
    }
    return $copied
}

# ---- DiagnoseOnly (sin tocar el proyecto salvo logs de diagnostico) ----
if ($DiagnoseOnly) {
    $diagScript = Join-Path $PSScriptRoot "DiagnoseBlackVeil.ps1"
    if (-not (Test-Path -LiteralPath $diagScript -PathType Leaf)) {
        Write-Host "[BV] Falta DiagnoseBlackVeil.ps1" -ForegroundColor Red
        exit 2
    }
    $psExe = (Get-Command powershell -ErrorAction SilentlyContinue).Source
    if (-not $psExe) { $psExe = Join-Path $PSHOME "powershell.exe" }
    $diagRes = Invoke-BVExternalProcess -FilePath $psExe `
        -Arguments @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $diagScript, "-ProjectRoot", $root,
            "-RunId", $runId, "-NoClipboard") `
        -StdoutLogFile (Join-Path $logsDir "diagnose-only-${runStamp}.log") `
        -StderrLogFile (Join-Path $logsDir "diagnose-only-${runStamp}.stderr.log") `
        -Label "DiagnoseBlackVeil" -TimeoutSeconds 300
    if ($diagRes.ExitCodeAvailable) { exit ([int]$diagRes.ExitCode) }
    Write-Host "[BV] DiagnoseBlackVeil sin codigo de salida disponible ($($diagRes.ExecutionStatus)); se propaga 1 (desconocido nunca es 0)." -ForegroundColor Red
    exit 1
}

Write-Host "=== BLACK VEIL - Setup vertical slice (session 003, fases) ===" -ForegroundColor Cyan
Write-Host "RunId: $runId"
Write-Host "Proyecto: $root"
Write-Host "Cache de assets: $script:cacheDir"
if ($DryRun) { Write-Host "MODO DryRun" -ForegroundColor Yellow }
if ($Offline) { Write-Host "MODO Offline (sin descargas; cache local + procedurales)" -ForegroundColor Yellow }
if ($Resume) { Write-Host "MODO Resume (se omiten fases validas ya completadas)" -ForegroundColor Yellow }
if ($Repair) { Write-Host "MODO Repair (se fuerzan importacion/materiales/rango/personajes)" -ForegroundColor Yellow }

# ================= 01 Environment =================
$recEnv = Invoke-BVStage $STAGES[0] {
    if (-not (Test-Path -LiteralPath $uproject -PathType Leaf)) {
        throw "No se encuentra BlackVeil.uproject en $root"
    }
    $running = Test-BVEditorRunning
    if ($running.Count -gt 0 -and -not $DryRun) {
        throw "EDITOR_ABIERTO: cierra Unreal Editor y vuelve a ejecutar (procesos: $($running -join ', ')). No se mata ningun proceso."
    }
    if ($running.Count -gt 0) { Write-Host "[BV] Aviso DryRun: editor abierto detectado." -ForegroundColor Yellow }
    $script:engine = Find-BVEngineRoot -Requested $EngineRoot
    if (-not $script:engine) { throw "No se encontro Unreal Engine 5.4.x. Usa -EngineRoot o instala UE 5.4.4." }
    $report.engine_path = $script:engine
    $report.engine_version = Get-BVEngineVersion -EngineRoot $script:engine
    $freeGB = Get-BVFreeGB -Path $root
    if ($freeGB -ge 0 -and $freeGB -lt 30) {
        throw "Espacio libre insuficiente: ${freeGB} GB (minimo 30 GB, preferido >40 GB)."
    }
    $script:python = Find-BVPython -EngineRoot $script:engine
    if (-not $script:python) { throw "No se encontro Python (sistema ni bundled de UE)." }
    $gitCmd = Get-Command git -ErrorAction SilentlyContinue
    if (-not $gitCmd) { Write-Host "[BV] Aviso: git no encontrado." -ForegroundColor Yellow }
    else {
        $lfsLog = Join-Path $logsDir "01-git-lfs-${runStamp}.log"
        $lfsRes = Invoke-BVExternalProcess -FilePath $gitCmd.Source -Arguments @("lfs", "version") `
            -StdoutLogFile $lfsLog -StderrLogFile ((Get-BVLogStem -LogFile $lfsLog) + ".stderr.log") `
            -NoTail -Quiet -HeartbeatSeconds 0 -WorkingDirectory $root -TimeoutSeconds 60
        if (-not (Test-BVProcessSucceeded -Result $lfsRes)) {
            Write-Host "[BV] Aviso: Git LFS no disponible ($(Format-BVProcessOutcome -Result $lfsRes)); no se tocan los .uasset locales." -ForegroundColor Yellow
        }
    }
    "UE $($report.engine_version) en $script:engine; libre ${freeGB} GB; python OK; commit $($report.git_commit)"
}
if ($recEnv.status -ne "ok") {
    $report.engine_path = $script:engine
    if ($recEnv.detail -like "EDITOR_ABIERTO*") { Stop-WithReport 3 "Cierra Unreal Editor y reejecuta el mismo comando." }
    Stop-WithReport 10 "Revisa la deteccion (UE 5.4.4, espacio, Python) y reejecuta."
}
$engine = $script:engine
$python = $script:python

# ================= 02 Backup =================
$recBackup = Invoke-BVStage $STAGES[1] {
    if ($Resume) {
        $reusable = Find-BVReusableBackup -ProjectRoot $root
        if ($reusable) {
            $script:backupPath = $reusable
            return "SKIPPED:Copia reutilizada verificada (integridad SHA256 + cobertura total del contenido actual): $reusable"
        }
        Write-Host "[BV] Ninguna copia existente cubre el contenido actual (integridad/cobertura); se crea una nueva antes de modificar nada." -ForegroundColor Yellow
    }
    $script:backupPath = Backup-BVContent -ProjectRoot $root
    "Copia creada: $script:backupPath"
}
Assert-StageOk $recBackup 11 "No se pudo crear la copia de seguridad; revisa el diagnostico y reejecuta."
$report.backup_path = $script:backupPath

# ================= 03 StaticValidation =================
$recStatic = Invoke-BVStage $STAGES[2] {
    $res = Invoke-BVPythonScript -Python $python -Arguments @((Join-Path $root "Tools\Validation\validate_project.py")) `
        -LogFile (New-BVRunLog "03-static-validation") -Label "Validacion estatica" -TimeoutSeconds 300
    Assert-BVProcOk $res "Validador estatico"
    "OK (exit 0)"
}
Assert-StageOk $recStatic 12 "Corrige los fallos del validador estatico y reejecuta (Resume continua donde fallo)."

# ================= 04 ResolveAssets =================
$recResolve = Invoke-BVStage $STAGES[3] {
    $assetsDir = Join-Path $root "Tools\Assets"
    $resolvedPath = Join-Path $assetsDir "cache\resolved.json"
    $cacheImages = Get-BVImageCount -Dir $script:cacheDir
    if ($Offline) {
        if (Test-Path -LiteralPath $resolvedPath -PathType Leaf) { return "Offline: resolved.json reutilizado; imagenes en cache=$cacheImages" }
        return "Offline: sin resolved.json; ImportTextures escaneara la cache (imagenes=$cacheImages)"
    }
    $res = Invoke-BVPythonScript -Python $python -Arguments @(
        (Join-Path $assetsDir "resolve_assets.py"),
        "--manifest", (Join-Path $assetsDir "asset_manifest.json"),
        "--out", $resolvedPath) -LogFile (New-BVRunLog "04-resolve-assets") -Label "ResolveAssets (API PolyHaven)" -TimeoutSeconds 600
    if (-not (Test-BVProcessSucceeded -Result $res)) {
        if ($cacheImages -gt 0 -or (Test-Path -LiteralPath $resolvedPath -PathType Leaf)) {
            Write-Host "[BV] Aviso: resolve fallo ($(Format-BVProcessOutcome -Result $res)) pero hay cache/resolved previo; se continua." -ForegroundColor Yellow
            return "Resolve con aviso ($(Format-BVProcessOutcome -Result $res)); cache reutilizada imagenes=$cacheImages"
        }
        $script:failedNativeExit = $res.ExitCode
        $script:failedExecStatus = $res.ExecutionStatus
        $script:failedStageLogs = @{ stdout = $res.StdOutPath; stderr = $res.StdErrPath }
        throw "resolve_assets.py fallo ($(Format-BVProcessOutcome -Result $res)) sin cache previa. Revisa red/API PolyHaven."
    }
    "OK resolved=$resolvedPath cache_previa=$cacheImages"
}
Assert-StageOk $recResolve 14 "Revisa red/API de PolyHaven o ejecuta con -Offline/-SkipDownloads usando la cache."

# ================= 05 DownloadAssets =================
$recDownload = Invoke-BVStage $STAGES[4] {
    $assetsDir = Join-Path $root "Tools\Assets"
    $resolvedPath = Join-Path $assetsDir "cache\resolved.json"
    if ($Offline -or $SkipDownloads) {
        $copied = Copy-BVResolvedToDownloads
        $staged = Get-BVImageCount -Dir (Join-Path $assetsDir "Downloads")
        $cached = Get-BVImageCount -Dir $script:cacheDir
        $script:assetsResult = "cache local (sin descargar): cache=$cached staged=$staged"
        if ($cached -eq 0 -and $staged -eq 0) {
            Write-Host "[BV] Aviso: sin texturas CC0 en cache; se usaran las procedurales." -ForegroundColor Yellow
        }
        return "SKIPPED:P" + "ara: SkipDownloads/Offline no descarga; cache=$cached imagenes, staged=$staged (copiadas $copied)"
    }
    if (-not (Test-Path -LiteralPath $resolvedPath -PathType Leaf)) {
        $resR = Invoke-BVPythonScript -Python $python -Arguments @(
            (Join-Path $assetsDir "resolve_assets.py"),
            "--manifest", (Join-Path $assetsDir "asset_manifest.json"),
            "--out", $resolvedPath) -LogFile (New-BVRunLog "05-resolve-assets-extra") -Label "ResolveAssets (extra)" -TimeoutSeconds 600
        Assert-BVProcOk $resR "resolve_assets.py (extra)"
    }
    $resD = Invoke-BVPythonScript -Python $python -Arguments @(
        (Join-Path $assetsDir "download_assets.py"),
        "--resolved", $resolvedPath,
        "--cache", $script:cacheDir,
        "--max-total-gb", [string]$MaxDownloadGB) -LogFile (New-BVRunLog "05-download-assets") -Label "DownloadAssets (PolyHaven CC0)" -TimeoutSeconds 1800
    $copied = Copy-BVResolvedToDownloads
    $cached = Get-BVImageCount -Dir $script:cacheDir
    if (-not (Test-BVProcessSucceeded -Result $resD)) {
        if ($cached -gt 0) {
            Write-Host "[BV] Aviso: descarga con fallos ($(Format-BVProcessOutcome -Result $resD)) pero hay cache reutilizable ($cached). Se continua; ImportTextures importara lo disponible." -ForegroundColor Yellow
            $script:assetsResult = "descarga parcial (cache=$cached)"
            return "Descarga parcial ($(Format-BVProcessOutcome -Result $resD)); cache=$cached imagenes utilizables"
        }
        $script:failedNativeExit = $resD.ExitCode
        $script:failedExecStatus = $resD.ExecutionStatus
        $script:failedStageLogs = @{ stdout = $resD.StdOutPath; stderr = $resD.StdErrPath }
        throw "download_assets.py fallo ($(Format-BVProcessOutcome -Result $resD)) sin cache utilizable."
    }
    $resV = Invoke-BVPythonScript -Python $python -Arguments @(
        (Join-Path $assetsDir "verify_assets.py"),
        "--manifest", (Join-Path $assetsDir "asset_manifest.json"),
        "--resolved", $resolvedPath,
        "--cache", $script:cacheDir,
        "--require-downloaded") -LogFile (New-BVRunLog "05-verify-assets") -Label "VerifyAssets (md5)" -TimeoutSeconds 600
    Assert-BVProcOk $resV "verify_assets.py (integridad/licencias)" 
    $script:assetsResult = "ok (cache=$cached staged=$(Get-BVImageCount -Dir (Join-Path $assetsDir 'Downloads')))"
    "CC0 descargados/verificados en $script:cacheDir (staged=$copied)"
}
Assert-StageOk $recDownload 15 "Revisa los logs 05-*; puedes continuar con -Offline/-SkipDownloads si la cache ya es valida."

# ================= 06 ProceduralTextures =================
$recProcTex = Invoke-BVStage $STAGES[5] {
    $res = Invoke-BVPythonScript -Python $python -Arguments @((Join-Path $root "Tools\Assets\generate_procedural_textures.py")) `
        -LogFile (New-BVRunLog "06-procedural-textures") -Label "Texturas procedurales" -TimeoutSeconds 600
    Assert-BVProcOk $res "generate_procedural_textures"
    "OK ($(Get-BVImageCount -Dir (Join-Path $root 'Tools\Assets\Generated\Textures')) PNG)"
}
Assert-StageOk $recProcTex 16 "Revisa el log 06-procedural-textures y reejecuta con -Resume."

# ================= 07 ProceduralAudio =================
$recProcAudio = Invoke-BVStage $STAGES[6] {
    $res = Invoke-BVPythonScript -Python $python -Arguments @((Join-Path $root "Tools\Audio\generate_provisional_audio.py")) `
        -LogFile (New-BVRunLog "07-procedural-audio") -Label "Audio procedural" -TimeoutSeconds 600
    Assert-BVProcOk $res "generate_provisional_audio" 
    $wavDir = Join-Path $root "Tools\Audio\Generated"
    $count = if (Test-Path -LiteralPath $wavDir -PathType Container) { @(Get-ChildItem -LiteralPath $wavDir -File -Filter "*.wav").Count } else { 0 }
    "OK ($count WAV)"
}
Assert-StageOk $recProcAudio 16 "Revisa el log 07-procedural-audio y reejecuta con -Resume."

# ================= 08 Build =================
$recBuild = Invoke-BVStage $STAGES[7] {
    if ($SkipBuild) {
        $script:buildResult = "skipped by flag"
        return "SKIPPED:SkipBuild"
    }
    $buildBat = Join-Path $engine "Engine\Build\BatchFiles\Build.bat"
    $buildLog = New-BVRunLog "08-build-editor"
    $cmdExe = Join-Path $env:SystemRoot "System32\cmd.exe"
    # cmd.exe /c exige la forma ""ruta con espacios\Build.bat" args" (comillas exteriores).
    # HOTFIX 015: delimitacion cmd.exe centralizada (ver Get-BVCmdBatchRawArguments).
    $rawBuildArgs = Get-BVCmdBatchRawArguments -BatchPath $buildBat -Arguments @("BlackVeilEditor", "Win64", "Development", ("-Project=" + $uproject), "-WaitMutex", "-NoHotReload", "-MaxParallelActions=3")
    $res = Invoke-BVExternalProcess -FilePath $cmdExe -RawArguments $rawBuildArgs `
        -StdoutLogFile $buildLog -StderrLogFile ((Get-BVLogStem -LogFile $buildLog) + ".stderr.log") `
        -Label "Compilacion BlackVeilEditor" -WorkingDirectory $root -TimeoutSeconds 1800
    if (-not (Test-BVProcessSucceeded -Result $res)) {
        $firstErrors = Select-String -Path $buildLog, ((Get-BVLogStem -LogFile $buildLog) + ".stderr.log") `
            -Pattern "error C|error :|fatal error|LNK[0-9]+" -ErrorAction SilentlyContinue | Select-Object -First 5
        foreach ($line in $firstErrors) { Write-Host $line.Line -ForegroundColor Red }
        $script:buildResult = "failed"
        $script:failedNativeExit = $res.ExitCode
        $script:failedExecStatus = $res.ExecutionStatus
        $script:failedStageLogs = @{ stdout = $res.StdOutPath; stderr = $res.StdErrPath }
        throw "Compilacion BlackVeilEditor fallo: $(Format-BVProcessOutcome -Result $res). Log: $buildLog"
    }
    $script:buildResult = "ok"
    "BlackVeilEditor OK (log: $buildLog)"
}
Assert-StageOk $recBuild 20 "Pega el primer error del log 08-build-editor al agente (no toda la cascada)."

# ================= 09 ImportTextures =================
$recImpTex = Invoke-BVStage $STAGES[8] {
    $res = Invoke-BVEditorPython -EngineRoot $engine -ProjectFile $uproject `
        -ScriptPath (Join-Path $root "Tools\Editor\bv_import_textures.py") -Mode "IMPORT" `
        -LogFile (New-BVRunLog "09-import-textures") -TimeoutSeconds 1200
    Assert-BVProcOk $res "bv_import_textures IMPORT"
    $payload = Get-BVReportOrThrow -Relative "Saved\BVTextureReport.json" -What "bv_import_textures IMPORT"
    $realCount = [int]$payload.real_count
    $procCount = [int]$payload.procedural_count
    Assert-BVReportCondition -Ok (($realCount + $procCount) -gt 0) `
        -Message "bv_import_textures IMPORT: BVTextureReport.json sin texturas (reales=0 procedurales=0); revisa cache y abslog 09-import-textures." -NativeCode $res.ExitCode
    $cacheImagesNow = Get-BVImageCount -Dir $script:cacheDir
    Assert-BVReportCondition -Ok (-not ($cacheImagesNow -gt 0 -and $realCount -eq 0)) `
        -Message "bv_import_textures IMPORT: hay $cacheImagesNow imagenes CC0 en cache pero real_count=0; las reales NO se prefirieron (Saved\BVTextureReport.json)." -NativeCode $res.ExitCode
    "Reales=$realCount procedurales=$procCount (Saved\BVTextureReport.json)"
}
Assert-StageOk $recImpTex 21 "Revisa el abslog 09-import-textures y ejecuta DiagnoseBlackVeil.ps1."

# ================= 10 GenerateMaterials =================
$recMats = Invoke-BVStage $STAGES[9] {
    $res = Invoke-BVEditorPython -EngineRoot $engine -ProjectFile $uproject `
        -ScriptPath (Join-Path $root "Tools\Editor\bv_generate_materials.py") -Mode "UPSERT" `
        -LogFile (New-BVRunLog "10-generate-materials") -TimeoutSeconds 1200
    Assert-BVProcOk $res "bv_generate_materials UPSERT"
    $payload = Get-BVReportOrThrow -Relative "Saved\BVMaterialReport.json" -What "bv_generate_materials UPSERT"
    $instCount = @($payload.instances).Count
    Assert-BVReportCondition -Ok ($instCount -ge 17) `
        -Message "bv_generate_materials UPSERT: BVMaterialReport.json con $instCount instancias (esperadas 17); faltan materiales MI_BV." -NativeCode $res.ExitCode
    foreach ($masterName in @("M_BV_MasterSurface", "M_BV_MasterGlass", "M_BV_MasterEmissive")) {
        $masterPath = Join-Path $root "Content\BlackVeil\Materials\Masters\$masterName.uasset"
        Assert-BVReportCondition -Ok (Test-Path -LiteralPath $masterPath -PathType Leaf) `
            -Message "bv_generate_materials UPSERT: falta el master $masterPath." -NativeCode $res.ExitCode
    }
    $miCount = @(Get-ChildItem -LiteralPath (Join-Path $root "Content\BlackVeil\Materials\Instances") -File -Filter "MI_*.uasset" -ErrorAction SilentlyContinue).Count
    "Materiales generados (MI=$miCount, reales_PH=$($payload.real_texture_count); Saved\BVMaterialReport.json)"
}
Assert-StageOk $recMats 21 "Revisa el abslog 10-generate-materials y ejecuta DiagnoseBlackVeil.ps1."

# ================= 11 ImportAudio =================
$recAudio = Invoke-BVStage $STAGES[10] {
    $res = Invoke-BVEditorPython -EngineRoot $engine -ProjectFile $uproject `
        -ScriptPath (Join-Path $root "Tools\Editor\bv_import_audio.py") -Mode "IMPORT" `
        -LogFile (New-BVRunLog "11-import-audio") -TimeoutSeconds 900
    Assert-BVProcOk $res "bv_import_audio IMPORT"
    $payload = Get-BVReportOrThrow -Relative "Saved\BVAudioReport.json" -What "bv_import_audio IMPORT"
    Assert-BVReportCondition -Ok ([string]$payload.status -eq "ok") `
        -Message "bv_import_audio IMPORT: BVAudioReport.json status='$($payload.status)' (esperado ok)." -NativeCode $res.ExitCode
    "Audio importado y asignado (Saved\BVAudioReport.json)"
}
Assert-StageOk $recAudio 21 "Revisa el abslog 11-import-audio y ejecuta DiagnoseBlackVeil.ps1."

# ================= 12 GenerateTrainingRange =================
$recRange = Invoke-BVStage $STAGES[11] {
    $res = Invoke-BVEditorPython -EngineRoot $engine -ProjectFile $uproject `
        -ScriptPath (Join-Path $root "Tools\Editor\bv_generate_training_range.py") -Mode "CREATE" `
        -LogFile (New-BVRunLog "12-generate-training-range") -TimeoutSeconds 1800
    Assert-BVProcOk $res "bv_generate_training_range CREATE"
    $payload = Get-BVReportOrThrow -Relative "Saved\BVTrainingRangeReport.json" -What "bv_generate_training_range CREATE"
    Assert-BVReportCondition -Ok ([string]$payload.status -eq "ok") `
        -Message "bv_generate_training_range CREATE: BVTrainingRangeReport.json status='$($payload.status)' (auditoria no superada; abslog 12-generate-training-range)." -NativeCode $res.ExitCode
    "Mapa status=$($payload.status) actores=$($payload.audit.counts.total) (Saved\BVTrainingRangeReport.json)"
}
Assert-StageOk $recRange 21 "Revisa 12-generate-training-range-*.abs.log; reintenta con -FromStage GenerateTrainingRange -Repair."

# ================= 13 ConfigurePlayer =================
$recPlayer = Invoke-BVStage $STAGES[12] {
    $res = Invoke-BVEditorPython -EngineRoot $engine -ProjectFile $uproject `
        -ScriptPath (Join-Path $root "Tools\Editor\bv_configure_vertical_slice.py") -Mode "CONFIGURE" `
        -LogFile (New-BVRunLog "13-configure-player") -TimeoutSeconds 900
    Assert-BVProcOk $res "bv_configure_vertical_slice CONFIGURE"
    $payload = Get-BVReportOrThrow -Relative "Saved\BVConfigureReport.json" -What "bv_configure_vertical_slice CONFIGURE"
    Assert-BVReportCondition -Ok ([string]$payload.status -eq "ok") `
        -Message "bv_configure_vertical_slice CONFIGURE: BVConfigureReport.json status='$($payload.status)' (esperado ok)." -NativeCode $res.ExitCode
    "Loadout real DA_VXR4/DA_P17 persistido"
}
Assert-StageOk $recPlayer 21 "Revisa el abslog 13-configure-player y ejecuta DiagnoseBlackVeil.ps1."

# ================= 14 ConfigureCharacters =================
$recChars = Invoke-BVStage $STAGES[13] {
    $res = Invoke-BVEditorPython -EngineRoot $engine -ProjectFile $uproject `
        -ScriptPath (Join-Path $root "Tools\Editor\bv_configure_characters.py") -Mode "CONFIGURE" `
        -LogFile (New-BVRunLog "14-configure-characters") -TimeoutSeconds 900
    Assert-BVProcOk $res "bv_configure_characters CONFIGURE"
    $payload = Get-BVReportOrThrow -Relative "Saved\BVCharacterConfigReport.json" -What "bv_configure_characters CONFIGURE"
    Assert-BVReportCondition -Ok ([string]$payload.status -in @("skeletal", "proxy_only")) `
        -Message "bv_configure_characters CONFIGURE: BVCharacterConfigReport.json status='$($payload.status)' (esperado skeletal|proxy_only)." -NativeCode $res.ExitCode
    "Personajes status=$($payload.status) (skeletal real o proxy geometrico visible)"
}
Assert-StageOk $recChars 21 "Revisa el abslog 14-configure-characters; DiscoverCharacterAssets.ps1 muestra que hay montado."

# ================= 15 VerifyAssets =================
$recVerifyAssets = Invoke-BVStage $STAGES[14] {
    $steps = @(
        @{ Script = "Tools\Editor\bv_configure_vertical_slice.py"; Mode = "VERIFY"; Log = "15-verify-configure" },
        @{ Script = "Tools\Editor\bv_generate_materials.py"; Mode = "VERIFY"; Log = "15-verify-materials" },
        @{ Script = "Tools\Editor\bv_import_audio.py"; Mode = "VERIFY"; Log = "15-verify-audio" },
        @{ Script = "Tools\Editor\bv_verify_visual_assets.py"; Mode = "VERIFY"; Log = "15-verify-visual" }
    )
    $lastRes = $null
    foreach ($step in $steps) {
        $lastRes = Invoke-BVEditorPython -EngineRoot $engine -ProjectFile $uproject `
            -ScriptPath (Join-Path $root $step.Script) -Mode $step.Mode `
            -LogFile (New-BVRunLog $step.Log) -TimeoutSeconds 900
        Assert-BVProcOk $lastRes "$($step.Script) $($step.Mode)"
    }
    $visual = Get-BVReportOrThrow -Relative "Saved\BVVisualReport.json" -What "bv_verify_visual_assets VERIFY"
    Assert-BVReportCondition -Ok ([int]$visual.checks_failed -eq 0) `
        -Message "bv_verify_visual_assets VERIFY: BVVisualReport.json checks_failed=$($visual.checks_failed) (revisa failures en el informe)." -NativeCode $lastRes.ExitCode
    "Persistencia verificada en instancia independiente (Saved\BVVisualReport.json)"
}
Assert-StageOk $recVerifyAssets 22 "Revisa los abslog 15-*; la fase fallida exacta queda en el diagnostico automatico."

# ================= 16 VerifyMap =================
$recVerifyMap = Invoke-BVStage $STAGES[15] {
    $res = Invoke-BVEditorPython -EngineRoot $engine -ProjectFile $uproject `
        -ScriptPath (Join-Path $root "Tools\Editor\bv_generate_training_range.py") -Mode "AUDIT" `
        -LogFile (New-BVRunLog "16-verify-map") -TimeoutSeconds 900
    Assert-BVProcOk $res "bv_generate_training_range AUDIT"
    $payload = Get-BVReportOrThrow -Relative "Saved\BVTrainingRangeReport.json" -What "bv_generate_training_range AUDIT"
    Assert-BVReportCondition -Ok ([string]$payload.status -eq "ok") `
        -Message "bv_generate_training_range AUDIT: BVTrainingRangeReport.json status='$($payload.status)'." -NativeCode $res.ExitCode
    "Mapa auditado OK (Saved\BVTrainingRangeReport.json)"
}
Assert-StageOk $recVerifyMap 22 "Si la auditoria falla, repara con -FromStage GenerateTrainingRange -Repair."

# ================= 17 AutomationTests =================
$recTests = Invoke-BVStage $STAGES[16] {
    if ($SkipTests) {
        $script:testsResult = "skipped by flag"
        return "SKIPPED:SkipTests"
    }
    $psExe = (Get-Command powershell -ErrorAction SilentlyContinue).Source
    if (-not $psExe) { $psExe = Join-Path $PSHOME "powershell.exe" }
    $testLog = New-BVRunLog "17-automation-tests"
    $res = Invoke-BVExternalProcess -FilePath $psExe `
        -Arguments @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", (Join-Path $root "Tools\Testing\RunTests.ps1"), "-EngineRoot", $engine) `
        -StdoutLogFile $testLog -StderrLogFile ((Get-BVLogStem -LogFile $testLog) + ".stderr.log") `
        -Label "RunTests (estatico + Unreal)" -WorkingDirectory $root -TimeoutSeconds 1200
    if (-not (Test-BVProcessSucceeded -Result $res)) { $script:testsResult = "failed" }
    Assert-BVProcOk $res "RunTests.ps1"
    $script:testsResult = "ok"
    "RunTests OK"
}
Assert-StageOk $recTests 23 "Revisa 17-automation-tests-${runStamp}.log; corre solo la fase con -FromStage AutomationTests."

# ================= 18 Launch =================
$recLaunch = $null
if ($Launch) {
    $recLaunch = Invoke-BVStage $STAGES[17] {
        $psExe = (Get-Command powershell -ErrorAction SilentlyContinue).Source
        if (-not $psExe) { $psExe = Join-Path $PSHOME "powershell.exe" }
        $launchLog = New-BVRunLog "18-launch"
        $res = Invoke-BVExternalProcess -FilePath $psExe `
            -Arguments @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", (Join-Path $PSScriptRoot "LaunchVerticalSlice.ps1"), "-EngineRoot", $engine, "-ProjectRoot", $root) `
            -StdoutLogFile $launchLog -StderrLogFile ((Get-BVLogStem -LogFile $launchLog) + ".stderr.log") `
            -Label "LaunchVerticalSlice" -WorkingDirectory $root -TimeoutSeconds 300
        Assert-BVProcOk $res "LaunchVerticalSlice.ps1"
        "Editor lanzado"
    }
    Assert-StageOk $recLaunch 24 "Revisa 18-launch-${runStamp}.log o abre con LaunchVerticalSlice.ps1."
} else {
    $recLaunch = Invoke-BVStage $STAGES[17] {
        return "SKIPPED:sin -Launch"
    }
}

$report.pipeline_exit_code = 0
$report.result = "ok"
if ($script:assetsResult -like "*cache local*" -or $script:assetsResult -like "*parcial*") {
    $report.result = "ok con avisos (assets CC0 parciales o solo cache; revisa fase 05)"
}
$report.build_result = $script:buildResult
$report.tests_result = $script:testsResult
$report.assets_result = $script:assetsResult
$report.backup_path = $script:backupPath
$report.next_step = "Abre el campo: .\Tools\Automation\LaunchVerticalSlice.ps1 (o reejecuta con -Launch)."
Write-BVReport -ProjectRoot $root -Data $report -Tag "vertical-slice" | Out-Null
exit 0
