#pragma once
#include <rack.hpp>
#include <nanovg.h>
#include <cmath>
#include <vector>
#include "../graphics/drawing.hpp"
#include "../graphics/lighting.hpp"
#include "theme.hpp"   // sevenseg digits take a DisplayTheme

// Forward declaration so bezels can load bundled assets without including plugin.hpp here
extern Plugin* pluginInstance;

using namespace rack;

namespace shapetaker {
namespace ui {

// ============================================================================
// SEVEN-SEGMENT DIGITS
// ============================================================================
//
// Extracted from Tetrarch so more than one module can use it. The geometry is
// unchanged: bevelled segments, a faint unlit outline so the dead segments
// still read as physical, and a hot core inside the lit ones.
//
// Bit order is A top, B upper-right, C lower-right, D bottom, E lower-left,
// F upper-left, G middle.
namespace sevenseg {

inline uint8_t segmentsFor(char c) {
    // bit order: A top, B upper-right, C lower-right, D bottom,
    // E lower-left, F upper-left, G middle.
    switch (c) {
        case '0': return 0x3f;
        case '1': return 0x06;
        case '2': return 0x5b;
        case '3': return 0x4f;
        case '4': return 0x66;
        case '5': return 0x6d;
        case '6': return 0x7d;
        case '7': return 0x07;
        case '8': return 0x7f;
        case '9': return 0x6f;
        case 'A': return 0x77;
        case 'B':
        case 'b': return 0x7c;
        case 'C': return 0x39;
        case 'D':
        case 'd': return 0x5e;
        case 'E': return 0x79;
        case 'F': return 0x71;
        case 'L': return 0x38;
        case 'P': return 0x73;
        case 'X':
        case 'x': return 0x76;
        case '-': return 0x40;
        default: return 0x00;
    }
}

inline void drawSegment(NVGcontext* vg, float x, float y, float w, float h, bool horizontal, NVGcolor color) {
    float bevel = std::min(w, h) * 0.42f;
    nvgBeginPath(vg);
    if (horizontal) {
        nvgMoveTo(vg, x + bevel, y);
        nvgLineTo(vg, x + w - bevel, y);
        nvgLineTo(vg, x + w, y + h * 0.5f);
        nvgLineTo(vg, x + w - bevel, y + h);
        nvgLineTo(vg, x + bevel, y + h);
        nvgLineTo(vg, x, y + h * 0.5f);
    } else {
        nvgMoveTo(vg, x + w * 0.5f, y);
        nvgLineTo(vg, x + w, y + bevel);
        nvgLineTo(vg, x + w, y + h - bevel);
        nvgLineTo(vg, x + w * 0.5f, y + h);
        nvgLineTo(vg, x, y + h - bevel);
        nvgLineTo(vg, x, y + bevel);
    }
    nvgClosePath(vg);
    nvgFillColor(vg, color);
    nvgFill(vg);
}

inline void drawDigit(NVGcontext* vg, char c, float x, float y, float w, float h,
                      ThemeManager::DisplayTheme::Theme theme) {
    using DisplayTheme = ThemeManager::DisplayTheme;
    uint8_t mask = segmentsFor(c);
    float t = std::max(1.05f, std::min(w, h) * 0.105f);
    float insetX = w * 0.12f;
    float insetY = h * 0.08f;
    float segW = w - insetX * 2.f;
    float vertH = (h - insetY * 2.f - t * 3.f) * 0.5f;
    float leftX = x + insetX;
    float rightX = x + w - insetX - t;
    float topY = y + insetY;
    float midY = y + h * 0.5f - t * 0.5f;
    float botY = y + h - insetY - t;
    float upperY = topY + t;
    float lowerY = midY + t;

    NVGcolor primary = DisplayTheme::getPrimaryColor(theme);
    float dimR = 0.f, dimG = 0.f, dimB = 0.f;
    DisplayTheme::getTraceDimRGB(theme, dimR, dimG, dimB);
    // Leave a faint physical segment outline in the dark glass while
    // preserving strong separation from the illuminated segments.
    NVGcolor off = nvgRGBAf(dimR, dimG, dimB, 0.12f);
    NVGcolor glow = nvgRGBAf(primary.r, primary.g, primary.b, 0.23f);
    NVGcolor on = nvgRGBAf(primary.r, primary.g, primary.b, 0.93f);
    NVGcolor hot = nvgRGBAf(
        clamp(primary.r * 0.55f + 0.45f, 0.f, 1.f),
        clamp(primary.g * 0.55f + 0.45f, 0.f, 1.f),
        clamp(primary.b * 0.55f + 0.45f, 0.f, 1.f),
        0.75f);

    auto drawOne = [&](int bit, float sx, float sy, float sw, float sh, bool horizontal) {
        bool active = (mask & (1u << bit)) != 0;
        if (active) {
            drawSegment(vg, sx - 0.5f, sy - 0.5f, sw + 1.0f, sh + 1.0f, horizontal, glow);
            drawSegment(vg, sx, sy, sw, sh, horizontal, on);
            drawSegment(vg, sx + sw * 0.18f, sy + sh * 0.22f, sw * 0.64f, sh * 0.26f, horizontal, hot);
        } else {
            drawSegment(vg, sx, sy, sw, sh, horizontal, off);
        }
    };

    drawOne(0, x + insetX, topY, segW, t, true);
    drawOne(1, rightX, upperY, t, vertH, false);
    drawOne(2, rightX, lowerY, t, vertH, false);
    drawOne(3, x + insetX, botY, segW, t, true);
    drawOne(4, leftX, lowerY, t, vertH, false);
    drawOne(5, leftX, upperY, t, vertH, false);
    drawOne(6, x + insetX, midY, segW, t, true);
}


// Draw a decimal point CENTRED in its own cell.
//
// It used to be tucked into the bottom-right corner of a digit cell, which put
// it hard against the next digit. Give it a narrow cell of its own and pass
// that in; the caller owns the spacing, this just fills it.
inline void drawPoint(NVGcontext* vg, float x, float y, float w, float h,
                      ThemeManager::DisplayTheme::Theme theme) {
    using DisplayTheme = ThemeManager::DisplayTheme;
    NVGcolor primary = DisplayTheme::getPrimaryColor(theme);
    const float r = std::max(1.0f, h * 0.075f);
    const float cx = x + w * 0.5f;
    const float cy = y + h - r * 1.9f;
    nvgBeginPath(vg);
    nvgCircle(vg, cx, cy, r * 1.9f);
    nvgFillColor(vg, nvgRGBAf(primary.r, primary.g, primary.b, 0.09f));
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgCircle(vg, cx, cy, r);
    nvgFillColor(vg, nvgRGBAf(primary.r, primary.g, primary.b, 0.72f));
    nvgFill(vg);
}

} // namespace sevenseg

// ============================================================================
// PANEL OVERLAYS
// ============================================================================

// Full-module randomized wear for a cohesive vintage look. Add early so it
// sits beneath the controls, with its box sized to the panel.
struct PanelWearOverlay : TransparentWidget {
    unsigned int baseSeed = 0u;

    PanelWearOverlay() {
        baseSeed = rack::random::u32();
    }

