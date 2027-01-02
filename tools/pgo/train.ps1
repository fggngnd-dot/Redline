# Profile-guided optimisation of the game (engine list item 10), in the x64-ship build.
#
#   powershell -ExecutionPolicy Bypass -File tools\pgo\train.ps1            (from the repository folder)
#   tools\pgo\train.ps1 -Hidden                                              (the game window stays hidden)
#
# 1. builds out\build\x64-ship with counters in it (REDLINE_PGO=GEN, link-time optimisation on);
# 2. plays the training runs below, which count how often every branch and call runs
#    (the game runs about 3x slower like this: that's expected, it's never played this way);
# 3. merges the counts into out\build\x64-ship\pgo\RedlineSandbox.pgd and links the game again
#    with them (REDLINE_PGO=AUTO uses the profile whenever it's there).
# After that, just build x64-ship as usual: the profile keeps being used. Code that changed since
# it was made is optimised without it (the linker says how much), so run this again now and then,
# e.g. after a big update. Build x64-release once first, so this build shares its assets.
param([switch]$Hidden, [int]$CruiseFrames = 3000)
$ErrorActionPreference = "Stop"
$repo = (Resolve-Path "$PSScriptRoot\..\..").Path
Set-Location $repo
$build = Join-Path $repo "out\build\x64-ship"
$pgo = Join-Path $build "pgo"

function Step($text) { Write-Host ""; Write-Host "== $text" -ForegroundColor Cyan }
function Run-Cmake { & cmake @args; if ($LASTEXITCODE -ne 0) { throw "cmake $args failed ($LASTEXITCODE)" } }

if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
  # Not in a Developer PowerShell: find Visual Studio and load its x64 compiler environment.
  $vswhere = @("${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe",
               "${env:ProgramFiles}\Microsoft Visual Studio\Installer\vswhere.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
  if (-not $vswhere) { throw "vswhere.exe (the Visual Studio Installer) wasn't found: run this from a Developer PowerShell for VS instead" }
  $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
  if (-not $vs) { throw "Visual Studio with the C++ tools wasn't found" }
  $vars = & cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && set"
  foreach ($line in $vars) { if ($line -match '^([^=]+)=(.*)$') { Set-Item "env:$($Matches[1])" $Matches[2] } }
}

Step "1/3 Instrumented build (REDLINE_PGO=GEN)"
Run-Cmake --preset x64-ship -DREDLINE_PGO=GEN
Run-Cmake --build $build --target RedlineSandbox
New-Item -ItemType Directory -Force -Path $pgo | Out-Null
Get-ChildItem $pgo -Filter "*.pgc" -ErrorAction SilentlyContinue | Remove-Item
Get-ChildItem (Join-Path $build "bin") -Filter "*.pgc" -ErrorAction SilentlyContinue | Remove-Item

Step "2/3 Training runs"
$env:VCPROFILE_PATH = $pgo # where the counters are written
$common = @("--skip-menu", "--novsync")
if ($Hidden) { $common += "--hidden" }
$runs = @(
  @{ name = "fly-through (city from the air, streaming)"; args = @("--bench", "pgo-flythrough.txt", "--bench-flythrough") },
  @{ name = "drive at 80 km/h (traffic, physics, streaming)"; args = @("--cruise", "80", "--frames", "$CruiseFrames") },
  @{ name = "night rain in town (lights, people, weather)"; args = @("--hour", "21", "--rain", "1", "--frames", "1500") }
)
Push-Location (Join-Path $build "bin")
foreach ($r in $runs) {
  Write-Host "  $($r.name)"
  & .\RedlineSandbox.exe @common @($r.args) *> "pgo-training.log"
  if ($LASTEXITCODE -ne 0) { Write-Host "  (exit $($LASTEXITCODE): its counts are kept all the same; see bin\pgo-training.log)" -ForegroundColor Yellow }
}
Pop-Location
Remove-Item env:VCPROFILE_PATH
# Older compilers write the counters beside the game instead.
Get-ChildItem (Join-Path $build "bin") -Filter "RedlineSandbox*.pgc" -ErrorAction SilentlyContinue | Move-Item -Destination $pgo -Force
$pgc = @(Get-ChildItem $pgo -Filter "RedlineSandbox*.pgc")
if ($pgc.Count -eq 0) { throw "the training runs wrote no counters (.pgc) into $pgo" }
Write-Host "  $($pgc.Count) counter file(s)"
Push-Location $pgo
& pgomgr /merge RedlineSandbox.pgd
if ($LASTEXITCODE -ne 0) { throw "pgomgr /merge failed ($LASTEXITCODE)" }
Pop-Location

Step "3/3 Optimised build with the profile (REDLINE_PGO=AUTO)"
Run-Cmake --preset x64-ship -DREDLINE_PGO=AUTO
Run-Cmake --build $build
Write-Host ""
Write-Host "Done: $build\bin\RedlineSandbox.exe is built with the profile." -ForegroundColor Green
Write-Host "Run tools\windows\9-benchmark.bat -ship beside the normal one to compare."
