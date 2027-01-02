<#
Zeigt Maschinencode, Bytes oder Texte aus der eigenen Aladdin.exe (Testordner). Der Ausdruck gehoert nicht ins Repo.
  tools\disasm.ps1 434850 434930          Maschinencode von bis
  tools\disasm.ps1 434850 -Bytes 16       die ersten Bytes, wie detour() sie zum Vergleich braucht
  tools\disasm.ps1 434850 -Aufrufe        alle direkten Aufrufe (call/jmp) dieser Adresse
  tools\disasm.ps1 4a8e28 -Text           Text, auf den der Zeiger an dieser Adresse zeigt
#>
param([Parameter(Mandatory)][string]$Von, [string]$Bis = "", [int]$Bytes = 0, [switch]$Aufrufe, [switch]$Text, [string]$Exe = "")
$ErrorActionPreference = "Stop"
if (-not $Exe) { $Exe = "$(Split-Path $PSScriptRoot)\test\Spiel\Aladdin.exe" }
$d = [IO.File]::ReadAllBytes((Resolve-Path $Exe)); $at = [Convert]::ToUInt32($Von, 16)
$pe = [BitConverter]::ToInt32($d, 0x3C); $base = [BitConverter]::ToUInt32($d, $pe + 52); $sec = $pe + 24 + [BitConverter]::ToUInt16($d, $pe + 20)
$parts = for ($i = 0; $i -lt [BitConverter]::ToUInt16($d, $pe + 6); $i++) { $q = $sec + 40 * $i; , @(($base + [BitConverter]::ToUInt32($d, $q + 12)), [BitConverter]::ToUInt32($d, $q + 16), [BitConverter]::ToUInt32($d, $q + 20)) }
function Stelle([long]$a) { foreach ($s in $parts) { if ($a -ge $s[0] -and $a -lt $s[0] + $s[1]) { return [int]($a - $s[0] + $s[2]) } }; throw ("{0:x} steht nicht in der Datei (erst zur Laufzeit belegt)" -f $a) }
if ($Bytes) { ($d[(Stelle $at)..((Stelle $at) + $Bytes - 1)] | ForEach-Object { '0x{0:X2}' -f $_ }) -join ', '; return }
if ($Text) { $q = Stelle ([BitConverter]::ToUInt32($d, (Stelle $at))); $e = $q; while ($d[$e]) { $e++ }; [Text.Encoding]::GetEncoding(1252).GetString($d, $q, $e - $q); return }
if ($Aufrufe) {
    $s = $parts[0]
    for ($i = $s[2]; $i -lt $s[2] + $s[1] - 5; $i++) { if (($d[$i] -eq 0xE8 -or $d[$i] -eq 0xE9) -and ($s[0] + $i - $s[2] + 5 + [BitConverter]::ToInt32($d, $i + 1)) -eq $at) { '{0:x} {1}' -f ($s[0] + $i - $s[2]), $(if ($d[$i] -eq 0xE8) { 'call' } else { 'jmp' }) } }
    return
}
$dump = (Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\*LLVM-MinGW*\*\bin\llvm-objdump.exe" | Select-Object -First 1).FullName
if (-not $dump) { throw "LLVM-MinGW fehlt (winget install MartinStorsjo.LLVM-MinGW.UCRT)" }
if (-not $Bis) { $Bis = '{0:x}' -f ($at + 0x80) }
& $dump -d --no-show-raw-insn --x86-asm-syntax=intel "--start-address=0x$Von" "--stop-address=0x$Bis" (Resolve-Path $Exe).Path | Where-Object { $_ -match '^\s+[0-9a-f]+:' }
