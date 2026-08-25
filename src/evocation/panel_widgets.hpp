#pragma once
// Evocation — the panel's drawn parts: the touch strip bezel, the OLED theme
// palette, the OLED itself, the jewel status lights and the lane buttons.
//
// Included from src/evocation.cpp *after* struct Evocation, because everything
// here reads the module's live state. Same arrangement as Involution's
// chaos_visualizer_impl.hpp, and for the same reason: it keeps the drawing
// code out of the module file without needing a separate translation unit or
// an accessor layer between the two.

#include "../plugin.hpp"

struct TouchStripBezelWidget : widget::Widget {
    static constexpr float BZ  = 5.0f;   // ring thickness (px)
    static constexpr float PAD = 2.5f;   // shadow bleed outside widget (px)

    void draw(const DrawArgs& args) override {
        NVGcontext* vg = args.vg;
        const float w = box.size.x;
        const float h = box.size.y;
        const float rOuter = 10.0f;
        const float rInner = 8.0f;

        auto drawFrame = [&](float ox, float oy, float ow, float oh, float rO,
                             float ix, float iy, float iw, float ih, float rI) {
            nvgBeginPath(vg);
            nvgRoundedRect(vg, ox, oy, ow, oh, rO);
            nvgRoundedRect(vg, ix, iy, iw, ih, rI);
            nvgPathWinding(vg, NVG_HOLE);
        };

        nvgSave(vg);

        // 1. Outer recess shadow
        drawFrame(-PAD, -PAD, w + PAD*2, h + PAD*2, rOuter + PAD,
                  0, 0, w, h, rOuter);
        NVGpaint shadow = nvgBoxGradient(vg, -PAD, -PAD, w+PAD*2, h+PAD*2,
            rOuter+PAD, PAD*2, nvgRGBA(0,0,0,0), nvgRGBA(0,0,0,90));
        nvgFillPaint(vg, shadow);
        nvgFill(vg);

        // 2. Main brass body
        drawFrame(0, 0, w, h, rOuter, BZ, BZ, w-BZ*2, h-BZ*2, rInner);
        NVGpaint brass = nvgLinearGradient(vg, 0, 0, w*0.35f, h,
            nvgRGBA(164,131,86,246), nvgRGBA(60,40,20,250));
        nvgFillPaint(vg, brass);
        nvgFill(vg);

        // 3. Top catch light
        drawFrame(0, 0, w, h, rOuter, BZ, BZ, w-BZ*2, h-BZ*2, rInner);
        NVGpaint catchLight = nvgLinearGradient(vg, 0, 0, 0, BZ*2.2f,
            nvgRGBA(245,224,188,80), nvgRGBA(0,0,0,0));
        nvgFillPaint(vg, catchLight);
        nvgFill(vg);

        // 4. Inner lip
        const float lip = BZ * 0.3f;
        drawFrame(BZ, BZ, w-BZ*2, h-BZ*2, rInner,
                  BZ+lip, BZ+lip, w-(BZ+lip)*2, h-(BZ+lip)*2, rInner-1);
        NVGpaint lipShade = nvgLinearGradient(vg, 0, 0, w, h,
            nvgRGBA(14,14,16,220), nvgRGBA(108,80,48,120));
        nvgFillPaint(vg, lipShade);
        nvgFill(vg);

        // 5. Outer edge highlight
        nvgBeginPath(vg);
        nvgRoundedRect(vg, 0.5f, 0.5f, w-1, h-1, rOuter);
        nvgStrokeColor(vg, nvgRGBA(225,203,168,34));
        nvgStrokeWidth(vg, 0.8f);
        nvgStroke(vg);

        // 6. Inner edge definition
        nvgBeginPath(vg);
        nvgRoundedRect(vg, BZ-0.2f, BZ-0.2f, w-BZ*2+0.4f, h-BZ*2+0.4f, rInner);
        nvgStrokeColor(vg, nvgRGBA(20,14,10,145));
        nvgStrokeWidth(vg, 0.9f);
        nvgStroke(vg);

        nvgRestore(vg);
    }
};

// Main Widget

// OLED screen color theme palette
struct OledThemePalette {
    NVGcolor waveform;      // Envelope waveform stroke
    NVGcolor primaryText;   // Info text (speed, phase, invert, loop)
    NVGcolor valueText;     // Parameter value display
    NVGcolor accentText;    // Duration and envelope label
    NVGcolor dimText;       // Parameter name
    NVGcolor flashText;     // Selection flash and recording text
    NVGcolor gridCenter;    // 5V reference line
    NVGcolor gridBounds;    // 0V/10V reference lines
    NVGcolor progressBg;    // Progress bar background
    NVGcolor progressFill;  // Progress bar fill
    NVGcolor envPoints;     // Envelope sample dots
    NVGcolor emptyText;     // Placeholder text
    static constexpr int NUM_VOICE_SHADES = 6;
    NVGcolor voiceColors[NUM_VOICE_SHADES]; // Per-voice playback scanline shades
};

