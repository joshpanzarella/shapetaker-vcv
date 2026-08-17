# Involution: Operating Manual

*Two liquid filters orbiting one strange attractor. Sometimes they agree.*

## Description

Involution joins two morphable filters as a stereo field. Each lane can move continuously from a deep 6-pole lowpass through resonant bandpass to 2-pole highpass, but the pair is more interesting than either filter alone: **SPREAD** separates their cutoffs, **COUPLE** circulates one lane into the other, and four routing topologies decide whether they work beside, through, or across each other.

An internal Lorenz attractor gives the field motion that never quite repeats. Separate axes move filters A and B while a third can pull their resonance, Form, and Couple in opposite directions. The result ranges from a warm stereo filter to a slowly seeking resonant organism.

## Initial Operation

1. Connect a harmonically rich signal to **A IN**. Leave **B IN** empty to send the same source to both lanes.
2. Connect **A OUT** and **B OUT** to a stereo path.
3. Turn both **CUTOFF** controls down from their fully open factory positions and raise **RESONANCE** until the peaks become audible.
4. Move **FORM** from lowpass through bandpass to highpass.
5. Raise **SPREAD** to pull the cutoffs apart, then add **CHAOS DEPTH**.
6. Bring up **COUPLE** slowly. At high resonance, the two lanes begin to answer one another.

## Architecture

### Dual Liquid Filters

Each lane contains three cascaded 2-pole state-variable stages, run at 4× oversampling, with a global ladder-style resonance return. The core is deliberately driven into asymmetric saturation and protects low frequencies from being swallowed by the feedback loop.

**FORM** crossfades between the actual responses inside that core:

- **0%:** 6-pole lowpass.
- **50%:** Resonant bandpass.
- **100%:** 2-pole highpass.

The complete cascade and resonance path continue to run at every Form position, so the three responses feel like one instrument rather than unrelated filter modes.

### Filter Character

In the factory **Liquid** character, an input transient briefly breathes the cutoff upward. Resonant energy and a downward cutoff sweep create a slower bloom and pull, giving the circuit its seeking-and-settling motion.

- **Still:** Removes the level-dependent movement while retaining the filter, resonance, saturation, and chaotic modulation.
- **Liquid:** The calibrated response.
- **Volatile:** Exaggerates the breath, bloom, and sweep grip.

### Couple

**COUPLE** feeds the previous output of A into B and the previous output of B into A. The return is saturated and its maximum gain is bounded before it re-enters the filters. Low values tie the stereo movement together; high values create circulating harmonics, interacting peaks, and controlled instability.

Couple CV is added at 10 V for the full range. It is polyphonic: each audio voice can have a different coupling amount.

### Spread

**SPREAD** lowers A and raises B by equal octave ratios. At maximum, the two cutoffs are three octaves apart in total—A is 1.5 octaves below its setting and B is 1.5 octaves above its setting.

Spread CV is shared by the whole module and uses its first channel. At 10 V it adds the full three-octave separation. A small fixed per-voice offset remains in addition to the panel spread so the resonant peaks of a chord do not stack perfectly.

### Lorenz Filter Field

The Lorenz attractor supplies three related, non-repeating signals. A and B receive different axes for cutoff movement; the third axis controls the rest of the field when its destination permits it. The fourth polyphonic voice and all voices after it invert their assigned axis, keeping a large chord from marching as one block.

**CHAOS DEPTH** scales this motion. **CHAOS RATE** runs from 0.01 Hz to 10 Hz. Rate CV is shared and additive at 0.5 Hz per volt, then clamped to that range.

The context-menu **Chaos Destination** decides how much is allowed to move:

- **Cutoff:** Only the two cutoff frequencies.
- **Cutoff + resonance:** Cutoff plus opposing resonance motion.
- **Full filter field:** Cutoff and resonance, with subtler movement of Form and Couple.

A second, slower attractor adds microscopic cutoff drift. Clicking the CRT latches both sources at their present values; click again to release them. **FREEZE GATE** pauses the same field while held at 1 V or above without changing the latch.

### Opposed Form

With **Opposed Form** enabled, A follows FORM normally and B moves backward. At one end A is lowpass while B is highpass; they meet at bandpass in the center and exchange places at the other end. Form CV and full-field chaos preserve that opposition.

### Routing Topologies

- **Parallel stereo:** A and B process their inputs independently.
- **Serial A into B:** A's filtered output is added into B's driven input.
- **Serial B into A:** B's filtered output is added into A's driven input.
- **Mid / Side:** A filters the stereo mid signal and B filters the side signal before the pair is decoded back to A/B outputs.

COUPLE remains active in every topology, so serial routing and cross-coupling can coexist.

## Controls and Connections

### Filter Lanes

