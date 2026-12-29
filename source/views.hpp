#pragma once

// Alkuone's own Aurore views: the aurora night painted behind every screen,
// the frosted-glass surfaces, the primary/ghost buttons, the navigation rail
// items and the status pills. The "blur" is global: a deep navy ground with
// slow aurora light, and every surface floating over it is a translucent
// tinted glass with a sheen and a hairline border.

#include <aurore.hpp>
#include <aurore/cadran.hpp>

#include <cstdint>
#include <functional>
#include <string>

namespace alkuone::vk {

// Night palette
inline const NVGcolor kInk      = nvgRGB(0xEE, 0xF4, 0xFF);
inline const NVGcolor kInkSoft  = nvgRGB(0xBD, 0xCA, 0xE0);
inline const NVGcolor kInkMuted = nvgRGB(0x8E, 0xA0, 0xBD);
inline const NVGcolor kTeal     = nvgRGB(0x2D, 0xE2, 0xC8);
inline const NVGcolor kIce      = nvgRGB(0x38, 0xBD, 0xF8);
inline const NVGcolor kIris     = nvgRGB(0x7C, 0x5C, 0xFF);
inline const NVGcolor kAmber    = nvgRGB(0xFF, 0xC2, 0x57);
inline const NVGcolor kCoral    = nvgRGB(0xFF, 0x7A, 0x7A);
inline const NVGcolor kNight    = nvgRGB(0x05, 0x08, 0x10);
inline const NVGcolor kOnAccent = nvgRGB(0x05, 0x13, 0x20);

namespace a = aurore;

// The aurora night behind everything. Still when motion is reduced.
void paintAurora(NVGcontext* vg, float x, float y, float w, float h);

// Frosted-glass rounded surface (optional real GPU backdrop blur via Aurore/NanoVG
// nvgBackdropBlur on GL/GLES, graceful translucent glass fallback on deko3d).
void paintGlass(NVGcontext* vg, float x, float y, float w, float h, float radius, float lift = 1.0f,
                bool blurBackdrop = false);

// Aurora focus ring (teal to iris) with its soft halo, amount 0..1.
void paintFocusRing(NVGcontext* vg, float x, float y, float w, float h, float radius, float amount);

// Text helpers: body label and display (Sora bold) label.
a::Label* makeLabel(const std::string& text, float size, NVGcolor color, bool singleLine = false);
a::Label* makeTitle(const std::string& text, float size, NVGcolor color);

// A small rounded tile with a Cadran vector icon in the accent colour.
a::Box* makeIconTile(const char* iconName, NVGcolor accent, float size = 42.0f);

// Focus glow tween (eased, independent of the frame rate).
struct FocusTween {
    float value   = 0.0f;
    uint64_t last = 0;

    float update(bool focused);
};

// Root of the activity: paints the aurora night, then lays out its children.
class Shell : public a::Box {
  public:
    Shell() : a::Box(a::Axis::ROW) {}

    void draw(NVGcontext* vg, float x, float y, float width, float height, a::Style style,
              a::FrameContext* ctx) override;
};

// Left navigation rail painted with the same global frosted-glass / blur surface.
class GlassSidebar : public a::Box {
  public:
    GlassSidebar() : a::Box(a::Axis::COLUMN) {}

    void draw(NVGcontext* vg, float x, float y, float width, float height, a::Style style,
              a::FrameContext* ctx) override;
};

// Frosted glass card, focusable or not. Optional left accent bar matches CoreV2 server cards.
class GlassCard : public a::Box {
  public:
    explicit GlassCard(float radius = 16.0f, bool focusable = false,
                       a::Axis axis = a::Axis::ROW, bool blurBackdrop = false);
    void setRadius(float radius) { this->radius = radius; }
    void setBlurBackdrop(bool enabled) { this->blurBackdrop = enabled; }
    void setAccentStrip(NVGcolor color, bool enabled = true) {
        this->accentColor = color;
        this->hasAccent = enabled;
    }

    void draw(NVGcontext* vg, float x, float y, float width, float height, a::Style style,
              a::FrameContext* ctx) override;

  private:
    float radius;
    bool focusable;
    bool blurBackdrop;
    bool hasAccent = false;
    NVGcolor accentColor = kTeal;
    FocusTween focus;
};

// Image painted inside a clean rounded rectangle with an optional aurora ring
// (profile avatars, logo tiles, thumbnails). The rounded path and a thin inner
// edge hide any square/white texture corner.
class RoundedImage : public a::Image {
  public:
    RoundedImage() = default;
    void setRing(NVGcolor start, NVGcolor end, float thickness = 2.0f) {
        this->ringEnabled = true;
        this->ringStart = start;
        this->ringEnd = end;
        this->ringThickness = thickness;
    }

    void draw(NVGcontext* vg, float x, float y, float width, float height, a::Style style,
              a::FrameContext* ctx) override;

  private:
    bool ringEnabled = false;
    NVGcolor ringStart = kTeal;
    NVGcolor ringEnd = kIris;
    float ringThickness = 2.0f;
};

// Button in the aurora style: PRIMARY (bright teal-ice-iris gradient, dark
// text) or GHOST (translucent glass, light text).
class AuroraButton : public a::Box {
  public:
    AuroraButton(const std::string& text, bool primary, const char* icon = nullptr,
                 float height = 0.0f);

    void setText(const std::string& text);
    void setIcon(const char* iconName);
    void setPrimary(bool value);
    std::string text();
    void draw(NVGcontext* vg, float x, float y, float width, float height, a::Style style,
              a::FrameContext* ctx) override;

  private:
    bool primary;
    float radius;
    a::Label* label = nullptr;
    CadranIcon* icon = nullptr;
    FocusTween focus;
};

// Item of the left navigation rail.
class NavItem : public a::Box {
  public:
    NavItem(const char* iconName, const std::string& text, std::function<void()> onClick);

    void setSelected(bool selected);
    void draw(NVGcontext* vg, float x, float y, float width, float height, a::Style style,
              a::FrameContext* ctx) override;

  private:
    bool selected = false;
    a::Label* label = nullptr;
    CadranIcon* icon = nullptr;
    FocusTween focus;
};

// A small glowing status dot.
class Dot : public a::View {
  public:
    explicit Dot(NVGcolor color, float size = 9.0f);
    void setColor(NVGcolor color) { this->color = color; }

    void draw(NVGcontext* vg, float x, float y, float width, float height, a::Style style,
              a::FrameContext* ctx) override;

  private:
    NVGcolor color;
};

// Glass pill with a status dot and a text.
class StatusPill : public a::Box {
  public:
    StatusPill(const std::string& text, NVGcolor dotColor);

    void set(const std::string& text, NVGcolor dotColor);

  private:
    Dot* dot = nullptr;
    a::Label* label = nullptr;
};

} // namespace alkuone::vk
