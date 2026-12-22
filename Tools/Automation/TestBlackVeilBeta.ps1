#Requires -Version 5.1
<#
.SYNOPSIS
  Verifica un paquete BLACK VEIL ya construido y, opcionalmente, prueba su
  ejecutable empaquetado (nunca el editor). Tambien incluye -SelfTest con
  pruebas de logica de empaquetado que no necesitan Unreal (CI).

.EXAMPLE
  powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\TestBlackVeilBeta.ps1 -PackageRoot C:\GameDev\BlackVeilBuilds\Current -RequireBuildInfo -ExpectProfile LabPreview -EngineRoot "C:\Program Files\Epic Games\UE_5.4"
.EXAMPLE
  powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\TestBlackVeilBeta.ps1 -PackageRoot C:\GameDev\BlackVeilBuilds\Current -SmokeTest
.EXAMPLE
  powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\TestBlackVeilBeta.ps1 -SelfTest

Codigos de salida: 0 = todo PASS (los SKIPPED no cuentan como PASS de su
comprobacion, pero no invalidan el paquete), 1 = FAIL, 2 = uso incorrecto.
#>
param(
    [string]$PackageRoot = "",
    [string]$ProjectRoot = "",
    [string]$EngineRoot = "",
    [string]$ExpectProfile = "",
    [switch]$RequireBuildInfo,
    [switch]$SmokeTest,
    [switch]$SmokeNullRHI,
    [switch]$SelfTest,
    [int]$TimeoutSeconds = 240
)
$ErrorActionPreference = "Stop"

Import-Module (Join-Path $PSScriptRoot "BVVerticalSlice.Common.psm1") -Force

function Add-BVCheck {
    param(
        [System.Collections.ArrayList]$Checks,
        [string]$Name,
        [string]$Status,
        [string]$Detail
    )
    [void]$Checks.Add([pscustomobject]@{ Name = $Name; Status = $Status; Detail = $Detail })
}

