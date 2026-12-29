#include "views.hpp"

#include <aurore/cadran/ui/effects.hpp>

#include <algorithm>
#include <cmath>

namespace alkuone::vk {
namespace {

uint64_t nowUsec() {
    return static_cast<uint64_t>(aurore::getCPUTimeUsec());
}

float motionTime() {
    if (aurore::Application::getReduceMotion() || !effects::motion()) {
        return 14.0f;
    }
    return static_cast<float>(nowUsec() % 3600000000ULL) / 1000000.0f;
}

// One soft light: three nested radial gradients, so the falloff reads as a
// heavy Gaussian blur rather than a flat disc.
void glowEllipse(NVGcontext* vg, float cx, float cy, float rx, float ry, float angle, NVGcolor color,
                 float strength) {
    if (rx <= 0.0f || ry <= 0.0f || strength <= 0.0f) {
        return;
    }
    nvgSave(vg);
    nvgTranslate(vg, cx, cy);
    nvgRotate(vg, angle);
    nvgScale(vg, rx, ry);
    const struct {
        float radius;
        float weight;
    } layers[] = { { 1.0f, 0.34f }, { 0.62f, 0.36f }, { 0.32f, 0.42f } };
    for (const auto& layer : layers) {
        nvgBeginPath(vg);
        nvgCircle(vg, 0.0f, 0.0f, layer.radius);
        nvgFillPaint(vg, nvgRadialGradient(vg, 0.0f, 0.0f, 0.0f, layer.radius,
                                           nvgRGBAf(color.r, color.g, color.b, color.a * layer.weight * strength),
                                           nvgRGBAf(color.r, color.g, color.b, 0.0f)));
        nvgFill(vg);
    }
    nvgRestore(vg);
}

} // namespace

void paintAurora(NVGcontext* vg, float x, float y, float w, float h) {
    // Deep night ground
    nvgBeginPath(vg);
    nvgRect(vg, x, y, w, h);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x, y + h, nvgRGB(0x0A, 0x15, 0x2A), nvgRGB(0x04, 0x07, 0x0F)));
    nvgFill(vg);

    const float t = motionTime();

    // Slow aurora curtains: huge, soft, moving a few pixels over minutes
    struct Orb {
        float cx, cy, rx, ry, angle;
        unsigned char r, g, b;
        float strength, drift, speed, phase;
    };
    static const Orb kOrbs[] = {
        { 0.14f, 0.02f, 0.62f, 0.62f, -0.35f, 0x2D, 0xE2, 0xC8, 0.30f, 0.030f, 0.060f, 0.0f },
        { 0.88f, 0.02f, 0.58f, 0.56f, 0.30f, 0x7C, 0x5C, 0xFF, 0.32f, 0.028f, 0.048f, 1.7f },
        { 0.56f, 0.40f, 0.50f, 0.44f, -0.18f, 0x38, 0xBD, 0xF8, 0.16f, 0.040f, 0.040f, 3.1f },
        { 0.04f, 0.90f, 0.46f, 0.52f, 0.25f, 0x7C, 0x5C, 0xFF, 0.20f, 0.026f, 0.052f, 4.4f },
        { 0.96f, 0.86f, 0.50f, 0.54f, -0.30f, 0x2D, 0xE2, 0xC8, 0.20f, 0.030f, 0.044f, 5.3f },
    };
    for (const auto& o : kOrbs) {
        float cx = x + w * (o.cx + o.drift * std::sin(t * o.speed + o.phase));
        float cy = y + h * (o.cy + o.drift * 0.8f * std::cos(t * o.speed * 0.8f + o.phase * 1.3f));
        float ang = o.angle + 0.06f * std::sin(t * o.speed * 0.6f + o.phase);
        glowEllipse(vg, cx, cy, w * o.rx, h * o.ry, ang, nvgRGB(o.r, o.g, o.b), o.strength);
    }

    // Dark veil on the left: the rail keeps its contrast over the light
    nvgBeginPath(vg);
    nvgRect(vg, x, y, w * 0.5f, h);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x + w * 0.5f, y, nvgRGBA(4, 8, 16, 128), nvgRGBA(4, 8, 16, 0)));
    nvgFill(vg);

    // Top shade and bottom vignette
    nvgBeginPath(vg);
    nvgRect(vg, x, y, w, h * 0.16f);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x, y + h * 0.16f, nvgRGBA(3, 6, 12, 90), nvgRGBA(3, 6, 12, 0)));
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgRect(vg, x, y + h * 0.55f, w, h * 0.45f);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y + h * 0.55f, x, y + h, nvgRGBA(0, 0, 0, 0), nvgRGBA(0, 0, 0, 96)));
    nvgFill(vg);
}

