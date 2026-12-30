#include "views.hpp"

#include "fsutil.hpp"
#include "paths.hpp"

#include <aurore/cadran/ui/effects.hpp>
#include <aurore/core/assets.hpp>

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace alkuone::vk {

// Theme palettes. The globals hold the active theme and are switched by
// setLightTheme() before the views are built. The extra colours below are
// only used by the custom painters in this file.
NVGcolor kBase = nvgRGB(0x0A, 0x0E, 0x14);
NVGcolor kRail = nvgRGB(0x0C, 0x11, 0x18);
NVGcolor kPanel = nvgRGB(0x13, 0x1B, 0x26);
NVGcolor kPanelHi = nvgRGB(0x1A, 0x24, 0x33);
NVGcolor kLine = nvgRGB(0x2A, 0x3A, 0x50);
NVGcolor kLineSoft = nvgRGB(0x1E, 0x2B, 0x3C);
NVGcolor kInk = nvgRGB(0xF2, 0xF6, 0xFB);
NVGcolor kInkSoft = nvgRGB(0xC3, 0xCD, 0xDB);
NVGcolor kInkMuted = nvgRGB(0x8E, 0x9D, 0xB2);
NVGcolor kAccent = nvgRGB(0x3E, 0x8E, 0xFF);
NVGcolor kIce = nvgRGB(0x4C, 0x9A, 0xFF);
NVGcolor kTeal = nvgRGB(0x3D, 0xD6, 0x8C);
NVGcolor kIris = nvgRGB(0x6E, 0x8B, 0xD6);
NVGcolor kViolet = nvgRGB(0x9B, 0x8C, 0xFF);
NVGcolor kShop = nvgRGB(0xFF, 0x9A, 0x5C);
NVGcolor kGold = nvgRGB(0xFF, 0xD4, 0x3B);
NVGcolor kGoldHi = nvgRGB(0xFF, 0xE2, 0x7A);
NVGcolor kAmber = nvgRGB(0xF0, 0xB0, 0x3C);
NVGcolor kCoral = nvgRGB(0xF0, 0x6A, 0x6A);
NVGcolor kNight = nvgRGB(0x07, 0x0A, 0x10);
NVGcolor kOnAccent = nvgRGB(0x0B, 0x0F, 0x14);

namespace {

int gDisplayFont = -1;
bool gDisplayTried = false;

// One animation clock for the whole app (filled once per run loop iteration).
uint64_t gClockLast = 0;
float gClockTime = 0.0f;
float gClockDelta = 0.0f;
bool gBusy = false;

bool gLight = false;

// Surface colours used only by the painters below (same role in both themes).
struct PaintColors {
    NVGcolor backdropTop, backdropBottom;
    NVGcolor backdropScrimL, backdropScrimR;
    NVGcolor backdropShadeTop, backdropShadeBottom;
    NVGcolor rimLight;
    NVGcolor panelTop, panelBottom, panelTopFocus, panelBottomFocus;
    NVGcolor panelBorder;
    NVGcolor sidebarTop, sidebarBottom, sidebarLine;
    NVGcolor cardTop, cardBottom;
    NVGcolor scrimOverall, scrimLeft, scrimRight, scrimBottom, scrimTop;
    NVGcolor scrimLeftEnd, scrimRightEnd, scrimBottomEnd, scrimTopEnd;
    NVGcolor focusCore;
    NVGcolor ghostHover;
    NVGcolor pillBg, pillBorder;
    NVGcolor spinnerTrack;
    NVGcolor imageEdge;
    unsigned char panelShadow;
    unsigned char cardShadow;
    unsigned char buttonShadow;
    float backdropKeyartAlpha;
};

const PaintColors kDarkPaint = {
    /*backdrop*/ nvgRGB(0x0B, 0x11, 0x1A), nvgRGB(0x07, 0x0A, 0x10),
    /*scrim*/ nvgRGBA(7, 11, 17, 236), nvgRGBA(7, 11, 17, 132),
    /*shade*/ nvgRGBA(4, 6, 10, 150), nvgRGBA(4, 6, 10, 186),
    /*rim*/ nvgRGBA(62, 142, 255, 34),
    /*panel*/ nvgRGB(0x16, 0x20, 0x2D), nvgRGB(0x11, 0x18, 0x23), nvgRGB(0x1B, 0x27, 0x37),
    nvgRGB(0x15, 0x1E, 0x2B), nvgRGB(0x2B, 0x3B, 0x51),
    /*sidebar*/ nvgRGB(0x0E, 0x14, 0x1D), nvgRGB(0x09, 0x0D, 0x14), nvgRGBA(0x2A, 0x3A, 0x50, 210),
    /*card*/ nvgRGB(0x13, 0x1B, 0x26), nvgRGB(0x0B, 0x10, 0x18),
    /*scrims*/ nvgRGBA(6, 9, 14, 116), nvgRGBA(5, 8, 12, 224), nvgRGBA(5, 8, 12, 190),
    nvgRGBA(4, 7, 10, 186), nvgRGBA(4, 6, 10, 92),
    nvgRGBA(5, 8, 12, 0), nvgRGBA(5, 8, 12, 0), nvgRGBA(4, 7, 10, 0), nvgRGBA(4, 6, 10, 0),
    /*focus*/ nvgRGBA(0xF5, 0xF8, 0xFF, 255),
    /*ghost*/ nvgRGB(0x24, 0x34, 0x4B),
    /*pill*/ nvgRGB(0x18, 0x22, 0x30), nvgRGB(0x2B, 0x3B, 0x51),
    /*spinner*/ nvgRGBA(0x2A, 0x3A, 0x50, 230),
    /*image edge*/ nvgRGBA(255, 255, 255, 26),
    /*shadows*/ 112, 116, 80,
    /*keyart alpha*/ 0.62f,
};

const PaintColors kLightPaint = {
    /*backdrop*/ nvgRGB(0xF7, 0xFA, 0xFD), nvgRGB(0xE6, 0xED, 0xF6),
    /*scrim*/ nvgRGBA(246, 249, 253, 235), nvgRGBA(246, 249, 253, 165),
    /*shade*/ nvgRGBA(214, 224, 236, 60), nvgRGBA(206, 218, 232, 110),
    /*rim*/ nvgRGBA(37, 99, 235, 24),
    /*panel*/ nvgRGB(0xFF, 0xFF, 0xFF), nvgRGB(0xF2, 0xF6, 0xFB), nvgRGB(0xFF, 0xFF, 0xFF),
    nvgRGB(0xEC, 0xF2, 0xFA), nvgRGB(0xC9, 0xD5, 0xE4),
    /*sidebar*/ nvgRGB(0xF1, 0xF5, 0xFA), nvgRGB(0xE7, 0xEE, 0xF7), nvgRGBA(0xC9, 0xD5, 0xE4, 255),
    /*card*/ nvgRGB(0xF8, 0xFB, 0xFE), nvgRGB(0xEC, 0xF2, 0xF9),
    /*scrims*/ nvgRGBA(248, 251, 255, 205), nvgRGBA(250, 252, 255, 240), nvgRGBA(250, 252, 255, 210),
    nvgRGBA(244, 248, 253, 225), nvgRGBA(250, 252, 255, 140),
    nvgRGBA(250, 252, 255, 0), nvgRGBA(250, 252, 255, 0), nvgRGBA(244, 248, 253, 0), nvgRGBA(250, 252, 255, 0),
    /*focus*/ nvgRGBA(14, 23, 38, 235),
    /*ghost*/ nvgRGB(0xDF, 0xE8, 0xF4),
    /*pill*/ nvgRGB(0xED, 0xF2, 0xF9), nvgRGB(0xC9, 0xD5, 0xE4),
    /*spinner*/ nvgRGBA(0xC9, 0xD5, 0xE4, 255),
    /*image edge*/ nvgRGBA(14, 23, 38, 24),
    /*shadows*/ 34, 36, 26,
    /*keyart alpha*/ 0.16f,
};

const PaintColors& paintColors() {
    return gLight ? kLightPaint : kDarkPaint;
}

// SD-card key art textures: small 320x180 images stay cached for the app
// lifetime (lists and backgrounds). One large 1600x900 texture at a time is
// kept for the Play hero and freed when another page opens.
constexpr long long kSmallTexBytes = 320LL * 180LL * 4LL;
constexpr long long kLargeTexBytes = 1600LL * 900LL * 4LL;
std::unordered_map<std::string, int> gKeyartTex;
std::unordered_set<std::string> gKeyartMissing;
std::string gKeyartLargeKey;
int gKeyartLargeTex = 0;

NVGcolor mixColor(NVGcolor a, NVGcolor b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return nvgRGBAf(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t,
                    a.a + (b.a - a.a) * t);
}

// True when `v` is `ancestor` or one of its descendants (focus/hover lookup).
bool viewWithin(a::View* ancestor, a::View* v) {
    if (ancestor == nullptr) {
        return false;
    }
    while (v != nullptr) {
        if (v == ancestor) {
            return true;
        }
        v = v->getParent();
    }
    return false;
}

// Paints a 16:9 key art texture cover-fitted inside a rounded rectangle path:
// the picture is cropped, never stretched.
void paintCoverImage(NVGcontext* vg, float x, float y, float w, float h, float radius, int tex,
                     float alpha) {
    if (tex == 0 || alpha <= 0.001f || w <= 1.0f || h <= 1.0f) {
        return;
    }
    constexpr float iw = 320.0f;
    constexpr float ih = 180.0f;
    const float s  = std::max(w / iw, h / ih);
    const float dw = iw * s;
    const float dh = ih * s;
    const float dx = x + (w - dw) * 0.5f;
    const float dy = y + (h - dh) * 0.5f;
    nvgSave(vg);
    nvgGlobalAlpha(vg, std::clamp(alpha, 0.0f, 1.0f));
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, w, h, radius);
    nvgFillPaint(vg, nvgImagePattern(vg, dx, dy, dw, dh, 0.0f, tex, 1.0f));
    nvgFill(vg);
    nvgRestore(vg);
}

// Fallback when a season image is not cached yet: dark tinted gradient.
void paintTintFallback(NVGcontext* vg, float x, float y, float w, float h, float radius, NVGcolor tint) {
    if (w <= 1.0f || h <= 1.0f) {
        return;
    }
    const PaintColors& pc = paintColors();
    const NVGcolor from = gLight ? mixColor(tint, nvgRGB(0xF7, 0xFA, 0xFD), 0.62f)
                                 : nvgRGBAf(tint.r * 0.40f, tint.g * 0.40f, tint.b * 0.40f, 1.0f);
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, w, h, radius);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x + w, y + h, from, pc.backdropBottom));
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, w, h, radius);
    nvgFillPaint(vg, nvgRadialGradient(vg, x + w * 0.82f, y + h * 0.20f, 0.0f, std::max(w, h) * 0.58f,
                                       nvgRGBAf(tint.r, tint.g, tint.b, 0.34f),
                                       nvgRGBAf(tint.r, tint.g, tint.b, 0.0f)));
    nvgFill(vg);
}

