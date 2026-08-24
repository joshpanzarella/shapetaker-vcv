# Chiaroscuro: Operating Manual

*A 16-voice stereo VCA and five-headed distortion core. For everything between clean gain and scorched edges.*

## Description

Chiaroscuro places a polyphonic stereo VCA in front of a distortion engine whose five topologies can be switched by hand or under voltage control. The clean path has useful headroom above unity, while the wet path is level-matched continuously so a move from dry to ruined does not have to become a move from quiet to loud.

The controls have distinct jobs. **VCA** sets the clean signal level. **DIST** changes the selected algorithm from transparent to fully developed. **DRIVE** pushes more level into that algorithm. **MIX** crossfades the VCA output with the compensated distortion path. Keeping those roles separate makes Chiaroscuro equally comfortable as a last VCA, a restrained color stage, or a voltage-controlled demolition crew.

## Initial Operation

1. Connect an audio source to **L IN**. Leave **R IN** empty for dual-mono operation, or patch it for stereo.
2. Connect **L OUT** and **R OUT** to a mixer or output stage.
3. Raise **VCA** to noon. The factory setting is closed, so silence from a new module is expected.
4. Leave **DIST**, **DRIVE**, and **MIX** at zero to hear the clean VCA.
5. Raise **DIST**, then **DRIVE**, and finally **MIX**. Turn **TYPE** to compare the five distortion circuits at a similar apparent level.

## Architecture

### Voltage-Controlled Amplifier

- **VCA:** Sets the resting gain from silence to unity. **VCA CV** adds directly to it at 10 V per unit of gain. The combined value is clamped from 0× to 2× before the response curve.
- **LIN / EXP:** In Linear mode the combined control is the gain. In Exponential mode it is squared, so envelopes open more sharply and the available CV-driven boost extends to 4×.
- **L/R LINK:** Replaces the right input with the left input. With **R IN** unpatched, the same normalization already happens automatically; LINK is useful when a right signal is patched but you want to override it.

The final output is linear through ordinary levels. Above roughly ±8 V it enters a soft knee and approaches a ceiling near ±11.7 V instead of clipping abruptly.

### Distortion Core

- **TYPE:** Selects one of five algorithms. **TYPE CV** is added to the switch position; from the first position, 0–10 V traverses the selector and pins at the final type.
- **DIST:** Opens the selected algorithm and governs its internal intensity. This is the control that changes fold count, bit depth and sample hold, or the ring modulator's carrier.
- **DRIVE:** Adds pre-gain to the wet path. It determines how hard the VCA signal strikes the selected circuit without changing the clean path.
- **MIX:** Crossfades from the clean VCA output to the level-matched wet signal.
- **CONTRAST:** Ties the distortion depth to how loud the signal already is. Centred is off. Clockwise makes loud passages dirty and lets quiet ones through clean. Counter-clockwise reverses it, so a note grits up as it decays and cleans up when you play hard. It is added on top of DIST, so DIST sets the floor and CONTRAST decides how far above it the signal can push. **Per voice:** in a chord, a quiet note can break up while a loud one stays clean.
- **TILT:** Splits the distortion depth across the two sides. Centred is off; either direction makes one side dirtier than the other by up to half the DIST range. Everything before this point is identical left and right, so TILT is what makes the module genuinely stereo rather than dual-mono.

**DIST**, **DRIVE**, and **MIX** each have a bipolar attenuverter. At full positive attenuation, 0–10 V adds the full control range; turning the attenuverter negative subtracts it. These three controls, TYPE, and the sidechain are global: their first CV channel is applied to every audio voice.

### Distortion Topologies

1. **Hard Clip:** A narrowing-knee rail clipper. Low DIST settings saturate; high settings become sharp and confrontational.
2. **Tube Sat:** Two asymmetric stages with program-dependent sag. Positive and negative swings bend differently, pulling even harmonics and compression into the signal.
3. **Wave Fold:** A reflective folder whose tips move from rounded toward sharp as DIST rises. Bias introduces even harmonics and the upper range crosses several folds.
4. **Bit Crush:** Dithered bit-depth reduction followed by a jittered sample hold. DIST moves from near-clean resolution toward coarse, irregular digital grind.
5. **Ring Mod:** Multiplies the signal by an internal carrier. DIST sweeps that carrier from about 20 Hz to 2 kHz while morphing it from sine through triangle to a band-limited square.

Changing TYPE is crossfaded over 12 ms, including changes made with CV, so live switching does not produce a hard discontinuity. The outgoing algorithm keeps its oversampling filters running throughout the crossfade rather than restarting them, so the switch is continuous rather than momentarily muted.

### Adaptive Makeup Gain

Each voice and each stereo side tracks the power of its clean and distorted paths independently. Chiaroscuro uses that relationship to level-match the wet signal before MIX. Ordinary program dynamics are followed slowly; a fast path engages while the distortion amount is moving so a knob turn or CV sweep is corrected without turning the circuit into a compressor.

A small mix compensation remains by design, and different algorithms can still *feel* louder because their spectra differ. The important behavior is that MIX no longer exposes the enormous raw gain differences between a quiet clean signal and a heavily driven circuit.

### Visual Feedback

- **Gain jewel:** Brightness follows the highest effective VCA gain across all voices up to unity. Above unity it shifts toward white to show the boost region that brightness alone cannot represent. Its color follows the selected display theme.
- **Distortion jewel:** Color identifies the current TYPE. Brightness combines the active DIST, DRIVE, and MIX settings, with a faint glow when any one of them is raised. These are the values after the sidechain has had its say, so in Enhancement mode the jewel stays dark between hits.