void paintGlass(NVGcontext* vg, float x, float y, float w, float h, float radius, float lift, bool blurBackdrop) {
    if (w <= 1.0f || h <= 1.0f) {
        return;
    }
    const float r = std::min(radius, std::min(w, h) * 0.5f);
    const float l = std::max(0.0f, lift);

    // Soft layered shadow
    if (l > 0.01f) {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x - 1.0f, y + 2.0f, w + 2.0f, h + 1.0f, r + 1.0f);
        nvgFillColor(vg, nvgRGBA(0, 0, 0, static_cast<unsigned char>(std::min(255.0f, 24.0f * l))));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x - 2.0f, y + 5.0f, w + 4.0f, h + 3.0f, r + 2.0f);
        nvgFillColor(vg, nvgRGBA(0, 0, 0, static_cast<unsigned char>(std::min(255.0f, 20.0f * l))));
        nvgFill(vg);
    }

    // Real GPU backdrop blur when supported (OpenGL 3 / GLES 2-3 via Aurore/NanoVG).
    // Returns 0 cleanly on deko3d, falling back to the translucent frosted-glass body.
    bool blurred = false;
    if (blurBackdrop) {
        NVGbackdropFilter filter{};
        filter.saturation = 1.25f;
        filter.luminosity = nvgRGBA(12, 22, 44, 92);
        NVGpaint blurPaint{};
        if (nvgBackdropBlur(vg, x, y, w, h, 18.0f, &filter, &blurPaint)) {
            nvgBeginPath(vg);
            nvgRoundedRect(vg, x, y, w, h, r);
            nvgFillPaint(vg, blurPaint);
            nvgFill(vg);
            blurred = true;
        }
    }

    // Tinted frosted body (lighter when real backdrop blur is active underneath)
    const unsigned char topAlpha = blurred ? 112 : 168;
    const unsigned char botAlpha = blurred ? 132 : 176;
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, w, h, r);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x, y + h, nvgRGBA(36, 54, 92, topAlpha),
                                       nvgRGBA(11, 19, 38, botAlpha)));
    nvgFill(vg);

    // Top sheen (frosted light catching the upper edge)
    nvgSave(vg);
    nvgScissor(vg, x, y, w, h);
    nvgBeginPath(vg);
    nvgRect(vg, x, y, w, h * 0.55f);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x, y + h * 0.55f, nvgRGBA(255, 255, 255, 26),
                                       nvgRGBA(255, 255, 255, 0)));
    nvgFill(vg);
    // Subtle inner lower shade
    nvgBeginPath(vg);
    nvgRect(vg, x, y + h * 0.72f, w, h * 0.28f);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y + h * 0.72f, x, y + h, nvgRGBA(0, 0, 0, 0),
                                       nvgRGBA(0, 0, 0, 34)));
    nvgFill(vg);
    // Crisp specular edge across the top bevel
    nvgBeginPath(vg);
    nvgRect(vg, x + r * 0.5f, y + 1.0f, std::max(0.0f, w - r), 1.0f);
    nvgFillColor(vg, nvgRGBA(238, 244, 255, 38));
    nvgFill(vg);
    nvgRestore(vg);

    // Hairline border, brighter at the top left
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, r);
    nvgStrokeWidth(vg, 1.0f);
    nvgStrokePaint(vg, nvgLinearGradient(vg, x, y, x + w * 0.85f, y + h, nvgRGBA(255, 255, 255, 58),
                                         nvgRGBA(255, 255, 255, 16)));
    nvgStroke(vg);
}

