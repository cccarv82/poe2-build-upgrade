<#
.SYNOPSIS
    Builds Build Upgrade, and optionally installs it into POEFixer and/or packages a release zip.

.EXAMPLE
    .\build.ps1                                   # Release build into build\Release\Plugins\BuildUpgrade
    .\build.ps1 -Install "C:\Games\POEFixer"     # build, then copy into <POEFixer>\Plugins\BuildUpgrade
    .\build.ps1 -Package                          # build, then write dist\BuildUpgrade-<version>.zip
#>
[CmdletBinding()]
param(
    [ValidateSet('Release', 'Debug')] [string] $Configuration = 'Release',
    [string] $Install,
    [switch] $Package
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot

# The SDK is a submodule: fetch it on a fresh clone.
if (-not (Test-Path "$root\external\POEFixerSDK\POEFixer\plugin_sdk\PluginSDK.h")) {
    git -C $root submodule update --init --recursive
}

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$msbuild = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if (-not $msbuild) { throw 'MSBuild not found: install Visual Studio 2022 (or newer) with "Desktop development with C++".' }

# The embedded English texts follow lang/en.json.
python "$root\external\POEFixerSDK\tools\plugin_i18n\gen.py" "$root"
if ($LASTEXITCODE -ne 0) { throw 'gen.py failed' }

& $msbuild "$root\BuildUpgrade.vcxproj" /p:Configuration=$Configuration /p:Platform=x64 /m /v:minimal /nologo
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }

$out = "$root\build\$Configuration\Plugins\BuildUpgrade"
Copy-Item "$root\lang" "$out\lang" -Recurse -Force
New-Item -ItemType Directory -Force "$out\data" | Out-Null
Copy-Item "$root\data\poe2db.json" "$out\data\" -Force
Remove-Item "$out\*.lib", "$out\*.exp" -ErrorAction SilentlyContinue
Write-Host "Built: $out" -ForegroundColor Green

if ($Install) {
    if (Get-Process Fixer -ErrorAction SilentlyContinue) { throw 'Close POEFixer first: it locks the loaded DLL.' }
    $dest = Join-Path $Install 'Plugins\BuildUpgrade'
    New-Item -ItemType Directory -Force $dest | Out-Null
    Copy-Item "$out\*" $dest -Recurse -Force
    Write-Host "Installed: $dest" -ForegroundColor Green
}

if ($Package) {
    $version = (Select-String -Path "$root\src\BuildUpgrade.cpp" -Pattern '^\s+"(\d+\.\d\.\d)",' | Select-Object -First 1).Matches.Groups[1].Value
    $stage = "$root\build\package"
    Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory -Force "$stage\Plugins" | Out-Null
    Copy-Item $out "$stage\Plugins\BuildUpgrade" -Recurse
    New-Item -ItemType Directory -Force "$root\dist" | Out-Null
    $zip = "$root\dist\BuildUpgrade-$version.zip"
    Compress-Archive -Path "$stage\Plugins" -DestinationPath $zip -Force
    Write-Host "Package: $zip" -ForegroundColor Green
}
