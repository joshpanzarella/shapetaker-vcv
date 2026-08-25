#include "plugin.hpp"
#include "evocation_expander.hpp"
#include "ui/layout.hpp"
#include "ui/menu_helpers.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

using shapetaker::EVOCATION_EXPANDER_TABLE_SIZE;

struct Recollect : Module {
    enum ParamId {
        MORPH_PARAM,
        SMOOTH_PARAM,
        SIMPLIFY_PARAM,
        SELECT_A_PARAM,
        SELECT_B_PARAM,
        REVERSE_PARAM,
        PALINDROME_PARAM,
        NORMALIZE_PARAM,
        PARAMS_LEN
    };

    enum InputId {
        MORPH_CV_INPUT,
        INPUTS_LEN
    };

    enum OutputId {
        A_OUTPUT,
        B_OUTPUT,
        MORPH_OUTPUT,
        OUTPUTS_LEN
    };

    enum LightId {
        SELECT_A_LIGHT,
        SELECT_B_LIGHT,
        REVERSE_LIGHT,
        PALINDROME_LIGHT,
        NORMALIZE_LIGHT,
        LIGHTS_LEN
    };

    struct TransformState {
        bool reverse = false;
        bool palindrome = false;
        bool normalize = false;
        float smooth = 0.f;
        float simplify = 0.f;
    };

    struct GestureMemory {
        std::array<float, EVOCATION_EXPANDER_TABLE_SIZE> raw = {};
        std::array<float, EVOCATION_EXPANDER_TABLE_SIZE> transformed = {};
        TransformState transform;
        float duration = 2.f;
        float peak = 1.f;
        bool valid = false;
        bool dirty = true;
    };

    struct DisplaySnapshot {
        std::array<float, EVOCATION_EXPANDER_TABLE_SIZE> values = {};
        std::array<float, EVOCATION_EXPANDER_TABLE_SIZE> rawValues = {};
        bool valid = false;
    };

    GestureMemory memories[2];
    bool memoryLocked[2] = {false, false};
    // Output range for A, B and MORPH. Its own setting rather than inherited
    // from Evocation lane 1, because only MORPH carries lane 1's signal — A and
    // B are raw memory taps that no lane ever plays, so borrowing a lane's
    // range would be arbitrary for two of the three jacks. Kept in the same
    // order as Evocation's OutputVoltageRange so the two menus read alike.
    enum OutputRange {
        RANGE_UNIPOLAR_10V = 0,
        RANGE_UNIPOLAR_5V,
        RANGE_BIPOLAR_5V,
        RANGE_COUNT
    };
    int outputRange = RANGE_UNIPOLAR_10V;

    // What the screen shows and the transform knobs edit.
    int selectedMemory = 0;
    // Where the NEXT take will land. Separate from selectedMemory because
    // advancing the selection on capture was disorienting: the screen jumped to
    // the memory you had not recorded yet, so the gesture you had just drawn
    // vanished the instant you finished it and it read as having drawn the
    // wrong thing. The take you just played stays on screen; only the
    // destination moves on. The two differ solely between a capture and the
    // next press of A or B.
    int armedMemory = 0;
    // Move to the other memory as soon as a gesture lands, so a pair of takes
    // fills A then B with no button press between them.
    //
    // The flip is driven by the capture and NOT by any clock. The destination
    // is read at the moment a gesture COMPLETES (see handleSource), and this
    // module cannot see that a recording is in progress at all — there is no
    // such flag in EvocationToRecollectMessage. So anything that flips the
    // selection on its own schedule can flip it mid-gesture, sending the take
    // to the wrong slot and silently overwriting what was there. Advancing on
    // the capture instead means the flip is always caused by the player
    // finishing, which is a moment they know about.
    bool alternateAfterCapture = true;
    // Which memory last received a gesture. A trim on Evocation arrives as a
    // fresh revision, so without this the trimmed take would land wherever the
    // selection had already advanced to — overwriting the OTHER memory instead
    // of updating the take being trimmed.
    int lastCaptureMemory = -1;
    float effectiveMorph = 0.f;
    int oledTheme = 0;
    bool parentConnected = false;
    int playbackChannels = 1;
    std::array<float, shapetaker::EVOCATION_EXPANDER_MAX_CHANNELS> playbackPhases = {};
    std::array<std::uint8_t, shapetaker::EVOCATION_EXPANDER_MAX_CHANNELS> playbackActive = {};
    float outputSmoothed[3][shapetaker::EVOCATION_EXPANDER_MAX_CHANNELS] = {};

    shapetaker::EvocationToRecollectMessage sourceMessages[2];
    std::array<float, EVOCATION_EXPANDER_TABLE_SIZE> currentSource = {};
    float currentSourceDuration = 2.f;
    bool currentSourceValid = false;
    // Recollect is inert while the parent is in ADSR mode: it neither captures
    // nor feeds playback. The screen dims to say so. Distinct from
    // !currentSourceValid, which is also true in Gesture mode before anything
    // has been recorded — a perfectly live state.
    bool parentInAdsrMode = false;
    bool sourceBaselineEstablished = false;
    std::uint32_t lastSourceRevision = 0;
    int64_t connectedEvocationId = -1;

    std::array<float, EVOCATION_EXPANDER_TABLE_SIZE> workA = {};
    std::array<float, EVOCATION_EXPANDER_TABLE_SIZE> workB = {};
    std::array<std::uint8_t, EVOCATION_EXPANDER_TABLE_SIZE> simplifyKeep = {};
    std::array<int, EVOCATION_EXPANDER_TABLE_SIZE> simplifyStackStart = {};
    std::array<int, EVOCATION_EXPANDER_TABLE_SIZE> simplifyStackEnd = {};

    // Stable screen snapshots prevent the UI from reading a table while the
    // audio thread is midway through rebuilding it. Three slots leave one for
    // the reader, one published, and one available to the producer.
    DisplaySnapshot displaySnapshots[2][3];
    std::atomic<int> displayPublishedSlot[2];
    std::atomic<int> displayReaderSlot[2];
    std::atomic<std::uint32_t> transformPreviewRevision[2];
    std::atomic<std::uint32_t> lockNoticeRevision {0};
    std::atomic<int> lockNoticeMemory {0};

    dsp::SchmittTrigger selectATrigger;
    dsp::SchmittTrigger selectBTrigger;
    dsp::SchmittTrigger reverseTrigger;
    dsp::SchmittTrigger palindromeTrigger;
    dsp::SchmittTrigger normalizeTrigger;

    float smoothControlCache = 0.f;
    float simplifyControlCache = 0.f;
    bool controlsNeedSync = true;
    int fullResponseWritesRemaining = 2;
    std::uint32_t contentRevision = 1;

    Recollect() {
        config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
        configParam(MORPH_PARAM, 0.f, 1.f, 0.f, "A/B morph", "%", 0.f, 100.f);
        configParam(SMOOTH_PARAM, 0.f, 1.f, 0.f, "Selected memory smoothing", "%", 0.f, 100.f);
        configParam(SIMPLIFY_PARAM, 0.f, 1.f, 0.f, "Selected memory simplification", "%", 0.f, 100.f);
        configButton(SELECT_A_PARAM, "Select record memory A");
        configButton(SELECT_B_PARAM, "Select record memory B");
        configButton(REVERSE_PARAM, "Reverse selected memory");
        configButton(PALINDROME_PARAM, "Play selected memory out and back");
        configButton(NORMALIZE_PARAM, "Normalize selected memory");
        configInput(MORPH_CV_INPUT, "Morph CV");
        configOutput(A_OUTPUT, "Memory A gesture");
        configOutput(B_OUTPUT, "Memory B gesture");
        configOutput(MORPH_OUTPUT, "Morphed gesture");

        for (int memory = 0; memory < 2; ++memory) {
            displayPublishedSlot[memory].store(0, std::memory_order_relaxed);
            displayReaderSlot[memory].store(-1, std::memory_order_relaxed);
            transformPreviewRevision[memory].store(0, std::memory_order_relaxed);
        }

        leftExpander.producerMessage = &sourceMessages[0];
        leftExpander.consumerMessage = &sourceMessages[1];

        shapetaker::ui::LabelFormatter::normalizeModuleControls(this);
    }

    bool isEvocationConnected() const {
        return leftExpander.module && leftExpander.module->model == modelEvocation;
    }

    // Bring a memory onto the screen and under the transform knobs, without
    // touching where the next take goes.
    void showMemory(int memory) {
        memory = clamp(memory, 0, 1);
        if (selectedMemory == memory && !controlsNeedSync)
            return;
        selectedMemory = memory;
        controlsNeedSync = true;
    }

