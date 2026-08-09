<#
.SYNOPSIS
    Runs short, repeatable Trussline performance captures on a physical phone.

.DESCRIPTION
    Generates each scenario from the exact LOW/MEDIUM/HIGH test configuration,
    deploys only that configuration, starts the app, allows a short settling
    period, and invokes capture-performance.ps1. This is deliberately a bounded
    rebaseline, not a thermal soak.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Serial,

    [ValidateRange(5, 120)]
    [int]$DurationSeconds = 12,

    [ValidateRange(5, 120)]
    [int]$SettleSeconds = 12,

    [ValidateSet('low-terrain', 'low-daf', 'low-agora', 'low-water',
                 'low-daf-2', 'low-daf-4', 'medium-daf', 'high-daf',
                 'high-envmap-2', 'high-envmap-3', 'high-videocam-20',
                 'high-balanced', 'low-relief', 'low-heavy-relief',
                 'medium-heavy-relief', 'low-prop-grid')]
    [string[]]$Scenario = @('low-terrain', 'low-daf', 'low-agora', 'low-water',
                            'low-daf-2', 'low-daf-4', 'medium-daf', 'high-daf'),

    [string]$OutputRoot
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$adb = (Get-Command adb -ErrorAction Stop).Source
$deploy = Join-Path $repoRoot 'android\deploy-android.ps1'
$capture = Join-Path $PSScriptRoot 'capture-performance.ps1'
$package = 'org.trussline.game'
$activity = 'org.trussline.game.TrusslineActivity'

if ([string]::IsNullOrWhiteSpace($OutputRoot)) {
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $OutputRoot = Join-Path $repoRoot "docs\evidence\performance-matrix\$stamp"
}
New-Item -ItemType Directory -Path $OutputRoot -Force | Out-Null

$scenarioDefinitions = [ordered]@{
    'low-terrain' = @{
        Base = 'quality-low-RoR.cfg'
        Overrides = @{
            diag_preset_vehicle = ''
            diag_preset_vehicle_count = '1'
            diag_preset_veh_enter = 'false'
            diag_vehicle_auto_drive = '0'
        }
        Description = 'LOW, dry Simple2, terrain and character only'
    }
    'low-daf' = @{
        Base = 'quality-low-RoR.cfg'
        Overrides = @{ diag_preset_vehicle_count = '1' }
        Description = 'LOW, dry Simple2, one Daf semi'
    }
    'low-agora' = @{
        Base = 'quality-low-RoR.cfg'
        Overrides = @{
            diag_preset_vehicle = '95bbUID-agoral.truck'
            diag_preset_vehicle_count = '1'
        }
        Description = 'LOW, dry Simple2, one Agora long bus'
    }
    'low-water' = @{
        Base = 'quality-low-RoR.cfg'
        Overrides = @{
            diag_preset_terrain = 'simple2_w.terrn2'
            diag_preset_vehicle_count = '1'
        }
        Description = 'LOW, water Simple2, one Daf semi'
    }
    'low-relief' = @{
        Base = 'quality-low-RoR.cfg'
        Overrides = @{
            diag_preset_terrain = 'trussline-relief.terrn2'
            diag_preset_vehicle_count = '1'
        }
        Description = 'LOW, generated non-flat diagnostic relief, one Daf semi'
    }
    'low-heavy-relief' = @{
        Base = 'quality-low-RoR.cfg'
        Overrides = @{
            diag_preset_terrain = 'trussline-heavy-relief.terrn2'
            diag_preset_vehicle_count = '1'
        }
        Description = 'LOW, 16-bit heavy relief with three blended layers, one Daf semi'
    }
    'low-prop-grid' = @{
        Base = 'quality-low-RoR.cfg'
        Overrides = @{
            diag_preset_terrain = 'trussline-prop-grid.terrn2'
            diag_preset_vehicle_count = '1'
            diag_overdraw_stats = 'true'
        }
        Description = 'LOW, flat deterministic render-only prop grid, one Daf semi and batch probe'
    }
    'low-daf-2' = @{
        Base = 'quality-low-RoR.cfg'
        Overrides = @{ diag_preset_vehicle_count = '2' }
        Description = 'LOW, dry Simple2, two Daf semis'
    }
    'low-daf-4' = @{
        Base = 'quality-low-RoR.cfg'
        Overrides = @{ diag_preset_vehicle_count = '4' }
        Description = 'LOW, dry Simple2, four Daf semis'
    }
    'medium-daf' = @{
        Base = 'quality-medium-RoR.cfg'
        Overrides = @{ diag_preset_vehicle_count = '1' }
        Description = 'MEDIUM, dry Simple2, one Daf semi and one PSSM cascade'
    }
    'medium-heavy-relief' = @{
        Base = 'quality-medium-RoR.cfg'
        Overrides = @{
            diag_preset_terrain = 'trussline-shadowed-heavy-relief.terrn2'
            diag_preset_vehicle_count = '1'
        }
        Description = 'MEDIUM, 16-bit heavy relief with two blended layers, one Daf semi and one PSSM cascade'
    }
    'high-daf' = @{
        Base = 'quality-high-RoR.cfg'
        Overrides = @{ diag_preset_vehicle_count = '1' }
        Description = 'HIGH, dry Simple2, one Daf semi, two PSSM cascades and reflections'
    }
    'high-envmap-2' = @{
        Base = 'quality-high-RoR.cfg'
        Overrides = @{
            diag_preset_vehicle_count = '1'
            gfx_envmap_interval = '2'
        }
        Description = 'HIGH A/B: reflections retained, one cubemap face every two frames'
    }
    'high-envmap-3' = @{
        Base = 'quality-high-RoR.cfg'
        Overrides = @{
            diag_preset_vehicle_count = '1'
            gfx_envmap_interval = '3'
        }
        Description = 'HIGH A/B: reflections retained, one cubemap face every three frames'
    }
    'high-videocam-20' = @{
        Base = 'quality-high-RoR.cfg'
        Overrides = @{
            diag_preset_vehicle_count = '1'
            gfx_videocam_fps = '20'
        }
        Description = 'HIGH A/B: full-size mirror/camera targets retained at 20 fps'
    }
    'high-balanced' = @{
        Base = 'quality-high-RoR.cfg'
        Overrides = @{
            diag_preset_vehicle_count = '1'
            gfx_envmap_interval = '2'
            gfx_videocam_fps = '20'
        }
        Description = 'HIGH candidate: full-size cameras at 20 fps and reflections every two frames'
    }
}

