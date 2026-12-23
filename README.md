<img src="app/icon/logo.png" width="96" alt="">

# MixPrep

Names, groups, orders and checks a folder of stems, then exports them to a folder of their own.
Originals are never changed, and every stem keeps its start point and length.

## Get the Windows app

Open the latest successful run under **Actions**, download **MixPrep-Windows** at the bottom of
the page, extract it and start `MixPrep.exe`. Then drop a folder of stems into the window.

- Double-click a name (or press F2) to change it.
- Drag stems to reorder them or move them to another group, or right-click to pick a group.
  Ctrl-click and Shift-click select several.
- **To check** shows only the stems with a note, and those where the group is a guess.
- The sun and moon at the top right switch between a light and a dark look.
- Space plays and pauses. Click in the large waveform to listen from there.
  **Selected** plays the stems you select, and picking others while it plays goes on from the same
  moment. **Song** plays all stems together, with mute (M) and solo (S) for each one. They only
  change what you hear: every stem is exported. If the stems are too loud together, playback is
  turned down, never the files.
- The opening animation can be skipped with a click or a key, and turned off on the start screen.
- Ctrl+Z undoes, Ctrl+Y redoes, and **Reset** goes back to the suggestions.

The waveforms are scaled to fill their clips, so quiet stems can be read too. They don't show how
loud a stem is, and the stems themselves keep their level.

Changes are remembered per folder in your user profile, never in the stems folder. The
command-line tool doesn't use them.

## Build

Needs CMake 3.22+, a C++17 compiler (Xcode on Mac, Visual Studio on Windows) and an
internet connection the first time, to fetch JUCE.

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

The app is in `build/MixPrepApp_artefacts/Release`, the command-line tool in
`build/mixprep_artefacts/Release`.

On Linux you also need `libasound2-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev
libxrender-dev libfreetype-dev libfontconfig1-dev`.

## Command-line tool

    mixprep "path/to/stems"                     report, then asks whether to export
    mixprep scan "path/to/stems"                report only
    mixprep export "path/to/stems"              export without asking
    mixprep export "path/to/stems" --to "D:/Mix" --mono --mute-gaps
    mixprep rules > my-rules.json               then use --rules my-rules.json

On Windows you can also drop a folder of stems onto `mixprep.exe`.

Each group gets its own folder, such as `01 Drums` (`--flat` puts everything in one). `--song` also
writes a `.dawproject` file, which Studio One 6.5+ (Pro), Fender Studio Pro, Cubase 14 and Bitwig can
open as a song: groups are folder tracks, faders are at 0 dB and every clip starts at zero.
Each folder plays through its own bus, such as Drum Bus (`--no-buses` leaves those out).
It holds its own copy of the audio, up to 4 GB. Its tempo is 120, since stems don't carry one.

Exporting again replaces the last export in that folder. New files are finished and checked first.
Files MixPrep didn't make stay, unless they have the same name as a new one.

Files are copied byte for byte unless you turn on:

- `--mono`: stereo files whose two sides are the same become mono. Some DAWs play a centred
  mono file quieter than the same stereo file, depending on their pan law.
- `--mute-gaps`: silences steady hiss or hum in gaps of 1 second or more. It keeps 0.2 s before
  and at least 0.5 s after each part, and skips a file when it isn't sure. It doesn't remove headphone bleed.

Changed files are saved as WAV at the same sample rate and bit depth. Every exported file is
read back and compared with its original. `MixPrep report.txt` in the new folder lists it all.

A `?` marks a group that is a guess. Files with no known word go to Unsorted.

## Naming rules

`rules/default.json` holds all the vocabulary. Each instrument has a `label`, a `group`, the
`aliases` that mean it, and a `strength` that settles names with several instruments:

- `weak`: loses to any other instrument ("Gtr Room" is a guitar)
- `strong`: the usual; on a tie the last word wins ("Bass Vocal" is a vocal)
- `override`: always wins ("Snare Verb" is an effect)

`generic: true` drops the word when a more specific one is present ("Drum OH" is "Overhead").

## Known limits

- Clipping is only found at full scale, not when a clipped file was turned down afterwards.
- M4A, WMA and other formats JUCE can't read are listed but not checked.

## Tests

    ctest --test-dir build -C Release --output-on-failure
    python3 tests/make_messy_session.py some-new-folder

The second line makes a folder of generated stems with known problems to scan by hand.

## Layout

- `engine/`: names, audio checks and reports; no interface code, so the app and a plugin can share it
- `app/`: the window
- `cli/`: the command-line tool
- `rules/`: the built-in naming rules

JUCE is licensed under AGPLv3 or the commercial JUCE licence. Choose one before distributing.

## Font

The app contains [Nunito](https://github.com/googlefonts/nunito), under the SIL Open Font License
(`app/fonts/Nunito-OFL.txt`).