    void draw(const DrawArgs& args) override {
        float w = box.size.x;
        float h = box.size.y;
        // Sparse randomized wear with paired highlight/shadow scratches and soft scuffs.
        int scratchCount = rack::math::clamp(static_cast<int>((w * h) / 4700.0f), 14, 56);
        graphics::drawMicroScratches(args, 0.0f, 0.0f, w, h, scratchCount, baseSeed, 0.915f);
    }
};

// ============================================================================
// CUSTOM LED WIDGETS
// ============================================================================

// Global brightness cap for jewel LEDs.  Lower values let the SVG facets
// show through at full drive, like a guitar-amp power jewel.
static constexpr float kJewelMaxBrightness = 0.99f;

static inline float jewelBrightness(NVGcolor color) {
    return std::max({color.r, color.g, color.b, color.a});
}

static inline void drawAmpJewelLensShade(const widget::Widget::DrawArgs& args, Vec boxSize, float lensFraction = 0.40f) {
    const float cx = boxSize.x * 0.5f;
    const float cy = boxSize.y * 0.5f;
    const float lensRadius = lensFraction * std::min(boxSize.x, boxSize.y);

    NVGpaint shade = nvgRadialGradient(args.vg, cx, cy, lensRadius * 0.10f, lensRadius,
        nvgRGBA(12, 12, 15, 142), nvgRGBA(2, 2, 4, 222));
    nvgBeginPath(args.vg);
    nvgCircle(args.vg, cx, cy, lensRadius);
    nvgFillPaint(args.vg, shade);
    nvgFill(args.vg);

    nvgBeginPath(args.vg);
    nvgCircle(args.vg, cx, cy, lensRadius * 0.96f);
    nvgStrokeWidth(args.vg, std::max(0.65f, lensRadius * 0.12f));
    nvgStrokeColor(args.vg, nvgRGBA(0, 0, 0, 138));
    nvgStroke(args.vg);
}

static inline void drawAmpJewelLight(const widget::Widget::DrawArgs& args, Vec boxSize, NVGcolor color,
                                     float lensFraction = 0.36f, float bulbFraction = 0.46f) {
    float brightness = jewelBrightness(color);
    if (brightness <= 1e-3f)
        return;

    const float minSize = std::min(boxSize.x, boxSize.y);
    const float cx = boxSize.x * 0.5f;
    const float cy = boxSize.y * 0.5f;
    const float lensRadius = lensFraction * minSize;
    const float bulbRadius = lensRadius * (bulbFraction * 1.08f);
    const float glow = clamp(std::pow(brightness, 0.58f) * 1.70f, 0.f, 1.f);
    const float coreGlow = clamp(std::pow(brightness, 0.45f) * 1.85f, 0.f, 1.f);

    nvgSave(args.vg);
    nvgScissor(args.vg, cx - lensRadius, cy - lensRadius, lensRadius * 2.f, lensRadius * 2.f);

    // Faint inner lens tint, not a full-lens wash.
    NVGcolor tintInner = color;
    tintInner.a = 0.28f * glow;
    NVGcolor tintOuter = color;
    tintOuter.a = 0.0f;
    NVGpaint tint = nvgRadialGradient(args.vg, cx, cy, bulbRadius * 0.75f, lensRadius, tintInner, tintOuter);
    nvgBeginPath(args.vg);
    nvgCircle(args.vg, cx, cy, lensRadius);
    nvgFillPaint(args.vg, tint);
    nvgFill(args.vg);

    // Diffused lamp glow around the bulb. This brightens the jewel without
    // making the central filament larger or washing onto the panel.
    NVGcolor diffuseInner = color;
    diffuseInner.a = 0.46f * glow;
    NVGcolor diffuseOuter = color;
    diffuseOuter.a = 0.06f * glow;
    NVGpaint diffuse = nvgRadialGradient(args.vg, cx, cy, bulbRadius * 0.48f, lensRadius * 0.94f,
        diffuseInner, diffuseOuter);
    nvgBeginPath(args.vg);
    nvgCircle(args.vg, cx, cy, lensRadius * 0.92f);
    nvgFillPaint(args.vg, diffuse);
    nvgFill(args.vg);

    // Bright center bulb for zoomed-out readability.
    NVGcolor bulbInner = nvgRGBAf(
        std::min(color.r * 1.35f + 0.22f, 1.f),
        std::min(color.g * 1.35f + 0.22f, 1.f),
        std::min(color.b * 1.35f + 0.22f, 1.f),
        1.0f * coreGlow);
    NVGcolor bulbOuter = color;
    bulbOuter.a = 0.0f;
    NVGpaint bulb = nvgRadialGradient(args.vg, cx, cy, 0.f, bulbRadius, bulbInner, bulbOuter);
    nvgBeginPath(args.vg);
    nvgCircle(args.vg, cx, cy, bulbRadius);
    nvgFillPaint(args.vg, bulb);
    nvgFill(args.vg);

    NVGcolor filament = nvgRGBAf(1.f, 1.f, 1.f, 0.62f * coreGlow);
    nvgBeginPath(args.vg);
    nvgCircle(args.vg, cx, cy, std::max(1.0f, bulbRadius * 0.18f));
    nvgFillColor(args.vg, filament);
    nvgFill(args.vg);

    nvgResetScissor(args.vg);
    nvgRestore(args.vg);
}

// Base class for jewel LEDs with RGB mixing and layered effects
template<int SIZE>
class JewelLEDBase : public ModuleLightWidget {
protected:
    NVGcolor getLayeredColor(float r, float g, float b, float maxBrightness) const {
        return nvgRGBAf(r, g, b, fmaxf(r, fmaxf(g, b)) * maxBrightness);
    }
    
    void drawJewelLayers(const DrawArgs& args, float r, float g, float b, float maxBrightness) {
        if (maxBrightness < 0.01f) {
            drawOffState(args);
            return;
        }
        
        float cx = box.size.x * 0.5f;
        float cy = box.size.y * 0.5f;
        float radius = 0.32f * std::min(box.size.x, box.size.y);
        
        // Small internal bulb: the jewel lens is larger than the visible lamp.
        NVGpaint outerGlow = nvgRadialGradient(args.vg, cx, cy, radius * 0.35f, radius,
            nvgRGBAf(r, g, b, 0.22f * maxBrightness), nvgRGBAf(r, g, b, 0.0f));
        nvgBeginPath(args.vg);
        nvgCircle(args.vg, cx, cy, radius);
        nvgFillPaint(args.vg, outerGlow);
        nvgFill(args.vg);
        
        // Layer 2: Warm center
        NVGpaint mediumRing = nvgRadialGradient(args.vg, cx, cy, 0.f, radius * 0.62f,
            nvgRGBAf(r * 1.2f, g * 1.2f, b * 1.2f, 0.58f * maxBrightness),
            nvgRGBAf(r, g, b, 0.0f));
        nvgBeginPath(args.vg);
        nvgCircle(args.vg, cx, cy, radius * 0.62f);
        nvgFillPaint(args.vg, mediumRing);
        nvgFill(args.vg);
        
        // Layer 3: Tiny bright filament
        NVGpaint innerCore = nvgRadialGradient(args.vg, cx, cy, 0, radius * 0.22f,
            nvgRGBAf(1, 1, 1, 0.50f * maxBrightness), 
            nvgRGBAf(r * 1.4f, g * 1.4f, b * 1.4f, 0.0f));
        nvgBeginPath(args.vg);
        nvgCircle(args.vg, cx, cy, radius * 0.22f);
        nvgFillPaint(args.vg, innerCore);
        nvgFill(args.vg);
    }
    
