<img src="app/icon/logo.png" width="96" alt="">

# MixPrep

Names, groups, orders and checks a folder of stems, sets up a static mix, then exports them to a
folder of their own.
Originals are never changed, and every stem keeps its start point and length.

## Get the Windows app

Open the latest successful run under **Actions**, download **MixPrep-Setup.exe** at the bottom of the page and
start it. It installs MixPrep for your Windows user, without an administrator. Then drop a folder of stems
into the window, or press **Try the demo song**.

- Windows may say that it protected your PC, because the installer isn't signed yet. Choose **More info**, then
  **Run anyway**.
- To update, run the new installer. Your changes to songs, your colours and your reference tracks stay.
- To remove it, go to **Settings > Apps > Installed apps**. Your stems, exports and MixPrep settings stay.
- **MixPrep-Windows** on the same page is the app without an installer, together with the command-line tool.

### Home

MixPrep opens with your songs: the ones you opened before, with whether they are exported, and for which DAW.

- Click a song to go on with it. The names, groups, order, colours and mix you gave it come back.
- **Changed since export** means that your names or mix, or the stems themselves, aren't the ones you exported.
- Moved or renamed a song's folder? Open it from its new place, and your names and mix come along. MixPrep knows
  the stems by their audio, so renamed files are fine too. **Find the folder** in the list does the same. A copy
  of a song, with the first one still there, starts on its own.
- Right-click a song to show its folder or take it off the list. That deletes nothing: open the folder again, and
  everything is back.
- **Try the demo song** makes a short song with untidy stems, in the folder *MixPrep demo song* in your Music folder.
- The menu at the top right of a song goes back to your songs, opens another folder (Ctrl+O), the settings or the help.

### Stems

- Double-click a name (or press F2) to change it.
- Drag stems to reorder them or move them to another group, or right-click to pick a group or make a new one.
  Ctrl-click and Shift-click select several. Right-click the group itself for its name, colour and place.
- **To check** shows only the stems with a note, and those where the group is a guess.
- **Cut silence** finds where nothing plays, for every stem or the ones you select, and shows what stays. You hear it
  right away, and nothing counts until you press **Use these cuts**. In your song file each part is then a clip of its
  own, at its own place. The audio files stay whole, so in your DAW you can drag the end of a clip to get more of it back.
  - **Silence below** is the level that counts as silence, for each stem: just above its own noise. Drag it up when
    headphone bleed stays, or down when something quiet goes. Double-click for the suggestion.
  - **Shortest pause**: pauses that are shorter stay in, so a phrase or a beat stays in one piece. **Room before** and
    **Room after** keep breaths and the ends of notes.
  - **Hear what's cut** plays only what goes, to check that nothing you need is in there.
  - Untick a stem to leave it whole. Press **Cut silence** again to change the cuts later.
- **Align** puts the stems under each other on one timeline, for microphones that recorded the same thing. See below.
- The sun and moon at the top right switch between a light and a dark look.
- The round dot next to a stem's name chooses a colour for that stem or its whole group. You can also
  right-click a stem or a group, or click a group's name in the mixer. These colours go into the song
  file. MixPrep's groups keep their colour in every song; those of a stem and of your own buses belong to that folder.
- Space plays and pauses. Click in the large waveform to listen from there.
- Drag across the waveform to loop that part, in the mixer too. Drag its ends to change it, or the bar
  along its top to move it. The loop button (or L) turns it on and off, `[` and `]` set its start and end to
  what you hear right now, and Shift+Space goes back to its start. The loop is only for listening.
- **Selected** plays the stems you select, and picking others while it plays goes on from the same
  moment. **Song** plays all stems together, with mute (M) and solo (S) for each one. Solo only
  changes what you hear. Mutes also go into the export, but every stem is exported. If the stems are too loud together here, playback is
  turned down, never the files. In the mixer it isn't.
- All stems of the folder stay ready while you change between the list, the mixer, **Selected** and **Song**, so
  nothing has to load again. When the time shows *Loading...*, playback waits for the drive, and MixPrep
  tells you when the drive is too slow for that many stems.
- The opening animation can be skipped with a click or a key, and turned off in the settings.
- Ctrl+Z undoes, Ctrl+Y redoes, and **Reset** goes back to the suggestions, or puts the mixer back at zero.

### Align

Two microphones on one drum, or a bass DI and its amp, record the same sound a few milliseconds apart. Together
they then sound thin. **Align** in the stems view finds those stems, shows how far apart they are, and lines them up.
Nothing moves until you do it, and nothing counts until you press **Use this**.

- Choose a pair on the right to see both waves up close, on the same hit. **Line them up** moves the one that is late,
  and turns it around when it is upside down. **Line up all** does that for every pair, except for microphones that
  are further away, such as a room: their delay is what makes the room sound large.
