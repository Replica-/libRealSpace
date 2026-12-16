"""Side-by-side comparison of an original run (scripts/run_original.ps1) and a remake run (frontend_check.exe) of
the same front-end script.

  python scripts/frontend/compare.py ORIG_DIR REMAKE_DIR OUT_PREFIX [--offset S] [--orig-video NAME] [--orig-wav NAME]

Writes
  OUT_PREFIX_pairs.png   every shot present in both runs: original (left) | remake (right), with the shot name and
                         the share of pixels that differ by more than 24 (of 255) in any channel
  OUT_PREFIX_pairs.txt   the same numbers as text
  OUT_PREFIX_sbs.mp4     (when both runs have video) original | remake side by side, 640x200 at 2x = 1280x400;
                         sound: original in the left ear, remake in the right ear
--offset S: seconds to drop from the start of the original's video and sound (its capture starts later than the
remake's, which starts at the end of loading); default 0.
"""
import argparse
import os
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw


def load(path):
    return np.asarray(Image.open(path).convert("RGB"), dtype=np.int16)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("orig")
    ap.add_argument("remake")
    ap.add_argument("out")
    ap.add_argument("--offset", type=float, default=0.0)
    ap.add_argument("--orig-video", default=None)
    ap.add_argument("--orig-wav", default=None)
    ap.add_argument("--cols", type=int, default=4)
    a = ap.parse_args()

    names = sorted(os.path.splitext(f)[0] for f in os.listdir(a.orig) if f.endswith(".png"))
    rem = {os.path.splitext(f)[0] for f in os.listdir(a.remake) if f.endswith(".bmp")}
    pairs = [n for n in names if n in rem]
    lines = []
    tiles = []
    for n in pairs:
        o = load(os.path.join(a.orig, n + ".png"))
        r = load(os.path.join(a.remake, n + ".bmp"))
        if o.shape != r.shape:
            r = np.asarray(Image.fromarray(r.astype(np.uint8)).resize((o.shape[1], o.shape[0]), Image.NEAREST), dtype=np.int16)
        diff = (np.abs(o - r).max(axis=2) > 24).mean()
        lines.append(f"{n}\t{diff * 100:5.1f}%")
        tile = Image.new("RGB", (o.shape[1] * 2 + 4, o.shape[0] + 12), (40, 40, 40))
        tile.paste(Image.fromarray(o.astype(np.uint8)), (0, 12))
        tile.paste(Image.fromarray(r.astype(np.uint8)), (o.shape[1] + 4, 12))
        ImageDraw.Draw(tile).text((2, 0), f"{n}  diff {diff * 100:.0f}%", fill=(255, 255, 0))
        tiles.append(tile)
    with open(a.out + "_pairs.txt", "w") as f:
        f.write("\n".join(lines) + "\n")
    if tiles:
        cols = a.cols
        tw, th = tiles[0].size
        rows = (len(tiles) + cols - 1) // cols
        sheet = Image.new("RGB", (cols * tw, rows * th), (0, 0, 0))
        for i, t in enumerate(tiles):
            sheet.paste(t, ((i % cols) * tw, (i // cols) * th))
        sheet.save(a.out + "_pairs.png")
    print(f"{len(pairs)} pairs -> {a.out}_pairs.png")

    ov = os.path.join(a.orig, a.orig_video + ".avi") if a.orig_video else None
    ow = os.path.join(a.orig, a.orig_wav + ".wav") if a.orig_wav else None
    rv = os.path.join(a.remake, "video_raw.mp4")
    rw = os.path.join(a.remake, "sound.wav")
    if ov and os.path.exists(ov) and os.path.exists(rv):
        # the original's video sound when it has one, else its wav
        osnd = ow if ow and os.path.exists(ow) else ov
        cmd = ["ffmpeg", "-v", "error", "-y",
               "-ss", str(a.offset), "-i", ov,
               "-i", rv,
               "-ss", str(a.offset), "-i", osnd,
               "-i", rw,
               "-filter_complex",
               "[0:v]scale=640:400:flags=neighbor,fps=30,setsar=1[l];"
               "[1:v]scale=640:400:flags=neighbor,fps=30,setsar=1[r];"
               "[l][r]hstack=inputs=2[v];"
               "[2:a]pan=mono|c0=0.5*c0+0.5*c1[al];[3:a]pan=mono|c0=0.5*c0+0.5*c1[ar];"
               "[al][ar]join=inputs=2:channel_layout=stereo[a]",
               "-map", "[v]", "-map", "[a]", "-shortest",
               "-c:v", "libx264", "-preset", "veryfast", "-crf", "20", "-pix_fmt", "yuv420p",
               "-c:a", "aac", "-b:a", "160k", a.out + "_sbs.mp4"]
        subprocess.run(cmd, check=True)
        print(f"video -> {a.out}_sbs.mp4")


if __name__ == "__main__":
    sys.exit(main())
