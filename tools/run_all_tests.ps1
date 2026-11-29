# Runs every automated check (no game launch needed):
#   1. nierfw-tests            unit tests of game-independent code
#   2. nierfw-analyze --verify anchors against NieRAutomata.exe on disk (skipped if the exe isn't found)
#   3. smoketest\run.ps1       dinput8.dll in a real D3D11 window: hooks, UI self-test, Lua, plugins
# Usage: powershell -ExecutionPolicy Bypass -File tools\run_all_tests.ps1 [-Config RelWithDebInfo] [-GameExe path]
param(
    [string]$Config = "RelWithDebInfo",
    [string]$GameExe = "C:\Program Files (x86)\Steam\steamapps\common\NieRAutomata\NieRAutomata.exe"
)

$root = Resolve-Path (Join-Path $PSScriptRoot "..")
$results = @()

Write-Host "== Unit tests"
& (Join-Path $root "build\tools\tests\$Config\nierfw-tests.exe")
$results += [pscustomobject]@{ Test = "unit tests"; Ok = ($LASTEXITCODE -eq 0) }

Write-Host "`n== Anchors (offline)"
if (Test-Path $GameExe) {
    & (Join-Path $root "build\tools\nierfw-analyze\$Config\nierfw-analyze.exe") --verify $GameExe | Select-String -Pattern "^(OK|FAILED|  #\d+ (FAILED|DISAGREES))|Done:"
    $results += [pscustomobject]@{ Test = "nierfw-analyze --verify"; Ok = ($LASTEXITCODE -eq 0) }
} else {
    Write-Host "  skipped (game exe not found)"
}

Write-Host "`n== Smoke test"
powershell -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "smoketest\run.ps1") -Config $Config | Select-String -Pattern "FAIL|All checks|failed"
$results += [pscustomobject]@{ Test = "smoke test"; Ok = ($LASTEXITCODE -eq 0) }

Write-Host "`n== Summary"
$results | ForEach-Object { Write-Host ("  {0,-26} {1}" -f $_.Test, ($(if ($_.Ok) { "PASS" } else { "FAIL" }))) }
if ($results | Where-Object { -not $_.Ok }) { exit 1 }
exit 0