    // Override the default VCV Rack halo so glow stays tightly inside the lens.
    // Real guitar-amp jewel cases emit a faint rim glow but do NOT illuminate the bezel.
    void drawHalo(const DrawArgs& args) override {
        // Amp-style jewels should not spill colored light onto the panel.
    }

    void drawOffState(const DrawArgs& args) {
        float cx = box.size.x * 0.5f;
        float cy = box.size.y * 0.5f;
        float radius = 0.5f * std::min(box.size.x, box.size.y);
        
        // Dark background (no hard rim to keep bezel clean)
        nvgBeginPath(args.vg);
        nvgCircle(args.vg, cx, cy, radius * 0.8f);
        nvgFillColor(args.vg, nvgRGBA(24, 24, 28, 160));
        nvgFill(args.vg);
    }
    
public:
    JewelLEDBase() {
        // Default; specific LEDs will set mm-based sizes in their constructors
        box.size = Vec(SIZE, SIZE);
    }
    
    void drawLight(const DrawArgs& args) override {
        if (!module) return;
        
        // Get the RGB light values from the module's lights array
        float brightness[3] = {};
        for (int i = 0; i < 3; i++) {
            if (firstLightId + i < (int)module->lights.size()) {
                brightness[i] = module->lights[firstLightId + i].getBrightness();
            }
        }
        NVGcolor color = nvgRGBAf(
            brightness[0] * kJewelMaxBrightness,
            brightness[1] * kJewelMaxBrightness,
            brightness[2] * kJewelMaxBrightness,
            fmaxf(brightness[0], fmaxf(brightness[1], brightness[2])) * kJewelMaxBrightness);
        drawAmpJewelLight(args, box.size, color, 0.36f, 0.48f);
    }
};

// Specific LED sizes
class LargeJewelLED : public JewelLEDBase<30> {
public:
    LargeJewelLED() {
        bgColor = nvgRGBA(0, 0, 0, 0);
        borderColor = nvgRGBA(0, 0, 0, 0);
        // Add RGB base colors for the MultiLightWidget
        addBaseColor(nvgRGB(255, 0, 0));   // Red
        addBaseColor(nvgRGB(0, 255, 0));   // Green  
        addBaseColor(nvgRGB(0, 0, 255));   // Blue
        // Hardware-friendly lens: 12 mm
        box.size = mm2px(Vec(12.f, 12.f));
    }
};

class SmallJewelLED : public JewelLEDBase<15> {
public:
    SmallJewelLED() {
        bgColor = nvgRGBA(0, 0, 0, 0);
        borderColor = nvgRGBA(0, 0, 0, 0);
        // Add RGB base colors for the MultiLightWidget
        addBaseColor(nvgRGB(255, 0, 0));   // Red
        addBaseColor(nvgRGB(0, 255, 0));   // Green  
        addBaseColor(nvgRGB(0, 0, 255));   // Blue
        // Hardware-friendly lens: 10 mm
        box.size = mm2px(Vec(10.f, 10.f));
    }
};

// Single-channel white small jewel LED.
// Uses one module light value (no RGB channel coupling) while keeping jewel styling.
class WhiteJewelLEDSmall : public ModuleLightWidget {
private:
    widget::SvgWidget* sw = nullptr;

public:
    WhiteJewelLEDSmall() {
        // Match existing small jewel footprint.
        box.size = Vec(10.f, 10.f);

        sw = new widget::SvgWidget;
        std::shared_ptr<Svg> svg = APP->window->loadSvg(asset::plugin(pluginInstance, "res/leds/jewel_led_small.svg"));
        if (svg) {
            sw->setSvg(svg);
            // Source art is larger than this footprint; center it.
            sw->box.pos = Vec(-2.5f, -2.5f);
            addChild(sw);
        }

        // One white channel only.
        addBaseColor(nvgRGB(255, 255, 255));
    }

    void drawLight(const DrawArgs& args) override {
        float brightness = std::max({color.r, color.g, color.b, color.a});
        if (brightness <= 1e-3f) {
            return;
        }

        drawAmpJewelLight(args, box.size, color, 0.36f, 0.50f);
    }

    void drawHalo(const DrawArgs& args) override {
        // Amp-style jewel lenses do not cast a panel halo.
    }

    void draw(const DrawArgs& args) override {
        if (children.empty()) {
            nvgBeginPath(args.vg);
            nvgCircle(args.vg, 5.f, 5.f, 4.8f);
            nvgFillColor(args.vg, nvgRGB(0xc0, 0xc0, 0xc0));
            nvgFill(args.vg);

            nvgBeginPath(args.vg);
            nvgCircle(args.vg, 5.f, 5.f, 3.2f);
            nvgFillColor(args.vg, nvgRGB(0x33, 0x33, 0x33));
            nvgFill(args.vg);
        }

        // Draw jewel body/facets first.
        widget::Widget::draw(args);

        nvgSave(args.vg);
        nvgTranslate(args.vg, -2.5f, -2.5f);
        drawAmpJewelLensShade(args, Vec(15.f, 15.f), 0.38f);
        nvgRestore(args.vg);

        // Overlay illuminated white lens.
        nvgSave(args.vg);
        nvgGlobalAlpha(args.vg, 0.95f);
        nvgGlobalCompositeOperation(args.vg, NVG_LIGHTER);
        drawLight(args);
        nvgGlobalCompositeOperation(args.vg, NVG_SOURCE_OVER);
        drawHalo(args);
        nvgRestore(args.vg);
    }
};

// Jewel LED with integrated brass bezel (keeps lens smaller than the ring)
// Fit an SVG into a widget's box, centred and scaled.
//
// widget::SvgWidget does NOT scale its drawing to box.size: setSvg() sizes the
// widget FROM the svg, and any later assignment to box.size is simply ignored
// when it draws. Assigning it anyway is the natural-looking mistake, and it is
// silent — brass_bezel_small.svg is 12x12 natural, so a 7 mm (20.7 px)
// indicator drew its bezel at 12 px anchored to the top-left corner while the
// lens stayed centred in the box. Visibly off by 4.3 px in both axes.
static inline widget::Widget* fitSvgToBox(const std::string& svgPath, Vec boxSize) {
    auto* svgWidget = new widget::SvgWidget;
    svgWidget->setSvg(APP->window->loadSvg(svgPath));
    auto* holder = new widget::TransformWidget;
    holder->box.pos = Vec(0.f, 0.f);
    holder->box.size = boxSize;
    if (svgWidget->box.size.x > 0.f && svgWidget->box.size.y > 0.f) {
        holder->scale(Vec(boxSize.x / svgWidget->box.size.x,
                          boxSize.y / svgWidget->box.size.y));
    }
    holder->addChild(svgWidget);
    return holder;
}

class SmallBezelJewelLED : public SmallJewelLED {
private:
    widget::Widget* bezel = nullptr;

public:
    SmallBezelJewelLED() {
        // Overall footprint slightly larger so the bezel frames the lens
        box.size = mm2px(Vec(9.f, 9.f));

        bezel = fitSvgToBox(asset::plugin(pluginInstance, "res/ui/brass_bezel_small.svg"), box.size);
        this->addChild(bezel);
    }

