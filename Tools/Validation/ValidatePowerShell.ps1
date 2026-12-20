#Requires -Version 5.1
<#
.SYNOPSIS
  Valida la sintaxis de TODOS los scripts PowerShell versionados del
  proyecto con el parser REAL de Windows PowerShell 5.1
  ([System.Management.Automation.Language.Parser]::ParseFile).
  Es independiente del modulo central de automatizacion: detecta errores
  incluso cuando BVVerticalSlice.Common.psm1 no puede importarse.
  No modifica el proyecto; no requiere Unreal Engine.
  Por cada error imprime POWERSHELL_SYNTAX_ERROR con file/line/column/id/
  message y el fragmento de la linea. Cierre: POWERSHELL_SYNTAX ... RESULT=.
  Con -SummaryFile escribe ademas un resumen Markdown (para el job summary
  de GitHub Actions). Exit 0 = sin errores. Exit 1 = hay errores, una
  excepcion de parseo, o no se encontro ningun script.
.EXAMPLE
  powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Validation\ValidatePowerShell.ps1
#>
param(
    [string]$ProjectRoot = "",
    [string]$SummaryFile = ""
)
$ErrorActionPreference = "Continue"

$script:summaryLines = @()
$script:errorCount = 0
$script:filesChecked = 0
$script:fatalText = ""

function Write-BVSyntaxSummary {
    param([string]$ResultText)
    $header = "## PowerShell 5.1 syntax check: $ResultText"
    $body = @(
        $header,
        "",
        "- Files checked: $($script:filesChecked)",
        "- Parse errors: $($script:errorCount)",
        "- PowerShell: $($PSVersionTable.PSVersion)"
    )
    if ($script:fatalText) { $body += "- Fatal: $($script:fatalText)" }
    $body += ""
    $body += $script:summaryLines
    $text = ($body -join "`n")
    Write-Host ("POWERSHELL_SYNTAX files={0} errors={1} RESULT={2}" -f $script:filesChecked, $script:errorCount, $ResultText)
    if ($SummaryFile) {
        try { Add-Content -LiteralPath $SummaryFile -Value $text -Encoding UTF8 -ErrorAction Stop } catch { }
    }
}

try {
    if ($ProjectRoot) {
        $root = (Resolve-Path -LiteralPath $ProjectRoot).Path
    } else {
        $root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..\..")).Path
    }

    Write-Host "[BV_SYNTAX] PowerShell $($PSVersionTable.PSVersion) | Raiz: $root"

    $allFiles = @(Get-ChildItem -LiteralPath $root -Recurse -File -ErrorAction SilentlyContinue |
        Where-Object {
            $_.Extension -in @(".ps1", ".psm1", ".psd1") -and
            $_.FullName -notmatch '[\\/]\.git[\\/]'
        } |
        Sort-Object FullName)
    $script:filesChecked = $allFiles.Count

    foreach ($file in $allFiles) {
        $tokens = $null
        $parseErrors = $null
        $parseThrew = $null
        try {
            $null = [System.Management.Automation.Language.Parser]::ParseFile(
                $file.FullName, [ref]$tokens, [ref]$parseErrors)
        } catch {
            $parseThrew = $_.Exception.Message
        }
        if ($null -ne $parseThrew) {
            $script:errorCount += 1
            $script:summaryLines += ("- ERROR {0} :: ParseFile exception: {1}" -f $file.FullName, $parseThrew)
            Write-Host ("POWERSHELL_SYNTAX_ERROR file={0} line=0 column=0 id=ParseException message={1}" -f $file.FullName, $parseThrew) -ForegroundColor Red
            continue
        }
        $currentErrors = @($parseErrors | Where-Object { $null -ne $_ })
        if ($currentErrors.Count -gt 0) {
            $fileLines = @()
            try { $fileLines = @(Get-Content -LiteralPath $file.FullName -ErrorAction Stop) } catch { $fileLines = @() }
            foreach ($parseError in $currentErrors) {
                $script:errorCount += 1
                $lineNo = [int]$parseError.Extent.StartLineNumber
                $colNo = [int]$parseError.Extent.StartColumnNumber
                $snippet = ""
                if ($lineNo -ge 1 -and $lineNo -le $fileLines.Count) {
                    $snippet = ([string]$fileLines[$lineNo - 1]).Trim()
                    if ($snippet.Length -gt 160) { $snippet = $snippet.Substring(0, 160) + "..." }
                }
                Write-Host ("POWERSHELL_SYNTAX_ERROR file={0} line={1} column={2} id={3} message={4}" -f $file.FullName, $lineNo, $colNo, $parseError.ErrorId, $parseError.Message) -ForegroundColor Red
                if ($snippet) { Write-Host ("  > {0}" -f $snippet) -ForegroundColor DarkRed }
                $script:summaryLines += ("- ERROR {0}:{1}:{2} [{3}] {4}" -f $file.FullName, $lineNo, $colNo, $parseError.ErrorId, $parseError.Message)
                if ($snippet) { $script:summaryLines += ("  - ``{0}``" -f $snippet) }
            }
        }
    }

    $resultText = "OK"
    if ($script:errorCount -gt 0 -or $script:filesChecked -eq 0) {
        $resultText = "FAIL"
        if ($script:filesChecked -eq 0) {
            $script:fatalText = "No se encontro ningun script .ps1/.psm1/.psd1 bajo $root"
        }
    }
    Write-BVSyntaxSummary -ResultText $resultText
    if ($resultText -eq "OK") { exit 0 }
    exit 1
} catch {
    $script:fatalText = $_.Exception.Message
    Write-BVSyntaxSummary -ResultText "FAIL"
    exit 1
}
