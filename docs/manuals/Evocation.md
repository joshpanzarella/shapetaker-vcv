# Evocation: Operating Manual

*Draw one voltage by hand, then let four polyphonic playheads remember it differently.*

## Description

Evocation is two envelope instruments sharing one panel. In **GESTURE** mode, the touch strip records up to five seconds of vertical motion as a 0–10 V contour. Four playback lanes read that same contour with independent speed, phase, loop direction, loop window, inversion, clock fit, and voltage range.

In **ADSR** mode, those four lanes carry one common polyphonic Attack–Decay–Sustain–Release envelope. The lane buttons become stage selectors, and the large Speed and Phase controls edit the selected stage's time, level, and curvature.

The distinction matters: Gesture mode is one memory with four ways through it; ADSR mode is one classic envelope copied to four independently mapped outputs.

## Initial Operation

1. Leave **MODE** in GESTURE.
2. Click and hold the touch strip, then move vertically. High on the strip records 10 V; low records 0 V. Time moves forward while you hold, regardless of horizontal position.
3. Release to finish the gesture. Recording stops automatically after five seconds if you continue holding.
4. Press **TRIGGER** to hear all four lanes. Their factory speeds are 1×, 2×, 4×, and 8×.
5. Press lane button **1–4** to select a lane, then turn **SPEED** or **PHASE**, or press the shared **LOOP** and **INVERT** pads.

## Gesture Architecture

### Touch Strip and Gesture Memory

The strip records vertical position against elapsed time. Capture is capped at 960 samples per second, then rebuilt into an interpolation table for smooth playback. A gesture can last from a quick flick to five seconds and is saved with the patch.

Starting a new recording stops all playback and replaces Evocation's local gesture when the recording finishes. Switching to ADSR preserves that gesture in the background; switching back restores it.

### Four Playback Lanes

The four numbered buttons select which lane the shared controls edit.

- **SPEED:** Free-running playback from 0.05× to 8×. The factory lane values are 1×, 2×, 4×, and 8×.
- **PHASE:** Offsets the selected lane through one complete turn of the gesture.
- **LOOP:** Successive presses cycle **Off → Forward → Reverse → Ping-Pong → Off** for the selected lane.
- **INVERT:** Reverses the selected output range. A 0–10 V contour becomes 10–0 V; a −5 to +5 V contour changes sign.

The LOOP and INVERT pads are shared controls, not four separate switches. Selecting a different lane recalls that lane's stored state and updates the nearby status lamps.

### Loop Windows

When the selected lane is looping, colored start and end markers appear on the OLED. Drag either marker or its vertical guide to define the active window.

- **Forward:** Travels from start to end and wraps to start.
- **Reverse:** Travels from end to start and wraps to end.
- **Ping-Pong:** Reflects at both boundaries. EOC fires only after a complete forward-and-back journey returns to start.

PHASE and Phase CV scan within the chosen window. A full phase turn always covers that window, however narrow it is.

### Speed and Phase CV

Each lane has its own polyphonic **SPEED CV** and **PHASE CV** input.

- **Speed CV:** Exponential and multiplicative. +5 V doubles the current speed, −5 V halves it, and +10 V multiplies it by four before the 0.05×–8× clamp.
- **Phase CV:** 10 V adds one complete phase turn. The result wraps, so bipolar modulation is welcome.

Both inputs are smoothed separately for every lane and polyphonic voice. When clock fit is active for a lane, its Speed knob and Speed CV are ignored; Phase remains active.

### Trigger and Gate Behavior

- **Manual TRIGGER:** Fires every lane. With polyphonic Trigger or Gate cables patched, it fires the wider connected channel count; with neither, it fires one voice. It follows the Gesture trigger behavior selected in the context menu.
- **TRIGGER IN:** By default, each rising edge restarts the corresponding voice at the beginning of the full gesture, or at the appropriate edge of its loop window. **Gesture trigger behavior → Keep active loops running** instead protects loop lanes that are already traversing their contour. Idle loops, one-shots, and lanes already releasing still start normally. A short output glide softens restarted lanes.
- **GATE IN:** A rising edge starts playback. A falling edge leaves the gesture path and glides the current voltage to 0 V, with a slightly longer release from higher levels.