- **CUTOFF A / B:** Base cutoff from 20 Hz to approximately 20.5 kHz before sample-rate limiting. The curve gives extra travel to the musical midrange.
- **RESONANCE A / B:** Global resonant feedback. The upper range can cross into stabilized self-oscillation.
- **LINK CUTOFF / LINK RESONANCE:** Link either A/B pair. Engaging a link first copies A to B; after that, moving either knob moves the other.
- **CUTOFF CV A / B:** Attenuverted and polyphonic. In normal mode, 10 V at full attenuation spans the normalized cutoff range. In 1V/oct mode, the attenuverter becomes tracking amount and direction: +1 passes one octave per volt, −1 tracks in reverse.
- **RESONANCE CV A / B:** Attenuverted and polyphonic. At full positive attenuation, +10 V adds 1.0 to the raw resonance setting—enough to cross its 0.707–1.6 panel range—while negative attenuation subtracts.

### Filter Field

- **COUPLE / COUPLE CV:** Cross-coupling. CV is polyphonic and 10 V spans the full range.
- **FORM / FORM CV:** Lowpass-to-bandpass-to-highpass morph. CV is polyphonic and 10 V spans the full range.
- **CHAOS DEPTH / DEPTH CV:** Lorenz modulation amount. CV is polyphonic and 10 V spans the full range.
- **CHAOS RATE / RATE CV:** Shared attractor speed. Rate CV adds 0.5 Hz/V from its first channel.
- **SPREAD / SPREAD CV:** Shared A/B cutoff separation. Spread CV uses its first channel.
- **FREEZE GATE:** Shared gate; 1 V or higher freezes both attractors.

### Audio

- **A / B IN:** Polyphonic audio inputs. If only one is connected, it is normalled to both lanes. A mono source is broadcast across the voice count supplied by the other input.
- **A / B OUT:** Polyphonic stereo outputs. The wider audio input determines the channel count, up to 16; CV cables alone do not create voices.

## CRT

The screen is one visualization of the complete field rather than two conventional response graphs. Couple tightens and twists the orbit, Spread separates its interleaved bands, Form reshapes and recolors it, and routing changes its direction or symmetry. Opposed Form pulls the two contours away from one another.

Click anywhere on the CRT to freeze or release the chaotic field. The display also pauses while FREEZE GATE is high.

## Calibration and Advanced Settings

The context menu contains:

- **Screen Theme:** Follow the shared Shapetaker theme or choose a local phosphor color.
- **Screen Particles:** **Bloom** is brighter and deliberately flickers at its hottest points; **Stable** clamps those points for a steadier, softer image. This changes only the CRT rendering, never the audio.
- **Filter Routing:** Parallel, either serial order, or Mid / Side.
- **Opposed Form:** Reverse B around the shared bandpass midpoint.
- **Chaos Destination:** Cutoff, Cutoff + resonance, or Full filter field.
- **Filter Character:** Still, Liquid, or Volatile.
- **Freeze Chaos Field:** The menu equivalent of clicking the CRT.
- **Filter A / B 1V/oct Tracking:** Change either cutoff CV input from normalized modulation to pitch tracking.

## Application Notes

**Opposing Vowels:**
Enable Opposed Form, set FORM near the center, and slowly modulate Form CV. A and B pass through bandpass together, then open into opposite lowpass/highpass responses on either side.

**The Coupled Bell:**
Use a short impulse or trigger as audio, set both resonances high, and raise COUPLE. SPREAD tunes the relationship between the two ringing peaks; a small Chaos Depth keeps each strike from resolving exactly like the last.

**Stereo to Mid/Side Motion:**
Choose Mid / Side, keep A relatively low and dark, and give B a higher cutoff with more resonance. Slow chaos on the side lane opens the image without making the center wander.

**Played Resonance:**
Enable 1V/oct tracking for one or both filters, turn the corresponding cutoff attenuverter fully clockwise, and patch pitch CV into the cutoff input. The cutoff knob becomes the base tuning around which the voltage transposes.

## Polyphony

Involution supports 16 voices, determined only by the audio inputs. Cutoff, resonance, Couple, Depth, and Form CV can vary by voice. A mono CV is broadcast; when a narrower polyphonic CV is used, its final channel is held for the remaining audio voices. Rate, Spread, and Freeze are global and read their first channel.

Voice 1 uses the exact cutoff positions. Voices 2–16 receive fixed random offsets within approximately ±1.5 semitones, saved only in the life of that module instance, to spread resonant peaks across a chord.

## Operating Considerations

- **The two saturation guards have different jobs:** Each liquid filter is linear to about ±8 V and then bends toward ±12 V. A second module-level guard passes values up to ±10 V and catches any remaining extreme coupled or decoded peaks.
- **Coupling and serial routing accumulate:** High resonance, high COUPLE, and a serial topology can make very large tonal changes. The returns are bounded, but ringing and saturation are intentional.
- **CV is smoothed:** Panel moves and external modulation pass through short smoothers. Audio-rate CV is possible, but its fastest edges are softened.
- **Freeze is a hold, not a reset:** The attractors resume from the exact values at which they stopped.