// Dark scrims over key art: overall dim, left text column fade, bottom fade
// to black and a light top shade. Keeps text readable on every season.
void paintKeyartScrims(NVGcontext* vg, float x, float y, float w, float h, float radius) {
    if (w <= 1.0f || h <= 1.0f) {
        return;
    }
    const PaintColors& pc = paintColors();
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, w, h, radius);
    nvgFillColor(vg, pc.scrimOverall);
    nvgFill(vg);

    // Left text column fade
    const float split = x + w * 0.64f;
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, w, h, radius);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y, split, y, pc.scrimLeft, pc.scrimLeftEnd));
    nvgFill(vg);

    // Right edge fade (hero status column stays readable on bright art)
    const float rightSplit = x + w * 0.62f;
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, w, h, radius);
    nvgFillPaint(vg, nvgLinearGradient(vg, x + w, y, rightSplit, y, pc.scrimRight, pc.scrimRightEnd));
    nvgFill(vg);

    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, w, h, radius);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y + h * 0.35f, x, y + h, pc.scrimBottomEnd, pc.scrimBottom));
    nvgFill(vg);

    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, w, h, radius);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x, y + h * 0.30f, pc.scrimTop, pc.scrimTopEnd));
    nvgFill(vg);
}

// Soft shadow drawn with a box gradient: opaque near the panel edge, fading to
// nothing over `blur` pixels.
void paintBoxShadow(NVGcontext* vg, float x, float y, float w, float h, float radius, float blur, float dy,
                    unsigned char alpha) {
    if (alpha == 0 || w <= 1.0f || h <= 1.0f) {
        return;
    }
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x - blur, y + dy - blur, w + blur * 2.0f, h + blur * 2.0f, radius + blur);
    nvgFillPaint(vg, nvgBoxGradient(vg, x, y + dy, w, h, radius, blur, nvgRGBA(0, 0, 0, alpha),
                                     nvgRGBA(0, 0, 0, 0)));
    nvgFill(vg);
}

} // namespace

void initDisplayFont() {
    if (gDisplayTried) {
        return;
    }
    gDisplayTried = true;
    if (!aurore::Application::loadFontFromFile("alkuone/display",
                                                AURORE_ASSET("font/BurbankBigCondensedBold.otf"))) {
        gDisplayFont = aurore::FONT_INVALID;
        return;
    }
    const int id = aurore::Application::getFont("alkuone/display");
    if (id == aurore::FONT_INVALID) {
        gDisplayFont = aurore::FONT_INVALID;
        return;
    }
    NVGcontext* vg = aurore::Application::getNVGContext();
    if (vg != nullptr) {
        const std::vector<int> fallbacks = {
            aurore::Application::getDefaultFont(),
            aurore::Application::getFont(aurore::FONT_REGULAR),
            aurore::Application::getFont(aurore::FONT_CHINESE_SIMPLIFIED),
            aurore::Application::getFont("cadran/digits"),
        };
        for (int f : fallbacks) {
            if (f != aurore::FONT_INVALID && f != id) {
                nvgAddFallbackFontId(vg, id, f);
            }
        }
    }
    gDisplayFont = id;
}