    void onAdd(const widget::Widget::AddEvent& e) override {
        SmallJewelLED::onAdd(e);
        if (bezel && !bezel->parent) {
            addChild(bezel);
        }
    }

    void draw(const widget::Widget::DrawArgs& args) override {
        // Draw bezel via child; just render the lens smaller than the ring
        nvgSave(args.vg);
        const float s = 0.6f;
        nvgTranslate(args.vg, box.size.x * (1.f - s) * 0.5f, box.size.y * (1.f - s) * 0.5f);
        nvgScale(args.vg, s, s);
        SmallJewelLED::draw(args);
        nvgRestore(args.vg);
    }
};

// Medium-sized LEDs (20px) for transmutation module
class MediumJewelLED : public JewelLEDBase<20> {
public:
    MediumJewelLED() {
        bgColor = nvgRGBA(0, 0, 0, 0);
        borderColor = nvgRGBA(0, 0, 0, 0);
        // Add RGB base colors for the MultiLightWidget
        addBaseColor(nvgRGB(255, 0, 0));   // Red
        addBaseColor(nvgRGB(0, 255, 0));   // Green  
        addBaseColor(nvgRGB(0, 0, 255));   // Blue
        // Hardware-friendly lens: 12 mm (matches large for prominent use)
        box.size = mm2px(Vec(12.f, 12.f));
    }
};

/**
 * Compact indicator light with an engraved brass bezel
 * Used for stage position LEDs on Torsion (gives hardware depth around the emitter)
 */
template<typename LIGHT = WhiteLight>
class BrassBezelSmallLight : public LIGHT {
private:
    widget::Widget* bezel = nullptr;

public:
    BrassBezelSmallLight() {
        // Larger footprint for Torsion stage indicators.
        this->box.size = mm2px(Vec(7.0f, 7.0f));
        this->bgColor = nvgRGBA(0, 0, 0, 0);
        this->borderColor = nvgRGBA(0, 0, 0, 0);

        bezel = fitSvgToBox(asset::plugin(pluginInstance, "res/ui/brass_bezel_small.svg"), this->box.size);
        this->addChild(bezel);
    }

    void drawLight(const widget::Widget::DrawArgs& args) override {
        nvgSave(args.vg);

        // Keep the lit lens well inside the bezel aperture.
        const float minSize = std::min(this->box.size.x, this->box.size.y);
        const float centerX = this->box.size.x * 0.5f;
        const float centerY = this->box.size.y * 0.5f;
        const float cx = centerX;
        const float cy = centerY;
        const float radius = 0.26f * minSize;        // slightly larger lens within the bezel
        const float innerRadius = radius * 0.58f;
        const float aperture = 0.3f * minSize;       // clip box roughly matching the bezel opening

        // Clip lens drawing so nothing bleeds past the aperture
        nvgScissor(args.vg, cx - aperture, cy - aperture, aperture * 2.f, aperture * 2.f);

        // Determine brightness from the incoming light color; fall back to alpha if channels are zero
        float brightness = std::max({this->color.a, this->color.r, this->color.g, this->color.b});

        // Always draw a neutral “unlit” lens so all stages look consistent when off
        NVGcolor unlitOuter = nvgRGBAf(0.82f, 0.82f, 0.82f, 0.04f);
        NVGcolor unlitInner = nvgRGBAf(1.f, 1.f, 1.f, 0.08f);
        NVGpaint unlitPaint = nvgRadialGradient(args.vg, cx, cy, innerRadius * 0.9f, radius,
            unlitInner, unlitOuter);
        nvgBeginPath(args.vg);
        nvgCircle(args.vg, cx, cy, radius);
        nvgFillPaint(args.vg, unlitPaint);
        nvgFill(args.vg);

        if (brightness > 1e-3f) {
            NVGcolor color = this->color;
            color.a = brightness * kJewelMaxBrightness;
            drawAmpJewelLight(args, this->box.size, color, 0.30f, 0.52f);
        }

        nvgResetScissor(args.vg);
        nvgRestore(args.vg);
    }

    void drawHalo(const widget::Widget::DrawArgs& args) override {
        // Brass-bezel indicators should read as small lamps, not panel glows.
    }

    void draw(const widget::Widget::DrawArgs& args) override {
        // Draw lens first, then bezel over the top to cover any overhang.
        drawAmpJewelLensShade(args, this->box.size, 0.30f);
        drawLight(args);
        drawHalo(args);
        widget::Widget::draw(args);
    }

    void drawLayer(const widget::Widget::DrawArgs& args, int layer) override {
        // Suppress LightWidget's default layer-1 light pass since this widget
        // already renders lens/halo explicitly in draw().
        if (layer == 1) {
            return;
        }
        widget::Widget::drawLayer(args, layer);
    }
};

// Teal-colored LED for Sequence A (pre-configured for teal color)
class TealJewelLEDMedium : public MediumJewelLED {
public:
    TealJewelLEDMedium() {
        // Override with teal color only
        baseColors.clear();
        addBaseColor(nvgRGB(0, 154, 122));   // Teal (#009A7A)
    }
};

// Purple-colored LED for Sequence B (pre-configured for purple color)
class PurpleJewelLEDMedium : public MediumJewelLED {
public:
    PurpleJewelLEDMedium() {
        // Override with purple color only
        baseColors.clear();
        addBaseColor(nvgRGB(111, 31, 183));  // Purple (#6F1FB7)
    }
};

// ============================================================================
// MEASUREMENT/DISPLAY WIDGETS
// ============================================================================

// VU meter with configurable face and needle graphics
class VUMeterWidget : public widget::Widget {
private:
    Module* module = nullptr;
    int paramId = -1;
    int lightId = -1;
    std::string faceSvgPath;
    std::string needleSvgPath;
    
public:
    VUMeterWidget(Module* m, int pId, int lId, const std::string& faceSvg, const std::string& needleSvg)
        : module(m), paramId(pId), lightId(lId), faceSvgPath(faceSvg), needleSvgPath(needleSvg) {
        box.size = Vec(60, 60); // Default size
    }
    
