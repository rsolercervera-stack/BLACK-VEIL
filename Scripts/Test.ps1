#Requires -Version 5.1
<#
.SYNOPSIS
    Ejecuta las pruebas de BLACK VEIL: validador estatico + Automation Tests de Unreal.
.DESCRIPTION
    Delega en Tools\Testing\RunTests.ps1 (existente): primero el validador estatico Python
    (no necesita editor) y despues, si el editor compilado existe, la bateria de Automation
    ("BLACK VEIL.*"). Distingue "editor ausente" de "prueba fallida".
.EXAMPLE
    .\Scripts\Test.ps1                 # estatico + Unreal (si hay editor)
    .\Scripts\Test.ps1 -StaticOnly     # solo el validador estatico
#>
param(
    [string]$EngineRoot = "",
    [switch]$StaticOnly
)
$ErrorActionPreference = "Stop"

$repoRoot = Split-Path $PSScriptRoot -Parent
$runner = Join-Path $repoRoot "Tools\Testing\RunTests.ps1"
if (-not (Test-Path $runner)) { throw "Falta Tools\Testing\RunTests.ps1" }

Write-Host "== BLACK VEIL Test ==" -ForegroundColor Cyan
if ($StaticOnly) {
    & $runner -EngineRoot $EngineRoot -SkipUnrealTests
} else {
    & $runner -EngineRoot $EngineRoot
}
Write-Host "== Fin Test exit=$LASTEXITCODE ==" -ForegroundColor Cyan
exit $LASTEXITCODE
