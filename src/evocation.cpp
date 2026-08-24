#include "plugin.hpp"
#include "dsp/envelopes.hpp"
#include "evocation_expander.hpp"
#include "evocation/gesture.hpp"
#include "evocation/playback.hpp"
#include <vector>
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <atomic>
#include <limits>
#include "ui/menu_helpers.hpp"

// Forward declaration
struct Evocation;
struct EvocationOLEDDisplay;

// Custom ParamQuantity for ADSR stage selection buttons
// Implementation will be after Evocation class definition
struct ADSRStageButtonQuantity : ParamQuantity {
    int stageIndex; // 0=Attack, 1=Decay, 2=Sustain, 3=Release
    std::string getLabel() override; // Implemented later
};

// Custom ParamQuantity for ENV_SPEED_PARAM knob
struct ADSRSpeedParamQuantity : ParamQuantity {
    std::string getLabel() override; // Implemented later
    float getValue() override;
    void setValue(float value) override;
    float getDisplayValue() override;
    void setDisplayValue(float displayValue) override;

    static constexpr float LOW_RANGE_PORTION = 0.7f;
    static constexpr float LOW_SPEED_MAX = 2.0f;
    static constexpr float GESTURE_SPEED_MAX = 8.0f;

    bool useGestureMapping() const;
    float mapControlToSpeed(float control) const;
    float mapSpeedToControl(float speed) const;
};

// Custom ParamQuantity for ENV_PHASE_PARAM knob
struct ADSRContourParamQuantity : ParamQuantity {
    std::string getLabel() override;
    void setValue(float value) override;
    std::string getDisplayValueString() override;
};

// Custom Touch Strip Widget - Declaration only
struct TouchStripWidget : Widget {
    Evocation* module;

    // Visual properties
    Vec currentTouchPos = Vec(0, 0);
    bool isDragging = false;
    bool showTouch = false;
    // Lifts the trough's grazing highlight so the strip signals that it is
    // touchable before it is actually touched.
    bool hovered = false;

    // Animation and visual effects
    float glowIntensity = 0.0f;
    struct LightPulse {
        Vec pos;
        float intensity;
    };
    std::vector<LightPulse> lightPulses;
    float lastSampleTime = -1.0f;
    // Capture gesture samples at ~480 Hz for higher resolution playback
    static constexpr float MIN_SAMPLE_INTERVAL = 1.f / 960.f;

    TouchStripWidget(Evocation* module);

    // Method declarations only - implementations after Evocation class
    void onButton(const event::Button& e) override;
    void onEnter(const event::Enter& e) override { hovered = true; Widget::onEnter(e); }
    void onLeave(const event::Leave& e) override { hovered = false; Widget::onLeave(e); }
    void onDragStart(const event::DragStart& e) override;
    void onDragMove(const event::DragMove& e) override;
    void onDragEnd(const event::DragEnd& e) override;
    void recordSample(bool force = false);
    float computeNormalizedVoltage() const;
    void createPulse(Vec pos);
    void clearPulses();
    Vec clampToBounds(Vec pos) const;
    Vec resolveMouseLocal(const Vec& fallback);
    void resetForNewRecording();
    void step() override;
    void drawLayer(const DrawArgs& args, int layer) override;
    void drawTouchStrip(const DrawArgs& args);
    void drawBackground(const DrawArgs& args);
    void drawCurrentTouch(const DrawArgs& args);
    void drawPulses(const DrawArgs& args);
    void drawBorder(const DrawArgs& args);
    void applyADSRTouch(bool initial);
    float computeNormalizedHorizontal() const;
};

// Main Evocation Module
struct Evocation : Module {
    enum ParamId {
        TRIGGER_PARAM,
        TRIM_LEAD_PARAM,
        TRIM_TAIL_PARAM,
        SPEED_1_PARAM,
        SPEED_2_PARAM,
        SPEED_3_PARAM,
        SPEED_4_PARAM,
        LOOP_1_PARAM,
        LOOP_2_PARAM,
        LOOP_3_PARAM,
        LOOP_4_PARAM,
        INVERT_1_PARAM,
        INVERT_2_PARAM,
        INVERT_3_PARAM,
        INVERT_4_PARAM,
        ENVELOPE_ADVANCE_PARAM,
        PARAM_ADVANCE_PARAM,
        ENV_SPEED_PARAM,
        ENV_PHASE_PARAM,
        ENV_SELECT_1_PARAM,
        ENV_SELECT_2_PARAM,
        ENV_SELECT_3_PARAM,
        ENV_SELECT_4_PARAM,
        GESTURE_MODE_PARAM,
        PARAMS_LEN
    };
    enum InputId {
        TRIGGER_INPUT,
        GATE_INPUT,
        SPEED_1_INPUT,
        SPEED_2_INPUT,
        SPEED_3_INPUT,
        SPEED_4_INPUT,
        PHASE_1_INPUT,
        PHASE_2_INPUT,
        PHASE_3_INPUT,
        PHASE_4_INPUT,
        // Appended to preserve the port IDs of existing patches.
        CLOCK_INPUT,
        INPUTS_LEN
    };
    enum OutputId {
        ENV_1_OUTPUT,
        ENV_2_OUTPUT,
        ENV_3_OUTPUT,
        ENV_4_OUTPUT,
        ENV_1_GATE_OUTPUT,
        ENV_2_GATE_OUTPUT,
        ENV_3_GATE_OUTPUT,
        ENV_4_GATE_OUTPUT,
        ENV_1_EOC_OUTPUT,
        ENV_2_EOC_OUTPUT,
        ENV_3_EOC_OUTPUT,
        ENV_4_EOC_OUTPUT,
        OUTPUTS_LEN
    };
    enum LightId {
        RECORDING_LIGHT,
        TRIGGER_LIGHT,
        TRIM_LEAD_LIGHT,
        TRIM_TAIL_LIGHT,
        LOOP_1_LIGHT,
        LOOP_2_LIGHT,
        LOOP_3_LIGHT,
        LOOP_4_LIGHT,
        INVERT_1_LIGHT,
        INVERT_2_LIGHT,
        INVERT_3_LIGHT,
        INVERT_4_LIGHT,
        ENV_SELECT_1_LIGHT,
        ENV_SELECT_2_LIGHT,
        ENV_SELECT_3_LIGHT,
        ENV_SELECT_4_LIGHT,
        LIGHTS_LEN
    };

    // The gesture geometry lives in src/evocation/gesture.hpp, which avoids
    // rack.hpp so it can be exercised without an engine: `make test-evocation`.
    using EnvelopePoint = shapetaker::evocation::Point;
    using PointList = shapetaker::evocation::PointList;

    enum class EditableParam : int {
        Speed = 0,
        Loop,
        Invert,
        Phase,
        Count
    };

    static constexpr int NUM_ENVELOPES = 4;
    static constexpr int NUM_EDIT_PARAMS = static_cast<int>(EditableParam::Count);
    static constexpr float ADSR_TIME_MIN = 0.001f;
    static constexpr float ADSR_TIME_MAX = 5.0f;
    static constexpr float ADSR_TIME_RANGE = ADSR_TIME_MAX - ADSR_TIME_MIN;
    static constexpr float ADSR_DECAY_TIME_MAX = 2.0f;
    static constexpr float ADSR_DECAY_TIME_RANGE = ADSR_DECAY_TIME_MAX - ADSR_TIME_MIN;
    static constexpr float VALUE_EPSILON = 0.01f;
    static constexpr float MIN_POSITIVE_VALUE = 1e-4f;
    static constexpr int ENVELOPE_TABLE_SIZE = 2048;
    static constexpr int CONTOUR_LUT_SIZE = 257;
    static constexpr int ADSR_DISPLAY_REBUILD_INTERVAL = 64;
    static constexpr size_t ENVELOPE_POINT_RESERVE = 1024;

    enum class EnvelopeMode {
        GESTURE = 0,
        ADSR = 1
    };

    enum class OutputVoltageRange : int {
        UNIPOLAR_10V = 0,
        UNIPOLAR_5V,
        BIPOLAR_5V,
        COUNT
    };

    enum class ClockFitMode : int {
        FREE = 0,
        QUARTER_BEAT,
        HALF_BEAT,
        ONE_BEAT,
        TWO_BEATS,
        FOUR_BEATS,
        COUNT
    };

    enum class LoopMode : int {
        OFF = 0,
        FORWARD,
        REVERSE,
        PING_PONG,
        COUNT
    };

    EnvelopeMode mode = EnvelopeMode::GESTURE;

    // ADSR parameters (times in seconds, contour controls stored 0-1 with 0.5 = linear)
    float adsrAttackTime = ADSR_TIME_MIN;    // Fast attack (10ms)
    float adsrDecayTime = 0.5f;      // Medium decay (500ms)
    float adsrSustainLevel = 0.5f;   // Mid-level sustain
    float adsrReleaseTime = 2.0f;    // 2 second release
    float adsrAttackContour = 0.5f;  // mapped from ENV_PHASE_PARAM when ENV1 selected
    float adsrDecayContour = 0.5f;   // mapped from ENV_PHASE_PARAM when ENV2 selected
    float adsrSustainContour = 0.5f; // mapped from ENV_PHASE_PARAM when ENV3 selected
    float adsrReleaseContour = 0.5f; // mapped from ENV_PHASE_PARAM when ENV4 selected

    int currentEnvelopeIndex = 0;
    int currentParameterIndex = 0;

    std::vector<EnvelopePoint> envelope;
    std::vector<EnvelopePoint> recordingBuffer;
    std::vector<EnvelopePoint> gestureEnvelopeBackup;
    float gestureDurationBackup = 2.0f;
    bool gestureBufferHasDataBackup = false;
    bool isRecording = false;
    bool bufferHasData = false;
    bool adsrPhaseQuantize = true;
    std::atomic<bool> recordingPending{false};
    float envelopeTable[ENVELOPE_TABLE_SIZE] = {};
    bool envelopeTableValid = false;
    float envelopePeakValue = 1.f;
    std::uint32_t gestureRevision = 1;
    // Set alongside every ++gestureRevision. See gestureIsNewTake in
    // evocation_expander.hpp for why the distinction has to travel downstream.
    bool gestureRevisionIsNewTake = false;

    // Recollect writes its transformed A/B tables into Evocation's right
    // expander buffers. The raw recorded gesture is published in the opposite
    // direction only when its revision, mode, theme, or neighbor changes.
    shapetaker::RecollectToEvocationMessage recollectMessages[2];
    int recollectSourceFullWritesRemaining = 2;
    std::uint32_t lastPublishedGestureRevision = 0;
    int lastPublishedGestureMode = -1;
    int lastPublishedGestureTheme = -1;
    int64_t lastRecollectModuleId = -1;
    bool adsrCoefsDirty = true;
    bool adsrDisplayDirty = false;
    int adsrDisplayRebuildCooldown = 0;
    float contourLUT[NUM_ENVELOPES][CONTOUR_LUT_SIZE] = {};
    bool contourLUTValid[NUM_ENVELOPES] = {false, false, false, false};
    float contourLUTValues[NUM_ENVELOPES] = {-1.f, -1.f, -1.f, -1.f};

    // OLED screen color theme - uses centralized DisplayTheme system
    // 0=Phosphor (Green), 1=Lunar (Cyan), 2=Solar (Yellow), 3=Amber (Orange)
    int oledTheme = 0;
    bool useSharedOledTheme = true;
    int sharedOledThemeRevisionSeen = 0;

    // Polyphony configuration
    static const int MAX_POLY_CHANNELS = 16;

    // Parameter smoothers to keep CV-driven speed/phase motion smooth.
    // These are per-output/per-voice so polyphonic CV channels remain independent.
    shapetaker::FastSmoother speedSmoothers[NUM_ENVELOPES][MAX_POLY_CHANNELS];
    shapetaker::FastSmoother phaseSmoothers[NUM_ENVELOPES][MAX_POLY_CHANNELS];

    // Individual loop playback modes for each envelope player.
    int loopModes[NUM_ENVELOPES] = {
        static_cast<int>(LoopMode::OFF),
        static_cast<int>(LoopMode::OFF),
        static_cast<int>(LoopMode::OFF),
        static_cast<int>(LoopMode::OFF)
    };

    // Invert states for each speed output
    bool invertStates[NUM_ENVELOPES] = {false, false, false, false};

    // Output voltage mapping is independent for each envelope lane. These
    // settings live in the context menu, so atomics keep UI/audio access safe.
    std::atomic<int> outputVoltageRanges[NUM_ENVELOPES];
    std::atomic<bool> normalizeOutputPeaks[NUM_ENVELOPES];

    // Gesture loop windows and clock fitting are independently configurable
    // for all four playback lanes.
    std::atomic<float> loopStartPoints[NUM_ENVELOPES];
    std::atomic<float> loopEndPoints[NUM_ENVELOPES];
    std::atomic<int> clockFitModes[NUM_ENVELOPES];

    // Manual and external triggers historically restarted every Gesture lane.
    // Keep that as the patch-compatible default, with an option to protect
    // loops that are already traversing their contour.
    std::atomic<bool> restartActiveGestureLoops{true};

    // Playback state for each output, one voice per poly channel
    struct PlaybackState {
        bool active[MAX_POLY_CHANNELS] = {false};
        float phase[MAX_POLY_CHANNELS] = {0.0f};
        float samplePhase[MAX_POLY_CHANNELS] = {0.0f};
        dsp::PulseGenerator eocPulse[MAX_POLY_CHANNELS];
        float smoothedVoltage[MAX_POLY_CHANNELS] = {0.0f};
        bool releaseActive[MAX_POLY_CHANNELS] = {false};
        float releaseValue[MAX_POLY_CHANNELS] = {0.0f};
        float releaseTau[MAX_POLY_CHANNELS] = {0.0f};
        float retriggerGlideTime[MAX_POLY_CHANNELS] = {0.0f};
        float loopDirection[MAX_POLY_CHANNELS] = {0.0f};

        // Return one voice to its idle state (does not preserve smoothing)
        void resetVoice(int c) {
            active[c] = false;
            phase[c] = 0.0f;
            samplePhase[c] = 0.0f;
            eocPulse[c] = dsp::PulseGenerator();
            smoothedVoltage[c] = 0.0f;
            releaseActive[c] = false;
            releaseValue[c] = 0.0f;
            releaseTau[c] = 0.0f;
            retriggerGlideTime[c] = 0.0f;
            loopDirection[c] = 1.0f;
        }
    };

    PlaybackState playback[NUM_ENVELOPES]; // Four independent polyphonic envelope players
    bool previousGateHigh[MAX_POLY_CHANNELS] = {false}; // Track gate state per voice
    bool adsrGateHeld[MAX_POLY_CHANNELS] = {false};      // Sustain hold per voice

    static constexpr float ADSR_TRIGGER_PULSE_TIME = 1e-3f;
    static constexpr float EOC_PULSE_TIME       = 1e-3f;
    static constexpr float VOLTAGE_RANGE        = 10.0f;
    static constexpr float GATE_THRESHOLD       = 1.0f;
    static constexpr float ADSR_SPEED_RANGE     = 16.0f;
    static constexpr float PARAM_DISPLAY_TIME   = 0.85f;
    static constexpr float SELECTION_FLASH_TIME = 0.75f;
    static constexpr float GESTURE_RETRIGGER_GLIDE_TIME = 0.012f;
    static constexpr float GESTURE_RETRIGGER_GLIDE_TAU = 0.0045f;
    static constexpr float GESTURE_RELEASE_MIN_TAU = 0.008f;
    static constexpr float GESTURE_RELEASE_MAX_TAU = 0.035f;
    static constexpr float TRIM_LEAD_ACTIVITY_VOLTAGE = 1.0f;
    static constexpr float TRIM_LEAD_HOLD_VOLTAGE = 0.8f;
    static constexpr float TRIM_LEAD_MIN_DURATION = 0.025f;
    static constexpr float TRIM_LEAD_CONFIRM_DURATION = 0.012f;
    static constexpr float LOOP_POINT_MIN_SPAN = 0.01f;
    static constexpr float CLOCK_PERIOD_MIN = 0.002f;
    static constexpr float CLOCK_PERIOD_MAX = 20.f;
    static constexpr float CLOCK_EDGE_DEBOUNCE_TIME = 0.005f;
    static constexpr float CLOCK_CHANGE_THRESHOLD = 0.08f;
    static constexpr float CLOCK_LOSS_PERIODS = 2.5f;
    static constexpr int CLOCK_EDGES_TO_LOCK = 4;

    static const char* outputVoltageRangeLabel(int range) {
        switch (static_cast<OutputVoltageRange>(range)) {
            case OutputVoltageRange::UNIPOLAR_5V: return "0-5 V";
            case OutputVoltageRange::BIPOLAR_5V: return "-5 to +5 V";
            case OutputVoltageRange::UNIPOLAR_10V:
            default: return "0-10 V";
        }
    }

    int getOutputVoltageRange(int outputIndex) const {
        outputIndex = clamp(outputIndex, 0, NUM_ENVELOPES - 1);
        int range = outputVoltageRanges[outputIndex].load(std::memory_order_relaxed);
        return clamp(range, 0, static_cast<int>(OutputVoltageRange::COUNT) - 1);
    }

    void setOutputVoltageRange(int outputIndex, int range, bool announce = false) {
        if (outputIndex < 0 || outputIndex >= NUM_ENVELOPES)
            return;
        range = clamp(range, 0, static_cast<int>(OutputVoltageRange::COUNT) - 1);
        outputVoltageRanges[outputIndex].store(range, std::memory_order_relaxed);
        if (announce) {
            updateLastTouched(string::f("ENV %d RANGE", outputIndex + 1),
                outputVoltageRangeLabel(range));
        }
    }

    bool getNormalizeOutputPeak(int outputIndex) const {
        outputIndex = clamp(outputIndex, 0, NUM_ENVELOPES - 1);
        return normalizeOutputPeaks[outputIndex].load(std::memory_order_relaxed);
    }

    void setNormalizeOutputPeak(int outputIndex, bool normalize, bool announce = false) {
        if (outputIndex < 0 || outputIndex >= NUM_ENVELOPES)
            return;
        normalizeOutputPeaks[outputIndex].store(normalize, std::memory_order_relaxed);
        if (announce) {
            updateLastTouched(string::f("ENV %d NORMALIZE", outputIndex + 1),
                normalize ? "ON" : "OFF");
        }
    }

    float normalizeEnvelopeValueForOutput(float envelopeValue, int outputIndex) const {
        envelopeValue = clamp(envelopeValue, 0.f, 1.f);
        float activePeak = mode == EnvelopeMode::GESTURE && hasRecollectGesture()
            ? recollectPeak() : envelopePeakValue;
        if (getNormalizeOutputPeak(outputIndex) && activePeak > MIN_POSITIVE_VALUE) {
            envelopeValue = clamp(envelopeValue / activePeak, 0.f, 1.f);
        }
        return envelopeValue;
    }

    float envelopeValueToOutputVoltage(float envelopeValue, int outputIndex, bool inverted) const {
        envelopeValue = normalizeEnvelopeValueForOutput(envelopeValue, outputIndex);
        if (inverted) {
            envelopeValue = 1.f - envelopeValue;
        }

        switch (static_cast<OutputVoltageRange>(getOutputVoltageRange(outputIndex))) {
            case OutputVoltageRange::UNIPOLAR_5V:
                return envelopeValue * 5.f;
            case OutputVoltageRange::BIPOLAR_5V:
                return envelopeValue * 10.f - 5.f;
            case OutputVoltageRange::UNIPOLAR_10V:
            default:
                return envelopeValue * VOLTAGE_RANGE;
        }
    }

    float outputVoltageToEnvelopeValue(float voltage, int outputIndex, bool inverted) const {
        float envelopeValue = 0.f;
        switch (static_cast<OutputVoltageRange>(getOutputVoltageRange(outputIndex))) {
            case OutputVoltageRange::UNIPOLAR_5V:
                envelopeValue = voltage / 5.f;
                break;
            case OutputVoltageRange::BIPOLAR_5V:
                envelopeValue = (voltage + 5.f) / 10.f;
                break;
            case OutputVoltageRange::UNIPOLAR_10V:
            default:
                envelopeValue = voltage / VOLTAGE_RANGE;
                break;
        }
        envelopeValue = clamp(envelopeValue, 0.f, 1.f);
        if (inverted) {
            envelopeValue = 1.f - envelopeValue;
        }
        if (getNormalizeOutputPeak(outputIndex)) {
            envelopeValue *= envelopePeakValue;
        }
        return clamp(envelopeValue, 0.f, 1.f);
    }

