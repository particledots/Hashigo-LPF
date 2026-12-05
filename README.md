# Hashigo LPF

An original AU audio effect for Logic Pro (and a VST3): a transistor-ladder-style low-pass filter with a three-input
mixer, a VCA, a Strike envelope, an envelope follower and a comparator, that can also be played by MIDI notes. It is
inspired by the Instruō tràigh and àradh, as one plugin with a mode switch. It is not a copy, contains no Instruō code or
artwork, and is not affiliated with Instruō. Both modules are analog; their manuals (and Instruō's own listing of the
tràigh Signature Edition) were used only to understand what the controls do.

In Logic: **Audio Units > particledots > Hashigo LPF** (Audio FX slot), or **AU MIDI-controlled Effects > particledots >
Hashigo LPF** (instrument slot of a Software Instrument track).

Status: **finished. Milestone 1 (0.1.0) tested in Logic on both Macs and works; milestone 2 (0.2.0: modulation, Noise
and Note saw, factory presets) tested in Logic on the Intel Mac and works.**

## The panel

The gold "sections" look of the particledots plugins (the colours, fonts and drawing helpers of Anamnesis 0.3.1's
`Style.h`, copied unchanged under Hashigo LPF's own namespace): a black panel with gold hairline frames, cream knob caps
inside gold range arcs, the title in Marcellus between two ornament lines, and blue lamps as the only colour (they mean
"on" or "chosen"). Laid out as the approved draft (2026-12-04).

- **Header**: the **TRÀIGH | ÀRADH** mode switch and Zoom.
- **Response · live**: the filter's curve as it is right now (it follows notes, Strike and the CV), the cutoff's marker,
  the SELF-OSC lamp, the peak's height ("GAIN COMP" in àradh mode).
- **Path · live**: how the signal moves, true connections only. tràigh: inputs 1, 2, 3 (lamps following their levels,
  the ÷2 links when a Sub is chosen) into the mixer, the ladder, Level, out; FM and the notes into the cutoff. àradh: In,
  the VCA before (Pre) or after (Post) the ladder, Level, out; Strike into the ladder and the VCA together; the follower
  tapped Pre or Post, its gate, and the CV into the VCA and the ladder (the CV lane hops over the follower's tap). The
  output lights sit at the right end.
- **Mixer**, **Filter**, **FM**, **Output** (the top row), **VCA**, **Strike**, **Follower · Gate**, **CV** (the àradh
  row), **Modulation** (LFO 1, LFO 2, Envelope, 1V/Oct) and **Presets** (the bottom row).
- **The mode dims the other mode's parts**: in tràigh mode the whole àradh row; in àradh mode In 2, In 3 (with their ÷2
  links) and FM, as the àradh module has one input and no FM jack. (In tràigh mode the follower's Source, Attack and
  Release light up while the follower drives the 1V/Oct input.)
- **A control that does nothing at the moment is dimmed**: an In 2 or In 3 menu while its level is at the bottom, FM
  Amount while the FM source is Off, Key while Scale is Off, Velocity unless notes strike, the follower's knobs while
  nothing uses the follower, Threshold while nothing uses the gate, the Gate/Follow toggle while the CV source is not
  Normal, CV Amount while no target is lit, an LFO's or the Envelope's controls while no menu uses it, 1V/Oct Depth
  while its source is Off.
- **Live**: the input lamps (brightness follows each input's level, like the Signature Edition's fader LEDs), the
  value texts, the VCA's gain meter, the Strike button's lamp, the follower's meter with the threshold mark, the gate
  lamp, the CV meter, the output lights, each LFO's lamp (brightness follows the LFO), the Envelope's meter, the 1V/Oct
  meter (-4 to +4 octaves), the chosen preset's two lines. The Path shows "1V/OCT" on the line into the ladder while the
  1V/Oct input is used.
- The window is 920 x 724 at 100%. **Zoom** (75 to 200%, proportions locked) is saved with the project.
- **Drawing**: the fixed artwork is drawn once into a stored picture (again only when the window opens, the zoom changes
  or the mode is switched); 30 times a second only the meters, lamps, the curve and the path are redrawn, and a value
  text or the preset's lines only when they change. Nothing is drawn while the window is closed.

## Installing

Download the `HashigoLPF-macOS` package from the Actions run, unzip it and double-click
`Install-Unofficial-Plugin.command` (it asks for your Mac password once and installs the AU). `INSTALL.txt` in the
package has the manual steps too. Universal binary (Apple Silicon and Intel), macOS 11 or newer, ad-hoc signed.

## Two ways to use it in Logic

- **As a filter**: put it in an **Audio FX** slot (mono, stereo, or mono-to-stereo). No MIDI reaches it there.
- **Played by MIDI**: make a **Software Instrument** track, click its instrument slot and choose **AU MIDI-controlled
  Effects > particledots > Hashigo LPF**. In its **Side Chain** menu (top right of its window) choose the audio track to
  filter, and mute that audio track (a muted track still feeds it). Notes then move the cutoff (Keys) and, in àradh mode,
  strike it. (As in MODUQUAD and PEDWAR: while the track input has been silent for 2 seconds and the side chain plays,
  the side chain stands in for the track on In 1.)

## What it does

```
            tràigh                                         àradh
In 1 ─┐                                        In 1 ─► [VCA Pre] ─► ladder ─► [VCA Post] ─► Level ─► Mix ─► Limit
In 2 ─┼─► mixer ─► ladder ─► Level ─► Mix ─► Limit          ▲ Strike (cutoff and VCA together)   ▲ CV
In 3 ─┘            ▲ FM, notes, 1V/Oct                      follower ─► gate ─► CV (Normal); notes, 1V/Oct

Modulation sources: LFO 1, LFO 2, Envelope (from notes), the follower, the note sine, the side chain. They reach the
sound only through the FM, Strike by, CV and 1V/Oct menus.
```

| Control | What it does |
|---|---|
| Mode | **tràigh**: the three-input mixer, the ladder, linear FM, the output Level. **àradh**: In 1 only, the ladder with auto-gain compensation (half the passband's loss at high Resonance is made up), the VCA, Strike, the follower, the gate and the CV. Switching cross-fades (20 ms). |
| In 1, In 2, In 3 | Each input's level, as the tràigh Signature Edition's faders: an audio taper below the centre (silent at the bottom, -12 dB at the quarter point, 0 dB at the centre), then up to +18 dB of drive into a soft clip (worked out at the oversampled rate). |
| In 1 menu | **Track** (the default; the side chain stands in when the track is silent, see above), **Side chain**, **Noise**, **Note saw** (below). |
| In 2, In 3 menus | **Sub**: a square one octave below the input before it (In 2 from In 1's signal, In 3 from In 2's), as loud as that input and band-limited: the Signature Edition's dividers. It is made from the signal before the level, so In 1 can be at the bottom and still feed In 2's sub. **Side chain**, **Noise**, **Note saw**. |
| Noise, Note saw | Sources built in, for any input: **Noise** is white noise, a different one on each side; **Note saw** is a band-limited saw at the last MIDI note's pitch (middle C until a note is played; it plays on between notes, like an oscillator patched in). Both are 0.5 at their peaks, -10.8 dB RMS, before the input's level. |
| Cutoff | 20 Hz to 20 kHz. The cutoff is where the resonance peaks and where the filter sings when it self-oscillates, so it plays in tune; with Resonance at 0 the sound is 3 dB down at 0.435 of it and 12 dB down at it. 24 dB per octave above. |
| Fine | -600 to +600 cents. |
| Resonance | The ladder's feedback. At 12:00 the peak is +13.7 dB above the passband; at 90% (about 3:50) it starts to self-oscillate, a clean sine (its 3rd harmonic about -55 dB) held at a steady size by the saturation in the loop. In tràigh mode the passband drops as Resonance rises (-11.6 dB at 12:00), as on a classic ladder; àradh mode makes up half of that. |
| Keys | Key tracking: the last MIDI note moves the cutoff, 1 semitone per note at 100% (from middle C). Set Cutoff to C4 (261.6 Hz) and Resonance to full to play the sine in tune. |
| Snap, Scale, Key | Pitch Snap (Off / Semitones / Steps) and the 28-scale quantizer with a Key menu, the same as COMPLICATOR, PEDWAR and MODUQUAD, on the knobs' part of the tuning. Off by default. |
| FM source, Amount | Linear FM (tràigh): the cutoff moves in proportion to itself, by up to its own value at full Amount (no through-zero). Sources: **Note sine** (a sine at the last note), **Side chain**, **LFO 1**, **LFO 2**, **Envelope** (at full Amount and the Envelope at its top, the cutoff doubles: an octave). Worked out at the oversampled rate. |
| Level | Output level: silent at the bottom, 0 dB at 3/4, +12 dB at full. It starts at +6.4 dB so the first-load sound is about as loud as the dry track. |
| Mix | The dry In 1 signal against the filter (100% = filter only, the default). Lined up exactly. |
| Limit | A soft limiter on the output (from PEDWAR): very linear at normal levels, rounds off towards 0 dB. On by default. |
| Quality | Oversampling 2x / 4x (default) / 8x. Halved at 88.2 / 96 kHz and quartered at 176.4 / 192 kHz (never below 1x). The same latency at every Quality, so Logic never re-aligns the track; changing it while playing fades out and back in (no click). |
| VCA route | **Post** (the default): after the ladder, as an East Coast voice. **Pre**: before it, so Bias above unity drives the ladder into saturation. |
| Bias | The VCA's level: closed at 0, unity at the centre, +12 dB at full. |
| Strike, Strike by | The impulse envelope: it rises in 1 ms and falls 60 dB in the Decay time, lifting the cutoff (by Sweep) and opening the VCA (up to unity above Bias) together. Struck by **Notes** (with Velocity: half velocity strikes half as high), the **Gate**, **Notes or Gate**, **LFO 1** or **LFO 2** (once per cycle, where its square would rise: on the beat when synced), and always by the round **Strike** button (which Logic can also automate). Notes and strikes land on their exact sample. |
| Decay | 10 ms to 5 s (0.22 s at the centre): the time a strike takes to fall 60 dB. |
| Sweep | 0 to +5 octaves (+3 by default): how far a strike lifts the cutoff at its peak. Our addition: the module's depth is fixed. At 0, a strike at full Resonance is a pure sine ping at the note's pitch. |
| Follower: Source, Attack, Release | The envelope follower: from the mixer's output (**Pre**) or the ladder's output (**Post**, the default); Attack 0.1 to 100 ms, Release 5 ms to 2 s; 0 to 8 V (a full-scale sine reads about 8 V). The module sets these with button combinations; here they are plain controls. |
| Threshold | The comparator: the gate is up while the follower is above it (-60 to 0 dB; 1 dB of hysteresis). |
| To CV | The module's Gate/Follow toggle: **Off**, **Follow** or **Gate** (5 V, 1 ms edges) is what reaches the CV input when its source is Normal (the module's normalling). |
| CV source, Amount, targets | The CV input: **Normal** (the toggle above), the **Side chain** (+-5 V at full scale), **LFO 1**, **LFO 2** (+-5 V), **Envelope** (0 to 8 V), **Note sine** (+-5 V, audio rate: FM of àradh's own sine), its attenuverter (-100% to +100%), and four target lamps, which cover every primary and secondary assignment of the module: **VCA** (unity at 3.6 V from Bias 0, as in the manual), **Cutoff** (0.5 octave per volt at full), **Res** and **Decay** (5 V moves the knob's whole travel). The manual's Compressor, Expander and Noise Gate patches work with these. |
| LFO 1, LFO 2 | Rate 0.01 to 20 Hz, or with **Sync** one of 16 lengths from 8 bars to 1/32 (with dotted and triplet values), following Logic's tempo and bar while it plays and running on at the tempo while it is stopped. Seven shapes: Sine, Triangle, Saw up, Saw down, Square, Random steps, Random smooth; every one band-limited (no step faster than about 1 ms), so none clicks. -1 to +1. |
| Envelope | An ADSR started by notes and held while a note is held (a new note starts it again from where it is): Attack 0.5 ms to 2 s (to the top), Decay 5 ms to 10 s (99% of the way to Sustain), Sustain 0 to 100%, Release 5 ms to 10 s (99% of the way down). 0 to 1. Notes start it on their exact sample. |
| 1V/Oct source, Depth | The 1V/Oct modulation input, added to the cutoff: **LFO 1**, **LFO 2**, **Envelope**, **Follower** (0 to 8 V, so a full-scale input gives full Depth), **Note sine**, **Side chain** (both audio rate, worked out at the oversampled rate). Depth -100% to +100% moves the cutoff up to +-4 octaves for a full-size source. In both modes. |
| Menus changing | Changing the FM, CV or 1V/Oct menu to or from a new 0.2.0 source cross-fades over 20 ms (no click). The 0.1.0 entries switch exactly as in 0.1.0. |
| Presets | Logic's preset menu and the panel's (with two lines about the one chosen). See below. |
| Zoom | Panel size 75% to 200% (saved with the project). |

### Factory presets (0.2.0)

Every preset is level matched: it comes out as loud as the test material goes in, within 1 dB, averaged over pink noise,
a drum loop and a bass line (each at -18 dB RMS; measured on every build: all within 0.06 dB). The three marked "notes"
make their own sound from MIDI notes (use them as an AU MIDI-controlled effect); they are matched with the bass line's
notes to the same -18 dB RMS. No preset changes Pitch Snap, Scale, Key or Quality (or Zoom).

| Preset | What it is |
|---|---|
| Init | The first-load settings. |
| East Coast Synth Voice (notes) | àradh manual: Note saw in, VCA Post at Bias 0, the Envelope into the CV on the VCA and the cutoff, key tracking. |
| Sine Waveform Generator (notes) | tràigh manual: Resonance full, no input, the notes play the sine (Cutoff at C4, Keys 100%); àradh mode's VCA, opened by the Envelope, stands in for the outside VCA. |
| Audio Rate Filter | tràigh manual: the track and its sub, the note sine (an audio-rate oscillator) into the 1V/Oct input and into linear FM at full. Notes set its rate (middle C until one is played). |
| West Coast Synth Voice (notes) | àradh manual: Note saw in, VCA Pre at Bias 0, the notes strike. |
| Compressor | àradh manual: VCA Pre, the follower into the CV on the VCA at -60%, Bias as make-up gain. |
| Expander | àradh manual: VCA Post at Bias 0, the follower into the CV on the VCA at +100%. |
| Noise Gate | àradh manual: VCA Post at Bias 0, the gate (from the input, -36 dB) into the CV on the VCA, quick attack, long release. |
| Warm Drive | tràigh: the track driven, both subs under it. |
| Bar Sweep | tràigh: LFO 1 (triangle, one bar) on the 1V/Oct input, +-2 octaves. |
| Eighth Wobble | tràigh: LFO 2 (sine, eighth notes) on the 1V/Oct input. |
| Auto Wah | tràigh: the follower on the 1V/Oct input. |
| Random Steps | tràigh: LFO 1 (random steps, sixteenths) on the 1V/Oct input. |
| Struck Eighths | àradh: LFO 1 (eighth notes) strikes; the VCA nearly closed between. |
| Drum Pings | àradh: the gate strikes a ringing low ladder on every drum hit. |

The àradh manual's Impulse Envelope Extractor is left out: it is about the Gate/Follow output jack, which a plugin cannot
send out. In the voices and the Sine Waveform Generator nothing should strike (the manuals patch nothing into Strike), so
they use Strike by Gate with Threshold at 0 dB, following the mixer, which never gets there.

### The numbers (tested on every build)

- **Where self-oscillation starts**: at 90% of Resonance. At 88%, after a burst of noise the filter is silent (below
  -80 dB) within 2 s; at 92% with no input it is a steady sine within 0.5 s (at the default cutoff, 1.2 kHz).
- **The sine**: -6 dBFS at Level 0 dB, steady within +-1.5 dB from 50 Hz to 8 kHz. At full Resonance it reaches full size within
  0.5 s from about 200 Hz up, and within about 1 s at 50 Hz.
- **Tuning**: within 5 cents of the Cutoff from 55 Hz to 4 kHz, and within 15 cents up to 10 kHz, at 44.1 to 192 kHz and
  every Quality (measured: within 0.3 cents everywhere); Keys 100% plays C2 to C7 in tune.
- **How long the filter rings** after the input stops (to 60 dB down, at 1 kHz; five times longer at 200 Hz): about
  12 ms at 12:00, 95 ms at 3:00, 330 ms at 88% (about 3:25), and it never stops from 90% up. A short ring at middle
  Resonance is normal for a ladder filter; long tails come from the top of the knob or from Strike.
- **A strike**: rises in about 1 ms, falls 60 dB in the Decay time (0.22 s at 12:00, 5 s at full, 10 ms at the bottom).
  At full Resonance with VCA Post, Bias 0 and Sweep 0 it is a sine at the note's pitch for the Decay time, silent before.
- **Modulation** (0.2.0): LFO rates within 1% (measured 0.00%); synced LFOs strike on the beat (within a sample); the
  Envelope's times within 8% (measured: 100.3 ms for 100, 200 for 200, 301 for 300); 1V/Oct Depth +100% from the
  Envelope at the top is +4.000 octaves; FM from the Envelope at full doubles the sine (500 to 999.9 Hz); the CV from the
  Envelope at the top is 8 V (+4 octaves on Cutoff).
- **Nothing old changed**: with every new source Off, 0.2.0 sounds exactly like 0.1.0, sample for sample (a frozen copy
  of the 0.1.0 engine runs beside it: 20 runs, 4.75 million samples, every sample rate, random settings, notes, the side
  chain; largest difference 0).

### Decisions (from the manuals, and where they do not say)

- Modulation (0.2.0): the plugin has no jacks, so the built-in sources stand in for patch cables: the LFOs and the
  Envelope for outside modulators, the notes for a keyboard, the note sine for an outside oscillator. The new CV sources'
  voltages (LFOs and note sine +-5 V, Envelope 0 to 8 V) and the 1V/Oct Depth (+-4 octaves) are our choices.
- Note saw plays on between notes (like an oscillator patched in); a VCA (àradh mode) or the Envelope makes it a voice.
- àradh mode has the same 24 dB per octave ladder: the àradh manual gives no slope, and it is described as the same
  transistor ladder design as tràigh. Its own difference, auto-gain compensation, is in the manual.
- The ladder: four one-pole stages in a loop, solved each sample with no extra delay ("zero-delay feedback"), with one
  saturator (tanh) where the input and the feedback meet. That keeps the self-oscillating sine exactly in tune at every
  size; the saturator gives the warm overdrive and holds the sine steady.
- The cutoff knob is the resonant frequency (so the sine plays in tune), not the -3 dB point the tràigh manual uses as
  its definition; with no resonance the -3 dB point is at 0.435 of it.
- Ranges the manuals do not give are our choices: Cutoff 20 Hz to 20 kHz (tràigh's knob covers about 250 Hz to 13 kHz;
  a plugin has no CV to reach further), Fine +-6 semitones, the drive above the centre (+18 dB), linear FM's depth, where
  self-oscillation starts, the Strike envelope's shape and range, Sweep (the module's depth is fixed), the follower's
  ranges, how much àradh's gain compensation makes up (half the loss in dB), the CV's scaling (except the manual's
  3.6 V for unity on the VCA).
