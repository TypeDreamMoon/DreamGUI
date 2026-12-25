#Requires -Version 7.2
# Copyright 2026-Present TypeDreamMoon. All Rights Reserved.
<#
.SYNOPSIS
    Run both map-free world UI workloads in an already built DreamGUI test host.
.DESCRIPTION
    Each size has its own headless editor, automation report and log. The summary compares game thread
    work only. UI update + submission and two-ray queries are separate measurements. No scene is drawn.
.EXAMPLE
    pwsh -NoProfile -File Tools/Bench/bench_world_xr.ps1 -Panels '100,500,1000,3000' -Samples 60
.EXAMPLE
    pwsh -NoProfile -File Tools/Bench/bench_world_xr.ps1 -Project C:\Host\Host.uproject -Engine C:\UE_5.8 -Panels 100 -DryRun
#>
[CmdletBinding()]
param(
    [string]$Project = $env:DREAMGUI_TEST_PROJECT,
    [string]$Engine = $env:DREAMGUI_ENGINE,
    [string[]]$Panels = @('100','500','1000','3000'),
    [ValidateRange(1,600)][int]$Samples = 30,
    [ValidateRange(1,120)][int]$Warmup = 5,
    [ValidateRange(1,120)][int]$TimeoutMinutes = 15,
    [string]$Out,
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 3.0
. (Join-Path $PSScriptRoot '..\Tests\EditorHolders.ps1')

function Confirm-DreamWorldDistribution($Distribution, [int]$Size, [string]$Label) {
    if ($Distribution.samples.Count -ne $Size) { throw "$Label has an unexpected sample count." }
    $values = foreach ($value in $Distribution.samples) {
        if (($value -isnot [double] -and $value -isnot [long] -and $value -isnot [int]) -or
            -not [double]::IsFinite($value) -or $value -lt 0) { throw "$Label contains an invalid sample." }
        [double]$value
    }
    $sorted = @($values | Sort-Object)
    foreach ($percent in 50,95) {
        $expected = $sorted[[int][Math]::Ceiling($Size * $percent / 100.0) - 1]
        if ($Distribution."p$percent" -ne $expected) { throw "$Label p$percent disagrees with its samples." }
    }
}

function Confirm-DreamWorldReport($Report, [string]$Kind, [int]$Count, [int]$Measured, [int]$Settling) {
    if ($Report.panels -ne $Count -or $Report.samplesPerCase -ne $Measured -or
        $Report.warmupPerCase -ne $Settling -or $Report.includesSceneRendering -ne $false) {
        throw "$Kind report does not describe the requested workload."
    }
    $ray = $Kind -eq 'WorldRay'
    if ($ray -and ($Report.pointers -ne 2 -or $Report.identicalHits -ne $true)) {
        throw 'The ray report does not confirm identical hits on both pointers.'
    }
    $names = if ($ray) { 'Static','Moving','BulkMoving' } else { 'Static','Dynamic','Moving','Offscreen' }
    $flag = if ($ray) { 'indexEnabled' } else { 'lodEnabled' }
    if ($Report.cases.Count -ne 2 * $names.Count) { throw "$Kind report has an unexpected case count." }
    foreach ($name in $names) {
        foreach ($enabled in $false,$true) {
            $rows = @($Report.cases | Where-Object { $_.scenario -eq $name -and $_.$flag -is [bool] -and $_.$flag -eq $enabled })
            if ($rows.Count -ne 1) { throw "Expected exactly one $Kind $name $flag=$enabled case." }
            $row = $rows[0]
            $label = "$Kind $name $flag=$enabled"
            Confirm-DreamWorldDistribution $row.totalMs $Measured "$label totalMs"
            if ($ray) {
                Confirm-DreamWorldDistribution $row.candidateRoots $Measured "$label candidateRoots"
            } else {
                Confirm-DreamWorldDistribution $row.updateMs $Measured "$label updateMs"
                Confirm-DreamWorldDistribution $row.submitMs $Measured "$label submitMs"
                if ($row.getterCalls + $row.skippedPolls -ne $Count * $Measured) { throw "$label binding counts disagree." }
            }
        }
    }
}

function Confirm-DreamWorldRun([string]$Log, [string]$Index) {
    $text = Get-Content -LiteralPath $Log -Raw -Encoding utf8
    if ($text -match 'Fatal error!|Unhandled Exception:|Assertion failed:|Ensure condition failed:|No automation tests matched|LogPluginManager: Error:' -or
        $text -notmatch 'Automation Test Queue Empty 2 tests performed') {
        throw "Incomplete or unhealthy automation run. Check $Log"
    }
    $report = Get-Content -LiteralPath $Index -Raw -Encoding utf8 | ConvertFrom-Json
    if ($report.failed -ne 0 -or $report.tests.Count -ne 2) { throw "Unexpected automation results in $Index" }
    foreach ($path in 'DreamGUI.Performance.WorldLOD.ManagedPanelsReportUpdateCosts','DreamGUI.Performance.WorldRayWorkload') {
        $passed = @($report.tests | Where-Object { $_.fullTestPath -eq $path -and $_.state -eq 'Success' -and $_.errors -eq 0 })
        if ($passed.Count -ne 1) { throw "$path did not pass exactly once. Check $Index" }
    }
}

if (-not $Project -or -not $Engine) { throw 'Pass -Project and -Engine or set DREAMGUI_TEST_PROJECT and DREAMGUI_ENGINE.' }
$Project = (Get-Item -LiteralPath $Project).FullName
if ([IO.Path]::GetExtension($Project) -ne '.uproject') { throw 'The project must be a .uproject file.' }
$editor = (Get-Item -LiteralPath (Join-Path $Engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe')).FullName
$projectDir = Split-Path -Parent $Project
$perf = Join-Path $projectDir 'Saved\DreamGUITests\Perf'
if (-not $Out) { $Out = Join-Path $projectDir 'Saved\DreamGUIBench' }
$stamp = (Get-Date -Format 'yyyyMMdd-HHmmss') + '-' + [Guid]::NewGuid().ToString('N').Substring(0,8)
$session = Join-Path ($ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Out)) "WorldXR-$stamp"
$sizes = @($Panels -split ',' | ForEach-Object { $_.Trim() })
if (-not $sizes.Count -or @($sizes | Where-Object { $_ -notin '100','500','1000','3000' }).Count -or
    @($sizes | Sort-Object -Unique).Count -ne $sizes.Count) { throw 'Choose unique panel counts from 100,500,1000,3000.' }
$summary = [Collections.Generic.List[string]]::new()
$summary.Add('# World UI workload timings')
$summary.Add('')
$summary.Add("NullRHI, $Warmup warmup steps and $Samples timed steps per case. Game thread only.")
$summary.Add('WorldLOD times include update and submission. WorldRay times cover two queries. Roots are median candidate counts per pair.')
$summary.Add('')
$summary.Add('| Panels | Workload | Scenario | Enabled | P50 ms | P95 ms | Skipped polls | Roots |')
$summary.Add('| ---: | --- | --- | --- | ---: | ---: | ---: | ---: |')

foreach ($size in $sizes) {
    $run = Join-Path $session $size
    $log = Join-Path $run 'run.log'
    $automation = Join-Path $run 'Automation'
    $launch = @(
        ('"{0}"' -f $Project), '-unattended', '-nopause', '-NoSplash', '-NoSound', '-nullrhi',
        '-ExecCmds="Automation SetFilter Standard,Automation RunTests DreamGUI.Performance.WorldLOD+DreamGUI.Performance.WorldRayWorkload"',
        '-TestExit="Automation Test Queue Empty"', ('-ReportExportPath="{0}"' -f $automation), ('-abslog="{0}"' -f $log),
        ('-ShaderWorkingDir="{0}"' -f (Join-Path $projectDir 'Intermediate\ShaderWorkingDir')),
        "-DreamWorldPanels=$size", "-DreamWorldSamples=$Samples", "-DreamWorldWarmup=$Warmup"
    )
    if ($DryRun) {
        '"{0}" {1}' -f $editor, ($launch -join ' ')
        continue
    }
    $holders = Get-DreamGUIEditorHolders -UProject $Project
    if ($holders.Holders.Count) { throw "An editor is using $Project (PID $($holders.Holders -join ', '))." }
    if ($holders.Unchecked.Count) { Write-Warning "Could not inspect editor processes $($holders.Unchecked -join ', ')." }
    $null = New-Item -ItemType Directory -Path $run -Force
    $prior = @{}
    foreach ($kind in 'WorldLOD','WorldRay') {
        $source = Join-Path $perf "$kind-$size.json"
        if (Test-Path -LiteralPath $source) { $prior[$kind] = (Get-Item -LiteralPath $source).LastWriteTimeUtc }
    }
    Write-Host "Running $size panels. Log at $log"
    $started = [DateTime]::UtcNow
    $process = Start-Process -FilePath $editor -ArgumentList $launch -WorkingDirectory $projectDir -WindowStyle Hidden -PassThru
    try {
        $null = $process.Handle   # Keep the handle available to read ExitCode after the process exits.
        if (-not $process.WaitForExit($TimeoutMinutes * 60000)) { throw "Timed out after $TimeoutMinutes minutes. Check $log" }
        if ($process.ExitCode -ne 0) { throw "UE exited with code $($process.ExitCode). Check $log" }
    } finally {
        if (-not $process.HasExited) { $process.Kill($true); $process.WaitForExit() }
        $process.Dispose()
    }
    Confirm-DreamWorldRun $log (Join-Path $automation 'index.json')
    foreach ($kind in 'WorldLOD','WorldRay') {
        $source = Get-Item -LiteralPath (Join-Path $perf "$kind-$size.json")
        if ($source.LastWriteTimeUtc -lt $started -or $source.LastWriteTimeUtc -eq $prior[$kind]) {
            throw "Stale $kind output at $($source.FullName). Check $log"
        }
        $copy = Join-Path $run $source.Name
        Copy-Item -LiteralPath $source.FullName -Destination $copy
        $data = Get-Content -LiteralPath $copy -Raw -Encoding utf8 | ConvertFrom-Json
        Confirm-DreamWorldReport $data $kind ([int]$size) $Samples $Warmup
        foreach ($row in $data.cases) {
            $enabled, $skipped, $roots = if ($kind -eq 'WorldRay') {
                $row.indexEnabled, '-', $row.candidateRoots.p50
            } else {
                $row.lodEnabled, $row.skippedPolls, '-'
            }
            $line = '| {0} | {1} | {2} | {3} | {4:F4} | {5:F4} | {6} | {7} |' -f
                $size, $kind, $row.scenario, $enabled, $row.totalMs.p50, $row.totalMs.p95, $skipped, $roots
            $summary.Add($line)
            Write-Host $line
        }
    }
    # Keep a complete earlier size readable if a later editor fails.
    Set-Content -LiteralPath (Join-Path $session 'summary.md') -Value $summary -Encoding utf8
}
if (-not $DryRun) { Write-Host "Verified all workloads. Summary at $(Join-Path $session 'summary.md')" }