function New-ScenarioConfig {
    param(
        [Parameter(Mandatory = $true)][string]$BasePath,
        [Parameter(Mandatory = $true)][hashtable]$Overrides,
        [Parameter(Mandatory = $true)][string]$Destination
    )

    $remaining = @{}
    foreach ($key in $Overrides.Keys) { $remaining[$key] = [string]$Overrides[$key] }
    $output = foreach ($line in Get-Content -LiteralPath $BasePath) {
        if ($line -match '^\s*([A-Za-z0-9_]+)\s*=') {
            $key = $Matches[1]
            if ($remaining.ContainsKey($key)) {
                $replacement = "$key=$($remaining[$key])"
                $remaining.Remove($key)
                $replacement
                continue
            }
        }
        $line
    }
    foreach ($key in ($remaining.Keys | Sort-Object)) {
        $output += "$key=$($remaining[$key])"
    }
    $output | Set-Content -LiteralPath $Destination -Encoding ascii
}

$deviceState = (& $adb -s $Serial get-state 2>&1 | Out-String).Trim()
if ($deviceState -ne 'device') { throw "ADB device '$Serial' is not online." }
if ((& $adb -s $Serial shell getprop ro.kernel.qemu | Out-String).Trim() -eq '1') {
    throw 'The performance matrix must run on physical hardware (D-013).'
}

