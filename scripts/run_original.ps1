<#
.SYNOPSIS
  Runs the original DOS Strike Commander (GOG CD edition) in DOSBox, straight into one mission, plays a timed key
  script and saves DOSBox's own 320x200 screenshots - for side-by-side checks against the remake.

.DESCRIPTION
  STRIKE.EXE main (sub_14279) takes a mission name as a plain argument (up to 8 characters, default MISN-1A) and
  flies it directly; the game's loader (SCCD.EXE) normally passes -g instead. This script:
    - copies the small game files (not the 190 MB CD image) to a work folder, so the real install is never written,
      and patches that copy of the loader to start STRIKE.EXE with the mission name;
    - mounts the CD image SC.dat as D: from the install;
    - starts DOSBox headless (its window hidden; -Visible shows it), silent (the Sound Blaster 16 the game was set up
      for is emulated, with the mixer output off) and with no joystick;
    - posts the key script to the hidden window (no focus taken);
    - DOSBox writes screenshots (Ctrl+F5) of its own 320x200 picture; they are copied to <OutDir>\<name>.png.

  Key script, one command per line, times in milliseconds from launch:
    <ms> key <combo>         press and release, e.g. "key t", "key ctrl+i", "key shift+f2"
    <ms> down <key>          hold a key ...
    <ms> up <key>            ... and let it go
    <ms> shot <name>         DOSBox screenshot saved as <name>.png
    <ms> mem <name>          the emulated 16 MB of RAM saved as <name>.bin (file offset = physical address)
    <ms> mem <name> <s> <n>  only n bytes from physical address s (both hex)
    <ms> video               start DOSBox's video capture ...
    <ms> video <name>        ... stop it and save <name>.avi (with -Sound: with the sound)
    <ms> wav                 start DOSBox's sound capture (-Sound) ...
    <ms> wav <name>          ... stop it and save <name>.wav
    <ms> move <x> <y>        mouse to x,y in the game's 320x200 picture
    <ms> click <x> <y> [right]  move there and click
    <ms> type <text>         press the keys of the text (letters, digits, spaces)
    <ms> skip                ESC (ends a cutscene; frontend_check.exe does the same its own way)
    <ms> quit                end DOSBox
  Lines starting with # are ignored. Start captures 2 s or more after launch: an earlier Ctrl+F6 / Ctrl+Alt+F5 is
  lost, and the next one then starts the capture instead of stopping it (a capture is only readable once stopped).
  The same script runs on the remake with frontend_check.exe (scripts/frontend/run_pair.sh runs both).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File scripts\run_original.ps1 -Mission MISN-12B -Script keys.txt -OutDir out\orig
#>
param(
    [string]$Mission = "MISN-1A",
    [Parameter(Mandatory = $true)][string]$Script,
    [string]$OutDir = "out\original_shots",
    [string]$GameDir = "D:\Games\Strike Commander",
    [string]$WorkDir = "$env:TEMP\sc_original_work",
    [int]$Cycles = 25000,
    # DOS command line to run instead of "STRIKE.EXE <mission>"
    [string]$Command = "",
    # leave DOSBox at the DOS prompt when the command ends (to read an error)
    [switch]$KeepPrompt,
    # show DOSBox's window (default: hidden, headless)
    [switch]$Visible,
    # emulate the sound (mixer on, SDL audio to a null file) so "wav" and "video" record it; default: no sound at all
    [switch]$Sound,
    # files copied into the game folder of the work copy (saved games, ...), as given; others there are removed first
    [string[]]$Extra = @()
)
$ErrorActionPreference = "Stop"

$dosbox = Join-Path $GameDir "DOSBOX\DOSBox.exe"
$cdImage = Join-Path $GameDir "SC.dat"
if (-not (Test-Path $dosbox)) { throw "DOSBox not found: $dosbox" }
if (-not (Test-Path $cdImage)) { throw "CD image not found: $cdImage" }

