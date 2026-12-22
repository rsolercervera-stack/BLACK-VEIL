#Requires -Version 5.1
<#
.SYNOPSIS
  BLACK VEIL - construccion de la primera beta ejecutable para Windows
  (Session 004). Un solo comando compila el objetivo de juego, cocina,
  empaqueta, verifica y promueve la build a Current, conservando la
  version anterior.

.DESCRIPTION
  Reutiliza el ejecutor comun (BVVerticalSlice.Common.psm1) y los scripts
  existentes de validacion/diagnostico. Nunca lanza el editor grafico:
  compila con Build.bat y empaqueta con RunUAT BuildCookRun
  (-cook -stage -pak -archive) en una carpeta Staging independiente.
  Solo una build verificada (estructura + BUILD_INFO + smoke opcional)
  se promueve a Current; la beta anterior queda en Previous.

  Codigos de salida: 0 = PASS, 1 = FAIL, 2 = uso/configuracion,
  3 = PASS_WITH_WARNINGS (build valida, algun paso posterior fallo).
  Los codigos nativos de compilacion/UAT se propagan cuando estan
  disponibles.

.EXAMPLE
  powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\BuildBlackVeilBeta.ps1 -Launch

.EXAMPLE
  powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\BuildBlackVeilBeta.ps1 -Profile LabPreview -SmokeTest -CreateDesktopShortcut

.EXAMPLE
  powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\BuildBlackVeilBeta.ps1 -Profile Full -PrepareContent -Launch -CreateDesktopShortcut
#>
param(
    [ValidateSet("Development", "Shipping")]
    [string]$Configuration = "Development",
    [ValidateSet("", "Full", "LabPreview")]
    [string]$Profile = "",
    [string]$ProjectRoot = "",
    [string]$EngineRoot = "",
    [string]$OutputRoot = "",
    [string]$AssetCacheDir = "",
    [int]$MinFreeSpaceGB = 40,
    [switch]$PrepareContent,
    [switch]$Resume,
    [switch]$VerifyOnly,
    [switch]$BuildOnly,
    [switch]$PackageOnly,
    [switch]$SelfTest,
    [switch]$SmokeTest,
    [switch]$SmokeNullRHI,
    [switch]$Launch,
    [switch]$CreateDesktopShortcut,
    [switch]$KeepPrevious = $true,
    [switch]$NoKeepPrevious,
    [switch]$CreateZip,
    [switch]$DryRun,
    [switch]$DiagnoseOnly
)
$ErrorActionPreference = "Stop"

Import-Module (Join-Path $PSScriptRoot "BVVerticalSlice.Common.psm1") -Force

$script:ProductVersion = "0.1.0-beta"
$script:PhaseNumber = 0
$script:PhaseStartUtc = $null
$script:PhaseResults = New-Object System.Collections.ArrayList
$script:RunId = ""
$script:ReportsDir = ""
$script:StagingRunDir = ""
$script:ArchiveDir = ""
$script:PackageRootFound = ""
$script:ProfileInfo = $null
$script:GitInfo = $null
$script:BuildNumber = "DEV"
$script:EngineVersionText = "unknown"
$script:SpaceFreeBeforeGB = -1
$script:BuildSizeGB = 0
$script:CookedSizeGB = 0
$script:StagingSizeGB = 0
$script:PreviousSizeGB = 0
$script:ZipSizeGB = 0
$script:BuildExitText = "SKIPPED"
$script:CookExitText = "SKIPPED"
$script:PackageExitText = "SKIPPED"
$script:VerificationText = "SKIPPED"
$script:SmokeText = "SKIPPED"
$script:WarningCount = 0
$script:CurrentPhaseLogs = @()
$script:ResumePhases = @{}
$script:AssetCacheResolved = ""
$script:OutputRootFull = ""
$script:ProjectRootFull = ""
$script:EngineRootFull = ""
$script:StatePhases = @{}

function Start-BVPhase {
    param([int]$Number, [string]$Title)
    $script:PhaseNumber = $Number
    $script:PhaseStartUtc = Get-Date
    Write-Host ""
    Write-Host ("[{0:D2}/14] {1} ... RUNNING" -f $Number, $Title) -ForegroundColor Cyan
}

function Complete-BVPhase {
    param([string]$Status, [string]$Detail = "")
    $seconds = 0
    if ($script:PhaseStartUtc) {
        $seconds = [int]((Get-Date) - $script:PhaseStartUtc).TotalSeconds
    }
    [void]$script:PhaseResults.Add([pscustomobject]@{
        Phase = $script:PhaseNumber; Status = $Status; Detail = $Detail; Seconds = $seconds
    })
    $color = "Green"
    if ($Status -eq "FAILED") { $color = "Red" }
    elseif ($Status -eq "SKIPPED") { $color = "Yellow" }
    $line = "[{0:D2}/14] {1}" -f $script:PhaseNumber, $Status
    if ($Detail) { $line += " - $Detail" }
    Write-Host $line -ForegroundColor $color
}

function Save-BetaState {
    param([string]$FailedPhase = "")
    if (-not $script:ReportsDir -or -not $script:RunId) { return }
    try {
        $state = [pscustomobject][ordered]@{
            RunId = $script:RunId
            Configuration = $Configuration
            Profile = if ($script:ProfileInfo) { [string]$script:ProfileInfo.Profile } else { $Profile }
            Phases = $script:StatePhases
            FailedPhase = $FailedPhase
            UpdatedUtc = (Get-Date).ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ")
        }
        $statePath = Join-Path $script:ReportsDir "$($script:RunId).state.json"
        $state | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $statePath -Encoding UTF8
        Set-Content -LiteralPath (Join-Path $script:ReportsDir "LastBetaRun.txt") -Value $script:RunId -Encoding ASCII
    } catch {
        Write-Host "[BV] No se pudo guardar el estado de la corrida: $($_.Exception.Message)" -ForegroundColor Yellow
    }
}

