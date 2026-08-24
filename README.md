# Shapetaker

Shapetaker is a collection of modules for [VCV Rack 2](https://vcvrack.com/)
focused on characterful oscillators and organic, hardware-inspired sound —
vintage-styled panels, CRT-style displays, and DSP with deliberate analog
imperfection baked in.

## Modules

### Clairaudient

A dual sigmoid oscillator (V/Z) with morphing waveforms and stereo
crossfading.

- Two oscillators, each running a symmetric-detuned stereo pair, with
  saw-to-sigmoid waveform morphing (or PWM mode) and polyBLEP/oversampled
  anti-aliasing.
- **Formant engine**: internal audio-rate modulation of the sigmoid slope and
  transition center, ratio-locked to each oscillator's pitch. DEPTH, RATIO,
  ASYM, and a true mono-to-wide WIDTH control.
- Cross-sync and reverse sync (off / on / mutual) with a CHANCE control for
  probabilistic direction flips.
- Built-in oscilloscope display (waveform or Lissajous) with selectable CRT
  themes, equal-power or stereo-swap crossfade curves, and a Vintage
  character macro (drift, voice character, output color) in the context
  menu.

See the [Clairaudient manual](docs/manuals/Clairaudient.md).

### Chiaroscuro

A stereo VCA and distortion core, named for the painting technique of
dramatic light against dark.

- 16-voice polyphonic stereo VCA with linear or exponential response, and
  usable headroom above unity — CV against an open knob amplifies up to 2x
  (4x through the exponential curve) into a soft-clipping output stage.
- Five distortion topologies: hard clip, tube saturation, wave folding, bit
  crushing, and ring modulation, crossfaded on the way between types.
- **Adaptive makeup gain**: the wet path is level-matched to the clean
  signal before the wet/dry blend, so sweeping MIX is an equal-loudness
  crossfade rather than a volume jump, whatever the distortion type.
- Sidechain input with three modes — enhancement, ducking, or direct
  control of the distortion amount.
- Selectable 1x/2x/4x/8x oversampling, and CV with attenuverters on the
  distortion, drive, and mix controls.

See the [Chiaroscuro manual](docs/manuals/Chiaroscuro.md).

### Involution

Two morphable liquid filters as a single chaotic stereo field.

- Dual 6th-order filters, 16-voice polyphonic, built from cascaded
  state-variable stages with a bounded ladder-style resonance path.
- **Form** morphs each lane continuously from 6-pole lowpass through
  resonant bandpass to highpass; Opposed Form runs lane B in reverse, so
  the two sweep past each other and meet at bandpass.
- **Couple** circulates each filter's output into the other through a
  saturated, gain-bounded return — from shared stereo movement to
  interacting resonant peaks and controlled instability.
- **Spread** separates the two cutoffs symmetrically across three octaves.
- An internal Lorenz attractor animates the field, with rate and depth
  controls, a freeze gate, and a selectable destination (cutoff, cutoff
  plus resonance, or the full field including Form and Couple).
- Four routing topologies — parallel, serial either way, or mid/side — plus
  per-lane 1V/oct cutoff tracking and a CRT chaos visualizer.

See the [Involution manual](docs/manuals/Involution.md).

### Evocation

A gesture recorder and a polyphonic ADSR sharing one panel.

- **Gesture mode**: the touch strip records up to five seconds of vertical
  hand motion as a 0–10 V contour, captured at 960 samples per second and
  saved with the patch.
- Four playback lanes read that one contour with independent speed
  (0.05x–8x), phase, inversion, voltage range, and clock fit — factory set
  to 1x, 2x, 4x, and 8x.
- Per-lane loop windows dragged on the OLED, travelling forward, reverse,
  or ping-pong, with polyphonic speed and phase CV per lane.
- **ADSR mode**: the same four lanes carry one common polyphonic
  attack–decay–sustain–release envelope, the lane buttons becoming stage
  selectors for time, level, and curvature.
- Lead and tail trimming that finds the quiet regions either side of the
  gesture and cuts them with hysteresis, so a single spike cannot defeat it.

See the [Evocation manual](docs/manuals/Evocation.md).

### Recollect

Two gesture memories for Evocation, and a continuous path between them.

- A 10 HP expander that docks to Evocation's right and adds two persistent
  gesture memories, A and B, with automatic alternation after each capture.
- **Morph** crossfades the two contours by normalized phase, interpolating
  their free-running durations as well, so the result changes Evocation's
  gesture duration and not just its shape.
- Five non-destructive transforms per memory — reverse, mirror, smooth,
  simplify, and normalize — that reshape playback while leaving the
  original take intact.
- Independent write protection per memory, guarding the take against
  capture, clear, copy, and swap while leaving its transforms editable.
- Three dedicated 0–10 V outputs for A, the morph result, and B.

See the [Recollect manual](docs/manuals/Recollect.md).

### Specula

A dual vintage VU meter that sits inline without touching the signal.

- Needle ballistics modelled on mechanical movements: fast attack, slow
  release, over a -20 dB to +3 dB dial calibrated so a standard 10 Vpp Rack
  level reads 0 VU.
- Transparent pass-through — inputs are duplicated at the outputs with no
  latency or colouration, preserving the full 16-channel count of a
  polyphonic cable. Metering a patch never costs you voices.
- Meters the peak across all active channels, so a spike on any one voice
  is visible.
- Adjustable dial illumination in the context menu.

See the [Specula manual](docs/manuals/Specula.md).

### Utility Panel

A blank panel that resizes to the gap you have.

- Any width from 2 HP to 64 HP, dragged in 1 HP steps from either edge.
- Measures the surrounding slot and fits it automatically when first
  placed; double-click any time to re-fit after the rack changes around it.
- The same leather finish as the rest of the series, with screws that
  reposition as the width changes.

See the [Utility Panel manual](docs/manuals/UtilityPanel.md).

## Building

Build like any VCV Rack plugin, with the
[Rack SDK](https://vcvrack.com/manual/Building#Building-Rack-plugins):

```sh
export RACK_DIR=/path/to/Rack-SDK
make
make install
```

## License

Source code is licensed under
[GPL-3.0-or-later](https://spdx.org/licenses/GPL-3.0-or-later.html) — see
[LICENSE](LICENSE).
