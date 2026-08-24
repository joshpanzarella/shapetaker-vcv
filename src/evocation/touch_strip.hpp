#pragma once
// Evocation — the touch strip widget and the ADSR parameter quantities, split
// out of the module file.
//
// These are declared before struct Evocation (the module holds a pointer to
// the strip) but can only be defined after it, because every one of them reads
// module state. Including this header at that point is what keeps the
// declaration order legal without an accessor layer.

#include "../plugin.hpp"

std::string ADSRStageButtonQuantity::getLabel() {
    Evocation* evocation = dynamic_cast<Evocation*>(module);
    if (!evocation) return ParamQuantity::getLabel();

    const char* gestureLabels[] = {"Select Envelope 1", "Select Envelope 2", "Select Envelope 3", "Select Envelope 4"};
    const char* adsrLabels[] = {"Select Attack", "Select Decay", "Select Sustain", "Select Release"};

    if (evocation->mode == Evocation::EnvelopeMode::ADSR) {
        return adsrLabels[stageIndex];
    } else {
        return gestureLabels[stageIndex];
    }
}

// ADSRSpeedParamQuantity Implementation
std::string ADSRSpeedParamQuantity::getLabel() {
    Evocation* evocation = dynamic_cast<Evocation*>(module);
    if (!evocation) return ParamQuantity::getLabel();

    if (evocation->mode == Evocation::EnvelopeMode::ADSR) {
        // Return label based on current envelope selection
        int envIndex = evocation->getCurrentEnvelopeIndex();
        const char* adsrLabels[] = {"Attack Time", "Decay Time", "Sustain Level", "Release Time"};
        if (envIndex >= 0 && envIndex < Evocation::NUM_ENVELOPES) {
            return adsrLabels[envIndex];
        }
        return "ADSR Parameter";
    } else {
        return "Selected Envelope Speed";
    }
}

bool ADSRSpeedParamQuantity::useGestureMapping() const {
    Evocation* evocation = dynamic_cast<Evocation*>(module);
    if (!evocation) {
        return false;
    }
    return evocation->mode == Evocation::EnvelopeMode::GESTURE;
}

float ADSRSpeedParamQuantity::mapControlToSpeed(float control) const {
    float minV = minValue;
    float maxControl = maxValue;
    float controlRange = maxControl - minV;
    float maxSpeed = std::min(GESTURE_SPEED_MAX, maxControl);
    float speedRange = maxSpeed - minV;
    if (controlRange <= 0.f || speedRange <= 0.f) {
        return clamp(control, minV, maxSpeed);
    }

    float lowSpeedSpan = std::min(LOW_SPEED_MAX, speedRange);
    float lowControlSpan = clamp(controlRange * LOW_RANGE_PORTION, 0.05f, controlRange - 0.05f);

    float c = clamp(control, minV, maxControl);
    if (c <= minV + lowControlSpan) {
        float t = (c - minV) / lowControlSpan;
        return minV + t * lowSpeedSpan;
    }

    float highControlSpan = controlRange - lowControlSpan;
    float highSpeedSpan = speedRange - lowSpeedSpan;
    if (highControlSpan <= 0.f || highSpeedSpan <= 0.f) {
        return maxSpeed;
    }
    float t = (c - (minV + lowControlSpan)) / highControlSpan;
    return minV + lowSpeedSpan + t * highSpeedSpan;
}