    // Pressing A or B means both "show me A" and "put the next take in A", so
    // this arms as well. Arming is done BEFORE showMemory's early-out, which
    // would otherwise skip it whenever the memory is already the one on screen
    // — exactly the case after a capture has armed the other slot.
    void selectMemory(int memory) {
        memory = clamp(memory, 0, 1);
        armedMemory = clamp(memory, 0, 1);
        showMemory(memory);
    }

    void syncControlsToSelectedMemory() {
        TransformState& transform = memories[selectedMemory].transform;
        params[SMOOTH_PARAM].setValue(transform.smooth);
        params[SIMPLIFY_PARAM].setValue(transform.simplify);
        smoothControlCache = transform.smooth;
        simplifyControlCache = transform.simplify;
        controlsNeedSync = false;
    }

    void markResponseChanged() {
        ++contentRevision;
        fullResponseWritesRemaining = 2;
    }

    void publishDisplaySnapshot(int memoryIndex) {
        memoryIndex = clamp(memoryIndex, 0, 1);
        int published = displayPublishedSlot[memoryIndex].load(std::memory_order_acquire);
        int reader = displayReaderSlot[memoryIndex].load(std::memory_order_acquire);
        int destination = 0;
        while (destination == published || destination == reader)
            ++destination;
        if (destination >= 3)
            return;

        DisplaySnapshot& snapshot = displaySnapshots[memoryIndex][destination];
        snapshot.values = memories[memoryIndex].transformed;
        snapshot.rawValues = memories[memoryIndex].raw;
        snapshot.valid = memories[memoryIndex].valid;
        displayPublishedSlot[memoryIndex].store(destination, std::memory_order_release);
    }

    bool copyDisplaySnapshot(int memoryIndex, DisplaySnapshot& destination) {
        memoryIndex = clamp(memoryIndex, 0, 1);
        for (int attempt = 0; attempt < 3; ++attempt) {
            int published = displayPublishedSlot[memoryIndex].load(std::memory_order_acquire);
            displayReaderSlot[memoryIndex].store(published, std::memory_order_release);
            if (displayPublishedSlot[memoryIndex].load(std::memory_order_acquire) != published)
                continue;
            destination = displaySnapshots[memoryIndex][published];
            displayReaderSlot[memoryIndex].store(-1, std::memory_order_release);
            return true;
        }
        displayReaderSlot[memoryIndex].store(-1, std::memory_order_release);
        return false;
    }

    void showLockedNotice(int memory) {
        lockNoticeMemory.store(clamp(memory, 0, 1), std::memory_order_release);
        lockNoticeRevision.fetch_add(1, std::memory_order_acq_rel);
    }

    bool canReplaceMemory(int memory) {
        memory = clamp(memory, 0, 1);
        if (!memoryLocked[memory])
            return true;
        showLockedNotice(memory);
        return false;
    }

    // Returns whether the gesture was actually stored. A locked slot refuses
    // it, and the caller must not advance the selection in that case — doing so
    // would skip past the take entirely, losing it with nothing to show for it.
    bool captureCurrentSource(int destination) {
        destination = clamp(destination, 0, 1);
        if (!currentSourceValid || !canReplaceMemory(destination))
            return false;
        GestureMemory& memory = memories[destination];
        memory.raw = currentSource;
        memory.duration = std::max(currentSourceDuration, 1e-3f);
        memory.valid = true;
        memory.dirty = true;
        rebuildMemory(destination);
        markResponseChanged();
        return true;
    }

    void clearMemory(int memory) {
        memory = clamp(memory, 0, 1);
        if (!canReplaceMemory(memory))
            return;
        memories[memory] = GestureMemory();
        rebuildMemory(memory);
        if (selectedMemory == memory)
            controlsNeedSync = true;
        markResponseChanged();
    }

    void copyMemory(int source, int destination) {
        source = clamp(source, 0, 1);
        destination = clamp(destination, 0, 1);
        if (!memories[source].valid || !canReplaceMemory(destination))
            return;
        memories[destination] = memories[source];
        memories[destination].dirty = true;
        rebuildMemory(destination);
        if (selectedMemory == destination)
            controlsNeedSync = true;
        markResponseChanged();
    }

    void swapMemories() {
        if (!canReplaceMemory(0) || !canReplaceMemory(1))
            return;
        std::swap(memories[0], memories[1]);
        memories[0].dirty = true;
        memories[1].dirty = true;
        rebuildMemory(0);
        rebuildMemory(1);
        controlsNeedSync = true;
        markResponseChanged();
    }

    void resetTransforms(int memory) {
        memory = clamp(memory, 0, 1);
        memories[memory].transform = TransformState();
        memories[memory].dirty = true;
        // Only the knobs for the memory on screen need re-reading.
        if (memory == selectedMemory)
            controlsNeedSync = true;
        rebuildMemory(memory);
        transformPreviewRevision[memory].fetch_add(1, std::memory_order_acq_rel);
        markResponseChanged();
    }

    void simplifyTable(std::array<float, EVOCATION_EXPANDER_TABLE_SIZE>& values,
                       float amount) {
        amount = clamp(amount, 0.f, 1.f);
        if (amount <= 1e-4f)
            return;

        simplifyKeep.fill(0);
        simplifyKeep[0] = 1;
        simplifyKeep[EVOCATION_EXPANDER_TABLE_SIZE - 1] = 1;

        const float tolerance = amount * amount * 0.14f;
        int stackSize = 1;
        simplifyStackStart[0] = 0;
        simplifyStackEnd[0] = EVOCATION_EXPANDER_TABLE_SIZE - 1;

        while (stackSize > 0) {
            --stackSize;
            int start = simplifyStackStart[stackSize];
            int end = simplifyStackEnd[stackSize];
            if (end <= start + 1)
                continue;

            float y0 = values[start];
            float y1 = values[end];
            float inverseSpan = 1.f / static_cast<float>(end - start);
            float largestError = 0.f;
            int split = -1;
            for (int i = start + 1; i < end; ++i) {
                float t = static_cast<float>(i - start) * inverseSpan;
                float line = y0 + (y1 - y0) * t;
                float error = std::fabs(values[i] - line);
                if (error > largestError) {
                    largestError = error;
                    split = i;
                }
            }

            if (split > start && split < end && largestError > tolerance) {
                simplifyKeep[split] = 1;
                if (stackSize + 2 <= EVOCATION_EXPANDER_TABLE_SIZE) {
                    simplifyStackStart[stackSize] = start;
                    simplifyStackEnd[stackSize] = split;
                    ++stackSize;
                    simplifyStackStart[stackSize] = split;
                    simplifyStackEnd[stackSize] = end;
                    ++stackSize;
                }
            }
        }

        workA = values;
        int segmentStart = 0;
        for (int segmentEnd = 1; segmentEnd < EVOCATION_EXPANDER_TABLE_SIZE; ++segmentEnd) {
            if (!simplifyKeep[segmentEnd])
                continue;
            float y0 = workA[segmentStart];
            float y1 = workA[segmentEnd];
            float inverseSpan = 1.f / static_cast<float>(segmentEnd - segmentStart);
            for (int i = segmentStart; i <= segmentEnd; ++i) {
                float t = static_cast<float>(i - segmentStart) * inverseSpan;
                values[i] = y0 + (y1 - y0) * t;
            }
            segmentStart = segmentEnd;
        }
    }

    void smoothTable(std::array<float, EVOCATION_EXPANDER_TABLE_SIZE>& values,
                     float amount) {
        amount = clamp(amount, 0.f, 1.f);
        if (amount <= 1e-4f)
            return;

        float smoothingSpan = 1.f + amount * amount * 120.f;
        float alpha = 1.f / smoothingSpan;
        float state = values[0];
        for (int i = 0; i < EVOCATION_EXPANDER_TABLE_SIZE; ++i) {
            state += (values[i] - state) * alpha;
            workA[i] = state;
        }

        state = values[EVOCATION_EXPANDER_TABLE_SIZE - 1];
        for (int i = EVOCATION_EXPANDER_TABLE_SIZE - 1; i >= 0; --i) {
            state += (values[i] - state) * alpha;
            workB[i] = state;
        }

        for (int i = 0; i < EVOCATION_EXPANDER_TABLE_SIZE; ++i)
            values[i] = 0.5f * (workA[i] + workB[i]);
    }

    // Read the raw table at a fractional position. PALINDROME lands on exact
    // even indices (the triangle advances the source two steps per output
    // step), so today this never actually interpolates — but the mapping is
    // written as a position rather than an index so that stays true by
    // construction rather than by luck.
    static float sampleRawLinear(const std::array<float, EVOCATION_EXPANDER_TABLE_SIZE>& raw,
                                 float position) {
        const int last = EVOCATION_EXPANDER_TABLE_SIZE - 1;
        position = clamp(position, 0.f, (float) last);
        const int i0 = (int) position;
        const int i1 = std::min(i0 + 1, last);
        const float frac = position - (float) i0;
        return clamp(raw[i0] + (raw[i1] - raw[i0]) * frac, 0.f, 1.f);
    }