    float outputVoltageMagnitude(int outputIndex) const {
        return getOutputVoltageRange(outputIndex) == static_cast<int>(OutputVoltageRange::UNIPOLAR_10V)
            ? VOLTAGE_RANGE : 5.f;
    }

    static const char* clockFitModeLabel(int mode) {
        switch (static_cast<ClockFitMode>(mode)) {
            case ClockFitMode::QUARTER_BEAT: return "1/4 beat";
            case ClockFitMode::HALF_BEAT: return "1/2 beat";
            case ClockFitMode::ONE_BEAT: return "1 beat";
            case ClockFitMode::TWO_BEATS: return "2 beats";
            case ClockFitMode::FOUR_BEATS: return "4 beats";
            case ClockFitMode::FREE:
            default: return "Free (speed control)";
        }
    }

    static const char* clockFitModeShortLabel(int mode) {
        switch (static_cast<ClockFitMode>(mode)) {
            case ClockFitMode::QUARTER_BEAT: return "1/4B";
            case ClockFitMode::HALF_BEAT: return "1/2B";
            case ClockFitMode::ONE_BEAT: return "1B";
            case ClockFitMode::TWO_BEATS: return "2B";
            case ClockFitMode::FOUR_BEATS: return "4B";
            case ClockFitMode::FREE:
            default: return "FREE";
        }
    }

    static float clockFitBeatLength(int mode) {
        switch (static_cast<ClockFitMode>(mode)) {
            case ClockFitMode::QUARTER_BEAT: return 0.25f;
            case ClockFitMode::HALF_BEAT: return 0.5f;
            case ClockFitMode::ONE_BEAT: return 1.f;
            case ClockFitMode::TWO_BEATS: return 2.f;
            case ClockFitMode::FOUR_BEATS: return 4.f;
            case ClockFitMode::FREE:
            default: return 0.f;
        }
    }

    int getClockFitMode(int outputIndex) const {
        outputIndex = clamp(outputIndex, 0, NUM_ENVELOPES - 1);
        int fit = clockFitModes[outputIndex].load(std::memory_order_relaxed);
        return clamp(fit, 0, static_cast<int>(ClockFitMode::COUNT) - 1);
    }

    void setClockFitMode(int outputIndex, int fit, bool announce = false) {
        if (outputIndex < 0 || outputIndex >= NUM_ENVELOPES)
            return;
        fit = clamp(fit, 0, static_cast<int>(ClockFitMode::COUNT) - 1);
        clockFitModes[outputIndex].store(fit, std::memory_order_relaxed);
        if (announce) {
            updateLastTouched(string::f("ENV %d CLOCK FIT", outputIndex + 1),
                clockFitModeShortLabel(fit));
        }
    }

    void cycleClockFitMode(int outputIndex) {
        if (outputIndex < 0 || outputIndex >= NUM_ENVELOPES)
            return;
        int next = (getClockFitMode(outputIndex) + 1)
            % static_cast<int>(ClockFitMode::COUNT);
        setClockFitMode(outputIndex, next, true);
    }

    bool hasClockFitTiming(int outputIndex) {
        return getClockFitMode(outputIndex) != static_cast<int>(ClockFitMode::FREE)
            && inputs[CLOCK_INPUT].isConnected() && clockPeriodValid;
    }

    float getClockFitDuration(int outputIndex) const {
        float beats = clockFitBeatLength(getClockFitMode(outputIndex));
        if (beats <= 0.f || !clockPeriodValid)
            return 0.f;
        return clamp(clockPeriod * beats, CLOCK_PERIOD_MIN, CLOCK_PERIOD_MAX * 4.f);
    }

    static const char* loopModeLabel(int mode) {
        switch (static_cast<LoopMode>(mode)) {
            case LoopMode::FORWARD: return "FORWARD";
            case LoopMode::REVERSE: return "REVERSE";
            case LoopMode::PING_PONG: return "PING-PONG";
            case LoopMode::OFF:
            default: return "OFF";
        }
    }

    static const char* loopModeShortLabel(int mode) {
        switch (static_cast<LoopMode>(mode)) {
            case LoopMode::FORWARD: return "FWD";
            case LoopMode::REVERSE: return "REV";
            case LoopMode::PING_PONG: return "PING";
            case LoopMode::OFF:
            default: return "";
        }
    }

    int getLoopMode(int outputIndex) const {
        outputIndex = clamp(outputIndex, 0, NUM_ENVELOPES - 1);
        return clamp(loopModes[outputIndex], 0, static_cast<int>(LoopMode::COUNT) - 1);
    }

    bool isLoopEnabled(int outputIndex) const {
        return getLoopMode(outputIndex) != static_cast<int>(LoopMode::OFF);
    }

    bool getRestartActiveGestureLoops() const {
        return restartActiveGestureLoops.load(std::memory_order_relaxed);
    }

    void setRestartActiveGestureLoops(bool restart) {
        restartActiveGestureLoops.store(restart, std::memory_order_relaxed);
    }

    void setLoopMode(int outputIndex, int loopMode, bool announce = false) {
        if (outputIndex < 0 || outputIndex >= NUM_ENVELOPES)
            return;
        loopMode = clamp(loopMode, 0, static_cast<int>(LoopMode::COUNT) - 1);
        loopModes[outputIndex] = loopMode;
        if (announce) {
            updateLastTouched(string::f("ENV %d LOOP", outputIndex + 1),
                loopModeLabel(loopMode));
        }
    }

    void cycleLoopMode(int outputIndex) {
        if (outputIndex < 0 || outputIndex >= NUM_ENVELOPES)
            return;
        int current = getLoopMode(outputIndex);
        int next;
        if (mode == EnvelopeMode::ADSR) {
            // Direction has no meaning for ADSR cycling, so retain its former
            // simple off/on behavior while Gesture mode gets all four modes.
            next = isLoopEnabled(outputIndex)
                ? static_cast<int>(LoopMode::OFF)
                : static_cast<int>(LoopMode::FORWARD);
        } else {
            next = (current + 1) % static_cast<int>(LoopMode::COUNT);
        }
        setLoopMode(outputIndex, next, true);
    }

    float getLoopStartPoint(int outputIndex) const {
        outputIndex = clamp(outputIndex, 0, NUM_ENVELOPES - 1);
        return clamp(loopStartPoints[outputIndex].load(std::memory_order_relaxed),
            0.f, 1.f - LOOP_POINT_MIN_SPAN);
    }

    float getLoopEndPoint(int outputIndex) const {
        outputIndex = clamp(outputIndex, 0, NUM_ENVELOPES - 1);
        return clamp(loopEndPoints[outputIndex].load(std::memory_order_relaxed),
            LOOP_POINT_MIN_SPAN, 1.f);
    }

    void setLoopStartPoint(int outputIndex, float start) {
        if (outputIndex < 0 || outputIndex >= NUM_ENVELOPES)
            return;
        float end = getLoopEndPoint(outputIndex);
        loopStartPoints[outputIndex].store(
            clamp(start, 0.f, end - LOOP_POINT_MIN_SPAN),
            std::memory_order_relaxed);
    }

    void setLoopEndPoint(int outputIndex, float end) {
        if (outputIndex < 0 || outputIndex >= NUM_ENVELOPES)
            return;
        float start = getLoopStartPoint(outputIndex);
        loopEndPoints[outputIndex].store(
            clamp(end, start + LOOP_POINT_MIN_SPAN, 1.f),
            std::memory_order_relaxed);
    }

    void processClockInput(float sampleTime) {
        if (!inputs[CLOCK_INPUT].isConnected()) {
            clockInputTrigger.reset();
            clockTimeSinceEdge = 0.f;
            clockEdgeDebounceRemaining = 0.f;
            clockMeasurementPeriodSum = 0.f;
            clockMeasurementEdges = 0;
            clockSawFirstEdge = false;
            clockPeriodValid = false;
            return;
        }

        clockTimeSinceEdge = std::min(clockTimeSinceEdge + sampleTime, CLOCK_PERIOD_MAX);
        clockEdgeDebounceRemaining = std::max(
            clockEdgeDebounceRemaining - sampleTime, 0.f);

        // If an established clock disappears, return to acquisition instead
        // of continuing indefinitely at a stale tempo.
        if (clockPeriodValid) {
            float lossTimeout = clamp(
                clockPeriod * CLOCK_LOSS_PERIODS,
                0.05f,
                CLOCK_PERIOD_MAX);
            if (clockTimeSinceEdge >= lossTimeout) {
                clockPeriodValid = false;
                clockSawFirstEdge = false;
                clockMeasurementEdges = 0;
                clockMeasurementPeriodSum = 0.f;
                clockTimeSinceEdge = 0.f;
            }
        }

        if (!clockInputTrigger.process(inputs[CLOCK_INPUT].getVoltage(), 0.1f, 2.f))
            return;

        // Schmitt hysteresis suppresses noise near one threshold, but a pulse
        // that briefly falls low can still create a second rising edge. Ignore
        // those edges without restarting the interval timer so the measured
        // clock period remains anchored to the last accepted edge.
        if (clockEdgeDebounceRemaining > 0.f)
            return;
        clockEdgeDebounceRemaining = CLOCK_EDGE_DEBOUNCE_TIME;

        if (!clockSawFirstEdge) {
            clockSawFirstEdge = true;
            clockMeasurementEdges = 1;
            clockMeasurementPeriodSum = 0.f;
            clockTimeSinceEdge = 0.f;
            return;
        }

        if (clockTimeSinceEdge >= CLOCK_PERIOD_MIN) {
            float measured = clamp(clockTimeSinceEdge, CLOCK_PERIOD_MIN, CLOCK_PERIOD_MAX);
            if (!clockPeriodValid) {
                clockMeasurementPeriodSum += measured;
                clockMeasurementEdges = std::min(
                    clockMeasurementEdges + 1, CLOCK_EDGES_TO_LOCK);
                if (clockMeasurementEdges >= CLOCK_EDGES_TO_LOCK) {
                    clockPeriod = clockMeasurementPeriodSum
                        / static_cast<float>(CLOCK_EDGES_TO_LOCK - 1);
                    clockPeriodValid = true;
                }
            } else if (std::fabs(measured - clockPeriod)
                    > clockPeriod * CLOCK_CHANGE_THRESHOLD) {
                // This edge and the preceding one already bound the first
                // interval of the new tempo. Re-enter the four-edge averaging
                // state with that interval included as edges 1→2.
                clockPeriodValid = false;
                clockMeasurementPeriodSum = measured;
                clockMeasurementEdges = 2;
            } else {
                // Smooth normal clock jitter without making deliberate tempo
                // changes sluggish.
                clockPeriod += (measured - clockPeriod) * 0.2f;
            }
        }
        clockTimeSinceEdge = 0.f;
    }

    bool isRecollectConnected() const {
        return rightExpander.module
            && rightExpander.module->model == modelRecollect;
    }

    const shapetaker::RecollectToEvocationMessage* recollectMessage() const {
        if (!isRecollectConnected() || !rightExpander.consumerMessage)
            return nullptr;
        const auto* message = static_cast<const shapetaker::RecollectToEvocationMessage*>(
            rightExpander.consumerMessage);
        if (message->magic != shapetaker::RECOLLECT_TO_EVOCATION_MAGIC
            || !message->active || (!message->validA && !message->validB)) {
            return nullptr;
        }
        return message;
    }

    // Which memory a fresh recording will land in, or -1 when there is nothing
    // downstream to land in. The ARMED slot, not the selected one: after a
    // capture Recollect keeps the take you just played on screen and arms
    // the other, so the two are different exactly when this readout matters.
    //
    // Deliberately does NOT go through recollectMessage(), which also
    // requires `active` — and Recollect only sets that once one of its
    // memories holds something. That gate would hide the destination on the
    // very first take, which is the one time nobody can guess where it went.
    int recollectRecordTarget() const {
        if (!isRecollectConnected() || !rightExpander.consumerMessage)
            return -1;
        const auto* message = static_cast<const shapetaker::RecollectToEvocationMessage*>(
            rightExpander.consumerMessage);
        if (message->magic != shapetaker::RECOLLECT_TO_EVOCATION_MAGIC)
            return -1;
        return static_cast<int>(message->armedMemory & 1u);
    }

    bool hasRecollectGesture() const {
        return mode == EnvelopeMode::GESTURE && recollectMessage();
    }

    static float interpolateExpanderTable(const float* table, float phase) {
        phase = clamp(phase, 0.f, 1.f);
        float pos = phase * static_cast<float>(shapetaker::EVOCATION_EXPANDER_TABLE_SIZE - 1);
        int index = clamp(static_cast<int>(pos), 0,
            shapetaker::EVOCATION_EXPANDER_TABLE_SIZE - 1);
        if (index >= shapetaker::EVOCATION_EXPANDER_TABLE_SIZE - 1)
            return table[shapetaker::EVOCATION_EXPANDER_TABLE_SIZE - 1];
        float fraction = pos - static_cast<float>(index);
        return table[index] + (table[index + 1] - table[index]) * fraction;
    }

    float recollectEnvelopeValue(float phase) const {
        const auto* message = recollectMessage();
        if (!message)
            return 0.f;
        if (!message->validA)
            return interpolateExpanderTable(message->tableB, phase);
        if (!message->validB)
            return interpolateExpanderTable(message->tableA, phase);
        float morph = clamp(message->morph, 0.f, 1.f);
        float a = interpolateExpanderTable(message->tableA, phase);
        float b = interpolateExpanderTable(message->tableB, phase);
        return a + (b - a) * morph;
    }

    float recollectSelectedEnvelopeValue(float phase) const {
        const auto* message = recollectMessage();
        if (!message)
            return 0.f;
        int selected = clamp(static_cast<int>(message->selectedMemory), 0, 1);
        if (selected == 0 && message->validA)
            return interpolateExpanderTable(message->tableA, phase);
        if (selected == 1 && message->validB)
            return interpolateExpanderTable(message->tableB, phase);
        return message->validA
            ? interpolateExpanderTable(message->tableA, phase)
            : interpolateExpanderTable(message->tableB, phase);
    }

    float recollectSelectedPeak() const {
        const auto* message = recollectMessage();
        if (!message)
            return envelopePeakValue;
        int selected = clamp(static_cast<int>(message->selectedMemory), 0, 1);
        if (selected == 0 && message->validA)
            return message->peakA;
        if (selected == 1 && message->validB)
            return message->peakB;
        return message->validA ? message->peakA : message->peakB;
    }

    float normalizeEnvelopeValueForDisplay(float envelopeValue, int outputIndex) const {
        envelopeValue = clamp(envelopeValue, 0.f, 1.f);
        float displayPeak = mode == EnvelopeMode::GESTURE && hasRecollectGesture()
            ? recollectSelectedPeak() : envelopePeakValue;
        if (getNormalizeOutputPeak(outputIndex) && displayPeak > MIN_POSITIVE_VALUE)
            envelopeValue = clamp(envelopeValue / displayPeak, 0.f, 1.f);
        return envelopeValue;
    }

    float recollectDuration() const {
        const auto* message = recollectMessage();
        if (!message)
            return std::max(recordedDuration, 1e-3f);
        if (!message->validA)
            return std::max(message->durationB, 1e-3f);
        if (!message->validB)
            return std::max(message->durationA, 1e-3f);
        return std::max(message->durationA
            + (message->durationB - message->durationA) * clamp(message->morph, 0.f, 1.f),
            1e-3f);
    }

    float recollectPeak() const {
        const auto* message = recollectMessage();
        if (!message)
            return envelopePeakValue;
        if (!message->validA)
            return message->peakB;
        if (!message->validB)
            return message->peakA;
        return message->peakA
            + (message->peakB - message->peakA) * clamp(message->morph, 0.f, 1.f);
    }

    void serviceRecollectExpander() {
        if (!isRecollectConnected()) {
            lastRecollectModuleId = -1;
            recollectSourceFullWritesRemaining = 2;
            return;
        }

        Module* recollect = rightExpander.module;
        int theme = getEffectiveOledTheme();
        int gestureMode = static_cast<int>(mode);
        bool neighborChanged = lastRecollectModuleId != recollect->id;
        bool mustPublish = neighborChanged
            || lastPublishedGestureRevision != gestureRevision
            || lastPublishedGestureMode != gestureMode
            || lastPublishedGestureTheme != theme;
        if (mustPublish)
            recollectSourceFullWritesRemaining = 2;
        if (!recollect->leftExpander.producerMessage)
            return;

        auto* message = static_cast<shapetaker::EvocationToRecollectMessage*>(
            recollect->leftExpander.producerMessage);
        bool writeFullSource = recollectSourceFullWritesRemaining > 0;
        if (writeFullSource) {
            *message = shapetaker::EvocationToRecollectMessage();
            if (mode == EnvelopeMode::GESTURE && bufferHasData && envelopeTableValid) {
                std::copy(envelopeTable, envelopeTable + ENVELOPE_TABLE_SIZE, message->table);
            }
            --recollectSourceFullWritesRemaining;
        }

        message->magic = shapetaker::EVOCATION_TO_RECOLLECT_MAGIC;
        message->gestureRevision = gestureRevision;
        message->gestureIsNewTake = gestureRevisionIsNewTake ? 1u : 0u;
        message->oledTheme = static_cast<std::uint32_t>(clamp(theme, 0, 3));
        message->duration = std::max(recordedDuration, 1e-3f);
        message->hasGesture = mode == EnvelopeMode::GESTURE
            && bufferHasData && envelopeTableValid ? 1u : 0u;
        message->parentInAdsrMode = mode == EnvelopeMode::ADSR ? 1u : 0u;

        int playbackChannels = mode == EnvelopeMode::GESTURE
            ? clamp(outputs[ENV_1_OUTPUT].getChannels(), 1, MAX_POLY_CHANNELS) : 1;
        message->playbackChannels = static_cast<std::uint32_t>(playbackChannels);
        for (int channel = 0; channel < shapetaker::EVOCATION_EXPANDER_MAX_CHANNELS; ++channel) {
            bool live = mode == EnvelopeMode::GESTURE
                && channel < playbackChannels
                && playback[0].active[channel]
                && !playback[0].releaseActive[channel];
            message->playbackActive[channel] = live ? 1u : 0u;
            message->playbackPhase[channel] = live
                ? clamp(playback[0].samplePhase[channel], 0.f, 1.f) : 0.f;
        }
        recollect->leftExpander.requestMessageFlip();

        if (mustPublish) {
            lastRecollectModuleId = recollect->id;
            lastPublishedGestureRevision = gestureRevision;
            lastPublishedGestureMode = gestureMode;
            lastPublishedGestureTheme = theme;
        }
    }

    static float clampADSRContour(float value) {
        return clamp(value, 0.f, 1.f);
    }

    static std::string adsrContourLabel(float value) {
        value = clampADSRContour(value);
        float bend = std::fabs(value - 0.5f) * 2.0f;
        if (bend < 0.015f)
            return "LIN";
        return string::f("%s %.0f%%", value > 0.5f ? "EXP" : "LOG", bend * 100.0f);
    }

    static std::string adsrContourShortLabel(float value) {
        value = clampADSRContour(value);
        float bend = std::fabs(value - 0.5f) * 2.0f;
        if (bend < 0.015f)
            return "LIN";
        return string::f("%c%.0f", value > 0.5f ? 'E' : 'L', bend * 100.0f);
    }

    // Per-stage accessors: stage 0=Attack, 1=Decay, 2=Sustain (level), 3=Release
    float& adsrStageValue(int stage) {
        switch (stage) {
            case 0: return adsrAttackTime;
            case 1: return adsrDecayTime;
            case 2: return adsrSustainLevel;
            default: return adsrReleaseTime;
        }
    }

    float& adsrStageContour(int stage) {
        switch (stage) {
            case 0: return adsrAttackContour;
            case 1: return adsrDecayContour;
            case 2: return adsrSustainContour;
            default: return adsrReleaseContour;
        }
    }

    // Stage value mapped back to its normalized 0-1 knob range
    float adsrStageNormalized(int stage) {
        if (stage == 2)
            return clamp(adsrSustainLevel, 0.f, 1.f);
        float range = (stage == 1) ? ADSR_DECAY_TIME_RANGE : ADSR_TIME_RANGE;
        return clamp((adsrStageValue(stage) - ADSR_TIME_MIN) / range, 0.f, 1.f);
    }