float ADSRSpeedParamQuantity::mapSpeedToControl(float speed) const {
    float minV = minValue;
    float maxControl = maxValue;
    float controlRange = maxControl - minV;
    float maxSpeed = std::min(GESTURE_SPEED_MAX, maxControl);
    float speedRange = maxSpeed - minV;
    if (controlRange <= 0.f || speedRange <= 0.f) {
        return clamp(speed, minV, maxControl);
    }

    float lowSpeedSpan = std::min(LOW_SPEED_MAX, speedRange);
    float lowControlSpan = clamp(controlRange * LOW_RANGE_PORTION, 0.05f, controlRange - 0.05f);

    float s = clamp(speed, minV, maxSpeed);
    if (s <= minV + lowSpeedSpan) {
        float t = (s - minV) / lowSpeedSpan;
        return minV + t * lowControlSpan;
    }

    float highControlSpan = controlRange - lowControlSpan;
    float highSpeedSpan = speedRange - lowSpeedSpan;
    if (highControlSpan <= 0.f || highSpeedSpan <= 0.f) {
        return maxControl;
    }
    float t = (s - (minV + lowSpeedSpan)) / highSpeedSpan;
    return minV + lowControlSpan + t * highControlSpan;
}

float ADSRSpeedParamQuantity::getValue() {
    float raw = engine::ParamQuantity::getValue();
    if (!useGestureMapping()) {
        return raw;
    }
    return mapSpeedToControl(raw);
}

void ADSRSpeedParamQuantity::setValue(float value) {
    if (!useGestureMapping()) {
        engine::ParamQuantity::setValue(value);
        return;
    }
    float mapped = mapControlToSpeed(value);
    engine::ParamQuantity::setValue(mapped);
}

float ADSRSpeedParamQuantity::getDisplayValue() {
    // Always show the actual speed value, not the stretched control value.
    float value = engine::ParamQuantity::getValue();
    if (useGestureMapping()) {
        return clamp(value, minValue, GESTURE_SPEED_MAX);
    }
    return value;
}

void ADSRSpeedParamQuantity::setDisplayValue(float displayValue) {
    // Treat display values as actual speed values.
    if (useGestureMapping()) {
        displayValue = clamp(displayValue, minValue, GESTURE_SPEED_MAX);
    }
    engine::ParamQuantity::setValue(displayValue);
}

// ADSRContourParamQuantity Implementation
std::string ADSRContourParamQuantity::getLabel() {
    Evocation* evocation = dynamic_cast<Evocation*>(module);
    if (!evocation) return ParamQuantity::getLabel();

    if (evocation->mode == Evocation::EnvelopeMode::ADSR) {
        return "ADSR Contour";
    }
    return "Selected Envelope Phase";
}

void ADSRContourParamQuantity::setValue(float value) {
    Evocation* evocation = dynamic_cast<Evocation*>(module);
    if (evocation && evocation->mode == Evocation::EnvelopeMode::ADSR) {
        value = Evocation::clampADSRContour(value);
    }
    engine::ParamQuantity::setValue(value);
}

std::string ADSRContourParamQuantity::getDisplayValueString() {
    Evocation* evocation = dynamic_cast<Evocation*>(module);
    if (evocation && evocation->mode == Evocation::EnvelopeMode::ADSR) {
        return Evocation::adsrContourLabel(engine::ParamQuantity::getValue());
    }
    return ParamQuantity::getDisplayValueString();
}

// TouchStripWidget Method Implementations (after Evocation is fully defined)
TouchStripWidget::TouchStripWidget(Evocation* module) {
    this->module = module;
    // Size will be set by the widget constructor based on SVG rect
    box.size = Vec(0, 0);
}

void TouchStripWidget::onButton(const event::Button& e) {
    if (!module) {
        Widget::onButton(e);
        return;
    }

    if (module->mode == Evocation::EnvelopeMode::ADSR) {
        if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT) {
            isDragging = true;
            showTouch = true;
            currentTouchPos = clampToBounds(resolveMouseLocal(e.pos));
            glowIntensity = 1.0f;
            if (!module->bufferHasData) {
                module->generateADSREnvelope();
            }
            applyADSRTouch(true);
            e.consume(this);
        }
        Widget::onButton(e);
        return;
    }

    if (e.action == GLFW_PRESS && e.button == GLFW_MOUSE_BUTTON_LEFT) {
        // Gesture mode recording
        isDragging = true;
        showTouch = true;
        currentTouchPos = clampToBounds(resolveMouseLocal(e.pos));

        module->startRecording();

        lastSampleTime = -1.f;
        recordSample(true);

        glowIntensity = 1.0f;
        e.consume(this);
    }

    Widget::onButton(e);
}

