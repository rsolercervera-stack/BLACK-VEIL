#Requires -Version 5.1
<#
.SYNOPSIS
  Autorregresion del ejecutor de procesos compartido (session 003).
  Ejecuta procesos REALES (powershell, python del sistema) y verifica que
  Invoke-BVExternalProcess / Invoke-BVPythonScript:
   - devuelven UN solo objeto estructurado (sin contaminacion de pipeline)
   - capturan el ExitCode real (0 bueno; 1/12/37/7 literales; null nunca 0)
   - no pierden salidas (deadlock stdout/stderr, procesos rapidos)
   - respetan rutas/argumentos con espacios, comillas y caracteres especiales
   - aplican timeouts y reportan ProcessStartFailed sin exito falso
   - propagan codigos en PS-en-PS y no dejan que el diagnostico sustituya
     al codigo de la fase fallida original
  No usa Unreal, no descarga nada, no toca Content. Escribe informes en
  Tools\Logs\BVProcessRunner-<stamp>.txt/.json.
  Resumen compacto por consola: TESTS= PASSED= FAILED= RESULT=
.EXAMPLE
  powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\TestProcessRunner.ps1
.EXAMPLE
  .\Tools\Automation\TestProcessRunner.ps1 -Fast
#>
param(
    [string]$ProjectRoot = "",
    [switch]$Fast
)
$ErrorActionPreference = "Stop"

Import-Module (Join-Path $PSScriptRoot "BVVerticalSlice.Common.psm1") -Force

$root = Get-BVProjectRoot -Requested $ProjectRoot
$modulePath = Join-Path $PSScriptRoot "BVVerticalSlice.Common.psm1"
$diagScript = Join-Path $PSScriptRoot "DiagnoseBlackVeil.ps1"
$fingerprint = Get-BVProcessRunnerFingerprint
$runId = "BV-RUNNER-" + (Get-Date -Format "yyyyMMdd-HHmmss") + "-" + [Guid]::NewGuid().ToString("N").Substring(0, 8)

$logsDir = Join-Path $root "Tools\Logs"
New-Item -ItemType Directory -Force -Path $logsDir | Out-Null
$tmpBase = Join-Path ([System.IO.Path]::GetTempPath()) ("bv-runner-tests-" + [Guid]::NewGuid().ToString("N"))
$tmpLogs = Join-Path $tmpBase "logs"
New-Item -ItemType Directory -Force -Path $tmpLogs | Out-Null

$psExe = (Get-Command powershell -ErrorAction SilentlyContinue).Source
if (-not $psExe) { $psExe = Join-Path $PSHOME "powershell.exe" }
$pythonInfo = Find-BVPython

$script:testResults = @()
function Add-BVRunnerResult {
    param([string]$Name, [bool]$Pass, [string]$Detail)
    $script:testResults += [PSCustomObject]@{ name = $Name; pass = $Pass; detail = $Detail }
    $tag = "FAIL"
    $color = "Red"
    if ($Pass) { $tag = "PASS"; $color = "Green" }
    Write-Host "[RUNNER] $tag $Name - $Detail" -ForegroundColor $color
}

function Invoke-TestProc {
    param(
        [string]$Name,
        [string]$FilePath,
        [string[]]$Arguments = @(),
        [int]$TimeoutSeconds = 180,
        [string]$WorkingDirectory = "",
        [switch]$NoTail
    )
    $outLog = Join-Path $tmpLogs "$Name.out.log"
    $errLog = Join-Path $tmpLogs "$Name.err.log"
    return (Invoke-BVExternalProcess -FilePath $FilePath -Arguments $Arguments `
        -StdoutLogFile $outLog -StderrLogFile $errLog -NoTail:$NoTail `
        -TimeoutSeconds $TimeoutSeconds -WorkingDirectory $WorkingDirectory -Quiet -HeartbeatSeconds 0)
}

function Read-TestLogText {
    param([string]$Path)
    if (Test-Path -LiteralPath $Path -PathType Leaf) {
        return [System.IO.File]::ReadAllText($Path, [System.Text.Encoding]::UTF8)
    }
    return ""
}

