#include "plugin.hpp"
#include <cmath>

struct Chiaroscuro : Module {
    enum ParamIds {
        VCA_PARAM,
        TYPE_PARAM,
        DIST_PARAM,
        DIST_ATT_PARAM,
        DRIVE_PARAM,
        DRIVE_ATT_PARAM,
        MIX_PARAM,
        MIX_ATT_PARAM,
        LINK_PARAM,
        RESPONSE_PARAM,    // Linear/Exponential response switch
        // Appended, never inserted: params are saved by index.
        CONTRAST_PARAM,    // signal level -> distortion depth, bipolar
        TILT_PARAM,        // distortion depth split across L/R, bipolar
        NUM_PARAMS
    };

    enum InputIds {
        AUDIO_L_INPUT,
        AUDIO_R_INPUT,
        VCA_CV_INPUT,
        SIDECHAIN_INPUT,
        TYPE_CV_INPUT,
        DIST_CV_INPUT,
        DRIVE_CV_INPUT,
        MIX_CV_INPUT,
        CONTRAST_CV_INPUT,
        TILT_CV_INPUT,
        NUM_INPUTS
    };

    enum OutputIds {
        AUDIO_L_OUTPUT,
        AUDIO_R_OUTPUT,
        NUM_OUTPUTS
    };

    enum LightIds {
        DIST_LED_R,
        DIST_LED_G,
        DIST_LED_B,
        GAIN_LED_R,
        GAIN_LED_G,
        GAIN_LED_B,
        NUM_LIGHTS
    };

    // DSP constants (Clairaudient-style: keep process() free of unnamed literals)
    static constexpr float UNIT_MIN = 0.f;
    static constexpr float UNIT_MAX = 1.f;
    static constexpr float BIPOLAR_MIN = -1.f;
    static constexpr float BIPOLAR_MAX = 1.f;
    static constexpr float SWITCH_ON_THRESHOLD = 0.5f;
    static constexpr float DEFAULT_SAMPLE_RATE = 44100.f;
    static constexpr float NOMINAL_LEVEL = 5.f;          // Reference voltage used for distortion normalization
    static constexpr float CV_TO_UNIT_SCALE = 0.1f;      // 10V -> 1.0
    // Bipolar controls span 2.0 units, not 1.0, so a 10 V-wide source has to
    // move twice as far to cover them. At this scale either standard source
    // sweeps the whole control: a 0-10 V envelope from a knob parked at -1,
    // or a +/-5 V LFO from a centred one.
    static constexpr float BIPOLAR_CV_TO_UNIT_SCALE = 0.2f;   // +/-5V -> +/-1.0
    static constexpr float SIDECHAIN_MIN_WET_MIX = 0.8f;
    static constexpr float SIDECHAIN_DUCK_DRIVE = 0.7f;
    static constexpr float RATE_THRESHOLD_HZ10 = 6.28f;  // 2*pi*10Hz
    static constexpr float LED_INTENSITY_PEAK_HINT = 0.1f;
    static constexpr float LED_BRIGHTNESS_GAMMA = 0.55f;
    static constexpr float LED_BRIGHTNESS_BOOST = 1.8f;
    static constexpr float VCA_GAIN_MAX = 2.f;
    static constexpr float VCA_OPEN_START = 0.9f;
    static constexpr float VCA_OPEN_RANGE = 0.4f;
    static constexpr float HOT_SIGNAL_START_V = 6.f;
    static constexpr float HOT_SIGNAL_RANGE_V = 4.f;
    static constexpr float AGGRESSION_GAIN_SCALE = 0.18f;
    static constexpr float PRE_DRIVE_BOOST_SCALE = 0.35f;
    static constexpr float DRIVE_PRE_GAIN_SCALE = 1.8f;
    // Floor must be low enough for the makeup to fully duck the wet path back to
    // the clean level: at low VCA gain the input sits below the distortion's
    // clipping knee, so its input drive-gain (e.g. hard clip ~63x at full dist)
    // acts as pure gain. A higher floor cannot cancel that, leaving a large
    // volume jump when mix is raised.
    static constexpr float MAKEUP_GAIN_MIN = 0.005f;
    static constexpr float MAKEUP_GAIN_MAX = 4.f;
    static constexpr float MIX_MAKEUP_SCALE = 0.12f;
    static constexpr float SOFTCLIP_KNEE_V = 8.f;
    static constexpr float SOFTCLIP_CEIL_V = 11.7f;
    static constexpr float GAIN_LED_RESPONSE_HZ = 45.f;
    // How far the gain jewel drifts toward white across the above-unity boost
    // region; short of 1.0 so the theme colour stays readable at full CV.
    static constexpr float GAIN_BOOST_WHITE_MIX = 0.8f;
    static constexpr float DIST_SLEW_HZ = 400.f;
    static constexpr float SIDECHAIN_ATTACK_MS = 10.f;
    static constexpr float SIDECHAIN_RELEASE_MS = 200.f;
    static constexpr float AGGRESSION_ATTACK_MS = 5.f;
    static constexpr float AGGRESSION_RELEASE_MS = 80.f;
    static constexpr float DISPLAY_SMOOTH_FAST_HZ = 15.f;
    static constexpr float DISPLAY_SMOOTH_SLOW_HZ = 2.f;
    static constexpr float CONTROL_SMOOTH_HZ = 60.f;
    static constexpr float VCA_SMOOTH_HZ = 2000.f; // Use 200.f for a softer, slower VCA response.
    static constexpr float TYPE_SMOOTH_HZ = 50.f;
    static constexpr float TYPE_TRANSITION_MS = 12.f;
    static constexpr float LEVEL_TRACK_HZ = 5.f;
    // Fast-attack path for the power envelopes, engaged only when the
    // instantaneous power jumps past LEVEL_JUMP_RATIO x the tracked envelope.
    // Ordinary program material never trips it (steady-state tracking is
    // identical to plain LEVEL_TRACK_HZ smoothing); knob/CV-driven loudness
    // jumps and note onsets do. Both envelopes share the rule, so onsets keep
    // the clean/wet ratio — and thus the makeup gain — stable, while
    // wet-only jumps (the distortion knob) are caught in milliseconds.
    static constexpr float LEVEL_ATTACK_HZ = 60.f;
    static constexpr float LEVEL_JUMP_RATIO = 4.f;
    static constexpr float MAKEUP_SMOOTH_HZ = 10.f;
    // Limiter-style fast gain reduction, engaged only for large drops
    // (desired below MAKEUP_DROP_RATIO x current) so ordinary envelope
    // ripple keeps the original lazy smoothing.
    static constexpr float MAKEUP_ATTACK_HZ = 100.f;
    static constexpr float MAKEUP_DROP_RATIO = 0.7f;
    // Both fast-attack rules above are triggered by the *signal*, and neither
    // fires for an ordinary distortion-control move: the wet level typically
    // shifts 2-3 dB, which is under LEVEL_JUMP_RATIO and over
    // MAKEUP_DROP_RATIO, so a control move landed in the dead zone between
    // them and got the slowest possible correction — a 3-5 dB surge lasting
    // 70-100 ms every time DIST was turned or its CV swept. Falling levels
    // were worse still, having no fast path at all.
    //
    // The fix is to force the fast path from control motion instead. A signal
    // test cannot tell a knob move from a change in program level; the control
    // itself can. Gating on it leaves every program-driven response on exactly
    // the tuning above (measured bit-identical on a tremolo), so this does not
    // make the makeup gain any more compressor-like.
    //
    // A crossfade traversal quicker than this is faster than the loop can
    // follow reactively, so it engages the fast coefficients.
    static constexpr float CONTROL_MOTION_TIME_S = 0.02f;
    // How long they stay engaged after the control settles — long enough for
    // the power envelopes and the gain smoother to converge.
    static constexpr float CONTROL_MOTION_HOLD_S = 0.06f;
    static constexpr float MAKEUP_MIN_LEVEL = 1e-4f;
    static constexpr float MAKEUP_ACTIVE_THRESHOLD = 1e-3f;
    static constexpr float DISTORTION_BYPASS_THRESHOLD = 1e-4f;
    static constexpr float DISTORTION_ONSET_RANGE = 0.08f;
    // Below this the wet path contributes less than a thousandth of the output,
    // so the whole distortion chain is skipped. Worth a threshold rather than
    // an exact ==0 test because MIX can be driven by CV.
    static constexpr float MIX_BYPASS_THRESHOLD = 1e-3f;
    // How far a full sidechain closes the VCA in Duck Level mode. Short of
    // silence so a hot sidechain thins the signal rather than gating it.
    static constexpr float SIDECHAIN_DUCK_LEVEL_DEPTH = 0.90f;
    // CONTRAST pivots on the voice's own level against half nominal, so a
    // signal sitting at 2.5 V peak is the neutral point: louder than that and
    // a positive CONTRAST adds dirt, quieter and it takes dirt away.
    static constexpr float CONTRAST_FULL_LEVEL_V = NOMINAL_LEVEL;
    // How far CONTRAST can push the depth either side of the DIST knob.
    static constexpr float CONTRAST_RANGE = 1.f;
    // How far TILT can pull the two sides apart, in DIST units.
    static constexpr float TILT_RANGE = 0.5f;
    // The jewels only have to look right, not be sample-accurate. Everything
    // expensive about them (a powf, a sqrtf, a per-voice scan, the theme
    // lookup) runs on this divider instead of every sample.
    static constexpr int LIGHT_UPDATE_DIVISION = 64;
    static constexpr int MIN_OVERSAMPLE_FACTOR = 1;
    static constexpr int MAX_OVERSAMPLE_FACTOR = 8;
    static constexpr int DEFAULT_OVERSAMPLE_FACTOR = 4;
    static constexpr int OVERSAMPLE_QUALITY = 8;
    static constexpr int   DISTORTION_TYPE_COUNT    = 5; // hard clip, tube sat, wave fold, bit crush, ring mod
    static constexpr float TYPE_CV_SPAN = static_cast<float>(DISTORTION_TYPE_COUNT);
    static constexpr int MAX_DISTORTION_TYPE_INDEX = DISTORTION_TYPE_COUNT - 1;

    enum SidechainMode {
        SIDECHAIN_ENHANCEMENT = 0,
        SIDECHAIN_DUCKING = 1,   // ducks the distortion
        SIDECHAIN_DIRECT = 2,
        SIDECHAIN_DUCK_LEVEL = 3 // ducks the VCA, the way a sidechain usually does
    };

