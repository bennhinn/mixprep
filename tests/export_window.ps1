# Uses the export window the way a user would, with a stand-in for a DAW: finds it in the Start menu, exports,
# drags the song and the stems out, and opens the song. Pictures of it go into the folder $Pictures.
param([string] $Program, [string] $Stems, [string] $Pictures)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing, System.Windows.Forms, UIAutomationClient, UIAutomationTypes
Add-Type -Namespace Win -Name Mouse -MemberDefinition @"
[DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
[DllImport("user32.dll")] public static extern bool SetCursorPos (int x, int y);
[DllImport("user32.dll")] public static extern void mouse_event (uint flags, int x, int y, uint data, System.IntPtr extra);
"@
$null = [Win.Mouse]::SetProcessDPIAware()

$work = Join-Path $env:RUNNER_TEMP "export window"
New-Item -ItemType Directory -Force $work, $Pictures | Out-Null
$opened = Join-Path $work "opened.txt"
$dropped = Join-Path $work "dropped.txt"
$export = "$Stems - Mix Prep"

function Check($ok, $what) { if (-not $ok) { throw "Not so: $what" }; "ok: $what" }
function Picture($name) {
    $screen = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
    $image = New-Object System.Drawing.Bitmap $screen.Width, $screen.Height
    [System.Drawing.Graphics]::FromImage($image).CopyFromScreen($screen.Location, [System.Drawing.Point]::Empty, $screen.Size)
    $image.Save((Join-Path $Pictures "$name.png"))
}
function Find($name, $seconds = 20) {
    $named = New-Object System.Windows.Automation.PropertyCondition ([System.Windows.Automation.AutomationElement]::NameProperty), $name
    foreach ($i in 1..($seconds * 4)) {
        $all = [System.Windows.Automation.AutomationElement]::FromHandle($app.MainWindowHandle).FindAll("Descendants", $named)
        foreach ($found in $all) {
            if ($found.Current.ControlType.ProgrammaticName -ne "ControlType.Window" -and -not $found.Current.BoundingRectangle.IsEmpty) { return $found }
        }
        Start-Sleep -Milliseconds 250
    }
    throw "There is no '$name' in the window"
}
function Press($name, $seconds = 20) {
    $button = Find $name $seconds
    $button.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    Start-Sleep -Milliseconds 700
}
# Drags something to a small window that writes down what it gets.
function Drag($name) {
    Remove-Item $dropped -ErrorAction SilentlyContinue
    $target = Start-Process powershell -PassThru -WindowStyle Hidden -ArgumentList "-NoProfile", "-STA", "-ExecutionPolicy", "Bypass", "-File", "`"$work\target.ps1`"", "`"$dropped`""
    foreach ($i in 1..60) { if (Test-Path "$dropped.ready") { break }; Start-Sleep -Milliseconds 250 }
    Remove-Item "$dropped.ready"
    $from = (Find $name).Current.BoundingRectangle
    $x = [int] ($from.X + $from.Width / 2); $y = [int] ($from.Y + $from.Height / 2)
    $null = [Win.Mouse]::SetCursorPos($x, $y); Start-Sleep -Milliseconds 300
    [Win.Mouse]::mouse_event(2, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 200
    foreach ($i in 1..20) {
        $null = [Win.Mouse]::SetCursorPos([int] ($x + (100 - $x) * $i / 20), [int] ($y + (75 - $y) * $i / 20))
        Start-Sleep -Milliseconds 50
        if ($i -eq 12) { Picture "dragging $name" }
    }
    Start-Sleep -Milliseconds 300
    [Win.Mouse]::mouse_event(4, 0, 0, 0, [IntPtr]::Zero)
    foreach ($i in 1..20) { if (Test-Path $dropped) { break }; Start-Sleep -Milliseconds 250 }
    Start-Sleep -Milliseconds 300
    if (-not $target.HasExited) { $target.Kill() }
    if (Test-Path $dropped) { Get-Content $dropped -Encoding UTF8 }
}

@'
param([string] $out)
Add-Type -AssemblyName System.Windows.Forms
$form = New-Object System.Windows.Forms.Form -Property @{ Text = "Drop here"; TopMost = $true; StartPosition = "Manual"; Left = 0; Top = 0; Width = 200; Height = 150; AllowDrop = $true }
$form.Add_DragEnter({ if ($_.Data.GetDataPresent("FileDrop")) { $_.Effect = "Copy" } })
$form.Add_DragDrop({ $_.Data.GetData("FileDrop") | Set-Content $out -Encoding UTF8; $form.Close() })
$form.Add_Shown({ Set-Content "$out.ready" "x" })
[System.Windows.Forms.Application]::Run($form)
'@ | Set-Content "$work\target.ps1"

# The stand-in writes down what it is asked to open. Its shortcut has MixPrep's icon, so that is what the tile has to show.
$daw = Join-Path $work "daw.exe"
Add-Type -OutputAssembly $daw -OutputType WindowsApplication -TypeDefinition @"
class Daw { static void Main (string[] args) { System.IO.File.WriteAllLines (@"$opened", args); } }
"@
$start = Join-Path ([Environment]::GetFolderPath("Programs")) "Studio Pro 8.lnk"
$link = (New-Object -ComObject WScript.Shell).CreateShortcut($start)
$link.TargetPath = $daw
$link.IconLocation = "$Program,0"
$link.Save()

$app = Start-Process $Program -ArgumentList "`"$Stems`"" -PassThru
$null = $app.Handle
try {
    foreach ($i in 1..40) { $app.Refresh(); if ($app.MainWindowHandle -ne 0) { break }; Start-Sleep -Milliseconds 250 }
    Press "Export"
    Start-Sleep 2
    Picture "1 options"
    Press "Export for Studio Pro"
    $null = Find "Open in Studio Pro" 40
    Start-Sleep 1
    Picture "2 finished"
    $song = Get-ChildItem $export -Filter *.dawproject
    Check ($song -and (Test-Path "$export\Rough mix.wav") -and (Test-Path "$export\Mix sheet.txt")) "it exports the song file, the rough mix and the mix sheet"

    $got = @(Drag $song.Name)
    Check ($got.Count -eq 1 -and $got[0] -eq $song.FullName) "the song can be dragged into another program: $got"
    $got = @(Drag "All 3 stems")
    Check ($got.Count -eq 3 -and ($got | Where-Object { Test-Path $_ }).Count -eq 3) "and so can the stems: $got"
    Check ((Get-ChildItem $export -Filter *.dawproject) -and -not $app.HasExited) "nothing was moved away"

    Press "Open in Studio Pro"
    foreach ($i in 1..40) { if (Test-Path $opened) { break }; Start-Sleep -Milliseconds 250 }
    Start-Sleep -Milliseconds 300
    Check ((Get-Content $opened) -eq $song.FullName) "the DAW opens with the song: $(Get-Content $opened)"
    Picture "3 opened"

    Press "Back to the options"
    Press "Back to the song"
    $null = Find "Export"
    $null = $app.CloseMainWindow()
    Check ($app.WaitForExit(10000) -and $app.ExitCode -eq 0) "MixPrep closes normally"
}
catch {
    Picture "failed"
    throw
}
finally {
    if (-not $app.HasExited) { $app.Kill() }
    Remove-Item $start
}
