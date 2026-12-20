# Stage the native libraries the CMake/NDK build produced into the gradle project's jniLibs,
# then gradle just packages them. Run from anywhere; paths are script-relative.
#   1. cmake --build ../../build-android (or let quest_round.ps1 do it)
#   2. .\stage_native.ps1
#   3. .\gradlew.bat assembleRelease
$ErrorActionPreference = "Stop"
$root      = Split-Path -Parent $PSScriptRoot            # Starship repo root
$buildDir  = Join-Path (Split-Path -Parent $root) "build-android"
$jniLibs   = Join-Path $PSScriptRoot "app\src\main\jniLibs\arm64-v8a"

New-Item -ItemType Directory -Force $jniLibs | Out-Null

$libs = @(
    @{ src = Join-Path $buildDir "libmain.so";                  required = $true },
    @{ src = Join-Path $buildDir "_deps\sdl2-build\libSDL2.so"; required = $true },
    # Khronos OpenXR loader, vendored (the same .so the shipping Quest APKs carry).
    @{ src = Join-Path $root "src\port\vr\openxr-android\arm64-v8a\libopenxr_loader.so"; required = $true }
)

$staged = 0
foreach ($lib in $libs) {
    if (Test-Path $lib.src) {
        Copy-Item $lib.src $jniLibs -Force
        Write-Host "staged: $($lib.src | Split-Path -Leaf)"
        $staged++
    } elseif ($lib.required) {
        throw "MISSING required native lib: $($lib.src) - build build-android first"
    }
}
Write-Host "OK - $staged libs in $jniLibs"