- Or drag a wave sideways, use the arrows next to the number, or the left and right keys for one sample at a time
  (ten with Shift). **Ø** turns the polarity around.
- **How well they fit** compares both waves, before and now. **Hear before** switches between the two while you listen, and
  the loop is already on the part you see.
- The line under the title picks which stem to compare with, also one that MixPrep didn't find.
- Every file keeps its start and its length. Only the sound inside moves, by at most 100 ms, and MixPrep says so when that pushes
  something you can hear out of the file. Your original files don't change: the move goes into the exported copies.
- Zoom with Ctrl and the mouse wheel, the slider, or + and -. 0 shows the whole song. The wheel with Shift moves along the song.
  Drag along the ruler to loop a part.
- **Grid** shows bars or time. For bars, set the song's tempo and beats per bar, or press **Tap** (T) along with the
  music. Bar 1 is at the start of the files. The tempo stays with the song and goes into the song file for your DAW.
  Without one, that says 120, and it never changes the audio.

### Settings

**Settings** (Ctrl+,) is at the top right of the start screen, and in the menu of a song. Music goes on playing there.

- **Sound**: which output you listen through, and which pair of it when it has more than two. **The same as
  Windows** changes along with Windows, also while playing. When the output you chose isn't connected, you hear
  Windows' own until it is back. **Play a test sound** goes left, right, then both sides. There is no buffer size
  to choose, because Windows sets it for programs that share an output. This is only for listening and never
  changes an export.
- **Look**: light, dark or the same as Windows, the colour of the app, the colour of each group in every song,
  and the opening animation.
- **Export**: the DAW that the export window starts with, and where exports go: next to the stems, or always in one
  folder that you choose. There every song gets a folder of its own. When two songs have a folder with the same
  name, such as *Stems*, the second gets a number, so one never replaces the other.
- **Songs**: go on with the last song when MixPrep starts, open the folder with your names and mixes, or clear the
  list of songs. Clearing it deletes no stems, exports or mixes.

### Help

**Help** (F1) is at the top right of the start screen, and in the menu of a song. F1 works everywhere, except while
a song opens or exports.

- **Shortcuts**: every key, and what it does.
- **How it works**: a song in three steps.
- **About**: the version, what's new in it, and the licences of what MixPrep is made with.
- **Report a problem**: writes down the version, the window, the sound output, the size of the song and the last
  warnings. You add what went wrong, read the rest and delete what you want, then copy it. It has no audio in it, and
  no names of songs or stems, except where one of those warnings is about them. MixPrep sends nothing by itself. **Copy it and
  open GitHub** opens a page where you can paste it, which everyone can read.

### Mixer

**Mixer** (F3) has a strip for every stem, with its group's bus on the left of them. Nothing changes
the sound until you move it or press **Set levels**.

A bus and its group are one thing: in your DAW it's a folder track with its own bus.

- **Add bus** makes an empty one. To make one with stems in it, select their strips, right-click and choose **New bus...**
- Send stems to a bus by dragging a strip by its name, or right-click it and pick the bus.
- Double-click the name of any bus or stem to change it (F2 for the selected stem).
- Drag a bus by its name to put it somewhere else. Click or right-click it for its colour and more.
- **Remove bus** is for the ones you made. Their stems go back to the groups they came from.
- An empty bus goes into the song file too, ready for what you add in your DAW.

You decide how much of it you see. This is kept with the song, and doesn't change the mix:

- Drag the edge of a strip to make its bus wider or narrower, or all of them with Shift. Double-click the
  edge for the usual width.
- **Ctrl** with the mouse wheel (or + and -) makes all strips wider or narrower, and Ctrl+0 sets them back.
- **Fold** on a bus hides its stems. **Show only buses** in the menu of a heading does that for all of them.
- The arrow next to the song's waveform puts it away, for longer faders. Play, loop and the time stay.

| Control | What it does | Where it goes |
| --- | --- | --- |
| Trim | Gain staging, up to 24 dB either way | the exported file |
| Ø | Flips polarity, for each side of a stereo stem | the exported file |
| Width of a stereo stem | From mono to 150%, in **Set panning** | the exported file |
| Pan, fader, mute | The static mix, also for buses and the main output | the song file, or the mix sheet |
| Solo, Mono, Compare original | For listening | nowhere |