# work copy of the game files (everything except the CD image and the GOG/DOSBox extras)
$game = Join-Path $WorkDir "game"
New-Item -ItemType Directory -Force $game | Out-Null
Get-ChildItem $GameDir -File | Where-Object {
    $_.Name -ne "SC.dat" -and $_.Extension -notin ".pdf", ".ico", ".lnk", ".hashdb", ".info", ".script" -and
    $_.Name -notlike "unins*" -and $_.Name -notlike "goggame*"
} | ForEach-Object { Copy-Item $_.FullName $game -Force }
Get-ChildItem $game -Filter *.SAV -File -ErrorAction SilentlyContinue | Remove-Item -Force -Confirm:$false
foreach ($x in $Extra) { Copy-Item $x $game -Force }

# STRIKE.EXE only runs under Origin's JEMM loader (SCCD.EXE; alone it prints "Type SC to run Strike Commander").
# "SCCD -g" starts the campaign front end (opttest.exe) with the DOS command tail "Fugitive    sc.cfg " (sc.cfg
# lists the TRE archives). The work copy of the loader starts strike.exe there instead, with the tail
# "sc.cfg <mission>": STRIKE.EXE's main (sub_14279) takes the last plain argument as the mission and flies it.
if ($Command -eq "") {
    $loader = Join-Path $game "SCCD.EXE"
    $bytes = [System.IO.File]::ReadAllBytes($loader)
    $old = [System.Text.Encoding]::ASCII.GetBytes([char]0x14 + "Fugitive    sc.cfg " + [char]0x0D)
    $newText = ("sc.cfg " + $Mission).PadRight(19).Substring(0, 19)
    $new = [System.Text.Encoding]::ASCII.GetBytes([char]0x14 + $newText + [char]0x0D)
    $at = -1
    for ($i = 0; $i -le $bytes.Length - $old.Length -and $at -lt 0; $i++) {
        $match = $true
        for ($j = 0; $j -lt $old.Length; $j++) { if ($bytes[$i + $j] -ne $old[$j]) { $match = $false; break } }
        if ($match) { $at = $i }
    }
    if ($at -lt 0) { throw "STRIKE command tail not found in the loader copy" }
    [Array]::Copy($new, 0, $bytes, $at, $new.Length)
    # SCCD -g starts the campaign front end ("opttest.exe ") with that tail; it is made to start strike.exe instead
    $oldName = [System.Text.Encoding]::ASCII.GetBytes("opttest.exe ")
    $newName = [System.Text.Encoding]::ASCII.GetBytes("strike.exe") + [byte[]](0, 0)
    $at2 = -1
    for ($i = 0; $i -le $bytes.Length - $oldName.Length -and $at2 -lt 0; $i++) {
        $match = $true
        for ($j = 0; $j -lt $oldName.Length; $j++) { if ($bytes[$i + $j] -ne $oldName[$j]) { $match = $false; break } }
        if ($match) { $at2 = $i }
    }
    if ($at2 -lt 0) { throw "front end name not found in the loader copy" }
    [Array]::Copy($newName, 0, $bytes, $at2, $newName.Length)
    [System.IO.File]::WriteAllBytes($loader, $bytes)
    $Command = "SCCD.EXE -g"
}

$OutDir = [System.IO.Path]::GetFullPath($OutDir)
New-Item -ItemType Directory -Force $OutDir | Out-Null
$capture = Join-Path $WorkDir "capture"
if (Test-Path $capture) { Remove-Item $capture -Recurse -Force -Confirm:$false }
New-Item -ItemType Directory -Force $capture | Out-Null