Write-Host "=== BLACK VEIL - TestProcessRunner (session 003) ===" -ForegroundColor Cyan
Write-Host "RunId: $runId"
Write-Host "Fingerprint ejecutor: $fingerprint"
Write-Host "PowerShell: $psExe"
if ($pythonInfo) { Write-Host "Python: $($pythonInfo.Exe)" } else { Write-Host "Python: NO ENCONTRADO (los tests de python fallaran honestamente)" -ForegroundColor Yellow }

# ---------- 01-04: codigos PowerShell ----------
foreach ($t in @(
    @{ Id = "01"; Code = 0 },
    @{ Id = "02"; Code = 1 },
    @{ Id = "03"; Code = 12 },
    @{ Id = "04"; Code = 37 }
)) {
    if ($Fast -and $t.Id -notin @("01")) { continue }
    try {
        $res = Invoke-TestProc -Name ("t" + $t.Id) -FilePath $psExe `
            -Arguments @("-NoProfile", "-Command", ("exit " + $t.Code))
        $ok = ($res.Started -and $res.Completed -and $res.ExitCodeAvailable -and $res.ExitCode -eq $t.Code -and $res.ExecutionStatus -eq "ProcessCompleted")
        if ($t.Code -eq 0) { $ok = $ok -and (Test-BVProcessSucceeded -Result $res) }
        else { $ok = $ok -and (-not (Test-BVProcessSucceeded -Result $res)) }
        Add-BVRunnerResult -Name ("powershell exit " + $t.Code + " (test " + $t.Id + ")") -Pass $ok `
            -Detail ("NativeExitCode=$(Format-BVProcessOutcome -Result $res)")
    } catch {
        Add-BVRunnerResult -Name ("powershell exit " + $t.Code + " (test " + $t.Id + ")") -Pass $false -Detail ("excepcion: " + $_.Exception.Message)
    }
}