    void rebuildMemory(int memoryIndex) {
        memoryIndex = clamp(memoryIndex, 0, 1);
        GestureMemory& memory = memories[memoryIndex];
        if (!memory.dirty)
            return;
        memory.dirty = false;

        if (!memory.valid) {
            memory.transformed.fill(0.f);
            memory.peak = 0.f;
            publishDisplaySnapshot(memoryIndex);
            return;
        }

        const TransformState& transform = memory.transform;
        const int last = EVOCATION_EXPANDER_TABLE_SIZE - 1;
        for (int i = 0; i < EVOCATION_EXPANDER_TABLE_SIZE; ++i) {
            // Where in the recorded gesture this output step reads from.
            //
            // PALINDROME folds the gesture into the first half of the duration
            // and plays it back out through the second — a triangle across the
            // source instead of a ramp. It therefore ends exactly where it
            // started, which is what lets a looped gesture join at the seam
            // without a step. It replaced MIRROR, which was 1 - value: the
            // identical operation to Evocation's per-output INVERT, so the two
            // simply cancelled and the button bought nothing.
            float source;
            if (transform.palindrome) {
                const float t = (float) i / (float) last;
                source = (1.f - std::fabs(2.f * t - 1.f)) * (float) last;
            } else {
                source = (float) i;
            }

            // REVERSE is applied to the SOURCE position rather than to the
            // finished output. Alone that is the ordinary time flip. Together
            // with PALINDROME it is what keeps the two buttons independent: a
            // palindrome is symmetric in time, so reversing its output would do
            // nothing whatsoever. Reversing what it READS starts the sweep at
            // the end of the gesture and returns there — a different shape.
            if (transform.reverse)
                source = (float) last - source;

            memory.transformed[i] = sampleRawLinear(memory.raw, source);
        }

        smoothTable(memory.transformed, transform.smooth);
        simplifyTable(memory.transformed, transform.simplify);

        float peak = 0.f;
        for (float value : memory.transformed)
            peak = std::max(peak, value);
        if (transform.normalize && peak > 1e-5f) {
            float inversePeak = 1.f / peak;
            for (float& value : memory.transformed)
                value = clamp(value * inversePeak, 0.f, 1.f);
            peak = 1.f;
        }
        memory.peak = peak;
        publishDisplaySnapshot(memoryIndex);
    }

    void receiveFromEvocation() {
        parentConnected = isEvocationConnected();
        if (!parentConnected) {
            connectedEvocationId = -1;
            sourceBaselineEstablished = false;
            currentSourceValid = false;
            parentInAdsrMode = false;
            playbackChannels = 1;
            playbackActive.fill(0);
            return;
        }

        Module* evocation = leftExpander.module;
        if (connectedEvocationId != evocation->id) {
            connectedEvocationId = evocation->id;
            sourceBaselineEstablished = false;
            currentSourceValid = false;
            fullResponseWritesRemaining = 2;
        }

        const auto* message = static_cast<const shapetaker::EvocationToRecollectMessage*>(
            leftExpander.consumerMessage);
        if (!message || message->magic != shapetaker::EVOCATION_TO_RECOLLECT_MAGIC
            || message->gestureRevision == 0) {
            playbackChannels = 1;
            playbackActive.fill(0);
            return;
        }

        oledTheme = clamp(static_cast<int>(message->oledTheme), 0, 3);
        parentInAdsrMode = message->parentInAdsrMode != 0;
        playbackChannels = clamp(static_cast<int>(message->playbackChannels),
            1, shapetaker::EVOCATION_EXPANDER_MAX_CHANNELS);
        for (int channel = 0; channel < shapetaker::EVOCATION_EXPANDER_MAX_CHANNELS; ++channel) {
            playbackPhases[channel] = clamp(message->playbackPhase[channel], 0.f, 1.f);
            playbackActive[channel] = message->playbackActive[channel] ? 1u : 0u;
        }
        bool firstSourceFromThisParent = !sourceBaselineEstablished;
        bool revisionChanged = sourceBaselineEstablished
            && message->gestureRevision != lastSourceRevision;
        bool availabilityChanged = currentSourceValid != (message->hasGesture != 0);
        bool sourceSnapshotChanged = firstSourceFromThisParent
            || revisionChanged || availabilityChanged;
        if (!sourceSnapshotChanged)
            return;

        sourceBaselineEstablished = true;
        lastSourceRevision = message->gestureRevision;
        currentSourceValid = message->hasGesture != 0;
        currentSourceDuration = std::max(message->duration, 1e-3f);
        if (currentSourceValid)
            std::copy(message->table, message->table + EVOCATION_EXPANDER_TABLE_SIZE,
                currentSource.begin());

        if (!currentSourceValid)
            return;

        bool bothMemoriesEmpty = !memories[0].valid && !memories[1].valid;
        if (!revisionChanged && !(firstSourceFromThisParent && bothMemoriesEmpty))
            return;

        // A first sync on attach counts as a fresh take: it fills a slot, so
        // the next thing played should go to the other one.
        const bool freshTake = message->gestureIsNewTake != 0
            || (firstSourceFromThisParent && bothMemoriesEmpty);

        // An edit goes back to the memory it came from, wherever the selection
        // has since moved to, and never advances.
        const int destination = (!freshTake && lastCaptureMemory >= 0)
            ? lastCaptureMemory : armedMemory;

        if (captureCurrentSource(destination)) {
            lastCaptureMemory = destination;
            if (freshTake) {
                // Show what was just played, then arm the other slot for the
                // next one. The selection follows the take rather than running
                // ahead of it.
                showMemory(destination);
                armedMemory = alternateAfterCapture
                    ? (destination == 0 ? 1 : 0) : destination;
            }
        }
    }

    void processControls() {
        if (selectATrigger.process(params[SELECT_A_PARAM].getValue()))
            selectMemory(0);
        if (selectBTrigger.process(params[SELECT_B_PARAM].getValue()))
            selectMemory(1);

        if (controlsNeedSync)
            syncControlsToSelectedMemory();

        GestureMemory& selected = memories[selectedMemory];
        bool transformChanged = false;
        if (reverseTrigger.process(params[REVERSE_PARAM].getValue())) {
            selected.transform.reverse = !selected.transform.reverse;
            transformChanged = true;
        }
        if (palindromeTrigger.process(params[PALINDROME_PARAM].getValue())) {
            selected.transform.palindrome = !selected.transform.palindrome;
            transformChanged = true;
        }
        if (normalizeTrigger.process(params[NORMALIZE_PARAM].getValue())) {
            selected.transform.normalize = !selected.transform.normalize;
            transformChanged = true;
        }

        float smooth = params[SMOOTH_PARAM].getValue();
        if (std::fabs(smooth - smoothControlCache) > 1e-5f) {
            smoothControlCache = smooth;
            selected.transform.smooth = smooth;
            transformChanged = true;
        }
        float simplify = params[SIMPLIFY_PARAM].getValue();
        if (std::fabs(simplify - simplifyControlCache) > 1e-5f) {
            simplifyControlCache = simplify;
            selected.transform.simplify = simplify;
            transformChanged = true;
        }

        if (transformChanged) {
            selected.dirty = true;
            rebuildMemory(selectedMemory);
            transformPreviewRevision[selectedMemory].fetch_add(1, std::memory_order_acq_rel);
            markResponseChanged();
        }

        float morph = params[MORPH_PARAM].getValue();
        if (inputs[MORPH_CV_INPUT].isConnected())
            morph += inputs[MORPH_CV_INPUT].getVoltage() / 10.f;
        effectiveMorph = clamp(morph, 0.f, 1.f);

        // Full for the memory on screen, a clear half for the one armed to
        // receive the next take, dark for neither.
        //
        // These are NOT the brightnesses you see. ShapetakerWhiteMomentaryLight
        // multiplies by lightGain (1.55) and then raises the result to 0.68,
        // a curve that lifts low values hard. The old 0.45 "half" drew at 0.78
        // alpha and the old 0.08 "ember" drew at 0.24, so the armed lamp looked
        // lit and the idle one never looked off. 0.17 lands on 0.40 alpha and
        // reads as genuinely half. Re-derive these if that widget's curve or
        // gain ever changes.
        for (int m = 0; m < 2; ++m) {
            const float lamp = (selectedMemory == m) ? 1.f
                             : (armedMemory == m) ? 0.17f : 0.f;
            lights[SELECT_A_LIGHT + m].setBrightness(lamp);
        }
        lights[REVERSE_LIGHT].setBrightness(selected.transform.reverse ? 1.f : 0.f);
        lights[PALINDROME_LIGHT].setBrightness(selected.transform.palindrome ? 1.f : 0.f);
        lights[NORMALIZE_LIGHT].setBrightness(selected.transform.normalize ? 1.f : 0.f);
    }

