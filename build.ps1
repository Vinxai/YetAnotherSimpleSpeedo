# Builds the mod from source\: compiled\plugins\yass.asi, and release\YASS-<version>.zip with it, ready to share.
#   powershell -ExecutionPolicy Bypass -File build.ps1
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
New-Item -ItemType Directory -Force "$here\build", "$here\release" | Out-Null

& "$here\source\plugin\build.cmd"
if ($LASTEXITCODE) { Write-Host 'The plugin was not built.'; exit 1 }

# The zip is laid out like the title's folder. The licences have to go with it.
$version = [regex]::Match((Get-Content -Raw "$here\source\plugin\speedo.cpp"), 'info->version = view\("([^"]+)"\)').Groups[1].Value
$zip = "$here\release\YASS-$version.zip"
$pack = "$here\build\pack"
if (Test-Path $pack) { Remove-Item $pack -Recurse }
New-Item -ItemType Directory "$pack\plugins" | Out-Null
Copy-Item "$here\compiled\plugins\yass.asi" "$pack\plugins"
@('YASS', '', (Get-Content -Raw "$here\LICENSE"), 'VISE, whose plugin interface and Sony pad report layouts YASS uses', '', (Get-Content -Raw "$here\licenses\VISE.txt"),
  'DINish, the font of the digits and letters', '', (Get-Content -Raw "$here\licenses\DINISH.txt")) | Set-Content "$pack\YASS licences.txt" -Encoding UTF8
Compress-Archive "$pack\*" $zip -Force
Write-Host "Built compiled\plugins\yass.asi and release\YASS-$version.zip."
