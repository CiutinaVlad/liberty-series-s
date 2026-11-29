# Milestone 1: build LibertyRecomp (upstream/LibertyRecomp) for Windows x64 with clang-cl.
# Keeps every cache, download and temp file on D: so the C: drive is not touched.
#
# Usage (PowerShell):  powershell -ExecutionPolicy Bypass -File D:\liberty-series-s\scripts\build_upstream.ps1
# Options: -Llvm D:\LLVM  -Cache D:\liberty-cache  -Preset x64-Clang-Release
param(
    [string]$Llvm = "D:\LLVM",
    [string]$Cache = "D:\liberty-cache",
    [string]$Preset = "x64-Clang-Release",
    [int]$Jobs = 4,
    [switch]$Diagnostics,              # stack traces on CRT failures + PDBs (relink only)
    [switch]$NoConfigure,              # skip "cmake --preset" (ninja re-runs CMake itself if needed)
    [switch]$Uwp,                      # UWP/Xbox build in out\build\<preset>-UWP (no SDL, app container)
    [string]$Target = "gta4_desktop"   # LibertyRecomp = upstream desktop app (broken upstream)
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$src = Join-Path $root "upstream\LibertyRecomp"
$log = Join-Path $root "build\upstream-$Preset.log"

if (-not (Test-Path "$Llvm\bin\clang-cl.exe")) { throw "clang-cl not found in $Llvm\bin" }
if (-not (Test-Path "$src\CMakeLists.txt")) { throw "Run: git submodule update --init --depth 1 upstream/LibertyRecomp" }

# MSVC headers/libs + Windows SDK from the VS 2026 install (VS 2022 has no C++ on this PC).
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw "No Visual Studio with the C++ x64 tools found" }
& "$vs\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null

# Standalone LLVM first, then VS's CMake and Ninja.
$env:Path = "$Llvm\bin;$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;$env:Path"

# The vcpkg tool pinned by upstream (2024-12-09) predates VS 2026 (v145) and fails with
# "Unable to find a valid Visual Studio instance". Use a newer official tool binary
# (microsoft/vcpkg-tool, Microsoft-signed) with the same pinned ports.
$vcpkgDir = Join-Path $src "thirdparty\vcpkg"

# The pinned Dec 2024 vcpkg scripts download MSYS2 packages that the mirrors have since
# deleted (404), and lack scripts/vcpkg-tools.json that new tools need. Move the vcpkg
# checkout's scripts to a 2026 release; LibertyRecomp's vcpkg.json "builtin-baseline"
# still pins every library to its Dec 2024 version.
$vcpkgTag = "2026.10.16"
$want = git -C $vcpkgDir rev-parse -q --verify "refs/tags/$vcpkgTag^{commit}" 2>$null
if (-not $want) {
    git -C $vcpkgDir fetch --depth 1 origin tag $vcpkgTag
    $want = git -C $vcpkgDir rev-parse "refs/tags/$vcpkgTag^{commit}"
}
if ((git -C $vcpkgDir rev-parse HEAD) -ne $want) {
    Remove-Item (Join-Path $vcpkgDir "scripts\vcpkg-tools.json") -ErrorAction SilentlyContinue
    git -C $vcpkgDir checkout -q $want
}
$newTool = "D:\tools\vcpkg-tool\vcpkg.exe"
if (Test-Path $newTool) {
    $cur = Join-Path $vcpkgDir "vcpkg.exe"
    if ((Test-Path $cur) -and -not (Test-Path "$cur.pinned")) { Copy-Item $cur "$cur.pinned" }
    if (-not (Test-Path $cur) -or (Get-FileHash $cur).Hash -ne (Get-FileHash $newTool).Hash) {
        Copy-Item $newTool $cur -Force
    }
    # The CMake toolchain only bootstraps when vcpkg.exe is missing, so this copy sticks.
    $env:VCPKG_DISABLE_METRICS = "1"
} else {
    Write-Warning "$newTool not found; the pinned vcpkg tool may not recognise VS 2026."
}

# vcpkg and temp files on D:.
foreach ($d in "downloads", "binary", "tmp") { New-Item -ItemType Directory -Force (Join-Path $Cache $d) | Out-Null }
$env:VCPKG_DOWNLOADS = Join-Path $Cache "downloads"
$env:VCPKG_DEFAULT_BINARY_CACHE = Join-Path $Cache "binary"
$env:TEMP = Join-Path $Cache "tmp"
$env:TMP = $env:TEMP