function Write-BetaDiagnostic {
    param(
        [string]$PhaseKey,
        [string]$PhaseLabel,
        [string[]]$LogFiles,
        [string]$NativeCodeText = "UNAVAILABLE"
    )
    $categories = @(
        @{ Id = "PROYECTO_NO_ENCONTRADO"; Pattern = "Unable to find project|Project file not found|Missing project argument|Failed to load project|Couldn't find target|Unable to find target"; Recovery = "UnrealBuildTool no encuentra el proyecto o el target: verifica que -Project apunte a BlackVeil.uproject existente y que el target exista (BlackVeil/BlackVeilEditor). Reintenta con -Resume." },
        @{ Id = "COMPILACION_UBT"; Pattern = "BuildException:|UnrealBuildTool failed|Unable to instantiate module|Missing precompiled manifest|non-redistributable|Unable to find plugin|Unable to find module|Expecting to find a type|RulesError|CompilationResultException|No valid SDK|No compiler was found"; Recovery = "Fallo de UnrealBuildTool (reglas o modulos): lee la primera linea BuildException del log indicado; si nombra un modulo, revisa dependencias en los Build.cs/targets correspondientes." },
        @{ Id = "ARGUMENTO_INVALIDO"; Pattern = "Invalid argument|Unknown argument|Missing executable"; Recovery = "Argumento invalido o ejecutable ausente en la linea de comandos: revisa comillas y rutas con espacios (generador compartido de cmd.exe, HOTFIX 015)." },
        @{ Id = "UAT_SALIDA_DISTINTA_DE_CERO"; Pattern = "AutomationTool exiting with ExitCode=(?!0(\D|$))|UnrealBuildTool exited with ExitCode=(?!0(\D|$))"; Recovery = "RunUAT/UnrealBuildTool termino con codigo distinto de cero: busca el primer error real en el log de esta corrida; el codigo final por si solo no dice la causa." },
        @{ Id = "ESPACIO_INSUFICIENTE"; Pattern = "not enough space|insufficient space|There is not enough|No space left|ERROR.*space.*disk"; Recovery = "Libera espacio en el volumen de salida/proyecto o elige otro -OutputRoot con al menos MinFreeSpaceGB libres y reintenta." },
        @{ Id = "COMPILACION"; Pattern = "error C\d+|error CS\d+|fatal error|error LNK|LINK :|UnrealBuildTool.*(error|Error)"; Recovery = "Corrige el primer error de compilacion indicado y vuelve a ejecutar el mismo comando (la compilacion incremental reutiliza lo ya hecho)." },
        @{ Id = "COCINA_O_ASSET_AUSENTE"; Pattern = "Failed to cook|Cooker.*(Error|error)|missing package|Couldn.t find file|Failed to load.*\/Game\/|does not exist.*\.umap"; Recovery = "Falta un asset en el proyecto: genera/prepara el contenido (Tools\Automation\RunBlackVeil.ps1 -PrepareContent) y reintenta con -Resume." },
        @{ Id = "EMPAQUETADO"; Pattern = "BUILD FAILED|AutomationTool.*(failed|Failed)|stage.*(Error|error)|pak.*(Error|error)|Error: .*archive"; Recovery = "Revisa el primer error de RunUAT en el log indicado; si es de joins/rutas, confirma que OutputRoot no es un junction y reintenta con -Resume." },
        @{ Id = "ACCESO_O_BLOQUEO"; Pattern = "Access.*denied|UnauthorizedAccess|being used by another process|file.*locked|sharing violation"; Recovery = "Cierra el editor si esta abierto y cualquier ventana/antivirus sobre la carpeta de salida, y reintenta con -Resume." },
        @{ Id = "CRASH"; Pattern = "Fatal error|Assertion failed|Unhandled Exception"; Recovery = "Hay un fallo grave en el log adjunto; ejecuta -DiagnoseOnly tras cerrar el editor y adjunta BV_LastBetaDiagnostic.json si persiste." },
        @{ Id = "VERIFICACION"; Pattern = "\[FAIL\]"; Recovery = "La verificacion del paquete encontro un problema (ver informe TestBlackVeilBeta). No se promociono nada; corrige la causa y reintenta con -Resume." },
        @{ Id = "SMOKE_TEST"; Pattern = "Smoke.*FAIL|FAIL.*Smoke|BV SMOKE TEST finished: overall=FAIL"; Recovery = "El ejecutable empaquetado no supero el smoke test; revisa los checkpoints en BlackVeil\Saved\Logs\BV_SmokeTestReport.json del staging." }
    )

    $foundId = "SIN_PATRON_CLARO"
    $foundRecovery = "Revisa los logs completos de esta corrida en Reports y ejecuta -DiagnoseOnly para un analisis detallado."
    $firstLine = ""
    $firstLogName = ""

    # HOTFIX 015: firma exacta del defecto de delimitacion cmd.exe /c: un
    # valor -Project "...uproject -WaitMutex ..." (flags pegados dentro del
    # propio nombre entrecomillado). Se busca solo en logs de ESTA corrida.
    $malformedProjectPath = ""
    $malformedCandidate = ""
    foreach ($scanLogFile in $LogFiles) {
        if (-not $scanLogFile -or -not (Test-Path -LiteralPath $scanLogFile -PathType Leaf)) { continue }
        $scanText = ""
        try { $scanText = [System.IO.File]::ReadAllText($scanLogFile, [System.Text.Encoding]::UTF8) } catch { $scanText = "" }
        if (-not $scanText) { continue }
        $projectMatch = [regex]::Match($scanText, "Unable to find project\s+'([^']+)'")
        if ($projectMatch.Success) {
            $candidateProject = $projectMatch.Groups[1].Value
            if ($candidateProject -match '\.uproject\s+-\w') {
                $malformedCandidate = $candidateProject
                $malformedProjectPath = $candidateProject.Substring(0, $candidateProject.IndexOf(".uproject") + 9)
                $firstLogName = Split-Path $scanLogFile -Leaf
                break
            }
        }
    }
    if ($malformedProjectPath) {
        $foundId = "PROJECT_ARGUMENT_MALFORMED"
        $foundRecovery = "El argumento -Project llego con flags posteriores pegados (delimitacion incorrecta de cmd.exe /c). El generador compartido Get-BVCmdBatchRawArguments ya emite /d /s /c con comillas exteriores cerradas (HOTFIX 015): actualiza el repo y reintenta con -Resume."
        $firstLine = "Unable to find project '" + $malformedCandidate + "'"
        if ($firstLine.Length -gt 300) { $firstLine = $firstLine.Substring(0, 300) }
    }

    if (-not $malformedProjectPath) {
    foreach ($logFile in $LogFiles) {
        if (-not $logFile -or -not (Test-Path -LiteralPath $logFile -PathType Leaf)) { continue }
        $lines = @(Get-Content -LiteralPath $logFile -ErrorAction SilentlyContinue)
        $hit = $false
        for ($i = 0; $i -lt $lines.Count; $i++) {
            $line = [string]$lines[$i]
            foreach ($category in $categories) {
                if ($line -match $category.Pattern) {
                    $foundId = $category.Id
                    $foundRecovery = $category.Recovery
                    $firstLine = $line.Trim()
                    if ($firstLine.Length -gt 300) { $firstLine = $firstLine.Substring(0, 300) }
                    $firstLogName = Split-Path $logFile -Leaf
                    $hit = $true
                    break
                }
            }
            if ($hit) { break }
        }
        if ($hit) { break }
    }
    }

    $diagnostic = [pscustomobject][ordered]@{
        RunId = $script:RunId
        Phase = $PhaseLabel
        PhaseKey = $PhaseKey
        Category = $foundId
        NativeExitCode = $NativeCodeText
        FirstError = $firstLine
        LogFile = $firstLogName
        Recovery = $foundRecovery
        GeneratedUtc = (Get-Date).ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ")
    }
    if ($malformedProjectPath) {
        $diagnostic | Add-Member -NotePropertyName Stage -NotePropertyValue $PhaseLabel
        $diagnostic | Add-Member -NotePropertyName Cause -NotePropertyValue "Project argument contains subsequent command flags"
        $diagnostic | Add-Member -NotePropertyName ProjectPath -NotePropertyValue $malformedProjectPath
    }

    $toolsLogs = Join-Path $script:ProjectRootFull "Tools\Logs"
    try { New-Item -ItemType Directory -Force -Path $toolsLogs | Out-Null } catch { }
    $jsonText = $diagnostic | ConvertTo-Json -Depth 5
    try { Set-Content -LiteralPath (Join-Path $toolsLogs "BV_LastBetaDiagnostic.json") -Value $jsonText -Encoding UTF8 } catch { }
    $txtLines = @(
        "BLACK VEIL - Diagnostico de empaquetado beta",
        "RunId: $($diagnostic.RunId)",
        "Fase: $($diagnostic.Phase)",
        "Categoria: $($diagnostic.Category)",
        "Codigo nativo: $($diagnostic.NativeExitCode)",
        "Primer error: $($diagnostic.FirstError)",
        "Log: $($diagnostic.LogFile)",
        "Recuperacion: $($diagnostic.Recovery)"
    )
    if ($malformedProjectPath) {
        $txtLines += "Etapa: $($diagnostic.Stage)"
        $txtLines += "Causa: $($diagnostic.Cause)"
        $txtLines += "Ruta del proyecto: $($diagnostic.ProjectPath)"
    }
    try { Set-Content -LiteralPath (Join-Path $toolsLogs "BV_LastBetaDiagnostic.txt") -Value ($txtLines -join "`r`n") -Encoding UTF8 } catch { }
    if ($script:ReportsDir) {
        try { Set-Content -LiteralPath (Join-Path $script:ReportsDir "$($script:RunId)-diagnostic.json") -Value $jsonText -Encoding UTF8 } catch { }
    }
    Write-Host ""
    Write-Host "DIAGNOSTICO: categoria=$foundId fase=$PhaseLabel" -ForegroundColor Yellow
    if ($malformedProjectPath) { Write-Host "  PROJECT_PATH=$malformedProjectPath" -ForegroundColor Yellow }
    if ($firstLine) { Write-Host "  Primer error: $firstLine" -ForegroundColor Yellow }
    Write-Host "  Recuperacion: $foundRecovery" -ForegroundColor Yellow
    return $diagnostic
}

function Invoke-LegacyDiagnose {
    param([string]$PhaseKey, [string]$NativeCodeText)
    try {
        $diagnoseScript = Join-Path $PSScriptRoot "DiagnoseBlackVeil.ps1"
        if (-not (Test-Path -LiteralPath $diagnoseScript -PathType Leaf)) { return }
        $psExe = (Get-Command powershell -ErrorAction SilentlyContinue).Source
        if (-not $psExe) { $psExe = Join-Path $PSHOME "powershell.exe" }
        $diagLog = Join-Path $script:ReportsDir "$($script:RunId)-diagnose-legacy.log"
        $diagArgs = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $diagnoseScript,
            "-ProjectRoot", $script:ProjectRootFull, "-RunId", $script:RunId, "-FailedStage", $PhaseKey,
            "-NativeExitCode", $NativeCodeText)
        if ($script:CurrentPhaseLogs -and @($script:CurrentPhaseLogs).Count -ge 1) {
            $diagArgs += @("-StageLog", [string](@($script:CurrentPhaseLogs)[0]))
        }
        $res = Invoke-BVExternalProcess -FilePath $psExe -Arguments $diagArgs `
            -StdoutLogFile $diagLog -StderrLogFile ($diagLog + ".stderr.log") `
            -Label "DiagnoseBlackVeil (legado)" -WorkingDirectory $script:ProjectRootFull -TimeoutSeconds 600
        if (-not (Test-BVProcessSucceeded -Result $res)) {
            Write-Host "[BV] El diagnostico legado termino con problemas (ver $diagLog); se conserva el diagnostico beta." -ForegroundColor Yellow
        }
    } catch {
        Write-Host "[BV] Diagnostico legado no disponible: $($_.Exception.Message)" -ForegroundColor Yellow
    }
}

