#include "plugin.hpp"
#include "ui/menu_helpers.hpp"
#include "ui/widgets.hpp"

#include <algorithm>
#include <cmath>

struct Specula : Module {
    enum ParamIds {
        NUM_PARAMS
    };
    enum InputIds {
        LEFT_INPUT,
        RIGHT_INPUT,
        NUM_INPUTS
    };
    enum OutputIds {
        LEFT_OUTPUT,
        RIGHT_OUTPUT,
        NUM_OUTPUTS
    };
    enum LightIds {
        LEFT_VU_LIGHT,
        RIGHT_VU_LIGHT,
        NUM_LIGHTS
    };

    dsp::VuMeter2 vuMeterLeft;
    dsp::VuMeter2 vuMeterRight;
    float leftNeedleDisplay = 0.f;
    float rightNeedleDisplay = 0.f;
    // Lamp off by default. The dial still reads at 0: the card goes dark and
    // the printed scale crosses to its pale ink, which is the whole point of
    // the crossfade in VintageVUMeterWidget. Turn it up in the context menu.
    float meterScreenBrightness = 0.f;

    Specula() {
        config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);
        vuMeterLeft.mode = dsp::VuMeter2::PEAK;
        vuMeterRight.mode = dsp::VuMeter2::PEAK;
        // Slower ballistic response for analog-style needle movement.
        vuMeterLeft.lambda = 5.f;
        vuMeterRight.lambda = 5.f;

        shapetaker::ui::LabelFormatter::normalizeModuleControls(this);
    }

    void process(const ProcessArgs& args) override {
        passThroughAudio(LEFT_INPUT, LEFT_OUTPUT);
        passThroughAudio(RIGHT_INPUT, RIGHT_OUTPUT);

        float leftPeak = getPeakVoltage(inputs[LEFT_INPUT]);
        float rightPeak = getPeakVoltage(inputs[RIGHT_INPUT]);

        float leftNeedle = computeNeedleNormalized(args.sampleTime, leftPeak, vuMeterLeft);
        float rightNeedle = computeNeedleNormalized(args.sampleTime, rightPeak, vuMeterRight);

        lights[LEFT_VU_LIGHT].setBrightness(applyNeedleBallistics(args.sampleTime, leftNeedle, leftNeedleDisplay));
        lights[RIGHT_VU_LIGHT].setBrightness(applyNeedleBallistics(args.sampleTime, rightNeedle, rightNeedleDisplay));
    }

private:
    void passThroughAudio(int inputId, int outputId) {
        // Pass every channel the cable carries. Metering must never cost the
        // patch voices: Specula sits inline, so a cap here silently drops the
        // channels above it on the way through.
        int channels = inputs[inputId].getChannels();
        outputs[outputId].setChannels(channels);
        for (int c = 0; c < channels; ++c) {
            outputs[outputId].setVoltage(inputs[inputId].getVoltage(c), c);
        }
    }

    float getPeakVoltage(Input& input) {
        int channels = input.getChannels();
        float peak = 0.f;
        for (int c = 0; c < channels; ++c) {
            peak = std::max(peak, std::fabs(input.getVoltage(c)));
        }
        return peak;
    }

    // Full scale is 10 V peak, because that is what Rack's own audio modules
    // use: AudioInterface divides by 10 before clamping to +/-1, so 10 V peak
    // in is 0 dBFS out. This was 5 V, which is the *nominal* line level and not
    // the clip point — that is a factor of two, so the dial read a flat 6 dB
    // low against an Audio-8 and 0 VU landed near -6 dBFS on it.
    static constexpr float kFullScaleVolts = 10.f;

    // The card reads 3 dB hotter than the interface, so the useful part of a
    // VU scale sits where the music does: -3 dBFS lands on 0 VU, and 0 dBFS
    // pins the needle at the +3 on the far right. That puts the red zone
    // exactly over the last 3 dB before clipping rather than somewhere in the
    // middle of normal programme level.
    static constexpr float kDialOffsetDb = 3.f;

    float computeNeedleNormalized(float deltaTime,
                                  float peakVoltage,
                                  dsp::VuMeter2& meter) {
        meter.process(deltaTime, peakVoltage / kFullScaleVolts);

        float amplitude = std::max(meter.v, 1e-6f);
        float db = rack::dsp::amplitudeToDb(amplitude) + kDialOffsetDb;
        return dbToNeedleNormalized(db);
    }

    float dbToNeedleNormalized(float db) const {
        // Dial model: -20dB (left) -> 0dB mark (center) -> +3dB clip edge (right).
        constexpr float kDbMin = -20.f;
        constexpr float kDbZero = 0.f;
        constexpr float kDbClip = 3.f;
        float clampedDb = rack::math::clamp(db, kDbMin, kDbClip);
        if (clampedDb <= kDbZero) {
            return rack::math::rescale(clampedDb, kDbMin, kDbZero, 0.f, 0.5f);
        }
        return rack::math::rescale(clampedDb, kDbZero, kDbClip, 0.5f, 1.f);
    }

    float applyNeedleBallistics(float deltaTime, float target, float& state) const {
        // Fast attack, slower release.
        constexpr float attackTau = 0.015f;
        constexpr float releaseTau = 0.45f;
        float tau = (target > state) ? attackTau : releaseTau;
        float alpha = 1.f - std::exp(-deltaTime / std::max(tau, 1e-4f));
        state += (target - state) * alpha;
        return rack::math::clamp(state, 0.f, 1.f);
    }

