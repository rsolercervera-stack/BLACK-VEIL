#Requires -Version 5.1
<#
.SYNOPSIS
  Diagnostico integral de BLACK VEIL en un comando corto (session 003).
  No modifica el proyecto (solo escribe Tools\Logs\BV_LastDiagnostic.txt/.json).

  Aislamiento por corrida: recibe (o deduce del ultimo informe de setup) el
  RunId, la fase fallida y las rutas EXACTAS de stdout/stderr/abslog de esa
  fase. Nunca analiza recursivamente sus propios logs (diagnose-*.log,
  BV_LastDiagnostic.*) ni logs de corridas anteriores cuando hay punteros
  exactos, y no declara "crash" por banners inocuos de arranque
  (CrashReportClient, CrashGUID, GPUCrashDebugging, handler de abort).

  Codigos separados: NativeExitCode (proceso hijo), PipelineExitCode
  (Setup) y DiagnosticExitCode (este diagnostico). Desconocido = UNAVAILABLE,
  nunca 0.
.EXAMPLE
  .\Tools\Automation\DiagnoseBlackVeil.ps1
.EXAMPLE
  .\Tools\Automation\DiagnoseBlackVeil.ps1 -RunId BV-20261220-233156-ab12cd34 -FailedStage StaticValidation
#>
param(
    [string]$ProjectRoot = "",
    [switch]$NoClipboard,
    [string]$RunId = "",
    [string]$FailedStage = "",
    [string]$PipelineExitCode = "",
    [string]$NativeExitCode = "",
    [string]$ExecutionStatus = "",
    [string]$NextStep = "",
    [string]$StageLog = "",
    [string]$StageErrLog = "",
    [string]$AbsLog = "",
    [string]$SetupReportJson = ""
)
$ErrorActionPreference = "Continue"

Import-Module (Join-Path $PSScriptRoot "BVVerticalSlice.Common.psm1") -Force -ErrorAction SilentlyContinue