void paintBackdrop(NVGcontext* vg, float x, float y, float w, float h, int backdropTex, int emblemTex) {
    const PaintColors& pc = paintColors();
    // Ground
    nvgBeginPath(vg);
    nvgRect(vg, x, y, w, h);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x, y + h, pc.backdropTop, pc.backdropBottom));
    nvgFill(vg);

    // Blurred key art of the selected lobby, cover-fitted
    if (backdropTex != 0) {
        constexpr float iw = 1024.0f;
        constexpr float ih = 576.0f;
        const float s  = std::max(w / iw, h / ih);
        const float dw = iw * s;
        const float dh = ih * s;
        const float dx = x + (w - dw) * 0.5f;
        const float dy = y + (h - dh) * 0.5f;
        nvgSave(vg);
        nvgGlobalAlpha(vg, pc.backdropKeyartAlpha);
        nvgBeginPath(vg);
        nvgRect(vg, x, y, w, h);
        nvgFillPaint(vg, nvgImagePattern(vg, dx, dy, dw, dh, 0.0f, backdropTex, 1.0f));
        nvgFill(vg);
        nvgRestore(vg);
    }

    // Directional scrim: dense on the rail side, lighter on the right
    nvgBeginPath(vg);
    nvgRect(vg, x, y, w, h);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x + w, y, pc.backdropScrimL, pc.backdropScrimR));
    nvgFill(vg);

    // Top and bottom vignette
    nvgBeginPath(vg);
    nvgRect(vg, x, y, w, h * 0.22f);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x, y + h * 0.22f, pc.backdropShadeTop, pc.scrimTopEnd));
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgRect(vg, x, y + h * 0.52f, w, h * 0.48f);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y + h * 0.52f, x, y + h, pc.scrimBottomEnd, pc.backdropShadeBottom));
    nvgFill(vg);

    // Restrained rim light, top right
    const NVGcolor rimEnd = nvgRGBAf(pc.rimLight.r, pc.rimLight.g, pc.rimLight.b, 0.0f);
    nvgBeginPath(vg);
    nvgCircle(vg, x + w * 0.86f, y + h * 0.06f, w * 0.40f);
    nvgFillPaint(vg, nvgRadialGradient(vg, x + w * 0.86f, y + h * 0.06f, 0.0f, w * 0.40f,
                                       pc.rimLight, rimEnd));
    nvgFill(vg);

    // Alkuone emblem watermark, bottom right
    if (emblemTex != 0) {
        const float es = h * 0.88f;
        const float ex = x + w - es - h * 0.02f;
        const float ey = y + h - es + h * 0.16f;
        nvgSave(vg);
        nvgGlobalAlpha(vg, 0.05f);
        nvgBeginPath(vg);
        nvgRect(vg, ex, ey, es, es);
        nvgFillPaint(vg, nvgImagePattern(vg, ex, ey, es, es, 0.0f, emblemTex, 1.0f));
        nvgFill(vg);
        nvgRestore(vg);
    }
}

void paintPanel(NVGcontext* vg, float x, float y, float w, float h, float radius, float focus) {
    if (w <= 1.0f || h <= 1.0f) {
        return;
    }
    const float r = std::min(radius, std::min(w, h) * 0.5f);
    const float f = std::clamp(focus, 0.0f, 1.0f);

    const PaintColors& pc = paintColors();
    // Drop shadow
    paintBoxShadow(vg, x, y, w, h, r, 18.0f, 6.0f + 2.0f * f,
                   static_cast<unsigned char>(pc.panelShadow + 36.0f * f));

    // Solid body, slightly lifted when focused
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, w, h, r);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x, y + h, mixColor(pc.panelTop, pc.panelTopFocus, f),
                                       mixColor(pc.panelBottom, pc.panelBottomFocus, f)));
    nvgFill(vg);

    // Crisp top highlight
    nvgSave(vg);
    nvgScissor(vg, x, y, w, h);
    nvgBeginPath(vg);
    nvgRect(vg, x + r * 1.5f, y + 0.8f, std::max(0.0f, w - r * 3.0f), 1.0f);
    nvgFillColor(vg, gLight ? nvgRGBA(255, 255, 255, 190) : nvgRGBA(255, 255, 255, static_cast<unsigned char>(18.0f + 24.0f * f)));
    nvgFill(vg);
    nvgRestore(vg);

    // Hairline border
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, r);
    nvgStrokeWidth(vg, 1.0f);
    nvgStrokeColor(vg, mixColor(pc.panelBorder, kAccent, f));
    nvgStroke(vg);
}

void paintFocusRing(NVGcontext* vg, float x, float y, float w, float h, float radius, float amount) {
    if (amount <= 0.01f || w <= 1.0f || h <= 1.0f) {
        return;
    }
    const float a = std::clamp(amount, 0.0f, 1.0f);
    // Soft blue halo
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x - 4.0f, y - 4.0f, w + 8.0f, h + 8.0f, radius + 4.0f);
    nvgStrokeWidth(vg, 5.0f);
    nvgStrokeColor(vg, nvgRGBAf(kAccent.r, kAccent.g, kAccent.b, 0.30f * a));
    nvgStroke(vg);
    // Crisp core: white on dark, dark ink on light
    const NVGcolor core = paintColors().focusCore;
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x - 1.2f, y - 1.2f, w + 2.4f, h + 2.4f, radius + 1.2f);
    nvgStrokeWidth(vg, 2.2f);
    nvgStrokeColor(vg, nvgRGBAf(core.r, core.g, core.b, core.a * a));
    nvgStroke(vg);
}

aurore::Label* makeLabel(const std::string& text, float size, NVGcolor color, bool singleLine) {
    auto* l = new aurore::Label();
    l->setText(text);
    // Readability floor for TV and handheld: no body text under 12 px.
    l->setFontSize(std::max(size, 12.0f));
    l->setTextColor(color);
    // Aurore's default 1.65 line box is too airy for this dense launcher;
    // paragraphs override it with their own 1.35-1.4.
    l->setLineHeight(1.3f);
    if (singleLine) {
        l->setSingleLine(true);
        // At a larger text size the line shrinks back to its normal size when
        // it no longer fits, instead of being ellipsized (no cut text).
        l->setShrinkToFit(true);
        l->setShrinkToFitMin(std::max(size, 12.0f));
    }
    return l;
}

aurore::Label* makeTitle(const std::string& text, float size, NVGcolor color) {
    auto* l = cadran::kit::display(text, size);
    l->setTextColor(color);
    l->setLineHeight(1.15f);
    l->setSingleLine(true);
    l->setShrinkToFit(true);
    l->setShrinkToFitMin(size);
    return l;
}

aurore::Label* makeDisplay(const std::string& text, float size, NVGcolor color) {
    aurore::Label* l = nullptr;
    if (gDisplayFont != aurore::FONT_INVALID) {
        l = new aurore::Label();
        l->setFont(gDisplayFont);
        l->setText(text);
    } else {
        l = cadran::kit::display(text, size);
    }
    l->setFontSize(size);
    l->setTextColor(color);
    l->setLineHeight(1.05f);
    l->setSingleLine(true);
    l->setShrinkToFit(true);
    l->setShrinkToFitMin(size);
    return l;
}