    struct OversamplerSet {
        rack::dsp::Upsampler<2, OVERSAMPLE_QUALITY> up2;
        rack::dsp::Decimator<2, OVERSAMPLE_QUALITY> down2;
        rack::dsp::Upsampler<4, OVERSAMPLE_QUALITY> up4;
        rack::dsp::Decimator<4, OVERSAMPLE_QUALITY> down4;
        rack::dsp::Upsampler<8, OVERSAMPLE_QUALITY> up8;
        rack::dsp::Decimator<8, OVERSAMPLE_QUALITY> down8;
        float buf[8] = {};

        OversamplerSet()
        : up2(0.9f), down2(0.9f), up4(0.9f), down4(0.9f), up8(0.9f), down8(0.9f) {
        }

        void reset() {
            up2.reset();
            down2.reset();
            up4.reset();
            down4.reset();
            up8.reset();
            down8.reset();
            for (float& sample : buf) {
                sample = 0.f;
            }
        }
    };

    // Per-channel (L/R) distortion and level state within one voice
    struct ChannelState {
        shapetaker::DistortionEngine engine;     // active distortion type
        shapetaker::DistortionEngine engineOld;  // outgoing type during a transition
        OversamplerSet oversampler;
        OversamplerSet oversamplerOld;
        float cleanPow = 0.f;
        float wetPow = 0.f;
        float makeupGain = 1.f;
    };

    // All per-voice DSP state
    struct VoiceState {
        ChannelState left;
        ChannelState right;
        float smoothedVcaGain = 0.f;
        float aggressionEnv = 0.f;
        bool wasDistortionBypassed = true;

        // Fresh start for both channels' engines and oversamplers (used when
        // distortion re-engages from bypass)
        void resetDistortion() {
            for (ChannelState* cs : {&left, &right}) {
                cs->engine.reset();
                cs->engineOld.reset();
                cs->oversampler.reset();
                cs->oversamplerOld.reset();
            }
        }
    };

    VoiceState voiceState[shapetaker::PolyphonicProcessor::MAX_VOICES];

    shapetaker::PolyphonicProcessor polyProcessor;
    shapetaker::SidechainDetector detector;
    dsp::ExponentialSlewLimiter distortionSlew;

    // Smoothed values for LED display (prevents audio-rate flickering)
    float smoothedDistDisplay = 0.0f;
    float smoothedDriveDisplay = 0.0f;
    float smoothedMixDisplay = 0.0f;
    float smoothedGainLed = 0.0f;
    float smoothedGainBoost = 0.0f;   // Above-unity VCA gain, drives the jewel's white shift
    int currentDistortionType = 0;

    // Audio-rate smoothing for control CVs
    float smoothedDrive = 0.0f;
    float smoothedMix = 0.0f;
    float smoothedType = 0.0f;
    bool smoothersInitialized = false;
    bool typeTransitionInitialized = false;
    float typeTransition = 1.0f;
    int oldDistortionType = 0;

    // Rate-of-change tracking for adaptive smoothing
    float prevDistDisplay = 0.0f;
    float prevDriveDisplay = 0.0f;
    float prevMixDisplay = 0.0f;

    // Cached smoothing coefficients (updated on sample-rate changes)
    float displaySmoothFast = 0.0f;
    float displaySmoothSlow = 0.0f;
    float controlSmoothCoeff = 0.0f;
    float vcaSmoothCoeff = 0.0f;
    float typeSmoothCoeff = 0.0f;
    float levelSmoothCoeff = 0.0f;
    float levelAttackCoeff = 0.0f;
    float makeupSmoothCoeff = 0.0f;
    float makeupAttackCoeff = 0.0f;
    float aggressionAttackCoeff = 0.0f;
    float aggressionReleaseCoeff = 0.0f;
    float typeTransitionStep = 0.0f;
    float controlMotionScale = 0.0f;
    float controlMotionDecay = 0.0f;

    // Control-motion detector state (see CONTROL_MOTION_TIME_S)
    float prevDistortionOnset = 0.0f;
    float controlMotion = 0.0f;

    // Sidechain mode (context menu): enhancement, ducking, direct
    int sidechainMode = SIDECHAIN_ENHANCEMENT;
    int oversampleFactor = DEFAULT_OVERSAMPLE_FACTOR;
    float currentSampleRate = DEFAULT_SAMPLE_RATE;
    int gainJewelTheme = shapetaker::ui::ThemeManager::DisplayTheme::PHOSPHOR;
    bool useSharedGainJewelTheme = true;
    int sharedGainJewelThemeRevisionSeen = 0;

    bool oversampleBypass = true;
    bool wetPathWasBypassed = true;
    rack::dsp::ClockDivider lightDivider;

    Chiaroscuro() {
        config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
        
        shapetaker::ParameterHelper::configGain(this, VCA_PARAM, "vca gain");
        shapetaker::ParameterHelper::configSwitch(this, TYPE_PARAM, "dist type",
            {"hard clip", "tube sat", "wave fold", "bit crush", "ring mod"}, 0);
        shapetaker::ParameterHelper::configGain(this, DIST_PARAM, "dist %");
        shapetaker::ParameterHelper::configAttenuverter(this, DIST_ATT_PARAM, "dist cv");
        shapetaker::ParameterHelper::configDrive(this, DRIVE_PARAM);
        shapetaker::ParameterHelper::configAttenuverter(this, DRIVE_ATT_PARAM, "drive cv");
        shapetaker::ParameterHelper::configMix(this, MIX_PARAM);
        shapetaker::ParameterHelper::configAttenuverter(this, MIX_ATT_PARAM, "mix cv");
        shapetaker::ParameterHelper::configToggle(this, LINK_PARAM, "link L/R channels");
        shapetaker::ParameterHelper::configToggle(this, RESPONSE_PARAM, "vca resp: lin/exp", true);
        configParam(CONTRAST_PARAM, -1.f, 1.f, 0.f, "contrast (quiet<>loud dirt)", "%", 0.f, 100.f);
        configParam(TILT_PARAM, -1.f, 1.f, 0.f, "stereo tilt (L<>R dirt)", "%", 0.f, 100.f);
        shapetaker::ParameterHelper::configAudioInput(this, AUDIO_L_INPUT, "L");
        shapetaker::ParameterHelper::configAudioInput(this, AUDIO_R_INPUT, "R");
        shapetaker::ParameterHelper::configCVInput(this, VCA_CV_INPUT, "vca cv");
        shapetaker::ParameterHelper::configAudioInput(this, SIDECHAIN_INPUT, "sidechain detect");
        shapetaker::ParameterHelper::configCVInput(this, TYPE_CV_INPUT, "dist type");
        shapetaker::ParameterHelper::configCVInput(this, DIST_CV_INPUT, "dist amt");
        shapetaker::ParameterHelper::configCVInput(this, DRIVE_CV_INPUT, "drive amt");
        shapetaker::ParameterHelper::configCVInput(this, MIX_CV_INPUT, "mix control");
        shapetaker::ParameterHelper::configCVInput(this, CONTRAST_CV_INPUT, "contrast");
        shapetaker::ParameterHelper::configCVInput(this, TILT_CV_INPUT, "stereo tilt");
        
        shapetaker::ParameterHelper::configAudioOutput(this, AUDIO_L_OUTPUT, "L");
        shapetaker::ParameterHelper::configAudioOutput(this, AUDIO_R_OUTPUT, "R");
        // Bypass passes dry audio through instead of going silent
        configBypass(AUDIO_L_INPUT, AUDIO_L_OUTPUT);
        configBypass(AUDIO_R_INPUT, AUDIO_R_OUTPUT);
        // Initialize distortion smoothing - fast enough to be responsive but slow enough to avoid clicks
        distortionSlew.setRiseFall(DIST_SLEW_HZ, DIST_SLEW_HZ);

        lightDivider.setDivision(LIGHT_UPDATE_DIVISION);
        currentSampleRate = APP->engine->getSampleRate();
        detector.setTiming(SIDECHAIN_ATTACK_MS, SIDECHAIN_RELEASE_MS, currentSampleRate);
        updateSmoothingCoeffs();
        seedDistortionEngines();
        configureOversampling();
        resetLevelTracking();
        resetSmoothers();

        shapetaker::ui::LabelFormatter::normalizeModuleControls(this);
    }
    
    // Module::onReset() only restores parameters. Without this the engines,
    // level trackers and smoothers survive an Initialize, so the module keeps
    // the previous patch's makeup gain and distortion state under freshly
    // defaulted knobs. Oversampling and the jewel theme are deliberately left
    // alone: they are context-menu preferences, not patch state.
    void onReset() override {
        Module::onReset();
        seedDistortionEngines();
        // seedDistortionEngines() only reseeds the dither, and
        // resetLevelTracking() only clears the oversamplers, so without this
        // the engines carried their carrier phase, tube sag, DC-blocker and
        // ADAA history straight through an Initialize.
        for (VoiceState& vs : voiceState)
            vs.resetDistortion();
        detector.reset();
        resetLevelTracking();
        resetSmoothers();
    }

    void onSampleRateChange() override {
        currentSampleRate = APP->engine->getSampleRate();
        detector.setTiming(SIDECHAIN_ATTACK_MS, SIDECHAIN_RELEASE_MS, currentSampleRate);
        updateSmoothingCoeffs();
        configureOversampling();
        resetLevelTracking();
        resetSmoothers();
    }

    void resetLevelTracking() {
        for (VoiceState& vs : voiceState) {
            for (ChannelState* cs : {&vs.left, &vs.right}) {
                cs->cleanPow = 0.0f;
                cs->wetPow = 0.0f;
                cs->makeupGain = 1.0f;
                cs->oversampler.reset();
                cs->oversamplerOld.reset();
            }
            vs.aggressionEnv = 0.0f;
            vs.wasDistortionBypassed = true;
        }
        wetPathWasBypassed = true;
    }

    void resetSmoothers() {
        smoothersInitialized = false;
        smoothedDrive = 0.0f;
        smoothedMix = 0.0f;
        smoothedType = 0.0f;
        smoothedGainLed = 0.0f;
        smoothedGainBoost = 0.0f;
        for (VoiceState& vs : voiceState) {
            vs.smoothedVcaGain = 0.0f;
        }
        typeTransitionInitialized = false;
        typeTransition = 1.0f;
        distortionSlew.reset();
        smoothedDistDisplay = 0.0f;
        smoothedDriveDisplay = 0.0f;
        smoothedMixDisplay = 0.0f;
        prevDistDisplay = 0.0f;
        prevDriveDisplay = 0.0f;
        prevMixDisplay = 0.0f;
        prevDistortionOnset = 0.0f;
        controlMotion = 0.0f;
    }