    struct ADSRVoiceState {
        shapetaker::dsp::EnvelopeGenerator env;
        shapetaker::dsp::EnvelopeGenerator::Stage prevStage = shapetaker::dsp::EnvelopeGenerator::IDLE;
    };
    ADSRVoiceState adsrVoices[MAX_POLY_CHANNELS];
    dsp::PulseGenerator adsrTriggerPulses[MAX_POLY_CHANNELS];
    bool adsrGateSignals[MAX_POLY_CHANNELS] = {false};
    bool adsrTriggerOneShot[MAX_POLY_CHANNELS] = {false};
    bool adsrRetriggerRequests[MAX_POLY_CHANNELS] = {false};
    float adsrValues[MAX_POLY_CHANNELS] = {0.0f};
    bool adsrCompleted[MAX_POLY_CHANNELS] = {false};
    float adsrReleaseStartLevel[MAX_POLY_CHANNELS] = {0.0f};
    float adsrReleaseRawStartLevel[MAX_POLY_CHANNELS] = {0.0f};
    float adsrPhaseNormalized[MAX_POLY_CHANNELS] = {0.0f};

    // Track current input channel counts for output channel management
    int currentTriggerChannels = 0;
    int currentGateChannels = 0;

    // Triggers
    dsp::SchmittTrigger triggerTrigger; // For button only
    dsp::SchmittTrigger triggerInputTriggers[MAX_POLY_CHANNELS]; // Per-channel trigger input
    dsp::SchmittTrigger clockInputTrigger;
    dsp::SchmittTrigger trimLeadButtonTrigger;
    dsp::SchmittTrigger trimTailButtonTrigger;
    dsp::PulseGenerator trimLeadLightPulse;
    dsp::PulseGenerator trimTailLightPulse;
    dsp::SchmittTrigger envSelectTriggers[NUM_ENVELOPES];
    bool envelopeAdvanceButtonLatch = false;
    bool parameterAdvanceButtonLatch = false;
    float loopButtonControlCache = 0.f;

    // The clock input supplies tempo only. Trigger/Gate retain their existing
    // launch behavior, while fitted lanes derive their playback duration here.
    float clockPeriod = 0.5f;
    float clockTimeSinceEdge = 0.f;
    float clockEdgeDebounceRemaining = 0.f;
    float clockMeasurementPeriodSum = 0.f;
    int clockMeasurementEdges = 0;
    bool clockSawFirstEdge = false;
    bool clockPeriodValid = false;
    
    // Recording timing
    float recordingTime = 0.0f;
    static constexpr float maxRecordingTime = 5.0f; // 5 seconds max
    float firstSampleTime = -1.0f;
    float phaseOffsets[NUM_ENVELOPES] = {0.f, 0.f, 0.f, 0.f};
    float envSpeedControlCache = 1.0f;
    float envPhaseControlCache = 0.0f;
    float selectionFlashTimer = 0.0f;

    float recordedDuration = 2.0f;

    // Track last touched parameter for OLED display
    struct LastTouchedParam {
        std::string name = "";
        std::string value = "";
        float timer = 0.0f;
        bool hasParam = false;
    } lastTouched;

    // Reference to the touch strip widget for clearing gesture lights
    TouchStripWidget* touchStripWidget = nullptr;

    void invalidateEnvelopeTable() {
        envelopeTableValid = false;
        envelopePeakValue = 1.f;
    }

    static float contourCurveExact(float linear, float contour) {
        linear = clamp(linear, 0.0f, 1.0f);
        contour = clampADSRContour(contour);
        if (std::fabs(contour - 0.5f) < VALUE_EPSILON) {
            return linear;
        }
        if (contour > 0.5f) {
            float amount = (contour - 0.5f) * 2.0f;
            float curve = 1.0f + amount * 3.0f;
            return std::pow(linear, curve);
        }
        float amount = (0.5f - contour) * 2.0f;
        float curve = 1.0f + amount * 3.0f;
        return 1.0f - std::pow(1.0f - linear, curve);
    }

    void rebuildContourLUT(int stageIndex) {
        if (stageIndex < 0 || stageIndex >= NUM_ENVELOPES)
            return;

        float contour = clampADSRContour(adsrStageContour(stageIndex));

        for (int i = 0; i < CONTOUR_LUT_SIZE; ++i) {
            float t = (float)i / (float)(CONTOUR_LUT_SIZE - 1);
            contourLUT[stageIndex][i] = contourCurveExact(t, contour);
        }
        contourLUT[stageIndex][0] = 0.f;
        contourLUT[stageIndex][CONTOUR_LUT_SIZE - 1] = 1.f;
        contourLUTValues[stageIndex] = contour;
        contourLUTValid[stageIndex] = true;
    }

    void rebuildAllContourLUTs() {
        for (int i = 0; i < NUM_ENVELOPES; ++i) {
            rebuildContourLUT(i);
        }
    }

    void markContourDirty(int stageIndex) {
        if (stageIndex >= 0 && stageIndex < NUM_ENVELOPES) {
            contourLUTValid[stageIndex] = false;
        }
    }

    void markAllContoursDirty() {
        for (int i = 0; i < NUM_ENVELOPES; ++i) {
            contourLUTValid[i] = false;
        }
    }

    float applyContourStage(float linear, int stageIndex) {
        linear = clamp(linear, 0.0f, 1.0f);
        if (stageIndex < 0 || stageIndex >= NUM_ENVELOPES) {
            return linear;
        }
        float contour = clampADSRContour(adsrStageContour(stageIndex));
        if (!contourLUTValid[stageIndex] || std::fabs(contourLUTValues[stageIndex] - contour) > 1e-6f) {
            rebuildContourLUT(stageIndex);
        }

        float pos = linear * (float)(CONTOUR_LUT_SIZE - 1);
        int idx = clamp((int)pos, 0, CONTOUR_LUT_SIZE - 1);
        if (idx >= CONTOUR_LUT_SIZE - 1) {
            return contourLUT[stageIndex][CONTOUR_LUT_SIZE - 1];
        }
        float frac = pos - (float)idx;
        return contourLUT[stageIndex][idx] + (contourLUT[stageIndex][idx + 1] - contourLUT[stageIndex][idx]) * frac;
    }

    float interpolatePointList(float phase, const std::vector<EnvelopePoint>& points) const {
        return shapetaker::evocation::interpolate(phase, points);
    }

    void rebuildEnvelopeTable() {
        if (envelope.empty()) {
            invalidateEnvelopeTable();
            return;
        }
        envelopePeakValue = shapetaker::evocation::buildTable(
            envelope, envelopeTable, ENVELOPE_TABLE_SIZE);
        envelopeTableValid = true;
    }

    void markADSRDisplayDirty() {
        adsrDisplayDirty = true;
    }

    void serviceADSRDisplayRebuild() {
        if (adsrDisplayRebuildCooldown > 0) {
            --adsrDisplayRebuildCooldown;
        }
        if (mode != EnvelopeMode::ADSR || !adsrDisplayDirty) {
            return;
        }
        if (adsrDisplayRebuildCooldown > 0 && bufferHasData) {
            return;
        }
        generateADSREnvelope();
        adsrDisplayDirty = false;
        adsrDisplayRebuildCooldown = ADSR_DISPLAY_REBUILD_INTERVAL;
    }

    void applyADSRCoefs(float sampleRate) {
        for (int voice = 0; voice < MAX_POLY_CHANNELS; ++voice) {
            shapetaker::dsp::EnvelopeGenerator& env = adsrVoices[voice].env;
            env.setAttack(adsrAttackTime, sampleRate);
            env.setDecay(adsrDecayTime, sampleRate);
            env.setSustain(adsrSustainLevel);
            env.setRelease(adsrReleaseTime, sampleRate);
        }
        adsrCoefsDirty = false;
    }

    void publishPendingRecording() {
        if (!recordingPending.load(std::memory_order_acquire)) {
            return;
        }

        envelope.swap(recordingBuffer);
        sanitizeEnvelopePoints(envelope);
        bufferHasData = !envelope.empty();
        if (bufferHasData) {
            rebuildEnvelopeTable();
            gestureEnvelopeBackup = envelope;
            gestureDurationBackup = recordedDuration;
            gestureBufferHasDataBackup = true;
        } else {
            invalidateEnvelopeTable();
            gestureEnvelopeBackup.clear();
            gestureDurationBackup = 2.0f;
            gestureBufferHasDataBackup = false;
        }
        gestureRevisionIsNewTake = true;
        ++gestureRevision;
        recordingPending.store(false, std::memory_order_release);
    }

    Evocation() {
        rightExpander.producerMessage = &recollectMessages[0];
        rightExpander.consumerMessage = &recollectMessages[1];
        envelope.reserve(ENVELOPE_POINT_RESERVE);
        recordingBuffer.reserve(ENVELOPE_POINT_RESERVE);
        gestureEnvelopeBackup.reserve(ENVELOPE_POINT_RESERVE);
        for (int i = 0; i < NUM_ENVELOPES; ++i) {
            outputVoltageRanges[i].store(
                static_cast<int>(OutputVoltageRange::UNIPOLAR_10V),
                std::memory_order_relaxed);
            normalizeOutputPeaks[i].store(false, std::memory_order_relaxed);
            loopStartPoints[i].store(0.f, std::memory_order_relaxed);
            loopEndPoints[i].store(1.f, std::memory_order_relaxed);
            clockFitModes[i].store(
                static_cast<int>(ClockFitMode::FREE),
                std::memory_order_relaxed);
        }

        config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
        
        configParam(TRIGGER_PARAM, 0.f, 1.f, 0.f, "Manual Trigger");
        configButton(TRIM_LEAD_PARAM, "Trim Gesture Lead");
        configButton(TRIM_TAIL_PARAM, "Trim Gesture Tail");
        configParam(SPEED_1_PARAM, 0.0f, ADSRSpeedParamQuantity::GESTURE_SPEED_MAX, 1.0f, "Speed 1", "×");
        configParam(SPEED_2_PARAM, 0.0f, ADSRSpeedParamQuantity::GESTURE_SPEED_MAX, 2.0f, "Speed 2", "×");
        configParam(SPEED_3_PARAM, 0.0f, ADSRSpeedParamQuantity::GESTURE_SPEED_MAX, 4.0f, "Speed 3", "×");
        configParam(SPEED_4_PARAM, 0.0f, ADSRSpeedParamQuantity::GESTURE_SPEED_MAX, 8.0f, "Speed 4", "×");
        configParam(LOOP_1_PARAM, 0.f, 1.f, 0.f, "Loop Output 1");
        configParam(LOOP_2_PARAM, 0.f, 1.f, 0.f, "Loop Output 2");
        configParam(LOOP_3_PARAM, 0.f, 1.f, 0.f, "Loop Output 3");
        configParam(LOOP_4_PARAM, 0.f, 1.f, 0.f, "Loop Output 4");
        configParam(INVERT_1_PARAM, 0.f, 1.f, 0.f, "Invert Output 1");
        configParam(INVERT_2_PARAM, 0.f, 1.f, 0.f, "Invert Output 2");
        configParam(INVERT_3_PARAM, 0.f, 1.f, 0.f, "Invert Output 3");
        configParam(INVERT_4_PARAM, 0.f, 1.f, 0.f, "Invert Output 4");
        configButton(ENVELOPE_ADVANCE_PARAM, "Next Envelope");
        configButton(PARAM_ADVANCE_PARAM, "Next Parameter");
        configSwitch(GESTURE_MODE_PARAM, 0.f, 1.f, 0.f,
            "Envelope Mode", {"Gesture", "ADSR"});

        // Use custom ParamQuantity for dynamic speed knob label
        ADSRSpeedParamQuantity* speedQ = new ADSRSpeedParamQuantity();
        speedQ->module = this;
        speedQ->paramId = ENV_SPEED_PARAM;
        speedQ->name = "Selected Envelope Speed";
        speedQ->minValue = 0.0f;  // 0-16 range to support both modes
        speedQ->maxValue = ADSR_SPEED_RANGE;
        speedQ->defaultValue = 1.0f;
        speedQ->unit = "×";
        paramQuantities[ENV_SPEED_PARAM] = speedQ;

        ADSRContourParamQuantity* contourQ = new ADSRContourParamQuantity();
        contourQ->module = this;
        contourQ->paramId = ENV_PHASE_PARAM;
        contourQ->name = "Selected Envelope Phase";
        contourQ->minValue = 0.f;
        contourQ->maxValue = 1.f;
        contourQ->defaultValue = 0.f;
        paramQuantities[ENV_PHASE_PARAM] = contourQ;

        // Use custom ParamQuantity for dynamic ADSR/Gesture mode labels
        for (int i = 0; i < NUM_ENVELOPES; ++i) {
            ADSRStageButtonQuantity* adsrQ = new ADSRStageButtonQuantity();
            adsrQ->stageIndex = i;
            adsrQ->module = this;
            adsrQ->paramId = ENV_SELECT_1_PARAM + i;
            adsrQ->name = string::f("Select Envelope %d", i + 1);
            adsrQ->minValue = 0.f;
            adsrQ->maxValue = 1.f;
            adsrQ->defaultValue = 0.f;
            paramQuantities[ENV_SELECT_1_PARAM + i] = adsrQ;
        }
        configInput(TRIGGER_INPUT, "External Trigger");
        configInput(GATE_INPUT, "Gate Input");
        configInput(SPEED_1_INPUT, "Speed 1 CV");
        configInput(SPEED_2_INPUT, "Speed 2 CV");
        configInput(SPEED_3_INPUT, "Speed 3 CV");
        configInput(SPEED_4_INPUT, "Speed 4 CV");
        configInput(PHASE_1_INPUT, "Phase 1 CV");
        configInput(PHASE_2_INPUT, "Phase 2 CV");
        configInput(PHASE_3_INPUT, "Phase 3 CV");
        configInput(PHASE_4_INPUT, "Phase 4 CV");
        configInput(CLOCK_INPUT, "Clock reference");

        configOutput(ENV_1_OUTPUT, "Envelope 1");
        configOutput(ENV_2_OUTPUT, "Envelope 2");
        configOutput(ENV_3_OUTPUT, "Envelope 3");
        configOutput(ENV_4_OUTPUT, "Envelope 4");
        configOutput(ENV_1_EOC_OUTPUT, "Envelope 1 EOC");
        configOutput(ENV_2_EOC_OUTPUT, "Envelope 2 EOC");
        configOutput(ENV_3_EOC_OUTPUT, "Envelope 3 EOC");
        configOutput(ENV_4_EOC_OUTPUT, "Envelope 4 EOC");
        configOutput(ENV_1_GATE_OUTPUT, "Envelope 1 Gate");
        configOutput(ENV_2_GATE_OUTPUT, "Envelope 2 Gate");
        configOutput(ENV_3_GATE_OUTPUT, "Envelope 3 Gate");
        configOutput(ENV_4_GATE_OUTPUT, "Envelope 4 Gate");

        resetADSREngine();
        rebuildAllContourLUTs();

        // Initialize smoothers to current knob defaults
        for (int i = 0; i < NUM_ENVELOPES; ++i) {
            for (int c = 0; c < MAX_POLY_CHANNELS; ++c) {
                speedSmoothers[i][c].reset(params[SPEED_1_PARAM + i].getValue());
                phaseSmoothers[i][c].reset(phaseOffsets[i]);
            }
        }

        shapetaker::ui::LabelFormatter::normalizeModuleControls(this);
    }
    