void paintFocusRing(NVGcontext* vg, float x, float y, float w, float h, float radius, float amount) {
    if (amount <= 0.01f || w <= 1.0f || h <= 1.0f) {
        return;
    }
    const float a = std::clamp(amount, 0.0f, 1.0f);
    // Soft halo
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x - 3.0f, y - 3.0f, w + 6.0f, h + 6.0f, radius + 3.0f);
    nvgStrokeWidth(vg, 6.0f);
    nvgStrokePaint(vg, nvgLinearGradient(vg, x, y, x + w, y + h,
                                         nvgRGBAf(kTeal.r, kTeal.g, kTeal.b, 0.20f * a),
                                         nvgRGBAf(kIris.r, kIris.g, kIris.b, 0.20f * a)));
    nvgStroke(vg);
    // Crisp ring
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x - 0.6f, y - 0.6f, w + 1.2f, h + 1.2f, radius + 0.6f);
    nvgStrokeWidth(vg, 2.2f);
    nvgStrokePaint(vg, nvgLinearGradient(vg, x, y, x + w, y + h,
                                         nvgRGBAf(kTeal.r, kTeal.g, kTeal.b, 0.95f * a),
                                         nvgRGBAf(kIris.r, kIris.g, kIris.b, 0.95f * a)));
    nvgStroke(vg);
}

aurore::Label* makeLabel(const std::string& text, float size, NVGcolor color, bool singleLine) {
    auto* l = new aurore::Label();
    l->setText(text);
    l->setFontSize(size);
    l->setTextColor(color);
    if (singleLine) {
        l->setSingleLine(true);
    }
    return l;
}

aurore::Label* makeTitle(const std::string& text, float size, NVGcolor color) {
    auto* l = cadran::kit::display(text, size);
    l->setTextColor(color);
    return l;
}

aurore::Box* makeIconTile(const char* iconName, NVGcolor accent, float size) {
    auto* tile = new aurore::Box();
    tile->setWidth(size);
    tile->setHeight(size);
    tile->setCornerRadius(size * 0.3f);
    tile->setBackgroundColor(nvgRGBAf(accent.r, accent.g, accent.b, 0.13f));
    tile->setBorderThickness(1.0f);
    tile->setBorderColor(nvgRGBAf(accent.r, accent.g, accent.b, 0.34f));
    tile->setAlignItems(aurore::AlignItems::CENTER);
    tile->setJustifyContent(aurore::JustifyContent::CENTER);
    tile->setFocusable(false);
    auto* icon = new CadranIcon();
    icon->setIcon(iconName);
    icon->setColor(accent);
    icon->setWidth(size * 0.52f);
    icon->setHeight(size * 0.52f);
    tile->addView(icon);
    return tile;
}

float FocusTween::update(bool focused) {
    const uint64_t now = nowUsec();
    if (last == 0) {
        last = now;
    }
    float dt = static_cast<float>(now - last) / 1000000.0f;
    if (dt < 0.0f) {
        dt = 0.0f;
    }
    if (dt > 0.05f) {
        dt = 0.05f;
    }
    last = now;
    const float target = focused ? 1.0f : 0.0f;
    if (target == value) {
        return value;
    }
    value += (target - value) * (1.0f - std::exp(-dt * 18.0f));
    if (std::fabs(target - value) < 0.004f) {
        value = target;
    }
    return value;
}

void Shell::draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style,
                 aurore::FrameContext* ctx) {
    paintAurora(vg, x, y, width, height);
    aurore::Box::draw(vg, x, y, width, height, style, ctx);
}

void GlassSidebar::draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style,
                        aurore::FrameContext* ctx) {
    // Full-height frosted-glass rail with real backdrop blur where supported.
    bool blurred = false;
    NVGbackdropFilter filter{};
    filter.saturation = 1.2f;
    filter.luminosity = nvgRGBA(8, 14, 28, 110);
    NVGpaint blurPaint{};
    if (nvgBackdropBlur(vg, x, y, width, height, 22.0f, &filter, &blurPaint)) {
        nvgBeginPath(vg);
        nvgRect(vg, x, y, width, height);
        nvgFillPaint(vg, blurPaint);
        nvgFill(vg);
        blurred = true;
    }

    nvgBeginPath(vg);
    nvgRect(vg, x, y, width, height);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x + width, y + height,
                                       nvgRGBA(14, 24, 46, blurred ? 92 : 126),
                                       nvgRGBA(5, 10, 20, blurred ? 118 : 148)));
    nvgFill(vg);

    // Crisp right divider catching the aurora light
    nvgBeginPath(vg);
    nvgRect(vg, x + width - 1.0f, y, 1.0f, height);
    nvgFillPaint(vg, nvgLinearGradient(vg, x + width - 1.0f, y, x + width - 1.0f, y + height,
                                       nvgRGBA(255, 255, 255, 42), nvgRGBA(255, 255, 255, 10)));
    nvgFill(vg);

    aurore::Box::draw(vg, x, y, width, height, style, ctx);
}