## Connections

- **L / R IN:** Polyphonic audio inputs. L is normalled to R when R is unpatched; the reverse is not true, so an R-only patch leaves L silent. The widest audio input sets the voice count, up to 16; control-voltage cables do not create additional audio voices.
- **VCA CV:** Polyphonic amplitude control. Each audio voice reads the matching CV channel, so one polyphonic envelope can articulate an entire chord.
- **DIST / DRIVE / MIX CV:** Global modulation inputs with dedicated attenuverters. Only the first channel is read.
- **CONTRAST / TILT CV:** Global bipolar modulation inputs, neither with an attenuverter. Both controls span twice the width of a unipolar one, so a ±5 V source sweeps either of them end to end from a centred knob, and a 0–10 V envelope does the same from a knob parked at minimum. Only the first channel of each is read.
- **TYPE CV:** Global voltage control of the five-position selector. Only the first channel is read.
- **SIDECHAIN:** A global detection input that accepts either audio or an envelope, with nothing to set. It measures how far the signal swings away from zero, so a ±5 V audio signal and a 0–10 V envelope both reach the top of its range; half of either reads half. A 10 ms attack / 200 ms release follower smooths the result.
- **L / R OUT:** Polyphonic stereo outputs with the same channel count as the audio inputs.

## Sidechain Operation

The context menu selects one of three behaviors. They become active only while **SIDECHAIN** is patched.

- **Enhancement (Trigger):** The sidechain envelope scales both DIST and DRIVE from zero up to their knob/CV settings. With the sidechain idle, the wet circuit is clean; a hot sidechain reveals the effect. MIX is held to at least 80% so the triggered distortion remains audible.
- **Ducking (Inverse):** A hot sidechain reduces DIST and partially backs off DRIVE. Use it to clear a dense effect around kicks, accents, or another foreground signal.
- **Direct Control:** The sidechain envelope replaces DIST and its CV. DRIVE and MIX continue to work normally.
- **Duck Level (classic):** The plain thing a sidechain usually does — a hot sidechain turns the *volume* down, to about a tenth at full. It ducks the VCA, so it also backs off how hard the signal hits the distortion, exactly as a VCA in front of a dirt box would. The distortion controls keep working normally. The gain jewel dims as it ducks.

## Calibration and Advanced Settings

The context menu contains:

- **Oversampling:** 1×, 2×, 4×, or 8×. The factory setting is 4×. Higher settings reduce foldback from the nonlinear circuits at the cost of CPU.
- **Sidechain Mode:** Enhancement, Ducking, Direct Control, or Duck Level as described above.
- **Display Theme:** Follow the shared Shapetaker theme or choose a local color for the gain jewel.

## Application Notes

**Kick-Opened Destruction:**
Select Hard Clip or Bit Crush, raise DIST and DRIVE, and choose Enhancement. Patch a kick, its envelope, or a sufficiently long trigger into SIDECHAIN. The main signal stays clean between hits and breaks open around each detected transient.

**Polyphonic Folded Pad:**
Patch a polyphonic sine or triangle chord into L IN, choose Wave Fold, and slowly modulate DRIVE. Every voice owns its own left and right distortion state, so the chord keeps its internal pitch relationships instead of collapsing into one shared nonlinear sum.

**Dirt That Fades In:**
Set DIST low, MIX high, and turn CONTRAST counter-clockwise. Notes start clean and break up as they decay, which is roughly the opposite of what a compressor does to a tail. Turn CONTRAST the other way instead and hard playing gets the dirt while quiet passages stay clear.

**Wide From A Mono Source:**
Patch one signal to L IN, leave R IN empty, and turn TILT. The two sides get different distortion depths from the same input, so the output spreads without any delay or phase trickery. Wave Fold and Bit Crush spread hardest because their timbre changes most with depth.

**VCA With Teeth:**
Leave MIX low, select Tube Sat, and open the VCA with an envelope in EXP mode. A hot signal through the upper end of the VCA receives a small program-dependent push, giving loud attacks a little more bite before the wet path is even fully exposed.

## Polyphony and Stereo

Chiaroscuro supports 16 audio voices. The voice count is the wider of L IN and R IN. A monophonic input is broadcast across a wider polyphonic side, and an unpatched R follows L; an unpatched L remains silent. The VCA is controlled per voice; the distortion controls and sidechain are shared, but the actual distortion engines and makeup trackers remain separate for every voice and stereo side.

CONTRAST is the exception among the distortion controls: the *setting* is global, but what it does is driven by each voice's own level, so the depth ends up different for every voice. TILT then makes it different again for each side.

## Operating Considerations

- **Zero DIST or zero MIX is a true DSP bypass:** The nonlinear engines and their oversamplers are skipped entirely while either the distortion amount or the mix is effectively zero, and are reset when the wet path re-engages. At high voice counts this is most of the module's CPU cost.
- **Oversampling is also tonal:** Wave Fold changes most strongly because lower rates retain more aliasing energy. Ring Mod changes modestly; the remaining types change less. Check this setting when recalling a patch that seems unexpectedly bright or thick.
- **Above-unity VCA gain is deliberate:** A full VCA knob plus +10 V reaches 2× in Linear mode and 4× in Exponential mode. The output soft knee is part of the sound at those levels.
- **Enhancement changes the meaning of the knobs:** With SIDECHAIN patched, DIST and DRIVE are maxima rather than fixed amounts, and MIX cannot fall below its 80% wet floor.
