<#
.SYNOPSIS
    Evaluates physical-device performance matrices against the locked tier gates.

.DESCRIPTION
    Reads one or more run-performance-matrix.ps1 output directories, queries the
    retained Perfetto traces, verifies process survival and fault logs, and checks
    GPU-family breadth. By default an incomplete or failed gate exits non-zero so
    this script can guard the start of multiplayer work. -AllowIncomplete produces
    a report without changing that gate state.
#>
[CmdletBinding()]
param(
    [string[]]$EvidenceRoot,

    [string]$PolicyPath,

    [string]$OutputPath,

    [switch]$AllowIncomplete
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
if ([string]::IsNullOrWhiteSpace($PolicyPath)) {
    $PolicyPath = Join-Path $PSScriptRoot 'performance-gates.json'
}
$PolicyPath = (Resolve-Path -LiteralPath $PolicyPath).Path
$policy = Get-Content -LiteralPath $PolicyPath -Raw | ConvertFrom-Json
$summarySql = Join-Path $PSScriptRoot 'performance-summary.sql'

if ($null -eq $EvidenceRoot -or $EvidenceRoot.Count -eq 0) {
    $matrixParent = Join-Path $repoRoot 'docs\evidence\performance-matrix'
    $latest = Get-ChildItem -LiteralPath $matrixParent -Directory |
        Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'matrix.json') } |
        Sort-Object Name -Descending |
        Select-Object -First 1
    if ($null -eq $latest) { throw "No performance matrix exists under '$matrixParent'." }
    $EvidenceRoot = @($latest.FullName)
}

$traceProcessorCommand = Get-Command trace_processor_shell -ErrorAction SilentlyContinue
if ($null -ne $traceProcessorCommand) {
    $traceProcessor = $traceProcessorCommand.Source
} else {
    $perfettoRoot = Join-Path $env:USERPROFILE '.local\share\perfetto\prebuilts'
    $traceProcessor = Get-ChildItem -LiteralPath $perfettoRoot -Filter 'trace_processor_shell*.exe' -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending |
        Select-Object -First 1 -ExpandProperty FullName
}
if ([string]::IsNullOrWhiteSpace($traceProcessor)) {
    throw 'trace_processor_shell was not found. Install or run the Perfetto trace processor first.'
}

function Convert-ToDouble {
    param([object]$Value)
    if ($null -eq $Value -or [string]$Value -eq '[NULL]' -or [string]::IsNullOrWhiteSpace([string]$Value)) {
        return $null
    }
    return [double]::Parse([string]$Value, [Globalization.CultureInfo]::InvariantCulture)
}

