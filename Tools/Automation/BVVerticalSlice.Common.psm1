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

function Get-BVAssetCacheDir {
    # Official local cache: BV_ASSET_CACHE wins, then %LOCALAPPDATA%, then a
    # project-local fallback (never used on the owner's Windows PC).
    param([string]$ProjectRoot = "")
    if ($env:BV_ASSET_CACHE) { return $env:BV_ASSET_CACHE }
    if ($env:LOCALAPPDATA) { return (Join-Path $env:LOCALAPPDATA "BlackVeilAssetCache") }
    if ($ProjectRoot) { return (Join-Path $ProjectRoot "Tools\Assets\cache\downloads") }
    return (Join-Path $PSScriptRoot "..\Assets\cache\downloads")
}

function Get-BVLogStem {
    param([string]$LogFile)
    if ($LogFile -like "*.log") { return $LogFile.Substring(0, $LogFile.Length - 4) }
    return $LogFile
}

function Format-BVProcessArgument {
    # Windows quoting rules expected by the MSVC CRT (same algorithm as
    # Python subprocess.list2cmdline): quote when the argument is empty or
    # contains space/tab/quote; inside quotes, double every backslash run
    # that precedes an embedded quote or the closing quote, and escape
    # embedded quotes with one backslash. The previous version did not
    # double backslashes before embedded quotes, corrupting arguments like
    # 'a\"b' (HOTFIX 014, TestProcessRunner test 13).
    param([string]$Argument)
    if ($null -eq $Argument -or $Argument -eq "") { return '""' }
    if ($Argument -notmatch '[\s"]') { return $Argument }
    $sb = New-Object System.Text.StringBuilder
    [void]$sb.Append('"')
    $backslashes = 0
    foreach ($ch in $Argument.ToCharArray()) {
        if ($ch -eq '\') {
            $backslashes++
        } elseif ($ch -eq '"') {
            [void]$sb.Append(('\' * ($backslashes * 2 + 1)))
            [void]$sb.Append('"')
            $backslashes = 0
        } else {
            if ($backslashes -gt 0) {
                [void]$sb.Append(('\' * $backslashes))
                $backslashes = 0
            }
            [void]$sb.Append($ch)
        }
    }
    if ($backslashes -gt 0) { [void]$sb.Append(('\' * ($backslashes * 2))) }
    [void]$sb.Append('"')
    return $sb.ToString()
}

function Get-BVCmdBatchRawArguments {
    # Builds the RawArguments string for invoking a .bat through cmd.exe:
    #   /d /s /c ""<batch>" <args...>"
    # HOTFIX 015: without /s, cmd.exe /c REMOVES the first and last quote
    # characters of a command that starts with a quote. The old manual form
    # '/c ""<bat>" ... "-Project=<path>" -WaitMutex ...' had no closing
    # outer quote, so the last quote in the string (the one closing
    # -Project) was eaten and -Project swallowed every following flag
    # (owner PC: UBT "Unable to find project '<path>.uproject -WaitMutex
    # -NoHotReload -MaxParallelActions=3'"). /s disables that stripping and
    # the trailing outer quote completes the idiom, so the batch receives
    # each argument separately (the final executable still parses %* with
    # normal CRT quoting; cmd.exe itself never interprets backslashes).
    param(
        [Parameter(Mandatory = $true)][string]$BatchPath,
        [string[]]$Arguments = @()
    )
    $tail = ""
    if ($Arguments -and $Arguments.Count -gt 0) {
        $quoted = @($Arguments | ForEach-Object { Format-BVProcessArgument -Argument ([string]$_) })
        $tail = " " + ($quoted -join " ")
    }
    return '/d /s /c ""' + $BatchPath + '"' + $tail + '"'
}

function Get-BVBuildBatRawArguments {
    # Production Build.bat invocation. Used by BuildBlackVeilBeta (game and
    # editor targets) and exercised verbatim by TestBlackVeilBeta -SelfTest
    # through real cmd.exe (HOTFIX 015) so test and production cannot drift.
    param(
        [Parameter(Mandatory = $true)][string]$EngineRoot,
        [Parameter(Mandatory = $true)][string]$TargetName,
        [Parameter(Mandatory = $true)][string]$Configuration,
        [Parameter(Mandatory = $true)][string]$ProjectPath,
        [string[]]$AdditionalArguments = @()
    )
    $batchPath = Join-Path $EngineRoot "Engine\Build\BatchFiles\Build.bat"
    $batArguments = @($TargetName, "Win64", $Configuration, ("-Project=" + $ProjectPath))
    if ($AdditionalArguments -and $AdditionalArguments.Count -gt 0) { $batArguments += $AdditionalArguments }
    return Get-BVCmdBatchRawArguments -BatchPath $batchPath -Arguments $batArguments
}

function Get-BVRunUatCookRawArguments {
    # Production RunUAT BuildCookRun invocation (beta builder + SelfTest).
    param(
        [Parameter(Mandatory = $true)][string]$EngineRoot,
        [Parameter(Mandatory = $true)][string]$ProjectPath,
        [Parameter(Mandatory = $true)][string]$Configuration,
        [Parameter(Mandatory = $true)][string]$ArchiveDirectory
    )
    $batchPath = Join-Path $EngineRoot "Engine\Build\BatchFiles\RunUAT.bat"
    $uatArguments = @(
        "BuildCookRun",
        ("-project=" + $ProjectPath),
        "-platform=Win64",
        ("-clientconfig=" + $Configuration),
        "-cook", "-stage", "-pak", "-archive",
        ("-archivedirectory=" + $ArchiveDirectory),
        "-unattended", "-nopause"
    )
    return Get-BVCmdBatchRawArguments -BatchPath $batchPath -Arguments $uatArguments
}

function Test-BVEditorTargetFresh {
    # True when the Editor-target binaries are at least as new as the newest
    # C++/rules source, so cooking cannot silently use stale pre-change
    # modules (HOTFIX 015 section 8). Returns one structured object.
    param([string]$ProjectRoot = "")
    $root = Get-BVProjectRoot -Requested $ProjectRoot
    $markers = @(
        (Join-Path $root "Binaries\Win64\BlackVeilEditor.target"),
        (Join-Path $root "Binaries\Win64\UnrealEditor-BlackVeilEditor.dll"),
        (Join-Path $root "Binaries\Win64\UnrealEditor-BlackVeil.dll")
    )
    $markerTimes = @()
    foreach ($markerPath in $markers) {
        if (Test-Path -LiteralPath $markerPath -PathType Leaf) {
            $markerTimes += (Get-Item -LiteralPath $markerPath).LastWriteTimeUtc
        }
    }
    $sourceRoot = Join-Path $root "Source"
    $newestSource = $null
    $newestSourcePath = ""
    if (Test-Path -LiteralPath $sourceRoot) {
        $newest = Get-ChildItem -LiteralPath $sourceRoot -Recurse -File -ErrorAction SilentlyContinue |
            Where-Object { $_.Extension -in @(".cpp", ".h", ".cs") } |
            Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1
        if ($newest) { $newestSource = $newest.LastWriteTimeUtc; $newestSourcePath = $newest.FullName }
    }
    $fresh = $false
    $reason = ""
    $oldestMarkerText = ""
    if ($markerTimes.Count -eq 0) {
        $reason = "sin binarios del target Editor (falta compilar BlackVeilEditor)"
    } else {
        $oldestMarker = ($markerTimes | Sort-Object | Select-Object -First 1)
        $oldestMarkerText = $oldestMarker.ToString("yyyy-MM-ddTHH:mm:ssZ")
        if ($null -eq $newestSource) {
            $fresh = $true
            $reason = "sin fuentes C++/rules en Source (se asume fresco)"
        } elseif ($newestSource -le $oldestMarker) {
            $fresh = $true
            $reason = "target Editor al dia"
        } else {
            $reason = ("fuente mas reciente ({0}) posterior a los binarios del Editor" -f $newestSourcePath)
        }
    }
    $newestText = ""
    if ($null -ne $newestSource) { $newestText = $newestSource.ToString("yyyy-MM-ddTHH:mm:ssZ") }
    return [PSCustomObject]@{
        Fresh = [bool]$fresh
        Reason = $reason
        NewestSourceUtc = $newestText
        OldestMarkerUtc = $oldestMarkerText
    }
}

function Read-BVNewTailLines {
    <# Reads only bytes appended since last call (UTF-8, partial-line safe).
       Returns complete new lines, optionally filtered. Internal helper. #>
    param(
        [string]$Path,
        [ref]$Offset,
        [ref]$Buffer,
        [string]$IncludeRegex = ""
    )
    if (-not $Path -or -not (Test-Path -LiteralPath $Path -PathType Leaf)) { return @() }
    $stream = $null
    try {
        $stream = [System.IO.FileStream]::new($Path, [System.IO.FileMode]::Open,
            [System.IO.FileAccess]::Read, [System.IO.FileShare]::ReadWrite)
        if ($stream.Length -lt $Offset.Value) { $Offset.Value = 0; $Buffer.Value = "" }
        $stream.Position = $Offset.Value
        $remaining = [int]($stream.Length - $Offset.Value)
        if ($remaining -le 0) { return @() }
        $bytes = New-Object byte[] $remaining
        $readTotal = 0
        while ($readTotal -lt $remaining) {
            $readNow = $stream.Read($bytes, $readTotal, $remaining - $readTotal)
            if ($readNow -le 0) { break }
            $readTotal += $readNow
        }
        $Offset.Value = $stream.Position
        if ($readTotal -le 0) { return @() }
        if ($readTotal -lt $bytes.Length) { $bytes = [byte[]]($bytes[0..($readTotal - 1)]) }
        $text = [System.Text.Encoding]::UTF8.GetString($bytes)
        $combined = $Buffer.Value + $text
        $parts = $combined -split "`n"
        if ($parts.Count -le 1) { $Buffer.Value = $combined; return @() }
        $Buffer.Value = [string]$parts[$parts.Count - 1]
        $lines = @()
        for ($i = 0; $i -lt $parts.Count - 1; $i++) { $lines += ([string]$parts[$i]).TrimEnd("`r") }
        if ($IncludeRegex) { $lines = @($lines | Where-Object { $_ -match $IncludeRegex }) }
        return $lines
    } catch {
        return @()
    } finally {
        if ($null -ne $stream) { $stream.Dispose() }
    }
}

function Show-BVTailRecords {
    param($Records)
    foreach ($rec in @($Records)) {
        $off = [long]$rec.Offset
        $buf = [string]$rec.Buffer
        $newLines = @(Read-BVNewTailLines -Path $rec.Path -Offset ([ref]$off) -Buffer ([ref]$buf) -IncludeRegex $rec.Regex)
        $rec.Offset = $off
        $rec.Buffer = $buf
        foreach ($line in $newLines) {
            if ($rec.Prefix) { Write-Host ($rec.Prefix + $line) -ForegroundColor DarkGray }
            else { Write-Host $line -ForegroundColor DarkGray }
        }
    }
}

function Test-BVProcessSucceeded {
    param($Result)
    if ($null -eq $Result) { return $false }
    return ([bool]$Result.Started -and [bool]$Result.Completed -and [bool]$Result.ExitCodeAvailable -and
            $null -ne $Result.ExitCode -and [int]$Result.ExitCode -eq 0 -and -not [bool]$Result.TimedOut)
}

function Format-BVProcessOutcome {
    param($Result)
    if ($null -eq $Result) { return "NativeExitCode=UNAVAILABLE ExecutionStatus=ProcessStartFailed" }
    $codeText = "UNAVAILABLE"
    if ($Result.ExitCodeAvailable -and $null -ne $Result.ExitCode) { $codeText = [string]$Result.ExitCode }
    return "NativeExitCode=$codeText ExecutionStatus=$($Result.ExecutionStatus)"
}

function Invoke-BVExternalProcess {
    <# Robust external-process executor for Windows PowerShell 5.1.
       Uses System.Diagnostics.Process directly (retains the process handle,
       so ExitCode is readable after WaitForExit for fast-exiting children;
       Start-Process -PassThru loses it and produced the old false -1).
       stdout/stderr are copied concurrently to separate files (no deadlock),
       optionally tailed live to the console (filtered), with heartbeat and
       optional timeout. Returns ONE structured PSCustomObject and nothing
       else on the pipeline. ExitCode is $null when truly unavailable -
       never invented. #>
    param(
        [string]$FilePath,
        [string[]]$Arguments = @(),
        [string]$StdoutLogFile = "",
        [string]$StderrLogFile = "",
        [string]$Label = "",
        [string]$WorkingDirectory = "",
        [int]$HeartbeatSeconds = 15,
        [int]$TimeoutSeconds = 0,
        [switch]$NoTail,
        [switch]$Quiet,
        [string]$RawArguments = "",
        [string]$TailIncludeRegex = "",
        [string[]]$ExtraTailFiles = @()
    )
    $result = [PSCustomObject][ordered]@{
        Started = $false
        Completed = $false
        ExecutionStatus = "ProcessStartFailed"
        ExitCodeAvailable = $false
        ExitCode = $null
        TimedOut = $false
        DurationSeconds = 0.0
        StdOutPath = $StdoutLogFile
        StdErrPath = $StderrLogFile
        Label = $Label
        ErrorMessage = ""
    }
    $errorParts = @()
    if (-not $FilePath) {
        $result.ErrorMessage = "FilePath vacio"
        return $result
    }
    if (-not $StdoutLogFile) {
        $StdoutLogFile = Join-Path ([System.IO.Path]::GetTempPath()) ("bv-out-{0}.log" -f [Guid]::NewGuid().ToString("N"))
    }
    if (-not $StderrLogFile) {
        $StderrLogFile = Join-Path ([System.IO.Path]::GetTempPath()) ("bv-err-{0}.log" -f [Guid]::NewGuid().ToString("N"))
    }
    $result.StdOutPath = $StdoutLogFile
    $result.StdErrPath = $StderrLogFile
    $global:BVLastStdoutLog = $StdoutLogFile
    $global:BVLastStderrLog = $StderrLogFile

    $fsOut = $null; $fsErr = $null; $proc = $null
    $outTask = $null; $errTask = $null
    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    try {
        foreach ($logPath in @($StdoutLogFile, $StderrLogFile)) {
            $parent = Split-Path $logPath -Parent
            if ($parent) { New-Item -ItemType Directory -Force -Path $parent | Out-Null }
        }
        if ($Label) { Write-Host "[BV] $Label" -ForegroundColor DarkCyan }
        if (-not $Quiet) {
            Write-Host "[BV]   stdout: $StdoutLogFile"
            Write-Host "[BV]   stderr: $StderrLogFile"
        }

        $fsOut = [System.IO.FileStream]::new($StdoutLogFile, [System.IO.FileMode]::Create,
            [System.IO.FileAccess]::Write, [System.IO.FileShare]::Read)
        $fsErr = [System.IO.FileStream]::new($StderrLogFile, [System.IO.FileMode]::Create,
            [System.IO.FileAccess]::Write, [System.IO.FileShare]::Read)

        $startInfo = New-Object System.Diagnostics.ProcessStartInfo
        $startInfo.FileName = $FilePath
        if ($RawArguments) {
            $startInfo.Arguments = $RawArguments
        } else {
            $startInfo.Arguments = ((@($Arguments) | ForEach-Object { Format-BVProcessArgument -Argument ([string]$_) }) -join " ")
        }
        $startInfo.UseShellExecute = $false
        $startInfo.CreateNoWindow = $true
        $startInfo.RedirectStandardOutput = $true
        $startInfo.RedirectStandardError = $true
        if ($WorkingDirectory) { $startInfo.WorkingDirectory = $WorkingDirectory }

        $proc = New-Object System.Diagnostics.Process
        $proc.StartInfo = $startInfo
        $started = $proc.Start()
        if (-not $started) { throw "Process.Start devolvio false para $FilePath" }
        $result.Started = $true

        $outTask = $proc.StandardOutput.BaseStream.CopyToAsync($fsOut)
        $errTask = $proc.StandardError.BaseStream.CopyToAsync($fsErr)

        $tailRegex = $TailIncludeRegex
        if (-not $tailRegex) {
            $tailRegex = "(?i)(\[BV|BLACK VEIL|\[\d{2}/\d{2}\]|INICIO|FIN |FASE FALLIDA|Resumen:|RESULTADO|TESTS=|PASSED=|FAILED=|RESULT=|Diagnostico|Fase fallida|Siguiente comando|error C\d+|fatal error|LNK\d+|Traceback|RuntimeError)"
        }
        $tailRecords = @()
        if (-not $NoTail) {
            $tailRecords += [PSCustomObject]@{ Path = $StdoutLogFile; Offset = [long]0; Buffer = ""; Regex = $tailRegex; Prefix = "" }
            $tailRecords += [PSCustomObject]@{ Path = $StderrLogFile; Offset = [long]0; Buffer = ""; Regex = ""; Prefix = "[stderr] " }
            foreach ($extra in @($ExtraTailFiles)) {
                if ($extra) { $tailRecords += [PSCustomObject]@{ Path = $extra; Offset = [long]0; Buffer = ""; Regex = $tailRegex; Prefix = "" } }
            }
        }

        $exited = $false
        $lastBeat = 0
        while (-not $exited) {
            $exited = $proc.WaitForExit(1000)
            if (-not $NoTail -and $tailRecords.Count -gt 0) { Show-BVTailRecords -Records $tailRecords }
            if ($exited) { break }
            $elapsed = [int]$watch.Elapsed.TotalSeconds
            if ($TimeoutSeconds -gt 0 -and $elapsed -ge $TimeoutSeconds) {
                $result.TimedOut = $true
                $errorParts += "timeout tras $TimeoutSeconds s"
                try { $proc.Kill() } catch { $errorParts += "Kill: $($_.Exception.Message)" }
                $null = $proc.WaitForExit(10000)
                break
            }
            if ($HeartbeatSeconds -gt 0 -and ($elapsed - $lastBeat) -ge $HeartbeatSeconds) {
                $lastBeat = $elapsed
                $pidText = "?"
                try { $pidText = [string]$proc.Id } catch { }
                Write-Host "[BV] ... $Label en curso (${elapsed}s, pid $pidText)" -ForegroundColor DarkGray
            }
        }
        $watch.Stop()
        $result.DurationSeconds = [math]::Round($watch.Elapsed.TotalSeconds, 1)
        $result.Completed = $exited -and -not $result.TimedOut

        try {
            $exitCodeValue = $proc.ExitCode
            if ($null -ne $exitCodeValue) {
                $result.ExitCode = [int]$exitCodeValue
                $result.ExitCodeAvailable = $true
            }
        } catch {
            $errorParts += "ExitCode no disponible: $($_.Exception.Message)"
        }

        if ($result.TimedOut) {
            $result.ExecutionStatus = "ProcessTimedOut"
        } elseif (-not $result.ExitCodeAvailable) {
            $result.ExecutionStatus = "ProcessExitCodeUnavailable"
        } else {
            $result.ExecutionStatus = "ProcessCompleted"
        }

        foreach ($task in @($outTask, $errTask)) {
            if ($null -ne $task) {
                try { $null = $task.Wait(10000) }
                catch { $errorParts += "Flush de log: $($_.Exception.Message)" }
            }
        }
        if (-not $NoTail -and $tailRecords.Count -gt 0) { Show-BVTailRecords -Records $tailRecords }
    } catch {
        $errorParts += $_.Exception.Message
        if (-not $result.Started) {
            $result.ExecutionStatus = "ProcessStartFailed"
        } elseif (-not $result.Completed -and -not $result.TimedOut) {
            $result.ExecutionStatus = "ProcessExecutionFailed"
        }
        try { $watch.Stop() } catch { }
        $result.DurationSeconds = [math]::Round($watch.Elapsed.TotalSeconds, 1)
    } finally {
        if ($null -ne $fsOut) { try { $fsOut.Dispose() } catch { } }
        if ($null -ne $fsErr) { try { $fsErr.Dispose() } catch { } }
        if ($null -ne $proc) { try { $proc.Dispose() } catch { } }
    }
    if ($errorParts.Count -gt 0) { $result.ErrorMessage = ($errorParts -join "; ") }
    $global:BVLastProcessResult = $result
    if ($Label -and -not $Quiet) {
        Write-Host "[BV] $Label terminado $(Format-BVProcessOutcome -Result $result) en $($result.DurationSeconds)s"
    }
    return $result
}

function Get-BVFileSha256 {
    param([string]$Path)
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { return "" }
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

function Get-BVFingerprint {
    <# Stable fingerprint of a set of input files (relative path + SHA256).
       Used by the stage state file so -Resume skips only still-valid work. #>
    param(
        [string]$ProjectRoot,
        [string[]]$RelativePaths = @()
    )
    $builder = New-Object System.Text.StringBuilder
    foreach ($relative in $RelativePaths) {
        if (-not $relative) { continue }
        $full = Join-Path $ProjectRoot $relative
        $hash = Get-BVFileSha256 -Path $full
        [void]$builder.AppendLine("$relative|$hash")
    }
    $bytes = [System.Text.Encoding]::UTF8.GetBytes($builder.ToString())
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        $digest = $sha.ComputeHash($bytes)
    } finally {
        $sha.Dispose()
    }
    return (($digest | ForEach-Object { $_.ToString("x2") }) -join "")
}

function Read-BVStageState {
    param([string]$Path)
    if ((Test-Path -LiteralPath $Path -PathType Leaf)) {
        try { return (Get-Content -LiteralPath $Path -Raw | ConvertFrom-Json) } catch { return $null }
    }
    return $null
}

function Save-BVStageState {
    param(
        [string]$Path,
        [object]$State
    )
    $parent = Split-Path $Path -Parent
    if ($parent) { New-Item -ItemType Directory -Force -Path $parent | Out-Null }
    $State | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $Path -Encoding UTF8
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
    <# Runs a Python script through the shared executor and returns its
       single structured result object (never a bare/mixed exit code). #>
    param(
        [hashtable]$Python,
        [string[]]$Arguments,
        [string]$LogFile = "",
        [string]$Label = "",
        [int]$TimeoutSeconds = 0,
        [switch]$NoTail
    )
    if ($null -eq $Python -or -not $Python.Exe) {
        return [PSCustomObject][ordered]@{
            Started = $false; Completed = $false; ExecutionStatus = "ProcessStartFailed"
            ExitCodeAvailable = $false; ExitCode = $null; TimedOut = $false
            DurationSeconds = 0.0; StdOutPath = $LogFile; StdErrPath = ""
            Label = $Label; ErrorMessage = "Python no encontrado (Find-BVPython sin resultado)"
        }
    }
    $allArgs = @()
    if ($Python.Prefix) { $allArgs += $Python.Prefix }
    $allArgs += $Arguments
    if (-not $LogFile) {
        $LogFile = Join-Path ([System.IO.Path]::GetTempPath()) ("bv-python-{0}.log" -f [Guid]::NewGuid().ToString("N"))
    }
    $stem = Get-BVLogStem -LogFile $LogFile
    $stderrFile = $stem + ".stderr.log"
    $labelText = $Label
    if (-not $labelText -and $Arguments.Count -gt 0) { $labelText = "Python: $(Split-Path ([string]$Arguments[0]) -Leaf)" }
    $result = Invoke-BVExternalProcess -FilePath ([string]$Python.Exe) -Arguments $allArgs `
        -StdoutLogFile $LogFile -StderrLogFile $stderrFile -Label $labelText `
        -TimeoutSeconds $TimeoutSeconds -NoTail:$NoTail
    return $result
}

function Invoke-BVEditorPython {
    <# Three-stream editor run: stdout -> $LogFile, stderr -> <stem>.stderr.log,
       Unreal -abslog -> <stem>.abs.log (also tailed live, filtered).
       Returns the single structured result object. #>
    param(
        [string]$EngineRoot,
        [string]$ProjectFile,
        [string]$ScriptPath,
        [string]$Mode,
        [string]$LogFile,
        [int]$TimeoutSeconds = 0,
        [switch]$NoTail
    )
    $editorCmd = Join-Path $EngineRoot "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
    $stem = Get-BVLogStem -LogFile $LogFile
    $stdoutFile = $LogFile
    $stderrFile = $stem + ".stderr.log"
    $absLogFile = $stem + ".abs.log"
    $global:BVLastAbsLog = $absLogFile
    $arguments = @(
        $ProjectFile,
        "-run=pythonscript",
        "-script=$ScriptPath",
        $Mode,
        "-unattended", "-nopause", "-nosplash",
        "-NullRHI", "-NoSound",
        "-stdout", "-FullStdOutLogOutput",
        "-DisablePlugins=AndroidFileServer",
        "-abslog=$absLogFile"
    )
    $label = "Editor Python $Mode $(Split-Path $ScriptPath -Leaf)"
    Write-Host "[BV] $label" -ForegroundColor DarkCyan
    Write-Host "[BV]   abslog: $absLogFile"
    $result = Invoke-BVExternalProcess -FilePath $editorCmd -Arguments $arguments `
        -StdoutLogFile $stdoutFile -StderrLogFile $stderrFile -Label $label `
        -TimeoutSeconds $TimeoutSeconds -NoTail:$NoTail -ExtraTailFiles @($absLogFile)
    return $result
}

function New-BVPhaseRecord {
    param([string]$Name)
    return @{
        name = $Name
        status = "pending"
        detail = ""
        duration_s = 0
        native_exit_code = $null
        execution_status = ""
    }
}

function Invoke-BVPhase {
    param(
        [hashtable]$Record,
        [scriptblock]$Body,
        [string]$DisplayName = ""
    )
    $shown = $Record.name
    if ($DisplayName) { $shown = $DisplayName }
    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    try {
        $rawDetail = & $Body
        $Record.status = "ok"
        if ($null -ne $rawDetail) {
            $items = @($rawDetail)
            $lastItem = $items[$items.Count - 1]
            if ($lastItem -is [string]) { $Record.detail = $lastItem }
        }
    } catch {
        $Record.status = "failed"
        $Record.detail = $_.Exception.Message
        Write-Host "[BV] FASE FALLIDA: $($Record.name) - $($_.Exception.Message)" -ForegroundColor Red
    }
    $watch.Stop()
    $Record.duration_s = [math]::Round($watch.Elapsed.TotalSeconds, 1)
    return $Record
}

function Get-BVBackupBase {
    param([string]$ProjectRoot)
    if ($env:LOCALAPPDATA) { return (Join-Path $env:LOCALAPPDATA "BlackVeilBackups") }
    return (Join-Path $ProjectRoot "Saved\BlackVeilBackups")
}

function Get-BVBackupFiles {
    <# Current project files covered by a backup: Content\BlackVeil recursively,
       Config recursively and BlackVeil.uproject. Returns relative paths with
       forward-normalized separators as stored in the manifest. #>
    param([string]$ProjectRoot)
    $relativePaths = @()
    foreach ($relative in @("Content\BlackVeil", "Config")) {
        $source = Join-Path $ProjectRoot $relative
        if (-not (Test-Path -LiteralPath $source -PathType Container)) { continue }
        foreach ($file in (Get-ChildItem -LiteralPath $source -Recurse -File -ErrorAction SilentlyContinue)) {
            $relativePaths += $file.FullName.Substring($ProjectRoot.Length).TrimStart("\")
        }
    }
    $uprojectRel = "BlackVeil.uproject"
    if (Test-Path -LiteralPath (Join-Path $ProjectRoot $uprojectRel) -PathType Leaf) {
        $relativePaths += $uprojectRel
    }
    return $relativePaths
}

function Backup-BVContent {
    param([string]$ProjectRoot)
    $backupBase = Get-BVBackupBase -ProjectRoot $ProjectRoot
    $stamp = Get-Date -Format "yyyyMMdd-HHmmss"
    $backupDir = Join-Path $backupBase $stamp
    New-Item -ItemType Directory -Force -Path $backupDir | Out-Null

    $manifestFiles = @()
    foreach ($relative in (Get-BVBackupFiles -ProjectRoot $ProjectRoot)) {
        $source = Join-Path $ProjectRoot $relative
        $dest = Join-Path $backupDir $relative
        $destDir = Split-Path $dest -Parent
        if ($destDir) { New-Item -ItemType Directory -Force -Path $destDir | Out-Null }
        $sourceHash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash.ToLowerInvariant()
        Copy-Item -LiteralPath $source -Destination $dest -Force
        $destHash = (Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($destHash -ne $sourceHash) {
            throw "Copia de seguridad corrupta al copiar $relative (origen $sourceHash != copia $destHash); NO se certifica esta copia."
        }
        $manifestFiles += @{ path = $relative; sha256 = $sourceHash; size = (Get-Item -LiteralPath $source).Length }
    }
    $manifest = @{
        created = (Get-Date).ToString("o")
        project = "BlackVeil.uproject"
        project_version = (Get-BVProjectVersion -ProjectRoot $ProjectRoot)
        git_commit = (Get-BVGitCommit -ProjectRoot $ProjectRoot)
        files = $manifestFiles
    }
    $manifestPath = Join-Path $backupDir "backup_manifest.json"
    $manifest | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $manifestPath -Encoding UTF8
    return $backupDir
}

function Test-BVBackupIntegrity {
    <# Structure + hash verification of a backup directory. Returns
       @{ ok; errors; file_count; manifest }. Legacy manifests without the
       project/version fields are accepted structurally but flagged. #>
    param([string]$BackupDir)
    $errors = @()
    $manifestPath = Join-Path $BackupDir "backup_manifest.json"
    if (-not (Test-Path -LiteralPath $manifestPath -PathType Leaf)) {
        return @{ ok = $false; errors = @("sin backup_manifest.json"); file_count = 0; manifest = $null }
    }
    $manifest = $null
    try { $manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json }
    catch { return @{ ok = $false; errors = @("manifest ilegible: $($_.Exception.Message)"); file_count = 0; manifest = $null } }
    if ($manifest.project -and ([string]$manifest.project -ne "BlackVeil.uproject")) {
        $errors += "manifest de otro proyecto: $($manifest.project)"
    }
    $entries = @($manifest.files)
    if ($entries.Count -eq 0) { $errors += "manifest sin archivos" }
    foreach ($entry in $entries) {
        $backupFile = Join-Path $BackupDir ([string]$entry.path)
        if (-not (Test-Path -LiteralPath $backupFile -PathType Leaf)) {
            $errors += "falta en backup: $($entry.path)"
            continue
        }
        $item = Get-Item -LiteralPath $backupFile
        if ($item.Length -ne [long]$entry.size) {
            $errors += "tamano distinto: $($entry.path) (backup $($item.Length) vs manifest $($entry.size))"
            continue
        }
        $hash = (Get-FileHash -LiteralPath $backupFile -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($hash -ne ([string]$entry.sha256).ToLowerInvariant()) {
            $errors += "SHA256 distinto: $($entry.path)"
        }
    }
    return @{ ok = ($errors.Count -eq 0); errors = $errors; file_count = $entries.Count; manifest = $manifest }
}

function Test-BVBackupCoversCurrent {
    <# True only when the backup is intact AND every current project file
       (Content\BlackVeil, Config, uproject) exists in the manifest with the
       same SHA256. An old backup that predates new/changed content returns
       false even if it was created "today". #>
    param([string]$ProjectRoot, [string]$BackupDir)
    $integrity = Test-BVBackupIntegrity -BackupDir $BackupDir
    if (-not $integrity.ok) { return $false }
    $manifestHashes = @{}
    foreach ($entry in @($integrity.manifest.files)) {
        $manifestHashes[[string]$entry.path] = ([string]$entry.sha256).ToLowerInvariant()
    }
    $current = @(Get-BVBackupFiles -ProjectRoot $ProjectRoot)
    if ($current.Count -eq 0) { return $false }
    foreach ($relative in $current) {
        if (-not $manifestHashes.ContainsKey($relative)) { return $false }
        $currentHash = (Get-BVFileSha256 -Path (Join-Path $ProjectRoot $relative))
        if ($currentHash -ne $manifestHashes[$relative]) { return $false }
    }
    return $true
}

function Find-BVReusableBackup {
    <# Newest intact backup (of the last 5) that still covers the current
       project content exactly, or "" when none qualifies. #>
    param([string]$ProjectRoot)
    $backupBase = Get-BVBackupBase -ProjectRoot $ProjectRoot
    if (-not (Test-Path -LiteralPath $backupBase -PathType Container)) { return "" }
    $candidates = @(Get-ChildItem -LiteralPath $backupBase -Directory -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending | Select-Object -First 5)
    foreach ($candidate in $candidates) {
        if (Test-BVBackupCoversCurrent -ProjectRoot $ProjectRoot -BackupDir $candidate.FullName) {
            return $candidate.FullName
        }
    }
    return ""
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
    $integrity = Test-BVBackupIntegrity -BackupDir $BackupDir
    if (-not $integrity.ok) {
        throw "Backup no integro ($BackupDir): $($integrity.errors -join '; ')"
    }
    $manifest = $integrity.manifest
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
        $hash = (Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($hash -ne ([string]$entry.sha256).ToLowerInvariant()) { $mismatches += 1 }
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
    $jsonPath = Join-Path $logDir "$Tag-${stamp}.json"
    $txtPath = Join-Path $logDir "$Tag-${stamp}.txt"
    $shortPath = Join-Path $logDir "$Tag-${stamp}.short.txt"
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
    if ($Data.diagnostic_path) { $txt += ("Diagnostico: {0}" -f $Data.diagnostic_path) }
    if ($Data.stage_state_path) { $txt += ("Estado de fases: {0}" -f $Data.stage_state_path) }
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
    $tmpOut = Join-Path ([System.IO.Path]::GetTempPath()) ("bv-git-{0}.log" -f [Guid]::NewGuid().ToString("N"))
    $res = Invoke-BVExternalProcess -FilePath $git.Source `
        -Arguments @("-C", $ProjectRoot, "rev-parse", "HEAD") `
        -StdoutLogFile $tmpOut -StderrLogFile ($tmpOut + ".err") -NoTail -Quiet -HeartbeatSeconds 0
    if ((Test-BVProcessSucceeded -Result $res) -and (Test-Path -LiteralPath $tmpOut -PathType Leaf)) {
        $sha = (Get-Content -LiteralPath $tmpOut -Raw).Trim()
        if ($sha) { return $sha }
    }
    return "unknown"
}

function Get-BVProcessRunnerFingerprint {
    <# SHA256 of this module file. Callers cache self-test results against
       this fingerprint so any runner change invalidates the cache. #>
    $modulePath = Join-Path $PSScriptRoot "BVVerticalSlice.Common.psm1"
    return (Get-BVFileSha256 -Path $modulePath)
}


# ---------------------------------------------------------------------------
# Session 004: beta packaging helpers (paths, space, profiles, build info).
# ASCII-only strings on purpose: Windows PowerShell 5.1 reads .ps1 files
# without a BOM as ANSI, so accented literals would corrupt at runtime.
# ---------------------------------------------------------------------------

function Get-BVNormalizedPath {
    param([string]$Path)
    if ([string]::IsNullOrWhiteSpace($Path)) { return "" }
    try { return [System.IO.Path]::GetFullPath($Path) } catch { return $Path }
}

function Test-BVPathUnder {
    param([string]$Path, [string]$Parent)
    $child = (Get-BVNormalizedPath $Path).TrimEnd('\')
    $parentFull = (Get-BVNormalizedPath $Parent).TrimEnd('\')
    if (-not $parentFull -or -not $child) { return $false }
    if ($child -ieq $parentFull) { return $true }
    return $child.StartsWith($parentFull + '\', [System.StringComparison]::OrdinalIgnoreCase)
}

function Resolve-BVReparseTarget {
    <# Best-effort single junction/symlink resolution via fsutil (PS 5.1 has
       no FileSystemInfo.LinkType). Returns "" when it cannot be resolved. #>
    param([string]$Path)
    $output = & fsutil reparsepoint query $Path 2>$null
    $code = $LASTEXITCODE
    if ($code -ne 0 -or -not $output) { return "" }
    foreach ($line in $output) {
        if ($line -like 'Print Name:*') {
            return $line.Substring($line.IndexOf(':', $line.IndexOf('Print Name')) + 1).Trim()
        }
    }
    return ""
}

function Test-BVProtectedPath {
    <# True when $Path must never be used as a build/output destination:
       a drive root, inside Windows / Program Files, inside the project
       tree, inside the engine tree, or resolving (via a junction) into
       any of those. #>
    param(
        [string]$Path,
        [string]$ProjectRoot = "",
        [string]$EngineRoot = "",
        [int]$Depth = 0
    )
    $full = Get-BVNormalizedPath $Path
    if (-not $full) { return $true }
    $root = [System.IO.Path]::GetPathRoot($full)
    if ($full.TrimEnd('\') -ieq $root.TrimEnd('\')) { return $true }

    $sysRoot = $env:SystemRoot
    if (-not $sysRoot) { $sysRoot = $env:windir }
    foreach ($protectedDir in @($sysRoot, $env:ProgramFiles, ${env:ProgramFiles(x86)})) {
        if ($protectedDir -and (Test-BVPathUnder -Path $full -Parent $protectedDir)) { return $true }
    }
    if ($ProjectRoot -and (Test-BVPathUnder -Path $full -Parent $ProjectRoot)) { return $true }
    if ($EngineRoot -and (Test-BVPathUnder -Path $full -Parent $EngineRoot)) { return $true }

    if ($Depth -lt 2) {
        # Walk the existing ancestor chain; if any component is a reparse
        # point, resolve it once and re-check the effective target.
        $current = $full
        $guard = 0
        while ($current -and $guard -lt 64) {
            $guard++
            if (-not (Test-Path -LiteralPath $current)) {
                $parent = Split-Path $current -Parent
                if (-not $parent -or $parent.Length -ge $current.Length) { break }
                $current = $parent
                continue
            }
            $item = Get-Item -LiteralPath $current -ErrorAction SilentlyContinue
            if (-not $item) { break }
            $isReparse = (($item.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0)
            if ($isReparse) {
                $target = Resolve-BVReparseTarget -Path $current
                if (-not $target) { return $true }
                $remainder = $full.Substring($current.Length)
                $resolved = Get-BVNormalizedPath ($target + $remainder)
                return (Test-BVProtectedPath -Path $resolved -ProjectRoot $ProjectRoot -EngineRoot $EngineRoot -Depth ($Depth + 1))
            }
            $parent = Split-Path $current -Parent
            if (-not $parent -or $parent.Length -ge $current.Length) { break }
            $current = $parent
        }
    }
    return $false
}

function Assert-BVOutputLayout {
    <# Validates an existing (or future) beta OutputRoot without creating or
       deleting anything. Throws when the destination is protected or when
       it already contains foreign files without our ownership marker. #>
    param(
        [string]$OutputRoot,
        [string]$ProjectRoot = "",
        [string]$EngineRoot = ""
    )
    $full = Get-BVNormalizedPath $OutputRoot
    if (Test-BVProtectedPath -Path $full -ProjectRoot $ProjectRoot -EngineRoot $EngineRoot) {
        throw "OutputRoot protegido o inseguro: $full. Debe estar fuera del proyecto, de Windows, de Program Files y del motor, y no ser una raiz de unidad ni un junction hacia esas rutas."
    }
    if (Test-Path -LiteralPath $full) {
        $entries = @(Get-ChildItem -LiteralPath $full -Force -ErrorAction SilentlyContinue)
        $hasMarker = Test-Path -LiteralPath (Join-Path $full '.bvbeta-owned')
        $looksOurs = $false
        foreach ($sub in @('Current', 'Previous', 'Staging', 'Reports')) {
            if (Test-Path -LiteralPath (Join-Path $full $sub)) { $looksOurs = $true }
        }
        if ((-not $hasMarker) -and $entries.Count -gt 0 -and -not $looksOurs) {
            throw "OutputRoot no vacio y sin marca de propiedad BLACK VEIL: $full. Elige otra carpeta vacia; el contenido ajeno nunca se borra."
        }
    }
    foreach ($sub in @('Current', 'Previous', 'Staging', 'Reports')) {
        $dir = Join-Path $full $sub
        if (Test-Path -LiteralPath $dir) {
            $subMarker = Test-Path -LiteralPath (Join-Path $dir '.bvbeta-owned')
            $hasContent = @(Get-ChildItem -LiteralPath $dir -Force -ErrorAction SilentlyContinue).Count -gt 0
            $looksOurs = (Test-Path -LiteralPath (Join-Path $dir 'BlackVeil.exe')) -or (Test-Path -LiteralPath (Join-Path $dir 'BUILD_INFO.json'))
            if ($hasContent -and -not $subMarker -and -not $looksOurs) {
                throw "Subcarpeta de salida con contenido ajeno (sin marca de propiedad): $dir. Revisala manualmente; no se toca nada."
            }
        }
    }
    return $full
}

function Initialize-BVOutputLayout {
    <# Creates Current/Previous/Staging/Reports under a validated OutputRoot
       and stamps every folder with our ownership marker. #>
    param(
        [string]$OutputRoot,
        [string]$ProjectRoot = "",
        [string]$EngineRoot = ""
    )
    $full = Assert-BVOutputLayout -OutputRoot $OutputRoot -ProjectRoot $ProjectRoot -EngineRoot $EngineRoot
    $markerText = "BLACK VEIL beta output - generated by BuildBlackVeilBeta.ps1. Do not delete manually unless retiring this folder."
    foreach ($dir in @($full, (Join-Path $full 'Current'), (Join-Path $full 'Previous'), (Join-Path $full 'Staging'), (Join-Path $full 'Reports'))) {
        New-Item -ItemType Directory -Force -Path $dir | Out-Null
        $marker = Join-Path $dir '.bvbeta-owned'
        if (-not (Test-Path -LiteralPath $marker)) {
            Set-Content -LiteralPath $marker -Value $markerText -Encoding ASCII
        }
    }
    return $full
}

function Get-BVDriveFreeGB {
    <# Free space (GiB) on the volume that owns $Path, via DriveInfo so it
       also works for paths that do not exist yet. -1 on failure. #>
    param([string]$Path)
    $probe = $Path
    $guard = 0
    while ($probe -and $guard -lt 64) {
        $guard++
        if (Test-Path -LiteralPath $probe) { break }
        $parent = Split-Path $probe -Parent
        if (-not $parent -or $parent.Length -ge $probe.Length) { break }
        $probe = $parent
    }
    try {
        $root = [System.IO.Path]::GetPathRoot((Get-BVNormalizedPath $probe))
        $drive = New-Object System.IO.DriveInfo($root)
        return [math]::Round($drive.AvailableFreeSpace / 1GB, 2)
    } catch {
        return -1
    }
}

function Get-BVDirectorySizeGB {
    param([string]$Path)
    if (-not (Test-Path -LiteralPath $Path)) { return 0 }
    $sum = (Get-ChildItem -LiteralPath $Path -Recurse -File -ErrorAction SilentlyContinue |
        Measure-Object -Property Length -Sum).Sum
    if ($null -eq $sum) { return 0 }
    return [math]::Round($sum / 1GB, 3)
}

function Resolve-BVContentProfile {
    <# Decides Full vs LabPreview from real evidence: both maps on disk and
       a fresh vertical-slice stage state whose GenerateTrainingRange,
       VerifyAssets and VerifyMap stages finished OK after the maps were
       last modified. An explicit -Requested Full that cannot be met is
       reported invalid (the caller must fail, never silently downgrade);
       an auto request falls back to LabPreview with a loud reason. #>
    param(
        [string]$ProjectRoot,
        [string]$Requested = ""
    )
    $labFile = Join-Path $ProjectRoot 'Content\BlackVeil\Maps\Development\L_PhysicsLab.umap'
    $trainingFile = Join-Path $ProjectRoot 'Content\BlackVeil\Maps\Development\L_TrainingRange.umap'
    $labExists = Test-Path -LiteralPath $labFile -PathType Leaf
    $trainingExists = Test-Path -LiteralPath $trainingFile -PathType Leaf
    $reasons = New-Object System.Collections.Generic.List[string]
    $trainingVerified = $false

    if ($trainingExists) {
        $statePath = Join-Path $ProjectRoot 'Tools\Logs\vertical-slice\stage-state.json'
        $state = $null
        if (Test-Path -LiteralPath $statePath -PathType Leaf) {
            try { $state = Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json } catch { $state = $null }
        }
        if ($state -and $state.stages) {
            $ok = $true
            $latest = $null
            foreach ($stageId in @('GenerateTrainingRange', 'VerifyAssets', 'VerifyMap')) {
                $stage = $state.stages.$stageId
                if (-not $stage -or [string]$stage.status -ne 'ok') { $ok = $false; break }
                try {
                    $ts = [DateTime]::Parse([string]$stage.finished)
                    if ($null -eq $latest -or $ts -gt $latest) { $latest = $ts }
                } catch { $ok = $false; break }
            }
            if ($ok -and $latest) {
                $trainingMtime = (Get-Item -LiteralPath $trainingFile).LastWriteTime
                $newestMap = $trainingMtime
                if ($labExists) {
                    $labMtime = (Get-Item -LiteralPath $labFile).LastWriteTime
                    if ($labMtime -gt $newestMap) { $newestMap = $labMtime }
                }
                if ($latest -ge $newestMap.AddHours(-1)) {
                    $trainingVerified = $true
                } else {
                    $reasons.Add('El informe del vertical slice es anterior a los mapas actuales (contenido regenerado despues de verificar).')
                }
            } else {
                $reasons.Add('El estado del vertical slice no marca GenerateTrainingRange/VerifyAssets/VerifyMap como ok.')
            }
        } else {
            $reasons.Add('No se encontro un informe valido del vertical slice (Tools\Logs\vertical-slice\stage-state.json).')
        }
    }

    $labPkg = '/Game/BlackVeil/Maps/Development/L_PhysicsLab'
    $trainingPkg = '/Game/BlackVeil/Maps/Development/L_TrainingRange'
    $profile = ''
    $valid = $false
    $maps = @()

    if ($Requested -eq 'Full') {
        $profile = 'Full'
        if ($labExists -and $trainingVerified) {
            $valid = $true
            $maps = @($labPkg, $trainingPkg)
        } else {
            $reasons.Add('Perfil Full solicitado pero el campo de entrenamiento no esta verificado o falta el laboratorio.')
        }
    } elseif ($Requested -eq 'LabPreview') {
        $profile = 'LabPreview'
        if ($labExists) {
            $valid = $true
            $maps = @($labPkg)
        } else {
            $reasons.Add('Falta L_PhysicsLab.umap; ni siquiera LabPreview es posible.')
        }
    } else {
        if ($labExists -and $trainingVerified) {
            $profile = 'Full'
            $valid = $true
            $maps = @($labPkg, $trainingPkg)
        } elseif ($labExists) {
            $profile = 'LabPreview'
            $valid = $true
            $maps = @($labPkg)
            $reasons.Add('DEGRADADO VISIBLE: Full no disponible; se construye LabPreview (incompleto). Exige -Profile Full para fallar si falta contenido o usa -PrepareContent para generarlo.')
        } else {
            $profile = 'LabPreview'
            $valid = $false
            $reasons.Add('Falta L_PhysicsLab.umap en el proyecto.')
        }
    }

    return [pscustomobject]@{
        Profile = $profile
        Valid = $valid
        IncludedMaps = $maps
        LabExists = $labExists
        TrainingExists = $trainingExists
        TrainingVerified = $trainingVerified
        Reasons = @($reasons)
        Requested = $Requested
    }
}

function New-BVBuildInfo {
    <# Builds the BUILD_INFO object shipped inside every beta package.
       Contains no absolute paths, no user data and no secrets. #>
    param(
        [string]$Configuration = 'Development',
        [string]$ContentProfile = 'LabPreview',
        [string[]]$IncludedMaps = @(),
        [string[]]$IncludedFeatures = @(),
        [string[]]$MissingFeatures = @(),
        [string]$CookStatus = 'UNKNOWN',
        [string]$PackagingStatus = 'UNKNOWN',
        [string]$VerificationStatus = 'PENDING',
        [string]$SmokeTestStatus = 'SKIPPED',
        [string]$GitCommit = 'unknown',
        [string]$GitBranch = 'unknown',
        [bool]$WorkingTreeDirty = $true,
        [string]$EngineVersion = 'unknown',
        [string]$ContentFingerprint = '',
        [string]$BuildNumber = 'DEV',
        [double]$PackageSizeGB = 0
    )
    return [pscustomobject][ordered]@{
        ProductName = 'BLACK VEIL'
        TechnicalName = 'BlackVeil'
        Version = '0.1.0-beta'
        BuildNumber = $BuildNumber
        BuildDate = (Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ')
        GitCommit = $GitCommit
        GitBranch = $GitBranch
        WorkingTreeDirty = $WorkingTreeDirty
        EngineVersion = $EngineVersion
        Configuration = $Configuration
        TargetPlatform = 'Win64'
        ContentProfile = $ContentProfile
        IncludedMaps = @($IncludedMaps)
        IncludedFeatures = @($IncludedFeatures)
        MissingFeatures = @($MissingFeatures)
        CookStatus = $CookStatus
        PackagingStatus = $PackagingStatus
        VerificationStatus = $VerificationStatus
        SmokeTestStatus = $SmokeTestStatus
        Incomplete = ($ContentProfile -ne 'Full')
        ContentFingerprint = $ContentFingerprint
        PackageSizeGB = $PackageSizeGB
    }
}

function Get-BVGitInfo {
    <# Commit/branch/dirty/commit-count through the shared process executor.
       Unknown values stay explicit ('unknown', Dirty=$true conservative). #>
    param([string]$ProjectRoot)
    $result = [pscustomobject]@{ Commit = 'unknown'; Branch = 'unknown'; Dirty = $true; CommitCount = 0 }
    $gitCmd = Get-Command git -ErrorAction SilentlyContinue
    if (-not $gitCmd) { return $result }

    $stamp = [Guid]::NewGuid().ToString('N').Substring(0, 8)
    $tmpBase = Join-Path ([System.IO.Path]::GetTempPath()) ("bv-gitinfo-{0}" -f $stamp)
    $queries = @(
        @{ Key = 'Commit'; Extra = @('rev-parse', 'HEAD') },
        @{ Key = 'Branch'; Extra = @('rev-parse', '--abbrev-ref', 'HEAD') },
        @{ Key = 'Count'; Extra = @('rev-list', '--count', 'HEAD') }
    )
    foreach ($query in $queries) {
        $out = "$tmpBase-$($query.Key).log"
        $argsList = @('-C', $ProjectRoot) + $query.Extra
        $res = Invoke-BVExternalProcess -FilePath $gitCmd.Source -Arguments $argsList `
            -StdoutLogFile $out -StderrLogFile ($out + '.err') -NoTail -Quiet -HeartbeatSeconds 0
        $text = ''
        if ((Test-BVProcessSucceeded -Result $res) -and (Test-Path -LiteralPath $out -PathType Leaf)) {
            $raw = Get-Content -LiteralPath $out -Raw -ErrorAction SilentlyContinue
            if ($null -ne $raw) { $text = ([string]$raw).Trim() }
        }
        Remove-Item -LiteralPath $out, ($out + '.err') -Force -ErrorAction SilentlyContinue
        switch ($query.Key) {
            'Commit' { if ($text) { $result.Commit = $text } }
            'Branch' { if ($text) { $result.Branch = $text } }
            'Count' {
                $count = 0
                if ([int]::TryParse($text, [ref]$count)) { $result.CommitCount = $count }
            }
        }
    }

    $statusOut = "$tmpBase-Status.log"
    $statusArgs = @('-C', $ProjectRoot, 'status', '--porcelain')
    $statusRes = Invoke-BVExternalProcess -FilePath $gitCmd.Source -Arguments $statusArgs `
        -StdoutLogFile $statusOut -StderrLogFile ($statusOut + '.err') -NoTail -Quiet -HeartbeatSeconds 0
    if (Test-BVProcessSucceeded -Result $statusRes) {
        $statusText = Get-Content -LiteralPath $statusOut -Raw -ErrorAction SilentlyContinue
        $result.Dirty = -not [string]::IsNullOrWhiteSpace([string]$statusText)
    }
    Remove-Item -LiteralPath $statusOut, ($statusOut + '.err') -Force -ErrorAction SilentlyContinue
    return $result
}

Export-ModuleMember -Function Get-BVProjectRoot, Get-BVEngineVersion, Find-BVEngineRoot, `
    Test-BVEditorRunning, Get-BVFreeGB, Get-BVAssetCacheDir, Get-BVLogStem, `
    Format-BVProcessArgument, Get-BVCmdBatchRawArguments, Get-BVBuildBatRawArguments, `
    Get-BVRunUatCookRawArguments, Test-BVEditorTargetFresh, Invoke-BVExternalProcess, Test-BVProcessSucceeded, `
    Format-BVProcessOutcome, Read-BVNewTailLines, Get-BVFileSha256, `
    Get-BVFingerprint, Read-BVStageState, Save-BVStageState, Find-BVPython, `
    Invoke-BVPythonScript, Invoke-BVEditorPython, New-BVPhaseRecord, Invoke-BVPhase, `
    Get-BVBackupBase, Backup-BVContent, Test-BVBackupIntegrity, `
    Test-BVBackupCoversCurrent, Find-BVReusableBackup, Restore-BVBackup, `
    Get-BVShortReport, Write-BVReport, Get-BVProjectVersion, Get-BVGitCommit, `
    Get-BVProcessRunnerFingerprint, Get-BVNormalizedPath, Test-BVPathUnder, `
    Resolve-BVReparseTarget, Test-BVProtectedPath, Assert-BVOutputLayout, `
    Initialize-BVOutputLayout, Get-BVDriveFreeGB, Get-BVDirectorySizeGB, `
    Resolve-BVContentProfile, New-BVBuildInfo, Get-BVGitInfo
