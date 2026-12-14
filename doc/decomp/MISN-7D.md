# MISN-7D: the remake against GOG's original (2026-12-15, done: agrees)

Same keys as `MISN-8B.md`. Original: `fight_log.py 30 200 out/m7d/fight1.txt` from the start; `fly_save.py 63
misn7d_jump2` (after the second press), then from that state `M3C_NOW=1 m3c_watch.py 220 3 out/m7d/orig2.txt` and
`sam8a/misstrack.py 240 out/m7d/miss1.txt`. (An `M3C_EARLY` run from the start read garbage from the second
fly-by on: don't sample through the fly-by.) Remake: autotest `m7d.txt` (= `m8a.txt`), `m7d_a.out`,
`m7d_autotest.log`.

## The mission

San Francisco. The player (F-16, Mavericks) and Billy; the enemies are GOGOON / GOGOONR / GOGOONA pilots in F-15s
(they show as F-15xxxx in the original's object names), two in the scene on the way to the refinery, more at the
target area.

## Agrees

- First press: onto NAV 1 at (-30000, 5000, 0) in both. Second press: stops on the way in the Goons' scene, original
  (-26793, 2174, -121201), remake (-26840, 2166, -120117).
- The scene's near Goon starts about 1 km (original 974 m) / 2 km (remake) ahead, comes at the player and passes
  within 300-500 m; the far one (original 11.2 km, remake 12.4 km) comes head-on and attacks, closest 652 m after
  22 s (remake 0.6 km after 26 s), then climbs away and takes on Billy, who in both breaks off to chase the Goons.
- The near Goon then falls behind and pursues the hands-off player from behind at the same rate (original 7.3 ->
  4.0 km over 60 s, remake 4.5 -> 2.5 km over 40 s, then inside 1 km with gun bursts).
- Its Sidewinders from the tail mostly miss in both: from the state the original's two passed at 141 and 47 m,
  the remake's three at 42-103 m (seeker lost past the 40 deg cone). In the run from the start the original's
  Goon launched four (one every 30 s) and three hit without killing the player, who later collided with that Goon
  (both hit handlers, the Goon's kill). The remake's player took two gun hits in 500 s.

## Difference seen, not chased

After the first pass the original's near Goon zoom-climbed (04h, about 6 s) before its pursuit turn, so its 180
took about 22 s and it fell 7.3 km behind; the remake's scored the zoom 4 against the pursuit's 6 and turned at
once (about 10 s, 4.5 km behind). GOG's zoom score gets +2 when the height above ground is under 1000
(GOG_AI_BEHAVIOURS.md, type 4); both Goons passed at 1000-1230 m above the ground, so the choice is geometry, not a
rule difference. Its turn rate and speed afterwards agree (minimum 111 m/s original, 126 remake; about 8-10 m/s^2
back up).
