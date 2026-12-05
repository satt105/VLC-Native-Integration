# Configures and builds one architecture from any PowerShell.
param(
    [ValidateSet('x64', 'x86', 'arm64')] [string] $Arch = 'x64',
    [string] $Preset = "$Arch-release"
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

$installer = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer'
$vswhere = Join-Path $installer 'vswhere.exe'
if (-not (Test-Path $vswhere)) { throw 'Visual Studio (or its Build Tools) is not installed.' }
$env:PATH = "$installer;$env:PATH"
$component = if ($Arch -eq 'arm64') { 'Microsoft.VisualStudio.Component.VC.Tools.ARM64' } else { 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64' }
$vs = & $vswhere -latest -products * -requires $component -property installationPath
if (-not $vs) { throw "No Visual Studio installation has the C++ tools for $Arch. Add the '$component' component with the Visual Studio Installer." }

$hostArch = if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') { 'arm64' } else { 'amd64' }
$targetArch = @{ x64 = 'amd64'; x86 = 'x86'; arm64 = 'arm64' }[$Arch]
Import-Module (Join-Path $vs 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments "-arch=$targetArch -host_arch=$hostArch -no_logo" | Out-Null

$bundled = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake'
foreach ($tool in @(@{ Name = 'cmake'; Dir = 'CMake\bin' }, @{ Name = 'ninja'; Dir = 'Ninja' }))
{
    if (-not (Get-Command $tool.Name -ErrorAction SilentlyContinue)) { $env:PATH = (Join-Path $bundled $tool.Dir) + ";$env:PATH" }
}

Push-Location $root
try
{
    $ErrorActionPreference = 'Continue'
    cmake --workflow --preset $Preset
    if ($LASTEXITCODE) { throw "cmake --workflow --preset $Preset failed ($LASTEXITCODE)" }
    Write-Host "`nPlugin: $(Join-Path $root "build\$Preset\libwinintegration_plugin.dll")"
}
finally
{
    Pop-Location
}
