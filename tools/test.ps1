<#
Baut den aktuellen Stand, startet das Spiel in einem eigenen Testordner, bedient es nach einer Schrittliste und macht
Bildschirmfotos. Spielstaende und Ordner eines normal eingerichteten AladdinCore bleiben unberuehrt.

  Einmal einrichten:  tools\test.ps1 -Spiel "D:\Mein Aladdin"        (Ordner oder .iso des eigenen Spiels)
  Testen:             tools\test.ps1 "menu focus shot:start"
  Mit Aufloesung:     tools\test.ps1 "menu focus shot:start" -Breite 1280 -Hoehe 720 -Fenster

Ergebnis in test\bilder (jedes Foto einzeln und alle zusammen in uebersicht.png), Protokoll in test\Spiel\AladdinFix.log.
Waehrend des Tests Maus und Tastatur nicht anfassen. Die Schritte stehen in UEBERGABE.md.
#>
param([string]$Schritte = "", [string]$Spiel = "", [int]$Breite = 0, [int]$Hoehe = 0, [switch]$Fenster, [switch]$OhneBau)
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot; $t = "$root\test"; $dir = "$t\Spiel"; $pics = "$t\bilder"; $log = "$dir\AladdinFix.log"
New-Item -ItemType Directory -Force $pics | Out-Null
if (-not $OhneBau) { & "$root\build.ps1" -Out $t }
function Launcher([string[]]$a) {
    $line = ($a | ForEach-Object { '"' + $_.TrimEnd('\') + '"' }) -join ' '
    $x = Start-Process "$t\AladdinCore.exe" -ArgumentList $line -Wait -PassThru -RedirectStandardOutput "$t\launcher.txt"
    if ($x.ExitCode) { throw "Launcher: $(Get-Content "$t\launcher.txt" -Tail 1)" }
}
if ($Spiel) { Launcher '--install', (Resolve-Path $Spiel).Path; "Testordner eingerichtet: $dir" }
if (-not $Schritte) { return }
if (-not (Test-Path "$dir\Aladdin.exe")) { throw "Erst einrichten: tools\test.ps1 -Spiel <Ordner oder ISO des eigenen Spiels>" }
if (Get-Process Aladdin -ErrorAction SilentlyContinue) { throw "Aladdin laeuft schon" }

Add-Type -AssemblyName System.Drawing, System.Windows.Forms
Add-Type @"
using System; using System.Runtime.InteropServices;
public struct RECT { public int l, t, r, b; } public struct PT { public int x, y; }
public static class W {
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref PT p);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, int x, int y, uint d, UIntPtr e);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte sc, uint f, UIntPtr e);
  public static void Mouse(uint f) { mouse_event(f, 0, 0, 0, UIntPtr.Zero); }
  public static void Move(int x, int y) { mouse_event(1, x, y, 0, UIntPtr.Zero); }
  public static void Scan(int k, bool up) { keybd_event(0, (byte)(k & 127), 8u | (k >= 128 ? 1u : 0u) | (up ? 2u : 0u), UIntPtr.Zero); }
  public static void Key(byte vk, byte sc, uint f) { keybd_event(vk, sc, f, UIntPtr.Zero); }
}
"@
[W]::SetProcessDPIAware() | Out-Null
$sb = [Windows.Forms.Screen]::PrimaryScreen.Bounds
if (-not $Breite) { $Breite = if ($Fenster) { 1280 } else { $sb.Width } }
if (-not $Hoehe) { $Hoehe = if ($Fenster) { 720 } else { $sb.Height } }
Launcher '--apply', "$Breite", "$Hoehe", $(if ($Fenster) { 'fenster' } else { 'voll' })