    void draw(const DrawArgs& args) override {
        // Draw VU meter face
        std::shared_ptr<window::Svg> faceSvg = APP->window->loadSvg(faceSvgPath);
        if (faceSvg && faceSvg->handle) {
            nvgSave(args.vg);
            nvgScale(args.vg, box.size.x / faceSvg->handle->width, box.size.y / faceSvg->handle->height);
            svgDraw(args.vg, faceSvg->handle);
            nvgRestore(args.vg);
        }
        
        // Draw needle based on parameter value
        if (module && paramId >= 0) {
            float value = module->params[paramId].getValue();
            drawNeedle(args, value);
        }
        
        // Update lighting if applicable
        if (module && lightId >= 0) {
            float level = module->params[paramId].getValue();
            auto color = graphics::LightingHelper::getVUColor(level);
            graphics::LightingHelper::setRGBLight(module, lightId, color);
        }
    }
    
private:
    void drawNeedle(const DrawArgs& args, float value) {
        float angle = rescale(value, 0.f, 1.f, -45.f, 45.f); // -45° to +45°
        Vec center = box.size.mult(0.5f);
        
        nvgSave(args.vg);
        nvgTranslate(args.vg, center.x, center.y);
        nvgRotate(args.vg, angle * M_PI / 180.f);
        
        // Draw needle as a line
        nvgBeginPath(args.vg);
        nvgMoveTo(args.vg, 0, 0);
        nvgLineTo(args.vg, 0, -box.size.y * 0.35f);
        nvgStrokeWidth(args.vg, 2.0f);
        nvgStrokeColor(args.vg, nvgRGB(220, 220, 220));
        nvgStroke(args.vg);
        
        nvgRestore(args.vg);
    }
};

// Vintage VU meter using a single SVG file with integrated meter and needle.
//
// The SVG is the *artwork* — housing, dial card, printed scale. Everything that
// makes it read as a used piece of hardware rather than a clean vector drawing
// is layered over it here in nanovg, following the same recipe as the Campanile
// screen: a lamp lighting the face from one side, a dirty vignette, dust on the
// glass, a specular sweep, and a brass bezel (that last one lives with the host
// module, since it frames the meter rather than being part of it).
//
// Doing it in code rather than in the SVG is deliberate. The dial card has to
// stay editable in Inkscape, and the aging has to respond to the screen
// brightness control — neither survives being baked into the artwork.
class VintageVUMeterWidget : public widget::Widget {
private:
    Module* module = nullptr;
    int lightId = -1;
    std::string svgPath;
    float* screenBrightness = nullptr;

    // What the meter shows with no module behind it — the module browser and
    // the library thumbnail. Both used to fall back to "no pointer, no light":
    // screen brightness defaulted to 1.0, which is the fully lit cream card,
    // and the needle was skipped entirely. The result was a pale blank dial
    // that looks nothing like the module you get when you drag it out.
    //
    // Brightness defaults to 0 to match a freshly added Specula, whose own
    // meterScreenBrightness starts at 0 (dark card). A host that wants
    // something else sets it.
    float previewScreenBrightness = 0.f;
    float previewLevel = 0.f;

    // Where the lamp is. Everything directional agrees with this: the vignette
    // opposite it, the needle's shadow away from it, the sheen on the glass
    // toward it. One constant so they cannot drift apart and start reading as
    // three separate light sources, which is the tell that kills the illusion.
    static constexpr float LAMP_X = 0.34f;   // fraction of width
    static constexpr float LAMP_Y = 0.60f;   // fraction of height, low: real
                                             // VU lamps sit under the dial card

    // The moulded front, from `housing main` in vintage_vu.svg. Reflections and
    // dust are confined to this and NOT to the arched dial window, even though
    // the window is the part you read: the pane is one piece covering the whole
    // face, and clipping the sheen to the arch drew a hard bright outline
    // around it that read as a graphic border rather than as glass.
    static constexpr float FRONT_INSET = 0.013f;
    static constexpr float FRONT_CR    = 0.099f;

    // Enough to say "nobody has cleaned this", not enough to fight the dial.
    // The dial is the thing you are trying to read; every speck and every bit
    // of sheen is bought with legibility, so both stay near the threshold of
    // being noticed at all.
    static constexpr int DUST_SPECKS = 34;

public:
    VintageVUMeterWidget(Module* m, int lId, const std::string& svg)
        : module(m), lightId(lId), svgPath(svg) {
        box.size = Vec(50, 50); // Default size
    }

    void setScreenBrightnessPointer(float* brightness) {
        screenBrightness = brightness;
    }

    // Only consulted when there is no module: see previewScreenBrightness.
    void setPreview(float level, float brightness) {
        previewLevel = level;
        previewScreenBrightness = brightness;
    }

    void draw(const DrawArgs& args) override {
        // Draw the vintage VU meter SVG face (always, including module browser).
        std::shared_ptr<window::Svg> svg = APP->window->loadSvg(svgPath);
        if (svg && svg->handle) {
            nvgSave(args.vg);
            float sx = box.size.x / svg->handle->width;
            float sy = box.size.y / svg->handle->height;
            nvgScale(args.vg, sx, sy);
            svgDraw(args.vg, svg->handle);
            nvgRestore(args.vg);
        }

        // Age the card, then light it. Both sit below the inverse-brightened
        // marks so mid brightness does not wash out the dial text — that
        // ordering is why the patina can be as strong as it is without the
        // scale numbers going muddy.
        drawFacePatina(args);
        drawBacklightGlow(args);

        drawScreenBrightnessOverlay(args);

        // Needle before the glass: it is behind it.
        if (module && lightId >= 0 && lightId < (int)module->lights.size()) {
            float value = clamp(module->lights[lightId].getBrightness(), 0.f, 1.f);
            drawVUNeedle(args, value);
        } else if (!module) {
            drawVUNeedle(args, clamp(previewLevel, 0.f, 1.f));
        }

        drawGlass(args);
    }
private:

    float getScreenBrightness() const {
        return screenBrightness ? clamp(*screenBrightness, 0.f, 1.f)
                                : clamp(previewScreenBrightness, 0.f, 1.f);
    }

    // ---- geometry ---------------------------------------------------------

    // Trace the dial card's outline into the current path, so any paint can be
    // filled exactly card-shaped. The outline comes from the dim-face overlay,
    // which is the same path as the card in vintage_vu.svg with a flat fill —
    // reading it back means the aging follows the artwork if the card is ever
    // reshaped, instead of silently spilling onto the housing.
    //
    // Returns false when the asset is missing, in which case callers skip
    // rather than fall back to a rectangle that would paint over the mask.
    bool buildFacePath(NVGcontext* vg) {
        std::shared_ptr<window::Svg> svg =
            APP->window->loadSvg(asset::plugin(pluginInstance, "res/meters/vintage_vu_face_dim.svg"));
        if (!svg || !svg->handle || svg->handle->width <= 0.f || svg->handle->height <= 0.f) {
            return false;
        }
        const float sx = box.size.x / svg->handle->width;
        const float sy = box.size.y / svg->handle->height;

        nvgBeginPath(vg);
        bool any = false;
        for (NSVGshape* shape = svg->handle->shapes; shape; shape = shape->next) {
            for (NSVGpath* path = shape->paths; path; path = path->next) {
                if (path->npts < 4) continue;
                const float* p = path->pts;
                nvgMoveTo(vg, p[0] * sx, p[1] * sy);
                for (int i = 0; i + 3 < path->npts; i += 3) {
                    const float* q = &p[i * 2];
                    nvgBezierTo(vg, q[2] * sx, q[3] * sy,
                                    q[4] * sx, q[5] * sy,
                                    q[6] * sx, q[7] * sy);
                }
                if (path->closed) nvgClosePath(vg);
                any = true;
            }
        }
        return any;
    }

    // The pane over the whole front.
    void buildFrontPath(NVGcontext* vg) const {
        const float w = box.size.x, h = box.size.y;
        const float i = std::min(w, h) * FRONT_INSET;
        nvgBeginPath(vg);
        nvgRoundedRect(vg, i, i, w - 2.f * i, h - 2.f * i,
                       std::min(w, h) * FRONT_CR - i);
    }