    void sendToEvocation() {
        if (!parentConnected || !leftExpander.module
            || !leftExpander.module->rightExpander.producerMessage) {
            return;
        }

        auto* response = static_cast<shapetaker::RecollectToEvocationMessage*>(
            leftExpander.module->rightExpander.producerMessage);
        bool writeFullTables = fullResponseWritesRemaining > 0;
        if (writeFullTables) {
            *response = shapetaker::RecollectToEvocationMessage();
            std::copy(memories[0].transformed.begin(), memories[0].transformed.end(),
                response->tableA);
            std::copy(memories[1].transformed.begin(), memories[1].transformed.end(),
                response->tableB);
            --fullResponseWritesRemaining;
        }

        response->magic = shapetaker::RECOLLECT_TO_EVOCATION_MAGIC;
        response->contentRevision = contentRevision;
        response->active = (memories[0].valid || memories[1].valid) ? 1u : 0u;
        response->validA = memories[0].valid ? 1u : 0u;
        response->validB = memories[1].valid ? 1u : 0u;
        response->selectedMemory = static_cast<std::uint32_t>(clamp(selectedMemory, 0, 1));
        response->armedMemory = static_cast<std::uint32_t>(clamp(armedMemory, 0, 1));
        response->morph = effectiveMorph;
        response->durationA = memories[0].duration;
        response->durationB = memories[1].duration;
        response->peakA = memories[0].peak;
        response->peakB = memories[1].peak;
        leftExpander.module->rightExpander.requestMessageFlip();
    }

    static float sampleMemory(const GestureMemory& memory, float phase) {
        if (!memory.valid)
            return 0.f;
        phase = clamp(phase, 0.f, 1.f);
        float position = phase * static_cast<float>(EVOCATION_EXPANDER_TABLE_SIZE - 1);
        int index = clamp(static_cast<int>(position), 0, EVOCATION_EXPANDER_TABLE_SIZE - 1);
        if (index >= EVOCATION_EXPANDER_TABLE_SIZE - 1)
            return memory.transformed.back();
        float fraction = position - static_cast<float>(index);
        return memory.transformed[index]
            + (memory.transformed[index + 1] - memory.transformed[index]) * fraction;
    }

    float sampleMorphedMemory(float phase) const {
        if (!memories[0].valid)
            return sampleMemory(memories[1], phase);
        if (!memories[1].valid)
            return sampleMemory(memories[0], phase);
        float a = sampleMemory(memories[0], phase);
        float b = sampleMemory(memories[1], phase);
        return a + (b - a) * effectiveMorph;
    }

    // A stored value is 0..1. Idle is value 0, which in bipolar means -5 V, not
    // 0 V — same as Evocation, which runs its idle envelope through the same
    // conversion. Resting at 0 V in bipolar would read as the envelope sitting
    // half open.
    float valueToVoltage(float value) const {
        switch (outputRange) {
            case RANGE_UNIPOLAR_5V: return value * 5.f;
            case RANGE_BIPOLAR_5V:  return value * 10.f - 5.f;
            default:                return value * 10.f;
        }
    }

    float outputMinVoltage() const { return outputRange == RANGE_BIPOLAR_5V ? -5.f : 0.f; }
    float outputMaxVoltage() const { return outputRange == RANGE_UNIPOLAR_5V ? 5.f : (outputRange == RANGE_BIPOLAR_5V ? 5.f : 10.f); }

    static const char* outputRangeLabel(int range) {
        switch (range) {
            case RANGE_UNIPOLAR_5V: return "0-5 V";
            case RANGE_BIPOLAR_5V:  return "-5 to +5 V";
            default:                return "0-10 V";
        }
    }

    void processOutputs(float sampleTime) {
        constexpr float smoothingTau = 0.00035f;
        float alpha = clamp(sampleTime / (smoothingTau + sampleTime), 0.f, 1.f);
        // Bounds every outputSmoothed[] index below. playbackChannels is
        // already clamped where the expander message lands, but this is the
        // loop that actually walks the array, so it carries its own bound.
        int channels = clamp(parentConnected ? playbackChannels : 1,
            1, shapetaker::EVOCATION_EXPANDER_MAX_CHANNELS);
        for (int memoryIndex = 0; memoryIndex < 2; ++memoryIndex) {
            Output& output = outputs[A_OUTPUT + memoryIndex];
            output.setChannels(channels);
            for (int channel = 0; channel < channels; ++channel) {
                bool live = parentConnected && memories[memoryIndex].valid
                    && playbackActive[channel] != 0;
                const float rest = valueToVoltage(0.f);
                float target = live
                    ? valueToVoltage(sampleMemory(memories[memoryIndex], playbackPhases[channel]))
                    : rest;
                float& smoothed = outputSmoothed[memoryIndex][channel];
                smoothed += (target - smoothed) * alpha;
                if (!live && std::fabs(smoothed - rest) < 1e-4f)
                    smoothed = rest;
                output.setVoltage(clamp(smoothed, outputMinVoltage(), outputMaxVoltage()), channel);
            }
            for (int channel = channels; channel < shapetaker::EVOCATION_EXPANDER_MAX_CHANNELS; ++channel)
                outputSmoothed[memoryIndex][channel] = valueToVoltage(0.f);
        }


        Output& morphOutput = outputs[MORPH_OUTPUT];
        morphOutput.setChannels(channels);
        bool hasMorphSource = memories[0].valid || memories[1].valid;
        for (int channel = 0; channel < channels; ++channel) {
            bool live = parentConnected && hasMorphSource && playbackActive[channel] != 0;
            const float rest = valueToVoltage(0.f);
            float target = live
                ? valueToVoltage(sampleMorphedMemory(playbackPhases[channel])) : rest;
            float& smoothed = outputSmoothed[2][channel];
            smoothed += (target - smoothed) * alpha;
            if (!live && std::fabs(smoothed - rest) < 1e-4f)
                smoothed = rest;
            morphOutput.setVoltage(clamp(smoothed, outputMinVoltage(), outputMaxVoltage()), channel);
        }
        for (int channel = channels; channel < shapetaker::EVOCATION_EXPANDER_MAX_CHANNELS; ++channel)
            outputSmoothed[2][channel] = valueToVoltage(0.f);
    }

    void process(const ProcessArgs& args) override {
        receiveFromEvocation();
        processControls();
        rebuildMemory(0);
        rebuildMemory(1);
        sendToEvocation();
        processOutputs(args.sampleTime);
    }

    void onReset() override {
        Module::onReset();
        memories[0] = GestureMemory();
        memories[1] = GestureMemory();
        rebuildMemory(0);
        rebuildMemory(1);
        playbackChannels = 1;
        playbackActive.fill(0);
        for (auto& memoryOutputs : outputSmoothed)
            for (float& voltage : memoryOutputs)
                voltage = 0.f;
        memoryLocked[0] = false;
        memoryLocked[1] = false;
        selectedMemory = 0;
        armedMemory = 0;
        currentSourceValid = false;
        parentInAdsrMode = false;
        sourceBaselineEstablished = false;
        lastSourceRevision = 0;
        controlsNeedSync = true;
        markResponseChanged();
    }

    static json_t* tableToJson(const GestureMemory& memory) {
        json_t* array = json_array();
        if (!memory.valid)
            return array;
        for (float value : memory.raw)
            json_array_append_new(array, json_real(value));
        return array;
    }

    static void tableFromJson(json_t* array, GestureMemory& memory) {
        if (!array || !json_is_array(array)
            || json_array_size(array) != EVOCATION_EXPANDER_TABLE_SIZE) {
            memory.valid = false;
            return;
        }
        for (int i = 0; i < EVOCATION_EXPANDER_TABLE_SIZE; ++i) {
            json_t* value = json_array_get(array, static_cast<size_t>(i));
            memory.raw[i] = value ? clamp(static_cast<float>(json_number_value(value)), 0.f, 1.f) : 0.f;
        }
        memory.valid = true;
        memory.dirty = true;
    }

    json_t* dataToJson() override {
        json_t* root = json_object();
        json_object_set_new(root, "selectedMemory", json_integer(selectedMemory));
        json_object_set_new(root, "armedMemory", json_integer(armedMemory));
        json_object_set_new(root, "outputRange", json_integer(outputRange));
        json_object_set_new(root, "alternateAfterCapture", json_boolean(alternateAfterCapture));
        json_object_set_new(root, "lastCaptureMemory", json_integer(lastCaptureMemory));
        for (int i = 0; i < 2; ++i) {
            const GestureMemory& memory = memories[i];
            std::string suffix = i == 0 ? "A" : "B";
            json_object_set_new(root, ("locked" + suffix).c_str(), json_boolean(memoryLocked[i]));
            json_object_set_new(root, ("memory" + suffix).c_str(), tableToJson(memory));
            json_object_set_new(root, ("duration" + suffix).c_str(), json_real(memory.duration));
            json_object_set_new(root, ("reverse" + suffix).c_str(), json_boolean(memory.transform.reverse));
            json_object_set_new(root, ("palindrome" + suffix).c_str(), json_boolean(memory.transform.palindrome));
            json_object_set_new(root, ("normalize" + suffix).c_str(), json_boolean(memory.transform.normalize));
            json_object_set_new(root, ("smooth" + suffix).c_str(), json_real(memory.transform.smooth));
            json_object_set_new(root, ("simplify" + suffix).c_str(), json_real(memory.transform.simplify));
        }
        return root;
    }