$conf = Join-Path $WorkDir "run.conf"
@"
[sdl]
fullscreen=false
output=surface
windowresolution=original
usescancodes=true
autolock=false
priority=higher,normal
[dosbox]
machine=svga_s3
captures=$capture
memsize=16
[render]
frameskip=0
aspect=false
scaler=normal2x
[cpu]
core=auto
cputype=auto
cycles=fixed $Cycles
[mixer]
nosound=$(if ($Sound) { "false`nrate=44100`nblocksize=1024" } else { "true" })
[midi]
mpu401=intelligent
mididevice=none
[sblaster]
sbtype=sb16
sbbase=220
irq=5
dma=1
hdma=5
[gus]
gus=false
[speaker]
pcspeaker=false
tandy=off
disney=false
[joystick]
joysticktype=none
[serial]
serial1=disabled
serial2=disabled
[ipx]
ipx=false
[autoexec]
@ECHO OFF
mount C "$game"
imgmount D "$cdImage" -t iso -fs iso
C:
if not exist C:\TURKEY.PAK copy D:\*.PAK C:\ > NUL
$Command
$(if ($KeepPrompt) { "" } else { "exit" })
"@ | Set-Content -Path $conf -Encoding ascii

Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class ScInput {
    // Keys are posted to the (hidden) SDL 1.2 windib window as WM_KEYDOWN / WM_KEYUP (WM_SYSKEY* while Alt is
    // held): SDL reads the scan code from lParam bits 16-23 (DOSBox usescancodes=true), so no focus is needed.
    [DllImport("user32.dll")] static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] static extern uint MapVirtualKey(uint code, uint type);
    // Emulated RAM (the memsize block DOSBox allocates as MemBase): found once by scanning the process's committed
    // regions for DOSBox's BIOS date at physical F000:FFF5, then read whole with ReadProcessMemory - a debugger's
    // memory dump without a debug build of DOSBox.
    [DllImport("kernel32.dll")] static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
    [DllImport("kernel32.dll")] static extern bool ReadProcessMemory(IntPtr p, IntPtr addr, byte[] buf, IntPtr size, out IntPtr read);
    [DllImport("kernel32.dll")] static extern IntPtr VirtualQueryEx(IntPtr p, IntPtr addr, out MBI info, IntPtr size);
    [StructLayout(LayoutKind.Sequential)] public struct MBI {
        public IntPtr BaseAddress; public IntPtr AllocationBase; public uint AllocationProtect; public uint pad0;
        public IntPtr RegionSize; public uint State; public uint Protect; public uint Type; public uint pad1;
    }
    public static IntPtr Proc = IntPtr.Zero;
    public static long RamBase = 0;
    public static long FindRam(int pid, int memMb) {
        if (Proc == IntPtr.Zero) { Proc = OpenProcess(0x0410, false, pid); }
        long need = (long) memMb << 20;
        long addr = 0;
        MBI m;
        byte[] probe = new byte[8];
        byte[] date = System.Text.Encoding.ASCII.GetBytes("01/01/92");
        while (VirtualQueryEx(Proc, (IntPtr) addr, out m, (IntPtr) Marshal.SizeOf(typeof(MBI))) != IntPtr.Zero) {
            long size = (long) m.RegionSize;
            if (m.State == 0x1000 && size >= 0x100000) {
                // the block may sit anywhere in the region: try each 4 KB-aligned start whose F000:FFF5 is inside
                for (long start = (long) m.BaseAddress; start + 0xFFFF5 + 8 <= (long) m.BaseAddress + size; start += 0x10) {
                    IntPtr read;
                    if (!ReadProcessMemory(Proc, (IntPtr) (start + 0xFFFF5), probe, (IntPtr) 8, out read)) { break; }
                    bool ok = true;
                    for (int i = 0; i < 8 && ok; i++) { ok = probe[i] == date[i]; }
                    if (ok && (long) m.BaseAddress + size - start >= need) { RamBase = start; return start; }
                    if (start - (long) m.BaseAddress > 0x10000) { break; }
                }
            }
            addr = (long) m.BaseAddress + size;
        }
        return 0;
    }
    public static bool DumpRam(int pid, int memMb, string path, long start, long length) {
        if (RamBase == 0 && FindRam(pid, memMb) == 0) { return false; }
        if (length <= 0) { start = 0; length = (long) memMb << 20; }
        byte[] buf = new byte[length];
        IntPtr read;
        if (!ReadProcessMemory(Proc, (IntPtr) (RamBase + start), buf, (IntPtr) buf.Length, out read)) { return false; }
        System.IO.File.WriteAllBytes(path, buf);
        return true;
    }
    // Mouse: WM_MOUSEMOVE / WM_LBUTTONDOWN / WM_LBUTTONUP / WM_RBUTTON* posted to the SDL window with client
    // coordinates. With autolock=false DOSBox passes the absolute position (fraction of the window) to its mouse
    // driver, which calls the game's int 33h handler.
    public static void Mouse(IntPtr hwnd, uint msg, int x, int y, int buttons) {
        PostMessage(hwnd, msg, (IntPtr) buttons, (IntPtr) ((y << 16) | (x & 0xFFFF)));
    }
    public static bool AltDown = false;
    public static void Key(IntPtr hwnd, ushort scan, ushort vkExt, bool extended, bool up) {
        uint vk = vkExt != 0 ? vkExt : MapVirtualKey(scan, 3);
        if (scan == 0x38) { AltDown = !up; vk = 0x12; }
        bool sys = AltDown || scan == 0x38;
        uint msg = up ? (sys ? 0x0105u : 0x0101u) : (sys ? 0x0104u : 0x0100u);
        long l = 1 | ((long) scan << 16);
        if (extended) l |= 1L << 24;
        if (sys && scan != 0x38) l |= 1L << 29;
        if (up) l |= (1L << 30) | (1L << 31);
        PostMessage(hwnd, msg, (IntPtr) vk, (IntPtr) (int) (uint) l);
    }
}
"@