void TouchStripWidget::onDragStart(const event::DragStart& e) {
    if (!module) return;
    isDragging = true;
    showTouch = true;
}

void TouchStripWidget::onDragMove(const event::DragMove& e) {
    if (!module || !isDragging) return;
    Vec fallbackPos = currentTouchPos.plus(e.mouseDelta);
    currentTouchPos = clampToBounds(resolveMouseLocal(fallbackPos));

    if (module->mode == Evocation::EnvelopeMode::ADSR) {
        applyADSRTouch(false);
        return;
    }

    recordSample();
}

void TouchStripWidget::onDragEnd(const event::DragEnd& e) {
    if (!module) return;

    isDragging = false;
    showTouch = false;
    glowIntensity = 0.0f;

    // Clear light trail when done drawing
    lightPulses.clear();
    lastSampleTime = -1.f;

    if (module->mode == Evocation::EnvelopeMode::ADSR) {
        return;
    }

    // Stop recording in module
    currentTouchPos = clampToBounds(resolveMouseLocal(currentTouchPos));
    recordSample(true);
    if (module->isRecording) {
        module->stopRecording();
    }
}

float TouchStripWidget::computeNormalizedVoltage() const {
    if (box.size.y <= 0.f)
        return 0.f;

    // Use the full touch surface so its endpoints correspond exactly to the
    // OLED's 10 V and 0 V graph lines. The former 8% bottom dead zone made the
    // usable gesture range noticeably shorter than the visible strip.
    float y = clamp(currentTouchPos.y, 0.0f, box.size.y);
    return clamp(1.0f - y / box.size.y, 0.0f, 1.0f);
}

float TouchStripWidget::computeNormalizedHorizontal() const {
    if (box.size.x <= 0.f)
        return 0.f;
    return clamp(currentTouchPos.x / box.size.x, 0.0f, 1.0f);
}

void TouchStripWidget::recordSample(bool force) {
    if (!module || !module->isRecording)
        return;

    float currentTime = module->recordingTime;
    if (!force && lastSampleTime >= 0.f && (currentTime - lastSampleTime) < MIN_SAMPLE_INTERVAL)
        return;

    float normalizedVoltage = computeNormalizedVoltage();
    module->addEnvelopeSample(normalizedVoltage);
    lastSampleTime = currentTime;

    createPulse(currentTouchPos);
}

void TouchStripWidget::createPulse(Vec pos) {
    LightPulse pulse;
    pulse.pos = pos;
    pulse.intensity = 1.0f;
    lightPulses.push_back(pulse);

    // Keep a manageable trail length so blending stays efficient
    if (lightPulses.size() > 60) {
        lightPulses.erase(lightPulses.begin());
    }
}

void TouchStripWidget::clearPulses() {
    lightPulses.clear();
}

Vec TouchStripWidget::clampToBounds(Vec pos) const {
    pos.x = clamp(pos.x, 0.0f, box.size.x);
    pos.y = clamp(pos.y, 0.0f, box.size.y);
    return pos;
}

Vec TouchStripWidget::resolveMouseLocal(const Vec& fallback) {
    if (!(APP && APP->scene))
        return fallback;

    Vec scenePos = APP->scene->getMousePos();
    Vec widgetOrigin = getAbsoluteOffset(Vec());
    float zoom = getAbsoluteZoom();
    if (zoom <= 0.f) {
        zoom = 1.f;
    }

    Vec local = scenePos.minus(widgetOrigin).div(zoom);
    if (!local.isFinite())
        return fallback;

    return local;
}

void TouchStripWidget::resetForNewRecording() {
    clearPulses();
    isDragging = false;
    showTouch = false;
    glowIntensity = 0.0f;
    lastSampleTime = -1.f;
}

