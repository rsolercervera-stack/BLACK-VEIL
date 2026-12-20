#Requires -Version 5.1
<#
.SYNOPSIS
  Diagnostico integral de BLACK VEIL en un comando corto. No modifica el
  proyecto (solo escribe Tools\Logs\BV_LastDiagnostic.txt/.json).
  Analiza el ultimo informe de setup, logs de editor/build/tests, errores
  Python/Unreal, estado de recursos (texturas reales vs procedurales,
  materiales, sonidos, mapas, cache) y espacio libre.
.EXAMPLE
  .\Tools\Automation\DiagnoseBlackVeil.ps1
#>
param(
    [string]$ProjectRoot = "",
    [switch]$NoClipboard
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

$lines = @()
$lines += "BLACK VEIL - Diagnostico ($(Get-Date -Format 'yyyy-MM-dd HH:mm:ss'))"
$lines += "Proyecto: $root"

$gitCommit = "unknown"
$dirtyCount = -1
$gitCmd = Get-Command git -ErrorAction SilentlyContinue
if ($gitCmd) {
    Push-Location $root
    try {
        $sha = & $gitCmd.Source rev-parse HEAD 2>$null
        if ($LASTEXITCODE -eq 0 -and $sha) { $gitCommit = $sha.Trim() }
        $statusLines = & $gitCmd.Source status --short 2>$null
        if ($statusLines) { $dirtyCount = @($statusLines).Count } else { $dirtyCount = 0 }
    } catch { }
    finally { Pop-Location }
}
$freeGB = -1
$freeCmd = Get-Command Get-BVFreeGB -ErrorAction SilentlyContinue
if ($freeCmd) { $freeGB = Get-BVFreeGB -Path $root }
$lines += "Commit: $gitCommit | Cambios sin commitear: $dirtyCount | Espacio libre: $freeGB GB"

# ---- Ultimo informe de setup ----
$latestSetup = $null
$latestSetupPath = ""
$failedPhase = ""
$setupResult = "sin informe"
if (Test-Path -LiteralPath $vsLogs -PathType Container) {
    $setupJson = Get-ChildItem -LiteralPath $vsLogs -File -Filter "vertical-slice*.json" -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($setupJson) {
        $latestSetupPath = $setupJson.FullName
        try {
            $latestSetup = Get-Content -LiteralPath $setupJson.FullName -Raw | ConvertFrom-Json
            $setupResult = [string]$latestSetup.result
            foreach ($phase in @($latestSetup.phases)) {
                if ($phase.status -eq "failed" -and -not $failedPhase) { $failedPhase = [string]$phase.name }
            }
        } catch { $setupResult = "informe ilegible: $($_.Exception.Message)" }
    }
}
$lines += ""
$lines += "== Setup reciente =="
$lines += "Informe: $(if ($latestSetupPath) { $latestSetupPath } else { '(ninguno en Tools\Logs\vertical-slice)' })"
$lines += "Resultado: $setupResult | Fase fallida: $(if ($failedPhase) { $failedPhase } else { '(ninguna)' })"
if ($latestSetup) {
    foreach ($phase in @($latestSetup.phases)) {
        $lines += ("- [{0}] {1} ({2}s) {3}" -f $phase.status, $phase.name, $phase.duration_s, (Protect-BVLine -Line ([string]$phase.detail)))
    }
}

# ---- Errores recientes en logs ----
$lines += ""
$lines += "== Errores recientes (primeras ocurrencias) =="
$errorPattern = "Traceback|BV_RANGE_ERROR|BV_RANGE_TRACEBACK|LogPython: Error|LogUObjectGlobals.*(Error|Failed to load)|LogLinker.*Error|LogSavePackage.*(Error|Failed)|LogMaterial.*Error|error C[0-9]+|fatal error|LNK[0-9]+|Crash|Fatal error|Automation.*FAIL"
$errorEntries = @()
$logFiles = @()
foreach ($dir in @($vsLogs, $logsRoot)) {
    if (Test-Path -LiteralPath $dir -PathType Container) {
        $logFiles += @(Get-ChildItem -LiteralPath $dir -File -Filter "*.log" -ErrorAction SilentlyContinue)
    }
}
$logFiles = @($logFiles | Sort-Object LastWriteTime -Descending | Select-Object -First 10)
foreach ($logFile in $logFiles) {
    if ($errorEntries.Count -ge 12) { break }
    $errorMatches = @()
    try { $errorMatches = @(Select-String -LiteralPath $logFile.FullName -Pattern $errorPattern -Context 0,1 -ErrorAction Stop) } catch { $errorMatches = @() }
    foreach ($match in $errorMatches) {
        if ($errorEntries.Count -ge 12) { break }
        $rel = $logFile.FullName.Substring($root.Length).TrimStart("\")
        $headline = Protect-BVLine -Line $match.Line
        $follow = ""
        if ($match.Context -and $match.Context.PostContext -and @($match.Context.PostContext).Count -ge 1) {
            $follow = Protect-BVLine -Line (@($match.Context.PostContext)[0])
        }
        $errorEntries += @{
            file = $rel; line = $match.LineNumber; text = $headline
            context = $follow; modified = $logFile.LastWriteTime.ToString("o")
        }
        $lines += ("- {0}:{1}: {2}" -f $rel, $match.LineNumber, $headline)
        if ($follow) { $lines += ("    > {0}" -f $follow) }
    }
}
if ($errorEntries.Count -eq 0) { $lines += "- (sin errores reconocibles en los ultimos logs)" }

# ---- Recursos ----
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
$stagedImages = 0
$stagedDir = Join-Path $root "Tools\Assets\Downloads"
if (Test-Path -LiteralPath $stagedDir -PathType Container) {
    $stagedImages = @(Get-ChildItem -LiteralPath $stagedDir -Recurse -File -Include "*.jpg", "*.jpeg", "*.png" -ErrorAction SilentlyContinue).Count
}
$resolvedInfo = "sin resolved.json"
$resolvedPath = Join-Path $root "Tools\Assets\cache\resolved.json"
if (Test-Path -LiteralPath $resolvedPath -PathType Leaf) {
    try {
        $resolved = Get-Content -LiteralPath $resolvedPath -Raw | ConvertFrom-Json
        $resolvedInfo = "entradas={0}" -f @($resolved.entries).Count
    } catch { $resolvedInfo = "resolved.json ilegible" }
}

$rangeReport = $null
$rangeReportPath = Join-Path $savedDir "BVTrainingRangeReport.json"
if (Test-Path -LiteralPath $rangeReportPath -PathType Leaf) {
    try { $rangeReport = Get-Content -LiteralPath $rangeReportPath -Raw | ConvertFrom-Json } catch { $rangeReport = $null }
}
$rangeMap = Join-Path $contentDir "Maps\Development\L_TrainingRange.umap"
$labMap = Join-Path $contentDir "Maps\Development\L_PhysicsLab.umap"
$rangeBytes = if (Test-Path -LiteralPath $rangeMap -PathType Leaf) { (Get-Item -LiteralPath $rangeMap).Length } else { -1 }
$labBytes = if (Test-Path -LiteralPath $labMap -PathType Leaf) { (Get-Item -LiteralPath $labMap).Length } else { -1 }

$lines += ""
$lines += "== Recursos =="
$lines += "Texturas PH reales: $phCount | Procedurales: $procTexCount | Materiales M/MI: $matCount | Sonidos S_: $sndCount"
$lines += "Cache ($cacheDir): imagenes=$cacheImages | Staged Downloads: $stagedImages | $resolvedInfo"
$lines += "Mapa entrenamiento: $(if ($rangeReport) { $rangeReport.status } else { 'sin auditoria' }) bytes=$rangeBytes | Laboratorio bytes=$labBytes"
if ($rangeReport -and $rangeReport.audit) {
    $c = $rangeReport.audit.counts
    if ($c) { $lines += ("Actores mapa: total={0} static={1} targets={2} props={3} lights={4} starts={5} materiales={6}" -f $c.total, $c.static_mesh, $c.targets, $c.props, ($c.point_lights + $c.spot_lights), $c.player_starts, $c.materials_assigned) }
    if ($rangeReport.audit.failures) {
        foreach ($failure in @($rangeReport.audit.failures)) { $lines += ("- FALLO MAPA: {0}" -f (Protect-BVLine -Line ([string]$failure))) }
    }
}

# ---- Recomendacion ----
$nextCommand = "powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1"
if ($failedPhase -match "Range|TrainingRange|12") {
    $nextCommand = "powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1 -FromStage GenerateTrainingRange -Repair"
} elseif ($failedPhase -match "Material|Texture|ImportTextures|GenerateMaterials") {
    $nextCommand = "powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1 -FromStage ImportTextures -Repair"
} elseif ($failedPhase -match "Build|Compil") {
    $nextCommand = "powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1 -FromStage Build"
} elseif ($failedPhase -match "Test|Prueba") {
    $nextCommand = "powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1 -FromStage AutomationTests"
} elseif ($setupResult -eq "ok" -or $setupResult -like "ok*") {
    $nextCommand = "powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\LaunchVerticalSlice.ps1"
}
$lines += ""
$lines += "== Recomendacion =="
$lines += "Siguiente comando:"
$lines += $nextCommand

if ($lines.Count -gt 160) {
    $lines = @($lines[0..154]) + @("... (resumen truncado a 160 lineas; detalle en los logs)")
}

New-Item -ItemType Directory -Force -Path $logsRoot | Out-Null
$txtPath = Join-Path $logsRoot "BV_LastDiagnostic.txt"
$jsonPath = Join-Path $logsRoot "BV_LastDiagnostic.json"
$shortText = ($lines -join "`r`n")
$shortText | Set-Content -LiteralPath $txtPath -Encoding UTF8

$diagnostic = [ordered]@{
    date = (Get-Date).ToString("o")
    project_root = $root
    git_commit = $gitCommit
    dirty_files = $dirtyCount
    free_gb = $freeGB
    latest_setup = $latestSetupPath
    setup_result = $setupResult
    failed_phase = $failedPhase
    errors = @($errorEntries)
    resources = @{
        polyhaven_textures = $phCount
        procedural_textures = $procTexCount
        materials = $matCount
        sounds = $sndCount
        cache_dir = $cacheDir
        cache_images = $cacheImages
        staged_images = $stagedImages
        resolved = $resolvedInfo
    }
    range_map_bytes = $rangeBytes
    lab_map_bytes = $labBytes
    range_report_status = $(if ($rangeReport) { [string]$rangeReport.status } else { "none" })
    diagnostic_txt = $txtPath
    next_command = $nextCommand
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
exit 0