if ($ProjectRoot) {
    $root = (Resolve-Path -LiteralPath $ProjectRoot).Path
} else {
    $cmd = Get-Command Get-BVProjectRoot -ErrorAction SilentlyContinue
    if ($cmd) { $root = Get-BVProjectRoot } else { $root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..\..")).Path }
}

$logsRoot = Join-Path $root "Tools\Logs"
$vsLogs = Join-Path $logsRoot "vertical-slice"
$contentDir = Join-Path $root "Content\BlackVeil"
$savedDir = Join-Path $root "Saved"
$txtPath = Join-Path $logsRoot "BV_LastDiagnostic.txt"
$jsonPath = Join-Path $logsRoot "BV_LastDiagnostic.json"

function Protect-BVLine {
    param([string]$Line)
    if ($null -eq $Line) { return "" }
    $clean = [string]$Line
    $clean = $clean -replace "(?i)(token|password|passwd|secret|api[_-]?key)\s*[:=]\s*\S+", '$1=[REDACTED]'
    $clean = $clean -replace "ghp_[A-Za-z0-9_]+", "[REDACTED]"
    $clean = $clean -replace "github_pat_[A-Za-z0-9_]+", "[REDACTED]"
    if ($clean.Length -gt 240) { $clean = $clean.Substring(0, 240) + "..." }
    return $clean.Trim()
}

function Get-BVCount {
    param([string]$Dir, [string]$Filter = "*")
    if (-not (Test-Path -LiteralPath $Dir -PathType Container)) { return 0 }
    return @(Get-ChildItem -LiteralPath $Dir -File -Filter $Filter -ErrorAction SilentlyContinue).Count
}

$stageNumbers = @{
    Environment = "01"; Backup = "02"; StaticValidation = "03"; ResolveAssets = "04"
    DownloadAssets = "05"; ProceduralTextures = "06"; ProceduralAudio = "07"; Build = "08"
    ImportTextures = "09"; GenerateMaterials = "10"; ImportAudio = "11"; GenerateTrainingRange = "12"
    ConfigurePlayer = "13"; ConfigureCharacters = "14"; VerifyAssets = "15"; VerifyMap = "16"
    AutomationTests = "17"; Launch = "18"
}
$stageCommands = @{
    Environment = "Find-BVEngineRoot / Find-BVPython (deteccion PS)"
    Backup = "Backup-BVContent (copia Content+Config+uproject con SHA256)"
    StaticValidation = "python Tools\Validation\validate_project.py"
    ResolveAssets = "python Tools\Assets\resolve_assets.py --manifest Tools\Assets\asset_manifest.json"
    DownloadAssets = "python Tools\Assets\download_assets.py (cache CC0 PolyHaven)"
    ProceduralTextures = "python Tools\Assets\generate_procedural_textures.py"
    ProceduralAudio = "python Tools\Audio\generate_provisional_audio.py"
    Build = "cmd.exe /c Build.bat BlackVeilEditor Win64 Development"
    ImportTextures = "UnrealEditor-Cmd -run=pythonscript Tools\Editor\bv_import_textures.py IMPORT"
    GenerateMaterials = "UnrealEditor-Cmd -run=pythonscript Tools\Editor\bv_generate_materials.py UPSERT"
    ImportAudio = "UnrealEditor-Cmd -run=pythonscript Tools\Editor\bv_import_audio.py IMPORT"
    GenerateTrainingRange = "UnrealEditor-Cmd -run=pythonscript Tools\Editor\bv_generate_training_range.py CREATE"
    ConfigurePlayer = "UnrealEditor-Cmd -run=pythonscript Tools\Editor\bv_configure_vertical_slice.py CONFIGURE"
    ConfigureCharacters = "UnrealEditor-Cmd -run=pythonscript Tools\Editor\bv_configure_characters.py CONFIGURE"
    VerifyAssets = "UnrealEditor-Cmd -run=pythonscript (VERIFY x4)"
    VerifyMap = "UnrealEditor-Cmd -run=pythonscript Tools\Editor\bv_generate_training_range.py AUDIT"
    AutomationTests = "powershell -File Tools\Testing\RunTests.ps1"
    Launch = "powershell -File Tools\Automation\LaunchVerticalSlice.ps1"
}
$stageNextCommands = @{
    GenerateTrainingRange = "powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1 -FromStage GenerateTrainingRange -Repair"
    VerifyMap = "powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1 -FromStage GenerateTrainingRange -Repair"
    ImportTextures = "powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1 -FromStage ImportTextures -Repair"
    GenerateMaterials = "powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1 -FromStage GenerateMaterials -Repair"
    Build = "powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1 -FromStage Build"
    AutomationTests = "powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1 -FromStage AutomationTests"
    ImportAudio = "powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1 -FromStage ImportAudio -Repair"
    ConfigureCharacters = "powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1 -FromStage ConfigureCharacters -Repair"
}

$exitCode = 0
$lines = @()
$primaryHits = @()
$firstException = $null
$diagnostic = $null

try {
    # ---------- Resolver contexto: parametros explicitos > ultimo informe ----------
    $latestSetup = $null
    $latestSetupPath = $SetupReportJson
    if (-not $latestSetupPath -and (Test-Path -LiteralPath $vsLogs -PathType Container)) {
        $newest = Get-ChildItem -LiteralPath $vsLogs -File -Filter "vertical-slice*.json" -ErrorAction SilentlyContinue |
            Sort-Object LastWriteTime -Descending | Select-Object -First 1
        if ($newest) { $latestSetupPath = $newest.FullName }
    }
    $reportDate = $null
    $reportRunStamp = ""
    if ($latestSetupPath -and (Test-Path -LiteralPath $latestSetupPath -PathType Leaf)) {
        try {
            $latestSetup = Get-Content -LiteralPath $latestSetupPath -Raw | ConvertFrom-Json
            if ($latestSetup.date) { $reportDate = [datetime]$latestSetup.date }
            if ($latestSetup.run_stamp) { $reportRunStamp = [string]$latestSetup.run_stamp }
            if (-not $RunId -and $latestSetup.run_id) { $RunId = [string]$latestSetup.run_id }
        } catch { $latestSetup = $null }
    }
    if (-not $RunId) { $RunId = [string]$env:BV_RUN_ID }
    if (-not $RunId) { $RunId = "BV-" + (Get-Date -Format "yyyyMMdd-HHmmss") + "-standalone" }

    $lastCompletedStage = ""
    if ($latestSetup -and $latestSetup.phases) {
        foreach ($phase in @($latestSetup.phases)) {
            if ($phase.status -eq "failed" -and -not $FailedStage) { $FailedStage = [string]$phase.name }
            if ($phase.status -eq "ok") { $lastCompletedStage = [string]$phase.name }
        }
        if (-not $PipelineExitCode -and $null -ne $latestSetup.pipeline_exit_code) { $PipelineExitCode = [string]$latestSetup.pipeline_exit_code }
        if (-not $NativeExitCode -and $null -ne $latestSetup.failed_native_exit_code) { $NativeExitCode = [string]$latestSetup.failed_native_exit_code }
        if (-not $ExecutionStatus -and $latestSetup.failed_execution_status) { $ExecutionStatus = [string]$latestSetup.failed_execution_status }
        if (-not $NextStep -and $latestSetup.next_step) { $NextStep = [string]$latestSetup.next_step }
    }
    if ($FailedStage -eq "Pipeline") { $FailedStage = "" }

    $pipelineCodeValue = $null
    if ($PipelineExitCode -match "^-?\d+$") { $pipelineCodeValue = [int]$PipelineExitCode }
    $nativeCodeValue = $null
    if ($NativeExitCode -match "^-?\d+$") { $nativeCodeValue = [int]$NativeExitCode }
    $pipelineCodeText = "UNAVAILABLE"
    if ($null -ne $pipelineCodeValue) { $pipelineCodeText = [string]$pipelineCodeValue }
    $nativeCodeText = "UNAVAILABLE"
    if ($null -ne $nativeCodeValue) { $nativeCodeText = [string]$nativeCodeValue }

    # ---------- Logs exactos de la fase ----------
    $stageNum = ""
    if ($FailedStage -and $stageNumbers.ContainsKey($FailedStage)) { $stageNum = $stageNumbers[$FailedStage] }
    $windowStart = $null
    if ($null -ne $reportDate) { $windowStart = $reportDate.AddMinutes(-10) }

    function Find-BVStageLog {
        param([string]$Num, [string]$Kind)
        # Kind: stdout | stderr | abs
        if (-not $Num) { return "" }
        $candidates = @()
        if (Test-Path -LiteralPath $vsLogs -PathType Container) {
            if ($Kind -eq "stdout") {
                $candidates = @(Get-ChildItem -LiteralPath $vsLogs -File -Filter "$Num-*.log" -ErrorAction SilentlyContinue |
                    Where-Object { $_.Name -notlike "*.stderr.log" -and $_.Name -notlike "*.abs.log" -and $_.Name -notmatch "diagnose" })
            } elseif ($Kind -eq "stderr") {
                $candidates = @(Get-ChildItem -LiteralPath $vsLogs -File -Filter "$Num-*.stderr.log" -ErrorAction SilentlyContinue |
                    Where-Object { $_.Name -notmatch "diagnose" })
            } else {
                $candidates = @(Get-ChildItem -LiteralPath $vsLogs -File -Filter "$Num-*.abs.log" -ErrorAction SilentlyContinue |
                    Where-Object { $_.Name -notmatch "diagnose" })
            }
        }
        if ($candidates.Count -eq 0) { return "" }
        if ($reportRunStamp) {
            $exact = @($candidates | Where-Object { $_.Name -like "*$reportRunStamp*" } | Sort-Object LastWriteTime -Descending)
            if ($exact.Count -gt 0) { return $exact[0].FullName }
        }
        if ($null -ne $windowStart) {
            $windowed = @($candidates | Where-Object { $_.LastWriteTime -ge $windowStart } | Sort-Object LastWriteTime -Descending)
            if ($windowed.Count -gt 0) { return $windowed[0].FullName }
        }
        $sorted = @($candidates | Sort-Object LastWriteTime -Descending)
        return $sorted[0].FullName
    }

    if (-not $StageLog -and $stageNum) { $StageLog = Find-BVStageLog -Num $stageNum -Kind "stdout" }
    if (-not $StageErrLog -and $stageNum) { $StageErrLog = Find-BVStageLog -Num $stageNum -Kind "stderr" }
    if (-not $AbsLog -and $stageNum) { $AbsLog = Find-BVStageLog -Num $stageNum -Kind "abs" }
    if ($AbsLog -and -not (Test-Path -LiteralPath $AbsLog -PathType Leaf)) { $AbsLog = "" }
    if ($StageLog -and -not (Test-Path -LiteralPath $StageLog -PathType Leaf)) { $StageLog = "" }
    if ($StageErrLog -and -not (Test-Path -LiteralPath $StageErrLog -PathType Leaf)) { $StageErrLog = "" }

    # ---------- Escaneo priorizado (sin falsos positivos de arranque) ----------
    $strongPattern = "Traceback \(most recent call last\)|(RuntimeError|AttributeError|TypeError|ImportError|ModuleNotFoundError|SyntaxError|PermissionError|FileNotFoundError|ValueError|KeyError|OSError|IOError|NameError|UnrealException):|Unhandled Exception|Fatal error|Assertion failed"
    $primaryPattern = "$strongPattern|LogPython: Error:|Log[A-Za-z0-9_]+: Error:|error C\d{4}|LNK\d{4,5}|ParserError|RuntimeException|CommandNotFoundException|BV_RANGE_ERROR|BV_RANGE_TRACEBACK|Process(StartFailed|TimedOut|ExitCodeUnavailable)|Access is denied|being used by another process|UnauthorizedAccessException|Win32Exception"
    $excludedPattern = "Started CrashReportClient|CrashReportClient|CrashGUID|GPUCrashDebugging|custom abort handler"
    $secondaryPattern = "(?i)\b(error|failed|exception)\b"

    $scanFiles = @()
    if ($AbsLog) { $scanFiles += @{ path = $AbsLog; kind = "abs"; rank = 0 } }
    if ($StageErrLog) { $scanFiles += @{ path = $StageErrLog; kind = "stderr"; rank = 1 } }
    if ($StageLog) { $scanFiles += @{ path = $StageLog; kind = "stdout"; rank = 2 } }

    $seenTexts = @{}
    foreach ($scan in $scanFiles) {
        $fileLines = @()
        try { $fileLines = @(Get-Content -LiteralPath $scan.path -ErrorAction Stop) } catch { $fileLines = @() }
        for ($i = 0; $i -lt $fileLines.Count; $i++) {
            $rawLine = [string]$fileLines[$i]
            if ($rawLine -notmatch $primaryPattern) { continue }
            $isStrong = ($rawLine -match $strongPattern)
            if (($rawLine -match $excludedPattern) -and -not $isStrong) { continue }
            $protectLine = Protect-BVLine -Line $rawLine
            if ($seenTexts.ContainsKey($protectLine)) { continue }
            $seenTexts[$protectLine] = $true
            $weight = 2
            if ($isStrong) { $weight = 1 }
            elseif ($rawLine -match "Access is denied|being used by another process|UnauthorizedAccessException|Win32Exception|Process(StartFailed|TimedOut|ExitCodeUnavailable)") { $weight = 3 }
            $contextLines = @()
            for ($c = 1; $c -le 3 -and ($i + $c) -lt $fileLines.Count; $c++) {
                $contextLines += (Protect-BVLine -Line ([string]$fileLines[$i + $c]))
            }
            $primaryHits += [PSCustomObject]@{
                weight = $weight; rank = [int]$scan.rank; line = $i + 1
                file = $scan.path; kind = $scan.kind
                text = $protectLine; context = $contextLines
            }
            if ($primaryHits.Count -ge 40) { break }
        }
        if ($primaryHits.Count -ge 40) { break }
    }
    $primaryHits = @($primaryHits | Sort-Object weight, rank, line)

    $secondaryHits = @()
    if ($primaryHits.Count -eq 0) {
        foreach ($scan in $scanFiles) {
            $fileLines = @()
            try { $fileLines = @(Get-Content -LiteralPath $scan.path -ErrorAction Stop) } catch { $fileLines = @() }
            for ($i = 0; $i -lt $fileLines.Count -and $secondaryHits.Count -lt 5; $i++) {
                $rawLine = [string]$fileLines[$i]
                if ($rawLine -match $excludedPattern) { continue }
                if ($rawLine -match $secondaryPattern) {
                    $secondaryHits += [PSCustomObject]@{
                        line = $i + 1; file = $scan.path; kind = $scan.kind
                        text = (Protect-BVLine -Line $rawLine)
                    }
                }
            }
            if ($secondaryHits.Count -ge 5) { break }
        }
    }
    if ($primaryHits.Count -gt 0) { $firstException = $primaryHits[0] }

    # ---------- Versiones y estado ----------
    $gitCommit = "unknown"
    $gitFn = Get-Command Get-BVGitCommit -ErrorAction SilentlyContinue
    if ($gitFn) { $gitCommit = Get-BVGitCommit -ProjectRoot $root }
    $dirtyCount = -1
    $gitCmd = Get-Command git -ErrorAction SilentlyContinue
    $invokeFn = Get-Command Invoke-BVExternalProcess -ErrorAction SilentlyContinue
    if ($gitCmd -and $invokeFn) {
        $tmpStatus = Join-Path ([System.IO.Path]::GetTempPath()) ("bv-diag-status-{0}.log" -f [Guid]::NewGuid().ToString("N"))
        $statusRes = Invoke-BVExternalProcess -FilePath $gitCmd.Source -Arguments @("-C", $root, "status", "--short") `
            -StdoutLogFile $tmpStatus -StderrLogFile ($tmpStatus + ".err") -NoTail -Quiet -HeartbeatSeconds 0 -TimeoutSeconds 60
        if ($statusRes.ExitCodeAvailable -and [int]$statusRes.ExitCode -eq 0 -and (Test-Path -LiteralPath $tmpStatus -PathType Leaf)) {
            $statusContent = Get-Content -LiteralPath $tmpStatus -Raw
            if ($statusContent) { $dirtyCount = @($statusContent.TrimEnd() -split "`r?`n").Count } else { $dirtyCount = 0 }
        }
    }
    $freeGB = -1
    $freeCmd = Get-Command Get-BVFreeGB -ErrorAction SilentlyContinue
    if ($freeCmd) { $freeGB = Get-BVFreeGB -Path $root }

    $psVersion = "UNAVAILABLE"
    if ($PSVersionTable -and $PSVersionTable.PSVersion) { $psVersion = $PSVersionTable.PSVersion.ToString() }

    $enginePath = ""
    $ueVersion = "UNAVAILABLE"
    if ($latestSetup -and $latestSetup.engine_path) {
        $enginePath = [string]$latestSetup.engine_path
        if ($latestSetup.engine_version) { $ueVersion = [string]$latestSetup.engine_version }
    }
    $findEngineFn = Get-Command Find-BVEngineRoot -ErrorAction SilentlyContinue
    if (-not $enginePath -and $findEngineFn) {
        $enginePath = Find-BVEngineRoot
        if ($enginePath) {
            $verFn = Get-Command Get-BVEngineVersion -ErrorAction SilentlyContinue
            if ($verFn) { $ueVersion = Get-BVEngineVersion -EngineRoot $enginePath }
        }
    }

    $pythonVersion = "UNAVAILABLE"
    $findPyFn = Get-Command Find-BVPython -ErrorAction SilentlyContinue
    if ($findPyFn -and $invokeFn) {
        $pyInfo = Find-BVPython -EngineRoot $enginePath
        if ($pyInfo) {
            $tmpPy = Join-Path ([System.IO.Path]::GetTempPath()) ("bv-diag-py-{0}.log" -f [Guid]::NewGuid().ToString("N"))
            $pyArgs = @()
            if ($pyInfo.Prefix) { $pyArgs += $pyInfo.Prefix }
            $pyArgs += "--version"
            $pyRes = Invoke-BVExternalProcess -FilePath ([string]$pyInfo.Exe) -Arguments $pyArgs `
                -StdoutLogFile $tmpPy -StderrLogFile ($tmpPy + ".err") -NoTail -Quiet -HeartbeatSeconds 0 -TimeoutSeconds 30
            $pyText = ""
            if (Test-Path -LiteralPath $tmpPy -PathType Leaf) { $pyText = (Get-Content -LiteralPath $tmpPy -Raw).Trim() }
            if (-not $pyText -and (Test-Path -LiteralPath ($tmpPy + ".err") -PathType Leaf)) {
                $pyText = (Get-Content -LiteralPath ($tmpPy + ".err") -Raw).Trim()
            }
            if ($pyText) { $pythonVersion = $pyText }
        }
    }

    # ---------- Recursos ----------
    $texDir = Join-Path $contentDir "Textures"
    $phCount = 0; $procTexCount = 0
    if (Test-Path -LiteralPath $texDir -PathType Container) {
        $phCount = @(Get-ChildItem -LiteralPath $texDir -File -Filter "T_BV_PH_*.uasset" -ErrorAction SilentlyContinue).Count
        $procTexCount = @(Get-ChildItem -LiteralPath $texDir -File -Filter "T_BV_*.uasset" -ErrorAction SilentlyContinue).Count - $phCount
    }
    $matCount = (Get-BVCount -Dir (Join-Path $contentDir "Materials\Masters") -Filter "M_*.uasset") + `
        (Get-BVCount -Dir (Join-Path $contentDir "Materials\Instances") -Filter "MI_*.uasset")
    $sndCount = Get-BVCount -Dir (Join-Path $contentDir "Audio") -Filter "S_*.uasset"
    $cacheDir = ""
    $cacheCmd = Get-Command Get-BVAssetCacheDir -ErrorAction SilentlyContinue
    if ($cacheCmd) { $cacheDir = Get-BVAssetCacheDir -ProjectRoot $root }
    $cacheImages = 0
    if ($cacheDir -and (Test-Path -LiteralPath $cacheDir -PathType Container)) {
        $cacheImages = @(Get-ChildItem -LiteralPath $cacheDir -Recurse -File -Include "*.jpg", "*.jpeg", "*.png" -ErrorAction SilentlyContinue).Count
    }
    $rangeMap = Join-Path $contentDir "Maps\Development\L_TrainingRange.umap"
    $labMap = Join-Path $contentDir "Maps\Development\L_PhysicsLab.umap"
    $rangeBytes = if (Test-Path -LiteralPath $rangeMap -PathType Leaf) { (Get-Item -LiteralPath $rangeMap).Length } else { -1 }
    $labBytes = if (Test-Path -LiteralPath $labMap -PathType Leaf) { (Get-Item -LiteralPath $labMap).Length } else { -1 }

    # ---------- Comando fallido / recuperacion / siguiente comando ----------
    $commandText = "UNAVAILABLE"
    if ($FailedStage -and $stageCommands.ContainsKey($FailedStage)) { $commandText = [string]$stageCommands[$FailedStage] }

    if (-not $NextStep -and $FailedStage) { $NextStep = "Corrige la causa en la fase $FailedStage y reejecuta el mismo comando (con -Resume continua tras la ultima fase valida)." }
    if (-not $NextStep) { $NextStep = "Reejecuta powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1" }

    $nextCommand = "powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1"
    if ($FailedStage -and $stageNextCommands.ContainsKey($FailedStage)) {
        $nextCommand = [string]$stageNextCommands[$FailedStage]
    } elseif ($null -ne $pipelineCodeValue -and $pipelineCodeValue -eq 0) {
        $nextCommand = "powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\LaunchVerticalSlice.ps1"
    }
    $nextCommand = [string]$nextCommand
    if (-not $nextCommand.Trim()) { $nextCommand = "powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1" }

    # ---------- Informe ----------
    $setupResult = "sin informe"
    if ($latestSetup -and $latestSetup.result) { $setupResult = [string]$latestSetup.result }

    $lines += "BLACK VEIL - Diagnostico ($(Get-Date -Format 'yyyy-MM-dd HH:mm:ss'))"
    $lines += "RunId: $RunId"
    $lines += "Proyecto: $root"
    $lines += "Commit: $gitCommit | Cambios sin commitear: $dirtyCount | Espacio libre: $freeGB GB"
    $lines += "PowerShell: $psVersion | Python: $pythonVersion | Unreal Engine: $ueVersion ($enginePath)"
    $lines += ""
    $lines += "== Resultado de la corrida =="
    $lines += "Informe setup: $(if ($latestSetupPath) { $latestSetupPath } else { '(ninguno en Tools\Logs\vertical-slice)' })"
    $lines += "Resultado setup: $setupResult"
    $lines += "Ultima fase completada: $(if ($lastCompletedStage) { $lastCompletedStage } else { '(ninguna)' }) | Primera fase fallida: $(if ($FailedStage) { $FailedStage } else { '(ninguna)' })"
    $lines += "NativeExitCode: $nativeCodeText | PipelineExitCode: $pipelineCodeText | ExecutionStatus: $(if ($ExecutionStatus) { $ExecutionStatus } else { 'UNAVAILABLE' })"
    $lines += "Comando (fase fallida, sin secretos): $commandText"
    if ($StageLog) { $lines += "Log stdout de la fase: $StageLog" }
    if ($StageErrLog) { $lines += "Log stderr de la fase: $StageErrLog" }
    if ($AbsLog) { $lines += "Log abslog de la fase: $AbsLog" }
    $lines += ""
    $lines += "== Primer error real =="
    if ($firstException) {
        $lines += ("- {0}:{1} [{2}]: {3}" -f $firstException.file, $firstException.line, $firstException.kind, $firstException.text)
        foreach ($ctx in @($firstException.context)) { $lines += ("    > {0}" -f $ctx) }
    } elseif ($secondaryHits.Count -gt 0) {
        $lines += "- (sin error primario confirmado; solo contexto secundario, NO es una excepcion verificada)"
        foreach ($hit in $secondaryHits) {
            $lines += ("- {0}:{1} [{2}]: {3}" -f $hit.file, $hit.line, $hit.kind, $hit.text)
        }
    } else {
        $lines += "- (sin excepcion/eror primario en los logs exactos de la fase; revisa NativeExitCode/ExecutionStatus y el log completo)"
    }
    if ($primaryHits.Count -gt 1) {
        $lines += ""
        $lines += "== Otros errores primarios (deduplicados) =="
        $shown = 0
        foreach ($hit in $primaryHits) {
            if ($shown -ge 9) { break }
            if ($hit -eq $firstException) { continue }
            $lines += ("- {0}:{1} [{2}]: {3}" -f $hit.file, $hit.line, $hit.kind, $hit.text)
            $shown += 1
        }
    }
    $lines += ""
    $lines += "== Recursos =="
    $lines += "Texturas PH reales: $phCount | Procedurales: $procTexCount | Materiales M/MI: $matCount | Sonidos S_: $sndCount"
    $lines += "Cache ($cacheDir): imagenes=$cacheImages | Mapa entrenamiento bytes=$rangeBytes | Laboratorio bytes=$labBytes"
    $lines += ""
    $lines += "== Recuperacion =="
    $lines += "Siguiente paso: $NextStep"
    $lines += "Siguiente comando: $nextCommand"

    if ($lines.Count -gt 160) {
        $lines = @($lines[0..154]) + @("... (resumen truncado a 160 lineas; detalle completo en los logs exactos de arriba)")
    }

    New-Item -ItemType Directory -Force -Path $logsRoot | Out-Null
    $shortText = ($lines -join "`r`n")
    $shortText | Set-Content -LiteralPath $txtPath -Encoding UTF8

    $errorJson = @()
    foreach ($hit in @($primaryHits | Select-Object -First 20)) {
        $errorJson += @{
            file = [string]$hit.file; line = [int]$hit.line; kind = [string]$hit.kind
            weight = [int]$hit.weight; text = [string]$hit.text; context = @($hit.context)
        }
    }
    $diagnostic = [ordered]@{
        date = (Get-Date).ToString("o")
        run_id = $RunId
        project_root = $root
        git_commit = $gitCommit
        dirty_files = $dirtyCount
        free_gb = $freeGB
        ps_version = $psVersion
        python_version = $pythonVersion
        ue_version = $ueVersion
        engine_path = $enginePath
        latest_setup = $latestSetupPath
        setup_result = $setupResult
        last_completed_stage = $lastCompletedStage
        failed_stage = $FailedStage
        native_exit_code = $nativeCodeValue
        pipeline_exit_code = $pipelineCodeValue
        execution_status = $ExecutionStatus
        diagnostic_exit_code = 0
        command = $commandText
        stage_log = $StageLog
        stage_err_log = $StageErrLog
        abs_log = $AbsLog
        first_exception = $(if ($firstException) {
            @{ file = [string]$firstException.file; line = [int]$firstException.line; kind = [string]$firstException.kind; text = [string]$firstException.text; context = @($firstException.context) }
        } else { $null })
        primary_errors = $errorJson
        secondary_context_count = $secondaryHits.Count
        resources = @{
            polyhaven_textures = $phCount
            procedural_textures = $procTexCount
            materials = $matCount
            sounds = $sndCount
            cache_dir = $cacheDir
            cache_images = $cacheImages
        }
        range_map_bytes = $rangeBytes
        lab_map_bytes = $labBytes
        next_step = $NextStep
        next_command = $nextCommand
        diagnostic_txt = $txtPath
    }
    $diagnostic | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $jsonPath -Encoding UTF8

    Write-Host $shortText
    Write-Host ""
    Write-Host "Diagnostico completo: $jsonPath" -ForegroundColor Cyan

    if (-not $NoClipboard) {
        try {
            Set-Clipboard -Value $shortText
            Write-Host "Resumen copiado al portapapeles."
        } catch {
            Write-Host "[BV] No se pudo copiar al portapapeles (usa el .txt)." -ForegroundColor Yellow
        }
    }
} catch {
    $exitCode = 1
    $fallback = @(
        "BLACK VEIL - Diagnostico (fallo interno al generarlo: $($_.Exception.Message))",
        "RunId: $RunId",
        "Proyecto: $root",
        "NativeExitCode: $(if ($NativeExitCode) { $NativeExitCode } else { 'UNAVAILABLE' }) | PipelineExitCode: $(if ($PipelineExitCode) { $PipelineExitCode } else { 'UNAVAILABLE' })",
        "Siguiente comando: powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1"
    ) -join "`r`n"
    try {
        New-Item -ItemType Directory -Force -Path $logsRoot | Out-Null
        $fallback | Set-Content -LiteralPath $txtPath -Encoding UTF8
        @{
            date = (Get-Date).ToString("o"); run_id = $RunId; project_root = $root
            error = $_.Exception.Message; diagnostic_exit_code = 1; diagnostic_txt = $txtPath
            next_command = "powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1"
        } | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $jsonPath -Encoding UTF8
    } catch { }
    Write-Host $fallback -ForegroundColor Red
}

exit $exitCode