static const OledThemePalette OLED_THEMES[] = {
    // 0: Phosphor - Green terminal CRT (default)
    {
        nvgRGBA(0, 255, 68, 255),        // waveform
        nvgRGBA(0, 255, 68, 200),        // primaryText
        nvgRGBA(160, 255, 180, 255),     // valueText
        nvgRGBA(80, 255, 120, 235),      // accentText
        nvgRGBA(100, 200, 120, 200),     // dimText
        nvgRGBA(80, 220, 100, 240),      // flashText
        nvgRGBA(0, 160, 40, 35),         // gridCenter
        nvgRGBA(0, 200, 60, 70),         // gridBounds
        nvgRGBA(30, 80, 40, 100),        // progressBg
        nvgRGBA(0, 255, 68, 255),        // progressFill
        nvgRGBA(180, 255, 200, 255),     // envPoints
        nvgRGBA(60, 130, 80, 180),       // emptyText
        {                                // voiceColors
            nvgRGBA(180, 255, 200, 255),
            nvgRGBA(160, 245, 185, 240),
            nvgRGBA(140, 235, 170, 225),
            nvgRGBA(120, 225, 155, 210),
            nvgRGBA(100, 215, 140, 195),
            nvgRGBA(85, 205, 125, 180)
        }
    },
    // 1: Lunar - Cool cyan (more cyan, less blue for better visibility)
    {
        nvgRGBA(0, 230, 255, 255),       // waveform (bright cyan)
        nvgRGBA(0, 230, 255, 200),       // primaryText
        nvgRGBA(180, 245, 255, 255),     // valueText
        nvgRGBA(100, 220, 255, 235),     // accentText (more cyan)
        nvgRGBA(100, 190, 220, 200),     // dimText
        nvgRGBA(120, 220, 245, 240),     // flashText
        nvgRGBA(0, 150, 200, 35),        // gridCenter (cyan)
        nvgRGBA(0, 180, 255, 70),        // gridBounds (cyan)
        nvgRGBA(30, 80, 110, 100),       // progressBg
        nvgRGBA(0, 230, 255, 255),       // progressFill (bright cyan)
        nvgRGBA(200, 245, 255, 255),     // envPoints
        nvgRGBA(70, 130, 160, 180),      // emptyText
        {                                // voiceColors
            nvgRGBA(200, 245, 255, 255),
            nvgRGBA(180, 230, 255, 240),
            nvgRGBA(160, 215, 250, 225),
            nvgRGBA(140, 200, 245, 210),
            nvgRGBA(120, 185, 240, 195),
            nvgRGBA(100, 170, 230, 180)
        }
    },
    // 2: Solar - Warm yellow/gold
    {
        nvgRGBA(255, 237, 68, 255),      // waveform (bright yellow)
        nvgRGBA(255, 237, 68, 200),      // primaryText
        nvgRGBA(255, 250, 180, 255),     // valueText
        nvgRGBA(255, 220, 80, 235),      // accentText
        nvgRGBA(200, 185, 100, 200),     // dimText
        nvgRGBA(220, 200, 80, 240),      // flashText
        nvgRGBA(180, 160, 0, 35),        // gridCenter
        nvgRGBA(220, 200, 60, 70),       // gridBounds
        nvgRGBA(80, 75, 30, 100),        // progressBg
        nvgRGBA(255, 237, 68, 255),      // progressFill
        nvgRGBA(255, 250, 200, 255),     // envPoints
        nvgRGBA(130, 120, 60, 180),      // emptyText
        {                                // voiceColors
            nvgRGBA(255, 250, 180, 255),
            nvgRGBA(255, 240, 160, 240),
            nvgRGBA(245, 230, 140, 225),
            nvgRGBA(235, 220, 120, 210),
            nvgRGBA(225, 210, 100, 195),
            nvgRGBA(215, 200, 85, 180)
        }
    },
    // 3: Amber - Classic warm CRT orange/amber
    {
        nvgRGBA(255, 176, 0, 255),       // waveform
        nvgRGBA(255, 176, 0, 200),       // primaryText
        nvgRGBA(255, 220, 140, 255),     // valueText
        nvgRGBA(255, 140, 40, 235),      // accentText
        nvgRGBA(180, 140, 60, 200),      // dimText
        nvgRGBA(200, 160, 40, 240),      // flashText
        nvgRGBA(160, 100, 0, 35),        // gridCenter
        nvgRGBA(200, 120, 0, 70),        // gridBounds
        nvgRGBA(80, 60, 20, 100),        // progressBg
        nvgRGBA(255, 176, 0, 255),       // progressFill
        nvgRGBA(255, 230, 160, 255),     // envPoints
        nvgRGBA(130, 100, 50, 180),      // emptyText
        {                                // voiceColors
            nvgRGBA(255, 220, 130, 255),
            nvgRGBA(255, 200, 110, 240),
            nvgRGBA(245, 180, 90, 225),
            nvgRGBA(235, 165, 75, 210),
            nvgRGBA(225, 150, 60, 195),
            nvgRGBA(215, 135, 50, 180)
        }
    }
};

// Rack's SvgWidget keeps drawing at the SVG's native size when its box is
// resized. The Evocation screen follows a panel-authored rectangle, so scale
// the bezel/glass artwork to that rectangle instead of leaving a gap whenever
// the panel dimensions change.
struct EvocationScaledSvgWidget : widget::SvgWidget {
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

// OLED Display Widget
struct EvocationOLEDDisplay : FramebufferWidget {
    Evocation* module = nullptr;
    EvocationScaledSvgWidget* background = nullptr;
    std::shared_ptr<Font> font;
    enum DragMarker {
        DRAG_NONE = -1,
        DRAG_START = 0,
        DRAG_END = 1
    };
    int dragMarker = DRAG_NONE;
    Vec dragPointer;