    void process(const ProcessArgs& args) override {
        publishPendingRecording();
        serviceRecollectExpander();

        EnvelopeMode panelMode = params[GESTURE_MODE_PARAM].getValue() >= 0.5f
            ? EnvelopeMode::ADSR
            : EnvelopeMode::GESTURE;
        if (panelMode == EnvelopeMode::ADSR && mode != EnvelopeMode::ADSR)
            switchToADSRMode();
        else if (panelMode == EnvelopeMode::GESTURE && mode != EnvelopeMode::GESTURE)
            switchToGestureMode();

        serviceADSRDisplayRebuild();
        processClockInput(args.sampleTime);

        // Handle triggers using shared helpers
        bool triggerButtonPressed = triggerTrigger.process(params[TRIGGER_PARAM].getValue());
        bool trimLeadPressed = trimLeadButtonTrigger.process(params[TRIM_LEAD_PARAM].getValue());
        bool trimTailPressed = trimTailButtonTrigger.process(params[TRIM_TAIL_PARAM].getValue());
        if (trimLeadPressed) {
            trimLeadLightPulse.trigger(0.25f);
        }
        if (trimTailPressed) {
            trimTailLightPulse.trigger(0.25f);
        }
        for (int i = 0; i < NUM_ENVELOPES; ++i) {
            if (envSelectTriggers[i].process(params[ENV_SELECT_1_PARAM + i].getValue())) {
                selectEnvelope(i);
            }
        }
        bool envelopeButtonPressed = params[ENVELOPE_ADVANCE_PARAM].getValue() > 0.5f;
        bool paramButtonPressed = params[PARAM_ADVANCE_PARAM].getValue() > 0.5f;

        if (envelopeButtonPressed && !envelopeAdvanceButtonLatch) {
            advanceEnvelopeSelection();
        }
        if (paramButtonPressed && !parameterAdvanceButtonLatch) {
            advanceParameterSelection();
        }
        envelopeAdvanceButtonLatch = envelopeButtonPressed;
        parameterAdvanceButtonLatch = paramButtonPressed;
        
        if (selectionFlashTimer > 0.f) {
            selectionFlashTimer = std::max(0.f, selectionFlashTimer - args.sampleTime);
        }

        // Decay last touched timer
        if (lastTouched.timer > 0.f) {
            lastTouched.timer = std::max(0.f, lastTouched.timer - args.sampleTime);
            if (lastTouched.timer <= 0.f) {
                lastTouched.hasParam = false;
            }
        }

        if (currentEnvelopeIndex >= 0 && currentEnvelopeIndex < NUM_ENVELOPES) {
            if (mode == EnvelopeMode::GESTURE) {
                // Gesture mode: speed and phase controls
                float speedControl = params[ENV_SPEED_PARAM].getValue();
                if (std::fabs(speedControl - envSpeedControlCache) > 1e-6f) {
                    envSpeedControlCache = speedControl;
                    params[SPEED_1_PARAM + currentEnvelopeIndex].setValue(envSpeedControlCache);
                    std::string speedStr = string::f("%.2fx", envSpeedControlCache);
                    updateLastTouched(string::f("ENV %d SPEED", currentEnvelopeIndex + 1), speedStr);
                } else {
                    float actualSpeed = params[SPEED_1_PARAM + currentEnvelopeIndex].getValue();
                    if (std::fabs(actualSpeed - envSpeedControlCache) > 1e-6f) {
                        envSpeedControlCache = actualSpeed;
                        params[ENV_SPEED_PARAM].setValue(actualSpeed);
                    }
                }

                float phaseControl = params[ENV_PHASE_PARAM].getValue();
                if (std::fabs(phaseControl - envPhaseControlCache) > 1e-6f) {
                    envPhaseControlCache = phaseControl;
                    phaseOffsets[currentEnvelopeIndex] = envPhaseControlCache;
                    float phaseDeg = envPhaseControlCache * 360.f;
                    updateLastTouched(string::f("ENV %d PHASE", currentEnvelopeIndex + 1), string::f("%.2f°", phaseDeg));
                } else {
                    float actualPhase = phaseOffsets[currentEnvelopeIndex];
                    if (std::fabs(actualPhase - envPhaseControlCache) > 1e-6f) {
                        envPhaseControlCache = actualPhase;
                        params[ENV_PHASE_PARAM].setValue(actualPhase);
                    }
                }
            } else {
                // ADSR mode: ENV_SPEED_PARAM controls current stage time/level
                float speedControl = params[ENV_SPEED_PARAM].getValue();
                // Normalize 0-16 range to 0-1 for ADSR mode
                speedControl = clamp(speedControl / ADSR_SPEED_RANGE, 0.0f, 1.0f);

                // Map 0-1 knob range to stage time/level.
                float targetValue;
                if (currentEnvelopeIndex == 2) {
                    // Sustain level: 0-1
                    targetValue = speedControl;
                } else if (currentEnvelopeIndex == 1) {
                    // Decay: capped lower than attack/release for practical envelope shaping
                    targetValue = ADSR_TIME_MIN + speedControl * ADSR_DECAY_TIME_RANGE;
                } else {
                    // Attack/Release: ADSR_TIME_MIN-ADSR_TIME_MAX seconds
                    targetValue = ADSR_TIME_MIN + speedControl * ADSR_TIME_RANGE;
                }

                bool changed = false;
                float& stageValue = adsrStageValue(currentEnvelopeIndex);
                if (std::fabs(targetValue - stageValue) > 1e-6f) {
                    stageValue = (currentEnvelopeIndex == 2) ? clamp(targetValue, 0.0f, 1.0f) : targetValue;
                    changed = true;
                    adsrCoefsDirty = true;
                } else {
                    // Sync knob to current value (inverse: stage range -> 0-1 -> 0-16)
                    float currentKnobValue = adsrStageNormalized(currentEnvelopeIndex) * ADSR_SPEED_RANGE;
                    float actualKnobValue = params[ENV_SPEED_PARAM].getValue();
                    if (std::fabs(currentKnobValue - actualKnobValue) > VALUE_EPSILON) {
                        params[ENV_SPEED_PARAM].setValue(currentKnobValue);
                    }
                }

                // Handle contour control
                float rawContourControl = params[ENV_PHASE_PARAM].getValue();
                float contourControl = clampADSRContour(rawContourControl);
                if (std::fabs(contourControl - rawContourControl) > 1e-6f) {
                    params[ENV_PHASE_PARAM].setValue(contourControl);
                }
                if (std::fabs(contourControl - envPhaseControlCache) > 1e-6f) {
                    envPhaseControlCache = contourControl;
                    adsrStageContour(currentEnvelopeIndex) = contourControl;
                    markContourDirty(currentEnvelopeIndex);
                    changed = true;
                }

                if (changed) {
                    markADSRDisplayDirty();
                }
            }
        }

        // The capacitive loop switch is physically latching, so successive
        // presses alternate its raw 0/1 value. Treat either transition as a
        // click and advance the selected envelope's logical loop mode.
        if (currentEnvelopeIndex >= 0 && currentEnvelopeIndex < NUM_ENVELOPES) {
            float loopButtonState = params[LOOP_1_PARAM].getValue() > 0.5f ? 1.f : 0.f;
            if (loopButtonState != loopButtonControlCache) {
                loopButtonControlCache = loopButtonState;
                cycleLoopMode(currentEnvelopeIndex);
            }
        }

        // Handle invert switch for current envelope (latching switch - read param value directly)
        if (currentEnvelopeIndex >= 0 && currentEnvelopeIndex < NUM_ENVELOPES) {
            bool newInvertState = params[INVERT_1_PARAM].getValue() > 0.5f;
            if (invertStates[currentEnvelopeIndex] != newInvertState) {
                invertStates[currentEnvelopeIndex] = newInvertState;
                updateLastTouched(string::f("ENV %d INVERT", currentEnvelopeIndex + 1), invertStates[currentEnvelopeIndex] ? "ON" : "OFF");
            }
        }
        
        // Handle gesture trim buttons
        if (trimLeadPressed) {
            if (!trimGestureLeadingSilence()) {
                updateLastTouched("", "NO TRIM");
            }
        }
        if (trimTailPressed) {
            if (!trimGestureTrailingSilence()) {
                updateLastTouched("", "NO TRIM");
            }
        }

        // Update recording during gesture capture
        if (mode == EnvelopeMode::GESTURE && isRecording) {
            updateRecording(args.sampleTime);
        }

        // Handle triggers for playback
        // Track connected poly channel counts each process cycle
        int detectedTriggerChannels = inputs[TRIGGER_INPUT].isConnected()
            ? std::min(inputs[TRIGGER_INPUT].getChannels(), MAX_POLY_CHANNELS)
            : 0;
        int detectedGateChannels = inputs[GATE_INPUT].isConnected()
            ? std::min(inputs[GATE_INPUT].getChannels(), MAX_POLY_CHANNELS)
            : 0;

        if (mode == EnvelopeMode::ADSR) {
            processADSRTriggers(triggerButtonPressed, detectedTriggerChannels, detectedGateChannels);
            processADSROutputs(args);
        } else {
            currentTriggerChannels = detectedTriggerChannels;
            currentGateChannels = detectedGateChannels;
            bool gestureAvailable = bufferHasData || hasRecollectGesture();

            if (triggerButtonPressed && gestureAvailable) {
                int manualChannels = std::max(1, std::max(detectedTriggerChannels, detectedGateChannels));
                for (int c = 0; c < manualChannels; ++c) {
                    triggerEnvelope(c, true, getRestartActiveGestureLoops());
                }
            }

            if (detectedTriggerChannels > 0 && gestureAvailable) {
                // Handle polyphonic trigger input
                // Process triggers for each input channel
                for (int c = 0; c < detectedTriggerChannels; c++) {
                    if (triggerInputTriggers[c].process(inputs[TRIGGER_INPUT].getPolyVoltage(c))) {
                        bool forceRestart = (mode == EnvelopeMode::GESTURE);
                        triggerEnvelope(c, forceRestart, getRestartActiveGestureLoops());
                    }
                }

                // Stop any voices beyond the current channel count
                for (int c = detectedTriggerChannels; c < MAX_POLY_CHANNELS; c++) {
                    triggerInputTriggers[c].reset();
                    stopEnvelope(c);
                    adsrGateHeld[c] = false;
                    previousGateHigh[c] = false;
                }
            } else if (detectedGateChannels > 0 && gestureAvailable) {
                // Handle polyphonic gate input (for gate mode)
                // Process each polyphonic channel
                for (int c = 0; c < detectedGateChannels; c++) {
                    bool gateHigh = inputs[GATE_INPUT].getPolyVoltage(c) >= GATE_THRESHOLD;

                    // Start playback on gate rising edge
                    if (gateHigh && !previousGateHigh[c] && gestureAvailable) {
                        bool forceRestart = (mode == EnvelopeMode::GESTURE);
                        triggerEnvelope(c, forceRestart);
                    }
                    // Handle gate release
                    if (!gateHigh && previousGateHigh[c]) {
                        if (mode == EnvelopeMode::ADSR) {
                            adsrGateHeld[c] = false;
                        } else {
                            startGestureRelease(c);
                        }
                    } else if (gateHigh && mode == EnvelopeMode::ADSR) {
                        adsrGateHeld[c] = true;
                    }

                    previousGateHigh[c] = gateHigh;
                }

                // Stop any voices beyond the current channel count
                for (int c = detectedGateChannels; c < MAX_POLY_CHANNELS; c++) {
                    previousGateHigh[c] = false;
                    adsrGateHeld[c] = false;
                    stopEnvelope(c);
                }
            } else {
                // No inputs connected, reset gate state
                for (int c = 0; c < MAX_POLY_CHANNELS; c++) {
                    previousGateHigh[c] = false;
                    adsrGateHeld[c] = false;
                    triggerInputTriggers[c].reset();
                }
            }

            // Process each output
            for (int i = 0; i < NUM_ENVELOPES; i++) {
                processPlayback(i, args.sampleTime);
            }
        }

        // Update lights
        lights[RECORDING_LIGHT].setBrightness(isRecording ? 1.0f : 0.0f);
        lights[TRIGGER_LIGHT].setBrightness(isAnyPlaybackActive() ? 1.0f : 0.0f);
        lights[TRIM_LEAD_LIGHT].setBrightness(trimLeadLightPulse.process(args.sampleTime) ? 1.0f : 0.0f);
        lights[TRIM_TAIL_LIGHT].setBrightness(trimTailLightPulse.process(args.sampleTime) ? 1.0f : 0.0f);

        // Update loop and invert LEDs for the currently selected envelope.
        // Off is fully dark so each lamp reads as an unambiguous state.
        if (currentEnvelopeIndex >= 0 && currentEnvelopeIndex < NUM_ENVELOPES) {
            int loopMode = getLoopMode(currentEnvelopeIndex);
            float loopBrightness = 0.f;
            if (loopMode == static_cast<int>(LoopMode::FORWARD))
                loopBrightness = 0.5f;
            else if (loopMode == static_cast<int>(LoopMode::REVERSE))
                loopBrightness = 0.75f;
            else if (loopMode == static_cast<int>(LoopMode::PING_PONG))
                loopBrightness = 1.f;
            lights[LOOP_1_LIGHT].setBrightness(loopBrightness);
            lights[INVERT_1_LIGHT].setBrightness(invertStates[currentEnvelopeIndex] ? 1.0f : 0.0f);
        }

        // Update envelope select button LEDs
        if (mode == EnvelopeMode::ADSR) {
            // In ADSR mode: show which stage is active
            // Button 1 = Attack, 2 = Decay, 3 = Sustain, 4 = Release
            float stageBrightness[NUM_ENVELOPES] = {0.0f, 0.0f, 0.0f, 0.0f};

            // Check all voices to find active stages
            for (int voice = 0; voice < MAX_POLY_CHANNELS; voice++) {
                shapetaker::dsp::EnvelopeGenerator::Stage stage = adsrVoices[voice].env.getCurrentStage();
                float envValue = adsrValues[voice];

                // Map stage to button (Attack=0, Decay=1, Sustain=2, Release=3)
                int buttonIndex = -1;
                if (stage == shapetaker::dsp::EnvelopeGenerator::ATTACK) {
                    buttonIndex = 0;
                } else if (stage == shapetaker::dsp::EnvelopeGenerator::DECAY) {
                    buttonIndex = 1;
                } else if (stage == shapetaker::dsp::EnvelopeGenerator::SUSTAIN) {
                    buttonIndex = 2;
                } else if (stage == shapetaker::dsp::EnvelopeGenerator::RELEASE) {
                    buttonIndex = 3;
                }

                // Update brightness for this stage (use maximum across all voices)
                if (buttonIndex >= 0) {
                    stageBrightness[buttonIndex] = std::max(stageBrightness[buttonIndex], envValue);
                }
            }

            // The button center shows activity only. Selection is rendered by
            // a separate steady outer ring in EvocationLaneIndicator.
            for (int i = 0; i < NUM_ENVELOPES; i++) {
                float brightness = clamp(stageBrightness[i], 0.0f, 1.0f) * 0.72f;
                lights[ENV_SELECT_1_LIGHT + i].setBrightness(brightness);
            }
        } else {
            // In Gesture mode: show envelope output intensity
            for (int i = 0; i < NUM_ENVELOPES; i++) {
                float maxVoltage = 0.0f;

                // Use internal playback state so LEDs track envelopes even if outputs aren't connected
                for (int c = 0; c < MAX_POLY_CHANNELS; c++) {
                    float voltage = playback[i].smoothedVoltage[c];
                    maxVoltage = std::max(maxVoltage, std::abs(voltage));
                }

                // Normalize against the selected lane's voltage span so 5 V
                // ranges still reach the same visual intensity as 10 V.
                float brightness = clamp(maxVoltage / outputVoltageMagnitude(i), 0.0f, 1.0f) * 0.72f;
                lights[ENV_SELECT_1_LIGHT + i].setBrightness(brightness);
            }
        }
    }
    
    void startRecording() {
        if (isRecording)
            return;
        if (recordingPending.load(std::memory_order_acquire))
            return;

        isRecording = true;
        recordingTime = 0.0f;
        bufferHasData = false;
        invalidateEnvelopeTable();
        recordingBuffer.clear();
        stopAllPlayback();
        firstSampleTime = -1.0f;
        recordedDuration = 2.0f;

        if (touchStripWidget) {
            touchStripWidget->resetForNewRecording();
        }
    }

    void stopRecording() {
        if (!isRecording)
            return;

        isRecording = false;

        if (!recordingBuffer.empty()) {
            normalizeEnvelopeTiming(recordingBuffer);
            float effectiveDuration = recordingTime;
            if (firstSampleTime >= 0.0f) {
                effectiveDuration -= firstSampleTime;
            }
            effectiveDuration = clamp(effectiveDuration, 1e-3f, maxRecordingTime);
            recordedDuration = effectiveDuration;
            recordingPending.store(true, std::memory_order_release);
        } else {
            bufferHasData = false;
            invalidateEnvelopeTable();
            recordedDuration = 2.0f;
        }

        firstSampleTime = -1.0f;
    }
    
    void updateRecording(float sampleTime) {
        recordingTime += sampleTime;
        
        // Stop recording if max time reached
        if (recordingTime >= maxRecordingTime) {
            stopRecording();
        }
    }
    
    void addEnvelopePoint(std::vector<EnvelopePoint>& points, float x, float y, float time) {
        EnvelopePoint point;
        point.x = clamp(x, 0.0f, 1.0f);
        point.y = clamp(y, 0.0f, 1.0f);
        point.time = clamp(time, 0.0f, 1.0f);
        points.push_back(point);
    }
    
    void addEnvelopeSample(float normalizedVoltage) {
        if (!isRecording) {
            return;
        }

        if (firstSampleTime < 0.0f) {
            firstSampleTime = recordingTime;
        }

        float effectiveTime = recordingTime - firstSampleTime;
        if (!std::isfinite(effectiveTime) || effectiveTime < 0.f) {
            effectiveTime = 0.f;
        }

        float normalizedTime = maxRecordingTime <= 0.f ? 0.f : clamp(effectiveTime / maxRecordingTime, 0.f, 1.f);

        if (!recordingBuffer.empty()) {
            float lastTime = recordingBuffer.back().time;
            if (normalizedTime <= lastTime + 1e-5f) {
                recordingBuffer.back().y = clamp(normalizedVoltage, 0.0f, 1.0f);
                recordingBuffer.back().x = recordingBuffer.back().time;
                return;
            }
        }

        addEnvelopePoint(recordingBuffer, normalizedTime, normalizedVoltage, normalizedTime);
    }

    void normalizeEnvelopeTiming(std::vector<EnvelopePoint>& points) {
        shapetaker::evocation::normalizeTiming(points);
    }

    bool trimGestureLeadingSilence() {
        if (mode != EnvelopeMode::GESTURE)
            return false;
        if (!bufferHasData || envelope.size() < 2)
            return false;

        // The gesture is stored normalized to the touch strip's 0-10 V range.
        // Two thresholds, not one: the higher starts a candidate onset and the
        // lower cancels it, so a noisy sample near 1 V cannot repeatedly start
        // and cancel the confirmation window.
        const float duration = std::max(recordedDuration, 1e-3f);
        const float* table = envelopeTableValid ? envelopeTable : nullptr;
        float firstTime = shapetaker::evocation::findLeadStartTime(
            envelope, table, ENVELOPE_TABLE_SIZE, duration,
            TRIM_LEAD_ACTIVITY_VOLTAGE / VOLTAGE_RANGE,
            TRIM_LEAD_HOLD_VOLTAGE / VOLTAGE_RANGE,
            TRIM_LEAD_CONFIRM_DURATION);
        if (firstTime < 0.f)
            return false;

        // A completed lead trim intentionally leaves its first active point at
        // MIN_POSITIVE_VALUE after a 0 V guard point. This minimum real-time
        // lead is what stops that guard interval (or a deliberate immediate
        // low-level onset) from being trimmed again on the next press.
        if (firstTime * duration < TRIM_LEAD_MIN_DURATION)
            return false;

        float remaining = shapetaker::evocation::trimLead(envelope, firstTime, MIN_POSITIVE_VALUE);
        if (remaining <= 0.f)
            return false;

        rebuildEnvelopeTable();
        recordedDuration = std::max(recordedDuration * remaining, 1e-3f);
        gestureEnvelopeBackup = envelope;
        gestureDurationBackup = recordedDuration;
        gestureBufferHasDataBackup = bufferHasData;
        gestureRevisionIsNewTake = false;
        ++gestureRevision;

        updateLastTouched("", "LEAD TRIMMED");
        return true;
    }

    bool trimGestureTrailingSilence(float threshold = VALUE_EPSILON) {
        if (mode != EnvelopeMode::GESTURE)
            return false;
        if (!bufferHasData || envelope.size() < 2)
            return false;

        // trimTail() refuses when the gesture already ends on its 0 V guard
        // point, which is what makes a second press report "no trim" instead
        // of shaving the guard off and claiming success.
        float kept = shapetaker::evocation::trimTail(envelope, threshold, MIN_POSITIVE_VALUE);
        if (kept <= 0.f)
            return false;

        rebuildEnvelopeTable();
        recordedDuration = std::max(recordedDuration * kept, 1e-3f);
        gestureEnvelopeBackup = envelope;
        gestureDurationBackup = recordedDuration;
        gestureBufferHasDataBackup = bufferHasData;
        gestureRevisionIsNewTake = false;
        ++gestureRevision;

        updateLastTouched("", "TAIL TRIMMED");
        return true;
    }

    
    void resetADSREngine() {
        for (int voice = 0; voice < MAX_POLY_CHANNELS; ++voice) {
            adsrVoices[voice].env.reset();
            adsrVoices[voice].prevStage = shapetaker::dsp::EnvelopeGenerator::IDLE;
            adsrTriggerPulses[voice] = dsp::PulseGenerator();
            adsrGateSignals[voice] = false;
            adsrTriggerOneShot[voice] = false;
            adsrRetriggerRequests[voice] = false;
            adsrValues[voice] = 0.f;
            adsrCompleted[voice] = false;
            adsrReleaseStartLevel[voice] = 0.f;
            adsrReleaseRawStartLevel[voice] = 0.f;
            adsrPhaseNormalized[voice] = 0.f;
        }
    }

    void sanitizeEnvelopePoints(std::vector<EnvelopePoint>& points) {
        shapetaker::evocation::sanitize(points);
    }

    static json_t* envelopePointsToJson(const std::vector<EnvelopePoint>& points) {
        json_t* arrayJ = json_array();
        for (const auto& point : points) {
            json_t* pointJ = json_object();
            json_object_set_new(pointJ, "x", json_real(point.x));
            json_object_set_new(pointJ, "y", json_real(point.y));
            json_object_set_new(pointJ, "time", json_real(point.time));
            json_array_append_new(arrayJ, pointJ);
        }
        return arrayJ;
    }

    void envelopePointsFromJson(json_t* arrayJ, std::vector<EnvelopePoint>& points) {
        points.clear();
        size_t i;
        json_t* pointJ;
        json_array_foreach(arrayJ, i, pointJ) {
            EnvelopePoint point = {};
            if (json_t* xJ = json_object_get(pointJ, "x")) point.x = json_real_value(xJ);
            if (json_t* yJ = json_object_get(pointJ, "y")) point.y = json_real_value(yJ);
            if (json_t* timeJ = json_object_get(pointJ, "time")) point.time = json_real_value(timeJ);
            points.push_back(point);
        }
        sanitizeEnvelopePoints(points);
    }


    int allocateTriggerVoice(int inputChannel, int totalChannels) {
        // Mono input always retriggers voice 0 (matches Fundamental module behavior).
        // Cycling was removed because it accumulated voices 0-N-1 simultaneously,
        // causing all notes to play at once when the voice index wrapped.
        if (totalChannels <= 1) {
            return 0;
        }
        return clamp(inputChannel, 0, MAX_POLY_CHANNELS - 1);
    }

    void triggerEnvelope(int channel, bool forceRestart = false,
                         bool restartActiveLoops = true) {
        if (!(bufferHasData || hasRecollectGesture())
            || channel < 0 || channel >= MAX_POLY_CHANNELS) return;

        // Get current output voltage to find smooth retrigger point
        float currentVoltage = 0.0f;
        bool wasActive = false;

        for (int i = 0; i < NUM_ENVELOPES; i++) {
            if (playback[i].active[channel] || playback[i].releaseActive[channel]) {
                wasActive = true;
                // Get the current envelope value from output 0
                if (i == 0) {
                    currentVoltage = outputVoltageToEnvelopeValue(
                        playback[i].smoothedVoltage[channel], i, invertStates[i]);
                }
            }
        }

        // If retriggering, find the closest phase point to current voltage to avoid clicks
        float startPhase = 0.0f;
        if (!forceRestart && wasActive && currentVoltage > VALUE_EPSILON) {
            // Find the earliest phase in the envelope that matches current voltage
            startPhase = findPhaseForVoltage(currentVoltage);
        }

        for (int i = 0; i < NUM_ENVELOPES; i++) {
            bool laneWasActive = playback[i].active[channel]
                || playback[i].releaseActive[channel];
            bool restartLane = shapetaker::evocation::shouldRestartGestureLane(
                restartActiveLoops, isLoopEnabled(i),
                playback[i].active[channel], playback[i].releaseActive[channel]);
            if (!restartLane) {
                continue;
            }

            float laneStartPhase = startPhase;
            if (isLoopEnabled(i)) {
                float loopStart = getLoopStartPoint(i);
                float loopEnd = getLoopEndPoint(i);
                int loopMode = getLoopMode(i);
                bool reverse = loopMode == static_cast<int>(LoopMode::REVERSE);
                if (forceRestart || laneStartPhase < loopStart || laneStartPhase > loopEnd) {
                    laneStartPhase = reverse ? loopEnd : loopStart;
                }
                playback[i].loopDirection[channel] = reverse ? -1.f : 1.f;
            } else {
                playback[i].loopDirection[channel] = 1.f;
            }
            playback[i].active[channel] = true;
            playback[i].phase[channel] = laneStartPhase;
            playback[i].eocPulse[channel] = dsp::PulseGenerator();
            playback[i].releaseActive[channel] = false;
            playback[i].releaseValue[channel] = 0.0f;
            playback[i].releaseTau[channel] = 0.0f;
            // Preserve the old all-lanes glide behavior in Restart mode. In
            // Keep-running mode, a newly launched idle lane should not inherit
            // a glide merely because a different loop lane stayed active.
            bool useRetriggerGlide = restartActiveLoops ? wasActive : laneWasActive;
            playback[i].retriggerGlideTime[channel] = useRetriggerGlide
                ? GESTURE_RETRIGGER_GLIDE_TIME : 0.0f;
        }
    }

