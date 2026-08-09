[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Reference,
    [Parameter(Mandatory = $true)]
    [string]$Candidate,
    [double]$AbsoluteTolerance = 1e-6,
    [string]$Label = 'trajectory',
    [switch]$ReportOnly
)

$ErrorActionPreference = 'Stop'

function Read-Trajectory([string]$Path) {
    $bytes = [IO.File]::ReadAllBytes($Path)
    if ($bytes.Length -lt 20 -or [Text.Encoding]::ASCII.GetString($bytes, 0, 7) -ne 'TLTRJ01') {
        throw "Invalid trajectory header: $Path"
    }
    $version = [BitConverter]::ToUInt32($bytes, 8)
    $steps = [BitConverter]::ToUInt32($bytes, 12)
    $nodes = [BitConverter]::ToUInt32($bytes, 16)
    if ($version -ne 1 -or $bytes.Length -ne 20 + 12 * $nodes) {
        throw "Invalid trajectory dimensions: version=$version nodes=$nodes bytes=$($bytes.Length)"
    }
    $values = [single[]]::new(3 * $nodes)
    for ($i = 0; $i -lt $values.Length; ++$i) {
        $values[$i] = [BitConverter]::ToSingle($bytes, 20 + 4 * $i)
    }
    return [pscustomobject]@{ Steps = $steps; Nodes = $nodes; Values = $values; Bytes = $bytes }
}

$referenceData = Read-Trajectory $Reference
$candidateData = Read-Trajectory $Candidate
if ($referenceData.Steps -ne $candidateData.Steps -or $referenceData.Nodes -ne $candidateData.Nodes) {
    throw 'Trajectory shapes differ.'
}

$maxAbsolute = 0.0
$sumSquared = 0.0
$bitMismatches = 0
for ($i = 0; $i -lt $referenceData.Values.Length; ++$i) {
    $delta = [Math]::Abs([double]$referenceData.Values[$i] - [double]$candidateData.Values[$i])
    $maxAbsolute = [Math]::Max($maxAbsolute, $delta)
    $sumSquared += $delta * $delta
    $referenceBits = [BitConverter]::ToUInt32($referenceData.Bytes, 20 + 4 * $i)
    $candidateBits = [BitConverter]::ToUInt32($candidateData.Bytes, 20 + 4 * $i)
    if ($referenceBits -ne $candidateBits) { ++$bitMismatches }
}
$rms = [Math]::Sqrt($sumSquared / $referenceData.Values.Length)
Write-Output ("{0}: steps={1} nodes={2} values={3}" -f $Label, $referenceData.Steps, $referenceData.Nodes, $referenceData.Values.Length)
if ($ReportOnly) {
    Write-Output ("bit mismatches={0}; max_abs={1:E9}; rms={2:E9}; tolerance=not-applied" -f $bitMismatches, $maxAbsolute, $rms)
    Write-Output 'TRAJECTORY_REPORT_COMPLETE'
    exit 0
}
Write-Output ("bit mismatches={0}; max_abs={1:E9}; rms={2:E9}; tolerance={3:E9}" -f $bitMismatches, $maxAbsolute, $rms, $AbsoluteTolerance)
if ($maxAbsolute -gt $AbsoluteTolerance) {
    throw "Trajectory tolerance exceeded: $maxAbsolute > $AbsoluteTolerance"
}
Write-Output 'TRAJECTORY_TOLERANCE_PASS'