    void updateSmoothingCoeffs() {
        float sampleTime = 1.0f / std::max(currentSampleRate, 1.0f);
        auto coeffForHz = [sampleTime](float hz) {
            return 1.0f - expf(-2.0f * M_PI * hz * sampleTime);
        };
        displaySmoothFast = coeffForHz(DISPLAY_SMOOTH_FAST_HZ);
        displaySmoothSlow = coeffForHz(DISPLAY_SMOOTH_SLOW_HZ);
        controlSmoothCoeff = coeffForHz(CONTROL_SMOOTH_HZ);
        vcaSmoothCoeff = coeffForHz(VCA_SMOOTH_HZ);
        typeSmoothCoeff = coeffForHz(TYPE_SMOOTH_HZ);
        levelSmoothCoeff = coeffForHz(LEVEL_TRACK_HZ);
        levelAttackCoeff = coeffForHz(LEVEL_ATTACK_HZ);
        makeupSmoothCoeff = coeffForHz(MAKEUP_SMOOTH_HZ);
        makeupAttackCoeff = coeffForHz(MAKEUP_ATTACK_HZ);
        aggressionAttackCoeff = 1.0f - expf(-1.0f / (AGGRESSION_ATTACK_MS * 0.001f * currentSampleRate));
        aggressionReleaseCoeff = 1.0f - expf(-1.0f / (AGGRESSION_RELEASE_MS * 0.001f * currentSampleRate));
        typeTransitionStep = sampleTime / (TYPE_TRANSITION_MS * 0.001f);
        controlMotionScale = CONTROL_MOTION_TIME_S * currentSampleRate;
        controlMotionDecay = 1.0f / (CONTROL_MOTION_HOLD_S * currentSampleRate);
    }

    void configureOversampling() {
        float oversampleRate = currentSampleRate * oversampleFactor;
        for (VoiceState& vs : voiceState) {
            for (ChannelState* cs : {&vs.left, &vs.right}) {
                for (auto* engine : {&cs->engine, &cs->engineOld}) {
                    engine->setSampleRate(oversampleRate);
                    engine->setRateScale(oversampleFactor);
                }
            }
        }

        oversampleBypass = (oversampleFactor <= MIN_OVERSAMPLE_FACTOR);
    }

    void setOversampleFactor(int factor) {
        factor = rack::math::clamp(factor, MIN_OVERSAMPLE_FACTOR, MAX_OVERSAMPLE_FACTOR);
        // processDistortionPath() only implements 1x/2x/4x/8x; any other value
        // falls through to its default branch and runs the engines once at the
        // host rate while configureOversampling() has told them they are
        // running at factor x that rate — a silently detuned ring-mod carrier
        // and a stretched bit-crush hold. The menu only ever offers powers of
        // two, but dataFromJson() takes whatever the patch contains, so snap
        // down to the nearest supported ratio here.
        int snapped = MIN_OVERSAMPLE_FACTOR;
        while (snapped * 2 <= factor)
            snapped *= 2;
        factor = snapped;
        if (factor == oversampleFactor)
            return;
        oversampleFactor = factor;
        configureOversampling();
        resetLevelTracking();
    }

    json_t* dataToJson() override {
        json_t* rootJ = json_object();
        json_object_set_new(rootJ, "sidechainMode", json_integer(sidechainMode));
        json_object_set_new(rootJ, "oversampleFactor", json_integer(oversampleFactor));
        json_object_set_new(rootJ, "gainJewelTheme", json_integer(getEffectiveGainJewelTheme()));
        json_object_set_new(rootJ, "localGainJewelTheme", json_integer(gainJewelTheme));
        json_object_set_new(rootJ, "useSharedGainJewelTheme", json_boolean(useSharedGainJewelTheme));
        return rootJ;
    }

    void dataFromJson(json_t* rootJ) override {
        if (json_t* j = json_object_get(rootJ, "sidechainMode"))
            // Upper bound is DUCK_LEVEL, not DIRECT. It was DIRECT, which is 2
            // while SIDECHAIN_DUCK_LEVEL is 3, so every patch saved with "Duck
            // Level (classic)" silently reloaded as "Direct Control" — a mode
            // that drives DIST from the sidechain instead of ducking the VCA.
            // Keep this bound on the last enumerator whenever a mode is added.
            sidechainMode = rack::math::clamp((int)json_integer_value(j), (int)SIDECHAIN_ENHANCEMENT, (int)SIDECHAIN_DUCK_LEVEL);
        if (json_t* j = json_object_get(rootJ, "oversampleFactor"))
            setOversampleFactor((int)json_integer_value(j));
        if (json_t* j = json_object_get(rootJ, "gainJewelTheme"))
            gainJewelTheme = rack::math::clamp(
                (int)json_integer_value(j), 0,
                shapetaker::ui::ThemeManager::DisplayTheme::THEME_COUNT - 1);
        if (json_t* j = json_object_get(rootJ, "localGainJewelTheme"))
            gainJewelTheme = rack::math::clamp(
                (int)json_integer_value(j), 0,
                shapetaker::ui::ThemeManager::DisplayTheme::THEME_COUNT - 1);
        if (json_t* j = json_object_get(rootJ, "useSharedGainJewelTheme"))
            useSharedGainJewelTheme = json_is_true(j);
        if (useSharedGainJewelTheme) {
            if (json_t* j = json_object_get(rootJ, "gainJewelTheme"))
                shapetaker::ui::ThemeManager::DisplayTheme::restoreSharedTheme(
                    rack::math::clamp((int)json_integer_value(j), 0,
                        shapetaker::ui::ThemeManager::DisplayTheme::THEME_COUNT - 1));
        }
        sharedGainJewelThemeRevisionSeen =
            shapetaker::ui::ThemeManager::DisplayTheme::getSharedThemeRevision();
    }

    int getEffectiveGainJewelTheme() {
        using DisplayTheme = shapetaker::ui::ThemeManager::DisplayTheme;
        int revision = DisplayTheme::getSharedThemeRevision();
        if (sharedGainJewelThemeRevisionSeen != revision) {
            useSharedGainJewelTheme = true;
            sharedGainJewelThemeRevisionSeen = revision;
        }
        return useSharedGainJewelTheme
            ? DisplayTheme::getSharedThemeIndex()
            : rack::math::clamp(gainJewelTheme, 0, DisplayTheme::THEME_COUNT - 1);
    }

    static inline float clampUnit(float v) {
        return clamp(v, UNIT_MIN, UNIT_MAX);
    }

    static inline float normalizeCV10V(float cv) {
        return cv * CV_TO_UNIT_SCALE;
    }

    static inline float normalizeBipolarCV(float cv) {
        return cv * BIPOLAR_CV_TO_UNIT_SCALE;
    }

    static inline float smoothstepUnit(float v) {
        v = clampUnit(v);
        return v * v * (3.0f - 2.0f * v);
    }

    static inline float softLimit(float x) {
        float ax = fabsf(x);
        if (ax <= SOFTCLIP_KNEE_V)
            return x;
        float over = ax - SOFTCLIP_KNEE_V;
        float range = SOFTCLIP_CEIL_V - SOFTCLIP_KNEE_V;
        float y = SOFTCLIP_KNEE_V + range * shapetaker::dsp::OscillatorHelper::fastTanh(over / range);
        return std::copysign(y, x);
    }

    void seedDistortionEngines() {
        for (int ch = 0; ch < shapetaker::PolyphonicProcessor::MAX_VOICES; ++ch) {
            const unsigned int base = 0x9E3779B9u;
            VoiceState& vs = voiceState[ch];
            vs.left.engine.seedDither(base * static_cast<unsigned int>(ch * 4 + 1));
            vs.right.engine.seedDither(base * static_cast<unsigned int>(ch * 4 + 2));
            vs.left.engineOld.seedDither(base * static_cast<unsigned int>(ch * 4 + 3));
            vs.right.engineOld.seedDither(base * static_cast<unsigned int>(ch * 4 + 4));
        }
    }

    // Fresh start for the incoming type's engines after a type switch (the
    // old engines keep running the outgoing type during the crossfade).
    void resetActiveDistortionEngines() {
        for (VoiceState& vs : voiceState) {
            for (ChannelState* cs : {&vs.left, &vs.right}) {
                cs->engine.reset();
                cs->oversampler.reset();
            }
        }
    }

    // Hand the outgoing type its own copy of the engine *and* of the
    // oversampler, so it can keep running while it is crossfaded out.
    //
    // Resetting the outgoing oversampler here used to punch a hole in the
    // output at every TYPE change: the crossfade starts at zero, meaning the
    // outgoing path is the whole signal at that instant — and its decimator
    // had just been zeroed, so the first OVERSAMPLE * QUALITY taps rang up
    // from silence. Both paths were muted at once and no crossfade could hide
    // it. The incoming path is still reset, because it is faded in from zero
    // weight and its start-up is masked.
    void copyActiveEnginesToOld() {
        for (VoiceState& vs : voiceState) {
            for (ChannelState* cs : {&vs.left, &vs.right}) {
                cs->engineOld = cs->engine;
                cs->oversamplerOld = cs->oversampler;
            }
        }
    }

    float processDistortionPath(shapetaker::DistortionEngine& engine,
                                OversamplerSet& oversampler,
                                float normalized,
                                float amount,
                                shapetaker::DistortionEngine::Type type) {
        if (oversampleBypass) {
            return engine.process(normalized, amount, type);
        }

        switch (oversampleFactor) {
            case 2:
                oversampler.up2.process(normalized, oversampler.buf);
                for (int i = 0; i < 2; ++i) {
                    oversampler.buf[i] = engine.process(oversampler.buf[i], amount, type);
                }
                return oversampler.down2.process(oversampler.buf);
            case 4:
                oversampler.up4.process(normalized, oversampler.buf);
                for (int i = 0; i < 4; ++i) {
                    oversampler.buf[i] = engine.process(oversampler.buf[i], amount, type);
                }
                return oversampler.down4.process(oversampler.buf);
            case 8:
                oversampler.up8.process(normalized, oversampler.buf);
                for (int i = 0; i < 8; ++i) {
                    oversampler.buf[i] = engine.process(oversampler.buf[i], amount, type);
                }
                return oversampler.down8.process(oversampler.buf);
            default:
                return engine.process(normalized, amount, type);
        }
    }

