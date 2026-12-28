#Requires -Version 7.0
<#
.SYNOPSIS
    Regenerates the diagnostics JSON an agent reads first.

.DESCRIPTION
    Writes one thing, none of it by hand:

    Docs/diagnostics/codes.json
        Every live DUInnnn as data: code, name, severity, stage, title, meaning, fix and doc (the code's
        anchor on the documentation site). It is read from the "Every code" table of
        Docs/diagnostics/index.md (code, name, severity, meaning) and its families table (the stage); the
        fix of a layout code comes from the table in .skill/dream-gui-diagnose/SKILL.md. Before writing, the
        run checks that the table, Docs/diagnostics/codes.md and EDreamUIDiagnosticCode
        (Source/DreamGUI/Public/Text/DreamUIDiagnostics.h) list the same codes, and that each family's count
        is right: a code added to one and not the others stops it. Retired codes are left out.
        DreamMCP lists the file as a reference document and the documentation site publishes it.

    The cheat sheet is a regular manual page (Docs/authoring/cheatsheet.md); .skill/build-reference.ps1
    copies it into .skill/reference/cheatsheet.md.

    Run it after changing a diagnostic. -Check writes nothing and exits 1 when the JSON is out of
    date; CI runs it that way.

.EXAMPLE
    ./gen-knowledge.ps1

.EXAMPLE
    ./gen-knowledge.ps1 -Check
#>
[CmdletBinding()]
param(
    # Report drift and exit non-zero instead of writing.
    [switch]$Check
)

$ErrorActionPreference = 'Stop'

$plugin = 'DreamGUI'
$prefix = 'DUI'

# ---------------------------------------------------------------- shared

$pluginRoot = Split-Path -Parent $PSScriptRoot
$docsRoot = Join-Path $pluginRoot 'Docs'
$diagnosticsRoot = Join-Path $docsRoot 'diagnostics'

function Convert-ToLf([string]$Text) { $Text -replace "`r`n", "`n" }

function Read-Text([string]$Path) { Convert-ToLf ([System.IO.File]::ReadAllText($Path)) }

$drift = [System.Collections.Generic.List[string]]::new()

function Write-Output-File {
    <#
        Compares with line endings normalized and writes in the ending the existing file has (LF for a new
        one), so a checkout with either ending is not drift forever.
    #>
    param([string]$Path, [string]$Text)
    $label = [System.IO.Path]::GetRelativePath($pluginRoot, $Path) -replace '\\', '/'
    $lf = Convert-ToLf $Text
    $existing = if (Test-Path -LiteralPath $Path) { [System.IO.File]::ReadAllText($Path) } else { $null }
    if ($null -ne $existing -and (Convert-ToLf $existing) -ceq $lf) { return }
    $drift.Add($label)
    if ($Check) { return }
    $eol = if ($null -ne $existing -and $existing.Contains("`r`n")) { "`r`n" } else { "`n" }
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Path) | Out-Null
    [System.IO.File]::WriteAllText($Path, ($lf -replace "`n", $eol), [System.Text.UTF8Encoding]::new($false))
    Write-Host "  wrote $label" -ForegroundColor Gray
}

function Get-Cells([string]$Row) {
    # A Markdown table row's cells, with `\|` kept inside a cell.
    $inner = $Row.Trim() -replace '^\|', '' -replace '\|$', ''
    return @([regex]::Split($inner, '(?<!\\)\|') | ForEach-Object { $_.Trim() -replace '\\\|', '|' })
}

# ---------------------------------------------------------------- diagnostics

$index = Read-Text (Join-Path $diagnosticsRoot 'index.md')

$stages = [System.Collections.Generic.List[object]]::new()
$stageOf = @{}
$declaredCount = @{}
foreach ($m in [regex]::Matches($index, '(?m)^\| \[(DUI(\d)xxx)\]\((\S+?)\) \|.*$')) {
    $cells = Get-Cells $m.Value
    $stages.Add([ordered]@{ range = $m.Groups[1].Value; title = $cells[1]; meaning = $cells[2]; doc = $m.Groups[3].Value })
    $stageOf[$m.Groups[2].Value] = $cells[1]
    $declaredCount[$m.Groups[2].Value] = [int]$cells[3]
}
if ($stages.Count -eq 0) { throw 'Docs/diagnostics/index.md: no families table.' }

# Fixes the diagnose skill gives, by code: | DUI8001 off the screen | cause | fix |
$skillFix = @{}
$skill = Read-Text (Join-Path $PSScriptRoot 'dream-gui-diagnose/SKILL.md')
foreach ($m in [regex]::Matches($skill, '(?m)^\| (DUI\d{4})\b[^|]*\|.*$')) {
    $cells = Get-Cells $m.Value
    if ($cells.Count -ge 3) { $skillFix[$m.Groups[1].Value] = @{ cause = $cells[1]; fix = $cells[2] } }
}