    void dataFromJson(json_t* root) override {
        if (json_t* value = json_object_get(root, "alternateAfterCapture"))
            alternateAfterCapture = json_boolean_value(value);
        if (json_t* value = json_object_get(root, "lastCaptureMemory"))
            lastCaptureMemory = clamp(static_cast<int>(json_integer_value(value)), -1, 1);
        if (json_t* selected = json_object_get(root, "selectedMemory"))
            selectedMemory = clamp(static_cast<int>(json_integer_value(selected)), 0, 1);
        // Older patches have no armed slot; fall back to the selection, which
        // is what the two meant together before they were split.
        armedMemory = selectedMemory;
        if (json_t* rangeJ = json_object_get(root, "outputRange"))
            outputRange = clamp(static_cast<int>(json_integer_value(rangeJ)), 0, (int) RANGE_COUNT - 1);
        if (json_t* armed = json_object_get(root, "armedMemory"))
            armedMemory = clamp(static_cast<int>(json_integer_value(armed)), 0, 1);
        for (int i = 0; i < 2; ++i) {
            GestureMemory& memory = memories[i];
            std::string suffix = i == 0 ? "A" : "B";
            if (json_t* value = json_object_get(root, ("locked" + suffix).c_str()))
                memoryLocked[i] = json_is_true(value);
            tableFromJson(json_object_get(root, ("memory" + suffix).c_str()), memory);
            if (json_t* value = json_object_get(root, ("duration" + suffix).c_str()))
                memory.duration = std::max(static_cast<float>(json_number_value(value)), 1e-3f);
            if (json_t* value = json_object_get(root, ("reverse" + suffix).c_str()))
                memory.transform.reverse = json_is_true(value);
            // Intentionally does not read the old "mirror" key. Palindrome is a
            // different operation, so restoring a mirror flag into it would
            // silently reshape gestures saved before the change.
            if (json_t* value = json_object_get(root, ("palindrome" + suffix).c_str()))
                memory.transform.palindrome = json_is_true(value);
            if (json_t* value = json_object_get(root, ("normalize" + suffix).c_str()))
                memory.transform.normalize = json_is_true(value);
            if (json_t* value = json_object_get(root, ("smooth" + suffix).c_str()))
                memory.transform.smooth = clamp(static_cast<float>(json_number_value(value)), 0.f, 1.f);
            if (json_t* value = json_object_get(root, ("simplify" + suffix).c_str()))
                memory.transform.simplify = clamp(static_cast<float>(json_number_value(value)), 0.f, 1.f);
            memory.dirty = true;
            rebuildMemory(i);
        }
        controlsNeedSync = true;
        markResponseChanged();
    }
};

// Keep Recollect's screen bezel and glass identical to Evocation's while
// allowing the shared SVG asset to follow this module's panel-authored size.
struct RecollectScaledSvgWidget : widget::SvgWidget {
    void draw(const DrawArgs& args) override {
        // Guards the divide, nothing else — the artwork is loaded at
        // construction and does not depend on a module being present, so the
        // module browser and the library preview both render this normally.
        const Vec svgSize = svg ? svg->getSize() : Vec(0.f, 0.f);
        if (svgSize.x > 0.f && svgSize.y > 0.f) {
            nvgSave(args.vg);
            nvgScale(args.vg, box.size.x / svgSize.x, box.size.y / svgSize.y);
            widget::SvgWidget::draw(args);
            nvgRestore(args.vg);
        }
    }
};

struct RecollectDisplay : FramebufferWidget {
    Recollect* module = nullptr;
    RecollectScaledSvgWidget* background = nullptr;
    std::shared_ptr<Font> font;
    Recollect::DisplaySnapshot targetCurves[2];
    Recollect::DisplaySnapshot displayedCurves[2];
    bool curveInitialized[2] = {false, false};
    std::uint32_t seenTransformRevision[2] = {0, 0};
    std::uint32_t seenLockNoticeRevision = 0;
    float transformPreviewRemaining = 0.f;
    float lockNoticeRemaining = 0.f;
    int lockedNoticeMemory = 0;

    explicit RecollectDisplay(Recollect* module) : module(module) {
        oversample = 2.f;
        background = new RecollectScaledSvgWidget();
        background->setSvg(Svg::load(asset::plugin(pluginInstance, "res/ui/feedback_oled.svg")));
        addChild(background);
    }

    void ensureFont() {
        if (!font)
            font = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
    }

    void step() override {
        if (background) {
            background->box.pos = Vec();
            background->box.size = box.size;
        }

        float dt = 1.f / 60.f;
        if (APP && APP->window) {
            double lastFrame = APP->window->getLastFrameDuration();
            if (std::isfinite(lastFrame) && lastFrame > 1e-4)
                dt = clamp(static_cast<float>(lastFrame), 1.f / 360.f, 0.1f);
        }

        if (module) {
            int selected = clamp(module->selectedMemory, 0, 1);
            std::uint32_t transformRevision =
                module->transformPreviewRevision[selected].load(std::memory_order_acquire);
            if (transformRevision != seenTransformRevision[selected]) {
                seenTransformRevision[selected] = transformRevision;
                transformPreviewRemaining = 1.15f;
            }

            std::uint32_t lockRevision =
                module->lockNoticeRevision.load(std::memory_order_acquire);
            if (lockRevision != seenLockNoticeRevision) {
                seenLockNoticeRevision = lockRevision;
                lockedNoticeMemory = module->lockNoticeMemory.load(std::memory_order_acquire);
                lockNoticeRemaining = 1.1f;
            }

            // A short UI-only glide keeps topology changes from Simplify from
            // popping between frames. It does not lag the CV sent to Evocation.
            float blend = 1.f - std::exp(-dt / 0.055f);
            for (int memory = 0; memory < 2; ++memory) {
                module->copyDisplaySnapshot(memory, targetCurves[memory]);
                if (!targetCurves[memory].valid) {
                    displayedCurves[memory].valid = false;
                    curveInitialized[memory] = false;
                    continue;
                }
                if (!curveInitialized[memory]) {
                    displayedCurves[memory] = targetCurves[memory];
                    curveInitialized[memory] = true;
                    continue;
                }
                displayedCurves[memory].valid = true;
                displayedCurves[memory].rawValues = targetCurves[memory].rawValues;
                for (int i = 0; i < EVOCATION_EXPANDER_TABLE_SIZE; ++i) {
                    displayedCurves[memory].values[i] +=
                        (targetCurves[memory].values[i] - displayedCurves[memory].values[i]) * blend;
                }
            }
        }

        transformPreviewRemaining = std::max(0.f, transformPreviewRemaining - dt);
        lockNoticeRemaining = std::max(0.f, lockNoticeRemaining - dt);

        dirty = true;
        FramebufferWidget::step();
    }

    static float sampleSnapshot(const Recollect::DisplaySnapshot& snapshot,
                                float phase,
                                bool raw = false) {
        if (!snapshot.valid)
            return 0.f;
        phase = clamp(phase, 0.f, 1.f);
        float position = phase * static_cast<float>(EVOCATION_EXPANDER_TABLE_SIZE - 1);
        int index = clamp(static_cast<int>(position), 0, EVOCATION_EXPANDER_TABLE_SIZE - 1);
        const auto& values = raw ? snapshot.rawValues : snapshot.values;
        if (index >= EVOCATION_EXPANDER_TABLE_SIZE - 1)
            return values.back();
        float fraction = position - static_cast<float>(index);
        return values[index] + (values[index + 1] - values[index]) * fraction;
    }

    // Half the widest trace on the graph (the morphed curve, at 1.2px), plus a
    // hair. Strokes are centred on the path, so without this a peak of 1.0 drew
    // half its width ABOVE the plot and a tail at 0.0 drew half its width BELOW
    // the zero line — the curve sat on top of the axis instead of resting on it.
    static constexpr float TRACE_HALF_WIDTH = 0.8f;

    // Value (0..1) to a y inside the graph. Every trace, the morphed curve and
    // the playhead dot all go through here so they cannot disagree about where
    // full scale is.
    static float plotY(const Rect& graph, float value) {
        const float top = graph.pos.y + TRACE_HALF_WIDTH;
        const float bottom = graph.pos.y + graph.size.y - TRACE_HALF_WIDTH;
        return bottom - (bottom - top) * rack::math::clamp(value, 0.f, 1.f);
    }

