# Talk Tube: design notes

## Signal flow (per sample, mono talk path, stereo dry)
1. Input summed to mono (a talkbox has one tube).
2. **Drive**: `tanh(g x) / sqrt(g)`, g = 1 + 24 drive^2.
3. **Breath**: white noise times an envelope follower of the input (4 ms attack, 90 ms release),
   so silence stays silent.
4. **Tube**: 1.7 ms fractional delay with feedback (up to 0.85) through a 5.2 kHz one-pole, giving
   the hollow resonances at ~590 Hz multiples. Level-compensated.
5. **Mouth**: four parallel TPT state-variable band-passes (unity peak), one per formant, with
   per-shape levels, plus 4% leak of the tube sound.
6. **Lips**: one-pole low-pass from 16 kHz down to 250 Hz and a gain dip to -20 dB as the close
   amount goes from 0 to 1.
7. Makeup, dry/wet mix, output gain, smoothed bypass.

## Shapes
Twelve shapes: nine vowels (AH AE EH EE IH OH OO UH ER) from average adult formant tables, and
three closes (W, M, N) whose close amount is scaled by Lip Close. Formants glide in log frequency
with a one-pole whose time constant is Glide / 3 (so Glide is about the time to get 95% there);
the lips use half that, clamped to 4 to 60 ms. Coefficients update every 16 samples, and
immediately on any MIDI event, so output does not depend on the host's block size (tested).

## Sources
- **MIDI Keys**: last-note priority with a held-note stack. A fresh note after silence starts with
  the lips 85% of Lip Close shut, then opens: the "b/w" attack of a talkbox. Legato notes glide.
- **Vowel Lane**: 16 steps over 1, 2 or 4 bars, following the host position when playing and a
  free clock at the host tempo when stopped. Steps can tie to hold the previous shape. Stored as
  text in the session and in presets; each step is an atomic, so editing never blocks audio.
- **Mod Wheel**: CC1 morphs along OO, OH, AH, EH, EE.

## Tests (`tests/EngineTests.cpp`)
Parameter table, presets and lane patterns valid; shape table and key maps; lane text round trip;
silence in = silence out; EE vs OO and AH vs EE measured in formant bands; glide timing; mouth
size; lip close level drop; articulation, legato, close on release and last-note priority; mod
wheel; lane following host and free clock; mix 0 and bypass bit-transparent; block size 1 / 37 /
512 identical; every preset finite at 44.1 to 192 kHz; CPU.