- The Gate/Follow output: a plugin cannot send CV out, so its toggle chooses what is normalled into the CV input (as on
  the module), and the gate can strike (Strike by Gate). In milestone 2 the follower also becomes a modulation source.
- With VCA Pre, Bias 0 and full Resonance, àradh mode drones: self-oscillation needs no input, as on the module.
- Notes in tràigh mode only move the cutoff: tràigh has no strike.
- The Signature Edition's dividers: Instruō's listing places them between inputs 1 and 2 and between 2 and 3; how
  plugging into In 2 or In 3 replaces the sub is not described, so the menus do it (Sub is the default).

## Plan

1. **Milestone 1 (0.1.0)**: repo, build, installer, the real panel, both modes complete (the ladder, the mixer with its
   dividers, Cutoff, Fine, Resonance and self-oscillation, linear FM, the VCA Pre and Post, Strike, the follower, the
   comparator, the CV with its targets), MIDI strike and key tracking, Pitch Snap / Scale / Key, Mix, Limit, Quality,
   Zoom, the complete control list. Tested on both Macs.
2. **Milestone 2 (0.2.0)**: built-in modulation for the jacks (two LFOs with tempo sync, an ADSR envelope from notes, a
   1V/Oct modulation input with depth; the LFO and Envelope entries of the FM, Strike and CV menus; the follower as a
   source), Noise and Note saw as mixer sources, and factory presets (level matched with pink noise, a drum loop and a
   bass line; the manuals' patches where they fit; never changing Snap, Scale, Key or Quality). No control is added or
   changed. Tested on the Intel Mac: works.

## Later (ideas, not built unless asked)

- A ping into the filter on each strike (so a strike makes a sound with no input below self-oscillation).
- Glide on key tracking.
- Stereo subs (today the dividers work on the mix of left and right).
- The follower sent out as audio, for other plugins' side chains.

## How it is built and checked

GitHub Actions builds everything; nothing is compiled on a Mac by hand. Every push runs:

- **Engine self-test** (`engine/tests`, plain C++, no Logic): the 24 dB slope, the -3 dB point at Resonance 0, the peak
  at 12:00 (position and height), the passband's loss in each mode; where self-oscillation starts (88% silent within 2 s
  after a burst, 92% steady within 0.5 s); the sine's level from 50 Hz to 8 kHz and its purity; tuning at full Resonance
  at 44.1 to 192 kHz and every Quality (180 runs, 55 Hz to 10 kHz); key tracking (Keys 100%: C2 to C7; 50%); Snap and
  Scale; the ring times at 12:00, 3:00 and 3:25; the Strike envelope (rise, the Decay at 0, 12:00 and full), the struck
  sine at full Resonance (silent before, in tune, its decay), Sweep, Velocity, the Strike button, tràigh ignoring
  strikes; the VCA (Bias points, Post silencing and Pre droning at full Resonance, Pre drive); the mixer (the level
  points, the drive), the subs (one and two octaves down, band-limited), àradh hearing In 1 only; linear FM sidebands
  (none at 0, none in àradh mode); the follower (level, attack, release), the gate (opening and closing, one strike per
  drum hit), the manual's compressor patch, CV to Cutoff and Resonance, the side chain as CV; random settings every 32
  samples with notes and the side chain at 44.1 to 192 kHz (finite and bounded); every switch flipped on a low sine (no
  clicks); Quality switching (no clicks, the same latency); silence in, silence out; aliasing at each Quality; the
  first-load sound (pink noise as loud as it went in, within 2 dB, and filtered). From 0.2.0: the frozen 0.1.0 engine
  against this one with every new source Off (sample for sample); the LFOs (free rates, the seven shapes band-limited
  and full size at 20 Hz, sync striking on the beat while playing and running at the tempo while stopped); the
  Envelope's four stages; the 1V/Oct input from the Envelope, the side chain, the follower, an LFO and the note sine;
  FM from the Envelope and an LFO; the CV from the Envelope, an LFO and the note sine; Strike by LFO (and tràigh ignoring
  it); the menus changed while playing (no clicks); Noise (level, a different noise per side) and Note saw (pitch,
  level, band-limited); every preset level matched within 1 dB, bounded with loud noise and notes, keeping Snap, Scale,
  Key and Quality. **CPU, with a hard limit: 2x under 10%, 4x under 15%, 8x under 30% of one core at 48 kHz**, in the
  worst case with every modulation running (all inputs driven with their subs or with Noise and Note saw, audio-rate FM
  and the note sine into 1V/Oct in tràigh, or the note sine as CV on every target with the VCA and LFO strikes in àradh,
  notes, stereo); the run's ENGINE-CPU line gives the numbers.