    float getModulatedUnitParam(int paramId, int cvInputId, int attenuverterParamId) {
        float value = params[paramId].getValue();
        if (inputs[cvInputId].isConnected()) {
            value += normalizeCV10V(inputs[cvInputId].getVoltage()) * params[attenuverterParamId].getValue();
        }
        return clampUnit(value);
    }

    // Everything that is shared by every voice and every stereo side for this
    // sample. Built once per process() call, then handed down by reference —
    // it used to be two dozen loose locals threaded through a lambda.
    struct Controls {
        float distBase   = 0.f;   // DIST after CV, sidechain mode and slew
        float drive      = 0.f;   // DRIVE after CV and sidechain mode
        float mix        = 0.f;   // MIX after CV and sidechain mode
        float contrast   = 0.f;   // -1 = quiet gets dirty .. +1 = loud gets dirty
        float tilt       = 0.f;   // -1 = left dirtier .. +1 = right dirtier
        float duck       = 1.f;   // sidechain gain reduction (1 = none)
        float typeBlend  = 1.f;   // 0 = outgoing type only, 1 = incoming only
        bool  mixOpen    = false; // MIX far enough up for the wet path to matter
        shapetaker::DistortionEngine::Type type =
            shapetaker::DistortionEngine::HARD_CLIP;
        shapetaker::DistortionEngine::Type previousType =
            shapetaker::DistortionEngine::HARD_CLIP;
    };

    // Everything downstream of the distortion depth. CONTRAST varies that depth
    // per voice and TILT splits it across the two sides, so this is derived
    // once per stereo side rather than once per sample.
    struct WetMix {
        float distAmount   = 0.f;
        float distOnset    = 0.f;
        float drivePreGain = 1.f;
        float makeupAmount = 0.f;
        float mixMakeup    = 1.f;
        bool  active       = false;
    };

    WetMix deriveWetMix(const Controls& c, float distAmount) const {
        WetMix w;
        w.distAmount = clamp(distAmount, UNIT_MIN, UNIT_MAX);
        w.distOnset = smoothstepUnit(w.distAmount / DISTORTION_ONSET_RANGE);
        w.drivePreGain = 1.0f + smoothstepUnit(c.drive) * w.distAmount * DRIVE_PRE_GAIN_SCALE;
        // Makeup engages with distortion presence, NOT with the mix knob, so
        // the wet path is normalized to the clean loudness *before* the wet/dry
        // blend and sweeping mix becomes an equal-loudness crossfade. When this
        // scaled with mix, the un-normalized wet — which carries the
        // distortion's large small-signal gain at low VCA settings — dominated
        // intermediate mix positions and the level jumped up dramatically as
        // mix was raised.
        w.makeupAmount = w.distOnset;
        w.mixMakeup = 1.0f + c.mix * MIX_MAKEUP_SCALE * w.distOnset;
        w.active = c.mixOpen && w.distAmount > DISTORTION_BYPASS_THRESHOLD;
        return w;
    }

    // Reads the three continuous controls and the type selector, applies CV,
    // and runs the anti-zipper smoothers. Returns the rounded type index.
    int updateControlSmoothers(float& drive, float& mix) {
        float driveTarget = getModulatedUnitParam(DRIVE_PARAM, DRIVE_CV_INPUT, DRIVE_ATT_PARAM);
        float mixTarget = getModulatedUnitParam(MIX_PARAM, MIX_CV_INPUT, MIX_ATT_PARAM);

        float typeTarget = params[TYPE_PARAM].getValue();
        if (inputs[TYPE_CV_INPUT].isConnected())
            typeTarget += normalizeCV10V(inputs[TYPE_CV_INPUT].getVoltage()) * TYPE_CV_SPAN;
        typeTarget = clamp(typeTarget, UNIT_MIN, static_cast<float>(MAX_DISTORTION_TYPE_INDEX));

        if (!smoothersInitialized) {
            smoothedDrive = driveTarget;
            smoothedMix = mixTarget;
            smoothedType = typeTarget;
            smoothersInitialized = true;
        } else {
            smoothedDrive += controlSmoothCoeff * (driveTarget - smoothedDrive);
            smoothedMix += controlSmoothCoeff * (mixTarget - smoothedMix);
            smoothedType += typeSmoothCoeff * (typeTarget - smoothedType);
        }

        drive = clampUnit(smoothedDrive);
        mix = clampUnit(smoothedMix);
        return clamp((int)std::round(smoothedType), 0, MAX_DISTORTION_TYPE_INDEX);
    }

    // Starts a 12 ms crossfade when the selected type changes, so switching by
    // hand or under CV never steps the waveform.
    void beginTypeTransitionIfNeeded(int type) {
        if (!typeTransitionInitialized) {
            currentDistortionType = type;
            oldDistortionType = type;
            typeTransition = 1.0f;
            typeTransitionInitialized = true;
            return;
        }
        if (type == currentDistortionType)
            return;
        oldDistortionType = currentDistortionType;
        copyActiveEnginesToOld();
        currentDistortionType = type;
        resetActiveDistortionEngines();
        typeTransition = 0.0f;
    }

    // The three sidechain behaviours. Only reached while SIDECHAIN is patched;
    // otherwise the knobs act directly.
    void applySidechainMode(float envelope, float distKnob, float driveIn, float mixIn,
                            float& distOut, float& driveOut, float& mixOut,
                            float& duckOut) const {
        duckOut = 1.0f;
        switch (sidechainMode) {
            case SIDECHAIN_ENHANCEMENT:
                // Knob positions become the maxima the sidechain can reach.
                distOut = distKnob * envelope;
                driveOut = driveIn * envelope;
                mixOut = fmaxf(mixIn, SIDECHAIN_MIN_WET_MIX);
                break;
            case SIDECHAIN_DUCKING:
                distOut = distKnob * (1.0f - envelope);
                driveOut = driveIn * (1.0f - envelope * SIDECHAIN_DUCK_DRIVE);
                mixOut = mixIn;
                break;
            case SIDECHAIN_DIRECT:
                distOut = envelope;
                driveOut = driveIn;
                mixOut = mixIn;
                break;
            case SIDECHAIN_DUCK_LEVEL:
                // The plain thing a sidechain usually does: turn the level
                // down. Applied to the VCA gain, so it also backs off how hard
                // the signal hits the distortion — exactly what a VCA in front
                // of a dirt box would do.
                distOut = distKnob;
                driveOut = driveIn;
                mixOut = mixIn;
                duckOut = 1.0f - envelope * SIDECHAIN_DUCK_LEVEL_DEPTH;
                break;
            default:
                distOut = distKnob;
                driveOut = driveIn;
                mixOut = mixIn;
                break;
        }
    }

    Controls buildControls(const ProcessArgs& args) {
        Controls c;

        float drive, mix;
        int selectedType = updateControlSmoothers(drive, mix);
        beginTypeTransitionIfNeeded(selectedType);
        c.typeBlend = smoothstepUnit(typeTransition);
        c.type = static_cast<shapetaker::DistortionEngine::Type>(currentDistortionType);
        c.previousType = static_cast<shapetaker::DistortionEngine::Type>(oldDistortionType);

        float distKnob = getModulatedUnitParam(DIST_PARAM, DIST_CV_INPUT, DIST_ATT_PARAM);

        // The detector takes raw volts and measures the signal's excursion
        // from zero, so a +/-5 V audio sidechain and a 0-10 V envelope both
        // reach full scale. See SidechainDetector::process().
        float envelope = detector.process(inputs[SIDECHAIN_INPUT].getVoltage());

        float rawDist = distKnob;
        if (inputs[SIDECHAIN_INPUT].isConnected())
            applySidechainMode(envelope, distKnob, drive, mix, rawDist, c.drive, c.mix, c.duck);
        else {
            c.drive = drive;
            c.mix = mix;
        }

        // Slewed so a stepped CV or a fast knob cannot click the crossfade.
        c.distBase = distortionSlew.process(args.sampleTime, clampUnit(rawDist));

        c.contrast = clamp(params[CONTRAST_PARAM].getValue() +
            (inputs[CONTRAST_CV_INPUT].isConnected()
                ? normalizeBipolarCV(inputs[CONTRAST_CV_INPUT].getVoltage()) : 0.f),
            BIPOLAR_MIN, BIPOLAR_MAX);
        c.tilt = clamp(params[TILT_PARAM].getValue() +
            (inputs[TILT_CV_INPUT].isConnected()
                ? normalizeBipolarCV(inputs[TILT_CV_INPUT].getVoltage()) : 0.f),
            BIPOLAR_MIN, BIPOLAR_MAX);

        // With MIX shut the wet result is multiplied by zero, so the engines,
        // the oversamplers and the makeup loop are all pure waste — and at 16
        // voices they are most of the module's CPU.
        c.mixOpen = c.mix > MIX_BYPASS_THRESHOLD;

        // The control-motion detector watches the *base* depth. CONTRAST moves
        // the depth as well, but it is driven by program level, which is the
        // one thing this detector must not react to.
        updateControlMotion(smoothstepUnit(c.distBase / DISTORTION_ONSET_RANGE));
        return c;
    }

    // Control-motion detector. distOnset is the dry/wet crossfade coefficient,
    // and it is what slams the wet level; tracking its rate of change tells the
    // makeup loop that the jump it is about to see is control-driven rather
    // than program material, so it can correct fast without becoming
    // level-sensitive. Held briefly after the move so the envelopes converge.
    void updateControlMotion(float distOnset) {
        float onsetDelta = fabsf(distOnset - prevDistortionOnset);
        prevDistortionOnset = distOnset;
        controlMotion = fmaxf(clampUnit(onsetDelta * controlMotionScale),
                              controlMotion - controlMotionDecay);
    }