    // Same region as a predicate. Dust is scattered by rejection rather than
    // clipped, because nanovg's scissor cannot round off the corners.
    bool insideFront(float x, float y) const {
        const float w = box.size.x, h = box.size.y;
        const float i = std::min(w, h) * FRONT_INSET;
        const float l = i, r = w - i, t = i, b = h - i;
        if (x < l || x > r || y < t || y > b) return false;
        const float cr = std::min(w, h) * FRONT_CR - i;
        const float dx = (x < l + cr) ? (l + cr) - x : ((x > r - cr) ? x - (r - cr) : 0.f);
        const float dy = (y < t + cr) ? (t + cr) - y : ((y > b - cr) ? y - (b - cr) : 0.f);
        return dx * dx + dy * dy <= cr * cr;
    }

    // ---- aging ------------------------------------------------------------

    // Fifty years of lamp heat and cigarette smoke on a paper dial card: uneven
    // browning, dark at the edges and heaviest away from the lamp, with a few
    // foxing blotches. Every layer is a fill of the card outline, so none of it
    // touches the black mask around it.
    void drawFacePatina(const DrawArgs& args) {
        NVGcontext* vg = args.vg;
        const float w = box.size.x, h = box.size.y;

        if (!buildFacePath(vg)) return;

        // Overall warm cast, deepest in the corner furthest from the lamp.
        nvgFillPaint(vg, nvgLinearGradient(vg,
            w * LAMP_X, h * LAMP_Y, w * (1.f - LAMP_X) + w * 0.35f, h * 0.12f,
            nvgRGBA(150, 104, 46, 0),
            nvgRGBA(122, 80, 32, 74)));
        nvgFill(vg);

        // Vignette: the card is dirtiest where the bezel has shaded it. Centred
        // on the lamp rather than on the card, so the gradient and the light
        // agree instead of fighting.
        buildFacePath(vg);
        nvgFillPaint(vg, nvgRadialGradient(vg,
            w * LAMP_X, h * LAMP_Y, std::min(w, h) * 0.20f, std::max(w, h) * 0.62f,
            nvgRGBA(60, 36, 12, 0),
            nvgRGBA(46, 27, 9, 132)));
        nvgFill(vg);

        // Foxing. Fixed positions from a constant seed — the same blotches
        // every frame, for the same reason Campanile's dust is fixed: moving
        // grain reads as video noise, not as a stained card.
        unsigned int rng = 0x6D2B79F5u;
        auto next = [&rng]() {
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            return (float)(rng & 0xFFFFu) / 65535.f;
        };
        for (int i = 0; i < 7; ++i) {
            const float bx = w * (0.16f + next() * 0.68f);
            const float by = h * (0.20f + next() * 0.36f);
            const float br = std::min(w, h) * (0.07f + next() * 0.11f);
            const int   a  = 12 + (int)(next() * 14.f);
            buildFacePath(vg);
            nvgFillPaint(vg, nvgRadialGradient(vg, bx, by, br * 0.15f, br,
                nvgRGBA(118, 78, 34, a),
                nvgRGBA(118, 78, 34, 0)));
            nvgFill(vg);
        }

        // The card's own edge, shaded where it drops behind the mask.
        buildFacePath(vg);
        nvgStrokeWidth(vg, std::max(std::min(w, h) * 0.012f, 0.6f));
        nvgStrokeColor(vg, nvgRGBA(24, 14, 6, 120));
        nvgStroke(vg);
    }

    // Turning the lamp down does two things: the card goes dark, and the
    // printed scale has to switch from dark ink (readable on cream) to pale ink
    // (readable on a dark card). The two mark assets are the same geometry in
    // the two inks, so this is a crossfade between them.
    void drawScreenBrightnessOverlay(const DrawArgs& args) {
        const float brightness = getScreenBrightness();
        const float dim = 1.f - brightness;

        auto smoothstep = [](float edge0, float edge1, float x) {
            float t = clamp((x - edge0) / (edge1 - edge0), 0.f, 1.f);
            return t * t * (3.f - 2.f * t);
        };

        // How far the card itself has gone dark. This was ^3.80, which is so
        // steep the card is only 2% darkened at the default setting and barely
        // moves until the last fifth of the slider — the travel felt dead and
        // then fell off a cliff. ^2.60 spreads the same range over the whole
        // control.
        const float faceDark = clamp(std::pow(dim, 2.60f), 0.f, 1.f);
        drawMeterSvgOverlay(args, "res/meters/vintage_vu_face_dim.svg", faceDark);

        // Which ink the scale is printed in, driven by how dark the CARD is
        // rather than by the brightness value directly. That coupling is half
        // the fix: the ink used to cross over between brightness 0.22 and 0.38,
        // where the card is still nearly cream, so the scale went pale on a
        // pale card and vanished.
        //
        // The edges are where they are for a measured reason. Dark ink and pale
        // ink are equally legible when the card's luminance is 0.207, which is
        // faceDark = 0.906; either side of that, one ink clearly wins. Crossing
        // over anywhere else spends slider travel with the WRONG ink on the
        // card. The window is kept tight around that point because a crossfade
        // between two inks must pass through the card's own luminance at some
        // instant — that moment is unavoidable, so the only thing to do is make
        // it brief. Tuned this way it costs 0.4% of the travel, at the bottom
        // stop where the lamp is out anyway; the old numbers washed out 19% of
        // it in the middle, which is the band that looked broken.
        const float paleInk = smoothstep(0.90f, 0.93f, faceDark);

        // Ordered, not cross-dissolved. Two half-alpha layers of the same shape
        // do NOT sum to one opaque shape — compositing leaves the card showing
        // through the ink at the midpoint, which greys the text out no matter
        // how the weights are tuned. Laying the pale ink down solid and fading
        // the dark ink over it keeps every mark pixel fully covered, so the
        // scale only ever changes colour, never opacity.
        if (paleInk > 0.002f) {
            drawMeterSvgOverlay(args, "res/meters/vintage_vu_marks_glow.svg", 1.f);
        }
        drawMeterSvgOverlay(args, "res/meters/vintage_vu_marks_dark.svg", 1.f - paleInk);
    }

    void drawMeterSvgOverlay(const DrawArgs& args, const char* svgAssetPath, float alpha) {
        if (alpha <= 0.002f) {
            return;
        }

        std::shared_ptr<window::Svg> svg = APP->window->loadSvg(asset::plugin(pluginInstance, svgAssetPath));
        if (!svg || !svg->handle) {
            return;
        }

        nvgSave(args.vg);
        nvgGlobalAlpha(args.vg, alpha);
        nvgScale(args.vg, box.size.x / svg->handle->width, box.size.y / svg->handle->height);
        svgDraw(args.vg, svg->handle);
        nvgRestore(args.vg);
    }



