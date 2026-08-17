# Recollect: Operating Manual

*Two memories for Evocation, because the second gesture is always where the argument begins.*

## Description

Recollect is a 10 HP Gesture-mode expander for **Evocation**. Place it immediately to Evocation's right. It adds two persistent gesture memories, separate non-destructive transforms, continuous A/B morphing, write protection, and three dedicated 0–10 V outputs for A, the morph, and B.

Evocation remains the performer: it records the gesture and supplies triggers, loop direction, loop window, phase, clock fit, and polyphonic playheads. Recollect remembers and reshapes the contour that those playheads read.

## Initial Operation

1. Place Recollect directly to the right of Evocation. The OLED changes from **AWAITING EVOCATION** when the expander link is active.
2. Select **A** and record a gesture on Evocation. When the recording finishes, it lands in memory A.
3. By default, Recollect now selects B automatically. Record a second gesture on Evocation; it lands in memory B.
4. Turn **MORPH** to move continuously between the transformed contours. Evocation's OLED and all four Envelope outputs follow the result.
5. Patch Recollect's center **MORPH OUT** if you also want that result as a fixed 0–10 V copy following Evocation lane 1.

The automatic A/B advance can be disabled under **Record target → Alternate after each capture**. If both memories are empty when Recollect first attaches, the current Evocation gesture is adopted into the selected memory and counts as the first capture.

## Memories and Capture

### A / B Buttons

The two buttons choose:

- Where the next completed Evocation recording will be stored.
- Which memory the Smooth, Simplify, Reverse, Mirror, and Normalize controls edit.

Selecting a memory never overwrites it. With automatic alternation enabled, a successful new capture selects the other memory after writing. If the destination is locked, the capture is refused and the selection does not advance.

Trimming a just-recorded gesture on Evocation is treated as an edit rather than a new take. It updates the memory that received that take even if automatic alternation has already selected the other side, and it does not advance again.

### Existing Evocation Gesture

If both Recollect memories are empty on first connection, the current local Evocation gesture fills the selected slot automatically. If the memories already contain material, attaching or reconnecting does not replace them.

The context menu can copy Evocation's current raw gesture into A or B at any time without waiting for another recording.

### Write Protection

Memory A and B can be locked independently from the context menu. A lock prevents anything that would replace or remove the stored raw gesture: capture, clear, copy into that memory, or swap. The OLED reports **A LOCKED** or **B LOCKED** when a protected operation is refused.

Transforms remain editable while a memory is locked. The lock protects the take, not the way it is currently being interpreted.

## Morphing

### MORPH

At 0%, the result is transformed A. At 100%, it is transformed B. Between them, corresponding normalized phase positions are crossfaded continuously.

When both memories are present, their original free-running durations are interpolated as well. This changes Evocation's base Gesture duration before each lane's Speed is applied. Clock fit overrides that free duration and keeps the selected lane locked to its beat division.

If only one memory is present, that memory supplies the result across the complete Morph range.

### MORPH CV

Morph CV adds to the knob at **10 V for the full A-to-B range**, then clamps at the endpoints. With MORPH centered, a bipolar ±5 V signal scans from all A to all B. Only the first CV channel is read.

## Transforms

Every transform applies to the selected memory and leaves its raw take intact.

- **REVERSE:** Flips time before playback and morphing. This changes the stored contour's direction independently of Evocation's Forward, Reverse, or Ping-Pong loop travel.
- **MIRROR:** Flips amplitude inside the normalized 0–1 range. Because it can affect only A or B, it changes the path between the two memories rather than merely inverting a final output.
- **SMOOTH:** Applies symmetrical forward/backward low-pass smoothing. It softens hand jitter without pushing the contour noticeably earlier or later.
- **SIMPLIFY:** Replaces detail with progressively fewer significant straight-line segments. Low values preserve the hand; high values reveal the geometry beneath it.
- **NORMALIZE:** Scales the transformed memory so its highest point reaches 1.0.

Transforms are evaluated in this order:

**Reverse → Mirror → Smooth → Simplify → Normalize**

Capturing a new raw gesture into an occupied memory keeps that memory's current transforms. Use **Reset selected transforms** when you want the new take unaltered.

## OLED

The display follows Evocation's selected screen theme.

