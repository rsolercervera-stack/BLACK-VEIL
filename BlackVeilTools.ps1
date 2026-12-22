#Requires -Version 5.1
<# .SYNOPSIS Lanzador interactivo de herramientas de BLACK VEIL. #>
param([string]$EngineRoot = "")
$ErrorActionPreference = "Stop"

$repoRoot = $PSScriptRoot

function Invoke-ToolScript {
    param([string]$RelativePath, [string[]]$Arguments = @())
    $fullPath = Join-Path $repoRoot $RelativePath
    if (-not (Test-Path $fullPath)) {
        Write-Host "No existe la herramienta: $fullPath" -ForegroundColor Red
        return
    }
    Write-Host ""
    Write-Host "=== $RelativePath ===" -ForegroundColor Cyan
    $toolThrew = $false
    try {
        if ($Arguments.Count -gt 0) {
            & $fullPath @Arguments
        } else {
            & $fullPath
        }
    } catch {
        $toolThrew = $true
        Write-Host "La herramienta termino con un error: $($_.Exception.Message)" -ForegroundColor Red
    }
    if (-not $toolThrew -and $null -ne $LASTEXITCODE -and $LASTEXITCODE -ne 0) {
        Write-Host "La herramienta termino con codigo $LASTEXITCODE (revisa su salida arriba)." -ForegroundColor Yellow
    }
    Write-Host ""
    Read-Host "Pulsa Enter para volver al menu"
}

while ($true) {
    Clear-Host
    Write-Host "==================================================" -ForegroundColor Cyan
    Write-Host "  BLACK VEIL - Herramientas de desarrollo" -ForegroundColor Cyan
    Write-Host "==================================================" -ForegroundColor Cyan
    Write-Host " 1. Comprobar ordenador"
    Write-Host " 2. Preparar proyecto (comprobar + generar archivos VS)"
    Write-Host " 3. Generar archivos de Visual Studio"
    Write-Host " 4. Compilar editor"
    Write-Host " 5. Generar laboratorio (contenido prototipo)"
    Write-Host " 6. Abrir Unreal Engine (con este proyecto)"
    Write-Host " 7. Ejecutar pruebas"
    Write-Host " 8. Compilar juego (Development)"
    Write-Host " 9. Empaquetar para Windows (Development)"
    Write-Host " 0. Salir"
    Write-Host ""
    $choice = Read-Host "Elige una opcion"

    $engineArgs = @()
    if ($EngineRoot) { $engineArgs = @("-EngineRoot", $EngineRoot) }

    switch ($choice) {
        "1" { Invoke-ToolScript "Tools\Setup\CheckEnvironment.ps1" $engineArgs }
        "2" { Invoke-ToolScript "Tools\Setup\SetupProject.ps1" $engineArgs }
        "3" { Invoke-ToolScript "Tools\Build\GenerateProjectFiles.ps1" $engineArgs }
        "4" { Invoke-ToolScript "Tools\Build\BuildEditor.ps1" $engineArgs }
        "5" { Invoke-ToolScript "Tools\Editor\GeneratePrototypeContent.ps1" $engineArgs }
        "6" {
            $uproject = Join-Path $repoRoot "BlackVeil.uproject"
            $foundEngine = ""
            $paths = @($EngineRoot, $env:UE_ROOT, $env:UNREAL_ENGINE_ROOT,
                "C:\Program Files\Epic Games\UE_5.6", "C:\Program Files\Epic Games\UE_5.5",
                "C:\Program Files\Epic Games\UE_5.4", "C:\Program Files\Epic Games\UE_5.3") | Where-Object { $_ }
            foreach ($candidate in $paths) {
                if (Test-Path (Join-Path $candidate "Engine\Binaries\Win64\UnrealEditor.exe")) { $foundEngine = $candidate; break }
            }
            if ($foundEngine) {
                Write-Host "Abriendo Unreal Editor con BlackVeil.uproject..."
                $editorExePath = Join-Path $foundEngine "Engine\Binaries\Win64\UnrealEditor.exe"
try {
    $menuInfo = New-Object System.Diagnostics.ProcessStartInfo
    $menuInfo.FileName = $editorExePath
    $menuInfo.Arguments = '"' + $uproject + '"'
    $menuInfo.UseShellExecute = $true
    $menuProc = [System.Diagnostics.Process]::Start($menuInfo)
    Write-Host "Unreal Editor lanzado (pid $($menuProc.Id))."
} catch {
    Write-Host "No se pudo lanzar Unreal Editor: $($_.Exception.Message)" -ForegroundColor Red
    Read-Host "Pulsa Enter para volver al menu"
}
            } else {
                Write-Host "No se encontro UnrealEditor.exe. Instala UE 5.4 o ejecuta con -EngineRoot <ruta>." -ForegroundColor Red
                Read-Host "Pulsa Enter para volver al menu"
            }
        }
        "7" { Invoke-ToolScript "Tools\Testing\RunTests.ps1" $engineArgs }
        "8" { Invoke-ToolScript "Tools\Build\BuildGame.ps1" $engineArgs }
        "9" { Invoke-ToolScript "Tools\Packaging\PackageWindows.ps1" $engineArgs }
        "0" { break }
        default {
            Write-Host "Opcion no valida."
            Start-Sleep -Seconds 1
        }
    }
    if ($choice -eq "0") { break }
}
