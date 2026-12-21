# Portable only. Run after closing other instances in a Windows test account.
$ErrorActionPreference = 'Stop'
if (Get-Process DesktopFolders -ErrorAction SilentlyContinue) { throw 'Close Desktop Folders first' }
$dir = Join-Path ([System.IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $dir | Out-Null
Copy-Item (Join-Path $PSScriptRoot '..\DesktopFolders.exe') $dir
New-Item -ItemType File -Path (Join-Path $dir 'portable.flag') | Out-Null
$exe = Join-Path $dir 'DesktopFolders.exe'
$test = Start-Process $exe -ArgumentList '--safe' -PassThru
try {
    Start-Sleep -Seconds 5
    if ($test.HasExited) { throw "Early exit $($test.ExitCode)" }
    $log = Get-Content -LiteralPath (Join-Path $dir 'Data\log.txt') -Encoding Unicode -Raw
    if ($log -notmatch 'Started ') { throw 'Missing start record' }
} finally {
    if (!$test.HasExited) { Stop-Process -Id $test.Id -Force; $test.WaitForExit() }
}
$check = Start-Process $exe -ArgumentList '--release-all' -Wait -PassThru
if ($check.ExitCode -ne 0) { throw 'Portable cleanup failed' }
Write-Output "Portable startup passed. Test directory $dir"