- Memory A uses the current theme color; memory B uses amber.
- The selected memory's source trace is brighter, showing which contour the transform controls will change.
- The bright result curve blends from A's accent color to B's as MORPH moves.
- A and B percentages show the current crossfade weights. An empty memory's readout is dimmed because the populated side is used across the full range.
- **REC A** or **REC B** shows the destination of the next new take. A padlock appears when that destination is protected.
- The bottom line summarizes Reverse, Mirror, Normalize, Smooth, and Simplify for the selected memory.
- Immediately after a transform changes, a brief **RAW** overlay compares the untransformed take. This is visual only; CV updates immediately.

## Connections

### Input

- **MORPH CV:** Adds global voltage control to the Morph knob. 10 V spans the full range; only channel 1 is used.

### Outputs

- **A OUT:** The separately transformed A gesture.
- **MORPH OUT:** The current transformed A/B morph.
- **B OUT:** The separately transformed B gesture.

All three outputs are 0–10 V and polyphonic. They follow Evocation Envelope 1's active voices, Speed, sampled Phase, Phase CV, loop window, Forward/Reverse/Ping-Pong travel, and clock fit. An empty endpoint outputs 0 V; MORPH falls back to whichever memory is present.

These dedicated outputs do not inherit Evocation's per-lane voltage range, Invert, or peak-normalization settings. They are deliberately fixed 0–10 V views of the transformed memory. They also go inactive during Evocation's Gesture gate-release glide, because that release belongs to Evocation's output mapping rather than the stored contour.

## Relationship to Evocation

While Recollect is connected and at least one memory is valid, Evocation plays the morphed contour instead of its local gesture. Its four lanes still retain independent Speed, Phase, loop, clock-fit, range, normalization, and Invert settings.

Removing Recollect returns Evocation immediately to its latest local recording. Reconnecting restores Recollect's memories. Switching Evocation to ADSR makes the expander inactive for playback without erasing either memory.

## Calibration and Advanced Settings

The context menu contains:

- **Record target:** Select A or B and enable or disable **Alternate after each capture**. Alternation is on by default.
- **Memory write protection:** Lock A or B independently.
- **Capture current Evocation gesture:** Copy the present raw gesture immediately into A or B.
- **Memory operations:** Copy A to B, copy B to A, swap the two memories, or clear either one.
- **Reset selected transforms:** Return Reverse, Mirror, Smooth, Simplify, and Normalize to their neutral settings for the selected memory.

Operations that would write into a locked destination are refused. Swap requires both memories to be unlocked.

## Application Notes

**Two-Take Performance:**
Leave automatic alternation on. Record one gesture, then immediately record the response without touching Recollect. The first lands in A, the second in B, and the selector returns to A for the next pair.

**Motion Between Opposites:**
Record a rising A and falling B, then Mirror B. MORPH now travels between related upward contours; toggle Mirror while listening to turn that smooth family resemblance back into opposition.

**Endpoints Plus Their Argument:**
Patch A OUT, MORPH OUT, and B OUT to three timbral controls. One Evocation trigger now produces the two source gestures and the continuously voltage-controlled path between them at once.

**Protected Favorite:**
Lock A after capturing the gesture you want to keep. Continue recording experiments into B and morph toward A as a stable anchor. The lock refuses an accidental capture or clear without preventing you from smoothing or reversing A.

## Polyphony and Timing

Recollect mirrors the active channel count and sampled phase of Evocation lane 1, up to 16 voices. It does not run an independent clock or trigger detector. A/B duration morphing affects Evocation's free-running timing; all dedicated outputs then follow the phases Evocation sends back.

## Operating Considerations

- **Placement is exact:** Recollect must be the module immediately to Evocation's right. Another module or a gap breaks the expander connection.
- **Capture occurs on completion:** The selected destination is read when the finished gesture arrives, not when the finger first touches Evocation.
- **Automatic advance follows successful new takes only:** Locks do not skip a slot, and trims do not advance the selector a second time.
- **Transforms do not rewrite memory:** Every transform can be changed or reset later without an undo system.
- **Patch persistence:** Both raw memories, their durations, transforms, locks, selected target, automatic-alternation setting, last capture association, and Morph knob position are saved with the Rack patch.