    // Find the phase in the envelope that best matches the target voltage
    // This prevents clicks when retriggering
    float findPhaseForVoltage(float targetVoltage) {
        if (hasRecollectGesture()) {
            float bestPhase = 0.f;
            float bestDifference = std::numeric_limits<float>::max();
            for (int i = 0; i < shapetaker::EVOCATION_EXPANDER_TABLE_SIZE; ++i) {
                float phase = static_cast<float>(i)
                    / static_cast<float>(shapetaker::EVOCATION_EXPANDER_TABLE_SIZE - 1);
                float difference = std::fabs(recollectEnvelopeValue(phase) - targetVoltage);
                if (difference < bestDifference) {
                    bestDifference = difference;
                    bestPhase = phase;
                }
            }
            return bestPhase;
        }
        return shapetaker::evocation::findPhaseForValue(envelope, targetVoltage);
    }

    void stopEnvelope(int channel) {
        if (channel < 0 || channel >= MAX_POLY_CHANNELS) return;

        for (int i = 0; i < NUM_ENVELOPES; i++) {
            playback[i].resetVoice(channel);
        }
        adsrGateHeld[channel] = false;
        previousGateHigh[channel] = false;
        adsrTriggerOneShot[channel] = false;
        adsrRetriggerRequests[channel] = false;
        adsrGateSignals[channel] = false;
    }

    void startGestureRelease(int channel) {
        if (channel < 0 || channel >= MAX_POLY_CHANNELS)
            return;
        for (int i = 0; i < NUM_ENVELOPES; i++) {
            PlaybackState& pb = playback[i];
            if (!pb.active[channel])
                continue;
            pb.releaseActive[channel] = true;
            pb.releaseValue[channel] = pb.smoothedVoltage[channel];
            pb.releaseValue[channel] = clamp(pb.releaseValue[channel], -VOLTAGE_RANGE, VOLTAGE_RANGE);
            float releaseLevel = clamp(std::fabs(pb.releaseValue[channel]) /
                outputVoltageMagnitude(i), 0.0f, 1.0f);
            pb.releaseTau[channel] = GESTURE_RELEASE_MIN_TAU + releaseLevel * (GESTURE_RELEASE_MAX_TAU - GESTURE_RELEASE_MIN_TAU);
            pb.retriggerGlideTime[channel] = 0.0f;
            pb.phase[channel] = clamp(pb.phase[channel], 0.0f, 1.0f);
        }
    }

    void processADSRTriggers(bool manualTrigger, int detectedTriggerChannels, int detectedGateChannels) {
        if (!bufferHasData)
            return;

        // Reflect what's actually connected so processADSROutputs can
        // keep outputChannels ≥ inputChannels regardless of voice activity.
        currentTriggerChannels = detectedTriggerChannels;
        currentGateChannels = detectedGateChannels;

        // Manual trigger acts as a one-shot gate on every manual channel
        if (manualTrigger) {
            int totalManualChannels = std::max(1, std::max(detectedTriggerChannels, detectedGateChannels));
            for (int voice = 0; voice < totalManualChannels && voice < MAX_POLY_CHANNELS; ++voice) {
                adsrTriggerPulses[voice].trigger(ADSR_TRIGGER_PULSE_TIME);
                adsrGateSignals[voice] = false;
                adsrTriggerOneShot[voice] = true;
                adsrRetriggerRequests[voice] = true;
                adsrGateHeld[voice] = false;
            }
            currentTriggerChannels = std::max(currentTriggerChannels, totalManualChannels);
        }

        // Process trigger inputs
        for (int c = 0; c < detectedTriggerChannels; c++) {
            if (triggerInputTriggers[c].process(inputs[TRIGGER_INPUT].getPolyVoltage(c))) {
                int voice = allocateTriggerVoice(c, detectedTriggerChannels);
                stopEnvelope(voice);  // clear any stale state from the previous cycle
                adsrTriggerPulses[voice].trigger(ADSR_TRIGGER_PULSE_TIME);
                adsrGateSignals[voice] = false;
                adsrTriggerOneShot[voice] = true;
                adsrRetriggerRequests[voice] = true;
                adsrGateHeld[voice] = false;
                currentTriggerChannels = std::max(currentTriggerChannels, std::max(1, detectedTriggerChannels));
            }
        }

        for (int c = detectedTriggerChannels; c < MAX_POLY_CHANNELS; c++) {
            triggerInputTriggers[c].reset();
        }

        // Process gate inputs
        for (int c = 0; c < detectedGateChannels; c++) {
            bool gateHigh = inputs[GATE_INPUT].getPolyVoltage(c) >= GATE_THRESHOLD;
            int voice = (detectedGateChannels <= 1) ? 0 : clamp(c, 0, MAX_POLY_CHANNELS - 1);

            if (gateHigh && !previousGateHigh[c]) {
                adsrGateSignals[voice] = true;
                adsrTriggerOneShot[voice] = false;
                adsrRetriggerRequests[voice] = true;
                adsrGateHeld[voice] = true;
                adsrTriggerPulses[voice].trigger(ADSR_TRIGGER_PULSE_TIME);
                currentGateChannels = std::max(currentGateChannels, voice + 1);
            } else if (!gateHigh && previousGateHigh[c]) {
                adsrGateSignals[voice] = false;
                adsrTriggerOneShot[voice] = false;
                adsrGateHeld[voice] = false;
            } else if (gateHigh) {
                // Continuously enforce gate state if input is held high to prevent 
                // slightly delayed triggers from turning a held chord into a one-shot.
                adsrGateSignals[voice] = true;
                adsrTriggerOneShot[voice] = false;
                adsrGateHeld[voice] = true;
            }

            previousGateHigh[c] = gateHigh;
        }

        for (int c = detectedGateChannels; c < MAX_POLY_CHANNELS; c++) {
            previousGateHigh[c] = false;
            adsrGateSignals[c] = false;
            adsrGateHeld[c] = false;
        }

        if (detectedGateChannels == 0) {
            for (int voice = 0; voice < MAX_POLY_CHANNELS; ++voice) {
                adsrGateSignals[voice] = false;
                adsrGateHeld[voice] = false;
            }
        }
    }

    void processADSROutputs(const ProcessArgs& args) {
        float sampleTime = args.sampleTime;
        float sampleRate = args.sampleRate > 0.f ? args.sampleRate : (sampleTime > 0.f ? 1.f / sampleTime : 44100.f);

        bool anyLoopEnabled = false;
        for (int i = 0; i < NUM_ENVELOPES; ++i) {
            if (isLoopEnabled(i)) {
                anyLoopEnabled = true;
                break;
            }
        }

        if (adsrCoefsDirty) {
            applyADSRCoefs(sampleRate);
        }

        int inputChannels = std::max(currentTriggerChannels, currentGateChannels);
        int voiceLimit = 0;
        for (int voice = 0; voice < MAX_POLY_CHANNELS; ++voice) {
            bool possible = voice < inputChannels
                || isADSRVoiceActive(voice)
                || adsrGateSignals[voice]
                || adsrGateHeld[voice]
                || adsrTriggerOneShot[voice]
                || adsrRetriggerRequests[voice];
            if (possible) {
                voiceLimit = voice + 1;
            }
        }

        for (int voice = 0; voice < voiceLimit; ++voice) {
            bool pulseHigh = adsrTriggerPulses[voice].process(sampleTime);
            bool gateSignal = adsrGateSignals[voice] || adsrTriggerOneShot[voice] || pulseHigh;

            shapetaker::dsp::EnvelopeGenerator& env = adsrVoices[voice].env;
            if (adsrRetriggerRequests[voice]) {
                env.trigger();
                adsrRetriggerRequests[voice] = false;
            } else {
                env.gate(gateSignal);
            }

            float rawValue = env.process();
            auto stage = env.getCurrentStage();

            if (adsrTriggerOneShot[voice]) {
                bool releaseOneShot = false;
                float sustainLvl = clamp(adsrSustainLevel, 0.f, 1.f);
                switch (stage) {
                    case shapetaker::dsp::EnvelopeGenerator::DECAY:
                        if (rawValue <= sustainLvl + 1e-3f) {
                            releaseOneShot = true;
                        }
                        break;
                    case shapetaker::dsp::EnvelopeGenerator::SUSTAIN:
                    case shapetaker::dsp::EnvelopeGenerator::RELEASE:
                    case shapetaker::dsp::EnvelopeGenerator::IDLE:
                        releaseOneShot = true;
                        break;
                    default:
                        break;
                }
                if (releaseOneShot) {
                    adsrTriggerOneShot[voice] = false;
                }
            }

            if (stage == shapetaker::dsp::EnvelopeGenerator::RELEASE && adsrVoices[voice].prevStage != shapetaker::dsp::EnvelopeGenerator::RELEASE) {
                adsrReleaseStartLevel[voice] = std::max(adsrValues[voice], 1e-3f);
                adsrReleaseRawStartLevel[voice] = std::max(rawValue, 1e-3f);
            }
            if (stage == shapetaker::dsp::EnvelopeGenerator::IDLE) {
                adsrReleaseStartLevel[voice] = 0.f;
                adsrReleaseRawStartLevel[voice] = 0.f;
            }

            float shapedValue = rawValue;
            float sustain = clamp(adsrSustainLevel, 0.f, 1.f);
            switch (stage) {
                case shapetaker::dsp::EnvelopeGenerator::ATTACK: {
                    shapedValue = applyContourStage(rawValue, 0);
                    break;
                }
                case shapetaker::dsp::EnvelopeGenerator::DECAY: {
                    float denom = std::max(1.f - sustain, 1e-6f);
                    float t = (1.f - rawValue) / denom;
                    t = clamp(t, 0.f, 1.f);
                    float shaped = applyContourStage(t, 1);
                    shapedValue = 1.f - shaped * (1.f - sustain);
                    break;
                }
                case shapetaker::dsp::EnvelopeGenerator::SUSTAIN: {
                    shapedValue = sustain;
                    break;
                }
                case shapetaker::dsp::EnvelopeGenerator::RELEASE: {
                    float startLevel = std::max(adsrReleaseStartLevel[voice], 1e-3f);
                    float rawStartLevel = std::max(adsrReleaseRawStartLevel[voice], 1e-3f);
                    float t = (rawStartLevel - rawValue) / rawStartLevel;
                    t = clamp(t, 0.f, 1.f);
                    float shaped = applyContourStage(t, 3);
                    shapedValue = startLevel * (1.f - shaped);
                    break;
                }
                default:
                    break;
            }

            shapedValue = clamp(shapedValue, 0.f, 1.f);
            adsrValues[voice] = shapedValue;

            adsrCompleted[voice] = (adsrVoices[voice].prevStage != shapetaker::dsp::EnvelopeGenerator::IDLE && stage == shapetaker::dsp::EnvelopeGenerator::IDLE);
            adsrVoices[voice].prevStage = stage;

            if (anyLoopEnabled && adsrCompleted[voice] && !adsrGateSignals[voice]) {
                adsrTriggerPulses[voice].trigger(ADSR_TRIGGER_PULSE_TIME);
                adsrTriggerOneShot[voice] = true;
                adsrGateSignals[voice] = false;
                adsrRetriggerRequests[voice] = true;
                adsrGateHeld[voice] = false;
                adsrCompleted[voice] = false;
            }

            float attack = std::max(adsrAttackTime, 0.0f);
            float decay = std::max(adsrDecayTime, 0.0f);
            float releaseTime = std::max(adsrReleaseTime, 0.0f);
            float total = std::max(attack + decay + releaseTime, 1e-6f);
            float attackShare = attack / total;
            float decayShare = decay / total;
            float releaseShare = releaseTime / total;
            float phaseNorm = 0.f;

            switch (stage) {
                case shapetaker::dsp::EnvelopeGenerator::ATTACK: {
                    phaseNorm = attackShare * clamp(rawValue, 0.f, 1.f);
                    break;
                }
                case shapetaker::dsp::EnvelopeGenerator::DECAY: {
                    float denom = std::max(1.f - sustain, 1e-6f);
                    float t = (1.f - rawValue) / denom;
                    t = clamp(t, 0.f, 1.f);
                    phaseNorm = attackShare + t * decayShare;
                    break;
                }
                case shapetaker::dsp::EnvelopeGenerator::SUSTAIN: {
                    phaseNorm = attackShare + decayShare;
                    break;
                }
                case shapetaker::dsp::EnvelopeGenerator::RELEASE: {
                    float rawStartLevel = std::max(adsrReleaseRawStartLevel[voice], 1e-3f);
                    float t = (rawStartLevel > 1e-6f) ? (rawStartLevel - rawValue) / rawStartLevel : 1.f;
                    t = clamp(t, 0.f, 1.f);
                    phaseNorm = attackShare + decayShare + t * releaseShare;
                    break;
                }
                case shapetaker::dsp::EnvelopeGenerator::IDLE:
                default: {
                    phaseNorm = isADSRVoiceActive(voice) ? 1.f : 0.f;
                    break;
                }
            }

            adsrPhaseNormalized[voice] = clamp(phaseNorm, 0.f, 1.f);
        }

        // Anchor to the number of connected input channels so the downstream
        // cable always has a stable poly width.  When outputChannels shrinks
        // to 1 and a downstream poly VCA/mixer applies the single channel to
        // all audio channels, every old note bleeds through simultaneously.
        int outputChannels = std::max(inputChannels, 1);
        for (int v = 0; v < MAX_POLY_CHANNELS; ++v) {
            if (isADSRVoiceActive(v)) outputChannels = std::max(outputChannels, v + 1);
        }
        int outputVoiceLimit = std::max(outputChannels, voiceLimit);
        outputVoiceLimit = clamp(outputVoiceLimit, 1, MAX_POLY_CHANNELS);

        for (int outputIndex = 0; outputIndex < NUM_ENVELOPES; ++outputIndex) {
            PlaybackState& pb = playback[outputIndex];

            outputs[ENV_1_OUTPUT + outputIndex].setChannels(outputChannels);
            outputs[ENV_1_EOC_OUTPUT + outputIndex].setChannels(outputChannels);
            outputs[ENV_1_GATE_OUTPUT + outputIndex].setChannels(outputChannels);

            if (outputChannels == 1) {
                float envValue = 0.f;
                bool gateHigh = false;
                bool eocHigh = false;

                for (int voice = 0; voice < outputVoiceLimit; ++voice) {
                    float voiceEnv = clamp(adsrValues[voice], 0.f, 1.f);
                    bool voiceGate = isADSRVoiceActive(voice);
                    bool completed = adsrCompleted[voice];

                    if (completed) {
                        pb.eocPulse[voice].trigger(EOC_PULSE_TIME);
                    }
                    bool eocPulse = pb.eocPulse[voice].process(sampleTime);

                    envValue = std::max(envValue, voiceEnv);
                    gateHigh = gateHigh || voiceGate;
                    eocHigh = eocHigh || eocPulse;

                    pb.active[voice] = voiceGate;
                    pb.phase[voice] = adsrPhaseNormalized[voice];
                    pb.smoothedVoltage[voice] = envelopeValueToOutputVoltage(
                        voiceEnv, outputIndex, invertStates[outputIndex]);
                }

                for (int voice = outputVoiceLimit; voice < MAX_POLY_CHANNELS; ++voice) {
                    pb.active[voice] = false;
                    pb.phase[voice] = 0.f;
                    pb.smoothedVoltage[voice] = 0.f;
                    pb.eocPulse[voice].process(sampleTime);
                }

                float outputVoltage = envelopeValueToOutputVoltage(
                    envValue, outputIndex, invertStates[outputIndex]);

                outputs[ENV_1_OUTPUT + outputIndex].setVoltage(outputVoltage, 0);
                outputs[ENV_1_GATE_OUTPUT + outputIndex].setVoltage(gateHigh ? VOLTAGE_RANGE : 0.f, 0);
                outputs[ENV_1_EOC_OUTPUT + outputIndex].setVoltage(eocHigh ? VOLTAGE_RANGE : 0.f, 0);

                // Ensure higher channels remain silent
                for (int c = 1; c < outputChannels; ++c) {
                    outputs[ENV_1_OUTPUT + outputIndex].setVoltage(0.f, c);
                    outputs[ENV_1_GATE_OUTPUT + outputIndex].setVoltage(0.f, c);
                    outputs[ENV_1_EOC_OUTPUT + outputIndex].setVoltage(0.f, c);
                }
            } else {
                std::array<bool, MAX_POLY_CHANNELS> voiceUsed{};
                voiceUsed.fill(false);

                for (int c = 0; c < outputChannels; ++c) {
                    int voice = clamp(c, 0, MAX_POLY_CHANNELS - 1);
                    voiceUsed[voice] = true;

                    bool voiceActive = isADSRVoiceActive(voice);
                    float outputVoltage = 0.f;
                    if (!voiceActive) {
                        // Inactive voice: always 0V so it doesn't bleed through
                        // a downstream VCA (invert or bipolar mapping would
                        // otherwise produce a non-zero idle voltage here).
                        outputVoltage = 0.f;
                    } else {
                        float envValue = clamp(adsrValues[voice], 0.f, 1.f);
                        outputVoltage = envelopeValueToOutputVoltage(
                            envValue, outputIndex, invertStates[outputIndex]);
                    }

                    outputs[ENV_1_OUTPUT + outputIndex].setVoltage(outputVoltage, c);

                    outputs[ENV_1_GATE_OUTPUT + outputIndex].setVoltage(voiceActive ? VOLTAGE_RANGE : 0.f, c);

                    bool completed = adsrCompleted[voice];
                    if (completed) {
                        pb.eocPulse[voice].trigger(EOC_PULSE_TIME);
                    }
                    float eocVoltage = pb.eocPulse[voice].process(sampleTime) ? VOLTAGE_RANGE : 0.f;
                    outputs[ENV_1_EOC_OUTPUT + outputIndex].setVoltage(eocVoltage, c);

                    pb.active[voice] = voiceActive;
                    pb.phase[voice] = adsrPhaseNormalized[voice];
                    pb.smoothedVoltage[voice] = outputVoltage;
                }

                // Clear any voices that were not written this frame to keep state consistent
                for (int voice = 0; voice < MAX_POLY_CHANNELS; ++voice) {
                    if (!voiceUsed[voice]) {
                        pb.active[voice] = false;
                        pb.smoothedVoltage[voice] = 0.f;
                        pb.phase[voice] = 0.f;
                        pb.eocPulse[voice].process(sampleTime);
                    }
                }
            }
        }

        for (int voice = 0; voice < MAX_POLY_CHANNELS; ++voice) {
            adsrCompleted[voice] = false;
        }
    }
    