function Show-BetaSummary {
    param([string]$Result, [string]$ExePath)
    $freeAfter = -1
    if ($script:OutputRootFull) { $freeAfter = Get-BVDriveFreeGB -Path $script:OutputRootFull }
    if ($script:ReportsDir -and (Test-Path -LiteralPath (Join-Path $script:OutputRootFull "Previous"))) {
        $script:PreviousSizeGB = Get-BVDirectorySizeGB -Path (Join-Path $script:OutputRootFull "Previous")
    }
    Write-Host ""
    Write-Host "===== BLACK VEIL BETA BUILD SUMMARY =====" -ForegroundColor Cyan
    Write-Host "VERSION=$script:ProductVersion"
    Write-Host "BUILD=$script:BuildNumber"
    Write-Host ("PROFILE={0}" -f $(if ($script:ProfileInfo) { $script:ProfileInfo.Profile } else { "UNKNOWN" }))
    Write-Host "BUILD_EXIT=$($script:BuildExitText)"
    Write-Host "COOK_EXIT=$($script:CookExitText)"
    Write-Host "PACKAGE_EXIT=$($script:PackageExitText)"
    Write-Host "PACKAGE_VERIFICATION=$($script:VerificationText)"
    Write-Host "SMOKE_TEST=$($script:SmokeText)"
    Write-Host "EXE=$ExePath"
    Write-Host "SIZE_GB=$($script:BuildSizeGB)"
    Write-Host "FREE_SPACE_GB=$freeAfter"
    Write-Host "SPACE_FREE_BEFORE_GB=$($script:SpaceFreeBeforeGB)"
    Write-Host "SPACE_FREE_AFTER_GB=$freeAfter"
    Write-Host "COOKED_CONTENT_SIZE_GB=$($script:CookedSizeGB)"
    Write-Host "STAGING_SIZE_GB=$($script:StagingSizeGB)"
    Write-Host "TEMPORARY_SIZE_GB=$($script:StagingSizeGB)"
    Write-Host "PREVIOUS_BUILD_SIZE_GB=$($script:PreviousSizeGB)"
    if ($script:ZipSizeGB -gt 0) { Write-Host "ZIP_SIZE_GB=$($script:ZipSizeGB)" }
    Write-Host "RUN_ID=$($script:RunId)"
    Write-Host "REPORTS=$($script:ReportsDir)"
    Write-Host "RESULT=$Result"
}

function Fail-Beta {
    param([string]$Message, [int]$NativeCode = 1, [string]$PhaseKey = "General", [string]$PhaseLabel = "Error")
    if ($script:PhaseNumber -gt 0) {
        Complete-BVPhase "FAILED" $Message
    } else {
        Write-Host "FALLO: $Message" -ForegroundColor Red
    }
    $script:StatePhases["FailedPhase"] = $PhaseLabel
    Save-BetaState -FailedPhase $PhaseLabel
    $nativeText = "UNAVAILABLE"
    if ($NativeCode -gt 0) { $nativeText = [string]$NativeCode }
    $logs = @($script:CurrentPhaseLogs)
    $automationLog = Get-ChildItem -LiteralPath (Join-Path $script:ProjectRootFull "Saved\Logs") -Filter "AutomationTool-*.log" -File -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($automationLog) { $logs += $automationLog.FullName }
    if ($script:ReportsDir) { $logs += @(Get-ChildItem -LiteralPath $script:ReportsDir -Filter "$($script:RunId)-*.log" -File -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName }) }
    [void](Write-BetaDiagnostic -PhaseKey $PhaseKey -PhaseLabel $PhaseLabel -LogFiles $logs -NativeCodeText $nativeText)
    Invoke-LegacyDiagnose -PhaseKey $PhaseKey -NativeCodeText $nativeText
    $exeDisplay = "NONE"
    if ($script:OutputRootFull) { $exeDisplay = Join-Path $script:OutputRootFull "Current\BlackVeil.exe" }
    Show-BetaSummary -Result "FAIL" -ExePath $exeDisplay
    if ($NativeCode -gt 0) { exit $NativeCode }
    exit 1
}

function Assert-BVFreeSpace {
    param([string]$Context, [double]$RequiredOutputGB, [double]$RequiredRepoGB)
    $freeOut = Get-BVDriveFreeGB -Path $script:OutputRootFull
    $freeRepo = Get-BVDriveFreeGB -Path $script:ProjectRootFull
    if ($freeOut -ge 0 -and $freeOut -lt $RequiredOutputGB) {
        Fail-Beta ("Espacio insuficiente en el volumen de salida ({0} GB libres; {1} necesarios para {2}). Libera espacio o cambia -OutputRoot." -f $freeOut, $RequiredOutputGB, $Context) 1 "Space" "Espacio en disco"
    }
    if ($freeRepo -ge 0 -and $freeRepo -lt $RequiredRepoGB) {
        Fail-Beta ("Espacio insuficiente en el volumen del proyecto ({0} GB libres; {1} necesarios para {2}). Libera espacio antes de continuar." -f $freeRepo, $RequiredRepoGB, $Context) 1 "Space" "Espacio en disco"
    }
    return $true
}