$metadataPath = Join-Path $OutputRoot 'matrix.json'
$previousMetadata = if (Test-Path -LiteralPath $metadataPath) {
    Get-Content -LiteralPath $metadataPath -Raw | ConvertFrom-Json
} else {
    $null
}
$combinedScenarios = @($Scenario)
if ($null -ne $previousMetadata) {
    $combinedScenarios = @($previousMetadata.scenarios) + $combinedScenarios | Select-Object -Unique
}
$matrixMetadata = [ordered]@{
    started_at_local = if ($null -ne $previousMetadata) { $previousMetadata.started_at_local } else { (Get-Date).ToString('o') }
    last_resumed_at_local = (Get-Date).ToString('o')
    serial = $Serial
    duration_seconds = if ($null -ne $previousMetadata) { $previousMetadata.duration_seconds } else { $DurationSeconds }
    settle_seconds = if ($null -ne $previousMetadata) { $previousMetadata.settle_seconds } else { $SettleSeconds }
    last_duration_seconds = $DurationSeconds
    last_settle_seconds = $SettleSeconds
    scenarios = @($combinedScenarios)
    interpretation = 'Short comparative rebaseline only; this is not thermal-soak evidence.'
}
$matrixMetadata | ConvertTo-Json | Set-Content -LiteralPath $metadataPath -Encoding utf8

foreach ($scenarioName in $Scenario) {
    $definition = $scenarioDefinitions[$scenarioName]
    $scenarioSettleSeconds = $SettleSeconds
    if ($scenarioName.StartsWith('high-', [StringComparison]::OrdinalIgnoreCase) -and $scenarioSettleSeconds -lt 20) {
        $scenarioSettleSeconds = 20
        Write-Host "HIGH gate warm-up raised from $SettleSeconds to 20 seconds." -ForegroundColor Yellow
    }
    $scenarioRoot = Join-Path $OutputRoot $scenarioName
    New-Item -ItemType Directory -Path $scenarioRoot -Force | Out-Null
    $configPath = Join-Path $scenarioRoot 'RoR.cfg'
    New-ScenarioConfig `
        -BasePath (Join-Path $PSScriptRoot $definition.Base) `
        -Overrides $definition.Overrides `
        -Destination $configPath

    @(
        "# $scenarioName"
        ''
        $definition.Description
        ''
        "Bounded capture: $DurationSeconds seconds after a $scenarioSettleSeconds second settling period."
    ) | Set-Content -LiteralPath (Join-Path $scenarioRoot 'SCENARIO.md') -Encoding utf8

    [ordered]@{
        scenario = $scenarioName
        prepared_at_local = (Get-Date).ToString('o')
        duration_seconds = $DurationSeconds
        settle_seconds = $scenarioSettleSeconds
        base_config = $definition.Base
        config_sha256 = (Get-FileHash -LiteralPath $configPath -Algorithm SHA256).Hash.ToLowerInvariant()
        description = $definition.Description
    } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $scenarioRoot 'scenario.json') -Encoding utf8

    Write-Host "`n=== ${scenarioName}: $($definition.Description) ===" -ForegroundColor Cyan
    & $deploy -Serial $Serial -SkipApk -SkipContent -Config $configPath
    if ($LASTEXITCODE -ne 0) { throw "Configuration deploy failed for '$scenarioName'." }

    & $adb -s $Serial shell am force-stop $package | Out-Null
    & $adb -s $Serial logcat -c
    if ($LASTEXITCODE -ne 0) { throw "Could not clear logcat for '$scenarioName'." }
    & $adb -s $Serial shell am start -W -n "$package/$activity" | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Launch failed for '$scenarioName'." }
    Start-Sleep -Seconds $scenarioSettleSeconds

    $appPid = (& $adb -s $Serial shell pidof $package | Out-String).Trim()
    if ([string]::IsNullOrWhiteSpace($appPid)) {
        throw "The app exited during the settling period for '$scenarioName'."
    }

    (& $adb -s $Serial logcat -d -v threadtime -s `
        'Trussline:V' 'Trussline/stdio:V' 'AndroidRuntime:E' 'DEBUG:V' '*:S') |
        Set-Content -LiteralPath (Join-Path $scenarioRoot 'startup.logcat.txt') -Encoding utf8

    & $capture -Serial $Serial -DurationSeconds $DurationSeconds -OutputRoot $scenarioRoot
    if ($LASTEXITCODE -ne 0) { throw "Capture failed for '$scenarioName'." }
    & $adb -s $Serial shell am force-stop $package | Out-Null
}

Write-Host "`nPerformance matrix complete: $OutputRoot" -ForegroundColor Green