void TouchStripWidget::applyADSRTouch(bool initial) {
    if (!module || module->mode != Evocation::EnvelopeMode::ADSR)
        return;

    bool changed = false;
    int currentStage = module->getCurrentEnvelopeIndex();

    if (currentStage == 2) {
        float sustainLevel = computeNormalizedVoltage();
        if (std::fabs(sustainLevel - module->adsrSustainLevel) > 1e-3f) {
            module->adsrSustainLevel = sustainLevel;
            changed = true;
            module->adsrCoefsDirty = true;
        }
        float knobValue = clamp(sustainLevel * Evocation::ADSR_SPEED_RANGE, 0.0f, Evocation::ADSR_SPEED_RANGE);
        module->envSpeedControlCache = knobValue;
        module->params[Evocation::ENV_SPEED_PARAM].setValue(knobValue);
    } else {
        // Attack, Decay, and Release all use the strip as a two-axis editor:
        // horizontal position sets time and vertical position sets contour.
        float timeMix = computeNormalizedHorizontal();
        float timeRange = currentStage == 1
            ? Evocation::ADSR_DECAY_TIME_RANGE
            : Evocation::ADSR_TIME_RANGE;
        float stageTime = Evocation::ADSR_TIME_MIN + timeMix * timeRange;
        float stageContour = Evocation::clampADSRContour(computeNormalizedVoltage());

        float& currentTime = module->adsrStageValue(currentStage);
        if (std::fabs(stageTime - currentTime) > 1e-3f) {
            currentTime = stageTime;
            changed = true;
            module->adsrCoefsDirty = true;
        }

        float& currentContour = module->adsrStageContour(currentStage);
        if (std::fabs(stageContour - currentContour) > 1e-3f) {
            currentContour = stageContour;
            module->markContourDirty(currentStage);
            changed = true;
        }

        float normalized = clamp((currentTime - Evocation::ADSR_TIME_MIN) / timeRange, 0.0f, 1.0f);
        float knobValue = normalized * Evocation::ADSR_SPEED_RANGE;
        module->envSpeedControlCache = knobValue;
        module->params[Evocation::ENV_SPEED_PARAM].setValue(knobValue);
        module->envPhaseControlCache = currentContour;
        module->params[Evocation::ENV_PHASE_PARAM].setValue(currentContour);
    }

    if (!changed && !initial)
        return;

    module->markADSRDisplayDirty();

}

void TouchStripWidget::step() {
    Widget::step();

    if (module) {
        if (module->isRecording) {
            if (isDragging) {
                currentTouchPos = clampToBounds(resolveMouseLocal(currentTouchPos));
                recordSample();
            }
        } else {
            if (module->mode == Evocation::EnvelopeMode::GESTURE && isDragging) {
                isDragging = false;
                showTouch = false;
                glowIntensity = 0.0f;
            }
            lastSampleTime = -1.f;
        }
    }

    float sampleTime = (APP && APP->engine) ? APP->engine->getSampleTime() : 1.f / 60.f;
    const float decayPerSecond = 1.8f;

    for (auto& pulse : lightPulses) {
        pulse.intensity -= decayPerSecond * sampleTime;
        pulse.intensity = fmaxf(pulse.intensity, 0.0f);
    }

    lightPulses.erase(std::remove_if(lightPulses.begin(), lightPulses.end(), [](const LightPulse& pulse) {
        return pulse.intensity <= 0.01f;
    }), lightPulses.end());

    // Fade glow
    if (glowIntensity > 0.0f && !isDragging) {
        glowIntensity -= APP->engine->getSampleTime() * 2.0f; // Fade over 0.5 seconds
        glowIntensity = fmaxf(0.0f, glowIntensity);
    }
}

void TouchStripWidget::drawLayer(const DrawArgs& args, int layer) {
    if (layer == 1) {
        drawTouchStrip(args);
    }
    Widget::drawLayer(args, layer);
}

