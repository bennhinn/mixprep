# Opens the window for lining stems up, cuts the silence out of a stem, and uses the export window the way a user would, with a stand-in for a DAW: finds it in the Start menu, exports,
# drags the song and the stems out, and opens the song. The stand-in freezes while it loads, as a DAW does, and MixPrep has to show
# how far it is. Then it makes a bus of its own with a stem in it, exports again, goes Home, changes a few settings, reads the help, renames the
# song's folder, opens it again, and starts once more to go on with that song.
# Pictures of it go into the folder $Pictures.
param([string] $Program, [string] $Stems, [string] $Pictures)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing, System.Windows.Forms, UIAutomationClient, UIAutomationTypes, System.IO.Compression.FileSystem
Add-Type -Namespace Win -Name Mouse -ReferencedAssemblies System.Drawing -MemberDefinition @"
[DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
[DllImport("user32.dll")] public static extern bool SetCursorPos (int x, int y);
[DllImport("user32.dll")] public static extern void mouse_event (uint flags, int x, int y, uint data, System.IntPtr extra);
[DllImport("user32.dll")] static extern System.IntPtr WindowFromPoint (System.Drawing.Point p);
[DllImport("user32.dll")] static extern System.IntPtr GetAncestor (System.IntPtr window, uint which);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText (System.IntPtr window, System.Text.StringBuilder text, int size);
[DllImport("user32.dll")] public static extern short GetAsyncKeyState (int key);
[DllImport("user32.dll")] static extern System.IntPtr GetForegroundWindow();
public static string Front() {
    var text = new System.Text.StringBuilder (200);
    GetWindowText (GetForegroundWindow(), text, 200);
    return text.ToString();
}
[DllImport("user32.dll")] public static extern bool PostMessage (System.IntPtr window, uint message, System.IntPtr wide, System.IntPtr rest);
public static string At (int x, int y) {
    var text = new System.Text.StringBuilder (200);
    GetWindowText (GetAncestor (WindowFromPoint (new System.Drawing.Point (x, y)), 2), text, 200);
    return "'" + text + "' at " + x + ", " + y;
}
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
# A small part of the screen, as text in the log, because the look of a window can't be checked in numbers.
function Show($x, $y, $width, $height) {
    $image = New-Object System.Drawing.Bitmap $width, $height
    [System.Drawing.Graphics]::FromImage($image).CopyFromScreen($x, $y, 0, 0, $image.Size)
    $stream = New-Object IO.MemoryStream
    $image.Save($stream, [System.Drawing.Imaging.ImageFormat]::Jpeg)
    Write-Host "jpeg:$([Convert]::ToBase64String($stream.ToArray()))"
}
# How much of something is the blue of our own drawing of Studio Pro's logo. MixPrep's icon has no such blue.
function Blue($thing) {
    $at = $thing.Current.BoundingRectangle
    $image = New-Object System.Drawing.Bitmap ([int] $at.Width), ([int] $at.Height)
    [System.Drawing.Graphics]::FromImage($image).CopyFromScreen([int] $at.X, [int] $at.Y, 0, 0, $image.Size)
    $blue = 0; $all = 0
    for ($x = 0; $x -lt $image.Width; $x += 3) {
        for ($y = 0; $y -lt $image.Height; $y += 3) {
            $c = $image.GetPixel($x, $y); $all++
            if ($c.B -gt 170 -and $c.R -lt 90 -and $c.B -gt $c.G + 30) { $blue++ }
        }
    }
    $blue / $all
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
# With the mouse, near the bottom of it, where a strip in the mixer has its name. With another name it drags it there.
function Mouse($name, $to = $null, $clicks = 1) {
    $place = { param($n) $r = (Find $n).Current.BoundingRectangle; @([int] ($r.X + $r.Width / 2), [int] ($r.Y + $r.Height - [Math]::Min(22, $r.Height / 2))) }
    $x, $y = & $place $name
    $null = [Win.Mouse]::SetCursorPos($x, $y); Start-Sleep -Milliseconds 300
    if ($to) {
        $tx, $ty = & $place $to
        [Win.Mouse]::mouse_event(2, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 200
        foreach ($i in 1..10) { $null = [Win.Mouse]::SetCursorPos([int] ($x + ($tx - $x) * $i / 10), [int] ($y + ($ty - 60 - $y) * $i / 10)); Start-Sleep -Milliseconds 40 }
        Start-Sleep -Milliseconds 300
        Picture "dragging $name to $to"
        [Win.Mouse]::mouse_event(4, 0, 0, 0, [IntPtr]::Zero)
    }
    else {
        foreach ($i in 1..$clicks) { [Win.Mouse]::mouse_event(2, 0, 0, 0, [IntPtr]::Zero); [Win.Mouse]::mouse_event(4, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 80 }
    }
    Start-Sleep -Milliseconds 900
}
function Keys($text) { [System.Windows.Forms.SendKeys]::SendWait($text); Start-Sleep -Milliseconds 900 }
# The folders in the song file, each with its bus and what is in it.
function Folders {
    $zip = [IO.Compression.ZipFile]::OpenRead((Get-ChildItem $export -Filter *.dawproject).FullName)
    $reader = New-Object IO.StreamReader ($zip.GetEntry("project.xml").Open())
    $xml = [xml] $reader.ReadToEnd()
    $reader.Dispose(); $zip.Dispose()
    @($xml.Project.Structure.Track | Where-Object { $_.contentType -eq "tracks" } | ForEach-Object { "$($_.name) ($($_.Channel.name)): $(@($_.Track | ForEach-Object { $_.name }) -join ', ')" }) -join "; "
}
# Drags something to a small window that writes down what it gets.
function Drag($name) {
    Remove-Item $dropped, "$dropped.over" -ErrorAction SilentlyContinue
    $target = Start-Process $catcher -PassThru -ArgumentList "`"$dropped`""
    foreach ($i in 1..60) { if (Test-Path "$dropped.ready") { break }; Start-Sleep -Milliseconds 250 }
    Remove-Item "$dropped.ready"
    $from = (Find $name).Current.BoundingRectangle
    $x = [int] ($from.X + $from.Width / 2); $y = [int] ($from.Y + $from.Height / 2)
    $null = [Win.Mouse]::SetCursorPos($x, $y); Start-Sleep -Milliseconds 300
    Write-Host "Dragging '$name' from $([Win.Mouse]::At($x, $y)) to $([Win.Mouse]::At(100, 75))"
    [Win.Mouse]::mouse_event(2, 0, 0, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds 200
    foreach ($i in 1..20) {
        $null = [Win.Mouse]::SetCursorPos([int] ($x + (100 - $x) * $i / 20), [int] ($y + (75 - $y) * $i / 20))
        Start-Sleep -Milliseconds 50
        if ($i -eq 12) { Picture "dragging $name" }
    }
    Start-Sleep -Milliseconds 300
    Write-Host "Dropping on $([Win.Mouse]::At([System.Windows.Forms.Cursor]::Position.X, [System.Windows.Forms.Cursor]::Position.Y)), button down: $([Win.Mouse]::GetAsyncKeyState(1) -lt 0), $(Get-Content "$dropped.over" -ErrorAction SilentlyContinue)"
    [Win.Mouse]::mouse_event(4, 0, 0, 0, [IntPtr]::Zero)
    foreach ($i in 1..20) { if (Test-Path $dropped) { break }; Start-Sleep -Milliseconds 250 }
    Start-Sleep -Milliseconds 300
    if (-not $target.HasExited) { $target.Kill() }
    if (Test-Path $dropped) { Get-Content $dropped -Encoding UTF8 }
}

# The window to drop things on. It asks for the files as native programs do. .NET's own way asks for several kinds
# of data at once, and JUCE says no to that.
$catcher = Join-Path $work "catcher.exe"
Add-Type -OutputAssembly $catcher -OutputType WindowsApplication -ReferencedAssemblies System.Windows.Forms, System.Drawing -TypeDefinition @"
using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.ComTypes;
using System.Windows.Forms;
class Catcher : Form {
    [DllImport ("shell32.dll", CharSet = CharSet.Unicode)] static extern uint DragQueryFile (IntPtr drop, uint index, System.Text.StringBuilder name, uint size);
    FORMATETC files = new FORMATETC { cfFormat = 15, dwAspect = DVASPECT.DVASPECT_CONTENT, lindex = -1, tymed = TYMED.TYMED_HGLOBAL };
    Catcher (string file) {
        Text = "Drop here"; TopMost = true; AllowDrop = true;
        StartPosition = FormStartPosition.Manual; SetBounds (0, 0, 200, 150);
        DragEnter += delegate (object s, DragEventArgs e) {
            var answer = ((System.Runtime.InteropServices.ComTypes.IDataObject) e.Data).QueryGetData (ref files);
            File.WriteAllText (file + ".over", "files: " + (answer == 0) + ", .NET's way: " + e.Data.GetDataPresent (DataFormats.FileDrop) + ", may copy: " + e.AllowedEffect);
            if (answer == 0) e.Effect = DragDropEffects.Copy;
        };
        DragDrop += delegate (object s, DragEventArgs e) {
            try {
                STGMEDIUM medium;
                ((System.Runtime.InteropServices.ComTypes.IDataObject) e.Data).GetData (ref files, out medium);
                var names = new string[DragQueryFile (medium.unionmember, 0xffffffff, null, 0)];
                for (uint i = 0; i < names.Length; ++i) {
                    var name = new System.Text.StringBuilder (1000);
                    DragQueryFile (medium.unionmember, i, name, 1000);
                    names[i] = name.ToString();
                }
                File.WriteAllLines (file, names);
            }
            catch (Exception problem) { File.WriteAllText (file, problem.ToString()); }
        };
        Shown += delegate { File.WriteAllText (file + ".ready", ""); };
    }
    [STAThread] static void Main (string[] args) { Application.Run (new Catcher (args[0])); }
}
"@

# The stand-in writes down what it is asked to open. Then it copies the song and doesn't answer for 8 seconds, builds for another
# 2, and closes itself after a while. Its shortcut has MixPrep's icon, so that is what the tile has to show.
$daw = Join-Path $work "daw.exe"
Add-Type -OutputAssembly $daw -OutputType WindowsApplication -ReferencedAssemblies System.Windows.Forms, System.Drawing -TypeDefinition @"
using System;
using System.IO;
using System.Threading;
using System.Windows.Forms;
[assembly: System.Reflection.AssemblyTitle ("Fender Studio Pro 8")]
class Daw : Form {
    Daw (string song) {
        Text = "Stand-in"; WindowState = FormWindowState.Maximized; BackColor = System.Drawing.Color.FromArgb (52, 58, 66);
        Shown += delegate {
            Refresh();
            var copy = Path.GetTempFileName();
            using (var from = File.OpenRead (song))
            using (var to = File.Create (copy)) {
                var piece = new byte[from.Length / 80 + 1];
                for (int n; (n = from.Read (piece, 0, piece.Length)) > 0; Thread.Sleep (100)) { to.Write (piece, 0, n); to.Flush(); }
            }
            File.Delete (copy);
            Thread.Sleep (2000);
            var end = new System.Windows.Forms.Timer { Interval = 5000 };
            end.Tick += delegate { Close(); };
            end.Start();
        };
    }
    [STAThread] static void Main (string[] args) {
        File.WriteAllLines (@"$opened", args);
        Application.Run (new Daw (args[0]));
    }
}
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
    Press "Align"
    $null = Find "Use this"
    Start-Sleep 1
    Picture "0 align"
    Press "Cancel"
    Press "Cut silence"
    $null = Find "Use these cuts"
    Press "Cancel"
    Press "Cut silence"
    $null = Find "Use these cuts"
    Start-Sleep 1
    Picture "0 cut silence"
    Press "Use these cuts"
    Press "Export"
    Start-Sleep 2
    Picture "1 options"
    $blue = Blue (Find "Studio Pro")
    Check ($blue -lt 0.01) "the tile has the program's own icon ($blue)"
    Press "Export for Studio Pro"
    $null = Find "Open in Studio Pro" 40
    Start-Sleep 1
    Picture "2 finished"
    $song = Get-ChildItem $export -Filter *.dawproject
    Check ($song -and (Test-Path "$export\Rough mix.wav") -and (Test-Path "$export\Mix sheet.txt")) "it exports the song file, the rough mix and the mix sheet"
    $zip = [IO.Compression.ZipFile]::OpenRead($song.FullName)
    $reader = New-Object IO.StreamReader ($zip.GetEntry("project.xml").Open())
    $clips = [regex]::Matches($reader.ReadToEnd(), "<Clip ").Count
    $reader.Dispose(); $zip.Dispose()
    Check ($clips -eq 4) "the stem with a pause has two clips, the other two are whole: $clips clips"
    Check ((Get-FileHash "$Stems\Lead Vox.wav").Hash -eq (Get-FileHash (Get-ChildItem $export -Recurse -Filter "*Vocal*.wav")[0].FullName).Hash) "and its file is still whole"

    $got = @(Drag $song.Name)
    Check ($got.Count -eq 1 -and $got[0] -eq $song.FullName) "the song can be dragged into another program: $got"
    $got = @(Drag "All 3 stems")
    Check ($got.Count -eq 3 -and ($got | Where-Object { Test-Path $_ }).Count -eq 3) "and so can the stems: $got"
    Check ((Get-ChildItem $export -Filter *.dawproject) -and -not $app.HasExited) "nothing was moved away"

    Press "Open in Studio Pro"
    foreach ($i in 1..40) { if (Test-Path $opened) { break }; Start-Sleep -Milliseconds 250 }
    Start-Sleep -Milliseconds 300
    Check ((Get-Content $opened) -eq $song.FullName) "the DAW opens with the song: $(Get-Content $opened)"

    # What is on top of the DAW, while it doesn't answer.
    $screen = [System.Windows.Forms.Screen]::PrimaryScreen.WorkingArea
    $middle = [int] ($screen.X + $screen.Width / 2); $top = $screen.Y + [int] [Math]::Min(90, [Math]::Floor($screen.Height / 10))
    $seen = New-Object System.Collections.Generic.List[string]
    $watch = [Diagnostics.Stopwatch]::StartNew()
    while ($watch.Elapsed.TotalSeconds -lt 25 -and -not ($seen -match "is ready")) {
        $text = [Win.Mouse]::At($middle, $top + 70) -replace "' at .*" -replace "^'"
        if (-not $seen.Contains($text)) {
            $seen.Add($text)
            Write-Host ("{0,5:0.0} s: {1}, in front: {2}" -f $watch.Elapsed.TotalSeconds, $text, [Win.Mouse]::Front())
            if ($text -match "left" -and -not $shown) { $shown = $true; Picture "3 opened"; Show ($middle - 270) ($top - 20) 540 200 }
        }
        Start-Sleep -Milliseconds 100
    }
    $parts = @($seen | ForEach-Object { if ($_ -match "is loading .*\. ([\d.]+) of ([\d.]+) [MG]B") { [double] $Matches[1] / [double] $Matches[2] } })
    Check ($parts.Count -ge 4 -and $parts[0] -lt 0.4 -and $parts[-1] -gt 0.7 -and -not (Compare-Object $parts ($parts | Sort-Object) -SyncWindow 0)) "MixPrep shows how far the DAW is, on top of it: $parts"
    Check ($seen -match "^Studio Pro is loading .* seconds left$") "it knows which DAW it is, and how long it still takes"
    Check ($seen -match "builds the song now" -and $seen[-1] -match "^Studio Pro is ready\. It took 0:(09|1[0-3])\.$") "and it sees when the DAW is done: $($seen[-1])"
    Start-Sleep 5
    Check ([Win.Mouse]::At($middle, $top + 70) -notmatch "is ready") "then it goes away"

    Press "Back to the options"
    Press "Back to the song"
    Press "Mixer"

    # A bus of one's own, with the mouse and the keyboard.
    foreach ($i in 1..40) { if (-not (Get-Process ([IO.Path]::GetFileNameWithoutExtension($daw)) -ErrorAction SilentlyContinue)) { break }; Start-Sleep -Milliseconds 250 }
    $before = Folders
    Mouse "Add bus"
    Keys "Singers{ENTER}"
    $null = Find "Singers"
    Mouse "Lead Vocal" "Singers"
    Mouse "Singers" $null 2
    Picture "3b naming a bus"
    Keys "Choir{ENTER}"
    $null = Find "Choir"
    Picture "3c buses"
    Press "Export"
    Press "Export for Studio Pro"
    $null = Find "Open in Studio Pro" 40
    $after = Folders
    Check ($before -match "Vocals \(Vocal Bus\): Lead Vocal" -and $after -match "Choir \(Choir\): Lead Vocal" -and $after -notmatch "Vocal Bus") "a new bus with a stem in it goes into the song: $before -> $after"
    Press "Back to the options"
    Press "Back to the song"

    # In a small window its name is shorter.
    try { Press "Set levels" 4 } catch { Press "Levels" }
    Press "Use these levels"
    Press "Menu"
    Press "Your songs"
    $name = Split-Path $Stems -Leaf
    $null = Find $name
    Start-Sleep 1
    Picture "4 home"
    $list = Join-Path $env:APPDATA "MixPrep\Songs.json"
    $before = (Get-Content $list -Encoding UTF8 -Raw | ConvertFrom-Json).songs | Where-Object { $_.folder -eq $Stems }
    Check ($before.exported -and $before.exported -ne $before.now -and $before.daw -eq "studio") "the list has the song, exported and changed since"

    # Settings, with things that have to be there again after the next start.
    Press "Settings"
    $null = Find "The same as Windows"
    Press "Play a test sound"
    Picture "5 settings, sound"
    Press "Look"
    Press "Dark"
    Press "Rose"
    Picture "6 settings, look"
    Press "Export"
    $null = Find "Always in the same folder"
    Picture "7 settings, export"
    Press "Songs"
    Press "Go on with the last song"
    Picture "8 settings, songs"
    Press "Back to your songs"
    $null = Find $name

    # The help, from its button and with F1.
    $version = (Get-Item $Program).VersionInfo.ProductVersion
    Press "Help"
    $null = Find "Shortcuts"
    Picture "9 help, shortcuts"
    Press "How it works"
    Picture "10 help, how it works"
    Press "About"
    Picture "11 help, about"
    Press "Report a problem"
    Press "Copy the report"
    Picture "12 help, report"
    $report = Get-Clipboard -Raw
    Check ($report -match "What went wrong\?" -and $report -match "MixPrep $([regex]::Escape($version)), Windows" -and $report -match "Song: none open") "the report is on the clipboard: $($report -replace '\s+', ' ')"
    Check (-not $report.Contains($env:USERPROFILE)) "and it doesn't say who you are"
    Press "Done"
    Press "What's new"
    Picture "13 help, what's new"
    Press "Done"
    Press "Licences"
    Picture "14 help, licences"
    Press "Done"
    Press "Back to your songs"
    $null = Find $name
    # As if someone pressed it, sent to the window itself, because only one window has the keyboard.
    $null = [Win.Mouse]::PostMessage($app.MainWindowHandle, 0x100, [IntPtr] 0x70, [IntPtr]::Zero)
    $null = [Win.Mouse]::PostMessage($app.MainWindowHandle, 0x101, [IntPtr] 0x70, [IntPtr]::Zero)
    Press "Back to your songs"
    "ok: F1 opens the help"

    $renamed = "$Stems (final)"
    Rename-Item $Stems (Split-Path $renamed -Leaf)
    Check (Test-Path $renamed) "its folder can be renamed while Home is open"
    $null = $app.CloseMainWindow()
    Check ($app.WaitForExit(10000) -and $app.ExitCode -eq 0) "MixPrep closes normally"
    $settings = Get-Content (Join-Path $env:APPDATA "MixPrep\MixPrep.settings") -Encoding UTF8 -Raw
    Check ($settings -match 'name="look" val="dark"' -and $settings -match 'name="appColour" val="#f29db0"' -and $settings -match 'name="lastSong" val="1"') "it keeps the settings"

    $app = Start-Process $Program -ArgumentList "`"$renamed`"" -PassThru
    $null = $app.Handle
    foreach ($i in 1..40) { $app.Refresh(); if ($app.MainWindowHandle -ne 0) { break }; Start-Sleep -Milliseconds 250 }
    $null = Find "This song had another name or place. Your names and mix came along."
    Picture "15 renamed"
    $after = @((Get-Content $list -Encoding UTF8 -Raw | ConvertFrom-Json).songs | Where-Object { $_.folder -like "$Stems*" })
    Check ($after.Count -eq 1 -and $after[0].folder -eq $renamed -and $after[0].now -eq $before.now) "a renamed folder keeps its names and mix"
    $null = $app.CloseMainWindow()
    Check ($app.WaitForExit(10000) -and $app.ExitCode -eq 0) "and it closes normally from a song"

    $app = Start-Process $Program -PassThru
    $null = $app.Handle
    foreach ($i in 1..40) { $app.Refresh(); if ($app.MainWindowHandle -ne 0) { break }; Start-Sleep -Milliseconds 250 }
    $null = Find "Your earlier changes to this folder are back. Reset removes them."
    Picture "16 the last song"
    "ok: it goes on with the last song"
    Press "Menu"
    Press "Settings"
    Press "Back to $name (final)"
    $null = $app.CloseMainWindow()
    Check ($app.WaitForExit(10000) -and $app.ExitCode -eq 0) "and it closes normally then too"
}
catch {
    Picture "failed"
    throw
}
finally {
    if (-not $app.HasExited) { $app.Kill() }
    Remove-Item $start
}