# PC set-1 scan codes; E0-prefixed keys are flagged extended
$scan = @{
    "esc" = 0x01; "1" = 0x02; "2" = 0x03; "3" = 0x04; "4" = 0x05; "5" = 0x06; "6" = 0x07; "7" = 0x08; "8" = 0x09;
    "9" = 0x0A; "0" = 0x0B; "-" = 0x0C; "=" = 0x0D; "backspace" = 0x0E; "tab" = 0x0F; "q" = 0x10; "w" = 0x11;
    "e" = 0x12; "r" = 0x13; "t" = 0x14; "y" = 0x15; "u" = 0x16; "i" = 0x17; "o" = 0x18; "p" = 0x19; "[" = 0x1A;
    "]" = 0x1B; "enter" = 0x1C; "ctrl" = 0x1D; "a" = 0x1E; "s" = 0x1F; "d" = 0x20; "f" = 0x21; "g" = 0x22;
    "h" = 0x23; "j" = 0x24; "k" = 0x25; "l" = 0x26; ";" = 0x27; "'" = 0x28; "``" = 0x29; "shift" = 0x2A;
    "\" = 0x2B; "z" = 0x2C; "x" = 0x2D; "c" = 0x2E; "v" = 0x2F; "b" = 0x30; "n" = 0x31; "m" = 0x32; "," = 0x33;
    "." = 0x34; "/" = 0x35; "rshift" = 0x36; "alt" = 0x38; "space" = 0x39; "f1" = 0x3B; "f2" = 0x3C; "f3" = 0x3D;
    "f4" = 0x3E; "f5" = 0x3F; "f6" = 0x40; "f7" = 0x41; "f8" = 0x42; "f9" = 0x43; "f10" = 0x44; "kp7" = 0x47;
    "kp8" = 0x48; "kp9" = 0x49; "kp-" = 0x4A; "kp4" = 0x4B; "kp5" = 0x4C; "kp6" = 0x4D; "kp+" = 0x4E; "kp1" = 0x4F;
    "kp2" = 0x50; "kp3" = 0x51; "kp0" = 0x52; "f11" = 0x57; "f12" = 0x58
}
# E0-prefixed keys: scan code and Windows virtual key
$extended = @{ "up" = @(0x48, 0x26); "down" = @(0x50, 0x28); "left" = @(0x4B, 0x25); "right" = @(0x4D, 0x27);
    "home" = @(0x47, 0x24); "end" = @(0x4F, 0x23); "pgup" = @(0x49, 0x21); "pgdn" = @(0x51, 0x22);
    "ins" = @(0x52, 0x2D); "del" = @(0x53, 0x2E) }

function Send-Key([string]$name, [bool]$up) {
    $n = $name.ToLower()
    if ($scan.ContainsKey($n)) { [ScInput]::Key($script:hwnd, [uint16]$scan[$n], 0, $false, $up) }
    elseif ($extended.ContainsKey($n)) { [ScInput]::Key($script:hwnd, [uint16]$extended[$n][0], [uint16]$extended[$n][1], $true, $up) }
    else { throw "unknown key '$name'" }
}
function Send-Combo([string]$combo) {
    $parts = $combo.Split("+")
    foreach ($p in $parts) { Send-Key $p $false; Start-Sleep -Milliseconds 30 }
    Start-Sleep -Milliseconds 60
    [array]::Reverse($parts)
    foreach ($p in $parts) { Send-Key $p $true; Start-Sleep -Milliseconds 30 }
}