void setLightTheme(bool light) {
    gLight = light;
    if (light) {
        kBase = nvgRGB(0xF4, 0xF7, 0xFB);
        kRail = nvgRGB(0xEA, 0xF0, 0xF7);
        kPanel = nvgRGB(0xFF, 0xFF, 0xFF);
        kPanelHi = nvgRGB(0xF0, 0xF4, 0xFA);
        kLine = nvgRGB(0xC9, 0xD5, 0xE4);
        kLineSoft = nvgRGB(0xDF, 0xE6, 0xF0);
        kInk = nvgRGB(0x0E, 0x17, 0x26);
        kInkSoft = nvgRGB(0x3A, 0x48, 0x5C);
        kInkMuted = nvgRGB(0x5F, 0x6E, 0x84);
        kAccent = nvgRGB(0x25, 0x63, 0xEB);
        kIce = nvgRGB(0x1B, 0x6F, 0xD6);
        kTeal = nvgRGB(0x0B, 0x8A, 0x58);
        kIris = nvgRGB(0x40, 0x58, 0xA6);
        kViolet = nvgRGB(0x68, 0x46, 0xC8);
        kShop = nvgRGB(0xB8, 0x54, 0x1E);
        kGold = nvgRGB(0xA8, 0x67, 0x0E);
        kGoldHi = nvgRGB(0xC4, 0x83, 0x1A);
        kAmber = nvgRGB(0xA8, 0x5E, 0x07);
        kCoral = nvgRGB(0xC0, 0x36, 0x3A);
        kNight = nvgRGB(0xF0, 0xF4, 0xFA);
        kOnAccent = nvgRGB(0x0B, 0x0F, 0x14);
    } else {
        kBase = nvgRGB(0x0A, 0x0E, 0x14);
        kRail = nvgRGB(0x0C, 0x11, 0x18);
        kPanel = nvgRGB(0x13, 0x1B, 0x26);
        kPanelHi = nvgRGB(0x1A, 0x24, 0x33);
        kLine = nvgRGB(0x2A, 0x3A, 0x50);
        kLineSoft = nvgRGB(0x1E, 0x2B, 0x3C);
        kInk = nvgRGB(0xF2, 0xF6, 0xFB);
        kInkSoft = nvgRGB(0xC3, 0xCD, 0xDB);
        kInkMuted = nvgRGB(0x8E, 0x9D, 0xB2);
        kAccent = nvgRGB(0x3E, 0x8E, 0xFF);
        kIce = nvgRGB(0x4C, 0x9A, 0xFF);
        kTeal = nvgRGB(0x3D, 0xD6, 0x8C);
        kIris = nvgRGB(0x6E, 0x8B, 0xD6);
        kViolet = nvgRGB(0x9B, 0x8C, 0xFF);
        kShop = nvgRGB(0xFF, 0x9A, 0x5C);
        kGold = nvgRGB(0xFF, 0xD4, 0x3B);
        kGoldHi = nvgRGB(0xFF, 0xE2, 0x7A);
        kAmber = nvgRGB(0xF0, 0xB0, 0x3C);
        kCoral = nvgRGB(0xF0, 0x6A, 0x6A);
        kNight = nvgRGB(0x07, 0x0A, 0x10);
        kOnAccent = nvgRGB(0x0B, 0x0F, 0x14);
    }
}

bool isLightTheme() {
    return gLight;
}

const char* wordmarkRes() {
    return gLight ? "img/alkuone_wordmark_dark.png" : "img/alkuone_wordmark.png";
}

aurore::Label* makeKicker(const std::string& text, NVGcolor color) {
    auto* l = makeLabel(text, 12.5f, color, true);
    l->setLineHeight(1.2f);
    l->setLetterSpacing(0.09f);
    return l;
}

aurore::Box* makeIconTile(const char* iconName, NVGcolor accent, float size) {
    auto* tile = new aurore::Box();
    tile->setWidth(size);
    tile->setHeight(size);
    tile->setCornerRadius(9.0f);
    tile->setBackgroundColor(nvgRGBAf(accent.r, accent.g, accent.b, 0.14f));
    tile->setBorderThickness(1.0f);
    tile->setBorderColor(nvgRGBAf(accent.r, accent.g, accent.b, 0.30f));
    tile->setAlignItems(aurore::AlignItems::CENTER);
    tile->setJustifyContent(aurore::JustifyContent::CENTER);
    tile->setFocusable(false);
    auto* icon = new CadranIcon();
    icon->setIcon(iconName);
    icon->setColor(accent);
    icon->setWidth(size * 0.50f);
    icon->setHeight(size * 0.50f);
    tile->addView(icon);
    return tile;
}

void beginFrame() {
    const uint64_t now = static_cast<uint64_t>(aurore::getCPUTimeUsec());
    if (!motionEnabled()) {
        gClockLast  = now;
        gClockDelta = 0.0f;
        return;
    }
    if (gClockLast == 0) {
        gClockLast  = now;
        gClockDelta = 0.0f;
        return;
    }
    float dt = static_cast<float>(now - gClockLast) / 1000000.0f;
    gClockLast = now;
    if (dt < 0.0f) {
        dt = 0.0f;
    }
    if (dt > 0.05f) {
        dt = 0.05f;
    }
    gClockDelta = dt;
    gClockTime += dt;
}

float frameTime() {
    return gClockTime;
}

float frameDelta() {
    return gClockDelta;
}

bool motionEnabled() {
    return !aurore::Application::getReduceMotion();
}

void setBusy(bool busy) {
    if (gBusy == busy) {
        return;
    }
    gBusy = busy;
    aurore::Application::requestRedraw();
}

bool isBusy() {
    return gBusy;
}

float busyPulse() {
    if (!gBusy) {
        return 0.0f;
    }
    if (!motionEnabled()) {
        return 1.0f;
    }
    return 0.5f + 0.5f * std::sin(gClockTime * 2.6f);
}

int keyartTexture(const std::string& key) {
    if (key.empty()) {
        return 0;
    }
    auto it = gKeyartTex.find(key);
    if (it != gKeyartTex.end()) {
        return it->second;
    }
    if (gKeyartMissing.find(key) != gKeyartMissing.end()) {
        return 0;
    }
    NVGcontext* vg = aurore::Application::getNVGContext();
    if (vg == nullptr) {
        return 0;
    }
    const std::string path = std::string(kImageCacheDir) + "/" + key + ".bg.jpg";
    if (!fileExists(path)) {
        gKeyartMissing.insert(key);
        return 0;
    }
    const int tex = nvgCreateImage(vg, path.c_str(), 0);
    if (tex == 0) {
        gKeyartMissing.insert(key);
        return 0;
    }
    // Kept until the app exits (deko3d may still reference it).
    gKeyartTex.emplace(key, tex);
    return tex;
}

void clearMissingKeyart() {
    gKeyartMissing.clear();
}

int keyartLargeTexture(const std::string& key) {
    if (key.empty()) {
        releaseKeyartLarge();
        return 0;
    }
    if (key == gKeyartLargeKey) {
        return gKeyartLargeTex;
    }
    releaseKeyartLarge();
    gKeyartLargeKey = key;
    NVGcontext* vg = aurore::Application::getNVGContext();
    if (vg == nullptr) {
        return 0;
    }
    const std::string path = std::string(kImageCacheDir) + "/" + key + ".jpg";
    if (!fileExists(path)) {
        return 0;
    }
    // nvgDeleteImage is safe at runtime: the deko3d backend defers the GPU
    // texture free to the next frame after its guard waits for the GPU.
    gKeyartLargeTex = nvgCreateImage(vg, path.c_str(), 0);
    return gKeyartLargeTex;
}

void releaseKeyartLarge() {
    if (gKeyartLargeTex != 0) {
        NVGcontext* vg = aurore::Application::getNVGContext();
        if (vg != nullptr) {
            nvgDeleteImage(vg, gKeyartLargeTex);
        }
        gKeyartLargeTex = 0;
    }
    gKeyartLargeKey.clear();
}

bool keyartLargeLoaded() {
    return gKeyartLargeTex != 0;
}