GlassCard::GlassCard(float radius, bool focusable, aurore::Axis axis, bool blurBackdrop)
    : aurore::Box(axis), radius(radius), focusable(focusable), blurBackdrop(blurBackdrop) {
    this->setAlignItems(aurore::AlignItems::CENTER);
    if (focusable) {
        this->setFocusable(true);
        this->setHideHighlight(true);
        this->setAccessibilityRole(aurore::AccessibilityRole::CELL);
    }
}

void GlassCard::draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style,
                     aurore::FrameContext* ctx) {
    const float f = this->focus.update(this->focusable && this->isFocused());
    paintGlass(vg, x, y, width, height, this->radius, 1.0f + 0.5f * f, this->blurBackdrop);
    if (this->hasAccent && height > 12.0f) {
        nvgSave(vg);
        nvgScissor(vg, x, y, width, height);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y + 6.0f, 3.5f, height - 12.0f, 1.75f);
        nvgFillColor(vg, this->accentColor);
        nvgFill(vg);
        nvgRestore(vg);
    }
    aurore::Box::draw(vg, x, y, width, height, style, ctx);
    paintFocusRing(vg, x, y, width, height, this->radius, f);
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
        nvgStrokeColor(vg, nvgRGBA(238, 244, 255, 46));
    }
    nvgStroke(vg);
    nvgRestore(vg);
}

AuroraButton::AuroraButton(const std::string& text, bool primary, const char* iconName, float height)
    : aurore::Box(aurore::Axis::ROW), primary(primary), radius(primary ? 14.0f : 12.0f) {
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
    this->label = makeTitle(text, primary ? 19.0f : 15.0f, primary ? kOnAccent : kInk);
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
    this->radius = value ? 14.0f : 12.0f;
    this->setCornerRadius(this->radius);
    this->setGap(value ? 10.0f : 8.0f);
    this->setPadding(0.0f, value ? 22.0f : 16.0f, 0.0f, value ? 22.0f : 16.0f);
    if (this->label != nullptr) {
        this->label->setTextColor(value ? kOnAccent : kInk);
    }
    if (this->icon != nullptr) {
        this->icon->setColor(value ? kOnAccent : kInk);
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

    if (this->primary) {
        // Aurora glow under the button
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x - 2.0f, y + 3.0f, width + 4.0f, height + 3.0f, r + 3.0f);
        nvgFillColor(vg, nvgRGBAf(kTeal.r, kTeal.g, kTeal.b, 0.10f + 0.14f * f));
        nvgFill(vg);

        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, width, height, r);
        nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x + width, y + height, nvgRGB(0x3B, 0xEA, 0xD2),
                                           nvgRGB(0x6F, 0x8C, 0xFF)));
        nvgFill(vg);

        nvgSave(vg);
        nvgScissor(vg, x, y, width, height);
        nvgBeginPath(vg);
        nvgRect(vg, x, y, width, height * 0.55f);
        nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x, y + height * 0.55f, nvgRGBA(255, 255, 255, 56),
                                           nvgRGBA(255, 255, 255, 0)));
        nvgFill(vg);
        nvgRestore(vg);

        nvgBeginPath(vg);
        nvgRoundedRect(vg, x + 0.5f, y + 0.5f, width - 1.0f, height - 1.0f, r);
        nvgStrokeWidth(vg, 1.0f);
        nvgStrokeColor(vg, nvgRGBA(255, 255, 255, 64));
        nvgStroke(vg);
    } else {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, width, height, r);
        nvgFillColor(vg, nvgRGBA(24, 38, 66, static_cast<unsigned char>(150.0f + 34.0f * f)));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x + 0.5f, y + 0.5f, width - 1.0f, height - 1.0f, r);
        nvgStrokeWidth(vg, 1.0f);
        nvgStrokePaint(vg, nvgLinearGradient(vg, x, y, x + width, y + height, nvgRGBA(255, 255, 255, 70),
                                             nvgRGBA(255, 255, 255, 24)));
        nvgStroke(vg);
    }

    paintFocusRing(vg, x, y, width, height, r, f);
    aurore::Box::draw(vg, x, y, width, height, style, ctx);
}