    void processPlayback(int outputIndex, float sampleTime) {
        PlaybackState& pb = playback[outputIndex];

        if (!(bufferHasData || hasRecollectGesture())) {
            outputs[ENV_1_OUTPUT + outputIndex].setChannels(0);
            outputs[ENV_1_EOC_OUTPUT + outputIndex].setChannels(0);
            outputs[ENV_1_GATE_OUTPUT + outputIndex].setChannels(0);
            return;
        }

        // Anchor output channel count to the number of connected input channels.
        // If outputChannels were allowed to shrink below inputChannels, a
        // downstream poly VCA would repeat the last channel to all audio
        // channels — causing every old note to sound simultaneously.
        int inputChannels = std::max(currentTriggerChannels, currentGateChannels);
        int outputChannels = std::max(inputChannels, getActiveVoiceChannels(outputIndex));
        if (outputChannels == 0) {
            outputChannels = 1;
        }

        // Set output channel counts to match input
        outputs[ENV_1_OUTPUT + outputIndex].setChannels(outputChannels);
        outputs[ENV_1_EOC_OUTPUT + outputIndex].setChannels(outputChannels);
        outputs[ENV_1_GATE_OUTPUT + outputIndex].setChannels(outputChannels);

        // Process each polyphonic channel
        for (int c = 0; c < outputChannels; c++) {
            // Process EOC pulse
            bool eocPulse = pb.eocPulse[c].process(sampleTime);
            outputs[ENV_1_EOC_OUTPUT + outputIndex].setVoltage(eocPulse ? VOLTAGE_RANGE : 0.0f, c);

            if (!pb.active[c]) {
                pb.samplePhase[c] = 0.0f;
                pb.smoothedVoltage[c] = 0.0f;
                pb.releaseActive[c] = false;
                pb.releaseValue[c] = 0.0f;
                pb.releaseTau[c] = 0.0f;
                pb.retriggerGlideTime[c] = 0.0f;
                outputs[ENV_1_OUTPUT + outputIndex].setVoltage(0.0f, c);
                outputs[ENV_1_GATE_OUTPUT + outputIndex].setVoltage(0.0f, c);
                continue;
            }

            bool gestureRelease = (mode == EnvelopeMode::GESTURE) && pb.releaseActive[c];

            if (gestureRelease) {
                const float releaseTau = pb.releaseTau[c] > 0.0f ? pb.releaseTau[c] : GESTURE_RELEASE_MIN_TAU;
                float decay = std::exp(-sampleTime / std::max(releaseTau, 1e-6f));
                pb.releaseValue[c] *= decay;
                if (std::fabs(pb.releaseValue[c]) <= 1e-3f) {
                    pb.releaseValue[c] = 0.0f;
                    pb.releaseActive[c] = false;
                    pb.active[c] = false;
                    pb.phase[c] = 0.0f;
                    pb.samplePhase[c] = 0.0f;
                    pb.smoothedVoltage[c] = 0.0f;
                    pb.releaseTau[c] = 0.0f;
                    pb.retriggerGlideTime[c] = 0.0f;
                    outputs[ENV_1_OUTPUT + outputIndex].setVoltage(0.0f, c);
                    outputs[ENV_1_GATE_OUTPUT + outputIndex].setVoltage(0.0f, c);
                    continue;
                }

                float targetVoltage = pb.releaseValue[c];
                float smoothingTau = 0.0003f;
                float alpha = smoothingTau <= 0.f ? 1.f : sampleTime / (smoothingTau + sampleTime);
                alpha = clamp(alpha, 0.f, 1.f);
                float previousVoltage = pb.smoothedVoltage[c];
                float outputVoltage = previousVoltage + (targetVoltage - previousVoltage) * alpha;
                pb.smoothedVoltage[c] = outputVoltage;
                outputs[ENV_1_OUTPUT + outputIndex].setVoltage(outputVoltage, c);
                outputs[ENV_1_GATE_OUTPUT + outputIndex].setVoltage(0.0f, c);
                continue;
            }

            float loopStart = getLoopStartPoint(outputIndex);
            float loopEnd = getLoopEndPoint(outputIndex);
            float loopSpan = std::max(loopEnd - loopStart, LOOP_POINT_MIN_SPAN);
            int loopMode = getLoopMode(outputIndex);
            bool useLoopWindow = mode == EnvelopeMode::GESTURE && isLoopEnabled(outputIndex);

            // If a loop boundary moved past a running playhead, re-enter at
            // the appropriate edge cleanly on the next sample.
            if (useLoopWindow && (pb.phase[c] < loopStart || pb.phase[c] > loopEnd)) {
                bool reverse = loopMode == static_cast<int>(LoopMode::REVERSE);
                pb.phase[c] = reverse ? loopEnd : loopStart;
                pb.loopDirection[c] = reverse ? -1.f : 1.f;
            }

            bool useClockFit = mode == EnvelopeMode::GESTURE && hasClockFitTiming(outputIndex);
            float speed = 1.f;
            float phaseIncrement = 0.f;
            if (useClockFit) {
                // A fitted duration describes the current playback region:
                // the full gesture for one-shot playback, or the selected
                // start/end window when LOOP is enabled.
                float fittedDuration = std::max(getClockFitDuration(outputIndex), CLOCK_PERIOD_MIN);
                float regionSpan = useLoopWindow ? loopSpan : 1.f;
                phaseIncrement = regionSpan * sampleTime / fittedDuration;
                speed = clamp(getRecordedDuration() * regionSpan / fittedDuration,
                    0.05f, ADSRSpeedParamQuantity::GESTURE_SPEED_MAX);
            } else {
                // Free Gesture mode: each output has individual speed.
                speed = params[SPEED_1_PARAM + outputIndex].getValue();
                if (inputs[SPEED_1_INPUT + outputIndex].isConnected()) {
                    float cv = inputs[SPEED_1_INPUT + outputIndex].getPolyVoltage(c);
                    speed *= rack::dsp::exp2_taylor5(cv * 0.2f); // ~1V/oct
                }
                speed = clamp(speed, 0.05f, ADSRSpeedParamQuantity::GESTURE_SPEED_MAX);
                speed = speedSmoothers[outputIndex][c].process(speed, sampleTime, 0.008f);
                phaseIncrement = speed * sampleTime / getRecordedDuration();
            }

            // Advance and constrain the playhead according to the selected
            // loop direction. Ping-Pong reflects at both edges and emits EOC
            // only after the complete forward-and-back cycle reaches start.
            if (useLoopWindow && loopMode == static_cast<int>(LoopMode::REVERSE)) {
                pb.loopDirection[c] = -1.f;
                pb.phase[c] -= phaseIncrement;
                if (pb.phase[c] < loopStart) {
                    pb.eocPulse[c].trigger(EOC_PULSE_TIME);
                    float wrapped = std::fmod(loopStart - pb.phase[c], loopSpan);
                    if (wrapped < 0.f)
                        wrapped += loopSpan;
                    pb.phase[c] = loopEnd - wrapped;
                }
            } else if (useLoopWindow && loopMode == static_cast<int>(LoopMode::PING_PONG)) {
                if (pb.loopDirection[c] == 0.f)
                    pb.loopDirection[c] = 1.f;
                pb.phase[c] += phaseIncrement * pb.loopDirection[c];
                bool completedCycle = false;
                int reflections = 0;
                while ((pb.phase[c] > loopEnd || pb.phase[c] < loopStart) && reflections < 256) {
                    if (pb.phase[c] > loopEnd) {
                        pb.phase[c] = loopEnd - (pb.phase[c] - loopEnd);
                        pb.loopDirection[c] = -1.f;
                    } else {
                        pb.phase[c] = loopStart + (loopStart - pb.phase[c]);
                        pb.loopDirection[c] = 1.f;
                        completedCycle = true;
                    }
                    ++reflections;
                }
                if (reflections >= 256) {
                    pb.phase[c] = loopStart;
                    pb.loopDirection[c] = 1.f;
                    completedCycle = true;
                }
                if (completedCycle)
                    pb.eocPulse[c].trigger(EOC_PULSE_TIME);
            } else {
                pb.loopDirection[c] = 1.f;
                pb.phase[c] += phaseIncrement;
                if (useLoopWindow && pb.phase[c] >= loopEnd) {
                    pb.eocPulse[c].trigger(EOC_PULSE_TIME);
                    float wrapped = std::fmod(pb.phase[c] - loopStart, loopSpan);
                    if (wrapped < 0.f)
                        wrapped += loopSpan;
                    pb.phase[c] = loopStart + wrapped;
                }
            }

            // Without looping, finish the one-shot at the end of the complete
            // gesture just as before.
            if (!useLoopWindow && pb.phase[c] >= 1.0f) {
                pb.eocPulse[c].trigger(EOC_PULSE_TIME);
                pb.active[c] = false;
                pb.releaseActive[c] = false;
                pb.releaseValue[c] = 0.0f;
                pb.releaseTau[c] = 0.0f;
                pb.retriggerGlideTime[c] = 0.0f;
                pb.samplePhase[c] = 0.0f;
                outputs[ENV_1_OUTPUT + outputIndex].setVoltage(0.0f, c);
                outputs[ENV_1_GATE_OUTPUT + outputIndex].setVoltage(0.0f, c);
                continue;
            }

            // Interpolate envelope value at current phase
            float samplePhase;
            float phaseOffset = 0.0f;

            // Gesture mode: apply phase offset for each output. Within a loop
            // window, one full phase rotation scans exactly that window.
            phaseOffset = phaseOffsets[outputIndex];
            if (inputs[PHASE_1_INPUT + outputIndex].isConnected()) {
                phaseOffset += inputs[PHASE_1_INPUT + outputIndex].getPolyVoltage(c) / VOLTAGE_RANGE;
            }
            phaseOffset = phaseSmoothers[outputIndex][c].process(phaseOffset, sampleTime, VALUE_EPSILON);

            if (useLoopWindow) {
                float relative = (pb.phase[c] - loopStart) + phaseOffset * loopSpan;
                if (loopMode == static_cast<int>(LoopMode::PING_PONG)) {
                    float pingPongSpan = loopSpan * 2.f;
                    relative -= std::floor(relative / pingPongSpan) * pingPongSpan;
                    if (relative > loopSpan)
                        relative = pingPongSpan - relative;
                } else {
                    relative -= std::floor(relative / loopSpan) * loopSpan;
                }
                samplePhase = loopStart + relative;
            } else {
                samplePhase = pb.phase[c] + phaseOffset;
                samplePhase -= std::floor(samplePhase);
                if (samplePhase < 0.f)
                    samplePhase += 1.f;
            }
            pb.samplePhase[c] = samplePhase;

            float envelopeValue = interpolateEnvelope(samplePhase);
            float targetVoltage = envelopeValueToOutputVoltage(
                envelopeValue, outputIndex, invertStates[outputIndex]);
            float outputVoltage = targetVoltage;

            if (mode == EnvelopeMode::GESTURE) {
                float speedFactor = std::max(speed, 0.1f);
                float smoothingTau = 0.0002f / std::max(speedFactor, 1.0f); // shorter tau for higher speeds
                smoothingTau = clamp(smoothingTau, 1e-5f, 0.0012f);
                if (pb.retriggerGlideTime[c] > 0.0f) {
                    smoothingTau = std::max(smoothingTau, GESTURE_RETRIGGER_GLIDE_TAU);
                    pb.retriggerGlideTime[c] = std::max(0.0f, pb.retriggerGlideTime[c] - sampleTime);
                }
                float alpha = smoothingTau <= 0.f ? 1.f : sampleTime / (smoothingTau + sampleTime);
                alpha = clamp(alpha, 0.f, 1.f);
                float previousVoltage = pb.smoothedVoltage[c];
                outputVoltage = previousVoltage + (targetVoltage - previousVoltage) * alpha;
                pb.smoothedVoltage[c] = outputVoltage;
            } else {
                pb.smoothedVoltage[c] = targetVoltage;
            }

            outputs[ENV_1_OUTPUT + outputIndex].setVoltage(outputVoltage, c);
            float gateVoltage = (pb.active[c] && mode == EnvelopeMode::GESTURE) ? VOLTAGE_RANGE : 0.0f;
            if (mode == EnvelopeMode::ADSR) {
                gateVoltage = pb.active[c] ? VOLTAGE_RANGE : 0.0f;
            }
            outputs[ENV_1_GATE_OUTPUT + outputIndex].setVoltage(gateVoltage, c);
        }
    }
    
    float interpolateEnvelope(float phase) {
        if (mode == EnvelopeMode::GESTURE && hasRecollectGesture()) {
            return clamp(recollectEnvelopeValue(phase), 0.f, 1.f);
        }
        if (!envelopeTableValid) {
            return interpolatePointList(phase, envelope);
        }

        phase = clamp(phase, 0.0f, 1.0f);
        float pos = phase * (float)(ENVELOPE_TABLE_SIZE - 1);
        int idx = clamp((int)pos, 0, ENVELOPE_TABLE_SIZE - 1);
        if (idx >= ENVELOPE_TABLE_SIZE - 1) {
            return envelopeTable[ENVELOPE_TABLE_SIZE - 1];
        }
        float frac = pos - (float)idx;
        return envelopeTable[idx] + (envelopeTable[idx + 1] - envelopeTable[idx]) * frac;
    }
    
    bool hasRecordedEnvelope() const {
        return (bufferHasData && !envelope.empty()) || hasRecollectGesture();
    }

    float getRecordedDuration() const {
        if (mode == EnvelopeMode::GESTURE && hasRecollectGesture()) {
            return recollectDuration();
        }
        return std::max(recordedDuration, 1e-3f);
    }

    float getPlaybackPhase(int index, int channel = 0) const {
        if (mode == EnvelopeMode::ADSR) {
            int voice = channel;
            if (voice < 0 || voice >= MAX_POLY_CHANNELS) {
                voice = -1;
                for (int v = 0; v < MAX_POLY_CHANNELS; ++v) {
                    if (isADSRVoiceActive(v)) {
                        voice = v;
                        break;
                    }
                }
                if (voice < 0)
                    voice = 0;
            }
            return clamp(adsrPhaseNormalized[voice], 0.0f, 1.0f);
        }
        if (index < 0 || index >= NUM_ENVELOPES || channel < 0 || channel >= MAX_POLY_CHANNELS)
            return 0.0f;
        return clamp(playback[index].phase[channel], 0.0f, 1.0f);
    }

    bool isPlaybackActive(int index, int channel = 0) const {
        if (mode == EnvelopeMode::ADSR) {
            if (channel >= 0 && channel < MAX_POLY_CHANNELS) {
                return isADSRVoiceActive(channel);
            }
            for (int v = 0; v < MAX_POLY_CHANNELS; ++v) {
                if (isADSRVoiceActive(v))
                    return true;
            }
            return false;
        }
        if (index < 0 || index >= NUM_ENVELOPES || channel < 0 || channel >= MAX_POLY_CHANNELS)
            return false;
        return playback[index].active[channel];
    }

    int getActiveVoiceChannels(int index) const {
        if (mode == EnvelopeMode::ADSR) {
            int activeVoices = 0;
            int highestVoice = -1;
            for (int v = 0; v < MAX_POLY_CHANNELS; ++v) {
                if (isADSRVoiceActive(v)) {
                    activeVoices++;
                    highestVoice = v;
                }
            }
            int expected = std::max(currentTriggerChannels, currentGateChannels);
            if (expected <= 1) {
                return (activeVoices > 0) ? 1 : 0;
            }
            if (activeVoices == 0) {
                return expected;
            }
            return std::max(expected, highestVoice + 1);
        }
        if (index < 0 || index >= NUM_ENVELOPES)
            return 0;
        int channels = 0;
        const PlaybackState& pb = playback[index];
        for (int c = 0; c < MAX_POLY_CHANNELS; c++) {
            if (pb.active[c]) {
                channels = c + 1;
            }
        }
        return channels;
    }

    float getEnvelopeDuration() {
        if (mode == EnvelopeMode::ADSR) {
            return adsrAttackTime + adsrDecayTime + adsrReleaseTime;
        }
        return getRecordedDuration();
    }

    bool isADSRVoiceActive(int voice) const {
        if (voice < 0 || voice >= MAX_POLY_CHANNELS) {
            return false;
        }
        return adsrGateSignals[voice] || adsrTriggerOneShot[voice] || adsrValues[voice] > 1e-3f;
    }

    // Generate ADSR envelope from current parameters
    void generateADSREnvelope() {
        if (envelope.capacity() < ENVELOPE_POINT_RESERVE) {
            envelope.reserve(ENVELOPE_POINT_RESERVE);
        }
        envelope.clear();

        float totalTime = adsrAttackTime + adsrDecayTime + adsrReleaseTime;
        if (totalTime < 0.001f) totalTime = 0.001f;

        // Attack phase
        constexpr float pointsPerSecond = 60.0f;
        int attackPoints = std::min(384, std::max(2, (int)(adsrAttackTime * pointsPerSecond))); // points per second
        for (int i = 0; i < attackPoints; i++) {
            float t = (float)i / (attackPoints - 1);
            float curved = applyContourStage(t, 0);
            float time = (adsrAttackTime * t) / totalTime;
            envelope.push_back({time, curved, time});
        }

        // Decay phase
        float decayStart = adsrAttackTime / totalTime;
        int decayPoints = std::min(256, std::max(2, (int)(adsrDecayTime * pointsPerSecond)));
        float clampedSustain = clamp(adsrSustainLevel, 0.0f, 1.0f);
        for (int i = 0; i < decayPoints; i++) {
            float t = (float)i / (decayPoints - 1);
            float curved = applyContourStage(t, 1);
            float level = 1.0f - curved * (1.0f - clampedSustain);
            float time = decayStart + (adsrDecayTime * t) / totalTime;
            envelope.push_back({time, level, time});
        }

        // Sustain point (will hold here during gate)
        float sustainStart = (adsrAttackTime + adsrDecayTime) / totalTime;
        envelope.push_back({sustainStart, clampedSustain, sustainStart});

        // Release phase (from sustain level to 0)
        float releaseStart = sustainStart;
        int releasePoints = std::min(384, std::max(2, (int)(adsrReleaseTime * pointsPerSecond)));
        for (int i = 1; i < releasePoints; i++) {
            float t = (float)i / (releasePoints - 1);
            float curved = applyContourStage(t, 3);
            float level = clampedSustain * (1.0f - curved);
            float time = releaseStart + (adsrReleaseTime * t) / totalTime;
            envelope.push_back({time, level, time});
        }

        bufferHasData = true;
        recordedDuration = totalTime;
        rebuildEnvelopeTable();
    }

    static int wrapIndex(int current, int delta, int maxCount) {
        if (maxCount <= 0)
            return 0;
        int next = current + delta;
        next %= maxCount;
        if (next < 0) {
            next += maxCount;
        }
        return next;
    }

    void setCurrentEnvelopeIndex(int index) {
        if (NUM_ENVELOPES <= 0) {
            currentEnvelopeIndex = 0;
            return;
        }
        int normalized = index % NUM_ENVELOPES;
        if (normalized < 0) {
            normalized += NUM_ENVELOPES;
        }
        currentEnvelopeIndex = normalized;
    }

    void setCurrentParameterIndex(int index) {
        if (NUM_EDIT_PARAMS <= 0) {
            currentParameterIndex = 0;
            return;
        }
        int normalized = index % NUM_EDIT_PARAMS;
        if (normalized < 0) {
            normalized += NUM_EDIT_PARAMS;
        }
        currentParameterIndex = normalized;
    }

    void advanceEnvelopeSelection(int delta = 1) {
        currentEnvelopeIndex = wrapIndex(currentEnvelopeIndex, delta, NUM_ENVELOPES);
        onEnvelopeSelectionChanged();
    }

    void advanceParameterSelection(int delta = 1) {
        currentParameterIndex = wrapIndex(currentParameterIndex, delta, NUM_EDIT_PARAMS);
    }

    void onEnvelopeSelectionChanged(bool flash = true) {
        currentEnvelopeIndex = clamp(currentEnvelopeIndex, 0, NUM_ENVELOPES - 1);

        if (mode == EnvelopeMode::ADSR) {
            // ADSR mode: sync knob to ADSR parameter values
            float knobValue = adsrStageNormalized(currentEnvelopeIndex) * Evocation::ADSR_SPEED_RANGE;
            params[ENV_SPEED_PARAM].setValue(knobValue);
            envSpeedControlCache = knobValue;

            // Sync phase knob to ADSR contour
            float contour = clampADSRContour(adsrStageContour(currentEnvelopeIndex));
            params[ENV_PHASE_PARAM].setValue(contour);
            envPhaseControlCache = contour;
        } else {
            // Gesture mode: sync from SPEED_1-4 params
            float speed = params[SPEED_1_PARAM + currentEnvelopeIndex].getValue();
            params[ENV_SPEED_PARAM].setValue(speed);
            envSpeedControlCache = speed;
            float phase = phaseOffsets[currentEnvelopeIndex];
            params[ENV_PHASE_PARAM].setValue(phase);
            envPhaseControlCache = phase;
        }

        // Update loop and invert switch states to reflect current envelope
        float loopButtonState = isLoopEnabled(currentEnvelopeIndex) ? 1.f : 0.f;
        params[LOOP_1_PARAM].setValue(loopButtonState);
        loopButtonControlCache = loopButtonState;
        params[INVERT_1_PARAM].setValue(invertStates[currentEnvelopeIndex] ? 1.0f : 0.0f);

        if (flash)
            selectionFlashTimer = SELECTION_FLASH_TIME;
    }

