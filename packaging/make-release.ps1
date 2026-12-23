# Builds the release downloads for Starship: Co-op Unleashed into dist\:
#   Starship-Coop-Unleashed-Setup.exe              Windows installer (also the in-game updater's download)
#   Starship-Coop-Unleashed-SteamDeck-Linux.tar.gz  Steam Deck / Linux package (runs the Windows build with Proton)
#
# Before running: build the game (Release) so build\x64 has Starship.exe, starship.o2r and gamecontrollerdb.txt.
# The version comes from include\coop_version.h (COOP_VERSION / COOP_VERSION_LABEL). Tag the GitHub release
# "v" + that version, for example v0.9.0, and attach both files to it; the in-game update check compares the tag.
#
# Usage:  powershell -ExecutionPolicy Bypass -File packaging\make-release.ps1
param(
    [string]$BuildDir = "build\x64",
    [string]$OutDir = "dist"
)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
Set-Location $repo

$header = Get-Content "include\coop_version.h" -Raw
$version = [regex]::Match($header, '#define COOP_VERSION "([^"]+)"').Groups[1].Value
$label = [regex]::Match($header, '#define COOP_VERSION_LABEL "([^"]+)"').Groups[1].Value
if (-not $version) { throw "COOP_VERSION not found in include\coop_version.h" }
# Windows file versions always have four numbers: 0.9.6 -> 0.9.6.0, 0.9.6.1 stays
$fileVersion = ((@($version.Split(".")) + "0", "0", "0", "0")[0..3]) -join "."
Write-Host "Version $version ($label)"

$stage = Join-Path $OutDir "stage"
$payload = Join-Path $stage "payload"
Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $payload, "$payload\mods" | Out-Null

# Game files: only what the port itself builds. No ROM and no extracted game data (sf64.o2r) ever go in.
Copy-Item "$BuildDir\Release\Starship.exe" $payload
Copy-Item "$BuildDir\starship.o2r" $payload
Copy-Item "$BuildDir\gamecontrollerdb.txt" $payload
Copy-Item "$BuildDir\Release\config.yml" $payload
Copy-Item "$BuildDir\Release\assets" "$payload\assets" -Recurse
Copy-Item "packaging\defaults\starship.cfg.json" $payload
Copy-Item "packaging\defaults\put mods here.txt" "$payload\mods"

$forbidden = Get-ChildItem $payload -Recurse -File | Where-Object {
    $_.Extension -in ".z64", ".n64", ".v64", ".rom" -or $_.Name -in "sf64.o2r", "baserom.z64", "imgui.ini", "default.sav"
}
if ($forbidden) { throw "Refusing to package ROM or player files: $($forbidden.FullName -join ', ')" }

# Windows installer: the payload rides inside the exe as a zip
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = Join-Path $stage "payload.zip"
[IO.Compression.ZipFile]::CreateFromDirectory((Resolve-Path $payload), (Join-Path (Resolve-Path $stage) "payload.zip"))
@"
static class BuildInfo {
    public const string Version = "$version";
    public const string VersionLabel = "$label";
    public const string FileVersion = "$fileVersion";
}
"@ | Set-Content (Join-Path $stage "BuildInfo.cs") -Encoding UTF8

New-Item -ItemType Directory -Force $OutDir | Out-Null
$setup = Join-Path $OutDir "Starship-Coop-Unleashed-Setup.exe"
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe "/out:$setup" `
    /win32icon:packaging\windows\starship.ico "/resource:$zip,payload.zip" `
    /r:System.IO.Compression.dll /r:System.IO.Compression.FileSystem.dll /r:System.Windows.Forms.dll `
    /r:System.Drawing.dll /r:System.Core.dll packaging\windows\Setup.cs (Join-Path $stage "BuildInfo.cs")
if ($LASTEXITCODE -ne 0) { throw "Building the installer failed" }

# Steam Deck / Linux package
$tar = Join-Path $OutDir "Starship-Coop-Unleashed-SteamDeck-Linux.tar.gz"
python packaging\make_tarball.py $payload packaging $version $tar
if ($LASTEXITCODE -ne 0) { throw "Building the Steam Deck package failed" }

Copy-Item "packaging\README.txt" (Join-Path $OutDir "README.txt")
Remove-Item $stage -Recurse -Force
Get-ChildItem $OutDir | Select-Object Name, Length | Format-Table -AutoSize
Write-Host "Done. Upload these to a GitHub release tagged v$version."