NavItem::NavItem(const char* iconName, const std::string& text, std::function<void()> onClick)
    : aurore::Box(aurore::Axis::ROW) {
    this->setFocusable(true);
    this->setHideHighlight(true);
    this->setAccessibilityRole(aurore::AccessibilityRole::BUTTON);
    this->setAlignItems(aurore::AlignItems::CENTER);
    this->setGap(12.0f);
    this->setPadding(0.0f, 12.0f, 0.0f, 14.0f);
    this->setHeight(46.0f);
    this->setCornerRadius(12.0f);

    this->icon = new CadranIcon();
    this->icon->setIcon(iconName);
    this->icon->setWidth(19.0f);
    this->icon->setHeight(19.0f);
    this->icon->setColor(kInkMuted);
    this->label = makeLabel(text, 15.5f, kInkSoft, true);
    this->addView(this->icon);
    this->addView(this->label);

    if (onClick) {
        this->registerClickAction([onClick](aurore::View*) {
            onClick();
            return true;
        });
    }
}

void NavItem::setSelected(bool selected) {
    this->selected = selected;
    if (this->label != nullptr) {
        this->label->setTextColor(selected ? kInk : kInkSoft);
    }
    if (this->icon != nullptr) {
        this->icon->setColor(selected ? kTeal : kInkMuted);
    }
}

void NavItem::draw(NVGcontext* vg, float x, float y, float width, float height, aurore::Style style,
                   aurore::FrameContext* ctx) {
    if (width <= 1.0f || height <= 1.0f) {
        return;
    }
    const float f = this->focus.update(this->isFocused());
    const float r = 12.0f;

    if (this->selected) {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, width, height, r);
        nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x + width, y + height,
                                           nvgRGBAf(kTeal.r, kTeal.g, kTeal.b, 0.17f),
                                           nvgRGBAf(kIris.r, kIris.g, kIris.b, 0.13f)));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x + 0.5f, y + 0.5f, width - 1.0f, height - 1.0f, r);
        nvgStrokeWidth(vg, 1.0f);
        nvgStrokeColor(vg, nvgRGBA(255, 255, 255, 34));
        nvgStroke(vg);

        const float bh = height * 0.46f;
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x + 3.0f, y + (height - bh) * 0.5f, 3.0f, bh, 1.5f);
        nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x, y + height, kTeal, kIce));
        nvgFill(vg);
    } else if (f > 0.01f) {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, width, height, r);
        nvgFillColor(vg, nvgRGBA(255, 255, 255, static_cast<unsigned char>(10.0f * f)));
        nvgFill(vg);
    }

    paintFocusRing(vg, x, y, width, height, r, f);
    aurore::Box::draw(vg, x, y, width, height, style, ctx);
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
    nvgCircle(vg, cx, cy, radius * 1.9f);
    nvgFillPaint(vg, nvgRadialGradient(vg, cx, cy, 0.0f, radius * 1.9f,
                                       nvgRGBAf(this->color.r, this->color.g, this->color.b, 0.38f),
                                       nvgRGBAf(this->color.r, this->color.g, this->color.b, 0.0f)));
    nvgFill(vg);
    nvgBeginPath(vg);
    nvgCircle(vg, cx, cy, radius * 0.68f);
    nvgFillColor(vg, this->color);
    nvgFill(vg);
}

StatusPill::StatusPill(const std::string& text, NVGcolor dotColor) : aurore::Box(aurore::Axis::ROW) {
    this->setAlignItems(aurore::AlignItems::CENTER);
    this->setJustifyContent(aurore::JustifyContent::CENTER);
    this->setGap(7.0f);
    this->setPadding(0.0f, 12.0f, 0.0f, 10.0f);
    this->setHeight(28.0f);
    this->setCornerRadius(14.0f);
    this->setBackgroundColor(nvgRGBA(255, 255, 255, 12));
    this->setBorderThickness(1.0f);
    this->setBorderColor(nvgRGBA(255, 255, 255, 30));
    this->setFocusable(false);
    this->dot = new Dot(dotColor, 9.0f);
    this->label = makeLabel(text, 12.5f, kInk, true);
    this->addView(this->dot);
    this->addView(this->label);
}

void StatusPill::set(const std::string& text, NVGcolor dotColor) {
    if (this->dot != nullptr) {
        this->dot->setColor(dotColor);
    }
    if (this->label != nullptr) {
        this->label->setText(text);
    }
}

} // namespace alkuone::vk