$commands = Get-Content $Script | Where-Object { $_.Trim() -ne "" -and -not $_.Trim().StartsWith("#") } | ForEach-Object {
    $f = $_.Trim() -split "\s+", 3
    [pscustomobject]@{ At = [int]$f[0]; Cmd = $f[1].ToLower(); Arg = $(if ($f.Count -gt 2) { $f[2] } else { "" }) }
} | Sort-Object At

# SDL 1.2's plain Windows driver (windib) takes posted key messages; the DirectX one reads DirectInput instead
$env:SDL_VIDEODRIVER = "windib"
# -Sound: SDL 1.2's disk audio driver writes the output to NUL (nothing is heard; DOSBox's captures are taken from its mixer)
if ($Sound) { $env:SDL_AUDIODRIVER = "disk"; $env:SDL_DISKAUDIOFILE = "NUL"; $env:SDL_DISKAUDIODELAY = "20" }
# headless: SDL 1.2 opens its window off screen, so nothing flashes before it is hidden
if (-not $Visible) { $env:SDL_VIDEO_WINDOW_POS = "-32000,-32000" }
$proc = Start-Process -FilePath $dosbox -ArgumentList "-conf `"$conf`" -noconsole" -WorkingDirectory (Split-Path $dosbox) -PassThru
$watch = [System.Diagnostics.Stopwatch]::StartNew()
$shots = @()
# headless: hide DOSBox's window as soon as it exists (it keeps running and capturing while hidden)
$script:hwnd = [IntPtr]::Zero
while ($script:hwnd -eq [IntPtr]::Zero -and $watch.ElapsedMilliseconds -lt 10000) {
    Start-Sleep -Milliseconds 5
    $proc.Refresh()
    $script:hwnd = $proc.MainWindowHandle
}
if ($script:hwnd -eq [IntPtr]::Zero) { Stop-Process -Id $proc.Id -Force -Confirm:$false; throw "DOSBox window not found" }
if (-not $Visible) { [ScInput]::ShowWindow($script:hwnd, 0) | Out-Null }
# DOSBox re-creates its window on video mode changes: follow the current one and hide it at once (checked every
# 10 ms while waiting, not only at the next command)
function Update-DosboxWindow {
    $proc.Refresh()
    if ($proc.MainWindowHandle -ne [IntPtr]::Zero -and $proc.MainWindowHandle -ne $script:hwnd) {
        $script:hwnd = $proc.MainWindowHandle
        if (-not $Visible) { [ScInput]::ShowWindow($script:hwnd, 0) | Out-Null }
    }
}
try {
    $quit = $false
    foreach ($c in $commands) {
        if ($quit) { break }
        while ($watch.ElapsedMilliseconds -lt $c.At) {
            if ($proc.HasExited) { throw "DOSBox exited early" }
            Start-Sleep -Milliseconds 10
            Update-DosboxWindow
        }
        Update-DosboxWindow
        switch ($c.Cmd) {
            "key"  { Send-Combo $c.Arg }
            "down" { Send-Key $c.Arg $false }
            "up"   { Send-Key $c.Arg $true }
            "shot" {
                $before = @(Get-ChildItem $capture -Filter *.png).Count
                Send-Combo "ctrl+f5"
                $deadline = $watch.ElapsedMilliseconds + 3000
                while (@(Get-ChildItem $capture -Filter *.png).Count -le $before -and $watch.ElapsedMilliseconds -lt $deadline) { Start-Sleep -Milliseconds 50 }
                $png = Get-ChildItem $capture -Filter *.png | Sort-Object LastWriteTime | Select-Object -Last 1
                if ($png -ne $null -and @(Get-ChildItem $capture -Filter *.png).Count -gt $before) {
                    Start-Sleep -Milliseconds 100
                    $dest = Join-Path $OutDir ($c.Arg + ".png")
                    Copy-Item $png.FullName $dest -Force
                    $shots += $dest
                    Write-Output ("{0,7} ms  shot {1}" -f $watch.ElapsedMilliseconds, $dest)
                } else {
                    Write-Output ("{0,7} ms  shot {1} FAILED (no capture)" -f $watch.ElapsedMilliseconds, $c.Arg)
                }
            }
            # DOSBox video capture on / off (Ctrl+Alt+F5, ZMBV .avi at the VGA refresh rate), copied as <name>.avi
            "video" {
                Send-Combo "ctrl+alt+f5"
                if ($c.Arg -ne "") {
                    Start-Sleep -Milliseconds 3000
                    $avi = Get-ChildItem $capture -Filter *.avi | Sort-Object LastWriteTime | Select-Object -Last 1
                    if ($avi -ne $null) {
                        $dest = Join-Path $OutDir ($c.Arg + ".avi")
                        Copy-Item $avi.FullName $dest -Force
                        Write-Output ("{0,7} ms  video {1}" -f $watch.ElapsedMilliseconds, $dest)
                    }
                }
            }
            # DOSBox sound capture on / off (Ctrl+F6, the mixer's output as .wav), copied as <name>.wav
            "wav" {
                Send-Combo "ctrl+f6"
                if ($c.Arg -ne "") {
                    Start-Sleep -Milliseconds 2000
                    $wav = Get-ChildItem $capture -Filter *.wav | Sort-Object LastWriteTime | Select-Object -Last 1
                    if ($wav -ne $null) {
                        $dest = Join-Path $OutDir ($c.Arg + ".wav")
                        Copy-Item $wav.FullName $dest -Force
                        Write-Output ("{0,7} ms  wav {1}" -f $watch.ElapsedMilliseconds, $dest)
                    }
                }
            }
            "mem" {
                # the emulated 16 MB as a flat file (physical address = file offset), or "mem <name> <start> <length>"
                # (hex) for that range only
                $m = $c.Arg -split "\s+"
                $dest = Join-Path $OutDir ($m[0] + ".bin")
                $mstart = 0; $mlen = 0
                if ($m.Count -ge 3) { $mstart = [Convert]::ToInt64($m[1], 16); $mlen = [Convert]::ToInt64($m[2], 16) }
                if ([ScInput]::DumpRam($proc.Id, 16, $dest, $mstart, $mlen)) {
                    Write-Output ("{0,7} ms  mem {1} (RAM at 0x{2:X})" -f $watch.ElapsedMilliseconds, $dest, [ScInput]::RamBase)
                } else {
                    Write-Output ("{0,7} ms  mem {1} FAILED (emulated RAM not found)" -f $watch.ElapsedMilliseconds, $c.Arg)
                }
            }
            # mouse, in the game's 320x200 coordinates (the window is 640x400: scaler normal2x)
            "move" {
                $m = $c.Arg -split "\s+"
                [ScInput]::Mouse($script:hwnd, 0x0200, [int]$m[0] * 2 + 1, [int]$m[1] * 2 + 1, 0)
            }
            "click" {
                $m = $c.Arg -split "\s+"
                $x = [int]$m[0] * 2 + 1; $y = [int]$m[1] * 2 + 1
                $right = $m.Count -ge 3 -and $m[2] -eq "right"
                [ScInput]::Mouse($script:hwnd, 0x0200, $x, $y, 0)
                Start-Sleep -Milliseconds 120
                if ($right) { [ScInput]::Mouse($script:hwnd, 0x0204, $x, $y, 2) } else { [ScInput]::Mouse($script:hwnd, 0x0201, $x, $y, 1) }
                Start-Sleep -Milliseconds 150
                if ($right) { [ScInput]::Mouse($script:hwnd, 0x0205, $x, $y, 0) } else { [ScInput]::Mouse($script:hwnd, 0x0202, $x, $y, 0) }
            }
            # skip a cutscene (frontend_check: the same through its own path)
            "skip" { Send-Combo "esc" }
            # type letters, digits and spaces (one key each, shift for nothing: the game takes them as typed)
            "type" { foreach ($ch in $c.Arg.ToLower().ToCharArray()) { if ($ch -eq " ") { Send-Combo "space" } else { Send-Combo ([string]$ch) }; Start-Sleep -Milliseconds 40 } }
            "quit" { $quit = $true }
            default { throw "unknown command '$($c.Cmd)'" }
        }
    }
} finally {
    if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force -Confirm:$false }
}
Write-Output ("done: {0} screenshot(s) in {1}" -f $shots.Count, $OutDir)