public:
    void setMeterScreenBrightness(float value) {
        meterScreenBrightness = rack::math::clamp(value, 0.f, 1.f);
    }

    json_t* dataToJson() override {
        json_t* rootJ = json_object();
        json_object_set_new(rootJ, "meterScreenBrightness", json_real(meterScreenBrightness));
        return rootJ;
    }

    void dataFromJson(json_t* rootJ) override {
        json_t* brightnessJ = json_object_get(rootJ, "meterScreenBrightness");
        if (brightnessJ) {
            setMeterScreenBrightness(json_number_value(brightnessJ));
        }
    }
};

struct SpeculaWidget : ModuleWidget {
    // The brass ring clamping the meter into the panel cutout, in the same
    // recipe as the Campanile screen and the Clairaudient/Involution bezels: a
    // cast shadow on the leather, a body lit from the top left, a catch light
    // along the top edge, and an inner lip that seats the meter housing.
    //
    // It draws OVER the meter, not behind it. The old inset frame sat
    // underneath at alphas of 12-92 and was, in practice, invisible — which is
    // most of why two hand-drawn dials read as flat graphics pasted on leather
    // rather than as hardware bolted through it.
    struct VUMeterBezel : Widget {
        void draw(const DrawArgs& args) override {
            NVGcontext* vg = args.vg;
            const float w = box.size.x;
            const float h = box.size.y;
            // A retaining ring, not a picture frame: thin enough that the dial
            // stays the thing you look at.
            const float bezelT = std::min(w, h) * 0.015f;   // brass body
            const float lipT   = std::min(w, h) * 0.006f;   // inner lip
            // Corner radius chosen so the ring's INNER opening matches the
            // meter housing's own rounded corners (0.099 of its width, from
            // `housing main` in vintage_vu.svg). Pick it any other way and the
            // leather shows through in the corners, which is exactly what a
            // real bezel exists to stop.
            const float r = std::min(w, h) * 0.099f + bezelT + lipT;

            nvgSave(vg);

            // Cast shadow on the panel. The meter is a real object standing off
            // the leather, so the shadow falls below and to the right of it.
            NVGpaint castShadow = nvgBoxGradient(
                vg, 0.8f, 1.8f, w, h, r, bezelT * 1.6f,
                nvgRGBA(0, 0, 0, 128),
                nvgRGBA(0, 0, 0, 0));
            nvgBeginPath(vg);
            nvgRect(vg, -bezelT * 2.f, -bezelT * 2.f, w + bezelT * 4.f, h + bezelT * 4.f);
            nvgRoundedRect(vg, 0.f, 0.f, w, h, r);
            nvgPathWinding(vg, NVG_HOLE);
            nvgFillPaint(vg, castShadow);
            nvgFill(vg);

            // A ring between two rounded rects, the outer wound as a hole.
            auto ring = [&](float o, float i) {
                nvgBeginPath(vg);
                nvgRoundedRect(vg, o, o, w - 2.f * o, h - 2.f * o, std::max(r - o, 0.6f));
                nvgRoundedRect(vg, i, i, w - 2.f * i, h - 2.f * i, std::max(r - i, 0.6f));
                nvgPathWinding(vg, NVG_HOLE);
            };

            // Body, lit from the top left the way the panel's knobs are.
            ring(0.f, bezelT);
            nvgFillPaint(vg, nvgLinearGradient(vg, 0.f, 0.f, w * 0.35f, h,
                                               nvgRGBA(168, 134, 88, 248),
                                               nvgRGBA(58, 39, 19, 252)));
            nvgFill(vg);

            // Catch light along the top edge, for curved metal.
            ring(bezelT * 0.08f, bezelT * 0.92f);
            nvgFillPaint(vg, nvgLinearGradient(vg, 0.f, 0.f, 0.f, h * 0.16f,
                                               nvgRGBA(247, 227, 192, 84),
                                               nvgRGBA(247, 227, 192, 0)));
            nvgFill(vg);

            // Inner lip, seating the meter housing.
            ring(bezelT, bezelT + lipT);
            nvgFillPaint(vg, nvgLinearGradient(vg, 0.f, 0.f, w, h,
                                               nvgRGBA(13, 13, 15, 226),
                                               nvgRGBA(110, 82, 49, 126)));
            nvgFill(vg);

            // Highlight just inside the outer edge, shadow at the housing line.
            nvgBeginPath(vg);
            nvgRoundedRect(vg, 0.5f, 0.5f, w - 1.f, h - 1.f, r - 0.4f);
            nvgStrokeWidth(vg, 0.8f);
            nvgStrokeColor(vg, nvgRGBA(228, 206, 172, 40));
            nvgStroke(vg);

            const float g = bezelT + lipT;
            nvgBeginPath(vg);
            nvgRoundedRect(vg, g - 0.25f, g - 0.25f,
                           w - 2.f * g + 0.5f, h - 2.f * g + 0.5f, std::max(r - g, 0.5f));
            nvgStrokeWidth(vg, 0.9f);
            nvgStrokeColor(vg, nvgRGBA(18, 12, 8, 165));
            nvgStroke(vg);

            nvgRestore(vg);
        }
    };

