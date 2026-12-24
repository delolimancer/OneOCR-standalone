# OneOCR standalone self-test without Python (Windows PowerShell 5.1+): oneocr_cli on the self-test images, the line
# texts compared with expected.json (the Windows x64 build's results). The full check (boxes, confidences, the Python
# binding) is selftest.py.
#   powershell -ExecutionPolicy Bypass -File selftest\selftest.ps1 MODEL_DIR
param([Parameter(Mandatory = $true)][string]$ModelDir)
$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$pkg = Split-Path -Parent $here
$cli = Join-Path $pkg "bin\oneocr_cli.exe"
$exp = Get-Content -Raw -Encoding UTF8 (Join-Path $here "expected.json") | ConvertFrom-Json
$imgs = Get-ChildItem (Join-Path $here "images") | Where-Object { $_.Extension -ne ".ppm" } | Sort-Object Name
$bad = 0
foreach ($mode in @("default", "accents", "best")) {
    $flags = @()
    if ($mode -ne "default") { $flags = @("--$mode") }
    $prev = [Console]::OutputEncoding
    [Console]::OutputEncoding = [Text.Encoding]::UTF8
    $global:LASTEXITCODE = $null
    $out = & $cli @flags $ModelDir @($imgs | ForEach-Object { $_.FullName })
    $rc = $LASTEXITCODE
    [Console]::OutputEncoding = $prev
    if ($null -eq $rc) { Write-Output "FAIL  oneocr_cli ($mode) did not run as a program (PATHEXT without .EXE?)"; $bad++; continue }
    if ($rc -ne 0) { Write-Output "FAIL  oneocr_cli ($mode) exit code $rc"; $bad++; continue }
    $got = @{}
    foreach ($line in $out) {
        if ($line.Trim().StartsWith("{")) { $j = $line | ConvertFrom-Json; $got[[IO.Path]::GetFileName($j.image)] = $j }
    }
    foreach ($p in $exp.$mode.PSObject.Properties) {
        $name = $p.Name
        $e = $p.Value
        $g = $got[$name]
        if ($null -eq $g) { Write-Output "ERROR $mode $name (no output)"; $bad++; continue }
        $te = @($e.result.lines | ForEach-Object { $_.text }) -join " | "
        $tg = @($g.result.lines | ForEach-Object { $_.text }) -join " | "
        if ($te -eq $tg) { Write-Output "PASS  $mode $name" }
        else { Write-Output "DIFF  $mode $name`n  expected: $te`n  got:      $tg"; $bad++ }
    }
}
if ($bad) { Write-Output "FAIL ($bad)"; exit 1 } else { Write-Output "PASS (line texts; run selftest.py for boxes and confidences)"; exit 0 }
