param(
    [Parameter(Mandatory)] [string] $Version,
    [string[]] $Arch = @('x64', 'x86', 'arm64')
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$dist = Join-Path $root 'dist'
New-Item -ItemType Directory -Force $dist | Out-Null

foreach ($a in $Arch)
{
    $out = Join-Path $root "build\$a-release"
    $files = @('libwinintegration_plugin.dll', 'libwinintegration_plugin.pdb') | ForEach-Object { Join-Path $out $_ }
    $missing = $files | Where-Object { -not (Test-Path $_) }
    if ($missing) { throw "Not built for ${a}: $($missing -join ', ')" }

    $zip = Join-Path $dist "libwinintegration_plugin_${Version}_$a.zip"
    Compress-Archive -Path $files -DestinationPath $zip -Force
    Write-Host $zip
}