void TouchStripWidget::drawTouchStrip(const DrawArgs& args) {
    nvgSave(args.vg);

    // Clip to widget bounds
    nvgScissor(args.vg, 0, 0, box.size.x, box.size.y);

    // Draw background gradient
    drawBackground(args);

    // Draw current touch position
    if (showTouch && isDragging) {
        drawCurrentTouch(args);
    }

    // Draw LED pulses following the gesture trail only during capture
    if (module && module->isRecording) {
        drawPulses(args);
    }

    // Recording glow border (inside scissor so it clips correctly)
    drawBorder(args);

    nvgRestore(args.vg);
}

void TouchStripWidget::drawBackground(const DrawArgs& args) {
    nvgBeginPath(args.vg);
    const float borderRadius = 8.0f;
    nvgRoundedRect(args.vg, 0, 0, box.size.x, box.size.y, borderRadius);

    // A shallow basin, not a plate. This is CapacitiveTouchSwitch's dish idea
    // ported to a surface you travel across — but permanent, which is the
    // opposite call from the pads. On a button, standing concavity reads as
    // "already held down"; on a large touch surface it reads as a hollow you
    // can move a finger around inside, and that is an invitation.
    //
    // Lighting follows TouchStripBezelWidget rather than strict basin physics.
    // The bezel puts its catch light along the top edge and falls away toward
    // the bottom; shading this surface the other way (top wall in shade, far
    // wall lit) is what a hollow really does, but it reversed the contrast at
    // both seams and the two parts read as separately lit objects. Matching the
    // bezel keeps them one piece of hardware. Depth now comes from the
    // four-sided wall shading and the seam, not from a directional ramp.
    //
    // The surface is portrait (roughly 88 x 236 px), so every depth cue below
    // is scaled off the NARROW axis. Keyed to the long axis they turn into a
    // full-height brightness ramp, which reads as a lit wall rather than a
    // basin and eats the contrast the gesture trail needs.
    const float shortSide = std::min(box.size.x, box.size.y);

    // Light along the top, falling away downward — same sense as the bezel.
    // This ramp is the surface's main event, so it is given real range. Note
    // that the wall shading below multiplies into it, so the effective top is
    // dimmer than the stop suggests; the stops have to be set generously or the
    // whole surface settles into one flat mid-tone with no lit region at all.
    NVGpaint base = nvgLinearGradient(args.vg, 0, 0, 0, box.size.y,
        nvgRGBA(150, 120, 72, 255),
        nvgRGBA(56, 40, 23, 255));
    nvgFillPaint(args.vg, base);
    nvgFill(args.vg);

    // Inner shadow on all four sides — the basin's walls. Feathered on the
    // narrow axis so the sides read as curving away rather than as a step.
    // Direction-neutral, so it survives the lighting flip above.
    //
    // Kept deliberately tight and light. At a 0.30 feather this reached ~26 px
    // in from each edge of an 88 px-wide surface, which is most of the width,
    // and multiplied the vertical ramp down into a uniform murk. It is an edge
    // treatment; the ramp above is what should be read.
    nvgBeginPath(args.vg);
    nvgRoundedRect(args.vg, 0, 0, box.size.x, box.size.y, borderRadius);
    NVGpaint walls = nvgBoxGradient(args.vg,
        -1.0f, -1.0f, box.size.x + 2.0f, box.size.y + 2.0f,
        borderRadius, shortSide * 0.20f,
        nvgRGBA(0, 0, 0, 0), nvgRGBA(0, 0, 0, 58));
    nvgFillPaint(args.vg, walls);
    nvgFill(args.vg);

    // Extra occlusion pooling along the bottom, the far end of the throw. Light
    // by itself — it is the third dark layer down there, so it only needs to
    // tip the falloff, not carry it.
    nvgBeginPath(args.vg);
    nvgRoundedRect(args.vg, 0, 0, box.size.x, box.size.y, borderRadius);
    NVGpaint lip = nvgLinearGradient(args.vg,
        0, box.size.y - shortSide * 0.34f, 0, box.size.y,
        nvgRGBA(0, 0, 0, 0),
        nvgRGBA(0, 0, 0, 40));
    nvgFillPaint(args.vg, lip);
    nvgFill(args.vg);

    // Grazing light spilling over the top lip onto the near wall. Lifts under
    // the cursor, so the surface announces itself before it is touched.
    {
        const float lift = hovered ? 1.f : 0.f;
        const float inset = 1.6f;
        const float yTop = inset;
        NVGpaint graze = nvgLinearGradient(args.vg,
            0, yTop, 0, yTop + shortSide * 0.30f,
            nvgRGBA(255, 226, 160, (int)(40 + 34 * lift)),
            nvgRGBA(255, 226, 160, 0));
        nvgBeginPath(args.vg);
        nvgRoundedRect(args.vg, inset, inset,
            box.size.x - inset * 2.f, box.size.y - inset * 2.f, borderRadius - 1.f);
        nvgFillPaint(args.vg, graze);
        nvgFill(args.vg);

        // Crisp hairline along the top lip, plus the two side walls catching a
        // little of the same light. Together they close the basin.
        nvgBeginPath(args.vg);
        nvgMoveTo(args.vg, borderRadius, yTop);
        nvgLineTo(args.vg, box.size.x - borderRadius, yTop);
        nvgStrokeColor(args.vg, nvgRGBA(255, 236, 186, (int)(56 + 48 * lift)));
        nvgStrokeWidth(args.vg, 0.8f);
        nvgStroke(args.vg);

        NVGpaint sideGraze = nvgLinearGradient(args.vg,
            0, 0, box.size.x, 0,
            nvgRGBA(255, 230, 170, (int)(22 + 16 * lift)),
            nvgRGBA(255, 230, 170, (int)(22 + 16 * lift)));
        nvgBeginPath(args.vg);
        nvgRoundedRect(args.vg, inset, inset,
            box.size.x - inset * 2.f, box.size.y - inset * 2.f, borderRadius - 1.f);
        nvgRoundedRect(args.vg, inset + 1.2f, inset,
            box.size.x - (inset + 1.2f) * 2.f, box.size.y - inset * 2.f, borderRadius - 1.f);
        nvgPathWinding(args.vg, NVG_HOLE);
        nvgFillPaint(args.vg, sideGraze);
        nvgFill(args.vg);
    }

    // Brushed metal texture (horizontal strokes)
    nvgSave(args.vg);
    nvgScissor(args.vg, 0, 0, box.size.x, box.size.y);
    nvgStrokeWidth(args.vg, 0.65f);
    nvgStrokeColor(args.vg, nvgRGBA(255, 230, 180, 10));
    const int horizontalStrokes = 12;
    for (int i = 1; i < horizontalStrokes; i++) {
        float y = (box.size.y / horizontalStrokes) * i;
        nvgBeginPath(args.vg);
        nvgMoveTo(args.vg, 0, y);
        nvgLineTo(args.vg, box.size.x, y);
        nvgStroke(args.vg);
    }

    // Subtle segmentation to reference LED ladders
    nvgStrokeWidth(args.vg, 0.9f);
    nvgStrokeColor(args.vg, nvgRGBA(255, 207, 130, 20));
    const int segments = 4;
    for (int i = 1; i < segments; i++) {
        float x = (box.size.x / segments) * i;
        nvgBeginPath(args.vg);
        nvgMoveTo(args.vg, x, 4.0f);
        nvgLineTo(args.vg, x, box.size.y - 4.0f);
        nvgStroke(args.vg);
    }
    nvgRestore(args.vg);
}