    // An incandescent grain-of-wheat lamp tucked under the dial card, not a
    // backlight panel: the hot spot is low and off to one side, and the falloff
    // is long and warm. A centred circular glow was the single thing making
    // this read as a modern LED-lit widget.
    void drawBacklightGlow(const DrawArgs& args) {
        NVGcontext* vg = args.vg;
        const float w = box.size.x, h = box.size.y;
        const float brightness = getScreenBrightness();
        const float lit = std::pow(brightness, 1.45f);

        if (!buildFacePath(vg)) return;
        nvgFillPaint(vg, nvgRadialGradient(vg,
            w * LAMP_X, h * LAMP_Y, std::min(w, h) * 0.05f, std::max(w, h) * 0.58f,
            nvgRGBA(255, 214, 132, (int)std::round(126.f * lit)),
            nvgRGBA(255, 196, 110, 0)));
        nvgFill(vg);

        // A tight core where the filament actually is. Small and bright rather
        // than large and dim: an even wash over the whole card is a light box,
        // and a light box is the look we are getting away from.
        buildFacePath(vg);
        nvgFillPaint(vg, nvgRadialGradient(vg,
            w * LAMP_X, h * (LAMP_Y + 0.04f), 0.f, std::min(w, h) * 0.26f,
            nvgRGBA(255, 236, 186, (int)std::round(74.f * lit)),
            nvgRGBA(255, 236, 186, 0)));
        nvgFill(vg);
    }

    // A moving-coil pointer: tapered, with a counterweight behind the pivot and
    // a shadow cast onto the card a couple of millimetres below it. The shadow
    // is what sells the gap between needle and card — without it the pointer
    // reads as printed on, which no real meter ever does.
    void drawVUNeedle(const DrawArgs& args, float normalized) {
        normalized = clamp(normalized, 0.f, 1.f);

        float angle;
        // Angles derived from SVG tick mark circumcenter at (130.85, 183.77) in viewBox coords.
        // Arc center → tick positions yield the exact CW-from-vertical angles for each dB mark.
        constexpr float kAngleMin = 139.3f;  // -20 dB
        constexpr float kAngleMid =  73.1f;  //   0 VU
        constexpr float kAngleMax =  39.1f;  //  +3 dB

        if (normalized <= 0.5f) {
            float t = rescale(normalized, 0.f, 0.5f, 0.f, 1.f);
            angle = kAngleMin - t * (kAngleMin - kAngleMid);
        } else {
            float t = rescale(normalized, 0.5f, 1.f, 0.f, 1.f);
            angle = kAngleMid - t * (kAngleMid - kAngleMax);
        }

        NVGcontext* vg = args.vg;
        Vec center = box.size.mult(0.5f);
        // Pivot matches SVG arc center: x≈0.505×w (≈centre), y=183.77/271.04×h≈0.678×h.
        const Vec pivot = Vec(center.x, box.size.y * 0.678f);
        const float len = box.size.y * 0.35f;
        const float rot = (90.f - angle) * M_PI / 180.0f;

        // Away from the lamp, so the shadow, the vignette and the sheen all
        // agree about where the light is. Deliberately small: a needle floats
        // about two millimetres off the card, and a longer throw stops reading
        // as a shadow and starts reading as a second needle.
        const float offX = len * 0.028f;
        const float offY = len * 0.026f;

        // Two shadow passes: a wide soft one for the penumbra, a tighter darker
        // one for the core. nanovg has no blur, so overlapping alphas stand in.
        nvgSave(vg);
        nvgTranslate(vg, pivot.x + offX, pivot.y + offY);
        nvgRotate(vg, rot);
        fillNeedleBlade(vg, len, len * 0.075f, len * 0.034f, nvgRGBA(28, 16, 6, 22));
        fillNeedleBlade(vg, len, len * 0.044f, len * 0.018f, nvgRGBA(24, 13, 5, 42));
        nvgRestore(vg);

        nvgSave(vg);
        nvgTranslate(vg, pivot.x, pivot.y);
        nvgRotate(vg, rot);

        // Counterweight: the stub of arm on the far side of the pivot that
        // balances the coil. Two millimetres of it is the whole difference
        // between a pointer and a line drawn from a centre point.
        nvgBeginPath(vg);
        nvgMoveTo(vg, -len * 0.030f, 0.f);
        nvgLineTo(vg, -len * 0.042f, len * 0.150f);
        nvgLineTo(vg,  len * 0.042f, len * 0.150f);
        nvgLineTo(vg,  len * 0.030f, 0.f);
        nvgClosePath(vg);
        nvgFillColor(vg, nvgRGBA(16, 13, 11, 250));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgCircle(vg, 0.f, len * 0.160f, len * 0.052f);
        nvgFillColor(vg, nvgRGBA(20, 17, 14, 250));
        nvgFill(vg);

        // The pointer itself, warm black rather than neutral: it is lacquered
        // steel under a tungsten lamp, and a pure grey needle is the same
        // mistake as a neutral vignette on a leather panel.
        fillNeedleBlade(vg, len, len * 0.034f, len * 0.011f, nvgRGBA(17, 13, 10, 252));

        // Catch light down the lamp-facing flank.
        nvgBeginPath(vg);
        nvgMoveTo(vg, -len * 0.014f, -len * 0.18f);
        nvgLineTo(vg, -len * 0.006f, -len * 0.96f);
        nvgStrokeWidth(vg, std::max(len * 0.010f, 0.35f));
        nvgStrokeColor(vg, nvgRGBA(196, 172, 132, 90));
        nvgStroke(vg);

        // Turned brass pivot boss with its retaining screw.
        nvgBeginPath(vg);
        nvgCircle(vg, 0.f, 0.f, len * 0.115f);
        nvgFillColor(vg, nvgRGBA(18, 14, 10, 255));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgCircle(vg, 0.f, 0.f, len * 0.086f);
        nvgFillPaint(vg, nvgLinearGradient(vg,
            -len * 0.086f, -len * 0.086f, len * 0.086f, len * 0.086f,
            nvgRGBA(196, 162, 104, 255),
            nvgRGBA(72, 52, 28, 255)));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgCircle(vg, 0.f, 0.f, len * 0.034f);
        nvgFillColor(vg, nvgRGBA(26, 20, 14, 255));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgCircle(vg, -len * 0.030f, -len * 0.030f, len * 0.018f);
        nvgFillColor(vg, nvgRGBA(255, 240, 208, 150));
        nvgFill(vg);

        nvgRestore(vg);
    }

    // The tapered blade, in the caller's rotated frame: wide at the hub, thin
    // at the tip, pointing up the -y axis.
    static void fillNeedleBlade(NVGcontext* vg, float len, float hubHalf,
                                  float tipHalf, NVGcolor color) {
        nvgBeginPath(vg);
        nvgMoveTo(vg, -hubHalf, 0.f);
        nvgLineTo(vg, -tipHalf, -len);
        nvgLineTo(vg,  tipHalf, -len);
        nvgLineTo(vg,  hubHalf, 0.f);
        nvgClosePath(vg);
        nvgFillColor(vg, color);
        nvgFill(vg);
    }

    // ---- glass ------------------------------------------------------------

