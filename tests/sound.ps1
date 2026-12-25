# For a computer with sound: tries every output, and plays the test sound and a song from the app itself.
param([string] $Tests, [string] $Program, [string] $Stems)
$ErrorActionPreference = "Stop"
& $Tests outputs
if ($LASTEXITCODE -ne 0) { throw "An output doesn't work" }

Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
function Check($ok, $what) { if (-not $ok) { throw "Not so: $what" }; "ok: $what" }
function Find($name, $seconds = 20) {
    $named = New-Object System.Windows.Automation.PropertyCondition ([System.Windows.Automation.AutomationElement]::NameProperty), $name
    foreach ($i in 1..($seconds * 10)) {
        $found = [System.Windows.Automation.AutomationElement]::FromHandle($app.MainWindowHandle).FindFirst("Descendants", $named)
        if ($found) { return $found }
        Start-Sleep -Milliseconds 100
    }
    throw "There is no '$name' in the window"
}
function Press($name) { (Find $name).GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke() }

$app = Start-Process $Program -ArgumentList "`"$Stems`"" -PassThru
$null = $app.Handle
try {
    foreach ($i in 1..40) { $app.Refresh(); if ($app.MainWindowHandle -ne 0) { break }; Start-Sleep -Milliseconds 250 }
    Press "Menu"
    Press "Settings"
    # Its button says where the sound is, and that only moves on while the output asks for more.
    Press "Play a test sound"
    foreach ($part in "Left", "Right", "Both sides", "Play a test sound") { $null = Find $part 3; "ok: the test sound gets to '$part'" }
    $names = & $Tests names
    foreach ($name in $names) {
        Press $name
        Press "Play a test sound"
        $null = Find "Right" 4
        "ok: it also plays through $name"
        Start-Sleep 3
    }
    Press "The same as Windows"
    Press "Back to $(Split-Path $Stems -Leaf)"
    $null = $app.CloseMainWindow()
    Check ($app.WaitForExit(10000) -and $app.ExitCode -eq 0) "it closes normally"
}
finally { if (-not $app.HasExited) { $app.Kill() } }