void keyartCacheStats(int& smallCount, long long& smallBytes, long long& largeBytes) {
    smallCount = static_cast<int>(gKeyartTex.size());
    smallBytes = static_cast<long long>(gKeyartTex.size()) * kSmallTexBytes;
    largeBytes = gKeyartLargeTex != 0 ? kLargeTexBytes : 0LL;
}

float FocusTween::update(bool focused) {
    const float target = focused ? 1.0f : 0.0f;
    if (!motionEnabled()) {
        value = target;
        return value;
    }
    if (value == target) {
        return value;
    }
    const float dt = frameDelta();
    value += (target - value) * (1.0f - std::exp(-dt * 18.0f));
    if (std::fabs(target - value) < 0.004f) {
        value = target;
    }
    aurore::Application::requestRedraw();
    return value;
}

Shell::Shell() : a::Box(a::Axis::ROW) {
    NVGcontext* vg = aurore::Application::getNVGContext();
    if (vg != nullptr) {
        emblemTex_ = nvgCreateImage(vg, AURORE_ASSET("img/alkuone_mark.png"), 0);
    }
    setBackdrop("alkuone");
}

int Shell::loadBackdropTexture(const std::string& stem) {
    for (const auto& entry : this->backdropCache_) {
        if (entry.first == stem) {
            return entry.second;
        }
    }
    NVGcontext* vg = aurore::Application::getNVGContext();
    if (vg == nullptr) {
        return 0;
    }
    std::string path = std::string(AURORE_ASSET("img/backdrops/")) + stem + ".jpg";
    int tex = nvgCreateImage(vg, path.c_str(), 0);
    if (tex == 0) {
        return 0;
    }
    // Textures stay alive until the app exits (no runtime delete while deko3d
    // may still reference them); seven blurred backdrops are a few MB total.
    this->backdropCache_.emplace_back(stem, tex);
    return tex;
}

void Shell::setBackdrop(const std::string& stemIn) {
    std::string stem = stemIn;
    const size_t dot = stem.rfind('.');
    if (dot != std::string::npos) {
        stem = stem.substr(0, dot);
    }
    if (stem.empty()) {
        stem = "alkuone";
    }
    if (stem == backdropStem_ && backdropTex_ != 0) {
        return;
    }
    backdropStem_ = stem;
    int tex = loadBackdropTexture(stem);
    if (tex == 0 && stem != "alkuone") {
        tex = loadBackdropTexture("alkuone");
    }
    if (tex == 0) {
        return;
    }
    backdropTex_ = tex;
    aurore::Application::requestRedraw();
}

void Shell::setKeyartScene(const std::string& key, NVGcolor tint, bool active) {
    if (!active) {
        if (keyartActive_) {
            keyartActive_ = false;
            keyartFade_   = 1.0f;
            aurore::Application::requestRedraw();
        }
        return;
    }
    if (keyartActive_ && key == keyartKey_) {
        keyartTint_ = tint;
        if (keyartTex_ == 0) {
            keyartTex_ = keyartTexture(key);
        }
        return;
    }
    const bool wasActive = keyartActive_;
    keyartPrevTex_  = wasActive ? keyartTex_ : 0;
    keyartKey_      = key;
    keyartTint_     = tint;
    keyartTex_      = keyartTexture(key);
    keyartActive_   = true;
    keyartFade_     = (wasActive && motionEnabled()) ? 0.0f : 1.0f;
    aurore::Application::requestRedraw();
}

void Shell::tick() {
    if (!keyartActive_) {
        return;
    }
    if (keyartTex_ == 0) {
        keyartTex_ = keyartTexture(keyartKey_);
    }
    if (keyartFade_ < 1.0f) {
        keyartFade_ = motionEnabled() ? std::min(1.0f, keyartFade_ + frameDelta() * 3.0f) : 1.0f;
        aurore::Application::requestRedraw();
    }
}

void Shell::draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style,
                 aurore::FrameContext* ctx) {
    const PaintColors& pc = paintColors();
    if (!keyartActive_) {
        paintBackdrop(vg, x, y, width, height, backdropTex_, emblemTex_);
    } else {
        // Ground
        nvgBeginPath(vg);
        nvgRect(vg, x, y, width, height);
        nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x, y + height, pc.backdropTop, pc.backdropBottom));
        nvgFill(vg);

        // Blurred season key art, cover-fitted and crossfaded
        if (keyartTex_ != 0) {
            paintCoverImage(vg, x, y, width, height, 0.0f, keyartTex_, 0.90f);
        } else {
            nvgSave(vg);
            nvgGlobalAlpha(vg, keyartFade_);
            paintTintFallback(vg, x, y, width, height, 0.0f, keyartTint_);
            nvgRestore(vg);
        }
        if (keyartPrevTex_ != 0 && keyartFade_ < 1.0f) {
            paintCoverImage(vg, x, y, width, height, 0.0f, keyartPrevTex_, (1.0f - keyartFade_) * 0.90f);
        }

        paintKeyartScrims(vg, x, y, width, height, 0.0f);

        // Restrained rim light, top right
        const NVGcolor rimEnd = nvgRGBAf(pc.rimLight.r, pc.rimLight.g, pc.rimLight.b, 0.0f);
        nvgBeginPath(vg);
        nvgCircle(vg, x + width * 0.86f, y + height * 0.06f, width * 0.40f);
        nvgFillPaint(vg, nvgRadialGradient(vg, x + width * 0.86f, y + height * 0.06f, 0.0f, width * 0.40f,
                                           pc.rimLight, rimEnd));
        nvgFill(vg);

        // Alkuone emblem watermark, bottom right
        if (emblemTex_ != 0) {
            const float es = height * 0.88f;
            const float ex = x + width - es - height * 0.02f;
            const float ey = y + height - es + height * 0.16f;
            nvgSave(vg);
            nvgGlobalAlpha(vg, 0.05f);
            nvgBeginPath(vg);
            nvgRect(vg, ex, ey, es, es);
            nvgFillPaint(vg, nvgImagePattern(vg, ex, ey, es, es, 0.0f, emblemTex_, 1.0f));
            nvgFill(vg);
            nvgRestore(vg);
        }
    }
    aurore::Box::draw(vg, x, y, width, height, style, ctx);
}

void Sidebar::draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style,
                   aurore::FrameContext* ctx) {
    const PaintColors& pc = paintColors();
    nvgBeginPath(vg);
    nvgRect(vg, x, y, width, height);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x, y + height, pc.sidebarTop, pc.sidebarBottom));
    nvgFill(vg);

    // Right hairline + faint cast shadow on the content side
    nvgBeginPath(vg);
    nvgRect(vg, x + width - 1.0f, y, 1.0f, height);
    nvgFillColor(vg, pc.sidebarLine);
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgRect(vg, x + width, y, 14.0f, height);
    nvgFillPaint(vg, nvgLinearGradient(vg, x + width, y, x + width + 14.0f, y,
                                       gLight ? nvgRGBA(14, 23, 38, 26) : nvgRGBA(0, 0, 0, 90),
                                       nvgRGBA(0, 0, 0, 0)));
    nvgFill(vg);

    aurore::Box::draw(vg, x, y, width, height, style, ctx);
}

Panel::Panel(float radius, bool focusable, aurore::Axis axis)
    : aurore::Box(axis), radius(radius), focusable(focusable) {
    this->setAlignItems(aurore::AlignItems::CENTER);
    if (focusable) {
        this->setFocusable(true);
        this->setHideHighlight(true);
        this->setAccessibilityRole(aurore::AccessibilityRole::CELL);
    }
}

