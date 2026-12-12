# Runs the headless objective check on every mission of the campaign's winning path.
# Each mission runs in its own process (a crash in one does not stop the others), first as an air-only run (enemy
# aircraft destroyed), then, if that is not a win, as a strike run (enemy ground objects at the nav points destroyed too),
# then as a "neutral" strike run that also destroys neutral objects with a destroy script (MISN-4B's depots; many such
# objects are civilians whose loss lowers the pay, so this mode is only the last resort).
# Run from the folder that holds campaign_check.exe, SC.DAT and assets\.
# By default a 15-mission sample spread over the campaign (air fights, strikes, escort, aces); -Full runs all 27.
param(
    [string[]]$Missions = @(),
    [switch]$Full,
    [int]$Minutes = 45,
    [string]$LogDir = 'mission_logs',
    # per-mission limits under -Minutes. MISN-5A for the time being: since the fixed 25.6 Hz tick one TU-20 is never
    # destroyed by the gun: from minute 1.3 the gun hits it ~13 times a tick and each hit throws debris, so the work
    # per tick keeps growing (10 game minutes took 45+ min); 2 minutes covers the kills up to the TU-20s. The
    # air win took 6.4 game minutes before
    [hashtable]$MissionMinutes = @{ 'MISN-5A' = 2 }
)
if ($Missions.Count -eq 0) {
    if ($Full) {
        $Missions = @('MISN-1A','MISN-1B','MISN-1C','MISN-2A','MISN-3A','MISN-3B','MISN-3C','MISN-5A','MISN-5B',
            'MISN-5BB','MISN-5C','MISN-7A','MISN-7B','MISN-7C','MISN-7D','MISN-8A','MISN-8B','MISN-8C','MISN-9AA',
            'MISN-9B','MISN-12A','MISN-12B','MISN-13A','MISN-13B','MISN-14A','MISN-14B','MISN-15A')
    } else {
        $Missions = @('MISN-1A','MISN-1C','MISN-2A','MISN-3A','MISN-3C','MISN-5A','MISN-5BB','MISN-7A','MISN-7C',
            'MISN-8A','MISN-8B','MISN-9B','MISN-12B','MISN-13A','MISN-15A')
    }
}
New-Item -ItemType Directory -Force $LogDir | Out-Null
$results = @()
foreach ($m in $Missions) {
    $final = $null
    foreach ($mode in @('air', 'strike', 'neutral')) {
        $log = Join-Path $LogDir "$m.$mode.log"
        $limit = if ($MissionMinutes.ContainsKey($m)) { [math]::Min($Minutes, $MissionMinutes[$m]) } else { $Minutes }
        $args = @('--mission', $m, '--minutes', $limit)
        if ($mode -eq 'strike') { $args += '--strike' }
        if ($mode -eq 'neutral') { $args += '--strike-neutral' }
        $p = Start-Process -FilePath .\campaign_check.exe -ArgumentList $args -NoNewWindow -Wait -PassThru `
            -RedirectStandardOutput $log -RedirectStandardError "$log.err"
        $line = Select-String -Path $log -Pattern '^RESULT' | Select-Object -Last 1
        if ($null -eq $line) {
            $final = "RESULT $m.IFF mode=$mode status=CRASHED exit_code=$($p.ExitCode)"
        } else {
            $final = $line.Line
        }
        Write-Host $final
        if ($final -match 'status=WON') { break }
    }
    $results += $final
}
$results | Set-Content -Encoding utf8 (Join-Path $LogDir 'summary.txt')
