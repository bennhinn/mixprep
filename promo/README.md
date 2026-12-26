# The MixPrep promo film

A 26 second film, 1920x1080 at 24 frames a second, made entirely by the code in this folder. The app
itself does not use anything here.

| Time | File | What happens | Headline |
|---|---|---|---|
| 0–3 s | `film/s1.py` | Raw stem files flutter down onto a desk | Messy stems? |
| 3–6 s | `film/s2.py` | File names flip into clean names | Named. |
| 6–9 s | `film/s3.py` | Tracks sort themselves into the app's window | Grouped. |
| 9–12 s | `film/s4.py` | One press on Set levels turns every trim | Levelled. |
| 12–15 s | `film/s5.py` | Pan pucks slide left and right | Panned. |
| 15–18 s | `film/s6.py` | The final check unrolls and ticks off eight items | Checked. |
| 18–21 s | `film/s7.py` | 20 stems go into 8 group folders | Ready to mix. |
| 21–26 s | `film/s8.py` | The logo | From messy stems to ready to mix. |

The music runs at 80 BPM, so a bar is 3 seconds and every cut is on a bar.

## Make it again

You need Python 3.13 and FFmpeg. Blender comes as a Python package, so it does not have to be installed.

```bash
python3.13 -m venv promo/.venv && promo/.venv/bin/pip install -r promo/requirements.txt
```

The sound, about a minute:

```bash
cd promo/music && ../.venv/bin/python stems.py "Midnight Run" mix.npy && ../.venv/bin/python mixdown.py
```

The pictures. This took 80 minutes on 4 processor cores. It skips frames that are there already, so you can
stop it and start it again:

```bash
cd promo/film && ../.venv/bin/python seq.py final 1600 6 1 0 s1 s2 s3 s4 s5 s6 s7 s8
```

Pictures and sound together:

```bash
cd promo/film && ../.venv/bin/python assemble.py final MixPrep-promo.mp4 1920 1080
```

## Make it on GitHub, much faster

The workflow **Promo film** divides the frames over 18 of GitHub's machines and puts the film together at the end.
That is free while this repository is public. There are 20 machines at a time, and the app's own builds use the
same ones.

- **Start it:** on `main`, with **Run workflow** on the Actions page. On another branch, push a change to
  `promo/render.json`.
- **Get the film:** at the bottom of the finished run's page, under Artifacts, for 14 days.
- **Settings:** `render.json` has the width of the pictures, the samples for each pixel, and the number of
  machines. 1600 and 6 is the film as it was first made. For a quick look, take 480 and 2.
- **A part that failed:** **Re-run failed jobs** on the run's page, within a day. The other parts stay.

## Change something

- **A headline:** change its text in the `letters('...')` line of that scene. Look at a frame with
  `python still.py s2 50 640 8`, which writes `stills/s2_050.png`, and check that the word stays in the picture
  with `python check_headlines.py s2`. Then delete that scene's frames from `final/` and run `seq.py` again.
- **Colours, letters, props, light and camera:** `film/kit.py`.
- **The music:** `music/stems.py` writes the notes and sounds, `music/mixdown.py` balances them and adds the
  sound effects. After changing the stems, run `python film/env.py "music/Midnight Run"`, because the meters in
  `s4.py` follow them. For other music, replace `music/soundtrack.wav` with a file of 26 seconds.
- **A broken frame:** `python check_frames.py final` finds one.

## What comes from the app

`capture/` builds a small program from MixPrep's own source, opens the 20 stems in it, and saves pictures of
the window and what it found out about each stem: names, groups, colours, levels and the final check. The film
uses `capture/shots/list_empty_light.png` and `mixed.json`. The words in `s6.py` were copied by hand from
`checks.json`.

These come from version 0.26. The button **Export stems** in `s7.py` is the one in the export window.

To take the pictures again on Linux:

```bash
cmake -S promo/capture -B promo/capture/build && cmake --build promo/capture/build --target capture -j4
```

```bash
cd promo && HOME=$PWD/capture/home xvfb-run -a -s "-screen 0 1920x1200x24" capture/build/capture_artefacts/Release/capture "$PWD/music/Midnight Run" "$PWD/capture/shots" 1440 944
```

Delete `capture/shots/Edits` before you run it a second time, or MixPrep brings back the edits of the first.