void Panel::setKeyart(const std::string& key, NVGcolor tint, bool crisp) {
    if (this->keyartKey_ == key && this->crisp_ == crisp) {
        this->keyartTint_ = tint;
        return;
    }
    const bool canFade = !crisp && !this->crisp_ && this->keyartTex_ != 0 && motionEnabled();
    this->keyartPrevTex_  = canFade ? this->keyartTex_ : 0;
    this->keyartKey_      = key;
    this->keyartTint_     = tint;
    this->crisp_          = crisp;
    this->keyartTex_      = 0; // decoded lazily on first draw (keeps startup fast)
    this->keyartFade_     = this->keyartPrevTex_ != 0 ? 0.0f : 1.0f;
    aurore::Application::requestRedraw();
}

void Panel::setPulse(bool enabled) {
    if (this->pulse_ == enabled) {
        return;
    }
    this->pulse_ = enabled;
    aurore::Application::requestRedraw();
}

void Panel::draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style,
                 aurore::FrameContext* ctx) {
    const bool focused     = this->focusable && this->isFocused();
    const bool childFocus  = this->liftOnChildFocus_ && viewWithin(this, aurore::Application::getCurrentFocus());
    const bool hovered     = (this->focusable || this->liftOnChildFocus_) &&
                             viewWithin(this, aurore::Application::getHoveredView());
    const float f          = this->focus.update(focused);
    const float liftAmount = this->lift.update(focused || childFocus || hovered);
    const float r          = std::min(this->radius, std::min(width, height) * 0.5f);

    int keyartTex = 0;
    if (!this->keyartKey_.empty()) {
        keyartTex = this->crisp_ ? keyartLargeTexture(this->keyartKey_) : keyartTexture(this->keyartKey_);
        if (this->crisp_ && keyartTex == 0) {
            keyartTex = keyartTexture(this->keyartKey_); // small fallback while the large file is missing
        }
        if (!this->crisp_) {
            this->keyartTex_ = keyartTex;
        }
    }
    if (!this->keyartKey_.empty() && this->keyartFade_ < 1.0f) {
        this->keyartFade_ = motionEnabled() ? std::min(1.0f, this->keyartFade_ + frameDelta() * 3.2f) : 1.0f;
        aurore::Application::requestRedraw();
    }

    const float ga = std::clamp(this->getAlpha(), 0.0f, 1.0f);

    nvgSave(vg);
    if (liftAmount > 0.01f) {
        nvgTranslate(vg, 0.0f, -3.0f * liftAmount);
    }

    nvgSave(vg);
    nvgGlobalAlpha(vg, ga);
    if (this->keyartKey_.empty()) {
        paintPanel(vg, x, y, width, height, this->radius, f);
        if (this->pulse_) {
            const float p = busyPulse();
            nvgBeginPath(vg);
            nvgRoundedRect(vg, x + 0.5f, y + 0.5f, width - 1.0f, height - 1.0f, r);
            nvgStrokeWidth(vg, 1.4f);
            nvgStrokeColor(vg, nvgRGBAf(kAccent.r, kAccent.g, kAccent.b, 0.30f + 0.55f * p));
            nvgStroke(vg);
            nvgBeginPath(vg);
            nvgRoundedRect(vg, x - 2.0f, y - 2.0f, width + 4.0f, height + 4.0f, r + 2.0f);
            nvgStrokeWidth(vg, 2.5f);
            nvgStrokeColor(vg, nvgRGBAf(kAccent.r, kAccent.g, kAccent.b, 0.10f + 0.18f * p));
            nvgStroke(vg);
        }
    } else {
        const PaintColors& pc = paintColors();
        paintBoxShadow(vg, x, y, width, height, r, 18.0f, 6.0f + 2.0f * f + 2.0f * liftAmount,
                       static_cast<unsigned char>(pc.cardShadow + 34.0f * f + 16.0f * liftAmount));
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, width, height, r);
        nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x, y + height, pc.cardTop, pc.cardBottom));
        nvgFill(vg);
        if (keyartTex != 0) {
            paintCoverImage(vg, x, y, width, height, r, keyartTex, 0.94f * ga);
        } else if (this->keyartPrevTex_ == 0) {
            paintTintFallback(vg, x, y, width, height, r, this->keyartTint_);
        }
        if (this->keyartPrevTex_ != 0 && this->keyartFade_ < 1.0f) {
            paintCoverImage(vg, x, y, width, height, r, this->keyartPrevTex_,
                            (1.0f - this->keyartFade_) * 0.94f * ga);
        }
        if (keyartTex == 0 && this->keyartPrevTex_ != 0) {
            nvgSave(vg);
            nvgGlobalAlpha(vg, this->keyartFade_ * ga);
            paintTintFallback(vg, x, y, width, height, r, this->keyartTint_);
            nvgRestore(vg);
        }
        paintKeyartScrims(vg, x, y, width, height, r);

        const float p = this->pulse_ ? busyPulse() : 0.0f;
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x + 0.5f, y + 0.5f, width - 1.0f, height - 1.0f, r);
        nvgStrokeWidth(vg, 1.0f);
        nvgStrokeColor(vg, mixColor(mixColor(pc.panelBorder, kAccent, f), kAccent, 0.45f * p));
        nvgStroke(vg);
        if (this->pulse_) {
            nvgBeginPath(vg);
            nvgRoundedRect(vg, x - 2.0f, y - 2.0f, width + 4.0f, height + 4.0f, r + 2.0f);
            nvgStrokeWidth(vg, 2.5f);
            nvgStrokeColor(vg, nvgRGBAf(kAccent.r, kAccent.g, kAccent.b, 0.08f + 0.18f * p));
            nvgStroke(vg);
        }
    }
    nvgRestore(vg);

    if (this->hasAccent && height > 14.0f) {
        nvgSave(vg);
        nvgGlobalAlpha(vg, ga);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x + 1.0f, y + 10.0f, 3.0f, height - 20.0f, 1.5f);
        nvgFillColor(vg, this->accentColor);
        nvgFill(vg);
        nvgRestore(vg);
    }
    aurore::Box::draw(vg, x, y, width, height, style, ctx);
    if (f > 0.01f) {
        nvgSave(vg);
        nvgGlobalAlpha(vg, ga);
        paintFocusRing(vg, x, y, width, height, r, f);
        nvgRestore(vg);
    }
    nvgRestore(vg);
}

void RoundedImage::draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style,
                        aurore::FrameContext* ctx) {
    (void)style;
    (void)ctx;
    if (this->texture == 0 || width <= 1.0f || height <= 1.0f) {
        return;
    }
    const float coordX = x + this->imageX;
    const float coordY = y + this->imageY;
    this->paint.xform[4] = coordX;
    this->paint.xform[5] = coordY;
    const float r = std::min(this->getCornerRadius(), std::min(width, height) * 0.5f);

    nvgSave(vg);
    nvgShapeAntiAlias(vg, 1);
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, width, height, r);
    nvgFillPaint(vg, this->a(this->paint));
    nvgFill(vg);

    // Thin edge over the texture fringe so corners stay clean on every backdrop.
    const float inset = 0.5f;
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x + inset, y + inset, width - inset * 2.0f, height - inset * 2.0f,
                   std::max(0.0f, r - inset));
    if (this->ringEnabled) {
        nvgStrokeWidth(vg, this->ringThickness);
        nvgStrokePaint(vg, nvgLinearGradient(vg, x, y, x + width, y + height, this->ringStart, this->ringEnd));
    } else {
        nvgStrokeWidth(vg, 1.0f);
        nvgStrokeColor(vg, paintColors().imageEdge);
    }
    nvgStroke(vg);
    nvgRestore(vg);
}