    // What sits between you and the dial: a diagonal sheen, a bright spot where
    // the room light lands, dust that never gets cleaned off, and a shadow
    // where the pane drops into the mask.
    void drawGlass(const DrawArgs& args) {
        NVGcontext* vg = args.vg;
        const float w = box.size.x, h = box.size.y;

        // The sheen is a band, not a wash — two fills with complementary
        // gradients, meeting at the band's centre line. A single gradient
        // across the whole pane just lightens one side and reads as fog.
        const float ax = w * 0.02f,  ay = h * 0.02f;   // leading edge
        const float bx = w * 0.44f,  by = h * 0.40f;   // band centre
        const float cx = w * 0.78f,  cy = h * 0.74f;   // trailing edge

        buildFrontPath(vg);
        nvgFillPaint(vg, nvgLinearGradient(vg, ax, ay, bx, by,
            nvgRGBA(255, 250, 236, 0), nvgRGBA(255, 250, 236, 13)));
        nvgFill(vg);

        buildFrontPath(vg);
        nvgFillPaint(vg, nvgLinearGradient(vg, bx, by, cx, cy,
            nvgRGBA(255, 250, 236, 13), nvgRGBA(255, 250, 236, 0)));
        nvgFill(vg);

        // Where the room light actually lands on the curved pane. Kept over the
        // top-left corner and off the arc of the scale: a highlight sitting on
        // the numbers costs you the reading, which is the only job the meter has.
        buildFrontPath(vg);
        nvgFillPaint(vg, nvgRadialGradient(vg,
            w * 0.20f, h * 0.13f, 0.f, std::min(w, h) * 0.26f,
            nvgRGBA(255, 252, 244, 20), nvgRGBA(255, 252, 244, 0)));
        nvgFill(vg);

        // Dust, from a constant seed. Fixed specks, for the same reason as
        // Campanile's: animated grain reads as TV static on a still object.
        unsigned int rng = 0x9E3779B9u;
        auto next = [&rng]() {
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            return (float)(rng & 0xFFFFu) / 65535.f;
        };
        for (int i = 0; i < DUST_SPECKS; ++i) {
            const float x = next() * w;
            const float y = next() * h;
            const float r = std::min(w, h) * (0.002f + next() * 0.004f);
            const int   a = 7 + (int)(next() * 11.f);
            if (!insideFront(x, y)) continue;
            nvgBeginPath(vg);
            nvgCircle(vg, x, y, r);
            nvgFillColor(vg, nvgRGBA(238, 228, 204, a));
            nvgFill(vg);
        }

        // The edge of the pane itself, catching along the top.
        buildFrontPath(vg);
        nvgStrokeWidth(vg, std::max(std::min(w, h) * 0.005f, 0.35f));
        nvgStrokePaint(vg, nvgLinearGradient(vg, 0.f, 0.f, 0.f, h * 0.22f,
            nvgRGBA(255, 246, 224, 46), nvgRGBA(255, 246, 224, 0)));
        nvgStroke(vg);
    }
};

// Base class for oscilloscope-style visualizers with CRT effects
class VisualizerWidget : public Widget {
protected:
    Module* module = nullptr;
    std::vector<float> waveform;
    int maxSamples = 512;
    float timeScale = 1.0f;
    graphics::RGBColor traceColor = graphics::RGBColor(0, 1, 0.5f); // Default green
    
public:
    VisualizerWidget(Module* m) : module(m) {
        box.size = Vec(200, 100);
        waveform.resize(maxSamples, 0.f);
    }
    
    void setTraceColor(const graphics::RGBColor& color) { traceColor = color; }
    void setTimeScale(float scale) { timeScale = scale; }
    
    virtual void updateWaveform() = 0; // Implement in derived classes
    
    void draw(const DrawArgs& args) override {
        if (!module) return;
        
        updateWaveform();
        
        // Draw CRT background
        drawCRTBackground(args);
        
        // Draw waveform trace
        drawWaveform(args);
        
        // Add phosphor glow effect
        drawPhosphorEffect(args);
    }
    
private:
    void drawCRTBackground(const DrawArgs& args) {
        // Dark CRT background
        nvgBeginPath(args.vg);
        nvgRect(args.vg, 0, 0, box.size.x, box.size.y);
        nvgFillColor(args.vg, nvgRGB(5, 10, 5));
        nvgFill(args.vg);
        
        // Grid lines
        nvgStrokeColor(args.vg, nvgRGBA(0, 80, 0, 40));
        nvgStrokeWidth(args.vg, 0.5f);
        
        // Vertical grid
        for (float x = 0; x < box.size.x; x += box.size.x / 8) {
            nvgBeginPath(args.vg);
            nvgMoveTo(args.vg, x, 0);
            nvgLineTo(args.vg, x, box.size.y);
            nvgStroke(args.vg);
        }
        
        // Horizontal grid
        for (float y = 0; y < box.size.y; y += box.size.y / 6) {
            nvgBeginPath(args.vg);
            nvgMoveTo(args.vg, 0, y);
            nvgLineTo(args.vg, box.size.x, y);
            nvgStroke(args.vg);
        }
    }
    
    void drawWaveform(const DrawArgs& args) {
        if (waveform.empty()) return;
        
        nvgBeginPath(args.vg);
        for (size_t i = 0; i < waveform.size(); i++) {
            float x = rescale(i, 0, waveform.size() - 1, 0, box.size.x);
            float y = rescale(waveform[i], -1.f, 1.f, box.size.y, 0);
            
            if (i == 0) {
                nvgMoveTo(args.vg, x, y);
            } else {
                nvgLineTo(args.vg, x, y);
            }
        }
        
        nvgStrokeColor(args.vg, traceColor.toNVG());
        nvgStrokeWidth(args.vg, 1.5f);
        nvgStroke(args.vg);
    }
    
    void drawPhosphorEffect(const DrawArgs& args) {
        // Add subtle phosphor glow along the trace
        nvgGlobalCompositeOperation(args.vg, NVG_LIGHTER);
        
        nvgBeginPath(args.vg);
        for (size_t i = 0; i < waveform.size(); i++) {
            float x = rescale(i, 0, waveform.size() - 1, 0, box.size.x);
            float y = rescale(waveform[i], -1.f, 1.f, box.size.y, 0);
            
            if (i == 0) {
                nvgMoveTo(args.vg, x, y);
            } else {
                nvgLineTo(args.vg, x, y);
            }
        }
        
        nvgStrokeColor(args.vg, nvgRGBAf(traceColor.r, traceColor.g, traceColor.b, 0.3f));
        nvgStrokeWidth(args.vg, 3.0f);
        nvgStroke(args.vg);
        
        nvgGlobalCompositeOperation(args.vg, NVG_SOURCE_OVER);
    }
};

struct Trimpot : app::SvgKnob {
    Trimpot() {
        minAngle = -0.5 * M_PI;
        maxAngle = 0.5 * M_PI;
        setSvg(APP->window->loadSvg(asset::system("res/ComponentLibrary/Trimpot.svg")));
        box.size = mm2px(Vec(6, 6));
    }
};

struct VUCalibrationKnob : app::SvgKnob {
    VUCalibrationKnob() {
        minAngle = -0.5f * M_PI;
        maxAngle = 0.5f * M_PI;
        setSvg(APP->window->loadSvg(asset::plugin(pluginInstance, "res/knobs/vintage_vu_calibration.svg")));
        // Match the inner circle's proportional size in the meter
        // Inner circle diameter: 23.57 SVG units out of 259.09 meter width = 4.0mm
        float sizeMm = 23.57f / 259.0896f * (46.0f * 259.0896f / 271.0356f);
        box.size = mm2px(Vec(sizeMm, sizeMm));
    }
};

}} // namespace shapetaker::ui