    void drawWaveform(const DrawArgs& args,
                      const Recollect::DisplaySnapshot& snapshot,
                      Rect graph,
                      NVGcolor color,
                      float width,
                      bool raw = false) {
        if (!snapshot.valid)
            return;
        nvgBeginPath(args.vg);
        constexpr int displayPoints = 180;
        for (int i = 0; i < displayPoints; ++i) {
            float phase = static_cast<float>(i) / static_cast<float>(displayPoints - 1);
            float x = graph.pos.x + graph.size.x * phase;
            float y = plotY(graph, sampleSnapshot(snapshot, phase, raw));
            if (i == 0)
                nvgMoveTo(args.vg, x, y);
            else
                nvgLineTo(args.vg, x, y);
        }
        nvgStrokeColor(args.vg, color);
        nvgStrokeWidth(args.vg, width);
        nvgLineCap(args.vg, NVG_ROUND);
        nvgLineJoin(args.vg, NVG_ROUND);
        nvgStroke(args.vg);
    }

    // Which ink a readout is printed in depends on which memory it is talking
    // about. A keeps the display's own phosphor; B takes the amber its trace is
    // already drawn in, so the text and the curve it describes agree instead of
    // the colour living only in the graph.
    //
    // Split into primary/accent the same way the theme table is: primary is the
    // body weight, accent the headline weight. B's amber is defined once here
    // and the B trace reads it back, so the two cannot drift.
    struct MemoryInk {
        NVGcolor primary;
        NVGcolor accent;
    };

    MemoryInk memoryInk(int memory, NVGcolor themePrimary, NVGcolor themeAccent) const {
        if (memory != 1)
            return MemoryInk{themePrimary, themeAccent};
        return MemoryInk{nvgRGBA(232, 154, 94, 200), nvgRGBA(255, 202, 158, 255)};
    }

    static NVGcolor mixInk(NVGcolor from, NVGcolor to, float t) {
        t = clamp(t, 0.f, 1.f);
        return nvgRGBAf(from.r + (to.r - from.r) * t,
                        from.g + (to.g - from.g) * t,
                        from.b + (to.b - from.b) * t,
                        from.a + (to.a - from.a) * t);
    }

    // Wraps drawScreen() so the ADSR scrim lands on every path through it —
    // it has three early returns (unattached, lock notice, empty), and patching
    // the overlay into each one is how one of them ends up missing it.
    void draw(const DrawArgs& args) override {
        drawScreen(args);
        if (!module || !module->parentInAdsrMode)
            return;

        // Recollect does nothing in ADSR mode. Dimming the screen is the whole
        // signal: the contents stay legible, so it reads as "standing by"
        // rather than as a fault.
        constexpr float inset = 3.f;
        nvgSave(args.vg);
        nvgBeginPath(args.vg);
        nvgRect(args.vg, inset, inset,
                box.size.x - inset * 2.f, box.size.y - inset * 2.f);
        nvgFillColor(args.vg, nvgRGBA(0, 0, 0, 165));
        nvgFill(args.vg);
        nvgRestore(args.vg);
    }

    void drawScreen(const DrawArgs& args) {
        Widget::draw(args);
        ensureFont();
        const int theme = module ? module->oledTheme : 0;
        const NVGcolor primary[] = {
            nvgRGBA(0, 255, 68, 200), nvgRGBA(0, 230, 255, 200),
            nvgRGBA(255, 237, 68, 200), nvgRGBA(255, 176, 0, 200)
        };
        const NVGcolor accent[] = {
            nvgRGBA(160, 255, 180, 255), nvgRGBA(180, 245, 255, 255),
            nvgRGBA(255, 250, 180, 255), nvgRGBA(255, 220, 140, 255)
        };
        NVGcolor themePrimary = primary[clamp(theme, 0, 3)];
        NVGcolor themeAccent = accent[clamp(theme, 0, 3)];

        float w = box.size.x;
        float h = box.size.y;
        if (!font)
            return;

        constexpr float inset = 3.f;
        nvgSave(args.vg);
        nvgScissor(args.vg, inset, inset, w - inset * 2.f, h - inset * 2.f);
        nvgFontFaceId(args.vg, font->handle);
        nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);

        if (!module || !module->parentConnected) {
            nvgFontSize(args.vg, 13.f);
            nvgFillColor(args.vg, themeAccent);
            nvgText(args.vg, w * 0.5f, h * 0.43f, "ATTACH RIGHT", nullptr);
            nvgFontSize(args.vg, 10.f);
            nvgFillColor(args.vg, themePrimary);
            nvgText(args.vg, w * 0.5f, h * 0.64f, "OF EVOCATION", nullptr);
            nvgRestore(args.vg);
            return;
        }

        // Indexed into two-element arrays below. Clamped once here rather than
        // at each use: selectedMemory is patch state, so a hand-edited patch
        // is enough to walk memories[]/memoryLocked[] off the ends.
        const int selected = clamp(module->selectedMemory, 0, 1);

        if (lockNoticeRemaining > 0.f) {
            // Follows the memory the notice is ABOUT, which is not always the
            // selected one.
            const MemoryInk ink = memoryInk(lockedNoticeMemory, themePrimary, themeAccent);
            nvgFontSize(args.vg, 14.f);
            nvgFillColor(args.vg, ink.accent);
            nvgText(args.vg, w * 0.5f, h * 0.43f,
                lockedNoticeMemory == 0 ? "A LOCKED" : "B LOCKED", nullptr);
            nvgFontSize(args.vg, 9.f);
            nvgFillColor(args.vg, ink.primary);
            nvgText(args.vg, w * 0.5f, h * 0.64f, "WRITE PROTECTED", nullptr);
            nvgRestore(args.vg);
            return;
        }

        const Recollect::DisplaySnapshot& a = displayedCurves[0];
        const Recollect::DisplaySnapshot& b = displayedCurves[1];
        if (!a.valid && !b.valid) {
            const MemoryInk ink = memoryInk(selected, themePrimary, themeAccent);
            nvgFontSize(args.vg, 14.f);
            nvgFillColor(args.vg, ink.accent);
            nvgText(args.vg, w * 0.5f, h * 0.46f,
                module->memoryLocked[selected]
                    ? (selected == 0 ? "A LOCKED" : "B LOCKED")
                    : (selected == 0 ? "RECORD A" : "RECORD B"), nullptr);
            nvgFontSize(args.vg, 9.f);
            nvgFillColor(args.vg, ink.primary);
            nvgText(args.vg, w * 0.5f, h * 0.66f,
                module->memoryLocked[selected]
                    ? "UNLOCK IN MENU" : "ON EVOCATION", nullptr);
            nvgRestore(args.vg);
            return;
        }

        // Everything from here that names the selected memory — the REC label,
        // its padlock, and the transform status line at the bottom — is printed
        // in that memory's ink.
        const MemoryInk selInk = memoryInk(selected, themePrimary, themeAccent);
        const MemoryInk inkA = memoryInk(0, themePrimary, themeAccent);
        const MemoryInk inkB = memoryInk(1, themePrimary, themeAccent);

        // The memory on screen, then the one armed for the next take when it
        // is a different one. This used to read "REC A", which meant "recording
        // into A" — and once a capture stopped moving the selection, that label
        // was naming the take already made rather than the one about to be. The
        // two are shown in their own inks, so which is which needs no legend.
        const int armed = clamp(module->armedMemory, 0, 1);
        const bool armedElsewhere = armed != selected;

        constexpr float kHeadFont = 9.f;
        constexpr float kHeadChar = kHeadFont * 0.6f;   // ShareTechMono advance
        nvgFontSize(args.vg, kHeadFont);
        nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
        nvgFillColor(args.vg, selInk.primary);
        nvgText(args.vg, 8.f, 8.f, selected == 0 ? "A" : "B", nullptr);

        float headEnd = 8.f + kHeadChar;
        if (armedElsewhere) {
            const MemoryInk armedInk = memoryInk(armed, themePrimary, themeAccent);
            NVGcolor next = armedInk.primary;
            next.a *= 0.75f;   // subordinate to the memory you are looking at
            nvgFillColor(args.vg, next);
            const float nextX = 8.f + kHeadChar * 2.f;
            nvgText(args.vg, nextX, 8.f, armed == 0 ? ">A" : ">B", nullptr);
            headEnd = nextX + kHeadChar * 2.f;
        }