    explicit EvocationOLEDDisplay(Evocation* module) {
        this->module = module;
        oversample = 2.f;
        background = new EvocationScaledSvgWidget();
        background->setSvg(Svg::load(asset::plugin(pluginInstance, "res/ui/feedback_oled.svg")));
        addChild(background);
        box.size = background->box.size;
    }

    Rect envelopeGraphRect() const {
        constexpr float labelHeight = 13.f;
        constexpr float topPadding = 14.f;
        constexpr float bottomPadding = 6.f;
        constexpr float sidePadding = 8.f;
        constexpr float verticalMargin = 2.f;
        return Rect(
            Vec(sidePadding, topPadding + verticalMargin),
            Vec(box.size.x - sidePadding * 2.f,
                box.size.y - topPadding - bottomPadding - labelHeight - verticalMargin * 2.f));
    }

    Rect clockFitControlRect() const {
        // Clock fit belongs to the timing-mode control in the center column. Keep
        // its hit target above the graph so it cannot interfere with loop-marker drag.
        constexpr float topRowHeight = 16.f;
        constexpr float bezelInset = 4.5f;
        float columnWidth = (box.size.x - bezelInset * 2.f) / 3.f;
        return Rect(Vec(bezelInset + columnWidth, 0.f), Vec(columnWidth, topRowHeight));
    }

    Vec resolvedMouse(const Vec& fallback) {
        if (!(APP && APP->scene))
            return fallback;
        Vec local = APP->scene->getMousePos()
            .minus(getAbsoluteOffset(Vec()))
            .div(std::max(getAbsoluteZoom(), 0.001f));
        return local.isFinite() ? local : fallback;
    }

    bool loopMarkersVisible() const {
        return module
            && module->mode == Evocation::EnvelopeMode::GESTURE
            && module->isLoopEnabled(module->getCurrentEnvelopeIndex())
            && module->hasRecordedEnvelope()
            && !module->isRecording
            && !module->isSelectionFlashActive()
            && !(module->lastTouched.hasParam && module->lastTouched.timer > 0.f);
    }

    float loopMarkerX(int marker) const {
        if (!module)
            return 0.f;
        Rect graph = envelopeGraphRect();
        int envIndex = module->getCurrentEnvelopeIndex();
        float phase = marker == DRAG_START
            ? module->getLoopStartPoint(envIndex)
            : module->getLoopEndPoint(envIndex);
        return graph.pos.x + phase * graph.size.x;
    }

    int markerAt(Vec point) const {
        if (!loopMarkersVisible())
            return DRAG_NONE;
        Rect graph = envelopeGraphRect();
        if (point.y < graph.pos.y - 5.f || point.y > graph.pos.y + graph.size.y + 5.f)
            return DRAG_NONE;
        float startDistance = std::fabs(point.x - loopMarkerX(DRAG_START));
        float endDistance = std::fabs(point.x - loopMarkerX(DRAG_END));
        constexpr float hitRadius = 7.f;
        if (startDistance > hitRadius && endDistance > hitRadius)
            return DRAG_NONE;
        return startDistance <= endDistance ? DRAG_START : DRAG_END;
    }

    void moveDraggedMarker(Vec point) {
        if (!module || dragMarker == DRAG_NONE)
            return;
        Rect graph = envelopeGraphRect();
        float phase = clamp((point.x - graph.pos.x) / std::max(graph.size.x, 1.f), 0.f, 1.f);
        int envIndex = module->getCurrentEnvelopeIndex();
        if (dragMarker == DRAG_START)
            module->setLoopStartPoint(envIndex, phase);
        else
            module->setLoopEndPoint(envIndex, phase);
        dirty = true;
    }

    void onButton(const event::Button& e) override {
        if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS) {
            Vec point = resolvedMouse(e.pos);
            if (module
                && module->mode == Evocation::EnvelopeMode::GESTURE
                && module->hasRecordedEnvelope()
                && clockFitControlRect().contains(point)) {
                module->cycleClockFitMode(module->getCurrentEnvelopeIndex());
                dirty = true;
                e.consume(this);
                return;
            }
            int marker = markerAt(point);
            if (marker != DRAG_NONE) {
                dragMarker = marker;
                dragPointer = point;
                moveDraggedMarker(point);
                e.consume(this);
                return;
            }
        }
        Widget::onButton(e);
    }

    void onDragStart(const event::DragStart& e) override {
        // The active marker is selected on mouse-down so a click without
        // movement leaves the boundary unchanged.
        if (dragMarker == DRAG_NONE)
            Widget::onDragStart(e);
    }

    void onDragMove(const event::DragMove& e) override {
        if (dragMarker == DRAG_NONE) {
            Widget::onDragMove(e);
            return;
        }
        dragPointer = resolvedMouse(dragPointer.plus(e.mouseDelta));
        moveDraggedMarker(dragPointer);
    }

    void onDragEnd(const event::DragEnd& e) override {
        if (dragMarker == DRAG_NONE) {
            Widget::onDragEnd(e);
            return;
        }
        dragMarker = DRAG_NONE;
    }

