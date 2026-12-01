# Talk Tube

A talkbox with no mouth needed. Put it on a synth and the keys you play on its MIDI input choose
mouth shapes (vowels and a few lip closes), so the synth "sings" through a modelled tube and mouth.
Shapes glide into each other like a real talkbox. A 16-step vowel lane can draw the shapes in time
with the song instead, and the mod wheel can sweep "oo-oh-ah-eh-ee" for the classic "wow-yeah".

Electrofunk first; works on any lead or bass (Boogie Low, Vac Lead, paisley-synth).

**Not to be confused with:** Mouthpiece (a vocoder that needs a voice as its modulator) and
Speak Chip (a speech synth that makes its own sound). Talk Tube makes no sound of its own; it
shapes the instrument it sits on.

## Controls
| Control | What it does |
|---|---|
| Shape Source | MIDI Keys, Vowel Lane (host-synced, 16 steps over 1, 2 or 4 bars) or Mod Wheel (CC1 morph) |
| Shape Map | White Vowels (white keys AH EH EE OH OO AE ER, black keys W M N IH UH), Chromatic (all 12 shapes per octave), Vowels Only |
| Glide | 5 to 600 ms from one shape to the next |
| Mouth Size | 0.7x to 1.4x formant shift: bigger and deeper, or smaller and brighter |
| Tube Resonance | the plastic tube's own hollow resonance |
| Lip Close | how far M, N and W shut the lips, and the closed-lip "b" on a fresh (non-legato) note |
| Breath Noise | air that follows the input level, shaped by the mouth |
| Drive | the driver pushed into the tube |
| Mix, Output | dry/wet and level |
| Close on Release | shut the lips when the last key lifts (off holds the last shape) |

20 factory presets in five banks (Basics, Electrofunk, Garage, Lane Grooves, Mod Wheel), user
presets (`.ttpreset`), 5 themes (Funk Night, Chrome, Talk Show, Robot, Sunset Strip), resizable.

## Using it in a DAW
Insert Talk Tube on the synth track, then route a MIDI track (or the synth's own MIDI) to Talk
Tube's MIDI input. In Ableton, set a MIDI track's "MIDI To" to the synth track / Talk Tube. In
Logic, use it on the synth channel; the AU takes the channel's MIDI. Playing the same notes into
both the synth and Talk Tube gives the "one hand plays, the mouth follows" talkbox feel.

## Build
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```
JUCE 8.0.4 is fetched automatically (or pass `-DJUCE_DIR=/path/to/JUCE`). Engine only:
`-DTALKTUBE_BUILD_PLUGIN=OFF`. Screenshots: `-DTALKTUBE_BUILD_SNAPSHOTS=ON`, then run
`talktube_snapshots docs/screenshots` (under `xvfb-run` on Linux).

CI (`.github/workflows/build.yml`) builds universal macOS (11+) and Windows installers and
publishes them to a GitHub Release on every push to main.

Plugin codes: manufacturer `Tktb`, plugin `Tkt1`.
