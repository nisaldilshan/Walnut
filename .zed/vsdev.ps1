# Runs a command inside the Visual Studio developer environment (MSVC, plus the CMake and
# Ninja that ship with Visual Studio), from the repository root. Used by .zed/tasks.json.
#
#   powershell -NoProfile -ExecutionPolicy Bypass -File .zed/vsdev.ps1 cmake --build --preset conan-debug
#
# No param() block on purpose: arguments such as -DFOO=ON must reach $args, not PowerShell's binder.
# Write -DFOO=ON, not -DFOO:BOOL=ON: powershell -File splits arguments that start with a dash at a colon.

$ErrorActionPreference = 'Stop'
if (-not $args) { throw 'Usage: vsdev.ps1 <command> [arguments...]' }
$command = $args[0]
$commandArgs = @($args | Select-Object -Skip 1)

$installer = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer"
$env:PATH = "$installer;$env:PATH"  # VsDevCmd looks up vswhere.exe on PATH
$vs = & "$installer\vswhere.exe" -latest -prerelease -products * `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'No Visual Studio installation with the C++ build tools was found.' }

Import-Module "$vs\Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
Set-Location (Split-Path -Parent $PSScriptRoot)

Write-Host "> $args"
$global:LASTEXITCODE = 0
try {
    & $command @commandArgs
} catch {
    Write-Host $_ -ForegroundColor Red
    exit 1
}
exit $LASTEXITCODE
