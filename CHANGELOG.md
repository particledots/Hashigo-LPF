# Changelog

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