AuroraButton::AuroraButton(const std::string& text, bool primary, const char* iconName, float height)
    : aurore::Box(aurore::Axis::ROW), primary(primary), radius(8.0f) {
    this->setFocusable(true);
    this->setHideHighlight(true);
    this->setAccessibilityRole(aurore::AccessibilityRole::BUTTON);
    this->setAlignItems(aurore::AlignItems::CENTER);
    this->setJustifyContent(aurore::JustifyContent::CENTER);
    this->setGap(primary ? 10.0f : 8.0f);
    this->setPadding(0.0f, primary ? 22.0f : 16.0f, 0.0f, primary ? 22.0f : 16.0f);
    this->setCornerRadius(this->radius);
    if (height > 0.0f) {
        this->setHeight(height);
    }
    if (iconName != nullptr) {
        this->setIcon(iconName);
    }
    if (primary) {
        const float base = height > 0.0f ? height : 46.0f;
        const float size = std::clamp(base * 0.44f, 21.0f, 32.0f);
        this->label = makeDisplay(text, size, kOnAccent);
    } else {
        this->label = makeTitle(text, 15.5f, kInk);
    }
    this->addView(this->label);
}

void AuroraButton::setText(const std::string& text) {
    if (this->label != nullptr) {
        this->label->setText(text);
    }
}

void AuroraButton::setPrimary(bool value) {
    if (this->primary == value) {
        return;
    }
    this->primary = value;
    this->setGap(value ? 10.0f : 8.0f);
    this->setPadding(0.0f, value ? 22.0f : 16.0f, 0.0f, value ? 22.0f : 16.0f);
    if (this->label != nullptr) {
        this->label->setTextColor(value ? kOnAccent : kInk);
    }
    if (this->icon != nullptr) {
        this->icon->setColor(value ? kOnAccent : kInk);
        this->icon->setWidth(value ? 20.0f : 17.0f);
        this->icon->setHeight(value ? 20.0f : 17.0f);
    }
    aurore::Application::requestRedraw();
}

std::string AuroraButton::text() {
    return this->label != nullptr ? this->label->getFullText() : std::string();
}

void AuroraButton::setIcon(const char* iconName) {
    if (this->icon == nullptr) {
        this->icon = new CadranIcon();
        this->icon->setWidth(this->primary ? 20.0f : 17.0f);
        this->icon->setHeight(this->primary ? 20.0f : 17.0f);
        this->addView(this->icon, 0);
    }
    this->icon->setIcon(iconName);
    this->icon->setColor(this->primary ? kOnAccent : kInk);
}

void AuroraButton::draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style,
                        aurore::FrameContext* ctx) {
    if (width <= 1.0f || height <= 1.0f) {
        return;
    }
    const float f = this->focus.update(this->isFocused());
    const float r = std::min(this->radius, height * 0.5f);
    const float ga = std::clamp(this->getAlpha(), 0.0f, 1.0f);

    nvgSave(vg);
    nvgGlobalAlpha(vg, ga);
    const PaintColors& pc = paintColors();
    if (this->primary) {
        // Brand gold in both themes, with dark ink on top.
        paintBoxShadow(vg, x, y, width, height, r, 11.0f, 4.0f + 2.0f * f,
                       static_cast<unsigned char>((gLight ? 44.0f : 120.0f) + 40.0f * f));
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, width, height, r);
        nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x, y + height,
                                           mixColor(nvgRGB(0xFF, 0xE2, 0x7A), nvgRGB(0xFF, 0xEC, 0x9C), f),
                                           mixColor(nvgRGB(0xFF, 0xD4, 0x3B), nvgRGB(0xFF, 0xDC, 0x55), f)));
        nvgFill(vg);
        // Top sheen + crisp border
        nvgSave(vg);
        nvgScissor(vg, x, y, width, height);
        nvgBeginPath(vg);
        nvgRect(vg, x + 1.0f, y + 1.0f, width - 2.0f, 1.0f);
        nvgFillColor(vg, nvgRGBA(255, 255, 255, 96));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgRect(vg, x, y + height - 2.0f, width, 2.0f);
        nvgFillColor(vg, nvgRGBA(0, 0, 0, 28));
        nvgFill(vg);
        nvgRestore(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x + 0.5f, y + 0.5f, width - 1.0f, height - 1.0f, r);
        nvgStrokeWidth(vg, 1.0f);
        nvgStrokeColor(vg, nvgRGBA(0, 0, 0, 64));
        nvgStroke(vg);
    } else {
        paintBoxShadow(vg, x, y, width, height, r, 8.0f, 3.0f,
                       static_cast<unsigned char>(pc.buttonShadow + 40.0f * f));
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, width, height, r);
        nvgFillColor(vg, mixColor(kPanelHi, pc.ghostHover, f));
        nvgFill(vg);
        nvgSave(vg);
        nvgScissor(vg, x, y, width, height);
        nvgBeginPath(vg);
        nvgRect(vg, x + 1.0f, y + 1.0f, width - 2.0f, 1.0f);
        nvgFillColor(vg, gLight ? nvgRGBA(255, 255, 255, 180)
                                : nvgRGBA(255, 255, 255, static_cast<unsigned char>(16.0f + 20.0f * f)));
        nvgFill(vg);
        nvgRestore(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x + 0.5f, y + 0.5f, width - 1.0f, height - 1.0f, r);
        nvgStrokeWidth(vg, 1.0f);
        nvgStrokeColor(vg, mixColor(kLine, kAccent, f));
        nvgStroke(vg);
    }
    nvgRestore(vg);

    aurore::Box::draw(vg, x, y, width, height, style, ctx);
    if (f > 0.01f) {
        nvgSave(vg);
        nvgGlobalAlpha(vg, ga);
        paintFocusRing(vg, x, y, width, height, r, f);
        nvgRestore(vg);
    }
}

NavItem::NavItem(const char* iconName, const std::string& text, std::function<void()> onClick, NVGcolor accent)
    : aurore::Box(aurore::Axis::ROW), accent(accent) {
    this->setFocusable(true);
    this->setHideHighlight(true);
    this->setAccessibilityRole(aurore::AccessibilityRole::BUTTON);
    this->setAlignItems(aurore::AlignItems::CENTER);
    this->setGap(12.0f);
    this->setPadding(0.0f, 12.0f, 0.0f, 14.0f);
    this->setHeight(46.0f);
    this->setCornerRadius(8.0f);

    this->icon = new CadranIcon();
    this->icon->setIcon(iconName);
    this->icon->setWidth(20.0f);
    this->icon->setHeight(20.0f);
    this->icon->setColor(mixColor(kInkMuted, accent, 0.65f));
    this->label = makeTitle(text, 15.5f, kInkSoft);
    this->addView(this->icon);
    this->addView(this->label);

    if (onClick) {
        this->registerClickAction([onClick](aurore::View*) {
            onClick();
            return true;
        });
    }
}

void NavItem::applyColors() {
    const bool hot = this->selected || this->focusShown_ == 1;
    if (this->label != nullptr) {
        this->label->setTextColor(hot ? kInk : kInkSoft);
    }
    if (this->icon != nullptr) {
        this->icon->setColor(hot ? mixColor(accent, kInk, 0.40f) : mixColor(kInkMuted, accent, 0.65f));
    }
}

