[CmdletBinding(DefaultParameterSetName = 'Toggle')]
param(
    [Parameter(ParameterSetName = 'Enable', Mandatory = $true)][switch]$Enable,
    [Parameter(ParameterSetName = 'Disable', Mandatory = $true)][switch]$Disable,
    [Parameter(ParameterSetName = 'Status', Mandatory = $true)][switch]$Status,
    [string]$Path,
    [switch]$Force
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Find-SteamVRSettings {
    $roots = New-Object System.Collections.Generic.List[string]
    foreach ($key in 'HKCU:\Software\Valve\Steam', 'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam', 'HKLM:\SOFTWARE\Valve\Steam') {
        $props = Get-ItemProperty -Path $key -ErrorAction SilentlyContinue
        if ($null -eq $props) { continue }
        foreach ($name in 'SteamPath', 'InstallPath') {
            if ($props.PSObject.Properties[$name]) { $roots.Add([string]$props.$name) }
        }
    }
    if (${env:ProgramFiles(x86)}) { $roots.Add((Join-Path ${env:ProgramFiles(x86)} 'Steam')) }
    foreach ($root in $roots) {
        $candidate = Join-Path ($root -replace '/', '\') 'config\steamvr.vrsettings'
        if (Test-Path -LiteralPath $candidate) { return (Resolve-Path -LiteralPath $candidate).Path }
    }
    throw 'steamvr.vrsettings not found. Run SteamVR once, or pass -Path <file>.'
}

function Get-Section($settings, [string]$name) {
    if (-not $settings.PSObject.Properties[$name]) {
        $settings | Add-Member -NotePropertyName $name -NotePropertyValue ([pscustomobject]@{})
    }
    return $settings.$name
}

function Set-Value($object, [string]$name, $value) {
    if ($object.PSObject.Properties[$name]) { $object.$name = $value }
    else { $object | Add-Member -NotePropertyName $name -NotePropertyValue $value }
}

function Get-Value($object, [string]$name) {
    if ($object.PSObject.Properties[$name]) { return @{ Present = $true; Value = $object.$name } }
    return @{ Present = $false; Value = $null }
}

function Restore-Value($object, [string]$name, $saved) {
    if ($saved.Present) { Set-Value $object $name $saved.Value }
    elseif ($object.PSObject.Properties[$name]) { $object.PSObject.Properties.Remove($name) }
}

function Test-NullDriverEnabled($settings) {
    if (-not $settings.PSObject.Properties['steamvr']) { return $false }
    $steamvr = $settings.steamvr
    $forced = Get-Value $steamvr 'forcedDriver'
    $multi = Get-Value $steamvr 'activateMultipleDrivers'
    return ($forced.Present -and $forced.Value -eq 'null' -and $multi.Present -and $multi.Value -eq $true)
}

function Write-Utf8NoBom([string]$target, [string]$text) {
    $temp = "$target.xroverlay.tmp"
    [System.IO.File]::WriteAllText($temp, $text, (New-Object System.Text.UTF8Encoding $false))
    Move-Item -LiteralPath $temp -Destination $target -Force
}

if (-not $Path) { $Path = Find-SteamVRSettings }
if (-not (Test-Path -LiteralPath $Path)) { throw "Settings file not found: $Path" }
$Path = (Resolve-Path -LiteralPath $Path).Path
$statePath = "$Path.xroverlay-state.json"

$raw = [System.IO.File]::ReadAllText($Path)
$settings = if ($raw.Trim().Length -eq 0) { [pscustomobject]@{} } else { $raw | ConvertFrom-Json }
$enabled = Test-NullDriverEnabled $settings

if ($PSCmdlet.ParameterSetName -eq 'Status') {
    $steamvr = Get-Section $settings 'steamvr'
    $nullDriver = Get-Section $settings 'driver_null'
    Write-Output "Settings: $Path"
    Write-Output ("Null driver mode: " + $(if ($enabled) { 'ENABLED' } else { 'disabled' }))
    Write-Output ("  steamvr.forcedDriver            = " + (Get-Value $steamvr 'forcedDriver').Value)
    Write-Output ("  steamvr.activateMultipleDrivers = " + (Get-Value $steamvr 'activateMultipleDrivers').Value)
    Write-Output ("  driver_null.enable              = " + (Get-Value $nullDriver 'enable').Value)
    return
}

$target = switch ($PSCmdlet.ParameterSetName) {
    'Enable' { $true }
    'Disable' { $false }
    default { -not $enabled }
}

if ($target -eq $enabled) {
    Write-Output ("Null driver mode already " + $(if ($enabled) { 'enabled' } else { 'disabled' }) + ": $Path")
    return
}

if (-not $Force) {
    $running = Get-Process -Name 'vrserver', 'vrmonitor' -ErrorAction SilentlyContinue
    if ($running) { throw 'SteamVR is running and rewrites steamvr.vrsettings on exit. Close SteamVR first, or pass -Force.' }
}

$steamvr = Get-Section $settings 'steamvr'
$nullDriver = Get-Section $settings 'driver_null'

if ($target) {
    $state = [ordered]@{
        forcedDriver            = Get-Value $steamvr 'forcedDriver'
        activateMultipleDrivers = Get-Value $steamvr 'activateMultipleDrivers'
        nullEnable              = Get-Value $nullDriver 'enable'
    }
    Write-Utf8NoBom $statePath ($state | ConvertTo-Json -Depth 8)
    Set-Value $steamvr 'forcedDriver' 'null'
    Set-Value $steamvr 'activateMultipleDrivers' $true
    Set-Value $nullDriver 'enable' $true
}
else {
    if (Test-Path -LiteralPath $statePath) {
        $saved = [System.IO.File]::ReadAllText($statePath) | ConvertFrom-Json
        Restore-Value $steamvr 'forcedDriver' @{ Present = [bool]$saved.forcedDriver.Present; Value = $saved.forcedDriver.Value }
        Restore-Value $steamvr 'activateMultipleDrivers' @{ Present = [bool]$saved.activateMultipleDrivers.Present; Value = $saved.activateMultipleDrivers.Value }
        Restore-Value $nullDriver 'enable' @{ Present = [bool]$saved.nullEnable.Present; Value = $saved.nullEnable.Value }
    }
    else {
        if ((Get-Value $steamvr 'forcedDriver').Value -eq 'null') { $steamvr.PSObject.Properties.Remove('forcedDriver') }
        Set-Value $nullDriver 'enable' $false
    }
    if (@($nullDriver.PSObject.Properties).Count -eq 0) { $settings.PSObject.Properties.Remove('driver_null') }
}

$backup = "$Path.{0:yyyyMMdd-HHmmss}.bak" -f (Get-Date)
Copy-Item -LiteralPath $Path -Destination $backup -Force
Write-Utf8NoBom $Path ($settings | ConvertTo-Json -Depth 64)
if (-not $target -and (Test-Path -LiteralPath $statePath)) { Remove-Item -LiteralPath $statePath -Force }

Write-Output ("Null driver mode " + $(if ($target) { 'ENABLED (forcedDriver=null, activateMultipleDrivers=true, driver_null.enable=true)' } else { 'disabled, previous values restored' }))
Write-Output "Settings: $Path"
Write-Output "Backup:   $backup"
Write-Output 'Restart SteamVR for the change to take effect.'
