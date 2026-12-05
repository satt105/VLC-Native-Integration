param(
    [string] $Iscc
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

if (-not $Iscc)
{
    $candidates = @(
        (Get-Command ISCC.exe -ErrorAction SilentlyContinue).Source
        "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe"
        "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
        "$env:ProgramFiles\Inno Setup 6\ISCC.exe"
    )
    $Iscc = $candidates | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
    if (-not $Iscc) { throw 'Inno Setup 6 not found. Install it with: winget install JRSoftware.InnoSetup' }
}

$version = [regex]::Match((Get-Content (Join-Path $root 'CMakeLists.txt') -Raw), '(?m)^\s+VERSION\s+(\d+\.\d+\.\d+)\s*$').Groups[1].Value
if (-not $version) { throw 'Could not read the project version from CMakeLists.txt' }

$defines = @("/DAppVersion=$version")
foreach ($arch in @(@{ Name = 'x64'; Define = 'PluginX64' }, @{ Name = 'x86'; Define = 'PluginX86' }, @{ Name = 'arm64'; Define = 'PluginArm64' }))
{
    $dll = Join-Path $root "build\$($arch.Name)-release\libwinintegration_plugin.dll"
    if (Test-Path $dll)
    {
        $defines += "/D$($arch.Define)=$dll"
        Write-Host "including $($arch.Name)"
    }
    else
    {
        Write-Host "skipping $($arch.Name) (not built)"
    }
}
if ($defines.Count -eq 1) { throw 'No plugin is built yet: run tools/build.ps1 first.' }

$dist = Join-Path $root 'dist'
& $Iscc /Q "/O$dist" @defines (Join-Path $root 'installer\setup.iss')
if ($LASTEXITCODE) { throw "Inno Setup failed ($LASTEXITCODE)" }

Get-ChildItem $dist -Filter "vlc-native-integration-$version-setup.exe" | ForEach-Object { Write-Host $_.FullName }