    // One stereo side of one voice: distortion, power tracking, adaptive
    // makeup, wet/dry mix, output conditioning.
    float processChannel(ChannelState& cs, const Controls& c, const WetMix& w,
                         float vca, float preDriveBoost) {
        if (!w.active) {
            // Nothing downstream of the VCA can contribute; mixMakeup is 1
            // whenever mix is shut, so this is the same arithmetic with the
            // dead terms removed.
            return softLimit(vca * w.mixMakeup);
        }

        float normalized = (vca * preDriveBoost * w.drivePreGain) * (1.0f / NOMINAL_LEVEL);
        float wetNorm = processDistortionPath(cs.engine, cs.oversampler,
                                              normalized, w.distAmount, c.type);
        if (c.typeBlend < 1.0f) {
            float oldWetNorm = processDistortionPath(cs.engineOld, cs.oversamplerOld,
                                                     normalized, w.distAmount, c.previousType);
            wetNorm = rack::math::crossfade(oldWetNorm, wetNorm, c.typeBlend);
        }
        float wet = rack::math::crossfade(vca, wetNorm * NOMINAL_LEVEL, w.distOnset);

        // Track power envelopes for wet/dry auto-compensation. Both envelopes
        // take the fast-attack path only on large power jumps (see
        // LEVEL_JUMP_RATIO): steady program tracks exactly like the plain
        // smoothing, note onsets move clean and wet together (ratio stays put),
        // and a distortion-knob loudness jump — which moves only the wet side —
        // is caught in milliseconds. controlMotion blends both toward the fast
        // coefficient while DIST is moving in either direction, because the
        // signal tests are one-sided and only catch rising level.
        const float makeupMinPower = MAKEUP_MIN_LEVEL * MAKEUP_MIN_LEVEL;
        float cleanPower = vca * vca;
        float wetPower = wet * wet;
        float cleanCoeff = (cleanPower > cs.cleanPow * LEVEL_JUMP_RATIO) ? levelAttackCoeff : levelSmoothCoeff;
        cleanCoeff += (levelAttackCoeff - cleanCoeff) * controlMotion;
        cs.cleanPow += (cleanPower - cs.cleanPow) * cleanCoeff + 1e-18f;
        float wetCoeff = (wetPower > cs.wetPow * LEVEL_JUMP_RATIO) ? levelAttackCoeff : levelSmoothCoeff;
        wetCoeff += (levelAttackCoeff - wetCoeff) * controlMotion;
        cs.wetPow += (wetPower - cs.wetPow) * wetCoeff + 1e-18f;

        float desiredGain = 1.0f;
        if (w.makeupAmount > MAKEUP_ACTIVE_THRESHOLD && cs.wetPow > makeupMinPower)
            desiredGain = (cs.cleanPow > makeupMinPower) ? std::sqrt(cs.cleanPow / cs.wetPow) : 1.0f;
        desiredGain = clamp(desiredGain, MAKEUP_GAIN_MIN, MAKEUP_GAIN_MAX);
        // Limiter-style: large reductions apply fast; ordinary ripple and
        // recovery keep the original lazy smoothing.
        float gainCoeff = (desiredGain < cs.makeupGain * MAKEUP_DROP_RATIO) ? makeupAttackCoeff : makeupSmoothCoeff;
        gainCoeff += (makeupAttackCoeff - gainCoeff) * controlMotion;
        cs.makeupGain += (desiredGain - cs.makeupGain) * gainCoeff;

        // The adaptive makeup gain level-matches all distortion types to the
        // clean signal; no per-type boost is needed.
        float compensated = wet * rack::math::crossfade(1.0f, cs.makeupGain, w.makeupAmount);

        float output = vca * (1.0f - c.mix) + compensated * c.mix;
        output *= w.mixMakeup;

        if (!std::isfinite(output))
            output = 0.0f;
        return softLimit(output);
    }

    // Per-voice VCA gain: knob plus polyphonic CV, response curve, smoothing.
    float voiceVcaGain(int ch, float knobGain, bool exponential, bool initialize) {
        float gain = knobGain;
        if (inputs[VCA_CV_INPUT].isConnected())
            gain += clamp(normalizeCV10V(inputs[VCA_CV_INPUT].getPolyVoltage(ch)),
                          BIPOLAR_MIN, BIPOLAR_MAX);
        gain = clamp(gain, UNIT_MIN, VCA_GAIN_MAX);
        if (exponential)
            gain *= gain;

        VoiceState& vs = voiceState[ch];
        if (initialize)
            vs.smoothedVcaGain = gain;
        else
            vs.smoothedVcaGain += (gain - vs.smoothedVcaGain) * vcaSmoothCoeff;
        return vs.smoothedVcaGain;
    }

    void processVoice(int ch, const Controls& c, bool linked, float vcaGain) {
        VoiceState& vs = voiceState[ch];

        float inputL = inputs[AUDIO_L_INPUT].getPolyVoltage(ch);
        float inputR = linked ? inputL
            : (inputs[AUDIO_R_INPUT].isConnected() ? inputs[AUDIO_R_INPUT].getPolyVoltage(ch) : inputL);

        float baseL = inputL * vcaGain;
        float baseR = inputR * vcaGain;

        // Aggression: a hot signal through a wide-open VCA pushes a little
        // extra gain and drive into the distortion.
        float openFactor = clamp((vcaGain - VCA_OPEN_START) / VCA_OPEN_RANGE, UNIT_MIN, UNIT_MAX);
        float signalPeak = fmaxf(fabsf(baseL), fabsf(baseR));
        float aggressionCoeff = (signalPeak > vs.aggressionEnv) ? aggressionAttackCoeff : aggressionReleaseCoeff;
        vs.aggressionEnv += (signalPeak - vs.aggressionEnv) * aggressionCoeff;
        float hotSignal = clamp((vs.aggressionEnv - HOT_SIGNAL_START_V) / HOT_SIGNAL_RANGE_V, UNIT_MIN, UNIT_MAX);
        float aggression = openFactor * hotSignal;
        float aggressionGain = 1.0f + aggression * AGGRESSION_GAIN_SCALE;
        float preDriveBoost = 1.0f + aggression * PRE_DRIVE_BOOST_SCALE;

        // CONTRAST: the voice's own loudness pushes the distortion depth
        // either side of the DIST knob. Positive makes loud passages dirty and
        // *cleans up* quiet ones; negative does the reverse, so a note grits up
        // as it decays. It reads the same envelope the aggression feature
        // already tracks, measured against nominal level rather than against
        // the aggression feature's much higher threshold.
        //
        // The level term is centred on 0.5 so the whole expression is linear in
        // c.contrast. The original branched on the sign and both branches
        // returned a positive offset, which meant CONTRAST could only ever add
        // dirt: an LFO into CONTRAST_CV came out half-wave rectified (at full
        // level the negative half did nothing at all, and at half level both
        // halves gave the same value, so the modulation lost its direction).
        //
        // Per voice, not global: in a chord this lets a quiet note break up
        // while a loud one stays clean, which is the whole reason every voice
        // owns its own engines.
        float level = clamp(vs.aggressionEnv / CONTRAST_FULL_LEVEL_V, UNIT_MIN, UNIT_MAX);
        float contrastAdd = c.contrast * (level - 0.5f) * 2.0f * CONTRAST_RANGE;
        float voiceDist = clamp(c.distBase + contrastAdd, UNIT_MIN, UNIT_MAX);

        // TILT splits that depth across the two sides, so the same input comes
        // back with one side dirtier than the other. Everything before this
        // point is identical L and R, which is what made the module dual-mono.
        //
        // The pair slides back inside [0,1] rather than letting the clamp eat
        // whichever side runs off the end. Without it the same TILT setting
        // gave a different spread depending on where DIST sat — 0.25 at either
        // rail against 0.50 in the middle — so tilt read as a stereo effect
        // that faded out as you turned the distortion up. The cost is that
        // near the rails the mean depth moves with TILT, which is unavoidable:
        // nothing can be dirtier than full.
        static_assert(TILT_RANGE <= 0.5f, "tilt centre clamp inverts past 0.5");
        float tiltOffset = c.tilt * TILT_RANGE;
        float tiltCentre = clamp(voiceDist, fabsf(tiltOffset), UNIT_MAX - fabsf(tiltOffset));
        WetMix wetL = deriveWetMix(c, tiltCentre - tiltOffset);
        WetMix wetR = deriveWetMix(c, tiltCentre + tiltOffset);

        // Give the engines a fresh start when the wet path re-engages —
        // whether it was DIST, CONTRAST or MIX that had it shut. Their filter
        // and ADAA history is as stale as the moment they stopped being
        // called, and the first secant off a stale sample is a step.
        if (!wetL.active && !wetR.active) {
            vs.wasDistortionBypassed = true;
        } else if (vs.wasDistortionBypassed) {
            vs.resetDistortion();
            vs.wasDistortionBypassed = false;
        }

        outputs[AUDIO_L_OUTPUT].setVoltage(
            processChannel(vs.left, c, wetL, baseL * aggressionGain, preDriveBoost), ch);
        outputs[AUDIO_R_OUTPUT].setVoltage(
            processChannel(vs.right, c, wetR, baseR * aggressionGain, preDriveBoost), ch);
    }

    // Adaptive smoothing on the values the jewels read, so an audio-rate CV on
    // DIST/DRIVE/MIX does not make them flicker. Cheap, and it has to run every
    // sample because the rate test is a per-sample difference; only the
    // expensive part of the display (updateLights) is divided down.
    void updateDisplaySmoothers(const Controls& c, const ProcessArgs& args) {
        float distRate = fabsf(c.distBase - prevDistDisplay) / args.sampleTime;
        float driveRate = fabsf(c.drive - prevDriveDisplay) / args.sampleTime;
        float mixRate = fabsf(c.mix - prevMixDisplay) / args.sampleTime;
        prevDistDisplay = c.distBase;
        prevDriveDisplay = c.drive;
        prevMixDisplay = c.mix;

        // Good response up to 10 Hz, averaging above it.
        smoothedDistDisplay += (c.distBase - smoothedDistDisplay) *
            ((distRate > RATE_THRESHOLD_HZ10) ? displaySmoothSlow : displaySmoothFast);
        smoothedDriveDisplay += (c.drive - smoothedDriveDisplay) *
            ((driveRate > RATE_THRESHOLD_HZ10) ? displaySmoothSlow : displaySmoothFast);
        smoothedMixDisplay += (c.mix - smoothedMixDisplay) *
            ((mixRate > RATE_THRESHOLD_HZ10) ? displaySmoothSlow : displaySmoothFast);
    }

