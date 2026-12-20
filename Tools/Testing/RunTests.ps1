#Requires -Version 5.1
<# .SYNOPSIS Ejecuta el validador estatico del proyecto y, si existe el editor compilado, las pruebas de automatizacion de Unreal. Distingue ausencia de fallo. #>
param(
    [string]$EngineRoot = "",
    [switch]$SkipUnrealTests
)
$ErrorActionPreference = "Stop"

$repoRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$uproject = Join-Path $repoRoot "BlackVeil.uproject"
$logsDir = Join-Path $repoRoot "Tools\Logs"
New-Item -ItemType Directory -Force -Path $logsDir | Out-Null

Write-Host "=== BLACK VEIL - Pruebas ===" -ForegroundColor Cyan

# 1) Validador estatico (no necesita Unreal). Reporta disponibilidad por separado.
$validator = Join-Path $repoRoot "Tools\Validation\validate_project.py"
$python = Get-Command python -ErrorAction SilentlyContinue
if (-not $python) { $python = Get-Command py -ErrorAction SilentlyContinue }
if ($python -and (Test-Path $validator)) {
    Write-Host "[1/2] Validador estatico..."
    if ($python.Name -eq "py.exe") {
        & $python.Source -3 $validator
    } else {
        & $python.Source $validator
    }
    $validatorExit = $LASTEXITCODE
    if ($validatorExit -ne 0) {
        Write-Host "Validador estatico: FALLO (codigo $validatorExit)." -ForegroundColor Red
    } else {
        Write-Host "Validador estatico: OK." -ForegroundColor Green
    }
} else {
    Write-Host "[1/2] Validador estatico: NO DISPONIBLE (Python no encontrado o falta validate_project.py). No es un fallo del juego." -ForegroundColor Yellow
    $validatorExit = 0
}

# 2) Pruebas de automatizacion de Unreal (solo si el editor esta compilado).
if ($SkipUnrealTests) {
    Write-Host "[2/2] Pruebas Unreal: omitidas por parametro."
    exit $validatorExit
}

# Unreal Engine automation runner - BLACK VEIL / UE 5.4

function Find-BVEngineRoot {
    param([string]$Requested)

    if ($Requested) {
        $paths = @($Requested)
    }
    else {
        $paths = @(
            "C:\Program Files\Epic Games\UE_5.4",
            $env:UE_ROOT,
            $env:UNREAL_ENGINE_ROOT
        )
    }

    foreach ($candidate in $paths) {
        if (!$candidate) {
            continue
        }

        $exe = Join-Path $candidate "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
        $versionFile = Join-Path $candidate "Engine\Build\Build.version"

        if (!(Test-Path -LiteralPath $exe -PathType Leaf)) {
            continue
        }

        if (!(Test-Path -LiteralPath $versionFile -PathType Leaf)) {
            continue
        }

        $version = Get-Content -LiteralPath $versionFile -Raw |
            ConvertFrom-Json

        if (
            $version.MajorVersion -eq 5 -and
            $version.MinorVersion -eq 4 -and
            $version.PatchVersion -eq 4
        ) {
            return $candidate
        }
    }

    return ""
}

function Normalize-BVTestName {
    param([string]$Name)

    return (($Name -replace '\s+', '').ToLowerInvariant())
}

$engine = Find-BVEngineRoot -Requested $EngineRoot

if (!$engine) {
    Write-Host "[BV_TEST] ERROR=UE_5.4.4_NOT_FOUND"
    exit 10
}

$editorCmd = Join-Path $engine "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"

$requiredModules = @(
    "Binaries\Win64\UnrealEditor-BlackVeil.dll",
    "Binaries\Win64\UnrealEditor-BlackVeilEditor.dll"
)

foreach ($module in $requiredModules) {
    $modulePath = Join-Path $repoRoot $module

    if (!(Test-Path -LiteralPath $modulePath -PathType Leaf)) {
        Write-Host "[BV_TEST] ERROR=MISSING_MODULE $module"
        exit 11
    }
}