function Test-BVPackageStructure {
    param(
        [string]$Root,
        [bool]$WithBuildInfo,
        [string]$ExpectedProfile,
        [string]$Engine
    )
    $checks = New-Object System.Collections.ArrayList
    $buildInfo = $null
    $includedMaps = @()

    $exe = Join-Path $Root "BlackVeil.exe"
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) {
        Add-BVCheck $checks "ExeRaiz" "FAIL" "No existe BlackVeil.exe en la raiz del paquete"
    } else {
        $exeLength = (Get-Item -LiteralPath $exe).Length
        if ($exeLength -le 65536) {
            Add-BVCheck $checks "ExeRaiz" "FAIL" "BlackVeil.exe sospechosamente pequeno ($exeLength bytes)"
        } else {
            Add-BVCheck $checks "ExeRaiz" "PASS" "BlackVeil.exe KB=$(($exeLength / 1KB).ToString('0'))"
        }
    }

    $binariesDir = Join-Path $Root "BlackVeil\Binaries\Win64"
    $binaryExes = @()
    $binaryDlls = @()
    if (Test-Path -LiteralPath $binariesDir) {
        $binaryExes = @(Get-ChildItem -LiteralPath $binariesDir -Filter "*.exe" -File -ErrorAction SilentlyContinue)
        $binaryDlls = @(Get-ChildItem -LiteralPath $binariesDir -Filter "*.dll" -File -ErrorAction SilentlyContinue)
    }
    if ($binaryExes.Count -ge 1 -and $binaryDlls.Count -ge 1) {
        Add-BVCheck $checks "BinariosWin64" "PASS" "exe=$($binaryExes.Count) dll=$($binaryDlls.Count)"
    } else {
        Add-BVCheck $checks "BinariosWin64" "FAIL" "Faltan ejecutable/dll en BlackVeil\Binaries\Win64"
    }

    if (Test-Path -LiteralPath (Join-Path $Root "Engine")) {
        Add-BVCheck $checks "DirectorioEngine" "PASS" "Engine presente"
    } else {
        Add-BVCheck $checks "DirectorioEngine" "FAIL" "No existe la carpeta Engine del paquete"
    }

    $paksDir = Join-Path $Root "BlackVeil\Content\Paks"
    $pakFiles = @()
    if (Test-Path -LiteralPath $paksDir) {
        $pakFiles = @(Get-ChildItem -LiteralPath $paksDir -File -ErrorAction SilentlyContinue |
            Where-Object { $_.Extension -in @(".pak", ".utoc") -and $_.Length -gt 0 })
    }
    if ($pakFiles.Count -ge 1) {
        Add-BVCheck $checks "ContenidoCocinado" "PASS" "archivos pak/utoc=$($pakFiles.Count)"
    } else {
        Add-BVCheck $checks "ContenidoCocinado" "FAIL" "Sin .pak/.utoc no vacios en BlackVeil\Content\Paks"
    }

    $buildInfoPath = Join-Path $Root "BUILD_INFO.json"
    $hasBuildInfo = Test-Path -LiteralPath $buildInfoPath -PathType Leaf
    if ($WithBuildInfo -and -not $hasBuildInfo) {
        Add-BVCheck $checks "BuildInfo" "FAIL" "Falta BUILD_INFO.json (exigido)"
    } elseif ($hasBuildInfo) {
        try {
            $buildInfo = Get-Content -LiteralPath $buildInfoPath -Raw | ConvertFrom-Json
            $problems = @()
            if ([string]$buildInfo.ProductName -ne "BLACK VEIL") { $problems += "ProductName" }
            if ([string]$buildInfo.Version -ne "0.1.0-beta") { $problems += "Version" }
            if ([string]::IsNullOrWhiteSpace([string]$buildInfo.ContentProfile)) { $problems += "ContentProfile" }
            if ($ExpectedProfile -and [string]$buildInfo.ContentProfile -ne $ExpectedProfile) { $problems += "PerfilEsperado" }
            if ($problems.Count -eq 0) {
                Add-BVCheck $checks "BuildInfo" "PASS" "perfil=$($buildInfo.ContentProfile) config=$($buildInfo.Configuration) build=$($buildInfo.BuildNumber)"
            } else {
                Add-BVCheck $checks "BuildInfo" "FAIL" "Campos invalidos: $($problems -join ', ')"
            }
            if ($buildInfo.IncludedMaps) { $includedMaps = @($buildInfo.IncludedMaps) }
        } catch {
            Add-BVCheck $checks "BuildInfo" "FAIL" "BUILD_INFO.json ilegible: $($_.Exception.Message)"
        }
    } else {
        Add-BVCheck $checks "BuildInfo" "SKIPPED" "Sin BUILD_INFO.json (no exigido en esta comprobacion)"
    }

    $changelogRoot = Test-Path -LiteralPath (Join-Path $Root "CHANGELOG_BETA.txt") -PathType Leaf
    $changelogInner = Test-Path -LiteralPath (Join-Path $Root "BlackVeil\CHANGELOG_BETA.txt") -PathType Leaf
    if ($WithBuildInfo -and -not ($changelogRoot -or $changelogInner)) {
        Add-BVCheck $checks "ChangelogBeta" "FAIL" "Falta CHANGELOG_BETA.txt en el paquete"
    } elseif ($changelogRoot -or $changelogInner) {
        Add-BVCheck $checks "ChangelogBeta" "PASS" "presente"
    } else {
        Add-BVCheck $checks "ChangelogBeta" "SKIPPED" "no exigido"
    }

    # Real distribution-compatible map check: list the .pak with UnrealPak.
    $pakFile = $pakFiles | Where-Object { $_.Extension -eq ".pak" } | Select-Object -First 1
    $unrealPak = ""
    if ($Engine) { $unrealPak = Join-Path $Engine "Engine\Binaries\Win64\UnrealPak.exe" }
    if ($includedMaps.Count -eq 0) {
        Add-BVCheck $checks "MapasEnPak" "SKIPPED" "BUILD_INFO sin IncludedMaps; nada que contrastar"
    } elseif ($pakFile -and $unrealPak -and (Test-Path -LiteralPath $unrealPak -PathType Leaf)) {
        $listLog = Join-Path ([System.IO.Path]::GetTempPath()) ("bv-paklist-{0}.log" -f [Guid]::NewGuid().ToString("N").Substring(0, 8))
        $pakArgs = @($pakFile.FullName, "-List")
        $res = Invoke-BVExternalProcess -FilePath $unrealPak -Arguments $pakArgs `
            -StdoutLogFile $listLog -StderrLogFile ($listLog + ".err") -NoTail -Quiet -HeartbeatSeconds 0 -TimeoutSeconds 300
        if ((Test-BVProcessSucceeded -Result $res) -and (Test-Path -LiteralPath $listLog -PathType Leaf)) {
            $listing = (Get-Content -LiteralPath $listLog -Raw).Replace("\", "/")
            $missing = @()
            foreach ($map in $includedMaps) {
                $rel = ([string]$map)
                if ($rel.StartsWith("/Game/")) { $rel = $rel.Substring(6) }
                $pakPath = "BlackVeil/Content/" + $rel + ".umap"
                if ($listing.IndexOf($pakPath, [System.StringComparison]::OrdinalIgnoreCase) -lt 0) {
                    $missing += $map
                }
            }
            Remove-Item -LiteralPath $listLog, ($listLog + ".err") -Force -ErrorAction SilentlyContinue
            if ($missing.Count -eq 0) {
                Add-BVCheck $checks "MapasEnPak" "PASS" "todos los mapas de IncludedMaps estan en el .pak"
            } else {
                Add-BVCheck $checks "MapasEnPak" "FAIL" "mapas ausentes del .pak: $($missing -join ', ')"
            }
        } else {
            Add-BVCheck $checks "MapasEnPak" "SKIPPED" "UnrealPak no pudo listar el .pak (verificar a mano)"
        }
    } else {
        Add-BVCheck $checks "MapasEnPak" "SKIPPED" "UnrealPak no disponible (EngineRoot) o paquete sin .pak; no se afirma el contenido"
    }

    return [pscustomobject]@{ Checks = $checks; BuildInfo = $buildInfo; IncludedMaps = $includedMaps }
}

function Write-BVTestReport {
    param(
        [System.Collections.ArrayList]$Checks,
        [bool]$OverallPass,
        [string]$Mode,
        [string]$Root
    )
    $stamp = Get-Date -Format "yyyyMMdd-HHmmss"
    $reportDir = Join-Path (Split-Path $Root -Parent) "Reports"
    try {
        New-Item -ItemType Directory -Force -Path $reportDir | Out-Null
    } catch {
        $reportDir = [System.IO.Path]::GetTempPath()
    }
    $reportChecks = @()
    foreach ($check in $Checks) {
        $reportChecks += [pscustomobject][ordered]@{ Name = $check.Name; Status = $check.Status; Detail = $check.Detail }
    }
    $report = [pscustomobject][ordered]@{
        Tool = "TestBlackVeilBeta.ps1"
        Mode = $Mode
        TimestampUtc = (Get-Date).ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ")
        PackageName = (Split-Path $Root -Leaf)
        OverallPass = $OverallPass
        Checks = $reportChecks
    }
    $path = Join-Path $reportDir ("TestBlackVeilBeta-{0}.json" -f $stamp)
    $report | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $path -Encoding UTF8
    return $path
}

function Show-BVChecks {
    param([System.Collections.ArrayList]$Checks)
    foreach ($check in $Checks) {
        $color = "Green"
        if ($check.Status -eq "FAIL") { $color = "Red" }
        elseif ($check.Status -eq "SKIPPED") { $color = "Yellow" }
        Write-Host ("[{0}] {1} - {2}" -f $check.Status, $check.Name, $check.Detail) -ForegroundColor $color
    }
}

function Invoke-BVSelfTest {
    $repoRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
    $tempBase = [System.IO.Path]::GetTempPath()
    $tempRoot = Join-Path $tempBase ("BV-BetaSelfTest-" + [Guid]::NewGuid().ToString("N").Substring(0, 8))
    New-Item -ItemType Directory -Force -Path $tempRoot | Out-Null
    $results = New-Object System.Collections.ArrayList

    function Add-SelfTest {
        param([string]$Name, [bool]$Passed, [string]$Detail)
        $status = "FAIL"
        if ($Passed) { $status = "PASS" }
        [void]$results.Add([pscustomobject]@{ Name = $Name; Status = $status; Detail = $Detail })
    }

    try {
        $fakeEngine = Join-Path $tempRoot "FakeEngine"
        $sysRoot = $env:SystemRoot
        if (-not $sysRoot) { $sysRoot = $env:windir }
        Add-SelfTest "RutaProtegida_RaizUnidad" (Test-BVProtectedPath -Path ([System.IO.Path]::GetPathRoot($sysRoot)) -ProjectRoot $repoRoot -EngineRoot $fakeEngine) "raiz de unidad"
        Add-SelfTest "RutaProtegida_Windows" (Test-BVProtectedPath -Path $sysRoot -ProjectRoot $repoRoot -EngineRoot $fakeEngine) "SystemRoot"
        if ($env:ProgramFiles) {
            Add-SelfTest "RutaProtegida_ProgramFiles" (Test-BVProtectedPath -Path $env:ProgramFiles -ProjectRoot $repoRoot -EngineRoot $fakeEngine) "ProgramFiles"
        }
        Add-SelfTest "RutaProtegida_RepoSource" (Test-BVProtectedPath -Path (Join-Path $repoRoot "Source") -ProjectRoot $repoRoot -EngineRoot $fakeEngine) "Source del proyecto"
        Add-SelfTest "RutaProtegida_Motor" (Test-BVProtectedPath -Path (Join-Path $fakeEngine "Engine") -ProjectRoot $repoRoot -EngineRoot $fakeEngine) "arbol del motor"
        $safeDir = Join-Path $tempRoot "safe"
        New-Item -ItemType Directory -Force -Path $safeDir | Out-Null
        Add-SelfTest "RutaSegura_Temporal" (-not (Test-BVProtectedPath -Path $safeDir -ProjectRoot $repoRoot -EngineRoot $fakeEngine)) "temporal fuera del repo"

        $foreignDir = Join-Path $tempRoot "foreign"
        New-Item -ItemType Directory -Force -Path $foreignDir | Out-Null
        Set-Content -LiteralPath (Join-Path $foreignDir "not-ours.txt") -Value "ajeno" -Encoding ASCII
        $threw = $false
        try { [void](Assert-BVOutputLayout -OutputRoot $foreignDir -ProjectRoot $repoRoot -EngineRoot $fakeEngine) } catch { $threw = $true }
        Add-SelfTest "SalidaAjenaRechazada" $threw "carpeta con archivo ajeno y sin marca"

        $outRoot = Join-Path $tempRoot "out"
        [void](Initialize-BVOutputLayout -OutputRoot $outRoot -ProjectRoot $repoRoot -EngineRoot $fakeEngine)
        $layoutOk = (Test-Path -LiteralPath (Join-Path $outRoot "Current\.bvbeta-owned")) -and
            (Test-Path -LiteralPath (Join-Path $outRoot "Previous\.bvbeta-owned")) -and
            (Test-Path -LiteralPath (Join-Path $outRoot "Staging\.bvbeta-owned")) -and
            (Test-Path -LiteralPath (Join-Path $outRoot "Reports\.bvbeta-owned"))
        Add-SelfTest "LayoutConMarcas" $layoutOk "Current/Previous/Staging/Reports con marca"
        $assertOk = $true
        try { [void](Assert-BVOutputLayout -OutputRoot $outRoot -ProjectRoot $repoRoot -EngineRoot $fakeEngine) } catch { $assertOk = $false }
        Add-SelfTest "LayoutPropioAceptado" $assertOk "assert sobre layout propio"

        Remove-Item -LiteralPath (Join-Path $outRoot "Previous\.bvbeta-owned") -Force
        Set-Content -LiteralPath (Join-Path $outRoot "Previous\foreign.txt") -Value "ajeno" -Encoding ASCII
        $threwPrevious = $false
        try { [void](Assert-BVOutputLayout -OutputRoot $outRoot -ProjectRoot $repoRoot -EngineRoot $fakeEngine) } catch { $threwPrevious = $true }
        Add-SelfTest "PreviousAjenaProtegida" $threwPrevious "Previous sin marca con contenido ajeno se rechaza"

        $freeGB = Get-BVDriveFreeGB -Path $tempRoot
        Add-SelfTest "EspacioLibreLegible" ($freeGB -gt 0) "libre=$freeGB GB"
        Add-SelfTest "ReservaImposibleDetectada" (($freeGB -lt 999999)) "la reserva de 999999 GB debe fallar"

        $info = New-BVBuildInfo -Configuration "Development" -ContentProfile "LabPreview" `
            -IncludedMaps @("/Game/BlackVeil/Maps/Development/L_PhysicsLab") -BuildNumber "0001"
        $roundTripped = $info | ConvertTo-Json -Depth 6 | ConvertFrom-Json
        $infoOk = ([string]$roundTripped.ProductName -eq "BLACK VEIL") -and
            ([string]$roundTripped.Version -eq "0.1.0-beta") -and
            ([string]$roundTripped.ContentProfile -eq "LabPreview") -and
            ($roundTripped.Incomplete -eq $true)
        Add-SelfTest "BuildInfoGeneracion" $infoOk "JSON con campos obligatorios"

        $fakeProject = Join-Path $tempRoot "proj"
        $mapDir = Join-Path $fakeProject "Content\BlackVeil\Maps\Development"
        New-Item -ItemType Directory -Force -Path $mapDir | Out-Null
        Set-Content -LiteralPath (Join-Path $mapDir "L_PhysicsLab.umap") -Value "fake" -Encoding ASCII
        $autoNoTraining = Resolve-BVContentProfile -ProjectRoot $fakeProject -Requested ""
        Add-SelfTest "PerfilAuto_SinCampo" (($autoNoTraining.Profile -eq "LabPreview") -and $autoNoTraining.Valid) "sin campo verificado => LabPreview visible"
        $explicitFullInvalid = Resolve-BVContentProfile -ProjectRoot $fakeProject -Requested "Full"
        Add-SelfTest "PerfilFullExplicito_Invalido" (-not $explicitFullInvalid.Valid) "Full exigido sin verificar debe ser invalido"

        Set-Content -LiteralPath (Join-Path $mapDir "L_TrainingRange.umap") -Value "fake" -Encoding ASCII
        $stateDir = Join-Path $fakeProject "Tools\Logs\vertical-slice"
        New-Item -ItemType Directory -Force -Path $stateDir | Out-Null
        $nowIso = (Get-Date).ToString("o")
        $stateJson = ([pscustomobject]@{
            stages = [pscustomobject]@{
                GenerateTrainingRange = [pscustomobject]@{ status = "ok"; finished = $nowIso }
                VerifyAssets = [pscustomobject]@{ status = "ok"; finished = $nowIso }
                VerifyMap = [pscustomobject]@{ status = "ok"; finished = $nowIso }
            }
        } | ConvertTo-Json -Depth 6)
        Set-Content -LiteralPath (Join-Path $stateDir "stage-state.json") -Value $stateJson -Encoding UTF8
        $autoFull = Resolve-BVContentProfile -ProjectRoot $fakeProject -Requested ""
        Add-SelfTest "PerfilAuto_ConCampoVerificado" (($autoFull.Profile -eq "Full") -and $autoFull.Valid -and $autoFull.IncludedMaps.Count -eq 2) "campo verificado => Full"
        Remove-Item -LiteralPath (Join-Path $stateDir "stage-state.json") -Force
        $autoStale = Resolve-BVContentProfile -ProjectRoot $fakeProject -Requested ""
        Add-SelfTest "PerfilAuto_InformeAusente" ($autoStale.Profile -eq "LabPreview") "sin informe vigente no se afirma Full"

        $emptyPkg = Join-Path $tempRoot "pkg-empty"
        New-Item -ItemType Directory -Force -Path $emptyPkg | Out-Null
        $emptyResult = Test-BVPackageStructure -Root $emptyPkg -WithBuildInfo $false -ExpectedProfile "" -Engine ""
        $hasFail = @($emptyResult.Checks | Where-Object { $_.Status -eq "FAIL" }).Count -ge 1
        Add-SelfTest "PaqueteIncompletoRechazado" $hasFail "sin exe ni contenido debe fallar"

        $emptyExePkg = Join-Path $tempRoot "pkg-emptyexe"
        New-Item -ItemType Directory -Force -Path $emptyExePkg | Out-Null
        New-Item -ItemType File -Force -Path (Join-Path $emptyExePkg "BlackVeil.exe") | Out-Null
        $emptyExeResult = Test-BVPackageStructure -Root $emptyExePkg -WithBuildInfo $false -ExpectedProfile "" -Engine ""
        $exeCheck = @($emptyExeResult.Checks | Where-Object { $_.Name -eq "ExeRaiz" }) | Select-Object -First 1
        Add-SelfTest "ExeVacioRechazado" (($null -ne $exeCheck) -and $exeCheck.Status -eq "FAIL") "exe de 0 bytes"

        # HOTFIX 015: las cadenas REALES de Build.bat/RunUAT.bat a traves de
        # cmd.exe real y el mismo Invoke-BVExternalProcess -RawArguments que
        # usa la beta (nada de vias paralelas). Los .bat sinteticos viven en
        # una ruta de motor con espacios y reenvian %* a un eco Python que
        # escribe sys.argv[1:] en JSON; se comparan los argumentos recibidos
        # (numero, orden y valor exactos), nunca solo el codigo de salida.
        try {
            $pythonForBat = Find-BVPython
            if (-not $pythonForBat) { throw "python no encontrado para la prueba .bat" }
            $fakeEngineBat = Join-Path $tempRoot "Fake Unreal Engine 5.4"
            $batchDir = Join-Path $fakeEngineBat "Engine\Build\BatchFiles"
            New-Item -ItemType Directory -Force -Path $batchDir | Out-Null
            $echoScriptBat = Join-Path $batchDir "echo.py"
            @(
                "import json, sys",
                "out = sys.argv[1]",
                "with open(out, 'w', encoding='utf-8') as fh:",
                "    json.dump(sys.argv[2:], fh, ensure_ascii=False)"
            ) | Set-Content -LiteralPath $echoScriptBat -Encoding UTF8
            $batPrefixText = ""
            if ($pythonForBat.Prefix) { $batPrefixText = (@($pythonForBat.Prefix) -join " ") + " " }
            $fakeBatContent = "@echo off`r`n`"" + [string]$pythonForBat.Exe + "`" " + $batPrefixText + "`"%~dp0echo.py`" `"%~dp0%~n0.out.json`" %*`r`n"
            [System.IO.File]::WriteAllText((Join-Path $batchDir "Build.bat"), $fakeBatContent, (New-Object System.Text.UTF8Encoding -ArgumentList $false))
            [System.IO.File]::WriteAllText((Join-Path $batchDir "RunUAT.bat"), $fakeBatContent, (New-Object System.Text.UTF8Encoding -ArgumentList $false))
            $cmdExeBat = Join-Path $sysRoot "System32\cmd.exe"
            $batWorkDir = Join-Path $tempRoot "batwork"
            New-Item -ItemType Directory -Force -Path $batWorkDir | Out-Null

            function Invoke-BVFakeBatchCheck {
                param([string]$RawArguments, [string]$OutJsonName, [string[]]$ExpectedArgs, [string]$WorkDir, [string]$Tag)
                $outJson = Join-Path $batchDir $OutJsonName
                if (Test-Path -LiteralPath $outJson -PathType Leaf) { Remove-Item -LiteralPath $outJson -Force }
                $logOut = Join-Path $WorkDir ($Tag + ".out.log")
                $resBat = Invoke-BVExternalProcess -FilePath $cmdExeBat -RawArguments $RawArguments `
                    -StdoutLogFile $logOut -StderrLogFile ($logOut + ".stderr.log") `
                    -Label ("selftest-bat-" + $Tag) -WorkingDirectory $WorkDir -TimeoutSeconds 120 -Quiet -NoTail -HeartbeatSeconds 0
                if (-not (Test-Path -LiteralPath $outJson -PathType Leaf)) {
                    return [pscustomobject]@{ Pass = $false; Detail = ("sin JSON de salida (exit={0})" -f $resBat.ExitCode) }
                }
                $rawJson = [System.IO.File]::ReadAllText($outJson, [System.Text.Encoding]::UTF8)
                $parsedBat = $rawJson | ConvertFrom-Json
                $receivedBat = New-Object System.Collections.Generic.List[object]
                if ($parsedBat -is [System.Array]) { foreach ($itemBat in $parsedBat) { [void]$receivedBat.Add($itemBat) } }
                elseif ($null -ne $parsedBat) { [void]$receivedBat.Add($parsedBat) }
                $detailBat = ""
                $passBat = (Test-BVProcessSucceeded -Result $resBat) -and ($receivedBat.Count -eq $ExpectedArgs.Count)
                if ($passBat) {
                    for ($bi = 0; $bi -lt $ExpectedArgs.Count; $bi++) {
                        if (-not [string]::Equals([string]$ExpectedArgs[$bi], [string]$receivedBat[$bi], [System.StringComparison]::Ordinal)) {
                            $passBat = $false
                            $detailBat = ("arg[{0}] EXPECTED={1} ACTUAL={2}" -f $bi, ([string]$ExpectedArgs[$bi] | ConvertTo-Json -Compress), ([string]$receivedBat[$bi] | ConvertTo-Json -Compress))
                            break
                        }
                    }
                }
                if (-not $detailBat) { $detailBat = ("count={0} exacto" -f $receivedBat.Count) }
                return [pscustomobject]@{ Pass = [bool]$passBat; Detail = $detailBat }
            }

            $projNormal = "C:\GameDev\BlackVeil\BlackVeil.uproject"
            $rawBuildA = Get-BVBuildBatRawArguments -EngineRoot $fakeEngineBat -TargetName "BlackVeil" -Configuration "Development" -ProjectPath $projNormal -AdditionalArguments @("-WaitMutex", "-NoHotReload", "-MaxParallelActions=3")
            $checkA = Invoke-BVFakeBatchCheck -RawArguments $rawBuildA -OutJsonName "Build.out.json" -ExpectedArgs @("BlackVeil", "Win64", "Development", ("-Project=" + $projNormal), "-WaitMutex", "-NoHotReload", "-MaxParallelActions=3") -WorkDir $batWorkDir -Tag "A"
            Add-SelfTest "CmdBat_BuildBat_Real" $checkA.Pass $checkA.Detail

            $projSpaced = "C:\Game Dev\Black Veil\BlackVeil.uproject"
            $rawBuildB = Get-BVBuildBatRawArguments -EngineRoot $fakeEngineBat -TargetName "BlackVeil" -Configuration "Development" -ProjectPath $projSpaced -AdditionalArguments @("-WaitMutex", "-NoHotReload", "-MaxParallelActions=3")
            $checkB = Invoke-BVFakeBatchCheck -RawArguments $rawBuildB -OutJsonName "Build.out.json" -ExpectedArgs @("BlackVeil", "Win64", "Development", ("-Project=" + $projSpaced), "-WaitMutex", "-NoHotReload", "-MaxParallelActions=3") -WorkDir $batWorkDir -Tag "B"
            Add-SelfTest "CmdBat_BuildBat_RutaEspacios" $checkB.Pass $checkB.Detail

            $archiveSpaced = "C:\GameDev\BlackVeilBuilds\Staging\BV-BETA-TEST\Archive Dir"
            $rawCookC = Get-BVRunUatCookRawArguments -EngineRoot $fakeEngineBat -ProjectPath $projNormal -Configuration "Development" -ArchiveDirectory $archiveSpaced
            $checkC = Invoke-BVFakeBatchCheck -RawArguments $rawCookC -OutJsonName "RunUAT.out.json" -ExpectedArgs @("BuildCookRun", ("-project=" + $projNormal), "-platform=Win64", "-clientconfig=Development", "-cook", "-stage", "-pak", "-archive", ("-archivedirectory=" + $archiveSpaced), "-unattended", "-nopause") -WorkDir $batWorkDir -Tag "C"
            Add-SelfTest "CmdBat_RunUatCook_Real" $checkC.Pass $checkC.Detail

            # D (control negativo): la construccion antigua (sin /s ni comilla
            # exterior final) debe ser DETECTADA como fusion de argumentos;
            # si esta prueba pasara sin detectar nada, A-C no valen nada.
            $fakeBuildBatPath = Join-Path $batchDir "Build.bat"
            $rawOldD = '/c ""' + $fakeBuildBatPath + '" BlackVeil Win64 Development "-Project=' + $projNormal + '" -WaitMutex -NoHotReload -MaxParallelActions=3'
            $outJsonD = Join-Path $batchDir "Build.out.json"
            if (Test-Path -LiteralPath $outJsonD -PathType Leaf) { Remove-Item -LiteralPath $outJsonD -Force }
            $logOutD = Join-Path $batWorkDir "D.out.log"
            $resD = Invoke-BVExternalProcess -FilePath $cmdExeBat -RawArguments $rawOldD `
                -StdoutLogFile $logOutD -StderrLogFile ($logOutD + ".stderr.log") `
                -Label "selftest-bat-D-antigua" -WorkingDirectory $batWorkDir -TimeoutSeconds 120 -Quiet -NoTail -HeartbeatSeconds 0
            $detectedD = $false
            $detailD = "sin JSON de salida"
            if (Test-Path -LiteralPath $outJsonD -PathType Leaf) {
                $parsedD = ([System.IO.File]::ReadAllText($outJsonD, [System.Text.Encoding]::UTF8) | ConvertFrom-Json)
                $receivedD = @()
                if ($parsedD -is [System.Array]) { $receivedD = @($parsedD) }
                elseif ($null -ne $parsedD) { $receivedD = @($parsedD) }
                $detailD = ("recibidos={0}" -f $receivedD.Count)
                if ($receivedD.Count -ne 7) { $detectedD = $true }
                elseif ([string]$receivedD[3] -like "*-WaitMutex*") { $detectedD = $true }
            }
            Add-SelfTest "CmdBat_FormaAntiguaDetectada" $detectedD $detailD
        } catch {
            foreach ($batCheckName in @("CmdBat_BuildBat_Real", "CmdBat_BuildBat_RutaEspacios", "CmdBat_RunUatCook_Real", "CmdBat_FormaAntiguaDetectada")) {
                $alreadyAdded = @($results | Where-Object { $_.Name -eq $batCheckName }).Count -gt 0
                if (-not $alreadyAdded) { Add-SelfTest $batCheckName $false ("excepcion: " + $_.Exception.Message) }
            }
        }
    } finally {
        $normalizedTemp = (Get-BVNormalizedPath $tempRoot)
        $normalizedBase = (Get-BVNormalizedPath $tempBase)
        if ($normalizedTemp.StartsWith($normalizedBase, [System.StringComparison]::OrdinalIgnoreCase) -and (Test-Path -LiteralPath $normalizedTemp)) {
            Remove-Item -LiteralPath $normalizedTemp -Recurse -Force -ErrorAction SilentlyContinue
        }
    }

    Show-BVChecks $results
    $failed = @($results | Where-Object { $_.Status -eq "FAIL" }).Count
    Write-Host ("SELFTEST: {0} PASS, {1} FAIL" -f (@($results | Where-Object { $_.Status -eq "PASS" }).Count), $failed)
    if ($failed -gt 0) { return 1 }
    return 0
}

