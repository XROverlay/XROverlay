param([Parameter(Mandatory = $true)][string]$Script)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$failures = 0
function Check([bool]$condition, [string]$message) {
    if ($condition) { Write-Output "[ PASS ] $message" }
    else { Write-Output "[ FAIL ] $message"; $script:failures++ }
}

$work = Join-Path ([System.IO.Path]::GetTempPath()) ("xroverlay-nulldriver-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work | Out-Null
try {
    $settingsPath = Join-Path $work 'steamvr.vrsettings'
    $original = @'
{
   "dashboard" : { "enableDashboard" : true },
   "driver_driver4vr" : { "enable" : true },
   "steamvr" : {
      "activateMultipleDrivers" : false,
      "supersampleScale" : 1.5
   }
}
'@
    [System.IO.File]::WriteAllText($settingsPath, $original, (New-Object System.Text.UTF8Encoding $false))

    & $Script -Path $settingsPath -Enable -Force | Out-Null
    $s = [System.IO.File]::ReadAllText($settingsPath) | ConvertFrom-Json
    Check ($s.steamvr.forcedDriver -eq 'null') 'enable sets steamvr.forcedDriver = null'
    Check ($s.steamvr.activateMultipleDrivers -eq $true) 'enable sets steamvr.activateMultipleDrivers = true'
    Check ($s.driver_null.enable -eq $true) 'enable sets driver_null.enable = true'
    Check ($s.steamvr.supersampleScale -eq 1.5) 'enable preserves unrelated steamvr settings'
    Check ($s.driver_driver4vr.enable -eq $true) 'enable preserves Driver4VR settings'
    Check (@(Get-ChildItem -LiteralPath $work -Filter '*.bak').Count -ge 1) 'enable writes a backup'
    Check (Test-Path -LiteralPath "$settingsPath.xroverlay-state.json") 'enable records previous values'
    $bytes = [System.IO.File]::ReadAllBytes($settingsPath)
    Check (-not ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF)) 'output is UTF-8 without BOM'

    $status = (& $Script -Path $settingsPath -Status) -join "`n"
    Check ($status -match 'ENABLED') 'status reports enabled'

    $again = (& $Script -Path $settingsPath -Enable -Force) -join "`n"
    Check ($again -match 'already enabled') 'enable is idempotent'

    & $Script -Path $settingsPath -Force | Out-Null
    $s = [System.IO.File]::ReadAllText($settingsPath) | ConvertFrom-Json
    Check (-not $s.steamvr.PSObject.Properties['forcedDriver']) 'toggle off removes forcedDriver'
    Check ($s.steamvr.activateMultipleDrivers -eq $false) 'toggle off restores activateMultipleDrivers'
    Check (-not $s.PSObject.Properties['driver_null']) 'toggle off removes driver_null section it added'
    Check (-not (Test-Path -LiteralPath "$settingsPath.xroverlay-state.json")) 'toggle off clears saved state'

    & $Script -Path $settingsPath -Force | Out-Null
    $s = [System.IO.File]::ReadAllText($settingsPath) | ConvertFrom-Json
    Check ($s.steamvr.forcedDriver -eq 'null') 'toggle on from disabled enables'

    & $Script -Path $settingsPath -Disable -Force | Out-Null
    $status = (& $Script -Path $settingsPath -Status) -join "`n"
    Check ($status -match 'disabled') 'disable then status reports disabled'

    $threw = $false
    try { & $Script -Path (Join-Path $work 'missing.vrsettings') -Status | Out-Null } catch { $threw = $true }
    Check $threw 'missing settings file is an error'
}
finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}

Write-Output "$failures failure(s)"
if ($failures -ne 0) { exit 1 }
exit 0
