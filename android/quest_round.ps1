# The whole Quest round-trip in one command: native build -> stage libs -> gradle APK ->
# adb install -> launch -> tail the log. A silent install failure reads exactly like a code
# bug, so every step gates the next and says what failed.
#   .\quest_round.ps1            debug APK, install + launch + log
#   .\quest_round.ps1 -Release   release APK (signed if keystore.properties is configured)
#   .\quest_round.ps1 -NoRun     build + install only
param(
    [switch]$Release,
    [switch]$NoRun
)
$ErrorActionPreference = "Stop"
$repo     = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path (Split-Path -Parent $repo) "build-android"
$adb      = "C:\Android\sdk\platform-tools\adb.exe"
$pkg      = "com.rayrod.starship"

Write-Host "== 1/5 native build (ninja) =="
ninja -C $buildDir
if ($LASTEXITCODE -ne 0) { throw "NATIVE BUILD FAILED" }

Write-Host "== 2/5 stage libs =="
& (Join-Path $PSScriptRoot "stage_native.ps1")

Write-Host "== 3/5 gradle =="
Push-Location $PSScriptRoot
try {
    $task = if ($Release) { "assembleRelease" } else { "assembleDebug" }
    & .\gradlew.bat $task
    if ($LASTEXITCODE -ne 0) { throw "GRADLE FAILED" }
} finally { Pop-Location }

$flavor = if ($Release) { "release" } else { "debug" }
$apk = Join-Path $PSScriptRoot "app\build\outputs\apk\$flavor\app-$flavor.apk"
if (-not (Test-Path $apk)) { throw "APK NOT PRODUCED at $apk" }
Write-Host "APK: $apk ($([math]::Round((Get-Item $apk).Length / 1MB, 1)) MB)"

Write-Host "== 4/5 adb install =="
& $adb install -r $apk
if ($LASTEXITCODE -ne 0) { throw "ADB INSTALL FAILED" }

if ($NoRun) { Write-Host "installed (NoRun)"; exit 0 }

Write-Host "== 5/5 launch + log =="
& $adb logcat -c
& $adb shell am start -n "$pkg/.StarshipActivity"
Start-Sleep -Seconds 12
& $adb logcat -d -s Starship:V StarshipVR:V SDL:V AndroidRuntime:E DEBUG:I libc:F