    // Match the uniform Clairaudient/Tessellation/Transmutation/Torsion leather treatment
    void draw(const DrawArgs& args) override {
        std::shared_ptr<Image> bg = panelBackgroundImage();
        if (bg) {
            // Keep leather grain density consistent across panel widths via fixed-height tiling.
            constexpr float inset = 2.0f;
            constexpr float textureAspect = 2048.f / 3238.f;  // panel_background.png
            float tileH = box.size.y + inset * 2.f;
            float tileW = tileH * textureAspect;
            float x = -inset;
            float y = -inset;

            nvgSave(args.vg);

            // Base tile pass
            nvgBeginPath(args.vg);
            nvgRect(args.vg, 0.f, 0.f, box.size.x, box.size.y);
            NVGpaint paintA = nvgImagePattern(args.vg, x, y, tileW, tileH, 0.f, bg->handle, 1.0f);
            nvgFillPaint(args.vg, paintA);
            nvgFill(args.vg);

            // Offset low-opacity pass to soften seam visibility
            nvgBeginPath(args.vg);
            nvgRect(args.vg, 0.f, 0.f, box.size.x, box.size.y);
            NVGpaint paintB = nvgImagePattern(args.vg, x + tileW * 0.5f, y, tileW, tileH, 0.f, bg->handle, 0.35f);
            nvgFillPaint(args.vg, paintB);
            nvgFill(args.vg);

            // Slight darkening to match existing module tone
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

    SpeculaWidget(Specula* module) {
        setModule(module);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/panels/Specula.svg")));
        auto wearOverlay = new shapetaker::ui::PanelWearOverlay();
        wearOverlay->box = Rect(Vec(0, 0), box.size);
        addChild(wearOverlay);

        using LayoutHelper = shapetaker::ui::LayoutHelper;
        LayoutHelper::ScrewPositions::addStandardScrews<ScrewJetBlack>(this, box.size.x);
        addAlchemicalBadge(this, 73); // Labrys (double axe)

        // Parse SVG panel for precise positioning
        shapetaker::ui::LayoutHelper::PanelSVGParser parser(asset::plugin(pluginInstance, "res/panels/Specula.svg"));
        auto centerPx = shapetaker::ui::LayoutHelper::createCenterPxHelper(parser);

        Rect leftMeterRect = parser.rectMm("left_vu_meter", 6.367703f, 14.433204f, 38.064594f, 39.764595f);
        Rect rightMeterRect = parser.rectMm("right_vu_meter", 6.367703f, 62.969048f, 38.064594f, 39.764595f);
        constexpr float kMeterScale = 1.10f;
        auto scaleRectFromCenter = [](const Rect& rect, float scale) {
            Vec center = rect.pos.plus(rect.size.div(2.f));
            Vec scaledSize = rect.size.mult(scale);
            return Rect(center.minus(scaledSize.div(2.f)), scaledSize);
        };
        leftMeterRect = scaleRectFromCenter(leftMeterRect, kMeterScale);
        rightMeterRect = scaleRectFromCenter(rightMeterRect, kMeterScale);

        // The bezel grows outward from the meter and is added after it, so the
        // ring overlaps the housing rim and covers the rounded corners of the
        // artwork. Grown by less than the ring is thick, on purpose: the inner
        // lip has to land *inside* the housing outline or the leather shows
        // through at the corners.
        constexpr float kBezelGrowMm = 0.38f;
        auto addMeterBezel = [&](const Rect& meterRect) {
            Rect frameRect = meterRect;
            Vec grow = Vec(kBezelGrowMm, kBezelGrowMm);
            frameRect.pos = frameRect.pos.minus(grow);
            frameRect.size = frameRect.size.plus(grow.mult(2.f));

            auto* frame = new VUMeterBezel();
            frame->box.pos = mm2px(frameRect.pos);
            frame->box.size = mm2px(frameRect.size);
            addChild(frame);
        };

        auto addMeter = [&](const Rect& meterRect, int lightId) {
            auto* meter = new shapetaker::ui::VintageVUMeterWidget(
                module, lightId, asset::plugin(pluginInstance, "res/meters/vintage_vu.svg"));
            if (module) {
                meter->setScreenBrightnessPointer(&module->meterScreenBrightness);
            }
            meter->box.size = mm2px(meterRect.size);
            meter->box.pos = mm2px(meterRect.pos);
            addChild(meter);
            addMeterBezel(meterRect);
        };

        addMeter(leftMeterRect, Specula::LEFT_VU_LIGHT);
        addMeter(rightMeterRect, Specula::RIGHT_VU_LIGHT);

        // Use SVG positioning for inputs and outputs
        addInput(createInputCentered<ShapetakerBNCPort>(centerPx("left_input", 9.3099117f, 114.5f), module, Specula::LEFT_INPUT));
        addInput(createInputCentered<ShapetakerBNCPort>(centerPx("right_input", 20.391472f, 114.5f), module, Specula::RIGHT_INPUT));

        constexpr float kSpeculaOutputHaloMm = 9.9f;
        addOutputWithHalo<ShapetakerBNCPort>(this, centerPx("left_output", 31.473032f, 114.5f), module, Specula::LEFT_OUTPUT, kSpeculaOutputHaloMm);
        addOutputWithHalo<ShapetakerBNCPort>(this, centerPx("right_output", 42.554592f, 114.5f), module, Specula::RIGHT_OUTPUT, kSpeculaOutputHaloMm);
    }

    void appendContextMenu(Menu* menu) override {
        ModuleWidget::appendContextMenu(menu);
        auto* specula = dynamic_cast<Specula*>(module);
        if (!specula) {
            return;
        }

        menu->addChild(new MenuSeparator);
        menu->addChild(createMenuLabel("Meter Display"));
        menu->addChild(shapetaker::ui::createPercentageSlider(
            specula,
            [](Specula* m, float value) { m->setMeterScreenBrightness(value); },
            [](Specula* m) { return m->meterScreenBrightness; },
            "Screen brightness",
            0.f));
    }
};

Model* modelSpecula = createModel<Specula, SpeculaWidget>("Specula");