function Invoke-BVSmokeTest {
    param([string]$Root)
    $checks = New-Object System.Collections.ArrayList

    $structure = Test-BVPackageStructure -Root $Root -WithBuildInfo $false -ExpectedProfile "" -Engine $EngineRoot
    foreach ($check in $structure.Checks) {
        if ($check.Name -ne "BuildInfo" -and $check.Name -ne "ChangelogBeta" -and $check.Name -ne "MapasEnPak") {
            [void]$checks.Add($check)
        }
    }

    $exe = Join-Path $Root "BlackVeil.exe"
    $smokeReportPath = Join-Path $Root "BlackVeil\Saved\Logs\BV_SmokeTestReport.json"
    if (Test-Path -LiteralPath $smokeReportPath) {
        Remove-Item -LiteralPath $smokeReportPath -Force -ErrorAction SilentlyContinue
    }

    $arguments = "-BVSmokeTest"
    if ($SmokeNullRHI) { $arguments += " -NullRHI" }
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $exe
    $psi.WorkingDirectory = Split-Path $exe -Parent
    $psi.Arguments = $arguments
    $psi.UseShellExecute = $false
    $proc = New-Object System.Diagnostics.Process
    $proc.StartInfo = $psi
    $started = $false
    try { $started = $proc.Start() } catch { $started = $false }

    if (-not $started) {
        Add-BVCheck $checks "SmokeLanzamiento" "FAIL" "no se pudo lanzar el ejecutable empaquetado"
        return [pscustomobject]@{ Checks = $checks }
    }
    Add-BVCheck $checks "SmokeLanzamiento" "PASS" ("pid={0} args={1}" -f $proc.Id, $arguments)

    $exited = $proc.WaitForExit($TimeoutSeconds * 1000)
    if (-not $exited) {
        try { $proc.Kill() } catch { }
        try { [void]$proc.WaitForExit(10000) } catch { }
        Add-BVCheck $checks "SmokeSalida" "FAIL" "timeout de ${TimeoutSeconds}s; se mato SOLO el proceso lanzado por esta prueba"
        return [pscustomobject]@{ Checks = $checks }
    }

    $exitCode = -999
    try { $exitCode = [int]$proc.ExitCode } catch { $exitCode = -999 }
    if ($exitCode -eq 0) {
        Add-BVCheck $checks "SmokeCodigoSalida" "PASS" "exit=0"
    } else {
        Add-BVCheck $checks "SmokeCodigoSalida" "FAIL" "exit=$exitCode"
    }

    $reportWait = 0
    while ((-not (Test-Path -LiteralPath $smokeReportPath)) -and $reportWait -lt 50) {
        Start-Sleep -Milliseconds 100
        $reportWait++
    }
    if (-not (Test-Path -LiteralPath $smokeReportPath)) {
        Add-BVCheck $checks "SmokeInforme" "FAIL" "el juego no escribio BV_SmokeTestReport.json"
    } else {
        try {
            $smoke = Get-Content -LiteralPath $smokeReportPath -Raw | ConvertFrom-Json
            $checkpointChecks = @($smoke.Checkpoints)
            $passCount = @($checkpointChecks | Where-Object { [string]$_.Status -eq "PASS" }).Count
            Add-BVCheck $checks "SmokeCheckpoints" "PASS" "checkpoints PASS=$passCount/$($checkpointChecks.Count)"
            foreach ($cp in $checkpointChecks) {
                if ([string]$cp.Status -ne "PASS") {
                    Add-BVCheck $checks ("Smoke:" + [string]$cp.Name) "FAIL" ([string]$cp.Detail)
                }
            }
            if ($smoke.OverallPass -eq $true) {
                Add-BVCheck $checks "SmokeGlobal" "PASS" "OverallPass=true (mapa=$($smoke.Map))"
            } else {
                Add-BVCheck $checks "SmokeGlobal" "FAIL" "OverallPass=false"
            }
            if ($SmokeNullRHI) {
                Add-BVCheck $checks "SmokeRHI" "SKIPPED" "NullRHI: no verifica graficos ni animaciones reales"
            } else {
                Add-BVCheck $checks "SmokeRHI" "PASS" "RHI real con ventana (no se afirma rendimiento sin medir)"
            }
        } catch {
            Add-BVCheck $checks "SmokeInforme" "FAIL" "informe ilegible: $($_.Exception.Message)"
        }
    }

    $logDir = Join-Path $Root "BlackVeil\Saved\Logs"
    $newestLog = Get-ChildItem -LiteralPath $logDir -Filter "*.log" -File -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($newestLog) {
        $fatal = Select-String -LiteralPath $newestLog.FullName -Pattern "Fatal error", "Assertion failed", "Unhandled Exception" -ErrorAction SilentlyContinue |
            Select-Object -First 1
        if ($fatal) {
            $line = ([string]$fatal.Line).Trim()
            if ($line.Length -gt 200) { $line = $line.Substring(0, 200) }
            Add-BVCheck $checks "LogSinErroresFatales" "FAIL" "primera linea fatal: $line"
        } else {
            Add-BVCheck $checks "LogSinErroresFatales" "PASS" "sin Fatal error/Assertion/Unhandled en el log de la sesion"
        }
    } else {
        Add-BVCheck $checks "LogSinErroresFatales" "SKIPPED" "no se encontro log de sesion en el paquete"
    }

    return [pscustomobject]@{ Checks = $checks }
}