void TouchStripWidget::drawCurrentTouch(const DrawArgs& args) {
    // Elegant, magical glow anchored to the finger position
    NVGpaint aura = nvgRadialGradient(
        args.vg,
        currentTouchPos.x,
        currentTouchPos.y,
        0.0f,
        9.0f, // Reduced from 18.0f
        nvgRGBA(255, 230, 180, 160),
        nvgRGBA(255, 150, 50, 0)
    );
    nvgGlobalCompositeOperation(args.vg, NVG_LIGHTER);
    nvgBeginPath(args.vg);
    nvgCircle(args.vg, currentTouchPos.x, currentTouchPos.y, 9.0f);
    nvgFillPaint(args.vg, aura);
    nvgFill(args.vg);

    // Sharp, crisp core highlight
    nvgGlobalCompositeOperation(args.vg, NVG_SOURCE_OVER);
    nvgBeginPath(args.vg);
    nvgCircle(args.vg, currentTouchPos.x, currentTouchPos.y, 1.2f); // Reduced from 2.0f
    nvgFillColor(args.vg, nvgRGBA(255, 255, 255, 240));
    nvgFill(args.vg);
}

void TouchStripWidget::drawPulses(const DrawArgs& args) {
    nvgGlobalCompositeOperation(args.vg, NVG_LIGHTER);
    for (const auto& pulse : lightPulses) {
        if (pulse.intensity <= 0.0f)
            continue;

        float normalized = clamp(pulse.intensity, 0.0f, 1.0f);

        // Smooth, ethereal trailing particles instead of clunky rounded rects
        float radius = clamp(7.0f * normalized, 1.0f, 9.0f); // Reduced from max 18.0f
        
        NVGpaint tailGlow = nvgRadialGradient(
            args.vg, 
            pulse.pos.x, 
            pulse.pos.y, 
            0.0f, 
            radius,
            nvgRGBA(255, 200, 100, (int)(150 * normalized)),
            nvgRGBA(255, 120, 50, 0)
        );
        
        nvgBeginPath(args.vg);
        nvgCircle(args.vg, pulse.pos.x, pulse.pos.y, radius);
        nvgFillPaint(args.vg, tailGlow);
        nvgFill(args.vg);
        
        // Tiny intense core for each particle
        float coreRadius = clamp(1.2f * normalized, 0.2f, 1.5f); // Reduced from max 3.0f
        nvgBeginPath(args.vg);
        nvgCircle(args.vg, pulse.pos.x, pulse.pos.y, coreRadius);
        nvgFillColor(args.vg, nvgRGBA(255, 255, 255, (int)(200 * normalized)));
        nvgFill(args.vg);
    }
    nvgGlobalCompositeOperation(args.vg, NVG_SOURCE_OVER);
}