- **Set levels** suggests a trim for every stem, or the ones you select. Each kind of instrument has its own
  target, so the stems don't all end up equally loud, and a trim is one steady gain, so the dynamics inside
  a stem never change. Drums go by how high most of their hits reach, everything else by its average without
  the pauses, and no peak goes above a ceiling. You hear every choice right away, and nothing counts until you
  press **Use these levels**.
  - Choose the kind of music, and check the instrument that MixPrep read from each name.
  - Drag a target or a trim up or down to set your own; double-click for the usual one. Targets are kept for
    each kind of music.
  - **Link L + R?** gives both sides the same trim, so their balance stays. The instrument menu links any stems
    of a group, such as the microphones on one drum.
  - **Keep my balance** moves each fader the other way: the mix sounds the same, and only the level into your
    plug-ins changes. Off, the faders stay and the levels become a new starting balance.
  - The targets are general starting points, not rules. Averages are plain RMS, so a full-scale sine reads
    -3 dB; some meters show 3 dB more.
- **Set panning** suggests a place between left and right for every stem, or the ones you select, and you
  hear it right away. Nothing counts until you press **Use these places**.
  - Kick, snare, bass and lead vocal stay in the middle. The two sides of one thing go opposite each other,
    several of one kind (guitars, backing vocals) spread out evenly, and what stands alone goes where there is
    room. Several microphones on one instrument share a place, and so do stems you link in the instrument menu.
  - **Drummer** or **Audience** decides which side the hi-hat is on. **L C R** uses only fully left, the middle
    and fully right.
  - Drag a stem to its place; its other side moves along. Double-click for the suggestion. Places you had
    chosen before stay.
  - **Width** is for stereo stems. It is only suggested when a stem would get much quieter in mono, and it can't
    make a mono stem stereo.
  - The line at the bottom says whether one side is louder, and how much the mix loses in mono.
- **Reference** compares your mix with a finished song (WAV, AIFF, FLAC, OGG or MP3).
  Songs from streaming apps are locked, so they can't be opened. A reference is only for listening: it is never
  exported, and it never moves a fader. MixPrep remembers your songs for every folder.
  - Press **R** to change between your mix and the reference. Each keeps its own place and its own loop, so you
    can compare chorus with chorus.
  - The reference is turned up or down until both are equally loud, so the louder one doesn't seem better.
  - The bars show where your mix has more (right) or less (left) than the reference, from low end to highs, and
    how wide both are. They follow the faders. Click a bar to see in words what it means and which stems it is
    about.
  - A finished song is mastered, so it is denser and often brighter. Aim for the same area, not for zero.
- **Final check** takes one last look at the whole song before you export it: is it ready to be mixed with
  plug-ins? It only makes suggestions: nothing moves by itself.
  - **Level into plug-ins**: stems that are more than 6 dB louder or quieter than the target for their
    instrument, so a compressor would work too hard or hardly at all. Plug-ins come before the fader, so only
    the trim changes this. **Set levels** opens for just those stems.
  - **Room on Main**: whether the highest peak leaves about 6 dB for what your plug-ins add. It is measured
    before the Main fader, because plug-ins on Main are before it too.
  - **Lead vocal**: whether it is far behind or far in front of everything else. As loud as everything else
    together is a good start, and a bit less for metal. Choose the kind of music in **Set levels**.
  - **Buried stems**: stems that hardly come through, even at their clearest. Layers of one sound, such as
    backing vocals, count together.
  - **Kick and bass**: whether one hides the other below 120 Hz.
  - **In mono**: stems that fade or disappear on a phone speaker.
  - **Left and right**: whether one side is louder over the whole song.
  - **Loose ends**: stems that are muted, clipped, silent, broken, or in the song twice.
  - **For later**, with a clock, is what no fader solves: a vocal that sinks in one part of the song, stems
    that cover each other, a crowded low end, a DC offset. That is work for EQ, compression or automation in
    your DAW, so it doesn't count as a problem here. It goes on the mix sheet when you export.
  - Click a line to see what it is about, with the stems marked in the mixer. **Listen** plays that part in a
    loop. The lines follow what you change, so you see when something is solved.
  - **It's fine** is for what you meant to do. MixPrep remembers it for this folder, and Undo takes it back.
- **Check polarity** finds stems in the same group whose low end cancels, and asks before it flips one.
- Drag up or down, with Shift for small steps. Double-click a control for zero, or a fader's number to type one.
- Ctrl-click and Shift-click select several strips, Ctrl+A all of them, and they then move together. The arrow keys, M and S work too.
- Playback in the mixer never changes its level by itself. When Main goes over 0 dB you hear it distort, as
  you would in your DAW, and a red sign shows by how much. The volume next to the time is only for your
  ears: it changes neither the meters nor the export.
- The bar in a meter is the average, the line the peak. The small arrow marks where a stem should be
  with the right trim: its peaks for drums, its average for everything else.

### Export

