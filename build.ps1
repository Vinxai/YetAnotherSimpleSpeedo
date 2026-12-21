# Builds everything in compiled\ from source\.
#   powershell -ExecutionPolicy Bypass -File build.ps1 [-SkipArtwork]
param([switch]$SkipArtwork)
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
New-Item -ItemType Directory -Force "$here\build", "$here\compiled\scripts" | Out-Null

# The plugin and the artwork do not depend on each other, so they are built at the same time
$plugin = Start-Process -FilePath "$env:ComSpec" -ArgumentList "/c `"`"$here\source\plugin\build.cmd`"`"" -NoNewWindow -PassThru
$null = $plugin.Handle # keeps the exit code readable
$artwork = $true
if (-not $SkipArtwork) {
    & "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" -nologo "-out:$here\build\MakeAssets.exe" -r:System.Drawing.dll "$here\source\artwork\MakeAssets.cs"
    if ($LASTEXITCODE -eq 0) { & "$here\build\MakeAssets.exe" "$here\compiled\scripts" }
    $artwork = $LASTEXITCODE -eq 0
}
$plugin.WaitForExit()
if ($plugin.ExitCode) { Write-Host 'The plugin was not built.'; exit 1 }
if (-not $artwork) { Write-Host 'The artwork was not made.'; exit 1 }

Copy-Item -LiteralPath "$here\source\script\yass.luau" "$here\compiled\scripts\" -Force
Write-Host 'Built in compiled\. Next: close the title and copy the folders in it into the title folder.'
