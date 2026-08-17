# Specula: Operating Manual

*Two watchful needles, no opinions about what passes beneath them.*

## Description

Specula is a dual peak meter with VU-style scales and mechanical needle ballistics. It sits inline: every input sample and every polyphonic channel is copied directly to the corresponding output while the display watches from the side.

The meters answer a practical Rack question rather than pretending to be laboratory VU movements. A full-scale ±10 V signal reaches the red edge at +3 VU, and 0 VU marks the final 3 dB of headroom below it.

## Initial Operation

1. Patch a signal into **L IN** or **R IN**.
2. Read its level on the corresponding meter.
3. Continue the patch from **L OUT** or **R OUT**. The voltage and channel count are unchanged.
4. Right-click the panel if you want to dim or brighten the dial lamps.

## Architecture

### Meter Scale and Calibration

Each dial spans −20 VU to +3 VU. The detector reads absolute peak voltage and uses ±10 V peak as Rack full scale:

- **0 VU:** −3 dBFS, approximately 7.08 V peak or 14.2 Vpp.
- **+3 VU:** 0 dBFS, 10 V peak or 20 Vpp.
- **A standard ±5 V audio signal:** Approximately −3 VU.

The 0 VU mark is the center of the needle travel. The final three decibels occupy the red half of the scale, making the remaining headroom easy to see.

### Needle Ballistics

The electronic peak detector feeds a second display smoother that behaves like a mechanical movement. The needle rises with a 15 ms time constant and falls with a 450 ms time constant: fast enough to reveal a transient, slow enough to read without watching it vibrate.

This is peak-oriented metering with vintage motion, not a standards-compliant RMS VU measurement. A steady sine and a sharp transient with the same peak can therefore produce different-looking motion.

### Polyphonic Evaluation

Each side accepts up to 16 channels. The meter displays the largest absolute voltage present on any active channel, so one hot voice cannot hide inside a chord. Left and right are evaluated independently.

### Transparent Pass-Through

The outputs are direct per-sample copies of the inputs. Specula adds no filtering, gain, saturation, or delay, and preserves the exact channel count of each side. The two sides are independent; there is no L-to-R normalization.

## Connections

- **L / R IN:** Independent mono or polyphonic signal inputs.
- **L / R OUT:** Exact copies of the corresponding inputs, including every polyphonic channel.

## Calibration and Advanced Settings

The context menu contains:

- **Meter Display → Screen brightness:** Sets the dial illumination from dark to fully lit. The factory setting is 62%. This affects the artwork only; it does not alter the needle or the signal path.

## Application Notes

**Last Three Decibels:**
Place Specula immediately before an audio interface module. The red half of the dial shows the region from −3 dBFS to full scale, so +3 VU is the point at which a Rack ±10 V interface input is at its limit.

**Finding the Hot Voice:**
Insert one side into a polyphonic cable. The needle follows the hottest channel while the output preserves all voices. If a chord occasionally jumps into the red, the meter confirms that at least one voice crossed the threshold even though it does not identify which one.

**Watching Control Voltage:**
Slow unipolar and bipolar control signals can be metered as well. Because the detector uses absolute magnitude, positive and negative excursions move the needle in the same direction.

## Operating Considerations

- **No normalization:** Patching only L does not feed R. Each meter and pass-through must be patched independently.
- **Peak across voices:** The dial represents the hottest channel, not an average or sum of the polyphonic cable.
- **No signal, no cable:** An unpatched input gives its output zero channels rather than creating a silent monophonic cable.
