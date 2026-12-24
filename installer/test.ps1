# Installs MixPrep the way a user would, updates it while it is open, and removes it again.
param([string] $Setup, [string] $Program)
$ErrorActionPreference = "Stop"

$app = Join-Path $env:LOCALAPPDATA "Programs\MixPrep\MixPrep.exe"
$start = Join-Path ([Environment]::GetFolderPath("Programs")) "MixPrep.lnk"
$desktop = Join-Path ([Environment]::GetFolderPath("Desktop")) "MixPrep.lnk"
$entry = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\{6C0B7B53-0E0B-4B0C-9C52-6A6B2F6E1D47}_is1"
$settings = Join-Path $env:APPDATA "MixPrep\Edits\kept.json"

function Check($ok, $what) { if (-not $ok) { throw "Not so: $what" }; "ok: $what" }
function Run($file, $log) {
    $run = Start-Process $file -ArgumentList "/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART", "/LOG=`"$log`"" -PassThru
    $null = $run.Handle
    if (-not $run.WaitForExit(90000)) { $run.Kill(); throw "$file did not end" }
    $run.ExitCode
}
function OpenFromStartMenu {
    Start-Process $start
    foreach ($i in 1..40) {
        Start-Sleep -Milliseconds 500
        $open = Get-Process MixPrep -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowTitle -eq "MixPrep" }
        if ($open) { $null = $open.Handle; return $open }
    }
    throw "MixPrep did not open from the Start menu"
}

$logs = Join-Path $env:RUNNER_TEMP "installer logs"
New-Item -ItemType Directory -Force $logs, (Split-Path $settings) | Out-Null
"{}" | Set-Content $settings
try {
    Check ((Run $Setup "$logs\install.txt") -eq 0) "it installs"
    Check ((Get-FileHash $app).Hash -eq (Get-FileHash $Program).Hash) "the app is the one that was built"
    Check ((Test-Path $start) -and (Test-Path $desktop)) "it is in the Start menu and on the desktop"
    $version = (Get-Item $Program).VersionInfo.ProductVersion
    Check ((Get-ItemProperty $entry).DisplayVersion -eq $version) "Windows lists version $version"

    $open = OpenFromStartMenu
    Check ($open.Path -eq $app) "it opens from the Start menu"
    Check ((Run (Join-Path (Split-Path $app) "unins000.exe") "$logs\refused.txt") -ne 0 -and (Test-Path $app)) "it isn't removed while it is open"

    Remove-Item $desktop
    Check ((Run $Setup "$logs\update.txt") -eq 0) "it updates while MixPrep is open"
    Check ($open.WaitForExit(5000) -and $open.ExitCode -eq 0) "MixPrep was closed properly first"
    Check (-not (Test-Path $desktop)) "an update doesn't bring back an icon that was deleted"

    $open = OpenFromStartMenu
    $null = $open.CloseMainWindow()
    Check ($open.WaitForExit(10000)) "the updated one opens and closes"

    Check ((Run (Join-Path (Split-Path $app) "unins000.exe") "$logs\remove.txt") -eq 0) "it can be removed"
    foreach ($i in 1..20) { if (Test-Path (Split-Path $app)) { Start-Sleep -Milliseconds 500 } }       # the uninstaller removes itself last
    Check (-not ((Test-Path (Split-Path $app)) -or (Test-Path $start) -or (Test-Path $entry))) "nothing of the program is left"
    Check (Test-Path $settings) "the user's settings are still there"
}
catch {
    Get-ChildItem $logs | ForEach-Object { "--- $($_.Name)"; Get-Content $_.FullName | Select-Object -Last 60 }
    throw
}