    // Highest effective VCA gain across the active voices, mirroring the audio
    // path exactly — including the VCA_GAIN_MAX clamp and the square that the
    // exponential curve applies afterwards — so CV above unity is reported
    // rather than clipped away before it is ever displayed.
    float peakVcaGain(int channels, float knobGain, bool exponential) {
        if (!inputs[VCA_CV_INPUT].isConnected()) {
            float gain = clamp(knobGain, UNIT_MIN, VCA_GAIN_MAX);
            return exponential ? gain * gain : gain;
        }
        float peak = 0.0f;
        for (int ch = 0; ch < channels; ++ch) {
            float cv = clamp(normalizeCV10V(inputs[VCA_CV_INPUT].getPolyVoltage(ch)),
                             BIPOLAR_MIN, BIPOLAR_MAX);
            float gain = clamp(knobGain + cv, UNIT_MIN, VCA_GAIN_MAX);
            if (exponential)
                gain *= gain;
            peak = fmaxf(peak, gain);
        }
        return peak;
    }

    void updateLights(int channels, float knobGain, bool exponential, float duck, float dt) {
        // ---- Distortion jewel ------------------------------------------
        // Product-based, so it reflects the distortion actually heard, plus a
        // small peak hint so any single control at ~half shows a subtle glow.
        // The three terms are the post-sidechain values: in Enhancement mode an
        // idle sidechain means no distortion, and the jewel has to say so.
        float product = smoothedDistDisplay * smoothedDriveDisplay * smoothedMixDisplay;
        float peak = std::max(smoothedDistDisplay,
                              std::max(smoothedDriveDisplay, smoothedMixDisplay));
        float intensity = clampUnit(product + peak * peak * LED_INTENSITY_PEAK_HINT);
        // Brighter overall while keeping darker base hues; >1.0 pre-clamp is
        // deliberate, for a stronger glow.
        float brightness = std::pow(intensity, LED_BRIGHTNESS_GAMMA) * LED_BRIGHTNESS_BOOST;

        float r, g, b;
        getDistortionTypeColor(currentDistortionType, r, g, b);
        lights[DIST_LED_R].setBrightness(clampUnit(r * brightness));
        lights[DIST_LED_G].setBrightness(clampUnit(g * brightness));
        lights[DIST_LED_B].setBrightness(clampUnit(b * brightness));

        // ---- Gain jewel -------------------------------------------------
        float gainLevel = peakVcaGain(channels, knobGain, exponential) * duck;
        const float maxDisplayGain = exponential ? VCA_GAIN_MAX * VCA_GAIN_MAX : VCA_GAIN_MAX;

        // Brightness covers 0..unity only, on a sqrt curve for low-end
        // visibility. Knob-only patches never exceed unity, so they look
        // exactly as they always have.
        float gainTarget = clamp(std::sqrt(fminf(gainLevel, UNIT_MAX)), UNIT_MIN, UNIT_MAX);
        // Past unity the jewel cannot get any brighter, so the CV-driven boost
        // region (up to 2x, or 4x through the exponential curve) reads as the
        // lens running hot toward white instead of simply pinning.
        float boostTarget = (maxDisplayGain > UNIT_MAX)
            ? clampUnit((gainLevel - UNIT_MAX) / (maxDisplayGain - UNIT_MAX))
            : UNIT_MIN;
        // dt is the divided interval, so the jewel slews at the same real-world
        // rate it did when this ran every sample.
        float coeff = clampUnit(1.0f - expf(-2.0f * (float)M_PI * GAIN_LED_RESPONSE_HZ * dt));
        smoothedGainLed += (gainTarget - smoothedGainLed) * coeff;
        smoothedGainBoost += (boostTarget - smoothedGainBoost) * coeff;

        using DisplayTheme = shapetaker::ui::ThemeManager::DisplayTheme;
        auto theme = static_cast<DisplayTheme::Theme>(getEffectiveGainJewelTheme());
        NVGcolor jewelColor = DisplayTheme::getLEDColor(theme);
        // Give Chiaroscuro's amber jewel a hotter, red-orange character while
        // leaving the shared amber palette unchanged for other modules.
        if (theme == DisplayTheme::AMBER)
            jewelColor = nvgRGB(255, 72, 16);
        // Stops short of pure white so the theme colour stays recognisable even
        // with the VCA CV driven fully hot.
        float whiteMix = smoothedGainBoost * GAIN_BOOST_WHITE_MIX;
        lights[GAIN_LED_R].setBrightness(rack::math::crossfade(jewelColor.r, UNIT_MAX, whiteMix) * smoothedGainLed);
        lights[GAIN_LED_G].setBrightness(rack::math::crossfade(jewelColor.g, UNIT_MAX, whiteMix) * smoothedGainLed);
        lights[GAIN_LED_B].setBrightness(rack::math::crossfade(jewelColor.b, UNIT_MAX, whiteMix) * smoothedGainLed);
    }

    void process(const ProcessArgs& args) override {
        // Voice count follows the wider of the two audio inputs.
        int channels = polyProcessor.updateChannels(
            {inputs[AUDIO_L_INPUT], inputs[AUDIO_R_INPUT]},
            {outputs[AUDIO_L_OUTPUT], outputs[AUDIO_R_OUTPUT]});

        bool initializeVoiceSmoothers = !smoothersInitialized;
        Controls c = buildControls(args);

        // Coming back from the MIX bypass, the power envelopes and the makeup
        // gain are as stale as the moment they were parked. Forcing the
        // control-motion flag hands them the fast coefficients for the hold
        // window so they reconverge in milliseconds instead of a tenth of a
        // second of uncompensated wet signal.
        bool wetReachable = c.mixOpen &&
            (c.distBase > DISTORTION_BYPASS_THRESHOLD || c.contrast != 0.f);
        if (wetReachable && wetPathWasBypassed)
            controlMotion = 1.0f;
        wetPathWasBypassed = !wetReachable;

        updateDisplaySmoothers(c, args);

        bool linked = params[LINK_PARAM].getValue() > SWITCH_ON_THRESHOLD;
        float knobGain = params[VCA_PARAM].getValue();
        bool exponential = params[RESPONSE_PARAM].getValue() > SWITCH_ON_THRESHOLD;

        for (int ch = 0; ch < channels; ch++)
            processVoice(ch, c, linked,
                voiceVcaGain(ch, knobGain, exponential, initializeVoiceSmoothers) * c.duck);

        typeTransition = clampUnit(typeTransition + typeTransitionStep);

        if (lightDivider.process())
            updateLights(channels, knobGain, exponential, c.duck,
                         args.sampleTime * LIGHT_UPDATE_DIVISION);
    }

private:
    static void getDistortionTypeColor(int type, float& r, float& g, float& b) {
        switch (type) {
            case 0: r = 0.09f; g = 0.45f; b = 0.38f; break; // Hard Clip  — teal
            case 1: r = 0.20f; g = 0.50f; b = 0.50f; break; // Tube Sat   — aqua
            case 2: r = 0.18f; g = 0.38f; b = 0.58f; break; // Wave Fold  — cyan blue
            case 3: r = 0.13f; g = 0.25f; b = 0.58f; break; // Bit Crush  — deep blue
            case 4: r = 0.38f; g = 0.17f; b = 0.58f; break; // Ring Mod   — magenta purple
            default: r = 0.26f; g = 0.34f; b = 0.46f; break;
        }
    }
};

struct ChiaroscuroJewelLED : JewelLEDLarge {
    ChiaroscuroJewelLED() {
        box.size = mm2px(Vec(10.f, 10.f));
    }
};

// ---------------------------------------------------------------------------
// Distortion type placard
//
// A bronze scale plate riveted alongside the blade selector, engraving all five
// topologies against their switch positions. Static: the blade itself says
// which position is live, so the placard is a nameplate, not an indicator.
// Which side of the switch it sits on is the panel marker's business, not this
// widget's — only the shared centre x matters, see DETENT_PITCH_MM.
//
// It only fits because the VCA knob came down from 27mm to 22mm. At 27mm the
// knob bottomed out at y=34.0 against a blade top of 36.09 — 2.1mm, which holds
// nothing. At 22mm centred on y=19 (level with the jewels) it bottoms out at
// 30.0, opening a 6.09mm band. 22mm is also this codebase's documented large-
// knob size, so the shrink is a return to the house standard rather than a
// concession to the placard.
//
// **The labels sit on the blade's own detent pitch, not on a fraction of the
// placard.** `DETENT_PITCH_MM` is derived from the switch widget's geometry —
// a 24.15mm box with 9% margins, five positions 4.9507mm apart — so each label
// sits directly over the position it names and stays there even if the marker
// is scaled. It is the one measurement in this widget that belongs to a
// different widget, which is exactly why it must not become a fraction of this
// one. The placard is sized to fit that pitch, not the other way round.
// ---------------------------------------------------------------------------

struct ChiaroscuroTypePlacard : widget::Widget {
    // Fallback only; the live size comes from the marker's rx/ry, so everything
    // inside is a fraction of box.size and never absolute mm.
    static constexpr float PLACARD_W_MM = 26.0f;
    static constexpr float PLACARD_H_MM = 5.2f;

    // The blade's own detent spacing, in mm, derived from its widget geometry:
    // a 24.15mm box with 9% margins puts five positions 4.9507mm apart. Labels
    // are laid out on THIS pitch about the placard's centre, not on a fraction
    // of the placard width, so they stay locked to the switch even if the
    // marker is scaled. It is the one measurement here that belongs to another
    // widget, which is exactly why it must not become a fraction of this one.
    static constexpr float DETENT_PITCH_MM = 4.9507f;

    static constexpr float NAME_SIZE_MM = 1.85f;
    static constexpr float RIVET_MM     = 0.85f;
    static constexpr float CORNER_MM    = 0.55f;

    float cachedNameSize = 0.f;
    float cachedNameFor  = -1.f;

    ChiaroscuroTypePlacard() {
        box.size = mm2px(Vec(PLACARD_W_MM, PLACARD_H_MM));
    }

    // Four characters, not five. At the blade's 4.95mm detent pitch the label
    // budget is 4.26mm, where "CRUSH" measures 1.21mm — under the panel's 1.5mm
    // engraving standard. Dropping to "CRSH" makes RING the longest label and
    // buys every one of them 1.53mm. Three-letter codes would reach 1.92mm but
    // cost all five their readability as words; only this one is abbreviated.
    static const char* const* names() {
        static const char* t[Chiaroscuro::DISTORTION_TYPE_COUNT] =
            {"CLIP", "SAT", "FOLD", "CRSH", "RING"};
        return t;
    }

    // Held, not looked up per call. engrave() runs five times a frame and
    // asset::system() builds a fresh path string on each one before loadFont
    // even reaches its cache.
    std::shared_ptr<Font> font;

    std::shared_ptr<Font> placardFont() {
        if (!font)
            font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
        return font;
    }