        if (module->memoryLocked[selected]) {
            // Follows the label rather than sitting at a fixed x, which only
            // happened to suit the old five-character "REC A".
            float lockX = headEnd + 4.f;
            float lockY = 9.f;
            nvgBeginPath(args.vg);
            nvgRoundedRect(args.vg, lockX, lockY + 3.f, 6.f, 5.f, 1.f);
            nvgFillColor(args.vg, selInk.primary);
            nvgFill(args.vg);
            nvgBeginPath(args.vg);
            nvgMoveTo(args.vg, lockX + 1.4f, lockY + 3.2f);
            nvgLineTo(args.vg, lockX + 1.4f, lockY + 2.f);
            nvgArc(args.vg, lockX + 3.f, lockY + 2.f, 1.6f,
                NVG_PI, 0.f, NVG_CW);
            nvgLineTo(args.vg, lockX + 4.6f, lockY + 3.2f);
            nvgStrokeColor(args.vg, selInk.primary);
            nvgStrokeWidth(args.vg, 1.f);
            nvgStroke(args.vg);
        }
        // How much of each memory is in the output right now, one column per
        // side. This was a single number between the letters — "A 50 B" — which
        // never said which side the 50 belonged to.
        //
        // These are the real mixing weights: the bright curve below is
        // av * (aPercent/100) + bv * (bPercent/100). Both are derived from one
        // rounded value so the pair always reads as summing to 100 rather than
        // rounding independently to 51/50.
        const int bPercent = (int) std::lround(clamp(module->effectiveMorph, 0.f, 1.f) * 100.f);
        const int aPercent = 100 - bPercent;

        // One line, at fixed positions. The values are right-aligned and the
        // face is monospace, so every digit sits on the same grid whatever the
        // number: going from 50 to 100 adds a digit on the left and moves
        // nothing that was already on screen. Centre-aligning them, or letting
        // the whole string flow as it used to, made the letters crawl as the
        // knob turned.
        constexpr float kFont   = 9.f;
        constexpr float kDigit  = kFont * 0.6f;     // ShareTechMono advance
        constexpr float kValueW = kDigit * 3.f;     // widest value, "100"
        constexpr float kLabelGap = 3.5f;           // letter to its value
        constexpr float kGroupGap = 10.f;           // A group to B group
        const float bValueRight = w - 8.f;
        const float bLabelLeft  = bValueRight - kValueW - kLabelGap - kDigit;
        const float aValueRight = bLabelLeft - kGroupGap;
        const float aLabelLeft   = aValueRight - kValueW - kLabelGap - kDigit;

        nvgFontSize(args.vg, kFont);
        auto drawMorphShare = [&](float labelLeft, float valueRight, const char* label,
                                  int percent, const MemoryInk& ink, bool present) {
            // An empty memory contributes nothing whatever the knob says — the
            // morph falls back to the other side — so its share is knocked back
            // instead of claiming a contribution it is not making.
            const float fade = present ? 1.f : 0.3f;
            NVGcolor cap = ink.primary;
            cap.a *= fade;
            NVGcolor val = ink.accent;
            val.a *= fade;
            nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
            nvgFillColor(args.vg, cap);
            nvgText(args.vg, labelLeft, 8.f, label, nullptr);
            nvgTextAlign(args.vg, NVG_ALIGN_RIGHT | NVG_ALIGN_TOP);
            nvgFillColor(args.vg, val);
            nvgText(args.vg, valueRight, 8.f, string::f("%d", percent).c_str(), nullptr);
        };
        drawMorphShare(aLabelLeft, aValueRight, "A", aPercent, inkA, a.valid);
        drawMorphShare(bLabelLeft, bValueRight, "B", bPercent, inkB, b.valid);

        // The graph is bounded by the two text blocks, not by round numbers.
        // Above: the header row is top-aligned at y=8 in a 9px face, so its em
        // box ends at y=17; 19 puts the full-scale rule ~3px under it, the same
        // gap Evocation leaves between its performance row and its 10V line
        // (text ends 13.5, graph top 16). It was 24, which read as a graph
        // floating loose from its own readout. Below: the transform status line
        // is bottom-aligned at h-7 in an 8px face, so its em box starts at
        // h-15 — the old bottom of h-34 put the zero line three pixels INSIDE
        // that text.
        constexpr float kGraphTop = 19.f;
        const float graphBottom = h - 17.f;
        Rect graph(Vec(8.f, kGraphTop), Vec(w - 16.f, graphBottom - kGraphTop));

        // Full-scale and zero rules, the same pair Evocation draws. Only the
        // zero line existed here, which read as a graph missing its top edge.
        // Both are placed with plotY so they sit exactly where a trace at 1.0
        // and 0.0 lands rather than on the raw rect edges — a trace pinned at
        // full scale should touch the top rule, not float 0.8px under it.
        NVGcolor gridInk = themePrimary;
        gridInk.a = 0.22f;
        nvgStrokeColor(args.vg, gridInk);
        nvgStrokeWidth(args.vg, 0.6f);
        for (float level : {1.f, 0.f}) {
            const float y = plotY(graph, level);
            nvgBeginPath(args.vg);
            nvgMoveTo(args.vg, graph.pos.x, y);
            nvgLineTo(args.vg, graph.pos.x + graph.size.x, y);
            nvgStroke(args.vg);
        }

        // The two source traces sit back; the one your knobs are actually
        // editing comes forward. They used to be a flat 0.38/0.42 whichever was
        // selected, so nothing on the graph told you which memory SMOOTH and
        // SIMPLIFY were about to change.
        constexpr float kGhostSelected = 0.60f;
        constexpr float kGhostIdle     = 0.24f;
        const bool bSelected = selected == 1;

        NVGcolor aColor = inkA.primary;
        aColor.a = bSelected ? kGhostIdle : kGhostSelected;
        NVGcolor bColor = inkB.primary;
        bColor.a = bSelected ? kGhostSelected : kGhostIdle;

        // The bright curve is literally av + (bv - av) * morph, so its colour
        // is that same blend: A's accent at one end of the knob, B's at the
        // other, the mix in between. It was a fixed themeAccent, which is why
        // the screen looked identical whichever memory was selected and
        // wherever the morph sat.
        const NVGcolor morphInk = mixInk(inkA.accent, inkB.accent, module->effectiveMorph);

        if (transformPreviewRemaining > 0.f) {
            const Recollect::DisplaySnapshot& previewCurve = selected == 0 ? a : b;
            NVGcolor rawColor = selInk.accent;
            rawColor.a = 0.26f * clamp(transformPreviewRemaining / 0.2f, 0.f, 1.f);
            drawWaveform(args, previewCurve, graph, rawColor, 0.65f, true);
            nvgFontSize(args.vg, 7.f);
            nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
            nvgFillColor(args.vg, rawColor);
            nvgText(args.vg, graph.pos.x + 2.f, graph.pos.y + 1.f, "RAW", nullptr);
        }

        drawWaveform(args, a, graph, aColor, bSelected ? 0.7f : 0.95f);
        drawWaveform(args, b, graph, bColor, bSelected ? 0.95f : 0.7f);

        if (a.valid || b.valid) {
            nvgBeginPath(args.vg);
            constexpr int displayPoints = 180;
            for (int i = 0; i < displayPoints; ++i) {
                float phase = static_cast<float>(i) / static_cast<float>(displayPoints - 1);
                float av = a.valid ? sampleSnapshot(a, phase) : sampleSnapshot(b, phase);
                float bv = b.valid ? sampleSnapshot(b, phase) : sampleSnapshot(a, phase);
                float value = av + (bv - av) * module->effectiveMorph;
                float x = graph.pos.x + graph.size.x * phase;
                float y = plotY(graph, value);
                if (i == 0)
                    nvgMoveTo(args.vg, x, y);
                else
                    nvgLineTo(args.vg, x, y);
            }
            nvgStrokeColor(args.vg, morphInk);
            nvgStrokeWidth(args.vg, 1.2f);
            nvgLineCap(args.vg, NVG_ROUND);
            nvgLineJoin(args.vg, NVG_ROUND);
            nvgStroke(args.vg);
        }

        int primaryPlayhead = -1;
        int channels = clamp(module->playbackChannels, 1,
            shapetaker::EVOCATION_EXPANDER_MAX_CHANNELS);
        for (int channel = 0; channel < channels; ++channel) {
            if (module->playbackActive[channel] == 0)
                continue;
            if (primaryPlayhead < 0)
                primaryPlayhead = channel;
            float x = graph.pos.x + graph.size.x * clamp(module->playbackPhases[channel], 0.f, 1.f);
            nvgBeginPath(args.vg);
            nvgMoveTo(args.vg, x, graph.pos.y + graph.size.y - 2.8f);
            nvgLineTo(args.vg, x, graph.pos.y + graph.size.y);
            NVGcolor tick = themePrimary;
            tick.a = channel == primaryPlayhead ? 0.8f : 0.28f;
            nvgStrokeColor(args.vg, tick);
            nvgStrokeWidth(args.vg, channel == primaryPlayhead ? 0.9f : 0.55f);
            nvgStroke(args.vg);
        }