void TouchStripWidget::drawBorder(const DrawArgs& args) {
    // Keep the recording band close to the touch surface's outer edge while
    // retaining enough inset for the rounded stroke to stay inside its clip.
    const float inset = 2.0f;
    const float r = 6.0f;

    if (module && module->isRecording) {
        // Tight, sophisticated pulsing border instead of a wide messy stroke
        float t = system::getTime() * 5.0f;
        float glow = 0.4f + 0.6f * sinf(t);

        // Very tight outer aura (additive)
        nvgGlobalCompositeOperation(args.vg, NVG_LIGHTER);
        nvgBeginPath(args.vg);
        nvgRoundedRect(args.vg, inset, inset,
            box.size.x - inset * 2.f, box.size.y - inset * 2.f, r);
        nvgStrokeColor(args.vg, nvgRGBA(255, 200, 100, (int)(glow * 110)));
        nvgStrokeWidth(args.vg, 1.8f);
        nvgStroke(args.vg);

        // Crisp intense inner line
        nvgGlobalCompositeOperation(args.vg, NVG_SOURCE_OVER);
        nvgBeginPath(args.vg);
        nvgRoundedRect(args.vg, inset, inset,
            box.size.x - inset * 2.f, box.size.y - inset * 2.f, r);
        nvgStrokeColor(args.vg, nvgRGBA(255, 240, 220, (int)(glow * 160 + 95)));
        nvgStrokeWidth(args.vg, 0.7f);
        nvgStroke(args.vg);
    }
}

// Brass bezel drawn behind the touch strip in Z-order.
// Lives in draw() (layer 0, normal blending) so it never additively glows.
// box.size = touch strip size + 2*BZ on each side;
// box.pos  = touch strip pos  - Vec(BZ, BZ).