$entries = [ordered]@{}
$tableCodes = [System.Collections.Generic.List[string]]::new()
foreach ($m in [regex]::Matches($index, '(?m)^\| \[(DUI(\d)\d{3})\]\((\S+?)\) \|.*$')) {
    $cells = Get-Cells $m.Value
    $code = $m.Groups[1].Value
    $tableCodes.Add($code)
    $name = $cells[1].Trim('`')
    if ($name -like '*_Retired') { continue }
    $meaning = $cells[3]
    $title = ($meaning -split '(?<=[.;:])\s', 2)[0].TrimEnd(';', ':')
    # A fifth column, Fix, when the table has one, wins over the diagnose skill's.
    $fix = if ($cells.Count -ge 5 -and $cells[4]) { $cells[4] } else { $null }
    if ($skillFix.ContainsKey($code)) {
        $meaning = "$meaning Most often: $($skillFix[$code].cause)."
        if (-not $fix) { $fix = $skillFix[$code].fix }
    }
    $entries[$code] = [ordered]@{
        code     = $code
        name     = $name
        severity = $cells[2]
        stage    = $stageOf[$m.Groups[2].Value]
        title    = $title
        meaning  = $meaning
        fix      = $fix
        doc      = $m.Groups[3].Value
    }
}

# The table, codes.md and the enum have to agree, and so do the family counts.
$enumText = Read-Text (Join-Path $pluginRoot 'Source/DreamGUI/Public/Text/DreamUIDiagnostics.h')
$enumCodes = @([regex]::Matches($enumText, '(?m)^\s+\w+ = (\d{4}),?') | ForEach-Object { "DUI$($_.Groups[1].Value)" } | Sort-Object -Unique)
$codesMd = @([regex]::Matches((Read-Text (Join-Path $diagnosticsRoot 'codes.md')), '(?m)^\| (DUI\d{4}) \|') | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
$table = @($tableCodes | Sort-Object -Unique)
$problems = @()
foreach ($pair in @(@('EDreamUIDiagnosticCode', $enumCodes), @('Docs/diagnostics/codes.md', $codesMd))) {
    $missing = @($pair[1] | Where-Object { $_ -notin $table })
    $extra = @($table | Where-Object { $_ -notin $pair[1] })
    if ($missing) { $problems += "in $($pair[0]) but not in the table of Docs/diagnostics/index.md: $($missing -join ', ')" }
    if ($extra) { $problems += "in the table of Docs/diagnostics/index.md but not in $($pair[0]): $($extra -join ', ')" }
}
foreach ($digit in $declaredCount.Keys) {
    $actual = @($table | Where-Object { $_.Substring(3, 1) -eq $digit }).Count
    if ($actual -ne $declaredCount[$digit]) { $problems += "Docs/diagnostics/index.md says DUI${digit}xxx has $($declaredCount[$digit]) code(s); the table has $actual" }
}
if ($problems) {
    $problems | ForEach-Object { Write-Host "  $_" -ForegroundColor Red }
    Write-Host 'The diagnostic codes disagree; add the code everywhere (AGENTS.md, Rules).' -ForegroundColor Red
    exit 1
}

$document = [ordered]@{
    schema      = 1
    plugin      = $plugin
    prefix      = $prefix
    description = 'Every DUI diagnostic DreamGUI can report. name is the EDreamUIDiagnosticCode entry; title is the first sentence of meaning, which is the documentation''s; fix is given where the documentation has one (the layout codes); doc is the code on the documentation site.'
    generatedBy = '.skill/gen-knowledge.ps1 from Docs/diagnostics/index.md and .skill/dream-gui-diagnose/SKILL.md'
    stages      = $stages
    codes       = @($entries.Values)
}
$json = ($document | ConvertTo-Json -Depth 6) + "`n"
Write-Output-File -Path (Join-Path $diagnosticsRoot 'codes.json') -Text $json
Write-Host "Found $($entries.Count) live diagnostic code(s)." -ForegroundColor DarkGray

# ---------------------------------------------------------------- verdict

if ($Check) {
    if ($drift.Count) {
        Write-Host ''
        Write-Host "knowledge files are out of date: $($drift -join ', ')" -ForegroundColor Red
        Write-Host 'Run .skill/gen-knowledge.ps1 and commit the result.' -ForegroundColor Red
        exit 1
    }
    Write-Host 'knowledge files are up to date.' -ForegroundColor Green
}
exit 0
