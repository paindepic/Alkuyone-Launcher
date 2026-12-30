#pragma once

// Alkuone "Graphite" visual system (v0.5.0): a dark, solid, console-grade
// look inspired by the Epic Games Launcher. Opaque graphite surfaces, crisp
// hairlines, real drop shadows, official Fortnite season key art (cached on
// the SD card), the Fortnite gold used only for primary actions and a small
// set of 60 fps animations driven by one shared frame clock.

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

// Shared animation clock. beginFrame() is called once per run loop iteration;
// every animation uses the same clamped delta time. With reduced motion the
// clock is frozen (delta 0) and helpers snap to their end state instead.
void beginFrame();
float frameTime();
float frameDelta();
bool motionEnabled();

// Global "request in progress" state: status pills and panels pulse softly
// while it is set. busyPulse() is a 0..1 wave (constant 1 with reduced motion).
void setBusy(bool busy);
bool isBusy();
float busyPulse();

// Loads the Fortnite display face (Burbank Big Condensed Bold) shipped in the
// romfs, with fallbacks to the system / Cadran fonts for any missing glyph.
void initDisplayFont();

// Paints the window ground: graphite gradient, the blurred key art of the
// selected lobby, directional scrims, a soft blue light and the Alkuone
// emblem as a watermark. Fully static (no animation).
void paintBackdrop(NVGcontext* vg, float x, float y, float w, float h, int backdropTex, int emblemTex);

// SD-card key art cache: returns the texture of data/images/<key>.bg.jpg
// (0 when the season is not cached yet). Missing seasons are remembered
// until clearMissingKeyart() is called after a download pass. Small 320x180
// images (230,400 B each in RAM) are used by lists and backgrounds; they are
// decoded on first draw, not at startup.
int keyartTexture(const std::string& key);
void clearMissingKeyart();

// Crisp 1600x900 key art (5,760,000 B in RAM): one texture at a time, loaded
// for the Play page hero and freed when another page opens.
int keyartLargeTexture(const std::string& key);
void releaseKeyartLarge();
bool keyartLargeLoaded();

// Texture RAM currently held by the key art caches.
void keyartCacheStats(int& smallCount, long long& smallBytes, long long& largeBytes);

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

// Focus glow tween driven by the shared frame clock (snaps with reduced motion).
struct FocusTween {
    float value = 0.0f;

    float update(bool focused);
};

// Root of the activity: paints the backdrop (or the active season key art),
// then lays out its children.
class Shell : public a::Box {
  public:
    Shell();
    void setBackdrop(const std::string& stem);
    // Full-page season key art behind the content, crossfading between seasons.
    void setKeyartScene(const std::string& key, NVGcolor tint, bool active);
    void tick();
    bool keyartFading() const { return keyartActive_ && keyartFade_ < 1.0f; }
    void finishKeyartFade() { keyartFade_ = 1.0f; }
    void draw(NVGcontext* vg, float x, float y, float width, float height, a::Style style,
              a::FrameContext* ctx) override;

  private:
    int loadBackdropTexture(const std::string& stem);

    std::string backdropStem_ = "alkuone";
    int backdropTex_ = 0;
    int emblemTex_   = 0;
    std::vector<std::pair<std::string, int>> backdropCache_;

    bool keyartActive_ = false;
    std::string keyartKey_;
    int keyartTex_ = 0;
    int keyartPrevTex_ = 0;
    NVGcolor keyartTint_ = kPanel;
    float keyartFade_ = 1.0f;
};

// Opaque left navigation rail with a right hairline.
class Sidebar : public a::Box {
  public:
    Sidebar() : a::Box(a::Axis::COLUMN) {}

    void draw(NVGcontext* vg, float x, float y, float width, float height, a::Style style,
              a::FrameContext* ctx) override;
};

// Solid graphite panel, focusable or not. Optional left accent strip matches
// server cards. Optional season key art background (blurred, darkened,
// faded to black) with a smooth crossfade, hover/focus lift, busy pulse and
// lift when one of its children is focused.
class Panel : public a::Box {
  public:
    explicit Panel(float radius = 10.0f, bool focusable = false, a::Axis axis = a::Axis::ROW);
    void setRadius(float radius) { this->radius = radius; }
    void setAccentStrip(NVGcolor color, bool enabled = true) {
        this->accentColor = color;
        this->hasAccent = enabled;
    }
    void setKeyart(const std::string& key, NVGcolor tint, bool crisp = false);
    const std::string& keyartKey() const { return this->keyartKey_; }
    void setPulse(bool enabled);
    void setLiftOnChildFocus(bool enabled) { this->liftOnChildFocus_ = enabled; }

    void draw(NVGcontext* vg, float x, float y, float width, float height, a::Style style,
              a::FrameContext* ctx) override;

  private:
    float radius;
    bool focusable;
    bool hasAccent = false;
    NVGcolor accentColor = kAccent;
    FocusTween focus;
    FocusTween lift;

    bool pulse_ = false;
    bool liftOnChildFocus_ = false;
    bool crisp_ = false;
    std::string keyartKey_;
    int keyartTex_ = 0;
    int keyartPrevTex_ = 0;
    NVGcolor keyartTint_ = kPanel;
    float keyartFade_ = 1.0f;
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
    void applyColors();

    bool selected = false;
    NVGcolor accent = kAccent;
    a::Label* label = nullptr;
    CadranIcon* icon = nullptr;
    FocusTween focus;
    int focusShown_ = -1;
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

// Small status tag with a dot and a text. Optional busy pulse on the border.
class StatusPill : public a::Box {
  public:
    StatusPill(const std::string& text, NVGcolor dotColor);

    void set(const std::string& text, NVGcolor dotColor);
    void setPulse(bool enabled);
    void draw(NVGcontext* vg, float x, float y, float width, float height, a::Style style,
              a::FrameContext* ctx) override;

  private:
    Dot* dot = nullptr;
    a::Label* label = nullptr;
    NVGcolor dotColor_ = kInkMuted;
    bool pulse_ = false;
};

// Non-blocking activity spinner: a quiet arc in the top bar that turns with
// the shared frame clock and stays static with reduced motion.
class BusySpinner : public a::View {
  public:
    explicit BusySpinner(float size = 22.0f);
    void setBusy(bool enabled);

    void draw(NVGcontext* vg, float x, float y, float width, float height, a::Style style,
              a::FrameContext* ctx) override;

  private:
    bool busy_ = false;
};

} // namespace alkuone::vk
