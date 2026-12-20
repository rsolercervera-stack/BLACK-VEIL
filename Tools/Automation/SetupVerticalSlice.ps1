#Requires -Version 5.1
<#
.SYNOPSIS
  Orquestador unico del vertical slice de BLACK VEIL (Phase 012-020).
  Prepara el proyecto en un solo comando: deteccion, copia de seguridad,
  validacion estatica, assets CC0 + procedurales, compilacion C++,
  generacion de materiales/audio/campo de entrenamiento, configuracion
  del jugador, verificacion en instancia independiente y pruebas.
  Idempotente y reanudable. No mata procesos; si el editor esta abierto
  se detiene de forma segura. Ver Tools\Automation\README.md.
.EXAMPLE
  powershell -ExecutionPolicy Bypass -File .\Tools\Automation\SetupVerticalSlice.ps1
.EXAMPLE
  .\Tools\Automation\SetupVerticalSlice.ps1 -Offline -SkipDownloads
#>
param(
    [string]$EngineRoot = "",
    [string]$ProjectRoot = "",
    [double]$MaxDownloadGB = 5.0,
    [switch]$DryRun,
    [switch]$Offline,
    [switch]$SkipDownloads,
    [switch]$SkipBuild,
    [switch]$SkipTests,
    [switch]$VerifyOnly,
    [switch]$Resume,
    [switch]$Launch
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
    build_result = "not-run"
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
    Write-BVReport -ProjectRoot $root -Data $report -Tag "vertical-slice" | Out-Null
    exit $Code
}

Write-Host "=== BLACK VEIL - Setup vertical slice ===" -ForegroundColor Cyan
Write-Host "Proyecto: $root"
if ($DryRun) { Write-Host "MODO DryRun: no se escribe nada en el proyecto." -ForegroundColor Yellow }
if ($Offline) { Write-Host "MODO Offline: sin descargas; se usan assets procedurales." -ForegroundColor Yellow }
if ($Resume) { Write-Host "MODO Resume: pasos idempotentes; se omite una copia reciente de hoy si existe." -ForegroundColor Yellow }

# ---------------------------------------------------------------- deteccion
$detect = Add-Phase "01-deteccion"
Invoke-BVPhase $detect {
    if (-not (Test-Path -LiteralPath $uproject -PathType Leaf)) {
        throw "No se encuentra BlackVeil.uproject en $root"
    }
    $running = Test-BVEditorRunning
    if ($running.Count -gt 0 -and -not $DryRun) {
        throw "EDITOR_ABIERTO: cierra Unreal Editor y vuelve a ejecutar (procesos: $($running -join ', ')). No se mata ningun proceso."
    }
    $report.engine_path = Find-BVEngineRoot -Requested $EngineRoot
    if (-not $report.engine_path) {
        throw "No se encontro Unreal Engine 5.4.x. Usa -EngineRoot o instala UE 5.4.4."
    }
    $report.engine_version = Get-BVEngineVersion -EngineRoot $report.engine_path
    $freeGB = Get-BVFreeGB -Path $root
    if ($freeGB -ge 0 -and $freeGB -lt 30) {
        throw "Espacio libre insuficiente: ${freeGB} GB (minimo recomendado 30 GB, preferido >40 GB)."
    }
    $python = Find-BVPython -EngineRoot $report.engine_path
    if (-not $python) {
        throw "No se encontro Python (sistema ni bundled de UE). Instala Python 3 o define PATH."
    }
    $gitCmd = Get-Command git -ErrorAction SilentlyContinue
    if (-not $gitCmd) { Write-Host "[BV] Aviso: git no encontrado (ok para ejecutar, sin commit info)." -ForegroundColor Yellow }
    else {
        $lfs = & $gitCmd.Source lfs version 2>$null
        if ($LASTEXITCODE -ne 0) { Write-Host "[BV] Aviso: Git LFS no disponible; los .uasset locales ya presentes no se tocan." -ForegroundColor Yellow }
    }
    "UE $($report.engine_version) en $($report.engine_path); libre ${freeGB} GB; python OK"
} | Out-Null