    void step() override {
        if (background) {
            background->box.pos = Vec();
            background->box.size = box.size;
        }
        dirty = true;
        FramebufferWidget::step();
    }

    void draw(const DrawArgs& args) override {
        Widget::draw(args);
        drawContent(args);
    }

  private:
    void ensureFont() {
        if (!(APP && APP->window))
            return;
        if (!font)
            font = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
    }

    float modalRowY(int row) const {
        constexpr float topInset = 8.f;
        constexpr float bottomInset = 8.f;
        const float usableHeight = std::max(box.size.y - topInset - bottomInset, 1.f);
        const float positions[3] = {0.18f, 0.50f, 0.82f};
        return topInset + usableHeight * positions[clamp(row, 0, 2)];
    }

    float performanceColumnX(int column) const {
        constexpr float inset = 3.f;
        const float columnWidth = (box.size.x - inset * 2.f) / 3.f;
        return inset + columnWidth * (clamp(column, 0, 2) + 0.5f);
    }

    void drawModalText(NVGcontext* vg, const std::string& text, int row,
                       float fontSize, NVGcolor color) const {
        if (text.empty())
            return;
        nvgFontSize(vg, fontSize);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFillColor(vg, color);
        nvgText(vg, box.size.x * 0.5f, modalRowY(row), text.c_str(), nullptr);
    }