# ---------- 05-06: codigos Python ----------
if (-not $Fast -or $true) {
    foreach ($t in @(
        @{ Id = "05"; Code = 0 },
        @{ Id = "06"; Code = 7 }
    )) {
        if ($Fast -and $t.Id -ne "05") { continue }
        try {
            if (-not $pythonInfo) { throw "python no encontrado en esta maquina" }
            $pyArgs = @()
            if ($pythonInfo.Prefix) { $pyArgs += $pythonInfo.Prefix }
            $pyArgs += @("-c", ("import sys; sys.exit(" + $t.Code + ")"))
            $res = Invoke-TestProc -Name ("t" + $t.Id) -FilePath ([string]$pythonInfo.Exe) -Arguments $pyArgs
            $ok = ($res.Completed -and $res.ExitCodeAvailable -and $res.ExitCode -eq $t.Code)
            if ($t.Code -eq 0) { $ok = $ok -and (Test-BVProcessSucceeded -Result $res) }
            else { $ok = $ok -and (-not (Test-BVProcessSucceeded -Result $res)) }
            Add-BVRunnerResult -Name ("python exit " + $t.Code + " (test " + $t.Id + ")") -Pass $ok `
                -Detail ("NativeExitCode=$(Format-BVProcessOutcome -Result $res)")
        } catch {
            Add-BVRunnerResult -Name ("python exit " + $t.Code + " (test " + $t.Id + ")") -Pass $false -Detail ("excepcion: " + $_.Exception.Message)
        }
    }
}

# ---------- 07-09: streams separados ----------
try {
    if (-not $pythonInfo) { throw "python no encontrado" }
    $pyArgs = @()
    if ($pythonInfo.Prefix) { $pyArgs += $pythonInfo.Prefix }
    $pyArgs += @("-c", "print('BV-STDOUT-MARKER')")
    $res7 = Invoke-TestProc -Name "t07" -FilePath ([string]$pythonInfo.Exe) -Arguments $pyArgs
    $out7 = Read-TestLogText -Path $res7.StdOutPath
    $err7 = Read-TestLogText -Path $res7.StdErrPath
    $ok7 = ((Test-BVProcessSucceeded -Result $res7) -and $out7.Contains("BV-STDOUT-MARKER") -and $err7.Trim() -eq "")
    Add-BVRunnerResult -Name "stdout only (test 07)" -Pass $ok7 -Detail ("exit=$($res7.ExitCode) stdoutMarca=$($out7.Contains('BV-STDOUT-MARKER')) stderrVacio=$($err7.Trim() -eq '')")
} catch {
    Add-BVRunnerResult -Name "stdout only (test 07)" -Pass $false -Detail ("excepcion: " + $_.Exception.Message)
}

if (-not $Fast) {
    try {
        if (-not $pythonInfo) { throw "python no encontrado" }
        $pyArgs = @()
        if ($pythonInfo.Prefix) { $pyArgs += $pythonInfo.Prefix }
        $pyArgs += @("-c", "import sys; print('BV-STDERR-MARKER', file=sys.stderr); sys.exit(0)")
        $res8 = Invoke-TestProc -Name "t08" -FilePath ([string]$pythonInfo.Exe) -Arguments $pyArgs
        $err8 = Read-TestLogText -Path $res8.StdErrPath
        $ok8 = ((Test-BVProcessSucceeded -Result $res8) -and $err8.Contains("BV-STDERR-MARKER"))
        Add-BVRunnerResult -Name "stderr con exit 0 (test 08)" -Pass $ok8 -Detail ("exit=$($res8.ExitCode) stderrMarca=$($err8.Contains('BV-STDERR-MARKER')) (stderr no convierte exito en fallo)")
    } catch {
        Add-BVRunnerResult -Name "stderr con exit 0 (test 08)" -Pass $false -Detail ("excepcion: " + $_.Exception.Message)
    }

    try {
        if (-not $pythonInfo) { throw "python no encontrado" }
        $pyArgs = @()
        if ($pythonInfo.Prefix) { $pyArgs += $pythonInfo.Prefix }
        $pyArgs += @("-c", "import sys; print('BV-OUT-ONLY'); print('BV-ERR-ONLY', file=sys.stderr)")
        $res9 = Invoke-TestProc -Name "t09" -FilePath ([string]$pythonInfo.Exe) -Arguments $pyArgs
        $out9 = Read-TestLogText -Path $res9.StdOutPath
        $err9 = Read-TestLogText -Path $res9.StdErrPath
        $ok9 = ((Test-BVProcessSucceeded -Result $res9) -and $out9.Contains("BV-OUT-ONLY") -and $err9.Contains("BV-ERR-ONLY") -and -not $out9.Contains("BV-ERR-ONLY") -and -not $err9.Contains("BV-OUT-ONLY"))
        Add-BVRunnerResult -Name "stdout+stderr sin cruzar (test 09)" -Pass $ok9 -Detail ("exit=$($res9.ExitCode) separados=$ok9")
    } catch {
        Add-BVRunnerResult -Name "stdout+stderr sin cruzar (test 09)" -Pass $false -Detail ("excepcion: " + $_.Exception.Message)
    }

    # ---------- 10: carrera de procesos rapidos x25 ----------
    try {
        $raceFails = 0
        for ($i = 0; $i -lt 25; $i++) {
            $r = Invoke-TestProc -Name "t10" -FilePath $psExe -Arguments @("-NoProfile", "-Command", "exit 0") -TimeoutSeconds 60
            if (-not (Test-BVProcessSucceeded -Result $r)) { $raceFails += 1 }
        }
        Add-BVRunnerResult -Name "procesos rapidos x25 sin perder ExitCode (test 10)" -Pass ($raceFails -eq 0) -Detail ("fallos=$raceFails/25")
    } catch {
        Add-BVRunnerResult -Name "procesos rapidos x25 sin perder ExitCode (test 10)" -Pass $false -Detail ("excepcion: " + $_.Exception.Message)
    }

    # ---------- 11: salida grande simultanea (anti-deadlock) ----------
    try {
        if (-not $pythonInfo) { throw "python no encontrado" }
        $bigScript = Join-Path $tmpBase "big_writer.py"
        @(
            "import sys",
            "for i in range(20000):",
            "    sys.stdout.write('BVOUT %d ' % i + 'x' * 90 + chr(10))",
            "    sys.stderr.write('BVERR %d ' % i + 'y' * 90 + chr(10))",
            "sys.stdout.flush(); sys.stderr.flush()"
        ) | Set-Content -LiteralPath $bigScript -Encoding UTF8
        $pyArgs = @()
        if ($pythonInfo.Prefix) { $pyArgs += $pythonInfo.Prefix }
        $pyArgs += @($bigScript)
        $res11 = Invoke-TestProc -Name "t11" -FilePath ([string]$pythonInfo.Exe) -Arguments $pyArgs -TimeoutSeconds 240
        $sizeOut = 0; $sizeErr = 0
        if (Test-Path -LiteralPath $res11.StdOutPath -PathType Leaf) { $sizeOut = (Get-Item -LiteralPath $res11.StdOutPath).Length }
        if (Test-Path -LiteralPath $res11.StdErrPath -PathType Leaf) { $sizeErr = (Get-Item -LiteralPath $res11.StdErrPath).Length }
        $ok11 = ((Test-BVProcessSucceeded -Result $res11) -and $sizeOut -gt 1000000 -and $sizeErr -gt 1000000)
        Add-BVRunnerResult -Name "stdout+stderr grandes sin deadlock (test 11)" -Pass $ok11 -Detail ("exit=$($res11.ExitCode) stdoutBytes=$sizeOut stderrBytes=$sizeErr duracion=$($res11.DurationSeconds)s")
    } catch {
        Add-BVRunnerResult -Name "stdout+stderr grandes sin deadlock (test 11)" -Pass $false -Detail ("excepcion: " + $_.Exception.Message)
    }

    # ---------- 12: rutas con espacios + WorkingDirectory ----------
    try {
        $spDir = Join-Path $tmpBase "dir con espacios"
        $spWd = Join-Path $tmpBase "wd con espacios"
        New-Item -ItemType Directory -Force -Path $spDir | Out-Null
        New-Item -ItemType Directory -Force -Path $spWd | Out-Null
        $childPs1 = Join-Path $spDir "child exit5.ps1"
        @(
            "[System.IO.File]::WriteAllText((Join-Path (Get-Location) 'marker.txt'), 'ok')",
            "exit 5"
        ) | Set-Content -LiteralPath $childPs1 -Encoding UTF8
        $res12 = Invoke-TestProc -Name "t12" -FilePath $psExe `
            -Arguments @("-NoProfile", "-File", $childPs1) -WorkingDirectory $spWd
        $markerOk = Test-Path -LiteralPath (Join-Path $spWd "marker.txt") -PathType Leaf
        $ok12 = ($res12.ExitCodeAvailable -and $res12.ExitCode -eq 5 -and $markerOk)
        Add-BVRunnerResult -Name "ruta con espacios + WorkingDirectory (test 12)" -Pass $ok12 -Detail ("exit=$($res12.ExitCode) marker=$markerOk (esperado exit 5)")
    } catch {
        Add-BVRunnerResult -Name "ruta con espacios + WorkingDirectory (test 12)" -Pass $false -Detail ("excepcion: " + $_.Exception.Message)
    }

    # ---------- 13: argumentos especiales ----------
    try {
        if (-not $pythonInfo) { throw "python no encontrado" }
        $echoScript = Join-Path $tmpBase "argv_echo.py"
        @(
            "import json, sys",
            "out = sys.argv[1]",
            "with open(out, 'w', encoding='utf-8') as fh:",
            "    json.dump(sys.argv[2:], fh, ensure_ascii=False)"
        ) | Set-Content -LiteralPath $echoScript -Encoding UTF8
        $argvOut = Join-Path $tmpBase "argv_out.json"
        $expectedArgs = @("a b", 'say "hi"', "a&b|c", "áéñ-ú", "%PATH%", '$HOME', "back\slash", "trail\", "comilla'simple", "")
        $pyArgs = @()
        if ($pythonInfo.Prefix) { $pyArgs += $pythonInfo.Prefix }
        $pyArgs += @($echoScript, $argvOut) + $expectedArgs
        $res13 = Invoke-TestProc -Name "t13" -FilePath ([string]$pythonInfo.Exe) -Arguments $pyArgs
        $ok13 = $false
        $detail13 = "sin salida argv"
        if (Test-Path -LiteralPath $argvOut -PathType Leaf) {
            $parsed = @(Get-Content -LiteralPath $argvOut -Raw -Encoding UTF8 | ConvertFrom-Json)
            $detail13 = "recibidos=" + ($parsed -join " | ")
            if ($parsed.Count -eq $expectedArgs.Count) {
                $ok13 = $true
                for ($i = 0; $i -lt $expectedArgs.Count; $i++) {
                    if ([string]$parsed[$i] -ne [string]$expectedArgs[$i]) { $ok13 = $false }
                }
            }
        }
        $ok13 = $ok13 -and (Test-BVProcessSucceeded -Result $res13)
        Add-BVRunnerResult -Name "argumentos con espacios/comillas/especiales (test 13)" -Pass $ok13 -Detail ("exit=$($res13.ExitCode) $detail13")
    } catch {
        Add-BVRunnerResult -Name "argumentos con espacios/comillas/especiales (test 13)" -Pass $false -Detail ("excepcion: " + $_.Exception.Message)
    }

    # ---------- 14: timeout corto ----------
    try {
        if (-not $pythonInfo) { throw "python no encontrado" }
        $pyArgs = @()
        if ($pythonInfo.Prefix) { $pyArgs += $pythonInfo.Prefix }
        $pyArgs += @("-c", "import time; time.sleep(30)")
        $res14 = Invoke-TestProc -Name "t14" -FilePath ([string]$pythonInfo.Exe) -Arguments $pyArgs -TimeoutSeconds 3
        $ok14 = ($res14.TimedOut -and $res14.ExecutionStatus -eq "ProcessTimedOut" -and -not (Test-BVProcessSucceeded -Result $res14) -and $res14.DurationSeconds -lt 25)
        Add-BVRunnerResult -Name "timeout corto (test 14)" -Pass $ok14 -Detail ("status=$($res14.ExecutionStatus) TimedOut=$($res14.TimedOut) duracion=$($res14.DurationSeconds)s")
    } catch {
        Add-BVRunnerResult -Name "timeout corto (test 14)" -Pass $false -Detail ("excepcion: " + $_.Exception.Message)
    }

    # ---------- 17: validador estatico real ----------
    try {
        if (-not $pythonInfo) { throw "python no encontrado" }
        $validator = Join-Path $root "Tools\Validation\validate_project.py"
        $vLog = Join-Path $tmpLogs "t17-validate.log"
        $res17 = Invoke-BVPythonScript -Python $pythonInfo -Arguments @($validator) -LogFile $vLog -Label "SelfTest validate_project" -TimeoutSeconds 600
        $vText = Read-TestLogText -Path $res17.StdOutPath
        $ok17 = $res17.ExitCodeAvailable -and $vText.Contains("comprobaciones")
        $detail17 = "ExitCode determinable; resumen presente=$($vText.Contains('comprobaciones'))"
        if ($vText -match "0 fallos") {
            $ok17 = $ok17 -and ($res17.ExitCode -eq 0)
            $detail17 = "validador reporta 0 fallos -> exit debe ser 0 (es $($res17.ExitCode))"
        } elseif ($vText -match "[1-9]\d* fallos") {
            $ok17 = $ok17 -and ($res17.ExitCode -eq 1)
            $detail17 = "validador reporta fallos -> exit debe ser 1 (es $($res17.ExitCode))"
        } else {
            $ok17 = $false
            $detail17 = "no se encontro el resumen 'fallos' del validador"
        }
        Add-BVRunnerResult -Name "validate_project.py real (test 17)" -Pass $ok17 -Detail ("exit=$($res17.ExitCode) $detail17")
    } catch {
        Add-BVRunnerResult -Name "validate_project.py real (test 17)" -Pass $false -Detail ("excepcion: " + $_.Exception.Message)
    }

    # ---------- 16: PS-en-PS propagacion ----------
    try {
        $innerOut = Join-Path $tmpLogs "t16.inner.out.log"
        $innerErr = Join-Path $tmpLogs "t16.inner.err.log"
        $wrap16 = Join-Path $tmpBase "wrap_psinps.ps1"
        $wrap16Text = @'
$ErrorActionPreference = 'Stop'
Import-Module '__MODULE__' -Force
$res = Invoke-BVExternalProcess -FilePath '__PSEXE__' -Arguments @('-NoProfile', '-Command', 'exit 12') -StdoutLogFile '__OUT__' -StderrLogFile '__ERR__' -NoTail -Quiet -Label 'inner'
if ($res.ExitCodeAvailable) { exit ([int]$res.ExitCode) }
exit 99
'@
        $wrap16Text = $wrap16Text.Replace('__MODULE__', $modulePath).Replace('__PSEXE__', $psExe).Replace('__OUT__', $innerOut).Replace('__ERR__', $innerErr)
        $wrap16Text | Set-Content -LiteralPath $wrap16 -Encoding UTF8
        $res16 = Invoke-TestProc -Name "t16" -FilePath $psExe -Arguments @("-NoProfile", "-File", $wrap16) -TimeoutSeconds 300
        $ok16 = ($res16.ExitCodeAvailable -and $res16.ExitCode -eq 12 -and $res16.Completed)
        Add-BVRunnerResult -Name "propagacion PS-en-PS exit 12 (test 16)" -Pass $ok16 -Detail ("exit externo=$($res16.ExitCode) (esperado 12; 99 = ejecutor interno sin codigo)")
    } catch {
        Add-BVRunnerResult -Name "propagacion PS-en-PS exit 12 (test 16)" -Pass $false -Detail ("excepcion: " + $_.Exception.Message)
    }

    # ---------- 19: Unicode ----------
    try {
        if (-not $pythonInfo) { throw "python no encontrado" }
        $uniDir = Join-Path $tmpBase "carpeta áéñ"
        New-Item -ItemType Directory -Force -Path $uniDir | Out-Null
        $uniScript = Join-Path $tmpBase "uni_writer.py"
        @(
            "import os, sys",
            "d = sys.argv[1]",
            "os.makedirs(d, exist_ok=True)",
            "with open(os.path.join(d, 'señal.txt'), 'w', encoding='utf-8') as fh:",
            "    fh.write('áéñ codigo BV-UNICODE')",
            "print('BV-UNICODE-WRITTEN')"
        ) | Set-Content -LiteralPath $uniScript -Encoding UTF8
        $pyArgs = @()
        if ($pythonInfo.Prefix) { $pyArgs += $pythonInfo.Prefix }
        $pyArgs += @($uniScript, $uniDir)
        $res19 = Invoke-TestProc -Name "t19" -FilePath ([string]$pythonInfo.Exe) -Arguments $pyArgs
        $uniFile = Join-Path $uniDir "señal.txt"
        $uniOk = $false
        $detail19 = "sin fichero unicode"
        if (Test-Path -LiteralPath $uniFile -PathType Leaf) {
            $content = [System.IO.File]::ReadAllText($uniFile, [System.Text.Encoding]::UTF8)
            $detail19 = "contenido=" + $content
            $uniOk = $content.Contains("áéñ")
        }
        # Tail incremental sobre UTF-8 con linea parcial final.
        $tailFile = Join-Path $tmpBase "tail-utf8.log"
        $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
        [System.IO.File]::WriteAllText($tailFile, "línea áéñ completa`nparcial sin terminar", $utf8NoBom)
        $offset = [long]0
        $buffer = ""
        $tailLines = @(Read-BVNewTailLines -Path $tailFile -Offset ([ref]$offset) -Buffer ([ref]$buffer))
        $tailOk = ($tailLines.Count -ge 1 -and [string]$tailLines[0] -like "*áéñ*")
        $ok19 = ((Test-BVProcessSucceeded -Result $res19) -and $uniOk -and $tailOk)
        Add-BVRunnerResult -Name "rutas/contenido Unicode (test 19)" -Pass $ok19 -Detail ("exit=$($res19.ExitCode) $detail19 tailOk=$tailOk")
    } catch {
        Add-BVRunnerResult -Name "rutas/contenido Unicode (test 19)" -Pass $false -Detail ("excepcion: " + $_.Exception.Message)
    }

    # ---------- 20: el diagnostico no sustituye el codigo original ----------
    try {
        $wrap20 = Join-Path $tmpBase "wrap_diag.ps1"
        $o1 = Join-Path $tmpLogs "t20.orig.out.log"; $e1 = Join-Path $tmpLogs "t20.orig.err.log"
        $o2 = Join-Path $tmpLogs "t20.diag.out.log"; $e2 = Join-Path $tmpLogs "t20.diag.err.log"
        $wrap20Text = @'
$ErrorActionPreference = 'Stop'
Import-Module '__MODULE__' -Force
$orig = Invoke-BVExternalProcess -FilePath '__PSEXE__' -Arguments @('-NoProfile', '-Command', 'exit 12') -StdoutLogFile '__O1__' -StderrLogFile '__E1__' -NoTail -Quiet -Label 'orig'
$diagArgs = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', '__DIAG__', '-ProjectRoot', '__ROOT__', '-NoClipboard', '-RunId', '__RUNID__', '-FailedStage', 'StaticValidation', '-PipelineExitCode', '12')
if ($orig.ExitCodeAvailable) { $diagArgs += @('-NativeExitCode', [string]$orig.ExitCode) }
$null = Invoke-BVExternalProcess -FilePath '__PSEXE__' -Arguments $diagArgs -StdoutLogFile '__O2__' -StderrLogFile '__E2__' -NoTail -Quiet -Label 'diag' -TimeoutSeconds 300
if ($orig.ExitCodeAvailable) { exit ([int]$orig.ExitCode) }
exit 98
'@
        $wrap20Text = $wrap20Text.Replace('__MODULE__', $modulePath).Replace('__PSEXE__', $psExe).Replace('__DIAG__', $diagScript).Replace('__ROOT__', $root).Replace('__RUNID__', $runId).Replace('__O1__', $o1).Replace('__E1__', $e1).Replace('__O2__', $o2).Replace('__E2__', $e2)
        $wrap20Text | Set-Content -LiteralPath $wrap20 -Encoding UTF8
        $res20 = Invoke-TestProc -Name "t20" -FilePath $psExe -Arguments @("-NoProfile", "-File", $wrap20) -TimeoutSeconds 600
        $diagJson = Join-Path $logsDir "BV_LastDiagnostic.json"
        $ok20 = ($res20.ExitCodeAvailable -and $res20.ExitCode -eq 12)
        $detail20 = "exit wrapper=$($res20.ExitCode) (esperado 12, codigo ORIGINAL de fase)"
        if (Test-Path -LiteralPath $diagJson -PathType Leaf) {
            try {
                $diagData = Get-Content -LiteralPath $diagJson -Raw | ConvertFrom-Json
                $diagOk = ([int]$diagData.pipeline_exit_code -eq 12 -and [int]$diagData.native_exit_code -eq 12 -and [string]$diagData.failed_stage -eq "StaticValidation" -and [string]$diagData.run_id -eq $runId)
                $ok20 = $ok20 -and $diagOk
                $detail20 += "; diagnostico pipeline=12 native=12 stage=StaticValidation runIdOk=$([string]$diagData.run_id -eq $runId)"
            } catch { $ok20 = $false; $detail20 += "; BV_LastDiagnostic.json ilegible" }
        } else {
            $ok20 = $false
            $detail20 += "; falta BV_LastDiagnostic.json"
        }
        Add-BVRunnerResult -Name "diagnostico no sustituye codigo de fase (test 20)" -Pass $ok20 -Detail $detail20
    } catch {
        Add-BVRunnerResult -Name "diagnostico no sustituye codigo de fase (test 20)" -Pass $false -Detail ("excepcion: " + $_.Exception.Message)
    }
} else {
    # ---------- 10 (fast): subconjunto rapido de carrera ----------
    try {
        $raceFails = 0
        for ($i = 0; $i -lt 10; $i++) {
            $r = Invoke-TestProc -Name "t10f" -FilePath $psExe -Arguments @("-NoProfile", "-Command", "exit 0") -TimeoutSeconds 60
            if (-not (Test-BVProcessSucceeded -Result $r)) { $raceFails += 1 }
        }
        Add-BVRunnerResult -Name "procesos rapidos x10 sin perder ExitCode (test 10 fast)" -Pass ($raceFails -eq 0) -Detail ("fallos=$raceFails/10")
    } catch {
        Add-BVRunnerResult -Name "procesos rapidos x10 sin perder ExitCode (test 10 fast)" -Pass $false -Detail ("excepcion: " + $_.Exception.Message)
    }
}

# ---------- 15: ejecutable inexistente ----------
try {
    $missing = Join-Path $tmpBase "no-existe-bv-xyz.exe"
    $res15 = Invoke-TestProc -Name "t15" -FilePath $missing -Arguments @("-NoProfile")
    $ok15 = ((-not $res15.Started) -and $res15.ExecutionStatus -eq "ProcessStartFailed" -and -not $res15.ExitCodeAvailable -and -not (Test-BVProcessSucceeded -Result $res15) -and $res15.ErrorMessage.Trim() -ne "")
    Add-BVRunnerResult -Name "ejecutable inexistente sin falso exito (test 15)" -Pass $ok15 -Detail ("status=$($res15.ExecutionStatus) error=$($res15.ErrorMessage)")
} catch {
    Add-BVRunnerResult -Name "ejecutable inexistente sin falso exito (test 15)" -Pass $false -Detail ("excepcion: " + $_.Exception.Message)
}

# ---------- 18: un solo objeto, sin contaminacion ----------
try {
    $out18 = Join-Path $tmpLogs "t18.out.log"
    $err18 = Join-Path $tmpLogs "t18.err.log"
    $captured = @(Invoke-BVExternalProcess -FilePath $psExe -Arguments @("-NoProfile", "-Command", "exit 3") `
        -StdoutLogFile $out18 -StderrLogFile $err18 -NoTail -Quiet -HeartbeatSeconds 0)
    $typeOk = ($captured.Count -eq 1 -and $captured[0] -is [PSCustomObject])
    $props = @("Started", "Completed", "ExecutionStatus", "ExitCodeAvailable", "ExitCode", "TimedOut", "DurationSeconds", "StdOutPath", "StdErrPath", "ErrorMessage")
    $propsOk = $true
    if ($typeOk) {
        foreach ($prop in $props) {
            if ($null -eq $captured[0].PSObject.Properties[$prop]) { $propsOk = $false }
        }
    }
    $codeOk = ($typeOk -and $captured[0].ExitCodeAvailable -and $captured[0].ExitCode -eq 3)
    $ok18 = ($typeOk -and $propsOk -and $codeOk)
    Add-BVRunnerResult -Name "objeto unico sin contaminacion (test 18)" -Pass $ok18 -Detail ("count=$($captured.Count) propsOk=$propsOk exit=$($captured[0].ExitCode) (esperado 3, un solo objeto)")
} catch {
    Add-BVRunnerResult -Name "objeto unico sin contaminacion (test 18)" -Pass $false -Detail ("excepcion: " + $_.Exception.Message)
}

# ---------- Resumen e informes ----------
$passedCount = @($script:testResults | Where-Object { $_.pass }).Count
$failedCount = @($script:testResults | Where-Object { -not $_.pass }).Count
$totalCount = $script:testResults.Count
$resultText = "FAIL"
if ($failedCount -eq 0 -and $totalCount -gt 0) { $resultText = "OK" }

Write-Host ""
Write-Host "TESTS=$totalCount PASSED=$passedCount FAILED=$failedCount RESULT=$resultText"
Write-Host "RUNNER_FINGERPRINT=$fingerprint"
Write-Host "RUNNER_RUN_ID=$runId"

$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
$txtReport = Join-Path $logsDir "BVProcessRunner-$stamp.txt"
$jsonReport = Join-Path $logsDir "BVProcessRunner-$stamp.json"
$reportLines = @(
    "BLACK VEIL - TestProcessRunner ($(Get-Date -Format 'yyyy-MM-dd HH:mm:ss'))",
    "RunId: $runId",
    "Modo: $(if ($Fast) { 'Fast' } else { 'Full' })",
    "Fingerprint ejecutor: $fingerprint",
    "PowerShell: $psExe",
    "TESTS=$totalCount PASSED=$passedCount FAILED=$failedCount RESULT=$resultText",
    ""
)
foreach ($r in $script:testResults) {
    $tag = "FAIL"
    if ($r.pass) { $tag = "PASS" }
    $reportLines += ("[{0}] {1} - {2}" -f $tag, $r.name, $r.detail)
}
$reportLines | Set-Content -LiteralPath $txtReport -Encoding UTF8
@{
    date = (Get-Date).ToString("o")
    run_id = $runId
    mode = $(if ($Fast) { "fast" } else { "full" })
    fingerprint = $fingerprint
    tests = $totalCount
    passed = $passedCount
    failed = $failedCount
    result = $resultText
    results = @($script:testResults | ForEach-Object { @{ name = $_.name; pass = [bool]$_.pass; detail = [string]$_.detail } })
} | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $jsonReport -Encoding UTF8
Write-Host "Informe: $txtReport"
Write-Host "Informe JSON: $jsonReport"

# Limpieza best-effort del temporal de tests (solo lo creado por esta corrida).
try {
    if (Test-Path -LiteralPath $tmpBase -PathType Container) {
        Remove-Item -LiteralPath $tmpBase -Recurse -Force -ErrorAction SilentlyContinue
    }
} catch { }

if ($failedCount -eq 0 -and $totalCount -gt 0) { exit 0 }
exit 22