$activeEditors = @(
    Get-Process -Name "UnrealEditor","UnrealEditor-Cmd" `
        -ErrorAction SilentlyContinue
)

if ($activeEditors.Count -gt 0) {
    Write-Host "[BV_TEST] ERROR=EDITOR_ALREADY_RUNNING"
    exit 12
}

$expected = @(
    "BLACK VEIL.AI.MoraleThresholds",
    "BLACK VEIL.Damage.LocalizedBodyStates",
    "BLACK VEIL.Damage.RegionProfileMapping",
    "BLACK VEIL.Inventory.NoNegativeAmmo"
)

$stamp = Get-Date -Format "yyyyMMdd_HHmmss_fff"

$logFile = Join-Path $logsDir "bv-automation-$stamp.log"
$exportDir = Join-Path $logsDir "Automation_$stamp"
$jsonFile = Join-Path $exportDir "index.json"

New-Item -ItemType Directory -Path $exportDir |
    Out-Null

Write-Host "[BV_TEST] ENGINE=$engine"
Write-Host "[BV_TEST] LOG=$logFile"
Write-Host "[BV_TEST] EXPORT=$exportDir"
Write-Host "[BV_TEST] STATIC_EXIT=$validatorExit"
Write-Host "[BV_TEST] EXPECTED=4"

$arguments = @(
    "`"$uproject`"",
    "-unattended",
    "-nopause",
    "-nosplash",
    "-NullRHI",
    "-NoSound",
    "-NoP4",
    "-NoLiveCoding",
    "-DisablePlugins=AndroidFileServer",
    "-ExecCmds=`"Automation RunTests BLACK VEIL`"",
    "-TestExit=`"Automation Test Queue Empty`"",
    "-ReportExportPath=`"$exportDir`"",
    "-abslog=`"$logFile`""
)

$startInfo = New-Object System.Diagnostics.ProcessStartInfo

$startInfo.FileName = $editorCmd
$startInfo.Arguments = $arguments -join " "
$startInfo.WorkingDirectory = $repoRoot
$startInfo.UseShellExecute = $false
$startInfo.CreateNoWindow = $true

$process = New-Object System.Diagnostics.Process
$process.StartInfo = $startInfo

$timeout = $false
$ueExit = $null

try {
    if (!$process.Start()) {
        throw "Unreal Engine could not be started."
    }

    Write-Host "[BV_TEST] PID=$($process.Id)"

    $timer = [System.Diagnostics.Stopwatch]::StartNew()

    while (!$process.WaitForExit(5000)) {
        $elapsed = [int]$timer.Elapsed.TotalSeconds

        Write-Host "[BV_TEST] ELAPSED=$elapsed"

        if ($elapsed -ge 600) {
            $timeout = $true

            if (!$process.HasExited) {
                $process.Kill()
            }

            if (!$process.WaitForExit(15000)) {
                throw "Unreal process did not stop after timeout."
            }

            break
        }
    }

    $process.WaitForExit()

    $ueExit = $process.ExitCode

    $timer.Stop()

    Write-Host "[BV_TEST] UE_EXIT=$ueExit"
    Write-Host "[BV_TEST] TIMEOUT=$timeout"
    Write-Host "[BV_TEST] SECONDS=$([math]::Round($timer.Elapsed.TotalSeconds,2))"
}
finally {
    $process.Dispose()
}

$lines = @()

if (Test-Path -LiteralPath $logFile -PathType Leaf) {
    $lines = @(
        Get-Content -LiteralPath $logFile |
            ForEach-Object {
                $_ -replace '^\[[^\]]+\]\[\s*\d+\]', ''
            }
    )
}

$diagnostics = @(
    $lines | Where-Object {
        (
            $_ -match 'Test Started|Test Completed|Found \d+ automation tests|No automation tests matched|Automation Test Queue Empty|Fatal error|Unhandled Exception|Ensure condition failed|Assertion failed|BlackVeil\.dll!|:\s*Error:'
        ) -and (
            $_ -notmatch '\[Callstack\]' -or
            $_ -match 'BlackVeil\.dll!'
        )
    } | Select-Object -Unique
)

foreach ($line in ($diagnostics | Select-Object -Last 50)) {
    Write-Host "[BV_TEST_LOG] $line"
}

$engineErrors = @(
    $lines | Where-Object {
        $_ -match ':\s*Error:|Fatal error|Unhandled Exception|Ensure condition failed|Assertion failed' -and
        $_ -notmatch '\[Callstack\]'
    } | Select-Object -Unique
)

$engineWarnings = @(
    $lines | Where-Object {
        $_ -match ':\s*Warning:' -and
        $_ -notmatch '\[Callstack\]'
    } | Select-Object -Unique
)

Write-Host "[BV_TEST] ENGINE_ERRORS=$($engineErrors.Count)"
Write-Host "[BV_TEST] ENGINE_WARNINGS=$($engineWarnings.Count)"

foreach ($line in ($engineWarnings | Select-Object -First 12)) {
    Write-Host "[BV_TEST_WARNING] $line"
}