    void drawPerformanceValue(NVGcontext* vg, const std::string& text,
                              int column, NVGcolor color) const {
        constexpr float inset = 3.f;
        constexpr float fontSize = 9.f;
        constexpr float top = 4.5f;
        const float columnWidth = (box.size.x - inset * 2.f) / 3.f;
        const float cellX = inset + columnWidth * clamp(column, 0, 2);

        // Each value owns a fixed cell. Clipping is preferable to allowing a
        // changing string to resize itself or push into the adjacent column.
        nvgSave(vg);
        nvgScissor(vg, cellX + 1.f, 3.f, columnWidth - 2.f, 13.f);
        nvgFontSize(vg, fontSize);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_TOP);
        nvgFillColor(vg, color);
        nvgText(vg, performanceColumnX(column), top, text.c_str(), nullptr);
        nvgRestore(vg);
    }

    void drawContent(const DrawArgs& args) {
        ensureFont();
        nvgSave(args.vg);
        if (!module) {
            nvgRestore(args.vg);
            return;
        }

        // Clip all NanoVG content to the inner screen area — the SVG bezel is
        // 2.5px wide, so 3px gives a clean margin without cutting into content.
        static constexpr float kBezelInset = 3.0f;
        nvgScissor(args.vg, kBezelInset, kBezelInset,
                   box.size.x - kBezelInset * 2.0f,
                   box.size.y - kBezelInset * 2.0f);

        // Resolve current color theme
        int themeIdx = module->getEffectiveOledTheme();
        const OledThemePalette& t = OLED_THEMES[themeIdx];

        // Define safe display area (inside bezel)
        const float padding = 6.0f;
        const float safeWidth = box.size.x - (padding * 2.0f);

        int envIndex = module->getCurrentEnvelopeIndex();
        envIndex = clamp(envIndex, 0, Evocation::NUM_ENVELOPES - 1);

        bool flash = module->isSelectionFlashActive();
        // Only show flash in Gesture mode
        if (flash && module->mode == Evocation::EnvelopeMode::GESTURE) {
            std::string envelopeText = string::f("ENV %d", envIndex + 1);
            if (font) {
                nvgFontFaceId(args.vg, font->handle);
                drawModalText(args.vg, envelopeText, 0, 11.f, t.dimText);
                drawModalText(args.vg, "SELECTED", 1, 18.f, t.flashText);
                drawModalText(args.vg, "GESTURE", 2, 10.f, t.primaryText);
            }
            nvgRestore(args.vg);
            return;
        }

        // Show recording indicator in Gesture mode
        if (module->isRecording && module->mode == Evocation::EnvelopeMode::GESTURE && font) {
            nvgFontFaceId(args.vg, font->handle);
            // Name the destination while the take is being played, not after.
            // With Recollect alternating A/B on its own, "ENV 1" alone left
            // no way to know which memory was about to be written.
            const int target = module->recollectRecordTarget();
            const std::string head = target >= 0
                ? string::f("ENV %d > %s", envIndex + 1, target == 0 ? "A" : "B")
                : string::f("ENV %d", envIndex + 1);
            drawModalText(args.vg, head, 0, 11.f, t.dimText);
            drawModalText(args.vg, "RECORDING", 1, 17.f, t.flashText);

            // Progress bar
            float progress = clamp(module->recordingTime / module->maxRecordingTime, 0.f, 1.f);
            const float barWidth = safeWidth * 0.76f;
            const float barHeight = 4.0f;
            const float barX = padding + (safeWidth - barWidth) * 0.5f;
            const float barY = modalRowY(2) - barHeight * 0.5f;

            // Background bar (dim)
            nvgBeginPath(args.vg);
            nvgRoundedRect(args.vg, barX, barY, barWidth, barHeight, 2.0f);
            nvgFillColor(args.vg, t.progressBg);
            nvgFill(args.vg);

            // Progress fill
            if (progress > 0.001f) {
                nvgBeginPath(args.vg);
                nvgRoundedRect(args.vg, barX, barY, barWidth * progress, barHeight, 2.0f);
                nvgFillColor(args.vg, t.progressFill);
                nvgFill(args.vg);
            }

            nvgRestore(args.vg);
            return;
        }

        // Clock acquisition gets its own stable screen. Only the MEAS CLK
        // title blinks; the selected fit and edge progress remain stationary.
        int selectedClockFit = module->getClockFitMode(envIndex);
        bool measuringClock = module->mode == Evocation::EnvelopeMode::GESTURE
            && selectedClockFit != static_cast<int>(Evocation::ClockFitMode::FREE)
            && module->inputs[Evocation::CLOCK_INPUT].isConnected()
            && !module->clockPeriodValid;
        if (measuringClock && font) {
            nvgFontFaceId(args.vg, font->handle);

            std::string fitContext = string::f("ENV %d  FIT %s",
                envIndex + 1,
                Evocation::clockFitModeShortLabel(selectedClockFit));
            drawModalText(args.vg, fitContext, 0, 10.f, t.dimText);

            bool measurementFlashOn = std::fmod(
                (float)system::getTime() * 2.5f, 1.f) < 0.52f;
            if (measurementFlashOn) {
                drawModalText(args.vg, "MEAS CLK", 1, 18.f, t.flashText);
            }

            int measuredEdges = clamp(
                module->clockMeasurementEdges, 0, Evocation::CLOCK_EDGES_TO_LOCK);
            std::string edgeProgress = string::f("EDGES %d/%d",
                measuredEdges, Evocation::CLOCK_EDGES_TO_LOCK);
            drawModalText(args.vg, edgeProgress, 2, 10.f, t.primaryText);

            const float dotSpacing = 9.f;
            const float dotsStartX = box.size.x * 0.5f
                - dotSpacing * (Evocation::CLOCK_EDGES_TO_LOCK - 1) * 0.5f;
            const float dotsY = std::min(modalRowY(2) + 11.f, box.size.y - 6.f);
            for (int edge = 0; edge < Evocation::CLOCK_EDGES_TO_LOCK; ++edge) {
                nvgBeginPath(args.vg);
                nvgCircle(args.vg, dotsStartX + edge * dotSpacing, dotsY, 1.7f);
                nvgFillColor(args.vg,
                    edge < measuredEdges ? t.accentText : t.progressBg);
                nvgFill(args.vg);
            }

            nvgRestore(args.vg);
            return;
        }

        // Display last touched parameter if available
        if (module->lastTouched.hasParam && module->lastTouched.timer > 0.f && font) {
            nvgFontFaceId(args.vg, font->handle);

            std::string nameStr = module->lastTouched.name;
            std::string valueStr = module->lastTouched.value;
            bool isLeadTrimmed = (valueStr == "LEAD TRIMMED");
            bool isTailTrimmed = (valueStr == "TAIL TRIMMED");
            bool isNoTrim = (nameStr.empty() && valueStr == "NO TRIM");

            if (isLeadTrimmed || isTailTrimmed || isNoTrim) {
                drawModalText(args.vg, "GESTURE", 0, 10.f, t.dimText);
                if (isNoTrim) {
                    drawModalText(args.vg, "NO TRIM", 1, 18.f, t.valueText);
                } else {
                    drawModalText(args.vg, isLeadTrimmed ? "LEAD" : "TAIL",
                        1, 17.f, t.primaryText);
                    drawModalText(args.vg, "TRIMMED", 2, 17.f, t.valueText);
                }
            } else {
                // Every parameter notification uses the same fixed three-row
                // grid: context, parameter, value. Parsing the stable ENV #
                // prefix keeps multi-word names such as CLOCK FIT together.
                std::string contextLine;
                std::string parameterLine = nameStr;
                if (nameStr.compare(0, 4, "ENV ") == 0) {
                    size_t prefixEnd = nameStr.find(' ', 4);
                    if (prefixEnd != std::string::npos) {
                        contextLine = nameStr.substr(0, prefixEnd);
                        parameterLine = nameStr.substr(prefixEnd + 1);
                    }
                }
                drawModalText(args.vg, contextLine, 0, 11.f, t.dimText);
                drawModalText(args.vg, parameterLine, 1, 15.f, t.primaryText);
                drawModalText(args.vg, valueStr, 2, 16.f, t.valueText);
            }
        } else if (font) {
            // Default display showing current envelope
            bool hasEnv = module->hasRecordedEnvelope();

            if (hasEnv && !module->envelope.empty()) {
                // Draw envelope waveform on OLED
                const float bottomPadding = 6.0f;
                Rect graph = envelopeGraphRect();
                const float graphX = graph.pos.x;
                const float graphY = graph.pos.y;
                const float graphWidth = graph.size.x;
                const float graphHeight = graph.size.y;

                // When looping, tint the active window without obscuring the
                // recorded waveform or voltage grid.
                if (module->mode == Evocation::EnvelopeMode::GESTURE
                    && module->isLoopEnabled(envIndex)) {
                    float startX = graphX + module->getLoopStartPoint(envIndex) * graphWidth;
                    float endX = graphX + module->getLoopEndPoint(envIndex) * graphWidth;
                    NVGcolor regionColor = t.accentText;
                    regionColor.a = 0.075f;
                    nvgBeginPath(args.vg);
                    nvgRect(args.vg, startX, graphY, std::max(endX - startX, 0.f), graphHeight);
                    nvgFillColor(args.vg, regionColor);
                    nvgFill(args.vg);
                }

                // Draw grid lines
                nvgStrokeColor(args.vg, t.gridCenter);
                nvgStrokeWidth(args.vg, 0.5f);
                // Horizontal center line (5V)
                nvgBeginPath(args.vg);
                nvgMoveTo(args.vg, graphX, graphY + graphHeight * 0.5f);
                nvgLineTo(args.vg, graphX + graphWidth, graphY + graphHeight * 0.5f);
                nvgStroke(args.vg);

                // Draw 10V line (top) and 0V line (bottom)
                nvgStrokeColor(args.vg, t.gridBounds);
                nvgStrokeWidth(args.vg, 0.5f);
                // 10V line at top
                nvgBeginPath(args.vg);
                nvgMoveTo(args.vg, graphX, graphY);
                nvgLineTo(args.vg, graphX + graphWidth, graphY);
                nvgStroke(args.vg);
                // 0V line at bottom
                nvgBeginPath(args.vg);
                nvgMoveTo(args.vg, graphX, graphY + graphHeight);
                nvgLineTo(args.vg, graphX + graphWidth, graphY + graphHeight);
                nvgStroke(args.vg);

                // Check if envelope is inverted
                bool inverted = module->invertStates[envIndex];

                // Draw envelope waveform
                nvgStrokeColor(args.vg, t.waveform);
                nvgStrokeWidth(args.vg, 0.9f);
                nvgLineCap(args.vg, NVG_ROUND);
                nvgLineJoin(args.vg, NVG_ROUND);

                nvgBeginPath(args.vg);
                bool first = true;
                bool showingRecollectMemory = module->hasRecollectGesture();
                if (showingRecollectMemory) {
                    constexpr int displaySamples = 240;
                    for (int sample = 0; sample < displaySamples; ++sample) {
                        float phase = static_cast<float>(sample)
                            / static_cast<float>(displaySamples - 1);
                        float x = graphX + phase * graphWidth;
                        float rawValue = module->recollectSelectedEnvelopeValue(phase);
                        float displayValue = module->normalizeEnvelopeValueForDisplay(rawValue, envIndex);
                        float yValue = inverted ? displayValue : (1.0f - displayValue);
                        float y = graphY + yValue * graphHeight;

                        if (first) {
                            nvgMoveTo(args.vg, x, y);
                            first = false;
                        } else {
                            nvgLineTo(args.vg, x, y);
                        }
                    }
                } else {
                    for (const auto& point : module->envelope) {
                        float x = graphX + point.time * graphWidth;
                        float displayValue = module->normalizeEnvelopeValueForDisplay(point.y, envIndex);
                        float yValue = inverted ? displayValue : (1.0f - displayValue);
                        float y = graphY + yValue * graphHeight;

                        if (first) {
                            nvgMoveTo(args.vg, x, y);
                            first = false;
                        } else {
                            nvgLineTo(args.vg, x, y);
                        }
                    }
                }
                nvgStroke(args.vg);

                // Draw envelope points as tiny bright dots
                if (!showingRecollectMemory) {
                    nvgFillColor(args.vg, t.envPoints);
                    for (const auto& point : module->envelope) {
                        float x = graphX + point.time * graphWidth;
                        float displayValue = module->normalizeEnvelopeValueForDisplay(point.y, envIndex);
                        float yValue = inverted ? displayValue : (1.0f - displayValue);
                        float y = graphY + yValue * graphHeight;

                        nvgBeginPath(args.vg);
                        nvgCircle(args.vg, x, y, 0.8f);
                        nvgFill(args.vg);
                    }
                }

                // Draw per-voice playback scanlines (one shade per supported voice)
                std::vector<int> activeVoices;
                const int maxVoiceVisuals = Evocation::MAX_POLY_CHANNELS;
                for (int voice = 0; voice < maxVoiceVisuals; ++voice) {
                    if (module->isPlaybackActive(envIndex, voice)) {
                        activeVoices.push_back(voice);
                    }
                }

                for (size_t idx = 0; idx < activeVoices.size(); ++idx) {
                    int voice = activeVoices[idx];
                    float phase = clamp(module->getPlaybackPhase(envIndex, voice), 0.f, 1.f);
                    float playheadX = graphX + phase * graphWidth;

                    // Voices beyond the defined shades reuse the dimmest one
                    // (they were previously zero-initialized, i.e. invisible)
                    NVGcolor color = t.voiceColors[std::min(idx, (size_t)(OledThemePalette::NUM_VOICE_SHADES - 1))];
                    nvgBeginPath(args.vg);
                    nvgMoveTo(args.vg, playheadX, graphY);
                    nvgLineTo(args.vg, playheadX, graphY + graphHeight);
                    nvgStrokeColor(args.vg, color);
                    nvgStrokeWidth(args.vg, 0.7f);
                    nvgStroke(args.vg);
                }

                // Per-envelope loop boundaries. The vertical guides provide
                // an easy click target, while the colored points show the
                // exact waveform value at each boundary.
                if (module->mode == Evocation::EnvelopeMode::GESTURE
                    && module->isLoopEnabled(envIndex)) {
                    auto drawLoopMarker = [&](float phase, NVGcolor markerColor) {
                        float markerX = graphX + phase * graphWidth;
                        float rawValue = module->hasRecollectGesture()
                            ? module->recollectSelectedEnvelopeValue(phase)
                            : module->interpolateEnvelope(phase);
                        float displayValue = module->normalizeEnvelopeValueForDisplay(rawValue, envIndex);
                        float yValue = inverted ? displayValue : (1.f - displayValue);
                        float markerY = graphY + yValue * graphHeight;

                        NVGcolor guideColor = markerColor;
                        guideColor.a *= 0.58f;
                        nvgBeginPath(args.vg);
                        nvgMoveTo(args.vg, markerX, graphY);
                        nvgLineTo(args.vg, markerX, graphY + graphHeight);
                        nvgStrokeColor(args.vg, guideColor);
                        nvgStrokeWidth(args.vg, 0.75f);
                        nvgStroke(args.vg);

                        nvgBeginPath(args.vg);
                        nvgCircle(args.vg, markerX, markerY, 2.5f);
                        nvgFillColor(args.vg, markerColor);
                        nvgFill(args.vg);
                        nvgStrokeColor(args.vg, nvgRGBA(12, 14, 16, 220));
                        nvgStrokeWidth(args.vg, 0.65f);
                        nvgStroke(args.vg);
                    };

                    drawLoopMarker(module->getLoopStartPoint(envIndex), t.accentText);
                    drawLoopMarker(module->getLoopEndPoint(envIndex), t.flashText);
                }

                // Build the three top-row parameter values first, then place
                // them at the centers of equal-width columns. Fitting each
                // value to its own column keeps duration clear of speed.
                std::string leftText;
                std::string timeText;
                std::string rightText;
                if (module->mode == Evocation::EnvelopeMode::ADSR) {
                    // ADSR mode: show stage duration (or level for sustain)
                    leftText = string::f(envIndex == 2 ? "%.2f" : "%.1fs",
                                         module->adsrStageValue(envIndex));
                    timeText = string::f("%.1fs", module->getEnvelopeDuration());
                    rightText = Evocation::adsrContourShortLabel(module->adsrStageContour(envIndex));
                } else {
                    int clockFit = module->getClockFitMode(envIndex);
                    float speed = module->params[Evocation::SPEED_1_PARAM + envIndex].getValue();
                    leftText = string::f("%.1fx", speed);
                    if (clockFit != static_cast<int>(Evocation::ClockFitMode::FREE)) {
                        timeText = Evocation::clockFitModeShortLabel(clockFit);
                    } else {
                        timeText = "FREE";
                    }
                    float phaseDeg = module->phaseOffsets[envIndex] * 360.0f;
                    rightText = string::f("%03.0f°", phaseDeg);
                }

                nvgFontFaceId(args.vg, font->handle);

                // The Gesture timing mode is also a direct touch control. A
                // restrained OLED capsule makes its hit target apparent while
                // preserving the flat screen treatment used elsewhere.
                if (module->mode == Evocation::EnvelopeMode::GESTURE) {
                    Rect timingControl = clockFitControlRect();
                    constexpr float horizontalInset = 2.0f;
                    constexpr float verticalInset = 2.0f;
                    timingControl.pos = timingControl.pos.plus(Vec(horizontalInset, verticalInset));
                    timingControl.size = timingControl.size.minus(Vec(horizontalInset * 2.f, verticalInset * 2.f));

                    NVGcolor fillColor = t.accentText;
                    fillColor.a *= 0.10f;
                    NVGcolor outlineColor = t.accentText;
                    outlineColor.a *= 0.72f;

                    nvgBeginPath(args.vg);
                    nvgRoundedRect(args.vg,
                                   timingControl.pos.x, timingControl.pos.y,
                                   timingControl.size.x, timingControl.size.y,
                                   2.2f);
                    nvgFillColor(args.vg, fillColor);
                    nvgFill(args.vg);
                    nvgStrokeColor(args.vg, outlineColor);
                    nvgStrokeWidth(args.vg, 0.7f);
                    nvgStroke(args.vg);
                }

                drawPerformanceValue(args.vg, leftText, 0, t.primaryText);
                drawPerformanceValue(args.vg, timeText, 1, t.accentText);
                drawPerformanceValue(args.vg, rightText, 2, t.primaryText);

                // Draw envelope label at bottom center
                nvgFontSize(args.vg, 12.f);
                nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_BOTTOM);
                nvgFillColor(args.vg, t.accentText);
                std::string text;
                if (module->mode == Evocation::EnvelopeMode::ADSR) {
                    const char* stages[] = {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"};
                    text = stages[envIndex];
                } else {
                    text = string::f("ENV %d", envIndex + 1);
                }
                nvgText(args.vg, performanceColumnX(1), box.size.y - bottomPadding, text.c_str(), nullptr);

                // Draw invert status at bottom left, aligned with the selected
                // envelope/stage label below the 0 V line.
                nvgFontSize(args.vg, 8.5f);
                nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_BOTTOM);
                nvgFillColor(args.vg, t.primaryText);
                std::string invertText = inverted ? "INV" : "";
                if (!invertText.empty()) {
                    nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_BOTTOM);
                    nvgText(args.vg, performanceColumnX(0), box.size.y - bottomPadding, invertText.c_str(), nullptr);
                }

                // Draw loop status at bottom right
                nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_BOTTOM);
                nvgFillColor(args.vg, t.primaryText);
                std::string loopText = module->mode == Evocation::EnvelopeMode::GESTURE
                    ? Evocation::loopModeShortLabel(module->getLoopMode(envIndex))
                    : (module->isLoopEnabled(envIndex) ? "LOOP" : "");
                if (!loopText.empty()) {
                    nvgText(args.vg, performanceColumnX(2), box.size.y - bottomPadding, loopText.c_str(), nullptr);
                }

            } else {
                // No envelope recorded
                nvgFontFaceId(args.vg, font->handle);
                if (module->mode == Evocation::EnvelopeMode::ADSR) {
                    drawModalText(args.vg, "ADSR", 0, 11.f, t.dimText);
                    drawModalText(args.vg, "READY", 1, 17.f, t.emptyText);
                    drawModalText(args.vg, "TRIGGER TO PLAY", 2, 9.f, t.primaryText);
                } else {
                    drawModalText(args.vg, string::f("ENV %d", envIndex + 1),
                        0, 11.f, t.dimText);
                    drawModalText(args.vg, "EMPTY", 1, 17.f, t.emptyText);
                    drawModalText(args.vg, "DRAW TO RECORD", 2, 9.f, t.primaryText);
                }
            }
        }

        nvgRestore(args.vg);
    }
};