    // Engraved text: a dark groove with a pale bronze lip catching light on its
    // lower edge. Drawn as two passes rather than one flat fill, because flat
    // text on metal reads as printed and this panel's legends are all struck.
    void engrave(NVGcontext* vg, const char* text, float x, float y,
                 float size, float depth, int alpha) {
        std::shared_ptr<Font> font = placardFont();
        if (!font)
            return;
        nvgFontFaceId(vg, font->handle);
        nvgFontSize(vg, size);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFillColor(vg, nvgRGBA(0xe8, 0xd2, 0xa4, (unsigned char)(alpha * 0.42f)));
        nvgText(vg, x, y + depth, text, nullptr);
        nvgFillColor(vg, nvgRGBA(0x2a, 0x1c, 0x0c, (unsigned char)alpha));
        nvgText(vg, x, y, text, nullptr);
    }

    // One size for every label, fitted to the widest. Fitting per cell would
    // shrink only CRUSH and step the row between two sizes.
    float nameSize(NVGcontext* vg, float cellWidth) {
        if (cachedNameFor == cellWidth)
            return cachedNameSize;
        float size = mm2px(NAME_SIZE_MM);
        std::shared_ptr<Font> font = placardFont();
        if (font) {
            nvgFontFaceId(vg, font->handle);
            nvgFontSize(vg, size);
            float widest = 0.f;
            for (int i = 0; i < Chiaroscuro::DISTORTION_TYPE_COUNT; i++)
                widest = std::max(widest, nvgTextBounds(vg, 0.f, 0.f, names()[i], nullptr, nullptr));
            if (widest > cellWidth && widest > 0.f)
                size *= cellWidth / widest;
        }
        cachedNameSize = size;
        cachedNameFor = cellWidth;
        return size;
    }

    // Deterministic speckle. A fixed hash rather than random(), so the dust
    // does not crawl between frames.
    static float dust01(int i) {
        uint32_t h = (uint32_t)i * 2654435761u;
        h ^= h >> 15;
        h *= 2246822519u;
        h ^= h >> 13;
        return (float)(h & 0xffffu) / 65535.f;
    }

    void draw(const DrawArgs& args) override {
        NVGcontext* vg = args.vg;
        float w = box.size.x;
        float h = box.size.y;
        float scale = w / mm2px(PLACARD_W_MM);
        float r = mm2px(CORNER_MM) * scale;

        nvgSave(vg);

        // Seat shadow, so the plate sits on the panel rather than floating.
        NVGpaint seat = nvgBoxGradient(vg, 0.f, h * 0.10f, w, h, r, h * 0.30f,
                                       nvgRGBA(0, 0, 0, 105), nvgRGBA(0, 0, 0, 0));
        nvgBeginPath(vg);
        nvgRect(vg, -h * 0.5f, -h * 0.35f, w + h, h * 1.9f);
        nvgRoundedRect(vg, 0.f, 0.f, w, h, r);
        nvgPathWinding(vg, NVG_HOLE);
        nvgFillPaint(vg, seat);
        nvgFill(vg);

        // Bronze body, on the panel's own brassNut ramp: c9a34d / 7a5a2a /
        // 3d2a12. Two stops top-to-bottom with the highlight held off the very
        // top edge, which is what makes it read as rolled metal and not a
        // gradient swatch.
        nvgBeginPath(vg);
        nvgRoundedRect(vg, 0.f, 0.f, w, h, r);
        NVGpaint body = nvgLinearGradient(vg, 0.f, 0.f, 0.f, h,
                                          nvgRGB(0x78, 0x5a, 0x2f), nvgRGB(0x30, 0x20, 0x0e));
        nvgFillPaint(vg, body);
        nvgFill(vg);

        // Catch light along the top third.
        nvgBeginPath(vg);
        nvgRoundedRect(vg, 0.f, 0.f, w, h, r);
        NVGpaint catchLight = nvgLinearGradient(vg, 0.f, h * 0.05f, 0.f, h * 0.42f,
                                                nvgRGBA(0xc9, 0xa3, 0x4d, 88),
                                                nvgRGBA(0xc9, 0xa3, 0x4d, 0));
        nvgFillPaint(vg, catchLight);
        nvgFill(vg);

        // Dust: a cool grey film that settles heaviest along the bottom lip and
        // into the corners. Warm bronze under a cool film is what reads as
        // aged; tinting the bronze itself just makes it look muddy.
        nvgBeginPath(vg);
        nvgRoundedRect(vg, 0.f, 0.f, w, h, r);
        NVGpaint film = nvgLinearGradient(vg, 0.f, h * 0.18f, 0.f, h,
                                          nvgRGBA(0xb8, 0xae, 0x9c, 0),
                                          nvgRGBA(0xa8, 0xa0, 0x92, 108));
        nvgFillPaint(vg, film);
        nvgFill(vg);

        nvgBeginPath(vg);
        nvgRoundedRect(vg, 0.f, 0.f, w, h, r);
        NVGpaint grime = nvgBoxGradient(vg, w * 0.10f, h * 0.10f, w * 0.80f, h * 0.80f,
                                        r, h * 0.62f,
                                        nvgRGBA(0x1a, 0x12, 0x08, 0),
                                        nvgRGBA(0x1a, 0x12, 0x08, 150));
        nvgFillPaint(vg, grime);
        nvgFill(vg);

        // A flat grey wash over everything, weak but even. The gradients alone
        // still read as clean metal; what makes bronze look old is that its
        // whole surface has lost saturation, not just its shadows.
        nvgBeginPath(vg);
        nvgRoundedRect(vg, 0.f, 0.f, w, h, r);
        nvgFillColor(vg, nvgRGBA(0x9a, 0x93, 0x86, 34));
        nvgFill(vg);

        // Speckle.
        nvgSave(vg);
        nvgIntersectScissor(vg, 0.f, 0.f, w, h);
        for (int i = 0; i < 46; i++) {
            float px = dust01(i * 3 + 1) * w;
            float py = dust01(i * 3 + 2) * h;
            float pr = (0.20f + dust01(i * 3 + 3) * 0.55f) * scale;
            int a = (int)(18.f + dust01(i * 7 + 5) * 42.f);
            nvgBeginPath(vg);
            nvgCircle(vg, px, py, pr);
            nvgFillColor(vg, (i & 1) ? nvgRGBA(0xd8, 0xd0, 0xc0, (unsigned char)a)
                                     : nvgRGBA(0x24, 0x1a, 0x0e, (unsigned char)a));
            nvgFill(vg);
        }
        nvgRestore(vg);

        // Milled edges.
        nvgBeginPath(vg);
        nvgRoundedRect(vg, 0.45f, 0.45f, w - 0.9f, h - 0.9f, r - 0.25f);
        nvgStrokeWidth(vg, 0.7f);
        nvgStrokeColor(vg, nvgRGBA(0xe0, 0xc4, 0x8a, 62));
        nvgStroke(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, 0.f, 0.f, w, h, r);
        nvgStrokeWidth(vg, 0.9f);
        nvgStrokeColor(vg, nvgRGBA(0x14, 0x0d, 0x06, 165));
        nvgStroke(vg);

        // One centred row on the blade's detent pitch, so each label sits
        // directly over the position it names. That alignment carries the
        // mapping, which is why there are no position numerals: with the labels
        // this precisely placed the numerals were redundant, and they cost the
        // row more than half its height.
        int count = Chiaroscuro::DISTORTION_TYPE_COUNT;
        float pitch = mm2px(DETENT_PITCH_MM);
        float ns = nameSize(vg, pitch * 0.86f);

        for (int i = 0; i < count; i++) {
            float cx = w * 0.5f + ((float)i - (float)(count / 2)) * pitch;
            engrave(vg, names()[i], cx, h * 0.5f, ns, 0.55f * scale, 232);
        }

        drawRivets(vg, scale);

        nvgRestore(vg);
        Widget::draw(args);
    }

private:
    // Four corner rivets. The end screws these replaced could not survive the
    // narrower plate: at the blade's width the outermost labels reach to within
    // 1.1mm of the edge, and a screw big enough to read would have sat on CLIP
    // and RING. Corner rivets clear the single centred label row vertically
    // instead of fighting it horizontally.
    void drawRivets(NVGcontext* vg, float scale) {
        float w = box.size.x;
        float h = box.size.y;
        float d = mm2px(RIVET_MM) * scale;
        float rr = mm2px(0.40f) * scale;
        const Vec at[4] = {Vec(d, d), Vec(w - d, d), Vec(d, h - d), Vec(w - d, h - d)};
        for (int i = 0; i < 4; i++) {
            nvgBeginPath(vg);
            nvgCircle(vg, at[i].x, at[i].y + 0.25f * scale, rr);
            nvgFillColor(vg, nvgRGBA(0, 0, 0, 95));
            nvgFill(vg);

            nvgBeginPath(vg);
            nvgCircle(vg, at[i].x, at[i].y, rr);
            NVGpaint head = nvgLinearGradient(vg, at[i].x, at[i].y - rr,
                                              at[i].x, at[i].y + rr,
                                              nvgRGB(0xd2, 0xb0, 0x6a), nvgRGB(0x55, 0x3c, 0x1a));
            nvgFillPaint(vg, head);
            nvgFill(vg);
            nvgStrokeWidth(vg, 0.45f);
            nvgStrokeColor(vg, nvgRGBA(0x14, 0x0d, 0x06, 150));
            nvgStroke(vg);
        }
    }
};

struct ChiaroscuroWidget : ShapetakerModuleWidget {

