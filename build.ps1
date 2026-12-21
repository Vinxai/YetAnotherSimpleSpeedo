# Builds the mod from source\: compiled\plugins\yass.asi, and release\YASS-<version>.zip with it, ready to share.
#   powershell -ExecutionPolicy Bypass -File build.ps1
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
New-Item -ItemType Directory -Force "$here\build", "$here\release" | Out-Null

# The digits and symbols first: they become part of the plugin
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" -nologo "-out:$here\build\MakeAssets.exe" -r:System.Drawing.dll "$here\source\artwork\MakeAssets.cs"
if ($LASTEXITCODE -eq 0) { & "$here\build\MakeAssets.exe" "$here\build\art.bin" }
if ($LASTEXITCODE) { Write-Host 'The artwork was not made.'; exit 1 }
& "$here\source\plugin\build.cmd"
if ($LASTEXITCODE) { Write-Host 'The plugin was not built.'; exit 1 }

# The zip is laid out like the title's folder. The licences have to go with it.
$version = [regex]::Match((Get-Content -Raw "$here\source\plugin\speedo.cpp"), 'info->version = view\("([^"]+)"\)').Groups[1].Value
$zip = "$here\release\YASS-$version.zip"
$pack = "$here\build\pack"
if (Test-Path $pack) { Remove-Item $pack -Recurse }
New-Item -ItemType Directory "$pack\plugins" | Out-Null
Copy-Item "$here\compiled\plugins\yass.asi" "$pack\plugins"
@('YASS', '', (Get-Content -Raw "$here\LICENSE"), 'VISE, whose plugin interface YASS uses', '', (Get-Content -Raw "$here\licenses\VISE.txt")) | Set-Content "$pack\YASS licences.txt" -Encoding UTF8
Compress-Archive "$pack\*" $zip -Force
Write-Host "Built compiled\plugins\yass.asi and release\YASS-$version.zip."