- **Plugin-layer check** (`check/`, `HashigoCheck`): the control list against the stored 0.1.0 list, plain ids, saved
  projects (this version and every earlier one, missing controls getting defaults), the first-load sound, hosting like
  Logic (mono, stereo, mono-to-stereo, 44.1 to 192 kHz, odd block sizes, notes, bypass, a new sample rate), the latency
  Logic is told against the real one at every Quality, a note striking on its exact sample, the Strike button, the side
  chain as a MIDI-controlled effect; the panel: every zoom size, the title between its ornaments at five sizes
  (measured, and in the drawn pixels), every text drawn fitting the panel and touching no other (first load and busy
  states in both modes), every knob value over its whole range and every menu entry fitting its place, no two controls
  overlapping, the dimming rules (the mode, the controls that do nothing at the moment, the modulation sources only while
  used), every preset's panel, each knob's value area holding its widest value, the stored artwork, the live update much
  lighter than drawing the whole panel; heavy automation of every control with notes and the side chain; the presets
  (Logic's list, each setting its controls and keeping Snap, Scale, Key and Quality, the panel's menu, saved with the
  project); Logic's tempo reaching the synced LFOs (a play head like Logic's, at 120 and 90 bpm); CPU. It also draws
  pictures of the panel (the `panel-pictures` download of each run).