If both Trigger and Gate are connected in Gesture mode, Trigger takes priority and Gate is not read. In ADSR mode, both inputs retain their separate roles.

### Trim

- **TRIM LEAD:** Removes a sustained quiet opening. It treats a region below 1 V for at least 25 ms as silence, then confirms 12 ms of activity before the cut. Hysteresis keeps a single noise spike from defeating the operation.
- **TRIM TAIL:** Removes the quiet region after the final active point and adds a return to 0 V where needed.

Trimming changes the gesture's free-running duration. It is non-applicable when there is no usable gesture; the OLED reports **NO TRIM**.

## ADSR Architecture

Flip **MODE** to ADSR. The numbered buttons now select:

1. **Attack**
2. **Decay**
3. **Sustain**
4. **Release**

The shared controls edit the selected stage:

- **SPEED:** Attack and Release span 1 ms to 5 s. Decay spans 1 ms to 2 s. Sustain uses the same knob as a 0–100% level control.
- **PHASE:** For Attack, Decay, and Release, moves from logarithmic below center through linear at center to exponential above center. Sustain has no contour of its own.
- **Touch strip:** For Attack, Decay, and Release, horizontal position sets time and vertical position sets contour. With Sustain selected, vertical position sets level. Editing the strip does not fire the envelope.

**GATE IN** performs the conventional ADSR cycle: a rising edge begins Attack, a held gate sustains, and a falling edge begins Release. **TRIGGER IN** and the manual button create a one-shot: the envelope reaches Sustain, releases automatically, and completes without a held gate.

All four Envelope outputs carry this same ADSR shape, but each retains its own Invert, voltage range, and peak-normalization setting. In ADSR mode LOOP is a simple Off/On cycle flag. Because the four outputs share one ADSR engine, enabling LOOP for any lane causes completed one-shots to retrigger the common envelope.

The per-lane Speed CV and Phase CV inputs are Gesture-mode controls in the current release; they do not modulate ADSR times or contours. The **Quantize ADSR Phase CV** context-menu item is retained in saved state but does not currently change the ADSR signal path.

## Clock Fitting

The **CLOCK** input supplies tempo only; it never triggers an envelope. Four accepted rising edges establish a beat period from three intervals. Pulses within 5 ms of the previous accepted edge are ignored, small timing changes are smoothed, and a meaningful tempo jump or a lost clock reopens acquisition.

Each Gesture lane can remain **Free** or fit its active playback region to:

- 1/4 beat
- 1/2 beat
- 1 beat
- 2 beats
- 4 beats

Click the outlined timing capsule at the top center of the OLED to cycle the selected lane's setting, or choose it directly from the context menu. With LOOP off, the complete gesture occupies the chosen duration. With Forward or Reverse, the loop window occupies it. With Ping-Pong, each one-way leg occupies it.

While the clock is being learned, the OLED shows **MEAS CLK**. Until a valid period exists, the lane continues at its free speed.

## OLED

The display shows:

- The stored local gesture or the transformed/morphed contour returned by Recollect.
- The selected lane and its Speed, Phase, loop state, and clock fit.
- Colored loop-window markers when the selected Gesture lane is looping.
- Polyphonic playheads for active voices.
- ADSR stage shape and timing while in ADSR mode.
- Recording and clock-acquisition status.

Its phosphor color can follow the shared Shapetaker display theme or use a local Phosphor, Lunar, Solar, or Amber setting.

## Connections

### Inputs

- **TRIGGER:** Polyphonic rising-edge input. Restarts Gesture playback or fires an ADSR one-shot.
- **GATE:** Polyphonic gate input. Starts and releases a Gesture voice, or holds the ADSR Sustain stage.
- **CLOCK:** Monophonic timing reference for Gesture clock fit. Only the first channel is used.
- **SPEED 1–4 CV:** Polyphonic Gesture speed modulation; +5 V doubles speed.
- **PHASE 1–4 CV:** Polyphonic Gesture phase modulation; 10 V spans one turn.