        if (primaryPlayhead >= 0 && (a.valid || b.valid)) {
            float phase = clamp(module->playbackPhases[primaryPlayhead], 0.f, 1.f);
            float av = a.valid ? sampleSnapshot(a, phase) : sampleSnapshot(b, phase);
            float bv = b.valid ? sampleSnapshot(b, phase) : sampleSnapshot(a, phase);
            float value = av + (bv - av) * module->effectiveMorph;
            float x = graph.pos.x + graph.size.x * phase;
            float y = plotY(graph, value);
            NVGcolor playhead = morphInk;
            playhead.a = 0.62f;
            nvgBeginPath(args.vg);
            nvgMoveTo(args.vg, x, graph.pos.y);
            nvgLineTo(args.vg, x, graph.pos.y + graph.size.y);
            nvgStrokeColor(args.vg, playhead);
            nvgStrokeWidth(args.vg, 0.6f);
            nvgStroke(args.vg);
            nvgBeginPath(args.vg);
            nvgCircle(args.vg, x, y, 1.45f);
            nvgFillColor(args.vg, morphInk);
            nvgFill(args.vg);
        }

        const auto& transform = module->memories[selected].transform;
        std::string status = string::f("%s%s%s  SM%02.0f SP%02.0f",
            transform.reverse ? "R " : "",
            transform.palindrome ? "P " : "",
            transform.normalize ? "N " : "",
            transform.smooth * 99.f,
            transform.simplify * 99.f);
        nvgFontSize(args.vg, 8.f);
        nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_BOTTOM);
        nvgFillColor(args.vg, selInk.primary);
        nvgText(args.vg, w * 0.5f, h - 7.f, status.c_str(), nullptr);

        nvgRestore(args.vg);
    }
};

struct RecollectWidget : ShapetakerModuleWidget {
    RecollectDisplay* display = nullptr;

    RecollectWidget(Recollect* module) {
        setModule(module);
        const std::string panelPath = asset::plugin(pluginInstance, "res/panels/Recollect.svg");
        setPanel(createPanel(panelPath));

        shapetaker::ui::LayoutHelper::PanelSVGParser parser(panelPath);
        auto centerPx = shapetaker::ui::LayoutHelper::createCenterPxHelper(parser);

        auto* wear = new shapetaker::ui::PanelWearOverlay();
        wear->box = Rect(Vec(0.f, 0.f), box.size);
        addChild(wear);

        shapetaker::ui::LayoutHelper::ScrewPositions::addStandardScrews<ScrewJetBlack>(this, box.size.x);
        addAlchemicalBadge(this, 38);

        display = new RecollectDisplay(module);
        Rect displayMm = parser.rectMm("display", 5.4f, 11.f, 40.f, 29.576636f);
        display->box.pos = mm2px(displayMm.pos);
        display->box.size = mm2px(displayMm.size);
        addChild(display);

        auto addLitButton = [&](Vec position, int paramId, int lightId) {
            auto* button = createParamCentered<ShapetakerWhiteMomentaryLight>(position, module, paramId);
            button->module = module;
            button->lightId = lightId;
            addParam(button);
        };

        addLitButton(centerPx("select-a", 15.416667f, 48.5f), Recollect::SELECT_A_PARAM, Recollect::SELECT_A_LIGHT);
        addLitButton(centerPx("select-b", 35.416667f, 48.5f), Recollect::SELECT_B_PARAM, Recollect::SELECT_B_LIGHT);

        addKnobWithShadow(this, createParamCentered<ShapetakerKnobVintageMedium>(
            centerPx("smooth", 11.25f, 68.f), module, Recollect::SMOOTH_PARAM));
        // All three at Medium. MORPH was briefly a size above SMOOTH/SIMPLIFY;
        // they are level again now. MORPH keeps its emphasis from position
        // instead — it sits alone on the row below, and it is the only one of
        // the three with a CV jack.
        addKnobWithShadow(this, createParamCentered<ShapetakerKnobVintageMedium>(
            centerPx("morph", 25.4f, 68.f), module, Recollect::MORPH_PARAM));
        addKnobWithShadow(this, createParamCentered<ShapetakerKnobVintageMedium>(
            centerPx("simplify", 39.583333f, 68.f), module, Recollect::SIMPLIFY_PARAM));

        addLitButton(centerPx("reverse", 11.25f, 90.5f), Recollect::REVERSE_PARAM, Recollect::REVERSE_LIGHT);
        // The panel legend reads PALINDROME, but the anchor in Recollect.svg
        // is still called "mirror" — it lives on the invisible `anchors` layer,
        // so renaming it would only churn the artwork for no visible gain.
        addLitButton(centerPx("mirror", 25.4f, 90.5f), Recollect::PALINDROME_PARAM, Recollect::PALINDROME_LIGHT);
        addLitButton(centerPx("normalize", 39.583333f, 90.5f), Recollect::NORMALIZE_PARAM, Recollect::NORMALIZE_LIGHT);

        addInput(createInputCentered<ShapetakerBNCPort>(
            centerPx("morph-cv", 31.7f, 114.f), module, Recollect::MORPH_CV_INPUT));
        addOutputWithHalo<ShapetakerBNCPort>(this,
            centerPx("a-output", 6.5f, 114.f), module, Recollect::A_OUTPUT);
        addOutputWithHalo<ShapetakerBNCPort>(this,
            centerPx("morph-output", 19.1f, 114.f), module, Recollect::MORPH_OUTPUT);
        addOutputWithHalo<ShapetakerBNCPort>(this,
            centerPx("b-output", 44.3f, 114.f), module, Recollect::B_OUTPUT);
    }

    void appendContextMenu(Menu* menu) override {
        ShapetakerModuleWidget::appendContextMenu(menu);
        auto* recollect = dynamic_cast<Recollect*>(module);
        if (!recollect)
            return;

        // Grouped by the thing being acted on. Nearly every entry here is
        // "do X to memory A" or "do X to memory B", so each memory owns one
        // submenu instead of the same pair being split across four of them.
        menu->addChild(new MenuSeparator);

        menu->addChild(createSubmenuItem("Output range",
            Recollect::outputRangeLabel(recollect->outputRange),
            [=](Menu* submenu) {
                for (int r = 0; r < Recollect::RANGE_COUNT; ++r) {
                    submenu->addChild(createCheckMenuItem(
                        Recollect::outputRangeLabel(r), "",
                        [=] { return recollect->outputRange == r; },
                        [=] { recollect->outputRange = r; }));
                }
            }));

        menu->addChild(createCheckMenuItem("Alternate A/B after each capture", "",
            [=] { return recollect->alternateAfterCapture; },
            [=] { recollect->alternateAfterCapture = !recollect->alternateAfterCapture; }));

        menu->addChild(new MenuSeparator);
        menu->addChild(createMenuLabel("Memory"));

        menu->addChild(createSubmenuItem("Show on screen",
            recollect->selectedMemory == 0 ? "A" : "B",
            [=](Menu* submenu) {
                submenu->addChild(createCheckMenuItem("A", "",
                    [=] { return recollect->selectedMemory == 0; },
                    [=] { recollect->selectMemory(0); }));
                submenu->addChild(createCheckMenuItem("B", "",
                    [=] { return recollect->selectedMemory == 1; },
                    [=] { recollect->selectMemory(1); }));
            }));

        for (int m = 0; m < 2; ++m) {
            const int other = 1 - m;
            const std::string name = m == 0 ? "A" : "B";
            const std::string otherName = other == 0 ? "A" : "B";
            const char* state = recollect->memoryLocked[m] ? "locked"
                              : (recollect->memories[m].valid ? "" : "empty");
            menu->addChild(createSubmenuItem("Memory " + name, state,
                [=](Menu* submenu) {
                    submenu->addChild(createMenuItem("Capture Evocation gesture", "",
                        [=] { recollect->captureCurrentSource(m); }));
                    submenu->addChild(createMenuItem("Copy to " + otherName, "",
                        [=] { recollect->copyMemory(m, other); }));
                    submenu->addChild(createMenuItem("Reset transforms", "",
                        [=] { recollect->resetTransforms(m); }));
                    submenu->addChild(createMenuItem("Clear", "",
                        [=] { recollect->clearMemory(m); }));
                    submenu->addChild(new MenuSeparator);
                    submenu->addChild(createCheckMenuItem("Write protect", "",
                        [=] { return recollect->memoryLocked[m]; },
                        [=] { recollect->memoryLocked[m] = !recollect->memoryLocked[m]; }));
                }));
        }

        menu->addChild(createMenuItem("Swap A and B", "",
            [=] { recollect->swapMemories(); }));
    }
};

Model* modelRecollect = createModel<Recollect, RecollectWidget>("Recollect");
