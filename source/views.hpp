#pragma once

// Alkuone "Graphite" visual system (v0.2.3): a dark, solid, console-grade
// look inspired by the Epic Games Launcher. Opaque graphite surfaces, crisp
// hairlines, real drop shadows, a blurred key-art backdrop and the Fortnite
// gold used only for primary actions. No glassmorphism, no gradient text,
// no rainbow accents.

#include <aurore.hpp>
#include <aurore/cadran.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace alkuone::vk {

// Graphite palette
inline const NVGcolor kBase      = nvgRGB(0x0A, 0x0E, 0x14);
inline const NVGcolor kRail      = nvgRGB(0x0C, 0x11, 0x18);
inline const NVGcolor kPanel     = nvgRGB(0x13, 0x1B, 0x26);
inline const NVGcolor kPanelHi   = nvgRGB(0x1A, 0x24, 0x33);
inline const NVGcolor kLine      = nvgRGB(0x2A, 0x3A, 0x50);
inline const NVGcolor kLineSoft  = nvgRGB(0x1E, 0x2B, 0x3C);

inline const NVGcolor kInk       = nvgRGB(0xF2, 0xF6, 0xFB);
inline const NVGcolor kInkSoft   = nvgRGB(0xC3, 0xCD, 0xDB);
inline const NVGcolor kInkMuted  = nvgRGB(0x8E, 0x9D, 0xB2);

inline const NVGcolor kAccent    = nvgRGB(0x3E, 0x8E, 0xFF);
inline const NVGcolor kIce       = nvgRGB(0x4C, 0x9A, 0xFF);
inline const NVGcolor kTeal      = nvgRGB(0x3D, 0xD6, 0x8C);
inline const NVGcolor kIris      = nvgRGB(0x6E, 0x8B, 0xD6);
inline const NVGcolor kViolet    = nvgRGB(0x9B, 0x8C, 0xFF);
inline const NVGcolor kShop      = nvgRGB(0xFF, 0x9A, 0x5C);
inline const NVGcolor kGold      = nvgRGB(0xFF, 0xD4, 0x3B);
inline const NVGcolor kGoldHi    = nvgRGB(0xFF, 0xE2, 0x7A);
inline const NVGcolor kAmber     = nvgRGB(0xF0, 0xB0, 0x3C);
inline const NVGcolor kCoral     = nvgRGB(0xF0, 0x6A, 0x6A);
inline const NVGcolor kNight     = nvgRGB(0x07, 0x0A, 0x10);
inline const NVGcolor kOnAccent  = nvgRGB(0x0B, 0x0F, 0x14);

namespace a = aurore;

// Loads the Fortnite display face (Burbank Big Condensed Bold) shipped in the
// romfs, with fallbacks to the system / Cadran fonts for any missing glyph.
void initDisplayFont();

// Paints the window ground: graphite gradient, the blurred key art of the
// selected lobby, directional scrims, a soft blue light and the Alkuone
// emblem as a watermark. Fully static (no animation).
void paintBackdrop(NVGcontext* vg, float x, float y, float w, float h, int backdropTex, int emblemTex);

// Solid panel with a soft drop shadow, a hairline border and optional focus state.
void paintPanel(NVGcontext* vg, float x, float y, float w, float h, float radius, float focus);

// Crisp keyboard/controller focus ring: white core + soft blue halo.
void paintFocusRing(NVGcontext* vg, float x, float y, float w, float h, float radius, float amount);

// Text helpers: body label, Sora display title, Fortnite (Burbank) display, kicker.
a::Label* makeLabel(const std::string& text, float size, NVGcolor color, bool singleLine = false);
a::Label* makeTitle(const std::string& text, float size, NVGcolor color);
a::Label* makeDisplay(const std::string& text, float size, NVGcolor color);
a::Label* makeKicker(const std::string& text, NVGcolor color = kInkMuted);

// A small rounded tile with a Cadran vector icon in the accent colour.
a::Box* makeIconTile(const char* iconName, NVGcolor accent, float size = 40.0f);

// Focus glow tween (eased, independent of the frame rate).
struct FocusTween {
    float value   = 0.0f;
    uint64_t last = 0;

    float update(bool focused);
};

// Root of the activity: paints the backdrop, then lays out its children.
class Shell : public a::Box {
  public:
    Shell();
    void setBackdrop(const std::string& stem);
    void draw(NVGcontext* vg, float x, float y, float width, float height, a::Style style,
              a::FrameContext* ctx) override;

  private:
    int loadBackdropTexture(const std::string& stem);

    std::string backdropStem_ = "alkuone";
    int backdropTex_ = 0;
    int emblemTex_   = 0;
    std::vector<std::pair<std::string, int>> backdropCache_;
};

// Opaque left navigation rail with a right hairline.
class Sidebar : public a::Box {
  public:
    Sidebar() : a::Box(a::Axis::COLUMN) {}

    void draw(NVGcontext* vg, float x, float y, float width, float height, a::Style style,
              a::FrameContext* ctx) override;
};

// Solid graphite panel, focusable or not. Optional left accent strip matches
// server cards.
class Panel : public a::Box {
  public:
    explicit Panel(float radius = 10.0f, bool focusable = false, a::Axis axis = a::Axis::ROW);
    void setRadius(float radius) { this->radius = radius; }
    void setAccentStrip(NVGcolor color, bool enabled = true) {
        this->accentColor = color;
        this->hasAccent = enabled;
    }

    void draw(NVGcontext* vg, float x, float y, float width, float height, a::Style style,
              a::FrameContext* ctx) override;

  private:
    float radius;
    bool focusable;
    bool hasAccent = false;
    NVGcolor accentColor = kAccent;
    FocusTween focus;
};

// Image painted inside a clean rounded rectangle with an optional ring
// (profile avatars, logo tiles, thumbnails).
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
    NVGcolor ringStart = kAccent;
    NVGcolor ringEnd = kAccent;
    float ringThickness = 2.0f;
};

// Button: PRIMARY = Fortnite gold, dark ink label in the Burbank display face;
// GHOST = solid graphite with a hairline border. setPrimary() switches the
// look without rebuilding (mode switch, tabs, version picker).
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
    NavItem(const char* iconName, const std::string& text, std::function<void()> onClick,
            NVGcolor accent = kAccent);

    void setSelected(bool selected);
    void draw(NVGcontext* vg, float x, float y, float width, float height, a::Style style,
              a::FrameContext* ctx) override;

  private:
    bool selected = false;
    NVGcolor accent = kAccent;
    a::Label* label = nullptr;
    CadranIcon* icon = nullptr;
    FocusTween focus;
};

// A small status dot.
class Dot : public a::View {
  public:
    explicit Dot(NVGcolor color, float size = 8.0f);
    void setColor(NVGcolor color) { this->color = color; }

    void draw(NVGcontext* vg, float x, float y, float width, float height, a::Style style,
              a::FrameContext* ctx) override;

  private:
    NVGcolor color;
};

// Small status tag with a dot and a text.
class StatusPill : public a::Box {
  public:
    StatusPill(const std::string& text, NVGcolor dotColor);

    void set(const std::string& text, NVGcolor dotColor);

  private:
    Dot* dot = nullptr;
    a::Label* label = nullptr;
};

} // namespace alkuone::vk