    void appendContextMenu(Menu* menu) override {
        Chiaroscuro* module = dynamic_cast<Chiaroscuro*>(this->module);
        if (!module)
            return;

        menu->addChild(new MenuSeparator);
        menu->addChild(createMenuLabel("Oversampling"));
        menu->addChild(createCheckMenuItem("1x", "", [=]{ return module->oversampleFactor == 1; }, [=]{ module->setOversampleFactor(1); }));
        menu->addChild(createCheckMenuItem("2x", "", [=]{ return module->oversampleFactor == 2; }, [=]{ module->setOversampleFactor(2); }));
        menu->addChild(createCheckMenuItem("4x", "", [=]{ return module->oversampleFactor == 4; }, [=]{ module->setOversampleFactor(4); }));
        menu->addChild(createCheckMenuItem("8x (High Quality)", "", [=]{ return module->oversampleFactor == 8; }, [=]{ module->setOversampleFactor(8); }));

        menu->addChild(new MenuSeparator);
        menu->addChild(createMenuLabel("Sidechain Mode"));
        menu->addChild(createCheckMenuItem("Enhancement (Trigger)", "", [=]{ return module->sidechainMode == Chiaroscuro::SIDECHAIN_ENHANCEMENT; }, [=]{ module->sidechainMode = Chiaroscuro::SIDECHAIN_ENHANCEMENT; }));
        menu->addChild(createCheckMenuItem("Ducking (Inverse)",     "", [=]{ return module->sidechainMode == Chiaroscuro::SIDECHAIN_DUCKING;     }, [=]{ module->sidechainMode = Chiaroscuro::SIDECHAIN_DUCKING;     }));
        menu->addChild(createCheckMenuItem("Direct Control",        "", [=]{ return module->sidechainMode == Chiaroscuro::SIDECHAIN_DIRECT;      }, [=]{ module->sidechainMode = Chiaroscuro::SIDECHAIN_DIRECT;      }));
        menu->addChild(createCheckMenuItem("Duck Level (classic)",   "", [=]{ return module->sidechainMode == Chiaroscuro::SIDECHAIN_DUCK_LEVEL; }, [=]{ module->sidechainMode = Chiaroscuro::SIDECHAIN_DUCK_LEVEL; }));

        using DisplayTheme = shapetaker::ui::ThemeManager::DisplayTheme;

        menu->addChild(new MenuSeparator);
        DisplayTheme::addThemeMenu(
            menu,
            [=] { return module->useSharedGainJewelTheme; },
            [=](bool follow) {
                module->useSharedGainJewelTheme = follow;
                module->sharedGainJewelThemeRevisionSeen = DisplayTheme::getSharedThemeRevision();
            },
            [=] { return module->gainJewelTheme; },
            [=](int theme) { module->gainJewelTheme = theme; });
    }

    ChiaroscuroWidget(Chiaroscuro* module) {
        setModule(module);
        auto svgPath = asset::plugin(pluginInstance, "res/panels/Chiaroscuro.svg");
        setPanel(APP->window->loadSvg(svgPath));
        auto wearOverlay = new shapetaker::ui::PanelWearOverlay();
        wearOverlay->box.size = box.size;
        addChild(wearOverlay);

        using LayoutHelper = shapetaker::ui::LayoutHelper;

        LayoutHelper::ScrewPositions::addStandardScrews<ScrewJetBlack>(this, box.size.x);
        addAlchemicalBadge(this, 39); // Leviathan Cross

        LayoutHelper::PanelSVGParser parser(svgPath);
        auto centerPx = LayoutHelper::createCenterPxHelper(parser);

        // Panel grid (14 HP): five slots at 12.5mm pitch across the 71.12mm panel.
        //   S1 10.56   S2 23.06   S3 35.56   S4 48.06   S5 60.56
        // The knob columns are S1/S3/S5 (25mm apart). CONTRAST and TILT take
        // S2/S4 and interleave with the CV jacks, because the panel has no
        // spare vertical room for a row of their own.

        // Jewel LEDs
        addChild(createLightCentered<ChiaroscuroJewelLED>(
            centerPx("gain_led", 10.560f, 19.000f), module, Chiaroscuro::GAIN_LED_R));
        addChild(createLightCentered<ChiaroscuroJewelLED>(
            centerPx("dist_amt_led", 60.560f, 19.000f), module, Chiaroscuro::DIST_LED_R));

        // Main VCA knob — Vintage Large (22mm). It was XLarge (27mm), which
        // left only 2.1mm between the knob and the blade switch and so no room
        // for the type placard anywhere in that column. 22mm is the documented
        // large-knob size for this plugin, so this is a return to the house
        // standard rather than a concession to the placard.
        addKnobWithShadow(this, createParamCentered<ShapetakerKnobVintageLarge>(centerPx("vca-knob", 35.560f, 17.814f), module, Chiaroscuro::VCA_PARAM));

        // Distortion type selector: analog blade switch with 6 positions
        auto* selector = createParamCentered<ShapetakerBladeDistortionSelector>(centerPx("dist-type-select", 35.560f, 40.000f), module, Chiaroscuro::TYPE_PARAM);
        selector->drawDetents = true;
        addParam(selector);

        // Distortion type placard, riveted above the blade selector. Position
        // AND size come from the marker ellipse (cx/cy and rx/ry), so it can be
        // dragged and scaled in Inkscape; the marker is display:none, so unhide
        // it in Object > Objects... to grab it on canvas.
        //
        // The placard is engraved once and never changes, but its speckle loop
        // alone is 46 circles — around 250 nanovg calls a frame for a static
        // image. A FramebufferWidget rasterises it once and blits thereafter;
        // it is never marked dirty because nothing in it can change.
        {
            auto* placard = new ChiaroscuroTypePlacard();
            std::string tag = parser.findTagForId("dist-type-placard");
            float rx = LayoutHelper::PanelSVGParser::getAttr(
                tag, "rx", ChiaroscuroTypePlacard::PLACARD_W_MM * 0.5f);
            float ry = LayoutHelper::PanelSVGParser::getAttr(
                tag, "ry", ChiaroscuroTypePlacard::PLACARD_H_MM * 0.5f);
            placard->box.size = mm2px(Vec(rx * 2.f, ry * 2.f));
            placard->box.pos = Vec(0.f, 0.f);

            auto* placardFb = new widget::FramebufferWidget();
            placardFb->box.size = placard->box.size;
            placardFb->box.pos = centerPx("dist-type-placard", 35.560f, 42.663f)
                                 .minus(placard->box.size.div(2.f));
            placardFb->addChild(placard);
            addChild(placardFb);
        }

        // Toggle switches
        addParam(createParamCentered<ShapetakerDarkToggleOffPos4>(centerPx("lin-lr-switch",  10.560f, 36.000f), module, Chiaroscuro::LINK_PARAM));
        addParam(createParamCentered<ShapetakerDarkToggleOffPos4>(centerPx("lin-exp-switch", 60.560f, 36.000f), module, Chiaroscuro::RESPONSE_PARAM));

        // Section knobs — Vintage SmallMedium (15mm)
        addKnobWithShadow(this, createParamCentered<ShapetakerKnobVintageSmallMedium>(centerPx("dist-knob",  10.560f, 53.500f), module, Chiaroscuro::DIST_PARAM));
        addKnobWithShadow(this, createParamCentered<ShapetakerKnobVintageSmallMedium>(centerPx("drive-knob", 35.560f, 53.500f), module, Chiaroscuro::DRIVE_PARAM));
        addKnobWithShadow(this, createParamCentered<ShapetakerKnobVintageSmallMedium>(centerPx("mix-knob",   60.560f, 53.500f), module, Chiaroscuro::MIX_PARAM));

        // Attenuverters
        addKnobWithShadow(this, createParamCentered<ShapetakerAttenuverterOscilloscope>(centerPx("dist-atten",  10.560f, 70.500f), module, Chiaroscuro::DIST_ATT_PARAM));
        addKnobWithShadow(this, createParamCentered<ShapetakerAttenuverterOscilloscope>(centerPx("drive-atten", 35.560f, 70.500f), module, Chiaroscuro::DRIVE_ATT_PARAM));
        addKnobWithShadow(this, createParamCentered<ShapetakerAttenuverterOscilloscope>(centerPx("mix-atten",   60.560f, 70.500f), module, Chiaroscuro::MIX_ATT_PARAM));

        // Contrast and stereo tilt. Both are bipolar with a centred rest
        // position, so they wear the attenuverter knob.
        addKnobWithShadow(this, createParamCentered<ShapetakerAttenuverterOscilloscope>(
            centerPx("contrast-knob", 23.060f, 88.000f), module, Chiaroscuro::CONTRAST_PARAM));
        addKnobWithShadow(this, createParamCentered<ShapetakerAttenuverterOscilloscope>(
            centerPx("tilt-knob",     48.060f, 88.000f), module, Chiaroscuro::TILT_PARAM));

        // CV inputs. DIST/DRIVE/MIX stay under their own columns; CONTRAST
        // and TILT sit under their knobs, so the row fills all five slots.
        addInput(createInputCentered<ShapetakerBNCPort>(centerPx("dist-cv",      10.560f,  88.000f), module, Chiaroscuro::DIST_CV_INPUT));
        addInput(createInputCentered<ShapetakerBNCPort>(centerPx("drive-cv",     35.560f,  88.000f), module, Chiaroscuro::DRIVE_CV_INPUT));
        addInput(createInputCentered<ShapetakerBNCPort>(centerPx("mix-cv",       60.560f,  88.000f), module, Chiaroscuro::MIX_CV_INPUT));
        addInput(createInputCentered<ShapetakerBNCPort>(centerPx("vca-cv",              10.560f, 101.500f), module, Chiaroscuro::VCA_CV_INPUT));
        addInput(createInputCentered<ShapetakerBNCPort>(centerPx("contrast-cv",         23.060f, 101.500f), module, Chiaroscuro::CONTRAST_CV_INPUT));
        addInput(createInputCentered<ShapetakerBNCPort>(centerPx("dist-type-cv",        35.560f, 101.500f), module, Chiaroscuro::TYPE_CV_INPUT));
        addInput(createInputCentered<ShapetakerBNCPort>(centerPx("tilt-cv",             48.060f, 101.500f), module, Chiaroscuro::TILT_CV_INPUT));
        addInput(createInputCentered<ShapetakerBNCPort>(centerPx("sidechain-detect-cv", 60.560f, 101.500f), module, Chiaroscuro::SIDECHAIN_INPUT));

        // Audio I/O
        addInput(createInputCentered<ShapetakerBNCPort>(centerPx("audio-in-l",  10.560f, 114.500f), module, Chiaroscuro::AUDIO_L_INPUT));
        addInput(createInputCentered<ShapetakerBNCPort>(centerPx("audio-in-r",  23.060f, 114.500f), module, Chiaroscuro::AUDIO_R_INPUT));
        addOutputWithHalo<ShapetakerBNCPort>(this, centerPx("audio-out-l", 48.060f, 114.500f), module, Chiaroscuro::AUDIO_L_OUTPUT);
        addOutputWithHalo<ShapetakerBNCPort>(this, centerPx("audio-out-r", 60.560f, 114.500f), module, Chiaroscuro::AUDIO_R_OUTPUT);
    }
};

Model* modelChiaroscuro = createModel<Chiaroscuro, ChiaroscuroWidget>("Chiaroscuro");