function Convert-ToReportPath {
    param([string]$Path)
    $absolutePath = [IO.Path]::GetFullPath($Path)
    $rootPrefix = $script:repoRoot.TrimEnd('\') + '\'
    if ($absolutePath.StartsWith($rootPrefix, [StringComparison]::OrdinalIgnoreCase)) {
        return $absolutePath.Substring($rootPrefix.Length).Replace('\', '/')
    }
    return $absolutePath
}

function Get-LastRegexValue {
    param(
        [string]$Text,
        [string]$Pattern
    )
    $matches = [regex]::Matches($Text, $Pattern, [Text.RegularExpressions.RegexOptions]::Multiline)
    if ($matches.Count -eq 0) { return $null }
    return $matches[$matches.Count - 1].Groups[1].Value.Trim()
}

function Invoke-TraceSummary {
    param([string]$TracePath)

    $startInfo = New-Object System.Diagnostics.ProcessStartInfo
    $startInfo.FileName = $script:traceProcessor
    $startInfo.Arguments = 'query -f "{0}" "{1}"' -f $script:summarySql.Replace('"', '\"'), $TracePath.Replace('"', '\"')
    $startInfo.UseShellExecute = $false
    $startInfo.CreateNoWindow = $true
    $startInfo.RedirectStandardOutput = $true
    $startInfo.RedirectStandardError = $true
    $process = New-Object System.Diagnostics.Process
    $process.StartInfo = $startInfo
    if (-not $process.Start()) { throw "Could not start trace processor for '$TracePath'." }
    $stdout = $process.StandardOutput.ReadToEnd()
    $stderr = $process.StandardError.ReadToEnd()
    $process.WaitForExit()
    if ($process.ExitCode -ne 0) {
        throw "Trace query failed for '$TracePath': $stderr"
    }
    return @($stdout -split "`r?`n" | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
}

function Get-RequiredConfig {
    param([string]$ScenarioName)
    if ($ScenarioName.StartsWith('low-', [StringComparison]::OrdinalIgnoreCase)) { return $script:policy.low.required_config }
    if ($ScenarioName.StartsWith('medium-', [StringComparison]::OrdinalIgnoreCase)) { return $script:policy.medium.required_config }
    if ($ScenarioName.StartsWith('high-', [StringComparison]::OrdinalIgnoreCase)) { return $script:policy.high.required_config }
    return $null
}

function Get-ConfigValues {
    param([string]$ConfigPath)
    $values = @{}
    foreach ($line in Get-Content -LiteralPath $ConfigPath) {
        if ($line -match '^\s*([^;#][^=]*?)\s*=\s*(.*)$') {
            $values[$Matches[1].Trim()] = $Matches[2].Trim()
        }
    }
    return $values
}

function Get-MatrixIdentity {
    param([string]$MatrixRoot)

    $matrixMetadata = Get-Content -LiteralPath (Join-Path $MatrixRoot 'matrix.json') -Raw | ConvertFrom-Json
    $capture = Get-ChildItem -LiteralPath $MatrixRoot -Filter 'metadata.json' -File -Recurse |
        Sort-Object FullName |
        Select-Object -First 1
    if ($null -eq $capture) { throw "No capture metadata found in '$MatrixRoot'." }
    $captureMetadata = Get-Content -LiteralPath $capture.FullName -Raw | ConvertFrom-Json
    $propertiesPath = Join-Path $capture.Directory.FullName 'device-properties.txt'
    $properties = if (Test-Path -LiteralPath $propertiesPath) {
        Get-Content -LiteralPath $propertiesPath -Raw
    } else {
        ''
    }
    $allStartupLogs = Get-ChildItem -LiteralPath $MatrixRoot -Filter 'startup.logcat.txt' -File -Recurse
    $startupText = ($allStartupLogs | ForEach-Object { Get-Content -LiteralPath $_.FullName -Raw }) -join "`n"

    $deviceName = Get-LastRegexValue -Text $startupText -Pattern 'Device Name:\s*([^\r\n]+)'
    $vendorId = Get-LastRegexValue -Text $startupText -Pattern '\[Vulkan\] Vendor ID:\s*([^\s\r\n]+)'
    $model = Get-LastRegexValue -Text $properties -Pattern '^\[ro\.product\.model\]:\s*\[([^\]]+)\]'
    $qemu = Get-LastRegexValue -Text $properties -Pattern '^\[ro\.kernel\.qemu\]:\s*\[([^\]]+)\]'
    $bootQemu = Get-LastRegexValue -Text $properties -Pattern '^\[ro\.boot\.qemu\]:\s*\[([^\]]+)\]'
    $hardware = Get-LastRegexValue -Text $properties -Pattern '^\[ro\.hardware\]:\s*\[([^\]]+)\]'
    $productName = Get-LastRegexValue -Text $properties -Pattern '^\[ro\.product\.name\]:\s*\[([^\]]+)\]'
    $isSoftware = ($deviceName -match '(?i)swiftshader|llvmpipe|software')
    $isEmulatorIdentity = ($qemu -eq '1' -or $bootQemu -eq '1' -or
        $hardware -match '(?i)ranchu|goldfish|cutf_cvm' -or
        $model -match '(?i)sdk_gphone|android sdk built for' -or
        $productName -match '(?i)sdk_gphone|emu')
    $isPhysical = (-not $isEmulatorIdentity -and -not $isSoftware)
    $gpuFamily = if (-not [string]::IsNullOrWhiteSpace($vendorId) -and -not [string]::IsNullOrWhiteSpace($deviceName)) {
        "$vendorId|$deviceName"
    } else {
        $null
    }

    [pscustomobject]@{
        root = Convert-ToReportPath -Path $MatrixRoot
        serial = [string]$captureMetadata.serial
        model = $model
        product_name = $productName
        hardware = $hardware
        gpu_vendor_id = $vendorId
        gpu_device_name = $deviceName
        gpu_family = $gpuFamily
        physical = $isPhysical
        matrix_settle_seconds = [int]$matrixMetadata.settle_seconds
    }
}

function Get-ScenarioMeasurement {
    param(
        [string]$MatrixRoot,
        [string]$ScenarioName,
        [object]$Identity
    )

    $scenarioRoot = Join-Path $MatrixRoot $ScenarioName
    if (-not (Test-Path -LiteralPath $scenarioRoot -PathType Container)) { return $null }
    $captureDir = Get-ChildItem -LiteralPath $scenarioRoot -Directory |
        Where-Object {
            Test-Path -LiteralPath (Join-Path $_.FullName 'metadata.json')
        } |
        Sort-Object Name -Descending |
        Select-Object -First 1
    if ($null -eq $captureDir) { return $null }

    $metadata = Get-Content -LiteralPath (Join-Path $captureDir.FullName 'metadata.json') -Raw | ConvertFrom-Json
    $scenarioMetadataPath = Join-Path $scenarioRoot 'scenario.json'
    $settleSeconds = if (Test-Path -LiteralPath $scenarioMetadataPath) {
        [int](Get-Content -LiteralPath $scenarioMetadataPath -Raw | ConvertFrom-Json).settle_seconds
    } else {
        [int]$Identity.matrix_settle_seconds
    }
    $configPath = Join-Path $scenarioRoot 'RoR.cfg'
    $requiredConfig = Get-RequiredConfig -ScenarioName $ScenarioName
    $configReasons = @()
    if (-not (Test-Path -LiteralPath $configPath)) {
        $configReasons += 'scenario RoR.cfg missing'
    } elseif ($null -ne $requiredConfig) {
        $configValues = Get-ConfigValues -ConfigPath $configPath
        foreach ($property in $requiredConfig.PSObject.Properties) {
            $key = [string]$property.Name
            $expected = [string]$property.Value
            if (-not $configValues.ContainsKey($key)) {
                $configReasons += "config $key missing (expected '$expected')"
            } elseif (-not [string]::Equals([string]$configValues[$key], $expected, [StringComparison]::OrdinalIgnoreCase)) {
                $configReasons += "config $key='$($configValues[$key])' (expected '$expected')"
            }
        }
    }
    $tracePath = Join-Path $captureDir.FullName ([string]$metadata.trace_file)
    if (-not (Test-Path -LiteralPath $tracePath)) {
        throw "Trace '$tracePath' referenced by '$ScenarioName' is missing."
    }
    $csvText = @(Invoke-TraceSummary -TracePath $tracePath)
    $rows = @($csvText | ConvertFrom-Csv)
    $frameRow = $rows | Where-Object { $_.section -eq 'atrace_marker' -and $_.name -eq 'Trussline.Frame' } | Select-Object -First 1
    $rateRow = $rows | Where-Object { $_.section -eq 'surface_frame_timeline' -and $_.name -eq 'effective rate' } | Select-Object -First 1

    $fps = if ($null -ne $rateRow) { Convert-ToDouble $rateRow.value } else { $null }
    $p95 = if ($null -ne $frameRow) { Convert-ToDouble $frameRow.p95_ms } else { $null }
    $p99 = if ($null -ne $frameRow) { Convert-ToDouble $frameRow.p99_ms } else { $null }
    $faultPattern = '(?i)FATAL EXCEPTION|Fatal signal|ANR in org\.trussline|VK_ERROR_DEVICE_LOST|Assertion failed|stack corruption|SIGSEGV|Abort message'
    $faultMatches = @()
    $logFiles = Get-ChildItem -LiteralPath $scenarioRoot -Filter '*.logcat.txt' -File -Recurse
    foreach ($logFile in $logFiles) {
        $faultMatches += @(Select-String -LiteralPath $logFile.FullName -Pattern $faultPattern)
    }

    $reasons = @()
    $reasons += $configReasons
    $requiredSettleSeconds = if ($ScenarioName.StartsWith('low-', [StringComparison]::OrdinalIgnoreCase)) {
        [int]$script:policy.low.minimum_settle_seconds
    } elseif ($ScenarioName.StartsWith('medium-', [StringComparison]::OrdinalIgnoreCase)) {
        [int]$script:policy.medium.minimum_settle_seconds
    } else {
        [int]$script:policy.high.minimum_settle_seconds
    }
    if ($settleSeconds -lt $requiredSettleSeconds) {
        $reasons += "settle $settleSeconds s < required $requiredSettleSeconds s"
    }
    if (-not $Identity.physical) { $reasons += 'not physical hardware' }
    if ([string]::IsNullOrWhiteSpace([string]$Identity.gpu_family)) { $reasons += 'GPU identity missing' }
    if (-not [bool]$metadata.same_pid_survived) { $reasons += 'app PID did not survive' }
    if ($null -eq $fps) { $reasons += 'effective fps missing' }
    elseif ($fps -lt [double]$script:policy.thresholds.effective_fps_min) { $reasons += ('fps {0:N3} < {1:N2}' -f $fps, [double]$script:policy.thresholds.effective_fps_min) }
    if ($null -eq $p95) { $reasons += 'frame p95 missing' }
    elseif ($p95 -gt [double]$script:policy.thresholds.frame_p95_ms_max) { $reasons += ('p95 {0:N3} ms > {1:N1} ms' -f $p95, [double]$script:policy.thresholds.frame_p95_ms_max) }
    if ($null -eq $p99) { $reasons += 'frame p99 missing' }
    elseif ($p99 -gt [double]$script:policy.thresholds.frame_p99_ms_max) { $reasons += ('p99 {0:N3} ms > {1:N1} ms' -f $p99, [double]$script:policy.thresholds.frame_p99_ms_max) }
    if ($faultMatches.Count -gt 0) { $reasons += "$($faultMatches.Count) fault-log match(es)" }

    [pscustomobject]@{
        scenario = $ScenarioName
        capture = $captureDir.Name
        effective_fps = $fps
        frame_p95_ms = $p95
        frame_p99_ms = $p99
        same_pid_survived = [bool]$metadata.same_pid_survived
        fault_matches = $faultMatches.Count
        settle_seconds = $settleSeconds
        config_contract_passed = ($configReasons.Count -eq 0)
        passed = ($reasons.Count -eq 0)
        reasons = @($reasons)
    }
}

$matrices = @()
foreach ($root in $EvidenceRoot) {
    $resolvedRoot = (Resolve-Path -LiteralPath $root).Path
    if (-not (Test-Path -LiteralPath (Join-Path $resolvedRoot 'matrix.json'))) {
        throw "Evidence root '$resolvedRoot' is not a performance matrix (matrix.json missing)."
    }
    $identity = Get-MatrixIdentity -MatrixRoot $resolvedRoot
    $measurements = [ordered]@{}
    $scenarioNames = @($policy.low.required_scenarios) + @($policy.medium.required_scenarios) + @($policy.high.scenario_candidates) |
        Select-Object -Unique
    foreach ($scenarioName in $scenarioNames) {
        $measurements[$scenarioName] = Get-ScenarioMeasurement -MatrixRoot $resolvedRoot -ScenarioName $scenarioName -Identity $identity
    }
    $matrices += [pscustomobject]@{
        identity = $identity
        scenarios = $measurements
    }
}

function Get-RequiredScenarioState {
    param(
        [object]$Matrix,
        [string[]]$ScenarioNames
    )
    $missing = @()
    $failed = @()
    foreach ($scenarioName in $ScenarioNames) {
        $measurement = $Matrix.scenarios[$scenarioName]
        if ($null -eq $measurement) { $missing += $scenarioName }
        elseif (-not $measurement.passed) { $failed += $scenarioName }
    }
    [pscustomobject]@{
        passed = ($missing.Count -eq 0 -and $failed.Count -eq 0)
        missing = @($missing)
        failed = @($failed)
    }
}

$entryMatrix = $null
$entryState = $null
foreach ($matrix in $matrices) {
    $candidateState = Get-RequiredScenarioState -Matrix $matrix -ScenarioNames @($policy.low.required_scenarios)
    if ($null -eq $entryMatrix -or $candidateState.passed) {
        $entryMatrix = $matrix
        $entryState = $candidateState
    }
    if ($candidateState.passed) { break }
}

$lowStatus = 'WAIT'
$lowNotes = @()
if ($null -ne $entryMatrix) {
    if ($entryState.passed) { $lowStatus = 'PASS' }
    elseif ($entryState.failed.Count -gt 0) { $lowStatus = 'FAIL' }
    if ($entryState.missing.Count -gt 0) { $lowNotes += 'missing: ' + ($entryState.missing -join ', ') }
    if ($entryState.failed.Count -gt 0) { $lowNotes += 'failed: ' + ($entryState.failed -join ', ') }
}

$mediumStatus = 'WAIT'
$mediumNotes = @()
if ($null -ne $entryMatrix) {
    $mediumState = Get-RequiredScenarioState -Matrix $entryMatrix -ScenarioNames @($policy.medium.required_scenarios)
    if ($mediumState.passed) { $mediumStatus = 'PASS' }
    elseif ($mediumState.failed.Count -gt 0) { $mediumStatus = 'FAIL' }
    if ($mediumState.missing.Count -gt 0) { $mediumNotes += 'missing: ' + ($mediumState.missing -join ', ') }
    if ($mediumState.failed.Count -gt 0) { $mediumNotes += 'failed: ' + ($mediumState.failed -join ', ') }
}

$highStatus = 'WAIT'
$highNotes = @()
$highMatrix = $null
$distinctHighEvidence = $false
if ($null -ne $entryMatrix) {
    foreach ($matrix in $matrices) {
        if (-not $matrix.identity.physical -or $matrix.identity.gpu_family -eq $entryMatrix.identity.gpu_family) { continue }
        $distinctHighEvidence = $true
        foreach ($scenarioName in @($policy.high.scenario_candidates)) {
            $measurement = $matrix.scenarios[$scenarioName]
            if ($null -ne $measurement -and $measurement.passed) {
                $highStatus = 'PASS'
                $highMatrix = $matrix
                break
            }
        }
        if ($highStatus -eq 'PASS') { break }
    }
}
if ($highStatus -ne 'PASS') {
    if (-not $distinctHighEvidence) {
        $highNotes += 'no HIGH capture from a physical GPU family distinct from LOW'
    } else {
        $highStatus = 'FAIL'
        $highNotes += 'distinct physical GPU evidence exists, but no HIGH candidate passes'
    }
}

$physicalGpuFamilies = @($matrices |
    Where-Object { $_.identity.physical -and -not [string]::IsNullOrWhiteSpace([string]$_.identity.gpu_family) } |
    ForEach-Object { $_.identity.gpu_family } |
    Select-Object -Unique)
$breadthStatus = if ($physicalGpuFamilies.Count -ge [int]$policy.pre_multiplayer.minimum_physical_gpu_families) { 'PASS' } else { 'WAIT' }
$breadthNotes = @("$($physicalGpuFamilies.Count)/$([int]$policy.pre_multiplayer.minimum_physical_gpu_families) physical GPU families")
$preMultiplayerStatus = if ($lowStatus -eq 'PASS' -and $mediumStatus -eq 'PASS' -and $highStatus -eq 'PASS' -and $breadthStatus -eq 'PASS') { 'PASS' } else { 'WAIT' }

$entryIdentity = if ($null -ne $entryMatrix) { $entryMatrix.identity } else { $null }
$highIdentity = if ($null -ne $highMatrix) { $highMatrix.identity } else { $null }
$report = [ordered]@{
    evaluated_at_local = (Get-Date).ToString('o')
    policy = Convert-ToReportPath -Path $PolicyPath
    thresholds = $policy.thresholds
    evidence_roots = @($matrices | ForEach-Object { $_.identity.root })
    devices = @($matrices | ForEach-Object { $_.identity })
    gates = [ordered]@{
        low = [ordered]@{ status = $lowStatus; device = $entryIdentity; notes = @($lowNotes) }
        medium = [ordered]@{ status = $mediumStatus; device = $entryIdentity; notes = @($mediumNotes) }
        high = [ordered]@{ status = $highStatus; device = $highIdentity; notes = @($highNotes) }
        physical_gpu_breadth = [ordered]@{ status = $breadthStatus; families = @($physicalGpuFamilies); notes = @($breadthNotes) }
        pre_multiplayer = [ordered]@{ status = $preMultiplayerStatus }
    }
    matrices = @($matrices)
}

Write-Host "`nTrussline bounded performance gates" -ForegroundColor Cyan
Write-Host ('Thresholds: >= {0:N2} fps, p95 <= {1:N1} ms, p99 <= {2:N1} ms' -f `
    [double]$policy.thresholds.effective_fps_min, `
    [double]$policy.thresholds.frame_p95_ms_max, `
    [double]$policy.thresholds.frame_p99_ms_max)
@(
    [pscustomobject]@{ Gate = 'LOW'; Status = $lowStatus; Detail = ($lowNotes -join '; ') }
    [pscustomobject]@{ Gate = 'MEDIUM'; Status = $mediumStatus; Detail = ($mediumNotes -join '; ') }
    [pscustomobject]@{ Gate = 'HIGH'; Status = $highStatus; Detail = ($highNotes -join '; ') }
    [pscustomobject]@{ Gate = 'GPU breadth'; Status = $breadthStatus; Detail = ($breadthNotes -join '; ') }
    [pscustomobject]@{ Gate = 'Pre-multiplayer'; Status = $preMultiplayerStatus; Detail = '' }
) | Format-Table -AutoSize

if (-not [string]::IsNullOrWhiteSpace($OutputPath)) {
    $outputDirectory = Split-Path -Parent $OutputPath
    if (-not [string]::IsNullOrWhiteSpace($outputDirectory)) {
        New-Item -ItemType Directory -Path $outputDirectory -Force | Out-Null
    }
    $report | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $OutputPath -Encoding utf8
    Write-Host "Report: $OutputPath"
}

if ($preMultiplayerStatus -ne 'PASS' -and -not $AllowIncomplete) {
    Write-Host 'Pre-multiplayer performance gates are incomplete or failed.' -ForegroundColor Red
    exit 1
}
