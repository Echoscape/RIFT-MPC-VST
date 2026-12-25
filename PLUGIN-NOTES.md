# Rift 2.0 (ECHOSCAPE): granular insert effect for the MPC

**Signal flow:** input → granulator → FX slot 1 → FX slot 2 → master compressor → output bus (low cut, high cut, dry/wet). Rift plays Portal `.xml` presets and its own (see the top-level README for folders).

## Granulator

* **Density:** grains per second, or one grain per beat division when Sync is on. Density Rand adds jitter.
* **Grains:** how many grains each trigger spawns (1–16).
* **Size:** grain length, free or synced. Size Rand varies it.
* **Pitch and Scale:**
  * Pitch is ±24 st. Pitch Rand gives a random spread up to ±12 st.
  * Scale quantizes the pitches to one of 17 scales: chromatic, modes, pentatonics, octaves, fifths…
* **Pan, Pan Rand, Window and Reverse:** grain placement and shape. Window runs from hard-edged at 0.5% to fully smooth at 100%.
* **Offset:** how far back in time the grains read from.
* **Stretch:** grains read from a slower head. Speed 0 = **freeze**, 1.00x = live. Retrigger snaps the head back to "now" every 1/8 … 16 bars.
* **Grain Delay and Feedback:** delays the grain cloud. Feedback sends the grains back into the buffer through FB Low Cut and FB High Cut.

## FX slots

Each slot can be Bit Crush, Chorus, Distortion, Filter (LP12, LP24, HP, BP, with drive and envelope follow), Phaser, Reverb (with freeze) or Delay. The knob values say what each A–E knob does, e.g. "Cutoff 1.20 kHz".

## Modulation

Two looping envelopes play the shape drawn in the preset, with rate (synced or Hz) and humanize. Macros 1 and 2 sit on the XY pad of the PERFORM page and on Q-Links 1–2.

## PERFORM page (2.0)

Everything on it is live:

* **Grain field.** Each lit dot is a grain playing right now.
  * Rows show pitch: +24 st at the top, −24 st at the bottom.
  * Position across shows pan.
* **Time map:** where in the last 4 seconds of audio the grains are reading from.
* **Engine panel:**
  * a ring showing the active-grain count;
  * the grain window shape;
  * Mix, Density, Size and Pitch;
  * Stretch, Reverse, Delay and Comp switches.
* **XY mixer:** X = Macro 1, Y = Macro 2. Next to it are the meters and both envelopes.

## XY pad, Q-Links and the MPC Live III touch strip

The PERFORM page's XY pad is mapped to **Q-Link 1 (X)** and **Q-Link 2 (Y)**. **Q-Link 3 is the XY Strip**: one control that moves the dot along a path (Strip Path: Diagonal, X only, Y only, Orbit, Zig-Zag), so a one-dimensional controller can play the whole pad.

**Touch strip:** press TOUCH STRIP until it shows **Q-LINK**. In that mode the strip plays the Q-Link you touched last:

* touch **Q-Link 3**, then slide the strip to sweep the XY Strip (both axes at once);
* touch **Q-Link 1** or **2**, then slide to move just X or just Y.

The XY parameters are ordinary automatable parameters, so you can also record strip moves as automation (set Record Automation to **W**), or MIDI-learn them from a controller.

## Pages

| Key | Page |
|---|---|
| F1 | PERFORM |
| F2 | GRAINS (sub-tab TIME) |
| F3 | FX |
| F4 | MASTER |
| F5 | MOD (also holds XY Strip and Strip Path) |

Q-Links on PERFORM: 1 Macro 1, 2 Macro 2, 3 XY Strip, 4 Preset, 5 Density, 6 Size, 7 Pitch, 8 Grain Mix, 9 Speed, 10 Pitch Rand, 11 Pan Rand, 12 Window, 13 Feedback, 14 Strip Path, 15 Dry/Wet, 16 Output.
