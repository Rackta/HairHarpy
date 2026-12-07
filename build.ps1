# Builds the native version: MSVC environment (vcvars64) + CMake + Ninja.
#   .\build.ps1            — Release into build\Release
#   .\build.ps1 -Debug     — Debug (Vulkan validation layers on) into build\Debug
#   .\build.ps1 -Run       — and start it (optionally with -Project <file.hairmesh>)
#   .\build.ps1 -Package   — Release + dist\HairHarpy (everything a clean Windows needs to run it) + a .zip
#   .\build.ps1 -Publish   — with -Package: the build for publishing, into build\Publish (with the session recording, as every build)
param([switch]$Debug, [switch]$Run, [switch]$Package, [switch]$Publish, [string]$Project = "", [string]$QtDir = "C:\Qt\6.8.3\msvc2022_64")
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$cfg = if ($Debug) { "Debug" } else { "Release" }
$bld = Join-Path $root "build\$cfg"
if ($Publish) { $bld = Join-Path $root "build\Publish" }
$devTools = "ON"   # (the session recording ships in the release too, since 2.0.0: TRUST.md describes it)

# Find the Qt root from a path that may point deeper (Qt6_DIR = <root>\lib\cmake\Qt6) or be a semicolon list.
function Find-QtRoot([string[]]$paths) {
  foreach ($p in $paths) {
    if (-not $p) { continue }
    foreach ($part in ($p -split ';')) {
      $cur = $part.Trim()
      for ($i = 0; $i -lt 6 -and $cur; $i++) {
        if (Test-Path (Join-Path $cur "bin\windeployqt.exe")) { return $cur }
        $cur = Split-Path $cur -Parent
      }
    }
  }
  return $null
}
# CI installs Qt outside the default C:\Qt path and exports QT_ROOT_DIR / Qt6_DIR (install-qt-action).
$autoQtDir = -not $PSBoundParameters.ContainsKey('QtDir')
if ($autoQtDir -and -not (Test-Path (Join-Path $QtDir "bin\windeployqt.exe"))) {
  $found = Find-QtRoot @($env:QT_ROOT_DIR, $env:Qt6_DIR)
  if ($found) { $QtDir = $found }
}

# the MSVC environment, once per shell
if (-not $env:VCToolsInstallDir) {
  $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
  # (-requires misses some installs: any instance with MSVC inside will do)
  $vs = & $vswhere -all -products * -property installationPath | Where-Object { Test-Path (Join-Path $_ "VC\Tools\MSVC") } | Select-Object -First 1
  if (-not $vs) { throw "Visual Studio with C++ tools not found" }
  # (vcvars64.bat isn't always installed; VsDevCmd.bat is)
  $dev = Join-Path $vs "Common7\Tools\VsDevCmd.bat"
  $env:Path = (Split-Path $vswhere) + ";" + $env:Path               # (VsDevCmd calls vswhere by name)
  cmd /c "`"$dev`" -arch=x64 -host_arch=x64 -no_logo >nul 2>nul && set" | ForEach-Object { if ($_ -match '^([^=]+)=(.*)$') { Set-Item "env:$($matches[1])" $matches[2] } }
}
# (the Vulkan SDK is optional: without it CMake fetches the headers and a shader compiler)
if (-not $env:VULKAN_SDK) { $env:VULKAN_SDK = [Environment]::GetEnvironmentVariable('VULKAN_SDK', 'Machine') }

cmake -S $root -B $bld -G Ninja "-DCMAKE_BUILD_TYPE=$cfg" "-DCMAKE_PREFIX_PATH=$QtDir" "-DHM_DEVTOOLS=$devTools"
if ($LASTEXITCODE) { exit $LASTEXITCODE }
# CMake may have found Qt via its own environment even when the default -QtDir path does not exist; trust its cache.
if ($autoQtDir -and -not (Test-Path (Join-Path $QtDir "bin\windeployqt.exe"))) {
  $cache = Join-Path $bld "CMakeCache.txt"
  $fromCache = @()
  if (Test-Path $cache) {
    Select-String -Path $cache -Pattern '^(?:Qt6_DIR|QT_QMAKE_EXECUTABLE|CMAKE_PREFIX_PATH):[^=]*=(.*)$' |
      ForEach-Object { $fromCache += $_.Matches[0].Groups[1].Value }
  }
  $found = Find-QtRoot $fromCache
  if ($found) { $QtDir = $found }
}
cmake --build $bld
if ($LASTEXITCODE) { exit $LASTEXITCODE }

if ($Package -and -not $Debug) {
  # the program's folder for other users: the exe, Qt (windeployqt), the MSVC runtime app-local (no VC++ Redistributable
  # to install), nothing of the build. The Vulkan loader is the graphics driver's.
  $dist = Join-Path $root "dist\HairHarpy"
  if (Test-Path $dist) { Remove-Item -Recurse -Force $dist }
  New-Item -ItemType Directory -Force $dist | Out-Null
  Copy-Item (Join-Path $bld "HairHarpy.exe") $dist
  $deploy = Join-Path $QtDir "bin\windeployqt.exe"
  if (-not (Test-Path $deploy)) { throw "windeployqt.exe not found under $QtDir; pass -QtDir <Qt root>" }
  & $deploy --release --no-translations --no-system-d3d-compiler --no-system-dxc-compiler `
    --no-opengl-sw --no-compiler-runtime --skip-plugin-types networkinformation,generic (Join-Path $dist "HairHarpy.exe") | Out-Null
  # (TLS: only Windows' own Schannel — the update check, HTTPS to api.github.com, when the user asks or ticked it)
  Get-ChildItem (Join-Path $dist "tls") -Filter "*.dll" -ErrorAction SilentlyContinue | Where-Object { $_.Name -ne "qschannelbackend.dll" } | Remove-Item -Force
  if ($LASTEXITCODE) { exit $LASTEXITCODE }
  $crt = Get-ChildItem (Join-Path $env:VCToolsRedistDir "x64") -Directory -Filter "Microsoft.VC*.CRT" | Select-Object -First 1
  if (-not $crt) { throw "MSVC runtime not found in $env:VCToolsRedistDir" }
  Copy-Item (Join-Path $crt.FullName "*.dll") $dist
  # the license, the third-party notices (Qt's LGPL asks for them beside its DLLs), what the program does — public\ here,
  # the root in the published source
  foreach ($f in "LICENSE.md", "THIRD_PARTY_NOTICES.md", "TRUST.md") {
    $p = @((Join-Path $root "public\$f"), (Join-Path $root $f)) | Where-Object { Test-Path $_ } | Select-Object -First 1
    if ($p) { Copy-Item $p $dist } }
  $zip = Join-Path $root "dist\HairHarpy.zip"
  if (Test-Path $zip) { Remove-Item $zip }
  Compress-Archive -Path $dist -DestinationPath $zip
  Write-Host "Package: $dist ($([math]::Round(((Get-ChildItem $dist -Recurse -File | Measure-Object Length -Sum).Sum)/1MB,1)) MB), $zip"
}

if ($Run) {
  $exe = Join-Path $bld "HairHarpy.exe"
  if ($Project) { Start-Process $exe -ArgumentList "`"$Project`"" } else { Start-Process $exe }
}
