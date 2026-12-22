#Requires -Version 5.1
<# 
.SYNOPSIS
    BLACK VEIL - Comprueba el ordenador de desarrollo (Windows).
.DESCRIPTION
    Verifica SO, motor Unreal Engine, Visual Studio/MSVC, Windows SDK, Git,
    Git LFS y espacio en disco. No instala nada y no pide administrador.
    Devuelve codigo 1 si falta el motor o el compilador C++.
#>
param(
    [string]$EngineRoot = ""
)
$ErrorActionPreference = "Stop"

function Write-Check {
    param([string]$Name, [string]$Status, [string]$Detail)
    $color = "Green"
    if ($Status -eq "FALTA") { $color = "Red" }
    elseif ($Status -eq "AVISO") { $color = "Yellow" }
    Write-Host ("[{0}] {1} - {2}" -f $Status, $Name, $Detail) -ForegroundColor $color
}

function Find-EngineRoot {
    param([string]$Requested)
    if ($Requested -and (Test-Path (Join-Path $Requested "Engine\Build\BatchFiles\Build.bat"))) {
        return $Requested
    }
    if ($env:UE_ROOT -and (Test-Path (Join-Path $env:UE_ROOT "Engine\Build\BatchFiles\Build.bat"))) {
        return $env:UE_ROOT
    }
    if ($env:UNREAL_ENGINE_ROOT -and (Test-Path (Join-Path $env:UNREAL_ENGINE_ROOT "Engine\Build\BatchFiles\Build.bat"))) {
        return $env:UNREAL_ENGINE_ROOT
    }
    $candidates = @(
        "C:\Program Files\Epic Games\UE_5.6",
        "C:\Program Files\Epic Games\UE_5.5",
        "C:\Program Files\Epic Games\UE_5.4",
        "C:\Program Files\Epic Games\UE_5.3"
    )
    foreach ($candidate in $candidates) {
        if (Test-Path (Join-Path $candidate "Engine\Build\BatchFiles\Build.bat")) {
            return $candidate
        }
    }
    foreach ($version in @("5.6", "5.5", "5.4", "5.3")) {
        $key = "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$version"
        if (Test-Path $key) {
            $installed = (Get-ItemProperty -Path $key -ErrorAction SilentlyContinue).InstalledDirectory
            if ($installed -and (Test-Path (Join-Path $installed "Engine\Build\BatchFiles\Build.bat"))) {
                return $installed
            }
        }
    }
    return ""
}

$repoRoot = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$criticalMissing = $false

Write-Host ""
Write-Host "=== BLACK VEIL - Comprobacion del entorno ===" -ForegroundColor Cyan
Write-Host "Repositorio: $repoRoot"

# Sistema operativo
$os = Get-CimInstance Win32_OperatingSystem -ErrorAction SilentlyContinue
if ($os) {
    Write-Check "Windows" "OK" ("{0} (build {1})" -f $os.Caption, $os.BuildNumber)
} else {
    Write-Check "Windows" "AVISO" "No se pudo leer el SO con CIM; se continua."
}

# Unreal Engine
$foundEngine = Find-EngineRoot -Requested $EngineRoot
if ($foundEngine) {
    $versionFile = Join-Path $foundEngine "Engine\Build\Build.version"
    $versionText = "version desconocida"
    if (Test-Path $versionFile) {
        try { $v = Get-Content $versionFile -Raw | ConvertFrom-Json; $versionText = "$($v.MajorVersion).$($v.MinorVersion).$($v.PatchVersion)" } catch { }
    }
    Write-Check "Unreal Engine" "OK" ("$foundEngine (motor $versionText). Proyecto configurado para 5.4: si tu motor es otro, ajusta EngineAssociation en BlackVeil.uproject.")
} else {
    Write-Check "Unreal Engine" "FALTA" "No se encontro UE 5.x. Instala Unreal Engine 5.4 (recomendado) desde Epic Games Launcher o pasa -EngineRoot <ruta>."
    $criticalMissing = $true
}

# Visual Studio / MSVC via vswhere
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsPath = ""
if (Test-Path $vswhere) {
    $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null | Select-Object -First 1
}
if ($vsPath -and (Test-Path $vsPath)) {
    Write-Check "Visual Studio + MSVC" "OK" $vsPath
} else {
    Write-Check "Visual Studio + MSVC" "FALTA" "Instala Visual Studio 2022 Community con la carga 'Desarrollo de escritorio con C++'."
    $criticalMissing = $true
}

# Windows SDK
$sdkRoot = Join-Path ${env:ProgramFiles(x86)} "Windows Kits\10\Lib"
if (Test-Path $sdkRoot) {
    $sdks = Get-ChildItem $sdkRoot -Directory -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Name
    if ($sdks) {
        Write-Check "Windows SDK" "OK" ($sdks -join ", ")
    } else {
        Write-Check "Windows SDK" "AVISO" "Carpeta SDK presente pero sin versiones."
    }
} else {
    Write-Check "Windows SDK" "FALTA" "Instala un Windows 10/11 SDK desde el instalador de Visual Studio."
    $criticalMissing = $true
}

# Git / Git LFS
$git = Get-Command git -ErrorAction SilentlyContinue
if ($git) { Write-Check "Git" "OK" $git.Source } else { Write-Check "Git" "FALTA" "Instala Git para Windows."; $criticalMissing = $true }
$lfs = Get-Command git-lfs -ErrorAction SilentlyContinue
if ($lfs) { Write-Check "Git LFS" "OK" $lfs.Source } else { Write-Check "Git LFS" "AVISO" "Git LFS no esta en PATH. No bloquea la compilacion; sera necesario antes de subir binarios grandes." }

# Espacio en disco de la unidad del repo
try {
    $drive = (Get-Item $repoRoot).PSDrive
    $free = Get-PSDrive $drive.Name
    $freeGb = [Math]::Round($free.Free / 1GB, 1)
    if ($freeGb -lt 25) {
        Write-Check "Espacio en disco" "AVISO" "Solo ${freeGb} GB libres en la unidad ${drive}. UE + VS + intermediarios necesitan decenas de GB."
    } else {
        Write-Check "Espacio en disco" "OK" "${freeGb} GB libres."
    }
} catch {
    Write-Check "Espacio en disco" "AVISO" "No se pudo medir el espacio libre."
}

Write-Host ""
if ($criticalMissing) {
    Write-Host "RESULTADO: faltan componentes criticos (arriba). No se puede compilar todavia." -ForegroundColor Red
    exit 1
}
Write-Host "RESULTADO: entorno listo para generar proyectos y compilar." -ForegroundColor Green
exit 0