// The actual Chiaroscuro jewel — JewelLEDLarge, whose draw() lays down the
// faceted body from res/leds/jewel_led_large.svg, then the lens shade, then the
// lamp additively over the top. The facets are the whole look; a jewel without
// that SVG is just a coloured disc.
//
// Two deviations from Chiaroscuro's use of it, both deliberate:
//
//  - 5 mm instead of its 8 mm default. Its draw() scales and centres the SVG
//    against box.size, so the footprint is free to change.
//  - ONE light instead of three. JewelLEDLarge::step() hardcodes a read of
//    firstLightId, +1 and +2; left alone on a single-channel light it picks up
//    the two lights that follow it in the enum, which here are the neighbouring
//    envelopes' INVERT states — the lamp would change colour with lanes that
//    have nothing to do with it.
struct EvocationJewelStatusLight : JewelLEDLarge {
    NVGcolor jewelColor = nvgRGB(255, 255, 255);

    EvocationJewelStatusLight() {
        box.size = mm2px(Vec(5.f, 5.f));
        baseColors.clear();
        addBaseColor(nvgRGB(255, 255, 255));
    }

    void step() override {
        // ModuleLightWidget::step(), NOT JewelLEDLarge::step() — see above.
        app::ModuleLightWidget::step();
        if (module && firstLightId >= 0 && firstLightId < (int) module->lights.size()) {
            const float b = clamp(module->lights[firstLightId].getBrightness(), 0.f, 1.f);
            color = nvgRGBAf(jewelColor.r * b, jewelColor.g * b, jewelColor.b * b, b);
        }
    }
};