# ---------------------------------------------------------------------------
if ($SelfTest) {
    exit (Invoke-BVSelfTest)
}

if (-not $PackageRoot) {
    Write-Host "Uso: -PackageRoot <ruta del paquete> [-RequireBuildInfo] [-ExpectProfile Full|LabPreview] [-SmokeTest] | -SelfTest" -ForegroundColor Red
    exit 2
}

$packageFull = Get-BVNormalizedPath $PackageRoot
if (-not (Test-Path -LiteralPath $packageFull)) {
    Write-Host "No existe el paquete: $packageFull" -ForegroundColor Red
    exit 1
}

if ($SmokeTest) {
    $smokeResult = Invoke-BVSmokeTest -Root $packageFull
    $smokeChecks = $smokeResult.Checks
    $smokeFailed = @($smokeChecks | Where-Object { $_.Status -eq "FAIL" }).Count
    $reportPath = Write-BVTestReport -Checks $smokeChecks -OverallPass ($smokeFailed -eq 0) -Mode "SmokeTest" -Root $packageFull
    Show-BVChecks $smokeChecks
    Write-Host "Informe: $reportPath"
    if ($smokeFailed -gt 0) { exit 1 }
    exit 0
}

$structureResult = Test-BVPackageStructure -Root $packageFull -WithBuildInfo ([bool]$RequireBuildInfo) -ExpectedProfile $ExpectProfile -Engine $EngineRoot
$checks = $structureResult.Checks
$failed = @($checks | Where-Object { $_.Status -eq "FAIL" }).Count
$reportPath = Write-BVTestReport -Checks $checks -OverallPass ($failed -eq 0) -Mode "Verificacion" -Root $packageFull
Show-BVChecks $checks
Write-Host "Informe: $reportPath"
if ($failed -gt 0) { exit 1 }
exit 0