function Find-BetaPackageRoot {
    param([string]$ArchiveDir)
    if (-not (Test-Path -LiteralPath $ArchiveDir)) { return "" }
    $candidates = @(Get-ChildItem -LiteralPath $ArchiveDir -Recurse -Filter "BlackVeil.exe" -File -ErrorAction SilentlyContinue)
    $best = $null
    $bestDepth = 2147483647
    foreach ($candidate in $candidates) {
        $parent = Split-Path $candidate.FullName -Parent
        $relative = $candidate.FullName.Substring($ArchiveDir.TrimEnd('\').Length)
        $depth = ($relative.Split([System.IO.Path]::DirectorySeparatorChar) | Where-Object { $_ }).Count
        if ($depth -lt $bestDepth -or ($depth -eq $bestDepth -and $best -and $candidate.Length -gt $best.Length)) {
            $best = $candidate
            $bestDepth = $depth
        }
    }
    if (-not $best) { return "" }
    $root = Split-Path $best.FullName -Parent
    if ((Test-Path -LiteralPath (Join-Path $root "BlackVeil")) -and (Test-Path -LiteralPath (Join-Path $root "Engine"))) {
        return $root
    }
    return ""
}

function Remove-BVOwnedDir {
    param([string]$Path, [string]$What)
    $marker = Join-Path $Path ".bvbeta-owned"
    if (-not (Test-Path -LiteralPath $marker -PathType Leaf)) {
        Fail-Beta "Se esperaba marca de propiedad en $What ($Path); no se borra nada ajeno." 1 "Promote" "Promocion"
    }
    Remove-Item -LiteralPath $Path -Recurse -Force
}

function Build-BetaChangelog {
    param([string[]]$VerifiedLines)
    $profileName = "UNKNOWN"
    $isIncomplete = $true
    if ($script:ProfileInfo) {
        $profileName = [string]$script:ProfileInfo.Profile
        $isIncomplete = ($profileName -ne "Full")
    }
    $lines = New-Object System.Collections.Generic.List[string]
    $lines.Add("BLACK VEIL - DEVELOPMENT BETA")
    $lines.Add(("Version: {0}  Build: {1}  Fecha (UTC): {2}" -f $script:ProductVersion, $script:BuildNumber, (Get-Date).ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ")))
    $profileLine = "Configuracion: $Configuration  Plataforma: Windows x64  Perfil: $profileName"
    if ($isIncomplete) { $profileLine += "  (BUILD INCOMPLETA)" }
    $lines.Add($profileLine)
    $lines.Add("")
    $lines.Add("IMPLEMENTADO")
    $lines.Add("- Menu principal, menu de pausa y configuracion funcionales (widgets C++).")
    $lines.Add("- Pantalla de carga con el destino real (sin porcentajes falsos).")
    $lines.Add("- Laboratorio de fisicas L_PhysicsLab jugable.")
    $lines.Add("- Sistemas existentes del proyecto: movimiento, camara, armas, IA de prueba, interaccion, HUD, guardado de ajustes.")
    $lines.Add("- Sistema de construccion de la beta en un comando con verificacion y smoke test del ejecutable empaquetado.")
    if ($profileName -eq "Full") {
        $lines.Add("- Campo de entrenamiento L_TrainingRange incluido en esta build.")
    }
    $lines.Add("")
    $lines.Add("VERIFICADO EN ESTA BUILD")
    if ($VerifiedLines -and $VerifiedLines.Count -gt 0) {
        foreach ($verified in $VerifiedLines) { $lines.Add("- $verified") }
    } else {
        $lines.Add("- (pendiente de verificacion en esta corrida)")
    }
    $lines.Add("")
    $lines.Add("EN DESARROLLO")
    $lines.Add("- Campana: Operacion Medianoche (proximamente; el menu la muestra como contenido no disponible).")
    $lines.Add("- Musica: la beta no incluye musica; el ajuste aparece como pendiente.")
    if ($profileName -ne "Full") {
        $lines.Add("- Campo de entrenamiento: no incluido en esta build LabPreview; el menu abre el laboratorio.")
    }
    $lines.Add("")
    $lines.Add("PROBLEMAS CONOCIDOS")
    $lines.Add("- Primera beta: el arranque en un PC real debe confirmarse con el smoke test y una partida manual.")
    $lines.Add("- Los niveles de calidad individual se aplican en sesion (sg.*) y persisten en el slot de ajustes del juego.")
    $lines.Add("- Si el informe de humo (smoke) no se ejecuto, el rendimiento grafico no esta medido: no se afirma ningun FPS.")
    return (($lines -join "`r`n") + "`r`n")
}

function Write-BetaBuildFiles {
    param(
        [string]$PkgRoot,
        [string]$VerificationStatus,
        [string]$SmokeStatus,
        [string[]]$VerifiedLines
    )
    $includedFeatures = @(
        "Menu principal, pausa y configuracion en C++",
        "Pantalla de carga con destino real",
        "Laboratorio de fisicas L_PhysicsLab",
        "Armas, IA, interaccion y HUD existentes del proyecto",
        "Sistema de viaje entre mapas con InputMode y cursor gestionados"
    )
    $missingFeatures = @(
        "Campana Operacion Medianoche (proximamente)",
        "Musica (sin contenido en esta beta)"
    )
    $profileName = [string]$script:ProfileInfo.Profile
    if ($profileName -eq "Full") {
        $includedFeatures += "Campo de entrenamiento L_TrainingRange"
    } else {
        $missingFeatures += "Campo de entrenamiento (no incluido en LabPreview)"
    }

    $fingerprintPaths = @("Content\BlackVeil\Maps\Development\L_PhysicsLab.umap", "Config\DefaultGame.ini", "BlackVeil.uproject")
    if ($script:ProfileInfo.TrainingExists) {
        $fingerprintPaths += "Content\BlackVeil\Maps\Development\L_TrainingRange.umap"
    }
    $fingerprint = Get-BVFingerprint -ProjectRoot $script:ProjectRootFull -RelativePaths $fingerprintPaths

    $info = New-BVBuildInfo -Configuration $Configuration -ContentProfile $profileName `
        -IncludedMaps @($script:ProfileInfo.IncludedMaps) -IncludedFeatures $includedFeatures `
        -MissingFeatures $missingFeatures -CookStatus "OK" -PackagingStatus "OK" `
        -VerificationStatus $VerificationStatus -SmokeTestStatus $SmokeStatus `
        -GitCommit ([string]$script:GitInfo.Commit) -GitBranch ([string]$script:GitInfo.Branch) `
        -WorkingTreeDirty ([bool]$script:GitInfo.Dirty) -EngineVersion $script:EngineVersionText `
        -ContentFingerprint $fingerprint -BuildNumber $script:BuildNumber -PackageSizeGB $script:BuildSizeGB
    $json = $info | ConvertTo-Json -Depth 6
    $changelog = Build-BetaChangelog -VerifiedLines $VerifiedLines

    foreach ($destDir in @($PkgRoot, (Join-Path $PkgRoot "BlackVeil"))) {
        Set-Content -LiteralPath (Join-Path $destDir "BUILD_INFO.json") -Value $json -Encoding UTF8
        Set-Content -LiteralPath (Join-Path $destDir "CHANGELOG_BETA.txt") -Value $changelog -Encoding UTF8
    }
}

# ---------------------------------------------------------------------------
# SelfTest: logica de empaquetado sin Unreal (delegado).
# ---------------------------------------------------------------------------
if ($SelfTest) {
    $psExeSelf = (Get-Command powershell -ErrorAction SilentlyContinue).Source
    if (-not $psExeSelf) { $psExeSelf = Join-Path $PSHOME "powershell.exe" }
    $testScript = Join-Path $PSScriptRoot "TestBlackVeilBeta.ps1"
    $selfRes = Invoke-BVExternalProcess -FilePath $psExeSelf `
        -Arguments @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $testScript, "-SelfTest") `
        -StdoutLogFile (Join-Path ([System.IO.Path]::GetTempPath()) "bv-beta-selftest.log") `
        -StderrLogFile (Join-Path ([System.IO.Path]::GetTempPath()) "bv-beta-selftest.log.stderr") `
        -Label "TestBlackVeilBeta -SelfTest" -WorkingDirectory $PSScriptRoot -TimeoutSeconds 300
    if (Test-BVProcessSucceeded -Result $selfRes) { exit 0 }
    if ($selfRes.ExitCodeAvailable) { exit ([int]$selfRes.ExitCode) }
    exit 1
}

# ---------------------------------------------------------------------------
# Resolucion de rutas (configurable; sin rutas del propietario hardcodeadas)
# ---------------------------------------------------------------------------
if ($ProjectRoot) {
    $script:ProjectRootFull = (Resolve-Path -LiteralPath $ProjectRoot).Path
} else {
    $script:ProjectRootFull = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..\..")).Path
}
$script:AssetCacheResolved = $AssetCacheDir
if (-not $script:AssetCacheResolved) { $script:AssetCacheResolved = Get-BVAssetCacheDir }
if ($AssetCacheDir) { $env:BV_ASSET_CACHE = $AssetCacheDir }

if ($OutputRoot) {
    $script:OutputRootFull = Get-BVNormalizedPath $OutputRoot
} else {
    $parent = Split-Path $script:ProjectRootFull -Parent
    if (-not $parent) { $parent = $script:ProjectRootFull }
    $script:OutputRootFull = Get-BVNormalizedPath (Join-Path $parent "BlackVeilBuilds")
}

$script:ReportsDir = Join-Path $script:OutputRootFull "Reports"

# DiagnoseOnly se resuelve sin crear el layout completo.
if ($DiagnoseOnly) {
    $lastRunId = ""
    $lastRunFile = Join-Path $script:ReportsDir "LastBetaRun.txt"
    if (Test-Path -LiteralPath $lastRunFile -PathType Leaf) {
        $lastRunId = ([string](Get-Content -LiteralPath $lastRunFile -Raw)).Trim()
    }
    $script:RunId = $lastRunId
    $diagLogs = @()
    if ($lastRunId -and (Test-Path -LiteralPath $script:ReportsDir)) {
        $diagLogs = @(Get-ChildItem -LiteralPath $script:ReportsDir -Filter "$lastRunId-*.log" -File -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName })
    }
    Write-Host "BLACK VEIL - Diagnostico beta (RunId=$lastRunId)" -ForegroundColor Cyan
    [void](Write-BetaDiagnostic -PhaseKey "DiagnoseOnly" -PhaseLabel "Diagnostico" -LogFiles $diagLogs -NativeCodeText "UNAVAILABLE")
    $script:CurrentPhaseLogs = $diagLogs
    Invoke-LegacyDiagnose -PhaseKey "DiagnoseOnly" -NativeCodeText "UNAVAILABLE"
    Write-Host "RESULT=DIAGNOSTIC_WRITTEN"
    exit 0
}

# VerifyOnly: verifica la build promovida sin compilar nada.
if ($VerifyOnly) {
    $currentDir = Join-Path $script:OutputRootFull "Current"
    if (-not (Test-Path -LiteralPath (Join-Path $currentDir "BlackVeil.exe") -PathType Leaf)) {
        Write-Host "No hay build promovida en $currentDir. Ejecuta primero la construccion completa." -ForegroundColor Red
        exit 1
    }
    $psExeVerify = (Get-Command powershell -ErrorAction SilentlyContinue).Source
    if (-not $psExeVerify) { $psExeVerify = Join-Path $PSHOME "powershell.exe" }
    $testScriptVerify = Join-Path $PSScriptRoot "TestBlackVeilBeta.ps1"
    $verifyLog = Join-Path $script:ReportsDir ("verify-{0}.log" -f (Get-Date -Format "yyyyMMdd-HHmmss"))
    try { New-Item -ItemType Directory -Force -Path $script:ReportsDir | Out-Null } catch { }
    $verifyRes = Invoke-BVExternalProcess -FilePath $psExeVerify `
        -Arguments @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $testScriptVerify,
            "-PackageRoot", $currentDir, "-RequireBuildInfo", "-EngineRoot", $EngineRoot) `
        -StdoutLogFile $verifyLog -StderrLogFile ($verifyLog + ".stderr.log") `
        -Label "TestBlackVeilBeta (VerifyOnly)" -WorkingDirectory $script:ProjectRootFull -TimeoutSeconds 900
    if (Test-BVProcessSucceeded -Result $verifyRes) {
        Write-Host "RESULT=PASS (verificacion de la build promovida)"
        exit 0
    }
    Write-Host "RESULT=FAIL (ver $verifyLog)" -ForegroundColor Red
    if ($verifyRes.ExitCodeAvailable) { exit ([int]$verifyRes.ExitCode) }
    exit 1
}

Write-Host "BLACK VEIL - Development Beta builder (UE 5.4.4, Windows x64)" -ForegroundColor Cyan
Write-Host "Proyecto: $($script:ProjectRootFull)"
Write-Host "Salida:   $($script:OutputRootFull)"
Write-Host "Cache de assets: $($script:AssetCacheResolved)"

$uproject = Join-Path $script:ProjectRootFull "BlackVeil.uproject"
$keepPreviousEffective = $KeepPrevious.IsPresent -and (-not $NoKeepPrevious.IsPresent)

try {
    # ------------------------------------------------------------------
    Start-BVPhase 1 "Entorno y rutas"
    if ($PSVersionTable.PSVersion.Major -ne 5) {
        Fail-Beta "Se requiere Windows PowerShell 5.1 (Detectado: $($PSVersionTable.PSVersion))." 2 "Environment" "Entorno"
    }
    if (-not (Test-Path -LiteralPath $uproject -PathType Leaf)) {
        Fail-Beta "No se encuentra BlackVeil.uproject en $script:ProjectRootFull." 2 "Environment" "Entorno"
    }
    $script:EngineRootFull = Find-BVEngineRoot -Requested $EngineRoot
    if (-not $script:EngineRootFull) {
        Fail-Beta "No se encontro Unreal Engine 5.4 (se busca Engine\Binaries\Win64\UnrealEditor-Cmd.exe). Instala UE 5.4.4 o usa -EngineRoot <ruta> / UE_ROOT." 2 "Environment" "Entorno"
    }
    $script:EngineVersionText = Get-BVEngineVersion -EngineRoot $script:EngineRootFull
    $buildBatEarly = Join-Path $script:EngineRootFull "Engine\Build\BatchFiles\Build.bat"
    $runUatEarly = Join-Path $script:EngineRootFull "Engine\Build\BatchFiles\RunUAT.bat"
    if (-not (Test-Path -LiteralPath $buildBatEarly) -or -not (Test-Path -LiteralPath $runUatEarly)) {
        Fail-Beta "Faltan Build.bat o RunUAT.bat en el motor ($script:EngineRootFull)." 2 "Environment" "Entorno"
    }
    $editorRunning = @(Test-BVEditorRunning)
    if ($editorRunning.Count -gt 0) {
        Fail-Beta "Unreal Editor esta abierto ($($editorRunning -join ', ')). Cierralo manualmente y reintenta; nunca se mata un proceso ajeno." 1 "Environment" "Entorno"
    }
    if (-not $DryRun) {
        [void](Initialize-BVOutputLayout -OutputRoot $script:OutputRootFull -ProjectRoot $script:ProjectRootFull -EngineRoot $script:EngineRootFull)
    } else {
        [void](Assert-BVOutputLayout -OutputRoot $script:OutputRootFull -ProjectRoot $script:ProjectRootFull -EngineRoot $script:EngineRootFull)
    }
    $script:ReportsDir = Join-Path $script:OutputRootFull "Reports"

    # RunId / Resume
    $resumedRunId = ""
    if ($Resume) {
        $lastRunFileResume = Join-Path $script:ReportsDir "LastBetaRun.txt"
        if (Test-Path -LiteralPath $lastRunFileResume -PathType Leaf) {
            $candidateId = ([string](Get-Content -LiteralPath $lastRunFileResume -Raw)).Trim()
            $candidateState = Join-Path $script:ReportsDir "$candidateId.state.json"
            if ($candidateId -and (Test-Path -LiteralPath $candidateState -PathType Leaf)) {
                try {
                    $loadedState = Get-Content -LiteralPath $candidateState -Raw | ConvertFrom-Json
                    foreach ($prop in $loadedState.Phases.PSObject.Properties) {
                        $script:ResumePhases[[string]$prop.Name] = [string]$prop.Value
                    }
                    $resumedRunId = $candidateId
                } catch {
                    Write-Host "[BV] No se pudo leer el estado de la corrida anterior; se crea una nueva." -ForegroundColor Yellow
                }
            }
        }
        if (-not $resumedRunId) {
            Write-Host "[BV] -Resume sin corrida previa valida: se crea una corrida nueva." -ForegroundColor Yellow
        }
    }
    if ($resumedRunId) {
        $script:RunId = $resumedRunId
        $script:StatePhases = @{}
        foreach ($key in @($script:ResumePhases.Keys)) { $script:StatePhases[$key] = $script:ResumePhases[$key] }
    } else {
        $script:RunId = "BV-BETA-{0}-{1}" -f (Get-Date -Format "yyyyMMdd-HHmmss"), [Guid]::NewGuid().ToString("N").Substring(0, 8)
    }
    $script:StagingRunDir = Join-Path $script:OutputRootFull "Staging\$($script:RunId)"
    $script:ArchiveDir = Join-Path $script:StagingRunDir "Archive"
    if (-not $DryRun) {
        New-Item -ItemType Directory -Force -Path $script:StagingRunDir | Out-Null
        foreach ($sub in @("Current", "Previous")) {
            $markerPath = Join-Path $script:OutputRootFull "$sub\.bvbeta-owned"
            if (-not (Test-Path -LiteralPath $markerPath)) {
                Set-Content -LiteralPath $markerPath -Value "BLACK VEIL beta output - generated by BuildBlackVeilBeta.ps1." -Encoding ASCII
            }
        }
        Save-BetaState
    }
    Complete-BVPhase "OK" "Engine $script:EngineVersionText en $($script:EngineRootFull); RunId=$($script:RunId)"

    # ------------------------------------------------------------------
    Start-BVPhase 2 "Espacio en disco"
    $script:SpaceFreeBeforeGB = Get-BVDriveFreeGB -Path $script:OutputRootFull
    $freeRepoGB = Get-BVDriveFreeGB -Path $script:ProjectRootFull
    if ($DryRun) {
        Write-Host "  [BV] DryRun: libre salida=$($script:SpaceFreeBeforeGB) GB, proyecto=$freeRepoGB GB (reserva exigida ${MinFreeSpaceGB} GB)" -ForegroundColor Yellow
        Complete-BVPhase "SKIPPED" "DryRun: solo comprobacion de espacio"
    } else {
        [void](Assert-BVFreeSpace -Context "inicio" -RequiredOutputGB $MinFreeSpaceGB -RequiredRepoGB $MinFreeSpaceGB)
        Complete-BVPhase "OK" "libre antes: salida=$($script:SpaceFreeBeforeGB) GB, proyecto=$freeRepoGB GB (reserva ${MinFreeSpaceGB} GB)"
    }

    # ------------------------------------------------------------------
    Start-BVPhase 3 "Herramientas del proyecto"
    foreach ($toolRel in @(
        "Tools\Automation\BVVerticalSlice.Common.psm1",
        "Tools\Automation\TestBlackVeilBeta.ps1",
        "Tools\Automation\DiagnoseBlackVeil.ps1",
        "Tools\Automation\SetupVerticalSlice.ps1",
        "Tools\Automation\VerifyVerticalSlice.ps1",
        "Tools\Testing\RunTests.ps1",
        "Tools\Validation\ValidatePowerShell.ps1"
    )) {
        if (-not (Test-Path -LiteralPath (Join-Path $script:ProjectRootFull $toolRel) -PathType Leaf)) {
            Fail-Beta "Falta la herramienta existente $toolRel." 2 "ProjectTools" "Herramientas del proyecto"
        }
    }
    if ($DryRun) {
        Complete-BVPhase "SKIPPED" "DryRun: herramientas presentes, sin ejecutar validaciones"
    } else {
        $psExeTools = (Get-Command powershell -ErrorAction SilentlyContinue).Source
        if (-not $psExeTools) { $psExeTools = Join-Path $PSHOME "powershell.exe" }
        $validatorPath = Join-Path $script:ProjectRootFull "Tools\Validation\ValidatePowerShell.ps1"
        $validatorLog = Join-Path $script:ReportsDir "$($script:RunId)-psvalidate.log"
        $valRes = Invoke-BVExternalProcess -FilePath $psExeTools `
            -Arguments @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $validatorPath) `
            -StdoutLogFile $validatorLog -StderrLogFile ($validatorLog + ".stderr.log") `
            -Label "ValidatePowerShell" -WorkingDirectory $script:ProjectRootFull -TimeoutSeconds 600
        $script:CurrentPhaseLogs = @($validatorLog, ($validatorLog + ".stderr.log"))
        if (-not (Test-BVProcessSucceeded -Result $valRes)) {
            $valCode = 1
            if ($valRes.ExitCodeAvailable) { $valCode = [int]$valRes.ExitCode }
            Fail-Beta "La validacion de sintaxis PowerShell 5.1 fallo (ver $validatorLog)." $valCode "ProjectTools" "Herramientas del proyecto"
        }
        Complete-BVPhase "OK" "ValidatePowerShell.ps1 (parser real 5.1) sin errores"
    }

    # ------------------------------------------------------------------
    Start-BVPhase 4 "Perfil de contenido"
    if ($PrepareContent) {
        $psExePrep = (Get-Command powershell -ErrorAction SilentlyContinue).Source
        if (-not $psExePrep) { $psExePrep = Join-Path $PSHOME "powershell.exe" }
        $setupScript = Join-Path $script:ProjectRootFull "Tools\Automation\SetupVerticalSlice.ps1"
        $prepLog = Join-Path $script:ReportsDir "$($script:RunId)-prepare.log"
        Write-Host "  [BV] -PrepareContent: ejecutando SetupVerticalSlice (sin editor grafico; puede tardar)." -ForegroundColor Yellow
        $prepRes = Invoke-BVExternalProcess -FilePath $psExePrep `
            -Arguments @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $setupScript,
                "-ProjectRoot", $script:ProjectRootFull, "-EngineRoot", $script:EngineRootFull) `
            -StdoutLogFile $prepLog -StderrLogFile ($prepLog + ".stderr.log") `
            -Label "SetupVerticalSlice (-PrepareContent)" -WorkingDirectory $script:ProjectRootFull -TimeoutSeconds 14400
        $script:CurrentPhaseLogs = @($prepLog, ($prepLog + ".stderr.log"))
        if (-not (Test-BVProcessSucceeded -Result $prepRes)) {
            $prepCode = 1
            if ($prepRes.ExitCodeAvailable) { $prepCode = [int]$prepRes.ExitCode }
            Fail-Beta "SetupVerticalSlice fallo en -PrepareContent (ver $prepLog)." $prepCode "PrepareContent" "Perfil de contenido"
        }
    }
    $script:ProfileInfo = Resolve-BVContentProfile -ProjectRoot $script:ProjectRootFull -Requested $Profile
    foreach ($reason in @($script:ProfileInfo.Reasons)) {
        Write-Host "  [BV] $reason" -ForegroundColor Yellow
    }
    if (-not $script:ProfileInfo.Valid) {
        Fail-Beta ("Perfil de contenido invalido: {0}" -f (@($script:ProfileInfo.Reasons) -join " ")) 1 "Profile" "Perfil de contenido"
    }
    Complete-BVPhase "OK" ("perfil={0} mapas={1}" -f $script:ProfileInfo.Profile, (@($script:ProfileInfo.IncludedMaps) -join ", "))

    # ------------------------------------------------------------------
    Start-BVPhase 5 "Comprobaciones previas"
    $script:GitInfo = Get-BVGitInfo -ProjectRoot $script:ProjectRootFull
    if ($script:GitInfo.CommitCount -gt 0) {
        $script:BuildNumber = "{0:D4}" -f [int]$script:GitInfo.CommitCount
    } else {
        $script:BuildNumber = Get-Date -Format "yyyyMMddHHmm"
    }
    $gameIniText = Get-Content -LiteralPath (Join-Path $script:ProjectRootFull "Config\DefaultGame.ini") -Raw -ErrorAction SilentlyContinue
    $projectVersionText = ""
    if ($gameIniText -match "ProjectVersion=([^\r\n]+)") { $projectVersionText = $Matches[1].Trim() }
    if ($projectVersionText -ne $script:ProductVersion) {
        Write-Host "  [BV] AVISO: ProjectVersion en DefaultGame.ini es '$projectVersionText' (esperado $($script:ProductVersion)). La beta se etiqueta igual; ajusta el ini para coherencia total." -ForegroundColor Yellow
    }
    $editorRunningAgain = @(Test-BVEditorRunning)
    if ($editorRunningAgain.Count -gt 0) {
        Fail-Beta "Unreal Editor esta abierto ($($editorRunningAgain -join ', ')). Cierralo manualmente y reintenta con -Resume; nunca se mata un proceso ajeno." 1 "Prechecks" "Comprobaciones previas"
    }
    if ($PackageOnly) {
        $repoBinaries = Join-Path $script:ProjectRootFull "Binaries\Win64"
        $existingExe = Join-Path $repoBinaries "BlackVeil-Win64-$Configuration.exe"
        if (-not (Test-Path -LiteralPath $existingExe -PathType Leaf)) {
            $existingExe = Join-Path $repoBinaries "BlackVeil.exe"
        }
        if (-not (Test-Path -LiteralPath $existingExe -PathType Leaf)) {
            Fail-Beta "-PackageOnly exige un binario de juego ya compilado en Binaries\Win64. Ejecuta sin -PackageOnly para compilar." 1 "Prechecks" "Comprobaciones previas"
        }
    }
    Complete-BVPhase "OK" "commit=$($script:GitInfo.Commit) rama=$($script:GitInfo.Branch) dirty=$($script:GitInfo.Dirty) build=$($script:BuildNumber)"

    if ($DryRun) {
        Write-Host ""
        Write-Host "DRYRUN: rutas, espacio, herramientas y perfil validados. No se ha compilado ni cocinado nada." -ForegroundColor Yellow
        Show-BetaSummary -Result "DRYRUN" -ExePath "NONE (DryRun)"
        exit 0
    }

    # ------------------------------------------------------------------
    $cmdExe = Join-Path $env:SystemRoot "System32\cmd.exe"

    Start-BVPhase 6 "Compilacion (BlackVeil Win64 $Configuration)"
    $skipCompile = $false
    if ($PackageOnly) { $skipCompile = $true }
    if ($script:ResumePhases["Compile"] -eq "DONE") {
        $repoBinariesResume = Join-Path $script:ProjectRootFull "Binaries\Win64"
        $resumeExe = Join-Path $repoBinariesResume "BlackVeil-Win64-$Configuration.exe"
        if (-not (Test-Path -LiteralPath $resumeExe -PathType Leaf)) {
            $resumeExe = Join-Path $repoBinariesResume "BlackVeil.exe"
        }
        if (Test-Path -LiteralPath $resumeExe -PathType Leaf) { $skipCompile = $true }
    }
    if ($skipCompile) {
        $script:BuildExitText = "SKIPPED"
        Complete-BVPhase "SKIPPED" $(if ($PackageOnly) { "-PackageOnly: se usan los binarios existentes" } else { "-Resume: compilacion previa valida" })
    } else {
        [void](Assert-BVFreeSpace -Context "compilacion" -RequiredOutputGB $MinFreeSpaceGB -RequiredRepoGB $MinFreeSpaceGB)
        $buildLog = Join-Path $script:ReportsDir "$($script:RunId)-build.log"
        $buildRaw = Get-BVBuildBatRawArguments -EngineRoot $script:EngineRootFull -TargetName "BlackVeil" -Configuration $Configuration -ProjectPath $uproject -AdditionalArguments @("-WaitMutex", "-NoHotReload", "-MaxParallelActions=3")
        $buildRes = Invoke-BVExternalProcess -FilePath $cmdExe -RawArguments $buildRaw `
            -StdoutLogFile $buildLog -StderrLogFile ($buildLog + ".stderr.log") `
            -Label "Build.bat BlackVeil ($Configuration)" -WorkingDirectory $script:ProjectRootFull -TimeoutSeconds 7200
        $script:CurrentPhaseLogs = @($buildLog, ($buildLog + ".stderr.log"))
        $script:BuildExitText = "UNAVAILABLE"
        if ($buildRes.ExitCodeAvailable) { $script:BuildExitText = [string][int]$buildRes.ExitCode }
        if (-not (Test-BVProcessSucceeded -Result $buildRes)) {
            $buildCode = 1
            if ($buildRes.ExitCodeAvailable) { $buildCode = [int]$buildRes.ExitCode }
            Fail-Beta "La compilacion del juego fallo. Primeros errores en $buildLog." $buildCode "Compile" "Compilacion"
        }
        $script:StatePhases["Compile"] = "DONE"
        Save-BetaState
        Complete-BVPhase "OK" "BlackVeil Win64 $Configuration (ver $buildLog)"
    }

    if ($BuildOnly) {
        Show-BetaSummary -Result "PASS" -ExePath "SKIPPED (-BuildOnly: solo compila el juego)"
        exit 0
    }

    # ------------------------------------------------------------------
    # Coccion + empaquetado comparten una unica invocacion de RunUAT
    # (BuildCookRun -cook -stage -pak -archive); las fases 07 y 08 se
    # reportan por separado con el mismo codigo real de la invocacion.
    Start-BVPhase 7 "Coccion del contenido"
    [void](Assert-BVFreeSpace -Context "coccion/empaquetado (estimacion)" -RequiredOutputGB ($MinFreeSpaceGB + 10) -RequiredRepoGB $MinFreeSpaceGB)
    $skipCook = $false
    if ($script:ResumePhases["CookPackage"] -eq "DONE") {
        $resumedRoot = Find-BetaPackageRoot -ArchiveDir $script:ArchiveDir
        if ($resumedRoot) {
            $skipCook = $true
            $script:PackageRootFound = $resumedRoot
        }
    }
    $cookExitCode = $null
    if ($skipCook) {
        $script:CookExitText = "SKIPPED"
        $script:PackageExitText = "SKIPPED"
        Complete-BVPhase "SKIPPED" "-Resume: paquete previo en staging reutilizado"
    } else {
        # HOTFIX 015 (seccion 8): cocinar exige el target Editor actualizado
        # (recoge los modulos runtime nuevos, p. ej. los widgets de la
        # Session 004). Si esta desactualizado se compila antes de cocinar;
        # con -PackageOnly no se compila nada y se falla con instrucciones.
        $editorFresh = Test-BVEditorTargetFresh -ProjectRoot $script:ProjectRootFull
        if (-not $editorFresh.Fresh) {
            if ($PackageOnly) {
                Fail-Beta ("El target Editor esta desactualizado ({0}) y -PackageOnly no compila: ejecuta sin -PackageOnly (se compilara el Editor antes de cocinar) o usa Tools\Build\BuildEditor.ps1." -f $editorFresh.Reason) 1 "CompileEditor" "Compilacion (Editor)"
            }
            Write-Host "  [BV] Target Editor desactualizado: $($editorFresh.Reason). Compilando BlackVeilEditor (Development) antes de cocinar..." -ForegroundColor Yellow
            $editorBuildLog = Join-Path $script:ReportsDir "$($script:RunId)-editorbuild.log"
            $editorRaw = Get-BVBuildBatRawArguments -EngineRoot $script:EngineRootFull -TargetName "BlackVeilEditor" -Configuration "Development" -ProjectPath $uproject -AdditionalArguments @("-WaitMutex", "-NoHotReload", "-MaxParallelActions=3")
            $editorRes = Invoke-BVExternalProcess -FilePath $cmdExe -RawArguments $editorRaw `
                -StdoutLogFile $editorBuildLog -StderrLogFile ($editorBuildLog + ".stderr.log") `
                -Label "Build.bat BlackVeilEditor (Development)" -WorkingDirectory $script:ProjectRootFull -TimeoutSeconds 7200
            $script:CurrentPhaseLogs = @($editorBuildLog, ($editorBuildLog + ".stderr.log"))
            if (-not (Test-BVProcessSucceeded -Result $editorRes)) {
                $editorCode = 1
                if ($editorRes.ExitCodeAvailable) { $editorCode = [int]$editorRes.ExitCode }
                Fail-Beta "La compilacion del target Editor (necesaria antes de cocinar) fallo. Ver $editorBuildLog." $editorCode "CompileEditor" "Compilacion (Editor)"
            }
            Write-Host "  [BV] Target Editor compilado y actualizado (ver $editorBuildLog)." -ForegroundColor Green
        } else {
            Write-Host "  [BV] Target Editor al dia (sin recompilar): $($editorFresh.Reason)" -ForegroundColor DarkGray
        }
        New-Item -ItemType Directory -Force -Path $script:ArchiveDir | Out-Null
        $cookLog = Join-Path $script:ReportsDir "$($script:RunId)-cookpackage.log"
        $cookRaw = Get-BVRunUatCookRawArguments -EngineRoot $script:EngineRootFull -ProjectPath $uproject -Configuration $Configuration -ArchiveDirectory $script:ArchiveDir
        $cookRes = Invoke-BVExternalProcess -FilePath $cmdExe -RawArguments $cookRaw `
            -StdoutLogFile $cookLog -StderrLogFile ($cookLog + ".stderr.log") `
            -Label "RunUAT BuildCookRun (cook+stage+pak+archive)" -WorkingDirectory $script:ProjectRootFull -TimeoutSeconds 14400
        $script:CurrentPhaseLogs = @($cookLog, ($cookLog + ".stderr.log"))
        $script:CookExitText = "UNAVAILABLE"
        $script:PackageExitText = "UNAVAILABLE"
        if ($cookRes.ExitCodeAvailable) {
            $script:CookExitText = [string][int]$cookRes.ExitCode
            $script:PackageExitText = [string][int]$cookRes.ExitCode
            $cookExitCode = [int]$cookRes.ExitCode
        }
        if (-not (Test-BVProcessSucceeded -Result $cookRes)) {
            $failCode = 1
            if ($cookRes.ExitCodeAvailable) { $failCode = [int]$cookRes.ExitCode }
            Fail-Beta "BuildCookRun fallo (coccion/empaquetado comparten invocacion). Ver $cookLog." $failCode "CookPackage" "Coccion"
        }
        Complete-BVPhase "OK" "RunUAT BuildCookRun sin errores (ver $cookLog)"
    }

    Start-BVPhase 8 "Empaquetado (stage/pak/archive)"
    if ($skipCook) {
        Complete-BVPhase "SKIPPED" "-Resume: paquete previo en staging reutilizado"
    } else {
        $script:PackageRootFound = Find-BetaPackageRoot -ArchiveDir $script:ArchiveDir
        if (-not $script:PackageRootFound) {
            Fail-Beta "RunUAT termino sin error pero no se localizo la raiz del paquete (BlackVeil.exe + BlackVeil/ + Engine/) bajo $($script:ArchiveDir). Revisa el log de UAT." 1 "CookPackage" "Empaquetado"
        }
        Write-Host "  [BV] Raiz del paquete localizada: $($script:PackageRootFound)" -ForegroundColor Green
        Complete-BVPhase "OK" "raiz del paquete localizada en el archivado de staging"
    }
    $script:BuildSizeGB = Get-BVDirectorySizeGB -Path $script:PackageRootFound
    $script:CookedSizeGB = Get-BVDirectorySizeGB -Path (Join-Path $script:PackageRootFound "BlackVeil\Content\Paks")
    $script:StagingSizeGB = Get-BVDirectorySizeGB -Path $script:StagingRunDir
    $script:StatePhases["CookPackage"] = "DONE"
    Save-BetaState

    # ------------------------------------------------------------------
    Start-BVPhase 9 "BUILD_INFO y novedades"
    $verifiedLinesPrelim = @(
        "Compilacion del objetivo de juego Win64 $Configuration (exit $($script:BuildExitText))",
        "Coccion y empaquetado UAT BuildCookRun (exit $($script:CookExitText))",
        "Tamano del paquete medido: $($script:BuildSizeGB) GB"
    )
    Write-BetaBuildFiles -PkgRoot $script:PackageRootFound -VerificationStatus "PENDING" -SmokeStatus "PENDING" -VerifiedLines $verifiedLinesPrelim
    Complete-BVPhase "OK" "BUILD_INFO.json y CHANGELOG_BETA.txt escritos en el paquete (raiz y BlackVeil/)"

    # ------------------------------------------------------------------
    Start-BVPhase 10 "Verificacion del paquete"
    $psExeTest = (Get-Command powershell -ErrorAction SilentlyContinue).Source
    if (-not $psExeTest) { $psExeTest = Join-Path $PSHOME "powershell.exe" }
    $testScriptPath = Join-Path $PSScriptRoot "TestBlackVeilBeta.ps1"
    $verifyLog2 = Join-Path $script:ReportsDir "$($script:RunId)-verify.log"
    $verifyRes2 = Invoke-BVExternalProcess -FilePath $psExeTest `
        -Arguments @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $testScriptPath,
            "-PackageRoot", $script:PackageRootFound, "-RequireBuildInfo",
            "-ExpectProfile", $script:ProfileInfo.Profile, "-EngineRoot", $script:EngineRootFull) `
        -StdoutLogFile $verifyLog2 -StderrLogFile ($verifyLog2 + ".stderr.log") `
        -Label "TestBlackVeilBeta (staging)" -WorkingDirectory $script:ProjectRootFull -TimeoutSeconds 900
    $script:CurrentPhaseLogs = @($verifyLog2, ($verifyLog2 + ".stderr.log"))
    if (-not (Test-BVProcessSucceeded -Result $verifyRes2)) {
        $script:VerificationText = "FAIL"
        Fail-Beta "La verificacion del paquete staging fallo (ver $verifyLog2). No se promociono nada; la beta anterior sigue intacta." 1 "Verify" "Verificacion del paquete"
    }
    $script:VerificationText = "PASS"
    $script:StatePhases["Verify"] = "DONE"
    Save-BetaState
    Complete-BVPhase "OK" "estructura, BUILD_INFO, changelog y mapas en .pak contrastados"

    # ------------------------------------------------------------------
    Start-BVPhase 11 "Smoke test del ejecutable empaquetado"
    if ($SmokeTest) {
        $smokeLog = Join-Path $script:ReportsDir "$($script:RunId)-smoke.log"
        $smokeArgs = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $testScriptPath,
            "-PackageRoot", $script:PackageRootFound, "-SmokeTest", "-EngineRoot", $script:EngineRootFull)
        if ($SmokeNullRHI) { $smokeArgs += "-SmokeNullRHI" }
        $smokeRes = Invoke-BVExternalProcess -FilePath $psExeTest -Arguments $smokeArgs `
            -StdoutLogFile $smokeLog -StderrLogFile ($smokeLog + ".stderr.log") `
            -Label "TestBlackVeilBeta -SmokeTest" -WorkingDirectory $script:ProjectRootFull -TimeoutSeconds 900
        $script:CurrentPhaseLogs = @($smokeLog, ($smokeLog + ".stderr.log"))
        if (-not (Test-BVProcessSucceeded -Result $smokeRes)) {
            $script:SmokeText = "FAIL"
            Fail-Beta "El smoke test del ejecutable empaquetado fallo (ver $smokeLog y BV_SmokeTestReport.json en el staging). No se promociono nada." 1 "Smoke" "Smoke test"
        }
        $smokeLabel = "PASS"
        if ($SmokeNullRHI) { $smokeLabel = "PASS (NullRHI: sin verificar graficos)" }
        $script:SmokeText = $smokeLabel
        $script:StatePhases["Smoke"] = "DONE"
        Save-BetaState
        Complete-BVPhase "OK" "el .exe empaquetado arranco, paso checkpoints y salio limpio"
    } else {
        $script:SmokeText = "SKIPPED"
        Complete-BVPhase "SKIPPED" "no solicitado (-SmokeTest); el arranque real queda pendiente de verificacion manual"
    }

    # Reescribe BUILD_INFO/CHANGELOG con el resultado final antes de promover.
    $verifiedLinesFinal = @($verifiedLinesPrelim)
    $verifiedLinesFinal += "Verificacion estructural del paquete (TestBlackVeilBeta): PASS"
    if ($SmokeTest) {
        $verifiedLinesFinal += "Smoke test del ejecutable empaquetado: PASS (gameplay/graficos no afirmados sin medidas)"
    }
    Write-BetaBuildFiles -PkgRoot $script:PackageRootFound -VerificationStatus "PASS" -SmokeStatus $script:SmokeText -VerifiedLines $verifiedLinesFinal

    # ------------------------------------------------------------------
    Start-BVPhase 12 "Promocion a Current (conserva la anterior)"
    [void](Assert-BVFreeSpace -Context "copia de promocion (estimacion: staging medido)" -RequiredOutputGB ($script:StagingSizeGB + 2 + $MinFreeSpaceGB) -RequiredRepoGB $MinFreeSpaceGB)
    $currentDir = Join-Path $script:OutputRootFull "Current"
    $previousDir = Join-Path $script:OutputRootFull "Previous"
    $nextDir = Join-Path $script:OutputRootFull "Current.next"

    if (Test-Path -LiteralPath $nextDir) {
        Remove-BVOwnedDir -Path $nextDir -What "Current.next de una promocion anterior interrumpida"
    }
    Copy-Item -LiteralPath $script:PackageRootFound -Destination $nextDir -Recurse -Force
    Set-Content -LiteralPath (Join-Path $nextDir ".bvbeta-owned") -Value "BLACK VEIL beta package - promoted by BuildBlackVeilBeta.ps1." -Encoding ASCII
    if (-not (Test-Path -LiteralPath (Join-Path $nextDir "BlackVeil.exe") -PathType Leaf)) {
        Fail-Beta "La copia a Current.next no contiene BlackVeil.exe; promocion abortada." 1 "Promote" "Promocion"
    }

    $currentExists = Test-Path -LiteralPath $currentDir
    $previousExists = Test-Path -LiteralPath $previousDir
    $previousHasContent = $false
    if ($previousExists) {
        $previousHasContent = @(Get-ChildItem -LiteralPath $previousDir -Force -ErrorAction SilentlyContinue | Where-Object { $_.Name -ne ".bvbeta-owned" }).Count -gt 0
    }

    if ($currentExists) {
        if ($keepPreviousEffective) {
            if ($previousHasContent) {
                Remove-BVOwnedDir -Path $previousDir -What "Previous (rotacion acotada: se conserva UNA version anterior)"
            }
            Rename-Item -LiteralPath $currentDir -NewName "Previous"
            Write-Host "  [BV] Beta anterior movida a Previous." -ForegroundColor Green
        } else {
            if ($previousHasContent) {
                Fail-Beta "Previous ya contiene una beta y se pidio -NoKeepPrevious: no se sobrescribe nada ajeno. Mueve o borra Previous manualmente y reintenta con -Resume." 1 "Promote" "Promocion"
            }
            Remove-BVOwnedDir -Path $currentDir -What "Current (sin conservar anterior, por -NoKeepPrevious)"
            Write-Host "  [BV] Current anterior eliminada por -NoKeepPrevious (con marca de propiedad)." -ForegroundColor Yellow
        }
    }
    try {
        Rename-Item -LiteralPath $nextDir -NewName "Current"
    } catch {
        $renameError = $_.Exception.Message
        if (($keepPreviousEffective) -and (Test-Path -LiteralPath $previousDir) -and -not (Test-Path -LiteralPath $currentDir)) {
            try { Rename-Item -LiteralPath $previousDir -NewName "Current" } catch { }
        }
        Fail-Beta "No se pudo promover Current.next a Current ($renameError). Si Current no existe, restauralo desde Previous." 1 "Promote" "Promocion"
    }
    $script:StatePhases["Promote"] = "DONE"
    Save-BetaState
    $promoteDetail = "Current promovida"
    if ($keepPreviousEffective -and $currentExists) { $promoteDetail += "; anterior en Previous" }
    Complete-BVPhase "OK" $promoteDetail

    if ($CreateZip) {
        $zipPath = Join-Path $script:OutputRootFull ("BlackVeil-{0}-{1}.zip" -f $script:ProductVersion, $Configuration.ToLowerInvariant())
        [void](Assert-BVFreeSpace -Context "ZIP (estimacion: paquete medido)" -RequiredOutputGB ($script:BuildSizeGB + 2 + $MinFreeSpaceGB) -RequiredRepoGB $MinFreeSpaceGB)
        Write-Host "  [BV] Creando ZIP (puede tardar): $zipPath" -ForegroundColor Yellow
        if (Test-Path -LiteralPath $zipPath -PathType Leaf) {
            Remove-Item -LiteralPath $zipPath -Force
        }
        Compress-Archive -Path (Join-Path $currentDir "*") -DestinationPath $zipPath -CompressionLevel Optimal
        $script:ZipSizeGB = [math]::Round((Get-Item -LiteralPath $zipPath).Length / 1GB, 3)
        Write-Host "  [BV] ZIP creado: $($script:ZipSizeGB) GB" -ForegroundColor Green
    }

    # ------------------------------------------------------------------
    Start-BVPhase 13 "Acceso directo al escritorio"
    if ($CreateDesktopShortcut) {
        $desktopDir = [System.Environment]::GetFolderPath("Desktop")
        $shortcutPath = Join-Path $desktopDir "BLACK VEIL - Development Beta.lnk"
        $exeTarget = Join-Path $currentDir "BlackVeil.exe"
        $shortcutOk = $false
        $shortcutDetail = ""
        try {
            $shell = New-Object -ComObject WScript.Shell
            if (Test-Path -LiteralPath $shortcutPath -PathType Leaf) {
                $existing = $shell.CreateShortcut($shortcutPath)
                if ([string]::Equals([string]$existing.TargetPath, $exeTarget, [System.StringComparison]::OrdinalIgnoreCase)) {
                    $existing.WorkingDirectory = Split-Path $exeTarget -Parent
                    $existing.Description = "BLACK VEIL - Development Beta"
                    $existing.Save()
                    $shortcutOk = $true
                    $shortcutDetail = "acceso existente actualizado"
                } else {
                    $shortcutDetail = "ya existe un acceso con ese nombre apuntando a otro destino; no se sobrescribe"
                }
            } else {
                $created = $shell.CreateShortcut($shortcutPath)
                $created.TargetPath = $exeTarget
                $created.WorkingDirectory = Split-Path $exeTarget -Parent
                $created.Description = "BLACK VEIL - Development Beta"
                $created.Save()
                $shortcutOk = $true
                $shortcutDetail = "creado (icono del ejecutable)"
            }
        } catch {
            $shortcutDetail = "error COM: $($_.Exception.Message)"
        }
        if ($shortcutOk) {
            Complete-BVPhase "OK" $shortcutDetail
        } else {
            $script:WarningCount++
            Complete-BVPhase "FAILED" $shortcutDetail
        }
    } else {
        Complete-BVPhase "SKIPPED" "no solicitado (-CreateDesktopShortcut)"
    }

    # ------------------------------------------------------------------
    Start-BVPhase 14 "Lanzamiento"
    $finalExe = Join-Path $currentDir "BlackVeil.exe"
    if ($Launch) {
        $psiLaunch = New-Object System.Diagnostics.ProcessStartInfo
        $psiLaunch.FileName = $finalExe
        $psiLaunch.WorkingDirectory = Split-Path $finalExe -Parent
        $psiLaunch.UseShellExecute = $false
        $launched = [System.Diagnostics.Process]::Start($psiLaunch)
        Complete-BVPhase "OK" ("lanzado pid={0}: {1}" -f $launched.Id, $finalExe)
    } else {
        Complete-BVPhase "SKIPPED" "no solicitado (-Launch); abre el juego desde el acceso directo o el ejecutable"
    }

    $finalResult = "PASS"
    if ($script:WarningCount -gt 0) { $finalResult = "PASS_WITH_WARNINGS" }
    Show-BetaSummary -Result $finalResult -ExePath $finalExe
    Write-Host ""
    Write-Host "Para jugar: $finalExe" -ForegroundColor Green
    Write-Host "Deberias ver el menu principal de BLACK VEIL (JUGAR abre el mapa incluido en esta build)."
    if ($finalResult -eq "PASS_WITH_WARNINGS") { exit 3 }
    exit 0
} catch {
    Write-Host ""
    Write-Host "ERROR INESPERADO: $($_.Exception.Message)" -ForegroundColor Red
    if ($script:RunId) {
        $script:StatePhases["FailedPhase"] = "Excepcion"
        Save-BetaState -FailedPhase "Excepcion"
        $unexpectedLogs = @($script:CurrentPhaseLogs)
        if ($script:ReportsDir) {
            $unexpectedLogs += @(Get-ChildItem -LiteralPath $script:ReportsDir -Filter "$($script:RunId)-*.log" -File -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName })
        }
        [void](Write-BetaDiagnostic -PhaseKey "Unexpected" -PhaseLabel "Error inesperado" -LogFiles $unexpectedLogs -NativeCodeText "UNAVAILABLE")
    }
    Show-BetaSummary -Result "FAIL" -ExePath "NONE"
    exit 1
}