- **macOS build**: AU and VST3, universal binary checked with `lipo`, ad-hoc signed, Apple's `auval` (a hard gate),
  `pluginval` at strictness 5 for AU and VST3 (also a hard gate), and the package with the installer and INSTALL.txt.

Layout: `engine/` (the sound: plain C++17, no JUCE, reusable), `plugin/` (the AU / VST3 wrapper, controls, panel),
`check/` (the plugin-layer check), `tools/install/` (the shared installer, unchanged).

Codes (fixed for good): AU type `aumf` (MIDI-controlled effect), plugin code `Hshg` (used by no other particledots
plugin: checked against Anms, Mqud, Trka, Pdwr, PdwS, Cmpl, Ceo1, Bead, Spky, Smru), manufacturer `Pdot`, bundle id
`com.particledots.hashigolpf`, internal name `HashigoLPF`, name in Logic `Hashigo LPF`.

**Every control was fixed in 0.1.0** (50 controls: ids, order, ranges and menus, including the 12 for milestone 2 and the
milestone 2 entries of the menus), so automation and saved projects never break. They are listed in
`check/golden/layout-0.1.0.txt`, which every build checks; 0.2.0 added, renamed and moved nothing.

## Reused code (all from particledots repos)

- **MODUQUAD** (the template): the repo layout, the workflow, the check program, the README and CHANGELOG style, the
  installer (unchanged), `Style.h` (Anamnesis 0.3.1's colours, fonts and drawing helpers, unchanged; only the panel size
  and the title's place are Hashigo LPF's), the knobs, switches, menus and stored-artwork drawing, the fonts; the
  oversampling (`Resampling`, from PEDWAR) and the click-free Quality switch with the same latency at every Quality, the
  band-limited shapers and the soft-knee limiter (`Nonlinear.h`, from PEDWAR; the knee is also the mixer's soft clip),
  the MIDI note handling and key tracking with notes landing on their exact sample, Pitch Snap / Scale / Key
  (`Pitch.h`, `Scales.h`, from COMPLICATOR), the MIDI-controlled effect with a side chain (AU type, buses, the
  silent-track rule); in 0.2.0, the LFOs (shapes, band-limiting, sync to Logic's bar), the source cross-fade, the
  presets' level matching and test material, and the frozen-engine comparison.
- **New**: the ladder (zero-delay feedback with the saturator in the loop, self-oscillation, gain compensation), the
  three-input mixer with its drive and the band-limited dividers, linear FM, the VCA Pre and Post, the Strike envelope
  and Sweep, the follower, the comparator, the CV with its normalling and four targets, the mode switch and its dimming,
  the round Strike button, the Response and Path sections and the panel; in 0.2.0, the ADSR Envelope, the 1V/Oct
  modulation input, Strike by LFO, the new CV sources, Noise and Note saw, the presets, the Modulation and Presets
  sections, redrawing values only when they change.

Fonts: Space Grotesk (SIL Open Font License, `plugin/Fonts/OFL-SpaceGrotesk.txt`) and, for the title, Marcellus (SIL
Open Font License, `plugin/Fonts/OFL-Marcellus.txt`), both built into the plugin.

## Test results

**Milestone 2 (0.2.0), 2026-12-04: works.** Intel Mac (macOS 12.7.8, Logic Pro 10.7.8), run 47462645398. All six steps of
the test list behaved as described; nothing adverse detected:

- As an Audio FX on drums: Bar Sweep and Eighth Wobble move in time with the song.
- Compressor, Noise Gate and Drum Pings on drums: about as loud as bypassed.
- As an AU MIDI-controlled effect: East Coast Synth Voice and West Coast Synth Voice play as synth voices from notes.
- Sine Waveform Generator: C3, C4 and C5 in tune with a piano.
- Init with 1V/Oct from LFO 1 at Depth +50%: LFO 1's controls light up, the sound sweeps, Sync shows bar lengths.
- A project saved with 0.1.0 (step 6, where one was at hand).

**Milestone 1 (0.1.0), 2026-12-04: works.** M4 Mac mini (macOS Tahoe, Logic Pro 11.2.2) and Intel Mac (macOS 12.7.8,
Logic Pro 10.7.8), run 47454353077:

- As an Audio FX on drums and a synth part: the panel as the approved draft; filtered and about as loud as with the
  plugin off.
- Resonance swept from fully left to fully right, and Cutoff swept, while playing: no crackles or pops; the filter
  self-oscillates (whistles) near the top of the knob as described.
- As an AU MIDI-controlled effect, Resonance full, Cutoff at C4: notes C3, C4 and C5 play in tune with a piano.
- àradh mode, Bias and Sweep fully left: each note pings at its pitch and Decay sets its length (very LPG-like).
- Zoom 150% and Quality 8x, saved and reopened: both came back; no clicks or artifacts at 8x.
