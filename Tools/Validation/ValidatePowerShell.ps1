#Requires -Version 5.1
<#
.SYNOPSIS
  Valida la sintaxis de TODOS los scripts PowerShell versionados del
  proyecto con el parser REAL de Windows PowerShell 5.1
  ([System.Management.Automation.Language.Parser]::ParseFile).
  Es independiente del modulo central de automatizacion: detecta errores
  incluso cuando BVVerticalSlice.Common.psm1 no puede importarse.
  No modifica ningun archivo; no requiere Unreal Engine.
  Por cada error imprime POWERSHELL_SYNTAX_ERROR con file/line/column/id/
  message y el fragmento de la linea. Cierre: POWERSHELL_SYNTAX ... RESULT=.
  Exit 0 = sin errores. Exit 1 = hay errores (o no se encontro scripts).
.EXAMPLE
  powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Validation\ValidatePowerShell.ps1
#>
param(
    [string]$ProjectRoot = ""
)
$ErrorActionPreference = "Continue"

if ($ProjectRoot) {
    $root = (Resolve-Path -LiteralPath $ProjectRoot).Path
} else {
    $root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..\..")).Path
}

Write-Host "[BV_SYNTAX] PowerShell $($PSVersionTable.PSVersion) | Raiz: $root"

$allFiles = @(Get-ChildItem -LiteralPath $root -Recurse -File -Include *.ps1, *.psm1, *.psd1 -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -notmatch '[\\/]\.git[\\/]' } |
    Sort-Object FullName)

$errorCount = 0
foreach ($file in $allFiles) {
    $tokens = $null
    $parseErrors = $null
    $null = [System.Management.Automation.Language.Parser]::ParseFile($file.FullName, [ref]$tokens, [ref]$parseErrors)
    if ($null -ne $parseErrors -and @($parseErrors).Count -gt 0) {
        $fileLines = @()
        try { $fileLines = @(Get-Content -LiteralPath $file.FullName -ErrorAction Stop) } catch { $fileLines = @() }
        foreach ($parseError in @($parseErrors)) {
            $errorCount += 1
            $lineNo = [int]$parseError.Extent.StartLineNumber
            $colNo = [int]$parseError.Extent.StartColumnNumber
            $snippet = ""
            if ($lineNo -ge 1 -and $lineNo -le $fileLines.Count) {
                $snippet = ([string]$fileLines[$lineNo - 1]).Trim()
                if ($snippet.Length -gt 160) { $snippet = $snippet.Substring(0, 160) + "..." }
            }
            Write-Host ("POWERSHELL_SYNTAX_ERROR file={0} line={1} column={2} id={3} message={4}" -f $file.FullName, $lineNo, $colNo, $parseError.ErrorId, $parseError.Message) -ForegroundColor Red
            if ($snippet) { Write-Host ("  > {0}" -f $snippet) -ForegroundColor DarkRed }
        }
    }
}

$resultText = "OK"
if ($errorCount -gt 0 -or $allFiles.Count -eq 0) { $resultText = "FAIL" }
Write-Host ("POWERSHELL_SYNTAX files={0} errors={1} RESULT={2}" -f $allFiles.Count, $errorCount, $resultText)
if ($resultText -eq "OK") { exit 0 }
exit 1
