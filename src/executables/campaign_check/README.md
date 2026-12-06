# campaign_check — headless Strike Commander campaign checker

Runs the game's own campaign and mission code with no window, sound or input, to answer
"can the campaign be finished?". Run it from a folder that holds `SC.DAT` and `assets/`
(the same folder `neosc` runs from), with the game DLLs next to it.

## Campaign walk

```
campaign_check [--success-only] [--max-states N] [--report FILE]
               [--pay RESULTS.txt] [--strict-money] [--lose MISN-12B,...] [--op37-failed]
campaign_check --dump-node N
```

`SCGameFlow` is subclassed: screens, sounds and waits become log lines, everything else
(script interpreter, flags, mission choice, mission reports, campaign changes) is the real code.
Every hotspot the player could click is tried, every contract question is answered yes and no,
and every flight is answered won (and, without `--success-only`, lost). The search is best-first
on missions won. The report gives the shortest route to the victory ending (midgame 36 + credits).

- `--pay FILE` uses each mission's real pay (the `RESULT` lines of the mission checks below).
- `--strict-money` makes an empty bank at `CHECK_BALANCE` end the campaign, as in the game
  (without it, it is only reported).
- `--lose A,B` forces those missions to always be lost.
- `--op37-failed` reads gameflow opcode 37 as "last mission failed" (its meaning before commit 13210b0).

## Mission check ("god mode")

```
campaign_check --mission MISN-1A [--minutes 45] [--strike] [--dump-progs]
campaign_check --extract MISN-1A.IFF out.iff
run_missions.ps1 [-Missions ...] [-Minutes 45] [-LogDir dir]
```

The mission runs in the real `SCMission` / `SCPlane` / AI code at 30 ticks per simulated second.
The player cannot die, jumps along the nav points and then every mission area, destroys active
enemy aircraft anywhere (and, with `--strike`, enemy ground objects near it) through
`SCMissionActors::hasBeenHit`, and lands on the touchdown spot of its own `OBJ_LAND` order once
a dry run of the end-of-mission program says success (or at the time limit). The mission's own
scripts decide the outcome.

"Cannot die" is enforced in the player's hit handler (`SCMission::invulnerable_player`, set only by this tool): a
hit that would destroy the jet is counted (`player_shot_down` in the RESULT line) and the jet is repaired before the
kill can run the player's "on destroyed" program. Each jump also removes enemy missiles still aimed at the player,
which could not follow a teleport and would otherwise fly on into whatever lay ahead. This shows a mission's goals can be completed in the engine, not that
a human can win its fights; landing physics are not exercised (the jet is put on the ground).