if ($detect.status -ne "ok") {
    if ($detect.detail -like "EDITOR_ABIERTO*") { Stop-WithReport 3 "Cierra Unreal Editor y reejecuta el mismo comando." }
    Stop-WithReport 10 "Revisa la deteccion (motor UE 5.4.4, espacio >30 GB, Python) y reejecuta."
}

$engine = $report.engine_path
$python = Find-BVPython -EngineRoot $engine

if ($VerifyOnly) {
    Write-Host "Modo VerifyOnly: solo validacion + verificacion de persistencia + pruebas." -ForegroundColor Cyan

    $vStatic = Add-Phase "02-validacion-estatica"
    Invoke-BVPhase $vStatic {
        $code = Invoke-BVPythonScript -Python $python -Arguments @((Join-Path $root "Tools\Validation\validate_project.py")) `
            -LogFile (Join-Path $logsDir "validate.log")
        if ($code -ne 0) { throw "Validador estatico con codigo $code. Ver vertical-slice\validate.log" }
        "OK"
    } | Out-Null

    $vEditor = Add-Phase "03-verificacion-aria"
    Invoke-BVPhase $vEditor {
        $log1 = Join-Path $logsDir "verify-configure.log"
        $code1 = Invoke-BVEditorPython -EngineRoot $engine -ProjectFile $uproject `
            -ScriptPath (Join-Path $root "Tools\Editor\bv_configure_vertical_slice.py") -Mode "VERIFY" -LogFile $log1
        if ($code1 -ne 0) { throw "bv_configure VERIFY codigo $code1. Ver $log1" }
        $log2 = Join-Path $logsDir "verify-visual.log"
        $code2 = Invoke-BVEditorPython -EngineRoot $engine -ProjectFile $uproject `
            -ScriptPath (Join-Path $root "Tools\Editor\bv_verify_visual_assets.py") -Mode "VERIFY" -LogFile $log2
        if ($code2 -ne 0) { throw "bv_verify_visual codigo $code2. Ver $log2" }
        "Persistencia y assets visuales OK"
    } | Out-Null

    $vTests = Add-Phase "04-pruebas"
    if ($SkipTests -or $DryRun) {
        $vTests.status = "skipped"
        $report.tests_result = "skipped"
    } else {
        Invoke-BVPhase $vTests {
            & (Join-Path $root "Tools\Testing\RunTests.ps1") -EngineRoot $engine 2>&1 |
                Tee-Object -FilePath (Join-Path $logsDir "run-tests.log") | Out-Null
            if ($LASTEXITCODE -ne 0) { throw "RunTests.ps1 codigo $LASTEXITCODE. Ver run-tests.log" }
            "OK"
        } | Out-Null
        if ($vTests.status -eq "ok") { $report.tests_result = "ok" } else { $report.tests_result = "failed" }
    }

    if ($vStatic.status -ne "ok" -or $vEditor.status -ne "ok" -or ($report.tests_result -eq "failed")) {
        Stop-WithReport 20 "Revisa los logs en Tools\Logs\vertical-slice y pega el resumen corto al agente."
    }
    $report.result = "ok (verify-only)"
    $report.next_step = "Abre el proyecto y entra en L_TrainingRange (F1 = herramientas dev)."
    Write-BVReport -ProjectRoot $root -Data $report -Tag "vertical-slice-verify" | Out-Null
    exit 0
}

# ---------------------------------------------------------------- copia seguridad
$backupPhase = Add-Phase "02-copia-seguridad"
if ($DryRun) {
    $backupPhase.status = "skipped"
    $backupPhase.detail = "DryRun"
} elseif ($Resume) {
    $today = Get-Date -Format "yyyyMMdd*"
    $existing = Get-ChildItem -Path (Join-Path $env:LOCALAPPDATA "BlackVeilBackups") -Directory `
        -ErrorAction SilentlyContinue | Where-Object { $_.Name -like $today } | Sort-Object Name -Descending | Select-Object -First 1
    if ($existing) {
        $report.backup_path = $existing.FullName
        $backupPhase.status = "ok"
        $backupPhase.detail = "Reutilizada: $($existing.FullName)"
    } else {
        Invoke-BVPhase $backupPhase {
            $report.backup_path = Backup-BVContent -ProjectRoot $root
            "Copia en $($report.backup_path)"
        } | Out-Null
    }
} else {
    Invoke-BVPhase $backupPhase {
        $report.backup_path = Backup-BVContent -ProjectRoot $root
        "Copia en $($report.backup_path)"
    } | Out-Null
}
if ($backupPhase.status -eq "failed") {
    Stop-WithReport 11 "No se pudo crear la copia de seguridad; no se continua sin red de seguridad."
}

# ---------------------------------------------------------------- validacion estatica
$staticPhase = Add-Phase "03-validacion-estatica"
Invoke-BVPhase $staticPhase {
    $code = Invoke-BVPythonScript -Python $python -Arguments @((Join-Path $root "Tools\Validation\validate_project.py")) `
        -LogFile (Join-Path $logsDir "validate.log")
    if ($code -ne 0) { throw "Validador estatico codigo $code. Ver validate.log" }
    "OK (log en Tools\Logs\vertical-slice\validate.log)"
} | Out-Null
if ($staticPhase.status -ne "ok") {
    Stop-WithReport 12 "Corrige los fallos del validador estatico y reejecuta (los pasos son idempotentes)."
}

# ---------------------------------------------------------------- assets CC0
$assetPhase = Add-Phase "04-assets-cc0"
if ($Offline) {
    $assetPhase.status = "skipped"
    $assetPhase.detail = "Offline: solo procedurales"
    $report.assets_result = "offline (procedural)"
} elseif ($SkipDownloads) {
    $assetPhase.status = "skipped"
    $assetPhase.detail = "SkipDownloads"
    $report.assets_result = "skipped by flag"
} elseif ($DryRun) {
    $assetPhase.status = "skipped"
    $assetPhase.detail = "DryRun (resolver/descarga omitidos)"
    $report.assets_result = "dry-run"
} else {
    Invoke-BVPhase $assetPhase {
        $assetsDir = Join-Path $root "Tools\Assets"
        $cacheDir = Join-Path $env:LOCALAPPDATA "BlackVeilAssetCache"
        $codeResolve = Invoke-BVPythonScript -Python $python -Arguments @(
            (Join-Path $assetsDir "resolve_assets.py"),
            "--manifest", (Join-Path $assetsDir "asset_manifest.json"),
            "--out", (Join-Path $assetsDir "cache\resolved.json")) -LogFile (Join-Path $logsDir "resolve-assets.log")
        if ($codeResolve -ne 0) { throw "resolve_assets.py codigo $codeResolve (revisa red/API PolyHaven). Ver resolve-assets.log" }
        $codeDownload = Invoke-BVPythonScript -Python $python -Arguments @(
            (Join-Path $assetsDir "download_assets.py"),
            "--resolved", (Join-Path $assetsDir "cache\resolved.json"),
            "--cache", $cacheDir,
            "--max-total-gb", [string]$MaxDownloadGB) -LogFile (Join-Path $logsDir "download-assets.log")
        if ($codeDownload -ne 0) { throw "download_assets.py codigo $codeDownload. Ver download-assets.log" }
        # Copiar al arbol del proyecto (ignorado por Git) para la importacion en editor.
        $resolved = Get-Content -LiteralPath (Join-Path $assetsDir "cache\resolved.json") -Raw | ConvertFrom-Json
        $downloadsRoot = Join-Path $assetsDir "Downloads"
        foreach ($entry in $resolved.entries) {
            $destEntry = Join-Path $downloadsRoot $entry.id
            New-Item -ItemType Directory -Force -Path $destEntry | Out-Null
            foreach ($prop in $entry.files.PSObject.Properties) {
                $srcFile = Join-Path $cacheDir (Join-Path $entry.resolved_id $prop.Value.filename)
                if (Test-Path -LiteralPath $srcFile -PathType Leaf) {
                    Copy-Item -LiteralPath $srcFile -Destination $destEntry -Force
                }
            }
        }
        $codeVerify = Invoke-BVPythonScript -Python $python -Arguments @(
            (Join-Path $assetsDir "verify_assets.py"),
            "--manifest", (Join-Path $assetsDir "asset_manifest.json"),
            "--resolved", (Join-Path $assetsDir "cache\resolved.json"),
            "--cache", $cacheDir,
            "--require-downloaded") -LogFile (Join-Path $logsDir "verify-assets.log")
        if ($codeVerify -ne 0) { throw "verify_assets.py codigo $codeVerify. Ver verify-assets.log" }
        "CC0 resueltos/descargados/verificados en $cacheDir"
    } | Out-Null
    if ($assetPhase.status -eq "ok") { $report.assets_result = "ok (cache local)" }
    else { $report.assets_result = "failed (ver log; se continua con procedurales)" }
}

# ---------------------------------------------------------------- procedurales
$procPhase = Add-Phase "05-procedurales"
if ($DryRun) {
    $procPhase.status = "skipped"
    $procPhase.detail = "DryRun"
} else {
    Invoke-BVPhase $procPhase {
        $codeTex = Invoke-BVPythonScript -Python $python -Arguments @(
            (Join-Path $root "Tools\Assets\generate_procedural_textures.py")) `
            -LogFile (Join-Path $logsDir "procedural-textures.log")
        if ($codeTex -ne 0) { throw "generate_procedural_textures codigo $codeTex" }
        $codeAudio = Invoke-BVPythonScript -Python $python -Arguments @(
            (Join-Path $root "Tools\Audio\generate_provisional_audio.py")) `
            -LogFile (Join-Path $logsDir "procedural-audio.log")
        if ($codeAudio -ne 0) { throw "generate_provisional_audio codigo $codeAudio" }
        "Texturas y audio procedurales generados (carpetas Generated, ignoradas por Git)"
    } | Out-Null
}
if ($procPhase.status -eq "failed") {
    Stop-WithReport 13 "Revisa los logs procedurales; sin WAVs el paso de audio no puede continuar."
}

# ---------------------------------------------------------------- compilacion
$buildPhase = Add-Phase "06-compilacion"
if ($SkipBuild) {
    $buildPhase.status = "skipped"
    $buildPhase.detail = "SkipBuild"
    $report.build_result = "skipped by flag"
} elseif ($DryRun) {
    $buildPhase.status = "skipped"
    $buildPhase.detail = "DryRun"
    $report.build_result = "dry-run"
} else {
    Invoke-BVPhase $buildPhase {
        $buildBat = Join-Path $engine "Engine\Build\BatchFiles\Build.bat"
        $buildLog = Join-Path $logsDir "build-editor.log"
        & $buildBat BlackVeilEditor Win64 Development "-Project=$uproject" -WaitMutex -NoHotReload -MaxParallelActions=3 2>&1 |
            Tee-Object -FilePath $buildLog | Out-Null
        $code = $LASTEXITCODE
        if ($code -ne 0) {
            $firstErrors = Select-String -Path $buildLog -Pattern "error C|error :|fatal error" | Select-Object -First 5
            foreach ($line in $firstErrors) { Write-Host $line.Line -ForegroundColor Red }
            throw "Compilacion BlackVeilEditor fallo con codigo $code. Log: $buildLog"
        }
        "BlackVeilEditor Win64 Development OK (log: build-editor.log)"
    } | Out-Null
    if ($buildPhase.status -eq "ok") { $report.build_result = "ok" } else { $report.build_result = "failed" }
}
if ($buildPhase.status -eq "failed") {
    Stop-WithReport 20 "Pega el primer error del log build-editor.log al agente (no toda la cascada)."
}

# ---------------------------------------------------------------- pasos de editor
$editorPhase = Add-Phase "07-editor-materiales-audio-rango-config"
if ($DryRun) {
    $editorPhase.status = "skipped"
    $editorPhase.detail = "DryRun"
} else {
    Invoke-BVPhase $editorPhase {
        $steps = @(
            @{ Script = "Tools\Editor\bv_generate_materials.py"; Mode = "UPSERT"; Log = "editor-materials.log" },
            @{ Script = "Tools\Editor\bv_import_audio.py"; Mode = "IMPORT"; Log = "editor-audio.log" },
            @{ Script = "Tools\Editor\bv_generate_training_range.py"; Mode = "CREATE"; Log = "editor-range.log" },
            @{ Script = "Tools\Editor\bv_configure_vertical_slice.py"; Mode = "CONFIGURE"; Log = "editor-configure.log" }
        )
        foreach ($step in $steps) {
            $code = Invoke-BVEditorPython -EngineRoot $engine -ProjectFile $uproject `
                -ScriptPath (Join-Path $root $step.Script) -Mode $step.Mode `
                -LogFile (Join-Path $logsDir $step.Log)
            if ($code -ne 0) {
                throw "$($step.Script) $($step.Mode) codigo $code. Ver $($step.Log)"
            }
        }
        "Materiales + audio + L_TrainingRange + loadout configurados"
    } | Out-Null
}
if ($editorPhase.status -eq "failed") {
    Stop-WithReport 21 "Revisa el log del paso de editor indicado y pega al agente las lineas BV_* de error."
}

# ---------------------------------------------------------------- verificacion independiente
$verifyPhase = Add-Phase "08-verificacion-persistencia"
if ($DryRun) {
    $verifyPhase.status = "skipped"
    $verifyPhase.detail = "DryRun"
} else {
    Invoke-BVPhase $verifyPhase {
        $code1 = Invoke-BVEditorPython -EngineRoot $engine -ProjectFile $uproject `
            -ScriptPath (Join-Path $root "Tools\Editor\bv_configure_vertical_slice.py") -Mode "VERIFY" `
            -LogFile (Join-Path $logsDir "verify-configure.log")
        if ($code1 -ne 0) { throw "bv_configure VERIFY codigo $code1 (la persistencia fallo). Ver verify-configure.log" }
        $code2 = Invoke-BVEditorPython -EngineRoot $engine -ProjectFile $uproject `
            -ScriptPath (Join-Path $root "Tools\Editor\bv_verify_visual_assets.py") -Mode "VERIFY" `
            -LogFile (Join-Path $logsDir "verify-visual.log")
        if ($code2 -ne 0) { throw "bv_verify_visual codigo $code2. Ver verify-visual.log" }
        "Instancia independiente: BP/loadout/materiales/audio/rango persisten"
    } | Out-Null
}
if ($verifyPhase.status -eq "failed") {
    Stop-WithReport 22 "La verificacion independiente fallo; revisa verify-*.log antes de abrir el editor."
}

# ---------------------------------------------------------------- pruebas
$testsPhase = Add-Phase "09-pruebas-unreal"
if ($SkipTests) {
    $testsPhase.status = "skipped"
    $testsPhase.detail = "SkipTests"
    $report.tests_result = "skipped by flag"
} elseif ($DryRun) {
    $testsPhase.status = "skipped"
    $testsPhase.detail = "DryRun"
    $report.tests_result = "dry-run"
} else {
    Invoke-BVPhase $testsPhase {
        & (Join-Path $root "Tools\Testing\RunTests.ps1") -EngineRoot $engine 2>&1 |
            Tee-Object -FilePath (Join-Path $logsDir "run-tests.log") | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "RunTests.ps1 codigo $LASTEXITCODE. Ver run-tests.log" }
        "RunTests OK (incluye automatizacion Unreal)"
    } | Out-Null
    if ($testsPhase.status -eq "ok") { $report.tests_result = "ok" } else { $report.tests_result = "failed" }
}

# ---------------------------------------------------------------- informe + launch
$report.result = "ok"
if ($assetPhase.status -eq "failed") { $report.result = "ok con avisos (assets CC0 no verificados; procedurales activos)" }
if ($report.tests_result -eq "failed") { $report.result = "failed (pruebas)" }
$report.next_step = "Abre L_TrainingRange: .\Tools\Automation\LaunchVerticalSlice.ps1 (o -Launch en este script)."
$reportPaths = Write-BVReport -ProjectRoot $root -Data $report -Tag "vertical-slice"

if ($report.result -like "failed*") { exit 30 }

if ($Launch) {
    Write-Host "Lanzando editor grafico en L_TrainingRange..." -ForegroundColor Cyan
    & (Join-Path $PSScriptRoot "LaunchVerticalSlice.ps1") -EngineRoot $engine -ProjectRoot $root
    $launchCode = $LASTEXITCODE
    if ($launchCode -ne 0) { exit $launchCode }
}
exit 0
