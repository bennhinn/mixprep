Add-Type -AssemblyName System.Drawing, System.Windows.Forms
Add-Type @"
using System; using System.Runtime.InteropServices;
public class Win { public struct R { public int L, T, Ri, B; }
[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
[DllImport("user32.dll")] public static extern bool SetProcessDPIAware(); }
"@
$null = [Win]::SetProcessDPIAware()
function Find($title) { foreach ($i in 1..40) { $p = Get-Process | Where-Object { $_.MainWindowTitle -like $title -and $_.ProcessName -notlike "explorer" }; if ($p) { return @($p)[0] }; Start-Sleep -Milliseconds 250 }; throw "No window $title" }
function Shot($p, $name) {
  $null = [Win]::SetForegroundWindow($p.MainWindowHandle); Start-Sleep -Milliseconds 700
  $r = New-Object Win+R; $null = [Win]::GetWindowRect($p.MainWindowHandle, [ref] $r)
  $b = New-Object Drawing.Bitmap ($r.Ri - $r.L), ($r.B - $r.T); $g = [Drawing.Graphics]::FromImage($b); $g.CopyFromScreen($r.L, $r.T, 0, 0, $b.Size)
  $m = New-Object IO.MemoryStream; $b.Save($m, [Drawing.Imaging.ImageFormat]::Png); $s = [Convert]::ToBase64String($m.ToArray())
  "PICTURE $name start"; for ($i = 0; $i -lt $s.Length; $i += 4000) { "PIC:" + $s.Substring($i, [Math]::Min(4000, $s.Length - $i)) }; "PICTURE $name end" }
$setup = (Resolve-Path out-installer/MixPrep-Setup.exe).Path
$app = Join-Path $env:LOCALAPPDATA "Programs\MixPrep"
foreach ($light in 1, 0) {
  Set-ItemProperty "HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize" AppsUseLightTheme $light -Type DWord -Force
  Start-Process $setup; $w = Find "*MixPrep*Setup*"; Start-Sleep 1; Shot $w "welcome$light"
  if ($light -eq 0) { Start-Process $setup "/VERYSILENT" -Wait; Start-Process "$app\MixPrep.exe"; Start-Sleep 5 }
  $null = [Win]::SetForegroundWindow($w.MainWindowHandle); Start-Sleep 1
  [Windows.Forms.SendKeys]::SendWait("{ENTER}"); if ($light -eq 0) { Start-Sleep 4; Shot $w "open"; [Windows.Forms.SendKeys]::SendWait("{ENTER}") }; Start-Sleep 5; $w = Find "*MixPrep*Setup*"; Shot $w "finish$light"
  [Windows.Forms.SendKeys]::SendWait("{ENTER}"); Start-Sleep 4
  "after finish: " + (Get-Process MixPrep* | ForEach-Object { $_.ProcessName + " '" + $_.MainWindowTitle + "'" })
  Get-Process MixPrep -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep 1
  if ($light) {
    Start-Process $setup; $w = Find "*MixPrep*Setup*"; Start-Sleep 1; Shot $w "again"; Get-Process MixPrep-Setup* | Stop-Process -Force; Start-Sleep 1 }
  Start-Process "$app\unins000.exe"; Start-Sleep 2; $w = Find "*MixPrep*"; Shot $w "remove$light"; $w | Stop-Process -Force; Start-Sleep 1
  Start-Process "$app\unins000.exe" "/VERYSILENT" -Wait; Start-Sleep 2
}