### Outputs

- **ENVELOPE 1–4:** The four CV lanes. The factory range is 0–10 V; each can instead be 0–5 V or −5 to +5 V.
- **GATE 1–4:** 10 V while the corresponding playback lane or ADSR voice is active.
- **EOC 1–4:** A 1 ms, 10 V pulse at one-shot completion or the loop boundary defined by the selected direction.

## Recollect Expander

Place **Recollect** immediately to Evocation's right. In Gesture mode it replaces the playback contour with two persistent memories, transformed separately and morphed together. Evocation still owns recording, triggers, clock fit, loop windows, phase, voltage ranges, and polyphonic playback.

Recollect captures completed Evocation recordings. Evocation also keeps the latest recording locally, so removing the expander returns playback to that local gesture; reconnecting restores the expander memories.

Recollect is inactive while Evocation is in ADSR mode. Its memories remain stored.

## Calibration and Advanced Settings

The context menu contains:

- **Gesture Mode / ADSR Mode:** The menu equivalents of the panel switch.
- **Gesture Trigger Behavior:** Choose whether manual and external triggers restart active loop lanes or leave those loops running. Existing patches default to **Restart active loops**. Gate rising is unaffected.
- **Clock Fit:** Set Free or a beat division independently for each Gesture lane.
- **Output Voltage Ranges:** Choose 0–10 V, 0–5 V, or −5 to +5 V independently for each lane.
- **Normalize Gesture Peak:** Scales the active gesture against its peak reference without rewriting the stored gesture. With Recollect attached, that reference follows the selected endpoint or the interpolated A/B peak values.
- **Display Theme:** Follow the shared theme or choose a local OLED color.
- **Quantize ADSR Phase CV:** Saved for compatibility, but currently has no effect because ADSR contour CV is not in the signal path.

## Application Notes

**Four Speeds From One Hand:**
Record a slow rise and fall. Leave the lanes at 1×, 2×, 4×, and 8×, then trigger them together. Patch the outputs to timbre, panning, filter cutoff, and amplitude for one gesture that unfolds at four scales.

**A Loop Small Enough to Sing:**
Enable Forward or Ping-Pong, narrow the OLED markers around a textured fragment, and raise Speed. Phase-offset the other lanes inside nearby windows. Evocation becomes a bank of related LFOs and can enter the audio range at the smallest windows and highest speeds.

**Clocked Gesture Canon:**
Fit the lanes to 1/2, 1, 2, and 4 beats, then give each a different Phase. The same hand-drawn contour becomes a tempo-locked canon without changing the recording.

**Four Mappings of One ADSR:**
In ADSR mode, leave Envelope 1 at 0–10 V, set Envelope 2 to 0–5 V, set Envelope 3 to bipolar, and invert Envelope 4. One gate now drives four compatible destinations from a single shape.

## Polyphony

Evocation supports up to 16 voices. Output width follows the connected Trigger and Gate channel counts and remains wide enough for active releases, preventing old notes from being collapsed into a monophonic control signal downstream.

Every Gesture lane owns a playhead, speed smoother, phase smoother, Gate, and EOC pulse for every voice—up to 64 independent gesture playheads. ADSR uses one envelope engine per voice, then maps that voice to all four output lanes.

## Operating Considerations

- **Gesture trigger policy:** Manual and external Trigger edges restart every lane by default. **Keep active loops running** protects only loops already traversing their contour; one-shots, idle loops, releasing lanes, and Gate starts still return to their appropriate boundary. The 12 ms retrigger glide reduces clicks on restarted lanes.
- **Gate has Gesture priority rules:** With both Trigger and Gate patched in Gesture mode, only Trigger is processed.
- **Clock fit replaces speed:** A fitted lane ignores its Speed knob and Speed CV until returned to Free.
- **Phase wraps:** Phase offsets do not delay the trigger; they change which point is sampled from the already-running contour.
- **Empty Gesture outputs have zero channels:** Once a gesture exists, idle outputs retain at least one channel at 0 V.