void NavItem::setSelected(bool selected) {
    if (this->selected == selected) {
        return;
    }
    this->selected = selected;
    this->applyColors();
    aurore::Application::requestRedraw();
}

void NavItem::draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style,
                   aurore::FrameContext* ctx) {
    const float f = this->focus.update(this->isFocused());
    const int wantShown = f > 0.45f ? 1 : 0;
    if (wantShown != this->focusShown_) {
        this->focusShown_ = wantShown;
        this->applyColors();
    }
    const float r = 8.0f;

    nvgSave(vg);
    nvgGlobalAlpha(vg, std::clamp(this->getAlpha(), 0.0f, 1.0f));

    if (this->selected) {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, width, height, r);
        nvgFillColor(vg, nvgRGBAf(accent.r, accent.g, accent.b, 0.16f));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x + 0.5f, y + 0.5f, width - 1.0f, height - 1.0f, r);
        nvgStrokeWidth(vg, 1.0f);
        nvgStrokeColor(vg, nvgRGBAf(accent.r, accent.g, accent.b, 0.45f));
        nvgStroke(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x + 3.0f, y + (height - 22.0f) * 0.5f, 3.0f, 22.0f, 1.5f);
        nvgFillColor(vg, accent);
        nvgFill(vg);
    }
    if (f > 0.01f) {
        // Stronger, readable focus: accent fill, bright border and left bar.
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, width, height, r);
        nvgFillColor(vg, nvgRGBAf(accent.r, accent.g, accent.b, 0.20f * f));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x + 0.5f, y + 0.5f, width - 1.0f, height - 1.0f, r);
        nvgStrokeWidth(vg, 1.4f);
        nvgStrokeColor(vg, nvgRGBAf(accent.r, accent.g, accent.b, 0.85f * f));
        nvgStroke(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x + 3.0f, y + (height - 22.0f) * 0.5f, 3.0f, 22.0f, 1.5f);
        nvgFillColor(vg, nvgRGBAf(accent.r, accent.g, accent.b, f));
        nvgFill(vg);
    }
    nvgRestore(vg);

    aurore::Box::draw(vg, x, y, width, height, style, ctx);
    if (f > 0.01f) {
        nvgSave(vg);
        nvgGlobalAlpha(vg, std::clamp(this->getAlpha(), 0.0f, 1.0f));
        paintFocusRing(vg, x, y, width, height, r, f);
        nvgRestore(vg);
    }
}

Dot::Dot(NVGcolor color, float size) : color(color) {
    this->setWidth(size);
    this->setHeight(size);
    this->setFocusable(false);
}

void Dot::draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style, aurore::FrameContext*) {
    const float cx = x + width * 0.5f;
    const float cy = y + height * 0.5f;
    const float radius = std::min(width, height) * 0.5f;
    nvgBeginPath(vg);
    nvgCircle(vg, cx, cy, radius * 1.8f);
    nvgFillPaint(vg, nvgRadialGradient(vg, cx, cy, 0.0f, radius * 1.8f,
                                       nvgRGBAf(this->color.r, this->color.g, this->color.b, 0.30f),
                                       nvgRGBAf(this->color.r, this->color.g, this->color.b, 0.0f)));
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgCircle(vg, cx, cy, radius * 0.62f);
    nvgFillColor(vg, this->color);
    nvgFill(vg);
}

StatusPill::StatusPill(const std::string& text, NVGcolor dotColor) : aurore::Box(aurore::Axis::ROW) {
    this->setAlignItems(aurore::AlignItems::CENTER);
    this->setJustifyContent(aurore::JustifyContent::CENTER);
    this->setGap(7.0f);
    this->setPadding(0.0f, 11.0f, 0.0f, 9.0f);
    this->setHeight(28.0f);
    this->setCornerRadius(6.0f);
    this->setBackgroundColor(paintColors().pillBg);
    this->setBorderThickness(1.0f);
    this->setBorderColor(paintColors().pillBorder);
    this->setFocusable(false);
    this->dotColor_ = dotColor;
    this->dot = new Dot(dotColor, 8.0f);
    this->label = makeTitle(text, 12.5f, kInk);
    this->addView(this->dot);
    this->addView(this->label);
}

void StatusPill::set(const std::string& text, NVGcolor dotColor) {
    this->dotColor_ = dotColor;
    if (this->dot != nullptr) {
        this->dot->setColor(dotColor);
    }
    if (this->label != nullptr) {
        this->label->setText(text);
    }
}

void StatusPill::setPulse(bool enabled) {
    if (this->pulse_ == enabled) {
        return;
    }
    this->pulse_ = enabled;
    aurore::Application::requestRedraw();
}

void StatusPill::draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style,
                      aurore::FrameContext* ctx) {
    if (this->pulse_) {
        const float p = busyPulse();
        nvgSave(vg);
        nvgGlobalAlpha(vg, std::clamp(this->getAlpha(), 0.0f, 1.0f));
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x - 0.5f, y - 0.5f, width + 1.0f, height + 1.0f, 6.5f);
        nvgStrokeWidth(vg, 1.4f);
        nvgStrokeColor(vg, nvgRGBAf(this->dotColor_.r, this->dotColor_.g, this->dotColor_.b, 0.30f + 0.55f * p));
        nvgStroke(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x - 3.0f, y - 3.0f, width + 6.0f, height + 6.0f, 9.0f);
        nvgStrokeWidth(vg, 3.0f);
        nvgStrokeColor(vg, nvgRGBAf(this->dotColor_.r, this->dotColor_.g, this->dotColor_.b, 0.08f + 0.16f * p));
        nvgStroke(vg);
        nvgRestore(vg);
    }
    aurore::Box::draw(vg, x, y, width, height, style, ctx);
}

BusySpinner::BusySpinner(float size) {
    this->setWidth(size);
    this->setHeight(size);
    this->setFocusable(false);
}

void BusySpinner::setBusy(bool enabled) {
    if (this->busy_ == enabled) {
        return;
    }
    this->busy_ = enabled;
    aurore::Application::requestRedraw();
}

void BusySpinner::draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style,
                       aurore::FrameContext*) {
    if (!this->busy_ || width <= 4.0f || height <= 4.0f) {
        return;
    }
    const float cx = x + width * 0.5f;
    const float cy = y + height * 0.5f;
    const float r  = std::min(width, height) * 0.5f - 2.2f;
    nvgSave(vg);
    nvgGlobalAlpha(vg, std::clamp(this->getAlpha(), 0.0f, 1.0f));
    nvgLineCap(vg, NVG_ROUND);
    nvgBeginPath(vg);
    nvgCircle(vg, cx, cy, r);
    nvgStrokeWidth(vg, 2.6f);
    nvgStrokeColor(vg, paintColors().spinnerTrack);
    nvgStroke(vg);
    const float start = motionEnabled() ? std::fmod(frameTime() * 5.2f, 6.2831853f) : 0.6f;
    nvgBeginPath(vg);
    nvgArc(vg, cx, cy, r, start, start + 1.9f, NVG_CW);
    nvgStrokeWidth(vg, 2.6f);
    nvgStrokeColor(vg, kAccent);
    nvgStroke(vg);
    nvgRestore(vg);
}

} // namespace alkuone::vk
