# Corridor Leveler

An automatic level rider for streaming and recording. Set a target and Corridor keeps your audio
there: quiet passages are lifted, loud ones lowered, silence and room noise are never boosted, and
the output never goes past the ceiling. A Windows plugin (VST3 and 2.x) for OBS and any Windows DAW.

![Corridor Leveler window](docs/window-1120.png)

## Formats

| Build | File | Where it's used |
|---|---|---|
| 2.x plugin | `Corridor Leveler.dll` | OBS → Filters → **VST 2.x Plug-in** → Corridor Leveler (full plugin window); DAWs |
| VST3 | `Corridor Leveler.vst3` | DAWs |

Both run the same engine (`core/`). Mono and stereo, at whatever sample rate the host uses.

## Controls

- **Ride / Hold** (in the top bar, beside A / B): Ride adjusts the gain continuously. Hold opens an analysis panel under the window:
  press **Analyze** (or the **A** key), play a typical section while the live input waveform lights up, then
  press **Lock** (or it locks after 20 s). One fixed correction is then held. Analyze / Lock is also a host
  parameter, so a hotkey, Stream Deck or MIDI button can press it: each press analyzes, the next locks.
- **Threshold** (dB RMS, −70 to 0): below this it stops adjusting, so silence, breaths and noise never trigger a boost.
- **Auto threshold** (the small **AUTO** button at the Threshold dial's top left; off by default): Corridor listens
  to the room, measures its noise floor from the quietest moments between words, and keeps the threshold 10 dB above
  it (never below −70 or above −24). The AUTO button lights gold while it is on, and the threshold line, corridor
  and curve follow the value it sets. Turning the dial or dragging the line sets the threshold by hand again.
- **Knee** (dB, 0 to 24, the small arc under Threshold; 6 by default): how gently the correction eases in above the
  threshold. At 0 (Hard) it starts all at once; at 12 it reaches full size 12 dB above the threshold, so quiet sound
  near the noise floor is moved gently. On the graph it is the bend where the transfer curve leaves the diagonal.
- **Target**: the level you want, −40 to −3 dB. The default is −18. The level settles on the target itself,
  then holds still inside a small dead band so it never fidgets.
- **Target: RMS / Peak** (in the bottom bar): what the target measures. **RMS** puts the average loudness
  on the target (dB RMS, the usual choice for voice). **Peak** puts the highest peaks on the target (dBFS peak),
  and the graph then draws peaks to match.
- **Response** (ms): how long Corridor listens before it judges the level. 10 ms is the fastest and follows
  almost every word; 3000 ms is the slowest and rides whole phrases. The dial is marked Fast and Slow and
  runs on a log scale. Drums are detected and stretch it up to 3x (at most 0.8 s), so the gain follows the
  groove, not each hit. Below about 50 ms the leveler starts to shape the sound itself, like a compressor.
- **Range** (dB): the most it may boost or cut.
- **Ceiling** (dBFS, −60 to 0): the highest peak allowed, enforced by a 5 ms look-ahead brick-wall limiter.
  To reach the target, boosts may push short peaks (consonants, plosives) up to 6 dB into that limiter; a boost
  that would need more is held back. Half the dial covers −12 to 0, where it is usually set.
- **Rise, fall, trim** (the small curved sliders under the dials, each with its value):
  - **Rise** (ms): how fast quiet passages are lifted.
  - **Fall** (ms): how fast loud passages are pulled down. A slow rise and a fast fall suit voice.
  - **Output trim** (dB): a final +/-12 dB after the leveler, still under the ceiling.
- **Return to 0 dB in silence** (in the bottom bar, on by default): after 2 s of silence the gain glides back to 0 dB. Off, the
  gain freezes below the threshold instead.
- **Bypass** (top right, or the **B** key): click-free, and keeps the same latency so nothing jumps. While
  bypassed the button turns red and reads **Bypassed**, and the graph dims.

Also in the top bar: **presets** (Stream voice, Podcast, Music bed, Drums, Quiet room), **A / B** (two complete
settings to compare; B starts as a copy of A, and both are saved with the session), and **undo / redo**
(Ctrl+Z, Ctrl+Shift+Z) for every change. Double-click a dial, or press Enter on it, to type a value;
Alt-click resets it.

The window is dark and flat, with no cards, glow or lines between parts (the meters' gloss, the fade under the dials and the dials' faint shading and shadows and the curve's fade are its only gradients): the top and bottom bars
sit on a cool near-black, the graph one step lighter, the dial discs a step lighter again. Gold is the one colour
on the data (the output, the Target with its corridor and its dial); everything you click stays white and grey, a
selection is marked by its label turning white, and the one main button (Lock in Hold) is a white pill. Red is
kept for the ceiling, clipping and bypass. The level graph fills it:
the input over the last 10 s as a translucent grey area with its line, the output as a gold line (RMS or
peak, following the target), over a faint grid, with a legend at its top right. The **corridor** is drawn around
the gold **Target** line: a brighter band for the dead band where the level holds still, inside a soft band of
every input level the Range can bring back to the target. The **Threshold** (grey, dashed) and **Ceiling** (red,
dashed) lines each have a round handle like the Target's; drag them to set them. The In meter
sits at the left edge and the Out meter at the right, with the one dB scale beside it: slim glossy bars in green,
yellow in the last 6 dB under the ceiling and red past it, with a gold tick at the target and a light peak-hold
tick; click them to clear the holds. The five dials sit gathered in the middle of the lower
part of the graph, at Pro-C's sizes (an 80 px disc, about 120 px apart), drawn as Pro-C3 draws them: a warm, near-flat charcoal disc on a soft shadow, a thin grey track
ring on its edge along the sweep, the value as a gold arc tight inside the ring and a small gold dot at its end; on
Threshold an olive arc just outside the ring shows the live input level. Under them are the small arcs that refine them
underneath: Knee under Threshold, Rise under Response, Fall under Target and Trim under Ceiling. On the left of the
graph, as on a compressor, a green **transfer curve** shows input level against output level: the diagonal below the
threshold, the Knee's bend, the lift into the flat stretch on the Target and the cut beyond it, drawn as one smooth
line, green fading to grey once it has landed on the target. A dashed upright marks the threshold; the solid one is
the panel's edge (0 dB in), with a **« KNEE** tab hanging off it that folds the curve away (and back). The graph runs on
behind them and fades gradually into the surface under the dials, so they sit in the graph and no trace competes
with their names. The bottom bar holds Return to 0 dB in silence and Target: RMS / Peak, then how far the output
is from the target (gold when it is on target), the output level, the applied gain and the latency, and the
window-size menu. The status sentence in the top bar shortens to
a few words when the window is narrow. When an update is out, the Update button opens a prompt (Update or Ignore)
rather than installing at once.

The text is set in Inter with tabular figures, so live numbers don't shift, and it keeps one size at every window
size: the graph takes the extra room, and its dB scale adds figures when there is height for them. Resize the
window by its corner, or pick a size from the menu at the bottom right: **Compact**, Small, Medium or Large.
Compact (any height under 460 px) drops the graph: the dials sit under the top bar, with horizontal Gain, In and
Out meters under them. A one-time tip explains the two settings that matter most.

![Hold mode with the analysis panel open](docs/window-hold.png)

![A larger window: the graph grows, the text stays the same size](docs/window-1600.png)

![The compact layout: the dials with horizontal gain, input and output meters](docs/window-compact.png)

## Installing

Download the latest **CorridorLeveler-…-Windows-Setup.exe** from [Releases](../../releases/latest), run it,
and restart OBS. See `installer/README.txt` for where each part goes.

## Updates

When the plugin window opens, Corridor asks this repository's public GitHub releases for the newest
version. It is a plain request with no token and nothing about you or your computer. If a newer
version exists, it asks once per session, with **Update** and **Ignore**:

- **Update** downloads the installer with a progress bar and opens it. Close OBS or your DAW when the
  installer asks; settings and sessions are kept.
- **Ignore** stops the automatic prompt for that version. The next version asks again.
- Clicking the name in the top bar opens a panel with the installed version, the last result and
  **Check for updates**, which always asks, even about an ignored version.
- Offline, it uses the last answer it saved.

## Versions and releases

Every commit that lands on `main` builds the installer and publishes it as a new GitHub Release.
The version is `MAJOR.MINOR.N`: `MAJOR.MINOR` comes from the `VERSION` file and `N` is the number of
commits on `main`, so it goes up by itself. To start a new minor or major version, edit `VERSION`
(for example `0.2` or `1.0`). The same number is built into the plugins, the installer and the release tag.

## Building

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build --config Release --parallel
```

```bash
ctest --test-dir build --output-on-failure
```

JUCE is downloaded at configure time; FST's one header is kept in `third_party/fst`. Corridor Leveler ships for Windows only;
the CI also builds on Linux purely to run the tests and render the window screenshots (that needs ALSA, X11,
FreeType and Fontconfig development libraries). Options: `CORRIDOR_BUILD_PLUGIN`,
`CORRIDOR_BUILD_VST2`, `CORRIDOR_BUILD_TESTS`.

Tests:

- `tests/test_core.cpp`: engine behaviour at 44.1 to 192 kHz: reaching the target, stereo linking, threshold
  freeze, ease, range, ceiling, bit-exact bypass delay, Hold/Analyze, drums vs voice, mono.
- `tests/plugin_check.cpp`: loads the built VST3 and 2.x binaries like a host, checks level, latency and
  bypass, and renders the window to PNG.

## Licences

Corridor Leveler is licensed under the **GNU AGPL v3 or later** (see `LICENSE`).

- [JUCE](https://juce.com) is used under its AGPLv3 open-source licence.
- [Inter](https://rsms.me/inter/) is embedded under the SIL Open Font License 1.1 (see `plugin/fonts/OFL.txt`),
  with its tabular figures made the default and the family renamed "Inter Tabular".
- The 2.x plugin is built with [FST](https://git.iem.at/zmoelnig/FST) (GPLv3 or later; its header is in
  `third_party/fst` with its licence), an independent
  reimplementation of the 2.x plugin headers, because Steinberg no longer distributes that SDK.
  "VST" is a Steinberg trademark. FST's authors ask that plugins built with FST not be called "VST"
  or "VST compatible", so this project refers to that build as the 2.x plugin.
