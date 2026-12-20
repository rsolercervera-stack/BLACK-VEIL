#Requires -Version 5.1
<#
.SYNOPSIS
  Funciones comunes del orquestador de vertical slice de BLACK VEIL.
  Compatible con Windows PowerShell 5.1. Sin sintaxis de PowerShell 7.
  No modifica ExecutionPolicy, no mata procesos, no usa git reset/clean.
#>

function Get-BVProjectRoot {
    param([string]$Requested = "")
    if ($Requested) { return (Resolve-Path -LiteralPath $Requested).Path }
    # Tools\Automation\<module> -> root is two levels up.
    return (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..\..")).Path
}

function Get-BVEngineVersion {
    param([string]$EngineRoot)
    $versionFile = Join-Path $EngineRoot "Engine\Build\Build.version"
    if (-not (Test-Path -LiteralPath $versionFile -PathType Leaf)) { return "" }
    try {
        $v = Get-Content -LiteralPath $versionFile -Raw | ConvertFrom-Json
        return "{0}.{1}.{2}" -f $v.MajorVersion, $v.MinorVersion, $v.PatchVersion
    } catch { return "" }
}

function Find-BVEngineRoot {
    param([string]$Requested = "")
    $candidates = @()
    if ($Requested) { $candidates += $Requested }
    if ($env:UE_ROOT) { $candidates += $env:UE_ROOT }
    if ($env:UNREAL_ENGINE_ROOT) { $candidates += $env:UNREAL_ENGINE_ROOT }
    $candidates += "C:\Program Files\Epic Games\UE_5.4"
    foreach ($candidate in $candidates) {
        if (-not $candidate) { continue }
        $exe = Join-Path $candidate "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
        if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { continue }
        $version = Get-BVEngineVersion -EngineRoot $candidate
        if ($version -like "5.4.*") { return $candidate }
        Write-Host "[BV] Motor encontrado en $candidate pero version '$version' (se requiere familia 5.4; objetivo 5.4.4)." -ForegroundColor Yellow
    }
    return ""
}

function Test-BVEditorRunning {
    $names = @()
    foreach ($name in @("UnrealEditor", "UnrealEditor-Cmd")) {
        $proc = Get-Process -Name $name -ErrorAction SilentlyContinue
        if ($proc) { $names += $name }
    }
    return $names
}

function Get-BVFreeGB {
    param([string]$Path)
    $root = [System.IO.Path]::GetPathRoot($Path)
    $driveName = $root.Substring(0, 1)
    $drive = Get-PSDrive -Name $driveName -ErrorAction SilentlyContinue
    if ($null -eq $drive) { return -1 }
    return [math]::Round($drive.Free / 1GB, 1)
}

function Find-BVPython {
    param([string]$EngineRoot = "")
    $pythonCmd = Get-Command python -ErrorAction SilentlyContinue
    if ($pythonCmd) { return @{ Exe = $pythonCmd.Source; Prefix = @() } }
    $pyCmd = Get-Command py -ErrorAction SilentlyContinue
    if ($pyCmd) { return @{ Exe = $pyCmd.Source; Prefix = @("-3") } }
    if ($EngineRoot) {
        $bundled = Get-ChildItem -Path (Join-Path $EngineRoot "Engine\Binaries\ThirdParty") `
            -Filter "python.exe" -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($bundled) { return @{ Exe = $bundled.FullName; Prefix = @() } }
    }
    return $null
}

function Invoke-BVPythonScript {
    param(
        [hashtable]$Python,
        [string[]]$Arguments,
        [string]$LogFile = ""
    )
    $allArgs = @()
    if ($Python.Prefix) { $allArgs += $Python.Prefix }
    $allArgs += $Arguments
    if ($LogFile) {
        & $Python.Exe @allArgs 2>&1 | Tee-Object -FilePath $LogFile | Out-Null
    } else {
        & $Python.Exe @allArgs
    }
    return $LASTEXITCODE
}

function Invoke-BVEditorPython {
    param(
        [string]$EngineRoot,
        [string]$ProjectFile,
        [string]$ScriptPath,
        [string]$Mode,
        [string]$LogFile
    )
    $editorCmd = Join-Path $EngineRoot "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
    $arguments = @(
        "`"$ProjectFile`"",
        "-run=pythonscript",
        "`"-script=$ScriptPath`"",
        $Mode,
        "-unattended", "-nopause", "-nosplash",
        "-NullRHI", "-NoSound",
        "-stdout", "-FullStdOutLogOutput",
        "-DisablePlugins=AndroidFileServer",
        "`"-abslog=$LogFile`""
    )
    Write-Host "[BV] Editor Python: $ScriptPath $Mode" -ForegroundColor DarkCyan
    Write-Host "[BV] Log: $LogFile"
    & $editorCmd @arguments 2>&1 | Tee-Object -FilePath $LogFile | Out-Null
    return $LASTEXITCODE
}

function New-BVPhaseRecord {
    param([string]$Name)
    return @{
        name = $Name
        status = "pending"
        detail = ""
        duration_s = 0
    }
}

function Invoke-BVPhase {
    param(
        [hashtable]$Record,
        [scriptblock]$Body
    )
    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    try {
        $detail = & $Body
        $Record.status = "ok"
        if ($detail) { $Record.detail = [string]$detail }
    } catch {
        $Record.status = "failed"
        $Record.detail = $_.Exception.Message
        Write-Host "[BV] FASE FALLIDA: $($Record.name) - $($_.Exception.Message)" -ForegroundColor Red
    }
    $watch.Stop()
    $Record.duration_s = [math]::Round($watch.Elapsed.TotalSeconds, 1)
    return $Record
}

function Backup-BVContent {
    param([string]$ProjectRoot)
    $backupBase = Join-Path $env:LOCALAPPDATA "BlackVeilBackups"
    $stamp = Get-Date -Format "yyyyMMdd-HHmmss"
    $backupDir = Join-Path $backupBase $stamp
    New-Item -ItemType Directory -Force -Path $backupDir | Out-Null

    $targets = @("Content\BlackVeil", "Config")
    $manifestFiles = @()
    foreach ($relative in $targets) {
        $source = Join-Path $ProjectRoot $relative
        if (-not (Test-Path -LiteralPath $source)) { continue }
        $dest = Join-Path $backupDir $relative
        Copy-Item -LiteralPath $source -Destination $dest -Recurse -Force
        $files = Get-ChildItem -LiteralPath $dest -Recurse -File
        foreach ($file in $files) {
            $rel = $file.FullName.Substring($backupDir.Length + 1)
            $hash = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
            $manifestFiles += @{ path = $rel; sha256 = $hash; size = $file.Length }
        }
    }
    $manifestPath = Join-Path $backupDir "backup_manifest.json"
    @{ created = (Get-Date).ToString("o"); files = $manifestFiles } |
        ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $manifestPath -Encoding UTF8
    return $backupDir
}

function Restore-BVBackup {
    param(
        [string]$ProjectRoot,
        [string]$BackupDir
    )
    $manifestPath = Join-Path $BackupDir "backup_manifest.json"
    if (-not (Test-Path -LiteralPath $manifestPath -PathType Leaf)) {
        throw "No se encuentra backup_manifest.json en $BackupDir"
    }
    $manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
    $restored = 0
    $mismatches = 0
    foreach ($entry in $manifest.files) {
        $source = Join-Path $BackupDir $entry.path
        $dest = Join-Path $ProjectRoot $entry.path
        if (-not (Test-Path -LiteralPath $source -PathType Leaf)) {
            $mismatches += 1
            continue
        }
        $destDir = Split-Path $dest -Parent
        New-Item -ItemType Directory -Force -Path $destDir | Out-Null
        Copy-Item -LiteralPath $source -Destination $dest -Force
        $hash = (Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash
        if ($hash -ne $entry.sha256) { $mismatches += 1 }
        $restored += 1
    }
    return @{ restored = $restored; mismatches = $mismatches }
}

function Get-BVShortReport {
    param([hashtable]$Data)
    $lines = @()
    $lines += "BLACK VEIL vertical slice - resumen corto"
    $lines += "Fecha: $($Data.date) | Motor: $($Data.engine_version) | Commit: $($Data.git_commit)"
    $lines += "Resultado global: $($Data.result)"
    foreach ($phase in $Data.phases) {
        $lines += ("- {0}: {1} ({2}s) {3}" -f $phase.name, $phase.status, $phase.duration_s, $phase.detail)
    }
    if ($Data.backup_path) { $lines += "Copia de seguridad: $($Data.backup_path)" }
    $lines += "Informe completo: $($Data.report_json)"
    $lines += "Siguiente paso: $($Data.next_step)"
    return ($lines -join "`r`n")
}

function Write-BVReport {
    param(
        [string]$ProjectRoot,
        [hashtable]$Data,
        [string]$Tag = "vertical-slice"
    )
    $logDir = Join-Path $ProjectRoot ("Tools\Logs\vertical-slice")
    New-Item -ItemType Directory -Force -Path $logDir | Out-Null
    $stamp = Get-Date -Format "yyyyMMdd-HHmmss"
    $jsonPath = Join-Path $logDir "$Tag-$stamp.json"
    $txtPath = Join-Path $logDir "$Tag-$stamp.txt"
    $shortPath = Join-Path $logDir "$Tag-$stamp.short.txt"
    $Data.report_json = $jsonPath
    $Data | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $jsonPath -Encoding UTF8

    $txt = @()
    $txt += "BLACK VEIL - Informe $Tag"
    $txt += ("Fecha: {0}" -f $Data.date)
    $txt += ("Motor: {0} ({1})" -f $Data.engine_version, $Data.engine_path)
    $txt += ("Commit: {0}" -f $Data.git_commit)
    $txt += ("Resultado: {0}" -f $Data.result)
    $txt += ""
    $txt += "Fases:"
    foreach ($phase in $Data.phases) {
        $txt += ("- [{0}] {1} ({2}s) {3}" -f $phase.status, $phase.name, $phase.duration_s, $phase.detail)
    }
    $txt += ""
    $txt += ("Build: {0}" -f $Data.build_result)
    $txt += ("Tests: {0}" -f $Data.tests_result)
    $txt += ("Descargas/verificacion de assets: {0}" -f $Data.assets_result)
    $txt += ("Copia de seguridad: {0}" -f $Data.backup_path)
    $txt += ("Logs: {0}" -f $Data.logs_path)
    $txt += ("Siguiente paso: {0}" -f $Data.next_step)
    $txt -join "`r`n" | Set-Content -LiteralPath $txtPath -Encoding UTF8

    Get-BVShortReport -Data $Data | Set-Content -LiteralPath $shortPath -Encoding UTF8
    Write-Host ""
    Write-Host "Informe completo: $jsonPath" -ForegroundColor Cyan
    Write-Host "Informe legible:  $txtPath"
    Write-Host "Resumen corto (copiar al chat): $shortPath" -ForegroundColor Cyan
    Get-Content -LiteralPath $shortPath
    return @{ Json = $jsonPath; Txt = $txtPath; Short = $shortPath }
}

function Get-BVProjectVersion {
    param([string]$ProjectRoot)
    $gameIni = Join-Path $ProjectRoot "Config\DefaultGame.ini"
    if (Test-Path -LiteralPath $gameIni -PathType Leaf) {
        $match = Select-String -LiteralPath $gameIni -Pattern "^ProjectVersion=(.+)$" | Select-Object -First 1
        if ($match) { return $match.Matches[0].Groups[1].Value.Trim() }
    }
    return "unknown"
}

function Get-BVGitCommit {
    param([string]$ProjectRoot)
    $git = Get-Command git -ErrorAction SilentlyContinue
    if (-not $git) { return "unknown (git no encontrado)" }
    Push-Location $ProjectRoot
    try {
        $sha = & $git.Source rev-parse --short HEAD 2>$null
        if ($LASTEXITCODE -eq 0 -and $sha) { return $sha.Trim() }
    } catch { }
    Pop-Location
    return "unknown"
}

Export-ModuleMember -Function Get-BVProjectRoot, Get-BVEngineVersion, Find-BVEngineRoot, `
    Test-BVEditorRunning, Get-BVFreeGB, Find-BVPython, Invoke-BVPythonScript, `
    Invoke-BVEditorPython, New-BVPhaseRecord, Invoke-BVPhase, Backup-BVContent, `
    Restore-BVBackup, Get-BVShortReport, Write-BVReport, Get-BVProjectVersion, Get-BVGitCommit