# Without Developer Mode, git checks out symlinks as one-line text files, which then fail
# to compile (libmspack's lzxd.c etc.). Replace them with copies of their targets.
& python (Join-Path $root "scripts\fix_symlinks.py") $src

# Our fixes to upstream sources live in patches/ (applied only if not already applied).
# A first line "Repo: <path>" means the patch belongs to that submodule of upstream.
foreach ($p in Get-ChildItem (Join-Path $root "patches") -Filter *.patch -ErrorAction SilentlyContinue | Sort-Object Name) {
    $repo = $src
    $first = Get-Content $p.FullName -TotalCount 1
    if ($first -match '^Repo:\s*(.+)$') { $repo = Join-Path $src $Matches[1].Trim() }
    cmd /c "git -C `"$repo`" apply --reverse --check `"$($p.FullName)`" 2>nul"
    if ($LASTEXITCODE) {
        git -C $repo apply $p.FullName
        if ($LASTEXITCODE) { throw "Patch $($p.Name) does not apply" }
        Write-Host "Applied $($p.Name)"
    }
}

New-Item -ItemType Directory -Force (Split-Path $log) | Out-Null
Set-Location $src
Write-Host "clang-cl: $((& clang-cl --version)[0])"
Write-Host "Log: $log"

# Windows PowerShell turns any native stderr line (e.g. a CMake deprecation warning) into a
# terminating error under "Stop" when it is redirected; rely on exit codes from here on.
$ErrorActionPreference = "Continue"
# GameNetworkingSockets defaults to OpenSSL, which upstream's vcpkg.json doesn't provide;
# Windows' own BCrypt does the same job and needs nothing extra.
# glslang/SPIRV-Tools still call find_package(PythonInterp), which CMake 4.3 (bundled with
# VS 2026) has removed; cmake/compat provides a FindPythonInterp shim over FindPython3.
$py = (Get-Command python -ErrorAction SilentlyContinue).Source
$compat = (Join-Path $root "cmake\compat") -replace '\\', '/'
$diagArgs = if ($Diagnostics) { @("-DLSS_CRT_DIAGNOSTICS=ON", "-DCMAKE_EXE_LINKER_FLAGS=/DEBUG", "-DCMAKE_SHARED_LINKER_FLAGS=/DEBUG") } else { @("-DLSS_CRT_DIAGNOSTICS=OFF") }
$platform = (Join-Path $root "platform") -replace '\\', '/'
$binDir = Join-Path $src "out\build\$Preset"
$uwpArgs = @()
if ($Uwp) { $binDir = "$binDir-UWP"; $uwpArgs = @("-B", $binDir, "-DLSS_UWP=ON", "-DREXGLUE_ENABLE_TRACY=OFF", "-DCMAKE_EXE_LINKER_FLAGS=/DEBUG", "-DCMAKE_SHARED_LINKER_FLAGS=/DEBUG"); $log = $log -replace '\.log$', '-UWP.log' }
if ($NoConfigure) { Remove-Item $log -ErrorAction SilentlyContinue }
if (-not $NoConfigure) {
cmake --preset $Preset -DUSE_CRYPTO=BCrypt -DLSS_GTA4_DESKTOP=ON -DLSS_D3D12=ON -DREXGLUE_ENABLE_TRACY=OFF -DLSS_DYNAMIC_CRT=ON -DVCPKG_TARGET_TRIPLET=x64-windows-static-md "-DLSS_PLATFORM_DIR=$platform" $diagArgs "-DCMAKE_MODULE_PATH=$compat" "-DPYTHON_EXECUTABLE=$py" $uwpArgs 2>&1 | Tee-Object -FilePath $log
if ($LASTEXITCODE) { throw "Configure failed ($LASTEXITCODE). See $log" }
}
# Ninja build: stopping it (Ctrl+C) keeps finished objects; rerun this script to resume.
# 4 jobs keeps a 16 GB machine usable.
# "-k 0": keep compiling other files after an error, so one run shows every failure.
cmake --build $binDir --target $Target --parallel $Jobs -- -k 0 2>&1 | Tee-Object -FilePath $log -Append
if ($LASTEXITCODE) { throw "Build failed ($LASTEXITCODE). See $log" }

$exe = Get-ChildItem -Recurse $binDir -Filter *.exe -ErrorAction SilentlyContinue |
    Where-Object Name -match 'gta4_desktop' | Select-Object -First 1
Write-Host "`nBuilt: $($exe.FullName)"