    void switchToGestureMode() {
        params[GESTURE_MODE_PARAM].setValue(0.f);
        if (mode == EnvelopeMode::GESTURE)
            return;
        if (isRecording) {
            stopRecording();
        }
        mode = EnvelopeMode::GESTURE;
        for (int c = 0; c < MAX_POLY_CHANNELS; c++) {
            adsrGateHeld[c] = false;
            previousGateHigh[c] = false;
        }
        if (gestureBufferHasDataBackup && !gestureEnvelopeBackup.empty()) {
            envelope = gestureEnvelopeBackup;
            recordedDuration = gestureDurationBackup;
            bufferHasData = true;
            rebuildEnvelopeTable();
        } else {
            bufferHasData = false;
            envelope.clear();
            invalidateEnvelopeTable();
            recordedDuration = 2.0f;
        }
        stopAllPlayback();
        onEnvelopeSelectionChanged(false);
    }

    void switchToADSRMode() {
        params[GESTURE_MODE_PARAM].setValue(1.f);
        if (mode == EnvelopeMode::ADSR)
            return;
        if (isRecording) {
            stopRecording();
        }
        gestureEnvelopeBackup = envelope;
        gestureDurationBackup = recordedDuration;
        gestureBufferHasDataBackup = bufferHasData;
        mode = EnvelopeMode::ADSR;
        adsrCoefsDirty = true;
        markAllContoursDirty();
        for (int c = 0; c < MAX_POLY_CHANNELS; c++) {
            adsrGateHeld[c] = false;
            previousGateHigh[c] = false;
        }
        generateADSREnvelope();
        onEnvelopeSelectionChanged(false);
        stopAllPlayback();
    }

    void syncSharedOledThemeOverride() {
        int revision = shapetaker::ui::ThemeManager::DisplayTheme::getSharedThemeRevision();
        if (sharedOledThemeRevisionSeen != revision) {
            useSharedOledTheme = true;
            sharedOledThemeRevisionSeen = revision;
        }
    }

    int getEffectiveOledTheme() {
        syncSharedOledThemeOverride();
        return useSharedOledTheme
            ? shapetaker::ui::ThemeManager::DisplayTheme::getSharedThemeIndex()
            : clamp(oledTheme, 0, shapetaker::ui::ThemeManager::DisplayTheme::THEME_COUNT - 1);
    }

    void selectEnvelope(int index, bool flash = true) {
        setCurrentEnvelopeIndex(index);
        onEnvelopeSelectionChanged(flash);
    }

    bool isSelectionFlashActive() const {
        return selectionFlashTimer > 0.f;
    }

    void updateLastTouched(const std::string& paramName, const std::string& paramValue) {
        lastTouched.name = paramName;
        lastTouched.value = paramValue;
        lastTouched.timer = PARAM_DISPLAY_TIME;
        lastTouched.hasParam = true;
        selectionFlashTimer = 0.f; // Clear envelope selection flash immediately
    }

    int getCurrentEnvelopeIndex() const {
        return clamp(currentEnvelopeIndex, 0, NUM_ENVELOPES - 1);
    }


    bool isAnyPlaybackActive() {
        if (mode == EnvelopeMode::ADSR) {
            for (int v = 0; v < MAX_POLY_CHANNELS; ++v) {
                if (isADSRVoiceActive(v))
                    return true;
            }
            return false;
        }
        for (int i = 0; i < NUM_ENVELOPES; i++) {
            for (int c = 0; c < MAX_POLY_CHANNELS; c++) {
                if (playback[i].active[c]) return true;
            }
        }
        return false;
    }

    void stopAllPlayback() {
        for (int i = 0; i < NUM_ENVELOPES; i++) {
            for (int c = 0; c < MAX_POLY_CHANNELS; c++) {
                playback[i].resetVoice(c);
            }
        }
        for (int c = 0; c < MAX_POLY_CHANNELS; c++) {
            adsrGateHeld[c] = false;
            previousGateHigh[c] = false;
        }
        if (touchStripWidget) {
            touchStripWidget->clearPulses();
        }
        resetADSREngine();
    }
    
    // Save/Load state
    json_t* dataToJson() override {
        json_t* rootJ = json_object();

        json_object_set_new(rootJ, "bufferHasData", json_boolean(bufferHasData));
        json_object_set_new(rootJ, "mode", json_integer((int)mode));

        // Save ADSR parameters
        json_object_set_new(rootJ, "adsrAttackTime", json_real(adsrAttackTime));
        json_object_set_new(rootJ, "adsrDecayTime", json_real(adsrDecayTime));
        json_object_set_new(rootJ, "adsrSustainLevel", json_real(adsrSustainLevel));
        json_object_set_new(rootJ, "adsrReleaseTime", json_real(adsrReleaseTime));
        json_object_set_new(rootJ, "adsrAttackContour", json_real(adsrAttackContour));
        json_object_set_new(rootJ, "adsrDecayContour", json_real(adsrDecayContour));
        json_object_set_new(rootJ, "adsrSustainContour", json_real(adsrSustainContour));
        json_object_set_new(rootJ, "adsrReleaseContour", json_real(adsrReleaseContour));

        // Keep the legacy boolean array so patches remain usable in older
        // builds, and save the full directional mode for current builds.
        json_t* loopStatesJ = json_array();
        json_t* loopModesJ = json_array();
        for (int i = 0; i < NUM_ENVELOPES; i++) {
            json_array_append_new(loopStatesJ, json_boolean(isLoopEnabled(i)));
            json_array_append_new(loopModesJ, json_integer(getLoopMode(i)));
        }
        json_object_set_new(rootJ, "loopStates", loopStatesJ);
        json_object_set_new(rootJ, "loopModes", loopModesJ);
        json_object_set_new(rootJ, "restartActiveGestureLoops",
            json_boolean(getRestartActiveGestureLoops()));

        // Save invert states
        json_t* invertStatesJ = json_array();
        for (int i = 0; i < NUM_ENVELOPES; i++) {
            json_array_append_new(invertStatesJ, json_boolean(invertStates[i]));
        }
        json_object_set_new(rootJ, "invertStates", invertStatesJ);

        // Save per-envelope output voltage mapping.
        json_t* outputVoltageRangesJ = json_array();
        json_t* normalizeOutputPeaksJ = json_array();
        for (int i = 0; i < NUM_ENVELOPES; ++i) {
            json_array_append_new(outputVoltageRangesJ,
                json_integer(getOutputVoltageRange(i)));
            json_array_append_new(normalizeOutputPeaksJ,
                json_boolean(getNormalizeOutputPeak(i)));
        }
        json_object_set_new(rootJ, "outputVoltageRanges", outputVoltageRangesJ);
        json_object_set_new(rootJ, "normalizeOutputPeaks", normalizeOutputPeaksJ);

        json_t* loopStartPointsJ = json_array();
        json_t* loopEndPointsJ = json_array();
        json_t* clockFitModesJ = json_array();
        for (int i = 0; i < NUM_ENVELOPES; ++i) {
            json_array_append_new(loopStartPointsJ, json_real(getLoopStartPoint(i)));
            json_array_append_new(loopEndPointsJ, json_real(getLoopEndPoint(i)));
            json_array_append_new(clockFitModesJ, json_integer(getClockFitMode(i)));
        }
        json_object_set_new(rootJ, "loopStartPoints", loopStartPointsJ);
        json_object_set_new(rootJ, "loopEndPoints", loopEndPointsJ);
        json_object_set_new(rootJ, "clockFitModes", clockFitModesJ);

        // Save envelope data
        if (bufferHasData && !envelope.empty()) {
            json_object_set_new(rootJ, "envelope", envelopePointsToJson(envelope));
        }

        json_t* phaseOffsetsJ = json_array();
        for (int i = 0; i < NUM_ENVELOPES; i++) {
            json_array_append_new(phaseOffsetsJ, json_real(phaseOffsets[i]));
        }
        json_object_set_new(rootJ, "phaseOffsets", phaseOffsetsJ);

        json_object_set_new(rootJ, "recordedDuration", json_real(recordedDuration));
        json_object_set_new(rootJ, "currentEnvelopeIndex", json_integer(currentEnvelopeIndex));
        json_object_set_new(rootJ, "currentParameterIndex", json_integer(currentParameterIndex));
        json_object_set_new(rootJ, "gestureBufferHasDataBackup", json_boolean(gestureBufferHasDataBackup));
        json_object_set_new(rootJ, "gestureDurationBackup", json_real(gestureDurationBackup));
        if (gestureBufferHasDataBackup && !gestureEnvelopeBackup.empty()) {
            json_object_set_new(rootJ, "gestureEnvelopeBackup", envelopePointsToJson(gestureEnvelopeBackup));
        }

        json_object_set_new(rootJ, "adsrPhaseQuantize", json_boolean(adsrPhaseQuantize));
        int effectiveTheme = getEffectiveOledTheme();
        json_object_set_new(rootJ, "oledTheme", json_integer(effectiveTheme));
        json_object_set_new(rootJ, "localOledTheme", json_integer(clamp(oledTheme, 0, 3)));
        json_object_set_new(rootJ, "useSharedOledTheme", json_boolean(useSharedOledTheme));

        return rootJ;
    }

    void dataFromJson(json_t* rootJ) override {
        json_t* bufferHasDataJ = json_object_get(rootJ, "bufferHasData");
        if (bufferHasDataJ) bufferHasData = json_boolean_value(bufferHasDataJ);

        json_t* modeJ = json_object_get(rootJ, "mode");
        if (modeJ) {
            int modeValue = clamp((int)json_integer_value(modeJ), 0, 1);
            mode = (EnvelopeMode)modeValue;
        }

        // Load ADSR parameters
        json_t* adsrAttackTimeJ = json_object_get(rootJ, "adsrAttackTime");
        if (adsrAttackTimeJ) adsrAttackTime = json_real_value(adsrAttackTimeJ);

        json_t* adsrDecayTimeJ = json_object_get(rootJ, "adsrDecayTime");
        if (adsrDecayTimeJ) adsrDecayTime = json_real_value(adsrDecayTimeJ);

        json_t* adsrSustainLevelJ = json_object_get(rootJ, "adsrSustainLevel");
        if (adsrSustainLevelJ) adsrSustainLevel = json_real_value(adsrSustainLevelJ);

        json_t* adsrReleaseTimeJ = json_object_get(rootJ, "adsrReleaseTime");
        if (adsrReleaseTimeJ) adsrReleaseTime = json_real_value(adsrReleaseTimeJ);

        adsrAttackTime = clamp(adsrAttackTime, ADSR_TIME_MIN, ADSR_TIME_MAX);
        adsrDecayTime = clamp(adsrDecayTime, ADSR_TIME_MIN, ADSR_DECAY_TIME_MAX);
        adsrReleaseTime = clamp(adsrReleaseTime, ADSR_TIME_MIN, ADSR_TIME_MAX);
        adsrSustainLevel = clamp(adsrSustainLevel, 0.0f, 1.0f);

        json_t* adsrAttackContourJ = json_object_get(rootJ, "adsrAttackContour");
        if (adsrAttackContourJ) adsrAttackContour = json_real_value(adsrAttackContourJ);

        json_t* adsrDecayContourJ = json_object_get(rootJ, "adsrDecayContour");
        if (adsrDecayContourJ) adsrDecayContour = json_real_value(adsrDecayContourJ);

        json_t* adsrSustainContourJ = json_object_get(rootJ, "adsrSustainContour");
        if (adsrSustainContourJ) adsrSustainContour = json_real_value(adsrSustainContourJ);

        json_t* adsrReleaseContourJ = json_object_get(rootJ, "adsrReleaseContour");
        if (adsrReleaseContourJ) adsrReleaseContour = json_real_value(adsrReleaseContourJ);

        adsrAttackContour = clampADSRContour(adsrAttackContour);
        adsrDecayContour = clampADSRContour(adsrDecayContour);
        adsrSustainContour = clampADSRContour(adsrSustainContour);
        adsrReleaseContour = clampADSRContour(adsrReleaseContour);
        adsrCoefsDirty = true;
        markAllContoursDirty();

        // Legacy patches stored only Off/On; map On to Forward. A full mode
        // array, when present, overrides that migration.
        for (int i = 0; i < NUM_ENVELOPES; ++i)
            setLoopMode(i, static_cast<int>(LoopMode::OFF));
        json_t* loopStatesJ = json_object_get(rootJ, "loopStates");
        if (loopStatesJ) {
            size_t n = json_array_size(loopStatesJ);
            n = std::min(n, (size_t)NUM_ENVELOPES);
            for (size_t i = 0; i < n; i++) {
                json_t* loopJ = json_array_get(loopStatesJ, i);
                if (loopJ && json_boolean_value(loopJ))
                    setLoopMode((int)i, static_cast<int>(LoopMode::FORWARD));
            }
        }
        json_t* loopModesJ = json_object_get(rootJ, "loopModes");
        if (loopModesJ) {
            size_t n = std::min(json_array_size(loopModesJ), (size_t)NUM_ENVELOPES);
            for (size_t i = 0; i < n; ++i) {
                if (json_t* loopModeJ = json_array_get(loopModesJ, i))
                    setLoopMode((int)i, (int)json_integer_value(loopModeJ));
            }
        }

        // Patches saved before this option existed retain the historical
        // restart-on-every-trigger behavior.
        setRestartActiveGestureLoops(true);
        if (json_t* restartLoopsJ = json_object_get(rootJ, "restartActiveGestureLoops")) {
            setRestartActiveGestureLoops(json_is_true(restartLoopsJ));
        }

        // Load invert states
        json_t* invertStatesJ = json_object_get(rootJ, "invertStates");
        if (invertStatesJ) {
            size_t n = json_array_size(invertStatesJ);
            n = std::min(n, (size_t)4);
            for (size_t i = 0; i < n; i++) {
                json_t* invertJ = json_array_get(invertStatesJ, i);
                if (invertJ) invertStates[(int)i] = json_boolean_value(invertJ);
            }
        }

        json_t* outputVoltageRangesJ = json_object_get(rootJ, "outputVoltageRanges");
        if (outputVoltageRangesJ) {
            size_t n = std::min(json_array_size(outputVoltageRangesJ), (size_t)NUM_ENVELOPES);
            for (size_t i = 0; i < n; ++i) {
                if (json_t* rangeJ = json_array_get(outputVoltageRangesJ, i)) {
                    setOutputVoltageRange((int)i, (int)json_integer_value(rangeJ));
                }
            }
        }

        json_t* normalizeOutputPeaksJ = json_object_get(rootJ, "normalizeOutputPeaks");
        if (normalizeOutputPeaksJ) {
            size_t n = std::min(json_array_size(normalizeOutputPeaksJ), (size_t)NUM_ENVELOPES);
            for (size_t i = 0; i < n; ++i) {
                if (json_t* normalizeJ = json_array_get(normalizeOutputPeaksJ, i)) {
                    setNormalizeOutputPeak((int)i, json_boolean_value(normalizeJ));
                }
            }
        }

        json_t* loopStartPointsJ = json_object_get(rootJ, "loopStartPoints");
        json_t* loopEndPointsJ = json_object_get(rootJ, "loopEndPoints");
        for (int i = 0; i < NUM_ENVELOPES; ++i) {
            float start = 0.f;
            float end = 1.f;
            if (loopStartPointsJ && (size_t)i < json_array_size(loopStartPointsJ)) {
                if (json_t* startJ = json_array_get(loopStartPointsJ, (size_t)i))
                    start = (float)json_real_value(startJ);
            }
            if (loopEndPointsJ && (size_t)i < json_array_size(loopEndPointsJ)) {
                if (json_t* endJ = json_array_get(loopEndPointsJ, (size_t)i))
                    end = (float)json_real_value(endJ);
            }
            loopStartPoints[i].store(0.f, std::memory_order_relaxed);
            loopEndPoints[i].store(1.f, std::memory_order_relaxed);
            setLoopStartPoint(i, start);
            setLoopEndPoint(i, end);
        }

        json_t* clockFitModesJ = json_object_get(rootJ, "clockFitModes");
        if (clockFitModesJ) {
            size_t n = std::min(json_array_size(clockFitModesJ), (size_t)NUM_ENVELOPES);
            for (size_t i = 0; i < n; ++i) {
                if (json_t* fitJ = json_array_get(clockFitModesJ, i))
                    setClockFitMode((int)i, (int)json_integer_value(fitJ));
            }
        }
        json_t* phaseOffsetsJ = json_object_get(rootJ, "phaseOffsets");
        if (phaseOffsetsJ) {
            size_t n = json_array_size(phaseOffsetsJ);
            n = std::min(n, (size_t)4);
            for (size_t i = 0; i < n; i++) {
                json_t* phaseJ = json_array_get(phaseOffsetsJ, i);
                if (phaseJ) phaseOffsets[(int)i] = clamp((float)json_real_value(phaseJ), 0.f, 1.f);
            }
        }
        
        // Load envelope data
        json_t* envelopeJ = json_object_get(rootJ, "envelope");
        if (envelopeJ) {
            envelopePointsFromJson(envelopeJ, envelope);
            bufferHasData = bufferHasData && !envelope.empty();
            if (bufferHasData) {
                rebuildEnvelopeTable();
            } else {
                invalidateEnvelopeTable();
            }
        }

        json_t* gestureBufferHasDataBackupJ = json_object_get(rootJ, "gestureBufferHasDataBackup");
        if (gestureBufferHasDataBackupJ) gestureBufferHasDataBackup = json_boolean_value(gestureBufferHasDataBackupJ);

        json_t* gestureDurationBackupJ = json_object_get(rootJ, "gestureDurationBackup");
        if (gestureDurationBackupJ) gestureDurationBackup = json_real_value(gestureDurationBackupJ);

        json_t* gestureBackupJ = json_object_get(rootJ, "gestureEnvelopeBackup");
        bool gestureBackupLoaded = false;
        if (gestureBackupJ) {
            envelopePointsFromJson(gestureBackupJ, gestureEnvelopeBackup);
            gestureBufferHasDataBackup = gestureBufferHasDataBackup && !gestureEnvelopeBackup.empty();
            gestureBackupLoaded = true;
        }

        json_t* quantizeJ = json_object_get(rootJ, "adsrPhaseQuantize");
        if (quantizeJ) {
            adsrPhaseQuantize = json_boolean_value(quantizeJ);
        }
        json_t* oledThemeJ = json_object_get(rootJ, "oledTheme");
        if (oledThemeJ) {
            oledTheme = clamp((int)json_integer_value(oledThemeJ), 0, 3);
        }
        if (json_t* localOledThemeJ = json_object_get(rootJ, "localOledTheme")) {
            oledTheme = clamp((int)json_integer_value(localOledThemeJ), 0, 3);
        }
        if (json_t* useSharedJ = json_object_get(rootJ, "useSharedOledTheme")) {
            useSharedOledTheme = json_is_true(useSharedJ);
        } else {
            useSharedOledTheme = true;
        }
        sharedOledThemeRevisionSeen = shapetaker::ui::ThemeManager::DisplayTheme::getSharedThemeRevision();

        json_t* durationJ = json_object_get(rootJ, "recordedDuration");
        if (durationJ) {
            recordedDuration = clamp((float)json_real_value(durationJ), 1e-3f, maxRecordingTime);
        }

        if (!gestureBackupLoaded && mode == EnvelopeMode::GESTURE) {
            gestureEnvelopeBackup = envelope;
            gestureDurationBackup = recordedDuration;
            gestureBufferHasDataBackup = bufferHasData;
        }

        json_t* currentEnvelopeIndexJ = json_object_get(rootJ, "currentEnvelopeIndex");
        if (currentEnvelopeIndexJ) {
            setCurrentEnvelopeIndex((int)json_integer_value(currentEnvelopeIndexJ));
        }

        // Regenerate ADSR envelope if in ADSR mode
        if (mode == EnvelopeMode::ADSR) {
            generateADSREnvelope();
        } else if (bufferHasData && !envelope.empty()) {
            rebuildEnvelopeTable();
        } else {
            invalidateEnvelopeTable();
        }

        json_t* currentParameterIndexJ = json_object_get(rootJ, "currentParameterIndex");
        if (currentParameterIndexJ) {
            setCurrentParameterIndex((int)json_integer_value(currentParameterIndexJ));
        }

        for (int i = 0; i < NUM_ENVELOPES; ++i) {
            for (int c = 0; c < MAX_POLY_CHANNELS; ++c) {
                speedSmoothers[i][c].reset(params[SPEED_1_PARAM + i].getValue());
                phaseSmoothers[i][c].reset(phaseOffsets[i]);
            }
        }

        onEnvelopeSelectionChanged(false);
        params[GESTURE_MODE_PARAM].setValue(
            mode == EnvelopeMode::ADSR ? 1.f : 0.f);
    }

