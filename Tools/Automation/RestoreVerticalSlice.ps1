#Requires -Version 5.1
<#
.SYNOPSIS
  Restaura Content\BlackVeil y Config desde una copia de seguridad creada
  por SetupVerticalSlice.ps1 (%LOCALAPPDATA%\BlackVeilBackups\<fecha>).
  Acotado a los archivos del manifiesto de la copia; verifica SHA256.
  Se niega a actuar con el editor abierto.
.EXAMPLE
  .\Tools\Automation\RestoreVerticalSlice.ps1
.EXAMPLE
  .\Tools\Automation\RestoreVerticalSlice.ps1 -BackupPath "$env:LOCALAPPDATA\BlackVeilBackups\20261220-220000"
#>
param(
    [string]$ProjectRoot = "",
    [string]$BackupPath = ""
)
$ErrorActionPreference = "Stop"

Import-Module (Join-Path $PSScriptRoot "BVVerticalSlice.Common.psm1") -Force

$root = Get-BVProjectRoot -Requested $ProjectRoot

$running = Test-BVEditorRunning
if ($running.Count -gt 0) {
    Write-Host "[BV] Unreal Editor esta abierto ($($running -join ', ')). Cierralo antes de restaurar." -ForegroundColor Red
    exit 3
}

if (-not $BackupPath) {
    $base = Join-Path $env:LOCALAPPDATA "BlackVeilBackups"
    $latest = Get-ChildItem -LiteralPath $base -Directory -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending | Select-Object -First 1
    if (-not $latest) {
        Write-Host "[BV] No hay copias en $base. Ejecuta primero SetupVerticalSlice.ps1." -ForegroundColor Red
        exit 12
    }
    $BackupPath = $latest.FullName
}

Write-Host "=== BLACK VEIL - Restaurar copia ===" -ForegroundColor Cyan
Write-Host "Copia:   $BackupPath"
Write-Host "Destino: $root"
$result = Restore-BVBackup -ProjectRoot $root -BackupDir $BackupPath
Write-Host "Restaurados: $($result.restored) archivos; discrepancias de hash/faltantes: $($result.mismatches)"
if ($result.mismatches -gt 0) {
    Write-Host "[BV] Revisa la coherencia con git status antes de abrir el editor." -ForegroundColor Yellow
    exit 14
}
Write-Host "Restauracion completada y verificada por SHA256." -ForegroundColor Green
exit 0
