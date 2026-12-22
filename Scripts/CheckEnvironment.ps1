#Requires -Version 5.1
<#
.SYNOPSIS
    Comprueba el entorno de desarrollo UE 5.4.4 en este PC (solo lectura, no modifica nada).
.DESCRIPTION
    Verifica: instalacion de UE 5.4.x (y su version exacta desde Build.version), Visual Studio
    2022 con herramientas C++, Windows SDK, Git, Git LFS, GPU y driver, RAM total y espacio
    libre en la unidad del repo. Salida: tabla OK/AVISO/FALLO. Codigo de salida 1 si hay FALLO.
    En AtlasOS algunos servicios pueden estar desactivados: el script lo reporta, no los toca.
.EXAMPLE
    .\Scripts\CheckEnvironment.ps1
#>
$ErrorActionPreference = "Continue"

$results = @()
function Add-Check([string]$Name, [string]$Status, [string]$Detail) {
    $script:results += [pscustomobject]@{ Comprobacion = $Name; Estado = $Status; Detalle = $Detail }
}

$repoRoot = Split-Path $PSScriptRoot -Parent

# --- Unreal Engine 5.4 ---
$engineCandidates = @()
if ($env:UE_ROOT) { $engineCandidates += $env:UE_ROOT }
$engineCandidates += @(
    "C:\Program Files\Epic Games\UE_5.4",
    "C:\Program Files\Epic Games\UE_5.3",
    "C:\Program Files\Epic Games\UE_5.5",
    "C:\Program Files\Epic Games\UE_5.6"
)
$engineFound = $null
foreach ($c in $engineCandidates) {
    if ($c -and (Test-Path (Join-Path $c "Engine\Build\BatchFiles\Build.bat"))) { $engineFound = $c; break }
}
if ($engineFound) {
    $verFile = Join-Path $engineFound "Engine\Build\Build.version"
    $verTxt = ""
    if (Test-Path $verFile) {
        try {
            $j = Get-Content $verFile -Raw | ConvertFrom-Json
            $verTxt = "UE $($j.MajorVersion).$($j.MinorVersion).$($j.PatchVersion) (changelist $($j.Changelist))"
        } catch { $verTxt = "Build.version ilegible" }
    }
    if ($engineFound -match "UE_5\.4$") {
        Add-Check "Unreal Engine" "OK" "$engineFound — $verTxt"
    } else {
        Add-Check "Unreal Engine" "AVISO" "$engineFound — $verTxt (el proyecto esta fijado a 5.4.x; instala 5.4.4 o revisa ENGINE_VERSION.md)"
    }
} else {
    Add-Check "Unreal Engine" "FALLO" "Sin UE 5.4.x en rutas conocidas. Instala UE 5.4.4 (Epic Games Launcher) o define UE_ROOT."
}

# --- Visual Studio 2022 + MSVC ---
$vsBase = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022"
$msvcFound = $false
if (Test-Path $vsBase) {
    $msvcFound = [bool](Get-ChildItem $vsBase -Directory -ErrorAction SilentlyContinue |
        Where-Object { Test-Path (Join-Path $_.FullName "VC\Tools\MSVC") } | Select-Object -First 1)
}
if ($msvcFound) {
    Add-Check "Visual Studio 2022 (C++)" "OK" "VS2022 con herramientas MSVC detectadas en $vsBase"
} else {
    Add-Check "Visual Studio 2022 (C++)" "FALLO" "Instala VS2022 Community con la carga 'Desarrollo de escritorio con C++'."
}

# --- Windows SDK ---
$sdkDir = "${env:ProgramFiles(x86)}\Windows Kits\10\Include"
if (Test-Path $sdkDir) {
    $sdks = (Get-ChildItem $sdkDir -Directory -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Name) -join ", "
    Add-Check "Windows 10/11 SDK" "OK" "SDKs: $sdks"
} else {
    Add-Check "Windows 10/11 SDK" "FALLO" "Sin Windows Kits\10\Include. Instalalo con el instalador de VS2022."
}

# --- Git / Git LFS ---
try {
    $gitV = (& git --version 2>$null)
    if ($gitV) { Add-Check "Git" "OK" $gitV } else { Add-Check "Git" "FALLO" "git no responde en PATH." }
} catch { Add-Check "Git" "FALLO" "git no encontrado en PATH." }

try {
    $lfsV = (& git lfs version 2>$null)
    if ($lfsV) { Add-Check "Git LFS" "OK" $lfsV } else { Add-Check "Git LFS" "FALLO" "Instala Git LFS y ejecuta 'git lfs install' (los .uasset viajan por LFS)." }
} catch { Add-Check "Git LFS" "FALLO" "Instala Git LFS y ejecuta 'git lfs install' (los .uasset viajan por LFS)." }

# --- GPU + driver ---
try {
    $gpu = Get-CimInstance Win32_VideoController -ErrorAction Stop | Select-Object -First 1
    Add-Check "GPU" "OK" "$($gpu.Name) | driver $($gpu.DriverVersion)"
} catch { Add-Check "GPU" "AVISO" "No se pudo leer Win32_VideoController (permiso/servicio): $($_.Exception.Message)" }

# --- RAM ---
try {
    $ramGB = [math]::Round((Get-CimInstance Win32_ComputerSystem -ErrorAction Stop).TotalPhysicalMemory / 1GB, 1)
    Add-Check "RAM total" "OK" "$ramGB GB"
} catch { Add-Check "RAM total" "AVISO" "No legible: $($_.Exception.Message)" }

# --- Disco libre en la unidad del repo ---
try {
    $drive = (Get-Item $repoRoot).PSDrive.Name
    $freeGB = [math]::Round((Get-PSDrive $drive).Free / 1GB, 1)
    $st = if ($freeGB -ge 40) { "OK" } else { "AVISO" }
    Add-Check "Espacio libre ($drive`:)" $st "$freeGB GB libres (UE + DDC + paquetes necesitan decenas de GB)"
} catch { Add-Check "Espacio libre" "AVISO" "No legible: $($_.Exception.Message)" }

# --- PowerShell ---
Add-Check "PowerShell" "OK" "$($PSVersionTable.PSVersion) (Desktop $($PSVersionTable.PSEdition))"

# --- Salida ---
Write-Host ""
Write-Host "== BLACK VEIL - comprobacion de entorno (UE 5.4.4) ==" -ForegroundColor Cyan
foreach ($r in $results) {
    $color = switch ($r.Estado) { "OK" { "Green" } "AVISO" { "Yellow" } default { "Red" } }
    Write-Host ("[{0,-5}] {1,-28} {2}" -f $r.Estado, $r.Comprobacion, $r.Detalle) -ForegroundColor $color
}
$fails = @($results | Where-Object { $_.Estado -eq "FALLO" }).Count
$warns = @($results | Where-Object { $_.Estado -eq "AVISO" }).Count
Write-Host ""
Write-Host "Resumen: $fails FALLO(s), $warns AVISO(s). Repo: $repoRoot" -ForegroundColor Cyan
if ($fails -gt 0) { exit 1 } else { exit 0 }