$jsonAvailable = $false
$jsonInvalid = $false
$jsonTests = @()
$reportFailed = $false

if (Test-Path -LiteralPath $jsonFile -PathType Leaf) {
    try {
        $jsonReport = Get-Content -LiteralPath $jsonFile `
            -Raw -Encoding UTF8 |
            ConvertFrom-Json

        $jsonTests = @(
            $jsonReport.tests | Where-Object {
                $null -ne $_
            }
        )

        $jsonAvailable = $true

        Write-Host "[BV_TEST] JSON=$jsonFile"
        Write-Host "[BV_TEST] JSON_COUNT=$($jsonTests.Count)"
        Write-Host "[BV_TEST] JSON_FAILED=$($jsonReport.failed)"
        Write-Host "[BV_TEST] JSON_NOTRUN=$($jsonReport.notRun)"

        $reportFailed = (
            [int]$jsonReport.failed -gt 0 -or
            [int]$jsonReport.notRun -gt 0 -or
            [int]$jsonReport.inProcess -gt 0 -or
            $jsonTests.Count -lt $expected.Count
        )

        foreach ($entry in $jsonTests) {
            Write-Host "[BV_TEST] RESULT=$($entry.fullTestPath) STATE=$($entry.state) ERRORS=$($entry.errors) WARNINGS=$($entry.warnings)"

            if (
                $entry.state -ne "Success" -or
                [int]$entry.errors -gt 0
            ) {
                $reportFailed = $true

                foreach ($event in (@($entry.entries) | Select-Object -First 15)) {
                    if ($event.event.message) {
                        Write-Host "[BV_TEST_DETAIL] $($event.event.message)"
                    }
                }
            }
        }
    }
    catch {
        $jsonInvalid = $true
        Write-Host "[BV_TEST] JSON_ERROR=$($_.Exception.Message)"
    }
}
else {
    Write-Host "[BV_TEST] JSON=NOT_AVAILABLE"
}

$completed = @(
    $lines | Where-Object {
        $_ -match 'Test Completed'
    }
)

$passed = 0

foreach ($name in $expected) {
    $normalized = Normalize-BVTestName $name

    $matchesJson = @(
        $jsonTests | Where-Object {
            (Normalize-BVTestName ([string]$_.fullTestPath)) -eq $normalized
        }
    )

    $matchesLog = @(
        $completed | Where-Object {
            $pathMatch = [regex]::Match($_, 'Path=\{([^}]+)\}')

            $pathMatch.Success -and (
                (Normalize-BVTestName $pathMatch.Groups[1].Value) -eq $normalized
            )
        }
    )

    $success = $false

    if ($jsonAvailable) {
        if (
            $matchesJson.Count -eq 1 -and
            $matchesJson[0].state -eq "Success" -and
            [int]$matchesJson[0].errors -eq 0
        ) {
            $success = $true
        }
    }
    elseif (!$jsonInvalid) {
        $successfulLogs = @(
            $matchesLog | Where-Object {
                $_ -match 'Result=\{Success\}'
            }
        )

        if (
            $matchesLog.Count -eq 1 -and
            $successfulLogs.Count -eq 1
        ) {
            $success = $true
        }
    }

    $badCompletion = @(
        $matchesLog | Where-Object {
            $_ -notmatch 'Result=\{Success\}'
        }
    )

    if ($badCompletion.Count -gt 0) {
        $success = $false
    }

    if ($success) {
        $passed++
        Write-Host "[BV_TEST] PASS=$name"
    }
    else {
        Write-Host "[BV_TEST] UNCONFIRMED_OR_FAILED=$name"
    }
}

Write-Host "[BV_TEST] CONFIRMED=$passed/4"

if ($timeout) {
    Write-Host "[BV_TEST] RESULT=TIMEOUT"
    exit 20
}

if ($null -eq $ueExit -or $ueExit -ne 0) {
    Write-Host "[BV_TEST] RESULT=ENGINE_EXIT_FAILURE"
    exit 21
}

if (
    $passed -ne $expected.Count -or
    $reportFailed -or
    $jsonInvalid -or
    $engineErrors.Count -gt 0 -or
    $lines.Count -eq 0
) {
    Write-Host "[BV_TEST] RESULT=TEST_FAILURE_OR_INCOMPLETE"
    exit 22
}

Write-Host "[BV_TEST] UNREAL_RESULT=PASS"

if ($validatorExit -ne 0) {
    Write-Host "[BV_TEST] RESULT=STATIC_VALIDATION_FAILURE"
    exit 23
}

Write-Host "[BV_TEST] RESULT=PASS"
exit 0
