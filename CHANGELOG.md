# Changelog

## 0.2.0 (milestone 2)

Modulation, the new mixer sources and the factory presets. No control added, renamed, reordered or re-ranged
(`check/golden/layout-0.1.0.txt` unchanged).

- LFO 1 and LFO 2: 0.01 to 20 Hz or synced to Logic's tempo and bar (8 bars to 1/32), seven band-limited shapes.
- The Envelope: an ADSR started by notes, held while a note is held.
- The 1V/Oct modulation input: LFO 1, LFO 2, Envelope, Follower, Note sine, Side chain, Depth +-4 octaves, in both modes.
- The menus' new entries: FM from LFO 1, LFO 2, Envelope; Strike by LFO 1, LFO 2 (once per cycle, on the beat when
  synced); CV from LFO 1, LFO 2, Envelope, Note sine. Changing to or from a new source cross-fades (20 ms).
- Noise (white, one per side) and Note saw (band-limited, at the last note) in the In 1, In 2 and In 3 menus.
- 14 factory presets besides Init, level matched within 1 dB (pink noise, drums, bass line); seven from the manuals'
  patches (East Coast Synth Voice, Sine Waveform Generator, Audio Rate Filter, West Coast Synth Voice, Compressor,
  Expander, Noise Gate). None changes Pitch Snap, Scale, Key or Quality.
- The panel: Modulation and Presets lit, with each LFO's lamp, the Envelope's meter, the 1V/Oct meter and the preset's
  two lines; the modulation controls dimmed while nothing uses them; "1V/OCT" on the Path; in tràigh mode the follower's
  controls light up while it drives 1V/Oct. Knob values and the preset's lines are redrawn only when they change (the
  30-a-second update is lighter than 0.1.0's).
- Checks: a frozen copy of the 0.1.0 engine proves that with every new source Off the sound is unchanged, sample for
  sample; tests for every new source and menu entry; the presets' levels on every build; CPU limits kept with every
  modulation running (measured 2x 5.5%, 4x 9.5%, 8x 16.3%); Logic's tempo reaching the synced LFOs.

Logic test (Intel Mac, 2026-12-04, run 47462645398): works. Bar Sweep and Eighth Wobble in time on drums; Compressor,
Noise Gate and Drum Pings about as loud as bypassed; East Coast and West Coast Synth Voice played by notes; Sine Waveform
Generator in tune with a piano from C3 to C5; 1V/Oct from LFO 1 lighting its controls, sweeping, Sync showing bar
lengths. Nothing adverse detected.

## 0.1.0 (milestone 1)

First build.

- The real panel in the gold "sections" look (approved draft, 2026-12-04): the TRÀIGH | ÀRADH mode switch, Response ·
  live, Path · live, Mixer, Filter, FM, Output, VCA, Strike, Follower · Gate, CV; Modulation and Presets dimmed
  (milestone 2). 920 x 724 at 100%, Zoom 75 to 200%. Each mode dims the other's parts; controls that do nothing at the
  moment are dimmed.
- The ladder: four poles (24 dB per octave), zero-delay feedback with a saturator in the loop, resonance that
  self-oscillates from 90% of the knob as a clean, steady sine that stays in tune (within 0.3 cents in the test, 55 Hz to
  10 kHz, every sample rate and Quality); àradh mode's auto-gain compensation.
- tràigh mode: the three-input mixer (audio taper to unity at the centre, drive above it), In 2 and In 3's Sub (an
  octave below the input before it: the Signature Edition's dividers), the side chain as a source, Cutoff, Fine,
  Resonance, Keys, linear FM (Note sine, Side chain), Level.
- àradh mode: In 1 only, the VCA Pre or Post with Bias, the Strike envelope (Decay, Sweep, Velocity; struck by notes,
  the gate, or the Strike button), the envelope follower (Pre or Post, Attack, Release), the comparator (Threshold), the
  CV input (Normal from the Gate/Follow toggle, or the side chain) with its Amount and four targets (VCA, Cutoff,
  Resonance, Decay).
- MIDI: key tracking, strikes on their exact sample; Pitch Snap / Scale / Key; Mix, Limit, Quality (2x / 4x / 8x).
- Works as an Audio FX and as an AU MIDI-controlled effect with a side chain.
- All 50 controls fixed for good (`check/golden/layout-0.1.0.txt`).
- Engine self-test, plugin-layer check with panel pictures, AU + VST3 build with auval and pluginval as hard gates.

Logic test (both Macs, 2026-12-04): works. The panel, filtering at first-load level, Resonance and Cutoff sweeps (no
crackles; self-oscillation near the top), the sine in tune with a piano from C3 to C5 as a MIDI-controlled effect, àradh
strikes pinging at the note's pitch with Decay setting the length, Zoom 150% and Quality 8x saved and reopened, no
clicks at 8x.