struct EvocationInvertStatusLight : EvocationJewelStatusLight {
    EvocationInvertStatusLight() { jewelColor = nvgRGB(255, 140, 255); }
};

struct EvocationLoopStatusLight : EvocationJewelStatusLight {
    EvocationLoopStatusLight() { jewelColor = nvgRGB(0, 255, 220); }
};

// Reuses the button's existing black seat ring to show the selected lane.
// The button's own white lamp remains free to show envelope activity.
struct EvocationLaneButton : ShapetakerWhiteMomentaryLight {
    int lane = 0;

    void draw(const DrawArgs& args) override {
        ShapetakerWhiteMomentaryLight::draw(args);

        auto* evocation = dynamic_cast<Evocation*>(module);
        if (!evocation || lane < 0 || lane >= Evocation::NUM_ENVELOPES)
            return;

        const float cx = box.size.x * 0.5f;
        const float cy = box.size.y * 0.5f;
        const float minDim = std::min(box.size.x, box.size.y);
        // Match drawPanelCircularSeat() so the state colors sit directly on
        // the hardware's black ring instead of creating a larger orbit.
        const float ringRadius = minDim * 0.48f * 1.01f;
        const bool selected = evocation->currentEnvelopeIndex == lane;

        nvgSave(args.vg);
        nvgLineCap(args.vg, NVG_ROUND);

        if (selected) {
            const NVGcolor gold = nvgRGBA(255, 216, 110, 255);

            // Keep the glow tight enough to remain inside the button's own
            // footprint while preserving contrast over a bright activity lamp.
            nvgGlobalCompositeOperation(args.vg, NVG_LIGHTER);
            nvgBeginPath(args.vg);
            nvgCircle(args.vg, cx, cy, ringRadius);
            nvgStrokeColor(args.vg, nvgRGBA(255, 196, 72, 76));
            nvgStrokeWidth(args.vg, 2.0f);
            nvgStroke(args.vg);
            nvgGlobalCompositeOperation(args.vg, NVG_SOURCE_OVER);

            nvgBeginPath(args.vg);
            nvgCircle(args.vg, cx, cy, ringRadius);
            nvgStrokeColor(args.vg, gold);
            nvgStrokeWidth(args.vg, 1.0f);
            nvgStroke(args.vg);
        }

        nvgRestore(args.vg);
    }
};