**Export** (Ctrl+E) opens a window that asks where you mix, and says what goes along to that program.

| Program | What it gets |
| --- | --- |
| Studio Pro (Studio One 6.5+), Cubase and Nuendo 14+, Bitwig 5.0.9+ | One `.dawproject` file with the audio in it |
| Reaper | A `.rpp` project that plays the stems in the export folder, so keep them together |
| Pro Tools, Logic Pro, Ableton Live, FL Studio, any other | The stems |

- A song file has folder tracks in your colours, a bus for each group, also the ones you made, and faders, pan and
  mutes where the mixer has them.
- For programs that only get the stems, choose what is in them. **Clean stems** have trims, polarity and width, which
  is best for plug-ins. **Mix printed in** also has faders, pan, buses and Main, so everything sounds right with all
  faders at 0, but the level into your plug-ins changes. Stems that are muted then go into a folder `Muted`,
  without the mix.
- **Cut the silence** uses the cuts that you chose with **Cut silence**. Programs that only get the stems have no clips,
  so there the same places are silent in the files, and every file keeps its length.
- **Rough mix** is your balance in one stereo file, to compare with later. **Mix sheet** is a text file that says
  where every fader, pan and mute is, and what the final check noted for later.
- When it's done, drag the song or the stems from MixPrep right into your DAW, or let MixPrep open it there.
  Windows blocks dragging into a program that runs as administrator.
- A song file has all its audio inside, so your DAW copies a lot when it opens one, and doesn't answer until it's done.
  Keep MixPrep open: a small window on top then shows how much is in and how long it still takes, also when you open the
  song from its folder. It only watches how much your DAW reads and writes. It never touches the DAW.
- MixPrep shows the icon that a program has on your computer. For the others it has a drawing.
- A Reaper project that you saved in Reaper yourself is never replaced: the next export gets another name.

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
    mixprep export "path/to/stems" --song --cut-silence
    mixprep align "path/to/stems"               which stems recorded the same thing, and how far apart are they?
    mixprep drive "path/to/stems"               is this drive fast enough to play them all together?
    mixprep rules > my-rules.json               then use --rules my-rules.json

On Windows you can also drop a folder of stems onto `mixprep.exe`.

Each group gets its own folder, such as `01 Drums` (`--flat` puts everything in one). `--reaper` also writes a
Reaper project, `--rough-mix` the mix as one file and `--mix-sheet` the faders as text. `--song` also
writes a `.dawproject` file, which Studio One 6.5+ (Pro), Fender Studio Pro, Cubase 14 and Bitwig can
open as a song: groups are folder tracks, faders are where the mixer has them and every stem starts at zero.
Each folder plays through its own bus, such as Drum Bus (`--no-buses` leaves those out).
It holds its own copy of the audio, up to 4 GB. Its tempo is the one you set in **Align**, or 120, since stems don't carry one.

Exporting again replaces the last export in that folder. New files are finished and checked first.
Files MixPrep didn't make stay, unless they have the same name as a new one.

Files are copied byte for byte unless you trim them, flip their polarity, change their width or line them up, or turn on:

- `--mono`: stereo files whose two sides are the same become mono. Some DAWs play a centred
  mono file quieter than the same stereo file, depending on their pan law.
- `--cut-silence`: cuts out where nothing plays, with the levels and pauses that the app suggests. In a song file every
  part becomes a clip, and the files stay whole. Without a song file, those places are silent in the files.
- `--mute-gaps`: silences steady hiss or hum in gaps of 1 second or more. It keeps 0.2 s before
  and at least 0.5 s after each part, and skips a file when it isn't sure. It doesn't remove headphone bleed.

Changed files are saved as WAV at the same sample rate and bit depth, or as 32-bit float when they are
trimmed or have another width, so nothing is lost or clipped. Every exported file is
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
- `installer/`: the Windows installer, made with [Inno Setup](https://jrsoftware.org/isinfo.php), and its test
- `rules/`: the built-in naming rules
- `CHANGES.md`: what's new in every version, which the help shows

JUCE is licensed under AGPLv3 or the commercial JUCE licence. Choose one before distributing.

## Font, logos and licences

The licences of the libraries in the app are collected when it is built (`mixprep_add_licence` in `CMakeLists.txt`),
and are under **Help > About > Licences**.

The app contains [Nunito](https://github.com/googlefonts/nunito), under the SIL Open Font License
(`app/fonts/Nunito-OFL.txt`).

The drawings of DAW logos are based on [fontaudio](https://github.com/fefanto/fontaudio) by @fefanto
([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), with colours added) and on
[Simple Icons](https://simpleicons.org) (CC0) for Bitwig. The names and logos belong to their owners, who have nothing to do with MixPrep.
