#Requires -Version 7.2
# Copyright 2026-Present TypeDreamMoon. All Rights Reserved.
<#
.SYNOPSIS
    Validate a single-file development APK before installing the DreamGUI headset smoke scene.
.DESCRIPTION
    Runs the Android SDK manifest and signature readers locally. Does not access a device, install
    a package, grant permissions or read signing keys. Returns only the verified app identity,
    activity, payload size and file digest. A passing file check says nothing about tracking.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Apk,
    [string]$Package = 'com.typedreammoon.dreamguixr.smoke',
    [string]$Sdk = $env:ANDROID_HOME,
    [string]$JavaHome = $env:JAVA_HOME
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 3.0
if (!$Sdk -or !$JavaHome) { throw 'Set ANDROID_HOME and JAVA_HOME or pass -Sdk and -JavaHome.' }
$file = Get-Item -LiteralPath $Apk
if ($file.Extension -ne '.apk' -or $file.PSIsContainer) { throw 'Expected an APK file.' }
$tools = Get-ChildItem -LiteralPath (Join-Path $Sdk 'build-tools') -Directory |
    Where-Object { $_.Name -match '^\d+\.\d+\.\d+$' -and (Test-Path -LiteralPath (Join-Path $_.FullName 'aapt.exe')) } |
    Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1
if (!$tools) { throw 'Install Android SDK build-tools before running this check.' }
$aapt = Join-Path $tools.FullName 'aapt.exe'
$signer = Join-Path $tools.FullName 'lib\apksigner.jar'
& (Join-Path $JavaHome 'bin\java.exe') -jar $signer verify $file.FullName
$code = $LASTEXITCODE
if ($code -ne 0) { throw "APK signature validation failed ($code)." }
$badging = & $aapt dump badging $file.FullName
$code = $LASTEXITCODE
if ($code -ne 0) { throw "Unreadable APK ($code)." }
$app = [regex]::Match(($badging -join ' '), "package: name='([^']+)'").Groups[1].Value
$activity = [regex]::Match(($badging -join ' '), "launchable-activity: name='([^']+)'").Groups[1].Value
if ($app -cne $Package -or !$activity) { throw "Expected $Package with a launch activity. Found $app." }
$tree = & $aapt dump xmltree $file.FullName AndroidManifest.xml
$code = $LASTEXITCODE
if ($code -ne 0) { throw "Manifest parse failed ($code)." }
$manifest = $tree -join [Environment]::NewLine
foreach ($required in 'android.hardware.vr.headtracking','com.oculus.intent.category.VR','com.oculus.supportedDevices') {
    if (!$manifest.Contains($required)) { throw "Missing XR declaration $required." }
}
$archive = [IO.Compression.ZipFile]::OpenRead($file.FullName)
try {
    foreach ($name in 'lib/arm64-v8a/libUnreal.so','lib/arm64-v8a/libopenxr_loader.so') {
        $entry = $archive.GetEntry($name)
        if (!$entry -or !$entry.Length) { throw "Missing arm64 payload $name." }
    }
    $data = @($archive.Entries | Where-Object { $_.FullName -match '^assets/.+\.(obb(\.png)?|pak|ucas)$' -and $_.Length -gt 0 })
    if (!$data.Count) { throw 'Missing in-package game content. Use the single-APK profile.' }
    $contentBytes = ($data | Measure-Object -Property Length -Sum).Sum
} finally { $archive.Dispose() }
[pscustomobject]@{
    Package = $app
    Activity = $activity
    Bytes = $file.Length
    ContentBytes = $contentBytes
    SHA256 = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
    Path = $file.FullName
}