$env:ALADDINFIX_DEBUG = "1"; $env:ALADDINFIX_VOLUME = "20"
Remove-Item $log, "$dir\cmd.txt", "$pics\*.png" -ErrorAction SilentlyContinue
$p = Start-Process "$dir\Aladdin.exe" -WorkingDirectory $dir -PassThru
$shots = @()
function Vorn { $id = 0; [W]::GetWindowThreadProcessId([W]::GetForegroundWindow(), [ref]$id) | Out-Null; $id -eq $p.Id }
function Warte([double]$s) { Start-Sleep -Milliseconds ([int]($s * 1000)) }
function Klick([int]$down, [int]$up) { [W]::Mouse($down); Warte 0.12; [W]::Mouse($up) }
function Im_Log($muster) { (Test-Path $log) -and (Select-String -Quiet -Path $log -Pattern $muster) }
function Taste([int]$k) { [W]::Scan($k, $false); Warte 0.15; [W]::Scan($k, $true) }
try {
    foreach ($s in ($Schritte -split '\s+' | Where-Object { $_ })) {
        if ($p.HasExited) { "ABBRUCH: Spiel vor '$s' beendet, Code $($p.ExitCode)"; break }
        $a = $s.Split(':'); $n = 0
        switch ($a[0]) {
            { $_ -match '^w[\d.]+$' } { Warte ([double]::Parse($_.Substring(1), [Globalization.CultureInfo]::InvariantCulture)); continue }
            'menu' { while ($n++ -lt 120 -and -not (Im_Log 'Spiel beginnen')) { Warte 0.5 }; Warte 2; continue }
            'play' {      # warten, bis gespielt werden kann; Zwischenszenen mit Esc ueberspringen
                while ($n++ -lt 60 -and -not (Im_Log '^K frei')) { Warte 1; if ($n -ge 10 -and $n % 6 -eq 4 -and (Vorn)) { Taste 1 } }
                Warte 1; continue
            }
            'focus' {      # Klick auf eine leere Stelle des Spielfensters
                $p.Refresh(); $r = New-Object RECT; [W]::GetWindowRect($p.MainWindowHandle, [ref]$r) | Out-Null
                [W]::SetCursorPos($r.l + [int](($r.r - $r.l) * 0.8), $r.t + [int](($r.b - $r.t) * 0.2)) | Out-Null
                Warte 0.3; Klick 2 4; Warte 1; if (-not (Vorn)) { "WARNUNG: Spiel ist nicht im Vordergrund" }; continue
            }
            'alttab' { [W]::Key(18, 56, 0); Warte 0.06; [W]::Key(9, 15, 0); Warte 0.06; [W]::Key(9, 15, 2); Warte 0.06; [W]::Key(18, 56, 2); Warte 1; "nach alttab vorn: $(Vorn)"; continue }
            'screen' { $b = New-Object Drawing.Bitmap $sb.Width, $sb.Height; [Drawing.Graphics]::FromImage($b).CopyFromScreen(0, 0, 0, 0, $b.Size); $b.Save("$pics\$($a[1]).png"); $b.Dispose(); $shots += $a[1]; continue }
            { $_ -in 'poke', 'dump', 'sprite' } {      # Befehle an die DLL, siehe debug_command in fix\ui.h
                Set-Content -Encoding ascii "$dir\cmd.tmp" ($a -join ' '); Move-Item -Force "$dir\cmd.tmp" "$dir\cmd.txt"
                while ($n++ -lt 50 -and (Test-Path "$dir\cmd.txt") -and -not $p.HasExited) { Warte 0.2 }; continue
            }
            default {
                if (-not (Vorn)) { "'$s' uebersprungen: Spiel ist nicht im Vordergrund"; continue }
                $h = [W]::GetForegroundWindow(); $c = New-Object RECT; [W]::GetClientRect($h, [ref]$c) | Out-Null; $o = New-Object PT; [W]::ClientToScreen($h, [ref]$o) | Out-Null
                switch ($a[0]) {
                    'move' { [W]::SetCursorPos($o.x + [int]([int]$a[1] * $c.r / 320), $o.y + [int]([int]$a[2] * $c.b / 240)) | Out-Null }
                    'rel' { 1..20 | ForEach-Object { [W]::Move([int]([int]$a[1] / 20), [int]([int]$a[2] / 20)); Warte 0.015 } }
                    'click' { Klick 2 4 }
                    'rclick' { Klick 8 16 }
                    'rdown' { [W]::Mouse(8) }
                    'rup' { [W]::Mouse(16) }
                    'key' { Taste (@{ esc = 1; enter = 0x1C; left = 0xCB; right = 0xCD; up = 0xC8; down = 0xD0 }[$a[1]]) }
                    'hold' { $ks = $a[1].Split('+') | ForEach-Object { [Convert]::ToInt32($_, 16) }; $ks | ForEach-Object { [W]::Scan($_, $false) }; Warte ([int]$a[2] / 1000); $ks | ForEach-Object { [W]::Scan($_, $true) } }
                    'type' { foreach ($ch in $a[1].ToUpper().ToCharArray()) { [W]::Key([byte][char]$ch, 0, 0); Warte 0.08; [W]::Key([byte][char]$ch, 0, 2); Warte 0.08 } }
                    'shot' {
                        $w = New-Object RECT; [W]::GetWindowRect($h, [ref]$w) | Out-Null
                        $b = New-Object Drawing.Bitmap ($w.r - $w.l), ($w.b - $w.t), ([Drawing.Imaging.PixelFormat]::Format24bppRgb)
                        [Drawing.Graphics]::FromImage($b).CopyFromScreen($w.l, $w.t, 0, 0, $b.Size); $b.Save("$pics\$($a[1]).png"); $b.Dispose(); $shots += $a[1]
                    }
                    default { "unbekannter Schritt: $s" }
                }
            }
        }
    }
}
finally { if (-not $p.HasExited) { Stop-Process -Id $p.Id } }

if ($shots) {      # drei Bilder je Zeile
    $o = New-Object Drawing.Bitmap 1920, (360 * [math]::Ceiling($shots.Count / 3)); $g = [Drawing.Graphics]::FromImage($o)
    for ($i = 0; $i -lt $shots.Count; $i++) { $im = [Drawing.Image]::FromFile("$pics\$($shots[$i]).png"); $g.DrawImage($im, ($i % 3) * 640, [math]::Floor($i / 3) * 360, 640, 360); $im.Dispose() }
    $o.Save("$pics\uebersicht.png"); "Bilder: $pics\uebersicht.png"
}
if (Test-Path $log) { Select-String -Path $log -Pattern 'absturz|stapel|unbekannt|fehlt|nicht lesbar' | ForEach-Object { $_.Line } }