    void onReset() override {
        Module::onReset();
        mode = EnvelopeMode::GESTURE;
        envelope.clear();
        recordingBuffer.clear();
        gestureEnvelopeBackup.clear();
        bufferHasData = false;
        gestureBufferHasDataBackup = false;
        isRecording = false;
        recordingPending.store(false, std::memory_order_release);
        invalidateEnvelopeTable();
        adsrCoefsDirty = true;
        adsrDisplayDirty = false;
        adsrDisplayRebuildCooldown = 0;
        markAllContoursDirty();
        recordingTime = 0.f;
        firstSampleTime = -1.f;
        recordedDuration = 2.0f;
        gestureDurationBackup = 2.0f;
        currentTriggerChannels = 0;
        currentGateChannels = 0;
        lastTouched = LastTouchedParam();
        trimLeadLightPulse = dsp::PulseGenerator();
        trimTailLightPulse = dsp::PulseGenerator();
        triggerTrigger.reset();
        clockInputTrigger.reset();
        clockPeriod = 0.5f;
        clockTimeSinceEdge = 0.f;
        clockEdgeDebounceRemaining = 0.f;
        clockMeasurementPeriodSum = 0.f;
        clockMeasurementEdges = 0;
        clockSawFirstEdge = false;
        clockPeriodValid = false;
        trimLeadButtonTrigger.reset();
        trimTailButtonTrigger.reset();
        envelopeAdvanceButtonLatch = false;
        parameterAdvanceButtonLatch = false;
        adsrAttackTime = ADSR_TIME_MIN;
        adsrDecayTime = 0.5f;
        adsrSustainLevel = 0.5f;
        adsrReleaseTime = 2.0f;
        adsrAttackContour = 0.5f;
        adsrDecayContour = 0.5f;
        adsrSustainContour = 0.5f;
        adsrReleaseContour = 0.5f;
        setRestartActiveGestureLoops(true);
        for (int i = 0; i < NUM_ENVELOPES; ++i) {
            setLoopMode(i, static_cast<int>(LoopMode::OFF));
            invertStates[i] = false;
            setOutputVoltageRange(i, static_cast<int>(OutputVoltageRange::UNIPOLAR_10V));
            setNormalizeOutputPeak(i, false);
            loopStartPoints[i].store(0.f, std::memory_order_relaxed);
            loopEndPoints[i].store(1.f, std::memory_order_relaxed);
            setClockFitMode(i, static_cast<int>(ClockFitMode::FREE));
            phaseOffsets[i] = 0.f;
            for (int c = 0; c < MAX_POLY_CHANNELS; ++c) {
                speedSmoothers[i][c].reset(params[SPEED_1_PARAM + i].getValue());
                phaseSmoothers[i][c].reset(phaseOffsets[i]);
            }
            envSelectTriggers[i].reset();
            for (int c = 0; c < MAX_POLY_CHANNELS; ++c) {
                playback[i].resetVoice(c);
            }
        }
        for (int c = 0; c < MAX_POLY_CHANNELS; ++c) {
            previousGateHigh[c] = false;
            adsrGateHeld[c] = false;
            triggerInputTriggers[c].reset();
        }
        resetADSREngine();
        if (touchStripWidget) {
            touchStripWidget->resetForNewRecording();
        }
        currentEnvelopeIndex = 0;
        currentParameterIndex = 0;
        envSpeedControlCache = params[ENV_SPEED_PARAM].getValue();
        envPhaseControlCache = params[ENV_PHASE_PARAM].getValue();
        selectionFlashTimer = 0.f;
        onEnvelopeSelectionChanged(false);
    }

    void onSampleRateChange() override {
        adsrCoefsDirty = true;
    }

};

// ADSRStageButtonQuantity Implementation
#include "evocation/touch_strip.hpp"

#include "evocation/panel_widgets.hpp"

struct EvocationWidget : ModuleWidget {
    TouchStripWidget* touchStrip = nullptr;
    EvocationOLEDDisplay* oledDisplay = nullptr;

    void draw(const DrawArgs& args) override {
        // Use the shared fixed-density panel texture so Evocation matches the
        // rest of the Shapetaker modules without stretching on wider panels.
        std::shared_ptr<Image> bg = panelBackgroundImage();
        if (bg) {
            constexpr float inset = 2.0f;
            constexpr float textureAspect = 2048.f / 3238.f;  // panel_background.png
            float tileH = box.size.y + inset * 2.f;
            float tileW = tileH * textureAspect;
            float x = -inset;
            float y = -inset;
            nvgSave(args.vg);
            nvgBeginPath(args.vg);
            nvgRect(args.vg, 0.f, 0.f, box.size.x, box.size.y);
            NVGpaint paintA = nvgImagePattern(args.vg, x, y, tileW, tileH, 0.f, bg->handle, 1.0f);
            nvgFillPaint(args.vg, paintA);
            nvgFill(args.vg);

            nvgBeginPath(args.vg);
            nvgRect(args.vg, 0.f, 0.f, box.size.x, box.size.y);
            NVGpaint paintB = nvgImagePattern(args.vg, x + tileW * 0.5f, y, tileW, tileH, 0.f, bg->handle, 0.35f);
            nvgFillPaint(args.vg, paintB);
            nvgFill(args.vg);

            nvgBeginPath(args.vg);
            nvgRect(args.vg, 0.f, 0.f, box.size.x, box.size.y);
            nvgFillColor(args.vg, nvgRGBA(0, 0, 0, 18));
            nvgFill(args.vg);
            nvgRestore(args.vg);
        }
        ModuleWidget::draw(args);

        // Draw a black inner frame to fully mask any edge tinting
        constexpr float frame = 1.0f;
        nvgBeginPath(args.vg);
        nvgRect(args.vg, 0.f, 0.f, box.size.x, box.size.y);
        nvgRect(args.vg, frame, frame, box.size.x - 2.f * frame, box.size.y - 2.f * frame);
        nvgPathWinding(args.vg, NVG_HOLE);
        nvgFillColor(args.vg, nvgRGB(0, 0, 0));
        nvgFill(args.vg);
    }

    EvocationWidget(Evocation* module) {
        setModule(module);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/panels/Evocation.svg")));
        auto wearOverlay = new shapetaker::ui::PanelWearOverlay();
        wearOverlay->box = Rect(Vec(0, 0), box.size);
        addChild(wearOverlay);

        using shapetaker::ui::LayoutHelper;
        auto mm = [](float x, float y) { return LayoutHelper::mm2px(Vec(x, y)); };

        // Parse SVG panel for precise positioning
        LayoutHelper::PanelSVGParser parser(asset::plugin(pluginInstance, "res/panels/Evocation.svg"));
        auto centerPx = LayoutHelper::createCenterPxHelper(parser);

        LayoutHelper::ScrewPositions::addStandardScrews<ScrewJetBlack>(this, box.size.x);
        addAlchemicalBadge(this, 43); // Heptagram 7-pointed star

        // Touch strip (positioned by SVG rectangle)
        touchStrip = new TouchStripWidget(module);
        Rect touchStripRect = parser.rectMm("touch-strip", 5.5705357f, 10.957067f, 29.843935f, 79.843941f);
        touchStrip->box.pos = mm(touchStripRect.pos.x, touchStripRect.pos.y);
        touchStrip->box.size = mm(touchStripRect.size.x, touchStripRect.size.y);

        // Brass bezel sits behind the touch strip — added first so it draws under it.
        // Normal-blending draw() means it won't glow like layer-1 additive content.
        auto* touchStripBezel = new TouchStripBezelWidget();
        const float bz = TouchStripBezelWidget::BZ;
        touchStripBezel->box.pos  = touchStrip->box.pos.minus(Vec(bz, bz));
        touchStripBezel->box.size = touchStrip->box.size.plus(Vec(bz * 2, bz * 2));
        addChild(touchStripBezel);
        addChild(touchStrip);

        // Store reference in module for clearing pulse trail
        if (module) {
            module->touchStripWidget = touchStrip;
        }

        // Feedback OLED display
        Rect oledRect = parser.rectMm("feedback-oled", 4.6752893f, 95.454689f, 31.634428f, 25.210183f);
        // The OLED SVG has a 2.5-unit bezel on both sides: its unobstructed
        // glass is 83.34 units wide inside an 88.34-unit outer boundary.
        // Compensate for that bezel so the visible glass, rather than merely
        // the widget boundary, aligns with the touch surface above it.
        constexpr float oledAssetWidth = 88.34f;
        constexpr float oledGlassWidth = 83.34f;
        float oledOuterWidth = touchStripRect.size.x * oledAssetWidth / oledGlassWidth;
        float oledSideExtension = (oledOuterWidth - touchStripRect.size.x) * 0.5f;
        oledRect.pos.x = touchStripRect.pos.x - oledSideExtension;
        oledRect.size.x = oledOuterWidth;

        // Apply the same visible-glass correction vertically. The glass ends
        // at 62.82 within the 65.32-unit asset. Extend only the bottom so that
        // visible edge reaches the 9.9 mm halo around the bottom output row.
        constexpr float oledAssetHeight = 65.32f;
        constexpr float oledGlassBottom = 62.82f;
        constexpr float outputHaloRadiusMm = 4.95f;
        float bottomOutputY = parser.centerMm("env1-out", 48.0f, 114.75f).y;
        float targetGlassBottom = bottomOutputY + outputHaloRadiusMm;
        oledRect.size.y = (targetGlassBottom - oledRect.pos.y)
            * oledAssetHeight / oledGlassBottom;
        oledDisplay = new EvocationOLEDDisplay(module);
        oledDisplay->box.pos = mm(oledRect.pos.x, oledRect.pos.y);
        oledDisplay->box.size = mm(oledRect.size.x, oledRect.size.y);
        addChild(oledDisplay);

        // Trigger / utility buttons (positioned by SVG elements)
        Vec triggerBtn = parser.centerPx("trigger-btn-0", 92.250f, 50.750f);
        addParam(createParamCentered<ShapetakerVintageMomentary>(triggerBtn, module, Evocation::TRIGGER_PARAM));

        Vec gestureModeToggle = parser.centerPx("gest-mode-sw", 70.250f, 40.791f);
        addParam(createParamCentered<ShapetakerDarkToggleOffPos4>(
            gestureModeToggle, module, Evocation::GESTURE_MODE_PARAM));

        Vec trimBtn = parser.centerPx("trim-lead-btn", 92.250f, 17.750f);
        auto* trimLead = createParamCentered<ShapetakerWhiteMomentaryLight>(trimBtn, module, Evocation::TRIM_LEAD_PARAM);
        trimLead->module = module;
        trimLead->lightId = Evocation::TRIM_LEAD_LIGHT;
        addParam(trimLead);
        Vec trimTailBtn = parser.centerPx("trim-tail-btn", 92.250f, 35.500f);
        auto* trimTail = createParamCentered<ShapetakerWhiteMomentaryLight>(trimTailBtn, module, Evocation::TRIM_TAIL_PARAM);
        trimTail->module = module;
        trimTail->lightId = Evocation::TRIM_TAIL_LIGHT;
        addParam(trimTail);

        // CV inputs
        addInput(createInputCentered<ShapetakerBNCPort>(centerPx("trigger-cv-in", 73.750f, 50.750f), module, Evocation::TRIGGER_INPUT));
        addInput(createInputCentered<ShapetakerBNCPort>(centerPx("gate-cv-in", 49.000f, 50.750f), module, Evocation::GATE_INPUT));
        addInput(createInputCentered<ShapetakerBNCPort>(centerPx("clk-in", 62.750f, 53.039589f), module, Evocation::CLOCK_INPUT));

        // Per-envelope column x positions (mm fallbacks; SVG anchors take priority)
        const float envColX[Evocation::NUM_ENVELOPES] = {48.000f, 62.750f, 77.500f, 92.250f};

        // Phase CV inputs
        for (int i = 0; i < Evocation::NUM_ENVELOPES; ++i) {
            addInput(createInputCentered<ShapetakerBNCPort>(
                centerPx(string::f("phase%d-cv-in", i + 1), envColX[i], 76.500f),
                module, Evocation::PHASE_1_INPUT + i));
        }

        // Envelope controls
        addKnobWithShadow(this, createParamCentered<ShapetakerKnobVintageMedium>(centerPx("env-speed", 49.000f, 17.750f), module, Evocation::ENV_SPEED_PARAM));
        addKnobWithShadow(this, createParamCentered<ShapetakerKnobVintageMedium>(centerPx("env-phase-offset", 73.750f, 17.750f), module, Evocation::ENV_PHASE_PARAM));

        // Loop and invert capacitive touch switches. Compact LEDs on the
        // inward side report the state of the currently selected envelope.
        Vec loopCenter = centerPx("loop-sw", 73.750f, 35.500f);
        addParam(createParamCentered<CapacitiveTouchSwitch>(loopCenter, module, Evocation::LOOP_1_PARAM));

        Vec invertCenter = centerPx("invert-sw", 49.000f, 35.500f);
        addParam(createParamCentered<CapacitiveTouchSwitch>(invertCenter, module, Evocation::INVERT_1_PARAM));

        Vec invertStatusCenter = centerPx("invert-status-led", 57.415287f, 37.336910f);
        Vec loopStatusCenter = centerPx("loop-status-led", 82.891510f, 37.111912f);
        // The house jewel at 5 mm, not Rack's stock SmallLight. These were the
        // only two lights on the panel using a stock VCV component — 2 mm
        // against a 7 mm minimum everywhere else in the plugin — so they read
        // as generic parts rather than panel hardware. 5 mm keeps them clearly
        // subordinate to the lane buttons and leaves 2.0 mm to the touch switch
        // beside each one, which is the spacing that got this size of indicator
        // pulled from Torsion when it was tighter.
        addChild(createLightCentered<EvocationInvertStatusLight>(
            invertStatusCenter, module, Evocation::INVERT_1_LIGHT));
        addChild(createLightCentered<EvocationLoopStatusLight>(
            loopStatusCenter, module, Evocation::LOOP_1_LIGHT));

        // Envelope selection buttons with integrated LED feedback
        for (int i = 0; i < Evocation::NUM_ENVELOPES; ++i) {
            Vec buttonCenter = centerPx(string::f("env%d-select-btn", i + 1), envColX[i], 63.750f);

            auto* btn = createParamCentered<EvocationLaneButton>(
                buttonCenter,
                module, Evocation::ENV_SELECT_1_PARAM + i);
            btn->module = module;
            btn->lane = i;
            btn->lightId = Evocation::ENV_SELECT_1_LIGHT + i;
            // The lane lamp is how you find out which envelope is actually
            // running, so it is worth spending contrast on. White on this cream
            // cap only managed dE 8.8 at a quarter output — below the level most
            // people notice at all — because the unlit cap is already pale.
            // Amber at a higher gain reaches dE 19.6 there and 34.3 at full,
            // without touching the cap art.
            btn->lightGain = 1.90f;
            btn->lightAlpha = 255.f;
            btn->lightCoreAlpha = 235.f;
            btn->lightCoreRadius = 30.f;
            btn->lampColor = nvgRGB(255, 182, 74);
            addParam(btn);
        }

        // Per-envelope output rows: EOC, gate, and envelope (SVG positioned)
        for (int i = 0; i < Evocation::NUM_ENVELOPES; ++i) {
            addOutputWithHalo<ShapetakerBNCPort>(this,
                centerPx(string::f("env%d-eoc", i + 1), envColX[i], 89.250f),
                module, Evocation::ENV_1_EOC_OUTPUT + i);
            addOutputWithHalo<ShapetakerBNCPort>(this,
                centerPx(string::f("env%d-gate", i + 1), envColX[i], 102.000f),
                module, Evocation::ENV_1_GATE_OUTPUT + i);
            addOutputWithHalo<ShapetakerBNCPort>(this,
                centerPx(string::f("env%d-out", i + 1), envColX[i], 114.750f),
                module, Evocation::ENV_1_OUTPUT + i);
        }
    }

    void appendContextMenu(Menu* menu) override {
        ModuleWidget::appendContextMenu(menu);
        auto* evocation = dynamic_cast<Evocation*>(module);
        if (!evocation)
            return;

        menu->addChild(new MenuSeparator);

        // Mode selection - Gesture
        menu->addChild(createCheckMenuItem("Gesture Mode", "", [=] {
            return evocation->mode == Evocation::EnvelopeMode::GESTURE;
        }, [=] {
            evocation->switchToGestureMode();
        }));

        // Mode selection - ADSR
        menu->addChild(createCheckMenuItem("ADSR Mode", "", [=] {
            return evocation->mode == Evocation::EnvelopeMode::ADSR;
        }, [=] {
            evocation->switchToADSRMode();
        }));

        menu->addChild(new MenuSeparator);
        const char* triggerBehavior = evocation->getRestartActiveGestureLoops()
            ? "Restart active loops" : "Keep active loops running";
        menu->addChild(createSubmenuItem("Gesture trigger behavior", triggerBehavior,
            [=](Menu* triggerMenu) {
                triggerMenu->addChild(createCheckMenuItem(
                    "Restart active loops", "",
                    [=] { return evocation->getRestartActiveGestureLoops(); },
                    [=] { evocation->setRestartActiveGestureLoops(true); }));
                triggerMenu->addChild(createCheckMenuItem(
                    "Keep active loops running", "",
                    [=] { return !evocation->getRestartActiveGestureLoops(); },
                    [=] { evocation->setRestartActiveGestureLoops(false); }));
            }));

        menu->addChild(new MenuSeparator);
        menu->addChild(createSubmenuItem("Clock fit", "Per envelope",
            [=](Menu* clockMenu) {
                for (int outputIndex = 0; outputIndex < Evocation::NUM_ENVELOPES; ++outputIndex) {
                    int currentFit = evocation->getClockFitMode(outputIndex);
                    clockMenu->addChild(createSubmenuItem(
                        string::f("Envelope %d", outputIndex + 1),
                        Evocation::clockFitModeLabel(currentFit),
                        [=](Menu* outputMenu) {
                            for (int fit = 0;
                                 fit < static_cast<int>(Evocation::ClockFitMode::COUNT);
                                 ++fit) {
                                outputMenu->addChild(createCheckMenuItem(
                                    Evocation::clockFitModeLabel(fit), "",
                                    [=] { return evocation->getClockFitMode(outputIndex) == fit; },
                                    [=] { evocation->setClockFitMode(outputIndex, fit, true); }));
                            }
                        }));
                }
            }));

        menu->addChild(new MenuSeparator);
        menu->addChild(createSubmenuItem("Output voltage ranges", "Per envelope",
            [=](Menu* rangesMenu) {
                for (int outputIndex = 0; outputIndex < Evocation::NUM_ENVELOPES; ++outputIndex) {
                    int currentRange = evocation->getOutputVoltageRange(outputIndex);
                    rangesMenu->addChild(createSubmenuItem(
                        string::f("Envelope %d", outputIndex + 1),
                        Evocation::outputVoltageRangeLabel(currentRange),
                        [=](Menu* outputMenu) {
                            for (int range = 0;
                                 range < static_cast<int>(Evocation::OutputVoltageRange::COUNT);
                                 ++range) {
                                outputMenu->addChild(createCheckMenuItem(
                                    Evocation::outputVoltageRangeLabel(range), "",
                                    [=] { return evocation->getOutputVoltageRange(outputIndex) == range; },
                                    [=] { evocation->setOutputVoltageRange(outputIndex, range, true); }));
                            }
                            outputMenu->addChild(new MenuSeparator);
                            outputMenu->addChild(createCheckMenuItem(
                                "Normalize gesture peak", "",
                                [=] { return evocation->getNormalizeOutputPeak(outputIndex); },
                                [=] {
                                    evocation->setNormalizeOutputPeak(outputIndex,
                                        !evocation->getNormalizeOutputPeak(outputIndex), true);
                                }));
                        }));
                }
            }));

        menu->addChild(new MenuSeparator);
        using DisplayTheme = shapetaker::ui::ThemeManager::DisplayTheme;
        DisplayTheme::addThemeMenu(
            menu,
            [=] { return evocation->useSharedOledTheme; },
            [=](bool follow) {
                evocation->useSharedOledTheme = follow;
                evocation->sharedOledThemeRevisionSeen = DisplayTheme::getSharedThemeRevision();
            },
            [=] { return evocation->oledTheme; },
            [=](int theme) { evocation->oledTheme = theme; });

        menu->addChild(new MenuSeparator);
        menu->addChild(createCheckMenuItem("Quantize ADSR Phase CV", "",
            [=] { return evocation->adsrPhaseQuantize; },
            [=] { evocation->adsrPhaseQuantize = !evocation->adsrPhaseQuantize; }));
    }
};

// Model registration
Model* modelEvocation = createModel<Evocation, EvocationWidget>("Evocation");
