# Tests that need no title: the settings menu, the HDR and brightness rules, where the dial goes and VISE's limits. Run build.ps1 first.
#   powershell -ExecutionPolicy Bypass -File test.ps1
# With the title running, also loads and unloads the plugin in a stand-in host while it reads the live title:
#   ... test.ps1 -Base 0x00007FF890410000      (from the line "matched target image" in bin\vise.log)
param([string]$Base)
$here = $PSScriptRoot
# The previews need Git Bash and luau.exe, the command line program of Luau, in source\tests. They run while the other tests are built.
$git = Get-Command git -ErrorAction SilentlyContinue
$bash = $null
for ($folder = if ($git) { Split-Path $git.Source }; $folder -and -not $bash; $folder = Split-Path $folder) { # git.exe is in cmd\ or in mingw64\bin\
    if (Test-Path "$folder\git-bash.exe") { $bash = "$folder\bin\bash.exe" }
}
$previews = @()
if (-not (Test-Path "$here\build\Pic.exe")) { # draws the previews; built here once, because many of them start together
    & "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" -nologo "-out:$here\build\Pic.exe" -r:System.Drawing.dll "$here\source\tests\Pic.cs"
}
if ($bash -and (Test-Path $bash) -and (Test-Path "$here\source\tests\luau.exe")) {
    $previews = 'moves.sh', 'looks.sh' | ForEach-Object { Start-Job -ArgumentList $bash, "$here\source\tests\$_" { param($bash, $file) & $bash -l ($file -replace '\\', '/') $(if ($file -like '*moves*') { 'check' }) } }
} else { Write-Host 'Without Git Bash or source\tests\luau.exe the previews are left out.' }
& "$here\source\tests\build.cmd"
if ($LASTEXITCODE) { Write-Host 'The tests were not built.'; exit 1 }
Set-Location "$here\build\tests"
if (Test-Path menutest.ini) { Remove-Item menutest.ini } # the menu test starts from the default settings
$lines = @(.\menutest.exe) + @(.\hdrtest.exe "$here\build\tests\data")
if ($previews) { $lines += @($previews | Receive-Job -Wait -AutoRemoveJob) }
if ($Base) {
    # The folder of the title is the first line of title-folder.txt
    $folder = if (Test-Path "$here\title-folder.txt") { (Get-Content "$here\title-folder.txt" -TotalCount 1).Trim() }
    $title = if ($folder) { Get-Process | Where-Object { $_.Path -like "$folder\*" } | Select-Object -First 1 }
    if ($title) { $lines += @(.\loadtest.exe $title.Id $Base "$here\compiled\plugins\yass.asi") } else { Write-Host 'The title is not running.' }
}
$lines
$failed = @($lines | Where-Object { $_ -like 'FAIL*' }).Count
Write-Host "$(@($lines | Where-Object { $_ -like 'ok *' }).Count) ok, $failed failed"
exit [int]($failed -gt 0)
