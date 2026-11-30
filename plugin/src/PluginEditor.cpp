// Corridor Leveler - plugin window.
// SPDX-License-Identifier: AGPL-3.0-or-later
//
// One dark surface in an analyzer style. Resizing the window never scales the text: the graph takes the
// extra room, and its dB scale adds figures when there is height for them.
//
//   top bar      wordmark (About), preset, A / B, undo, redo, the live status sentence, bypass
//   graph        the input and output level over the last 10 s, with the Target, Threshold and Ceiling
//                lines (drag them), a red gain line along the top, and the two meters with one dB scale
//                at the right edge
//   dial row     on the lower part of the graph: Threshold, Response, Ride / Hold, Target, Range, Ceiling,
//                and the small Rise, Fall and Trim sliders under them
//   bottom bar   return to 0 dB in silence, target RMS / peak, the output, gain and latency, the size menu
//
// Compact (under 460 px of height): no graph; horizontal gain, input and output meters under the dials.
// Gold marks values and anything switched on; the graph is grey with a red gain line and a green target.
// Text is Inter with its tabular figures on by default, so live numbers hold still while they update.
// In Hold mode an analysis panel (166 px) opens under the window.
#include "PluginEditor.h"

#include "BinaryData.h"
#include "Updates.h"

#include <cmath>
#include <vector>

using namespace juce;

namespace {

constexpr float kPi = MathConstants<float>::pi;
constexpr int kHist = 500;          // 10 s at 20 ms per entry
constexpr int kWaveEntries = 300;   // 6 s in the analysis panel

// ---------------------------------------------------------------- geometry
// One surface, laid out again (never scaled) at every size, so the text keeps one size:
//   top bar      52 px
//   graph        everything between the bars: the level plot, 0 to -80 dB, with the In meter at the left
//                edge and the Out meter and one dB scale at the right
//   dial row     sits on the lower part of the graph (the graph runs on behind it): five dials, the
//                Ride / Hold pill, and under them the small Rise, Fall and Trim sliders
//   bottom bar   28 px: settings and readouts as "label: value", and the window-size menu
// Below kCompactBelow px of height there is no graph: the dial row sits under the top bar and horizontal
// In, Out and Gain meters run under it.
constexpr float kTopBar = 52.f, kBottomBar = 28.f;
constexpr float kDialRowH = 176.f;  // dials (138) and the small sliders under them (38)
constexpr int kCompactBelow = 460, kCompactH = 356;
constexpr float kDbRange = 80.f;
constexpr float kBarW = 6.f, kBarGap = 2.f;
struct Geo {
    float w = 1120.f, h = 630.f;
    bool compact = false;
    Rectangle<float> bar, dials, meterBand;
    float px0 = 0, px1 = 0;   // plot, left to right
    float gt = 0, gb = 0;     // level plot, 0 to -80 dB
    float lt = 0, lb = 0;     // (no gain band now; kept at the top bar's edge)
    float inBarX = 0, outBarX = 0;
    void layout(float width, float height) {
        w = width; h = height;
        compact = h < float(kCompactBelow);
        bar = {0.f, h - kBottomBar, w, kBottomBar};
        const float pair = kBarW * 2.f + kBarGap;
        inBarX = 14.f;                 // In at the left edge, Out at the right, with the one dB scale beside it
        outBarX = w - 14.f - pair;
        px0 = inBarX + pair + 12.f; px1 = outBarX - 46.f;
        if (compact) {
            dials = {16.f, kTopBar + 10.f, w - 32.f, kDialRowH};
            meterBand = {16.f, dials.getBottom() + 4.f, w - 32.f, bar.getY() - dials.getBottom() - 12.f};
            lt = lb = gt = gb = 0.f;
        } else {
            meterBand = {};
            lt = lb = kTopBar;
            gt = kTopBar + 44.f; gb = bar.getY() - 14.f;
            dials = {px0 + 4.f, bar.getY() - 6.f - kDialRowH, px1 - px0 - 4.f, kDialRowH};
        }
    }
    float yOf(float v) const { return gt + jlimit(0.f, kDbRange, -v) / kDbRange * (gb - gt); }
    float vOf(float y) const { return -jlimit(0.f, kDbRange, (y - gt) / (gb - gt) * kDbRange); }
    // the dB step for the scale and grid: as fine as the height allows, with figures at least 30 px apart
    int dbStep() const { for (int st : {5, 10, 20}) if (float(st) / kDbRange * (gb - gt) >= 30.f) return st; return 20; }
};

// ---------------------------------------------------------------- palette (the window is always dark)
struct Pal {
    bool dark;
    Colour ground, surface, raised, hover, rule, control;
    Colour text, secondary, muted;
    Colour accent, positive, negative, warning;
    Colour inLine, grid, track, shade;
};
// True-black flat, for a monitor: a cool near-black ground under the top and bottom bars, the graph one
// lightness step above it, dial discs a step above that; no rules, borders or shadows between them. One data hue,
// gold, on the screen's main data (the output, the Target with its corridor and dial, "From target" when on target);
// it never touches buttons, tabs or switches: a selection is marked by its label going white, and the one
// primary button is an inverted white pill. Red is only for the ceiling, clipping and bypass. Greys: #b4b4b8
// for secondary text, #949498 for meta, both at 4.5:1 or better on every surface.
const Pal kDark{true,
                Colour(0xff0d0e10), Colour(0xff16171a), Colour(0xff222327), Colour(0xff2b2c31), Colour(0xff1f2024), Colour(0xff3a3b41),
                Colour(0xfff4f4f6), Colour(0xffb4b4b8), Colour(0xff949498),
                Colour(0xffffc21a), Colour(0xffb9bbc1), Colour(0xffff4d5e), Colour(0xffff8a3d),
                Colour(0xff6e7076), Colour(0xff222327), Colour(0xff0a0b0c), Colour(0x00000000)};
const Colour kKnobRim(0xff3e3f46), kFrame(0xff2a2b30);
const Colour kValueArc(0xffdcdde1);
const Colour kCurve(0xff9cc23a);  // the transfer curve, in the analyzer's green  // a dial's value arc and pointer: light, not a hue
// the graph: grey input, gold output, a light gain line; the Target and its corridor in the same gold
const Colour kOutLine(0xffffc21a), kGainLine(0xffc9cacf), kTargetLine(0xffffc21a), kThrLine(0xff9a9ba1);
// The meters keep their own colours: green, yellow in the last 6 dB under the ceiling, red past it, each with a
// glossy finish (a light sheen across the bar fading to a slight shade on the far side). The gloss is the one
// gradient in the window.
const Colour kMeterSafe(0xff6fd14a), kNearCeiling(0xffffd23f);
// a glossy finish over a filled meter segment: horizontal bars shade top to bottom, vertical ones left to right
void meterGloss(Graphics& g, Rectangle<float> r, bool vertical) {
    if (r.isEmpty()) return;
    ColourGradient gl = vertical ? ColourGradient(Colours::white.withAlpha(0.55f), r.getX(), 0.f, Colours::black.withAlpha(0.22f), r.getRight(), 0.f, false)
                                 : ColourGradient(Colours::white.withAlpha(0.55f), 0.f, r.getY(), Colours::black.withAlpha(0.22f), 0.f, r.getBottom(), false);
    gl.addColour(0.35, Colours::white.withAlpha(0.12f));
    gl.addColour(0.55, Colours::white.withAlpha(0.f));
    g.setGradientFill(gl); g.fillRect(r);
}
const Colour kTopFill(0xff0d0e10), kBarFill(0xff0d0e10);

// ---------------------------------------------------------------- type: Inter Tabular, Regular and SemiBold
// Mostly regular weight; SemiBold for names, titles and the chosen option.
struct FontSet {
    Typeface::Ptr sans, sansSemi;
    FontSet() {
        sans = Typeface::createSystemTypefaceFor(CorridorFonts::InterTabularRegular_ttf, size_t(CorridorFonts::InterTabularRegular_ttfSize));
        sansSemi = Typeface::createSystemTypefaceFor(CorridorFonts::InterTabularSemiBold_ttf, size_t(CorridorFonts::InterTabularSemiBold_ttfSize));
    }
};
// The window holds one FontSet for its lifetime; this borrows it (or makes it, outside a window).
FontSet& fonts() { SharedResourcePointer<FontSet> p; return *p; }
Font face(Typeface::Ptr t, float px) { return t != nullptr ? Font(FontOptions(t).withPointHeight(px)) : Font(FontOptions().withPointHeight(px)); }
Font text(float px, bool semi = false) { return face(semi ? fonts().sansSemi : fonts().sans, px); }
Font num(float px, bool semi = false) { return face(semi ? fonts().sansSemi : fonts().sans, px); }  // figures: the same face, tabular
float widthOf(const Font& f, const String& s) { return GlyphArrangement::getStringWidth(f, s); }

// Splits "400 ms" into the figure "400" and the unit " ms", so the unit can be set smaller and in grey.
std::pair<String, String> splitFigure(const String& s) {
    const String numChars = String(CharPointer_UTF8("0123456789.+\xe2\x88\x92\xc2\xb1-"));
    int i = 0;
    while (i < s.length() && numChars.containsChar(s[i])) ++i;
    return {s.substring(0, i), s.substring(i)};
}
// draws a figure (mono, ink) followed by its unit (text face, grey), aligned as one string
void drawFigure(Graphics& g, const String& s, Rectangle<float> r, Justification j, float px, Colour ink, Colour unitCol) {
    const auto [fig, unit] = splitFigure(s);
    const Font ff = num(px), uf = text(px >= 12.f ? 11.5f : 10.f);
    const float fw = widthOf(ff, fig), uw = widthOf(uf, unit), total = fw + uw;
    float x = j.testFlags(Justification::horizontallyCentred) ? r.getCentreX() - total * 0.5f
            : j.testFlags(Justification::right) ? r.getRight() - total : r.getX();
    g.setFont(ff); g.setColour(ink);
    g.drawText(fig, Rectangle<float>(x, r.getY(), fw + 2.f, r.getHeight()), Justification::centredLeft);
    g.setFont(uf); g.setColour(unitCol);
    g.drawText(unit, Rectangle<float>(x + fw, r.getY(), uw + 2.f, r.getHeight()), Justification::centredLeft);
}

String fmtDb(float v, int dec = 1, bool sign = false) {
    String s = String(std::abs(v), dec);
    const bool zero = s == String(0.0, dec);
    if (v < 0 && !zero) return String(CharPointer_UTF8("\xe2\x88\x92")) + s;  // a real minus sign
    if (sign && v > 0 && !zero) return "+" + s;
    return s;
}
const String kPlusMinus = String(CharPointer_UTF8("\xc2\xb1"));
const String kDot = String(CharPointer_UTF8(" \xc2\xb7 "));
const String kDash = String(CharPointer_UTF8("\xe2\x80\x94"));  // a missing value
const String kMinusInf = String(CharPointer_UTF8("\xe2\x88\x92\xe2\x88\x9e"));  // a silent peak meter
constexpr float kSilent = -90.f;                                // below this a level reads as no signal

bool peakMode(CorridorAudioProcessor& p) { return p.state().getRawParameterValue(ids::detect)->load() > 0.5f; }
String levelUnit(CorridorAudioProcessor& p) { return peakMode(p) ? " dBFS peak" : " dB RMS"; }
String speedWord(double ms) { return ms < 50 ? "Very fast" : ms < 200 ? "Fast" : ms < 900 ? "Medium" : "Slow"; }

void card(Graphics& g, const Pal& c, Rectangle<float> r) {
    g.setColour(c.surface); g.fillRoundedRectangle(r, 6.f);
    if (!c.dark) { g.setColour(c.rule); g.drawRoundedRectangle(r.reduced(0.5f), 6.f, 1.f); }
}
// a floating panel (menu, popover, dialog): flat, with a 1 px edge
void floating(Graphics& g, const Pal& c, Rectangle<float> r) {
    Path p; p.addRoundedRectangle(r, 6.f);
    g.setColour(c.dark ? c.raised : c.surface); g.fillPath(p);
    g.setColour(c.dark ? c.control.withAlpha(0.6f) : c.rule); g.strokePath(p, PathStrokeType(1.f));
}
// a reference line's mark, scaled down, so a dial's swatch is the line it moves
void lineMark(Graphics& g, Line<float> l, Colour col, bool dashed, float w) {
    g.setColour(col);
    if (!dashed) { g.drawLine(l, w); return; }
    const float dashes[] = {4.f, 3.f};
    g.drawDashedLine(l, dashes, 2, w);
}

// ---------------------------------------------------------------- icons (outline, 1.5 px)
void drawIcon(Graphics& g, const String& name, Rectangle<float> a, Colour col, bool dark = true) {
    const float s = jmin(a.getWidth(), a.getHeight());
    const auto b = a.withSizeKeepingCentre(s, s);
    const float cx = b.getCentreX(), cy = b.getCentreY(), x = b.getX(), y = b.getY();
    const PathStrokeType st(1.5f, PathStrokeType::curved, PathStrokeType::rounded);
    g.setColour(col);
    Path p;
    if (name == "ear") {  // headphones: a band over two cups
        p.addCentredArc(cx, cy + s * 0.08f, s * 0.36f, s * 0.36f, 0.f, -kPi * 0.62f, kPi * 0.62f, true);
        g.strokePath(p, st);
        g.fillRoundedRectangle(cx - s * 0.42f, cy + s * 0.02f, s * 0.2f, s * 0.34f, s * 0.06f);
        g.fillRoundedRectangle(cx + s * 0.22f, cy + s * 0.02f, s * 0.2f, s * 0.34f, s * 0.06f);
    } else if (name == "resize") {
        p.startNewSubPath(x + s * 0.18f, y + s * 0.82f); p.lineTo(x + s * 0.82f, y + s * 0.18f);
        p.startNewSubPath(x + s * 0.5f, y + s * 0.18f); p.lineTo(x + s * 0.82f, y + s * 0.18f); p.lineTo(x + s * 0.82f, y + s * 0.5f);
        p.startNewSubPath(x + s * 0.18f, y + s * 0.5f); p.lineTo(x + s * 0.18f, y + s * 0.82f); p.lineTo(x + s * 0.5f, y + s * 0.82f);
        g.strokePath(p, st);
    } else if (name == "power") {
        p.addCentredArc(cx, cy + s * 0.05f, s * 0.36f, s * 0.36f, 0.f, 0.7f, 2.f * kPi - 0.7f, true);
        p.startNewSubPath(cx, y + s * 0.06f); p.lineTo(cx, cy);
        g.strokePath(p, st);
    } else if (name == "theme") {
        if (dark) {  // moon
            Path m; m.addEllipse(cx - s * 0.36f, cy - s * 0.36f, s * 0.72f, s * 0.72f);
            m.addEllipse(cx - s * 0.08f, cy - s * 0.58f, s * 0.68f, s * 0.68f);
            m.setUsingNonZeroWinding(false);
            Graphics::ScopedSaveState ss(g);
            Path clip; clip.addEllipse(cx - s * 0.36f, cy - s * 0.36f, s * 0.72f, s * 0.72f);
            g.reduceClipRegion(clip);
            g.fillPath(m);
        } else {     // sun
            p.addEllipse(cx - s * 0.18f, cy - s * 0.18f, s * 0.36f, s * 0.36f);
            for (int k = 0; k < 8; ++k) {
                const float an = float(k) * kPi / 4.f;
                p.startNewSubPath(cx + std::cos(an) * s * 0.32f, cy + std::sin(an) * s * 0.32f);
                p.lineTo(cx + std::cos(an) * s * 0.46f, cy + std::sin(an) * s * 0.46f);
            }
            g.strokePath(p, st);
        }
    } else if (name == "undo" || name == "redo") {  // a hooked arrow: undo points back, redo forward
        const float d = name == "undo" ? -1.f : 1.f;
        p.startNewSubPath(cx - d * s * 0.3f, cy + s * 0.3f);
        p.quadraticTo(cx - d * s * 0.3f, cy - s * 0.24f, cx + d * s * 0.3f, cy - s * 0.24f);
        p.startNewSubPath(cx + d * s * 0.08f, cy - s * 0.46f); p.lineTo(cx + d * s * 0.3f, cy - s * 0.24f); p.lineTo(cx + d * s * 0.08f, cy - s * 0.02f);
        g.strokePath(p, st);
    } else if (name == "chevron-down" || name == "chevron-up") {
        const float d = name == "chevron-down" ? 1.f : -1.f;
        p.startNewSubPath(cx - s * 0.25f, cy - d * s * 0.12f); p.lineTo(cx, cy + d * s * 0.12f); p.lineTo(cx + s * 0.25f, cy - d * s * 0.12f);
        g.strokePath(p, st);
    } else if (name == "download") {
        p.startNewSubPath(cx, y + s * 0.1f); p.lineTo(cx, y + s * 0.62f);
        p.startNewSubPath(cx - s * 0.24f, y + s * 0.4f); p.lineTo(cx, y + s * 0.64f); p.lineTo(cx + s * 0.24f, y + s * 0.4f);
        p.startNewSubPath(x + s * 0.14f, y + s * 0.76f); p.lineTo(x + s * 0.14f, y + s * 0.9f); p.lineTo(x + s * 0.86f, y + s * 0.9f); p.lineTo(x + s * 0.86f, y + s * 0.76f);
        g.strokePath(p, st);
    } else if (name == "close") {
        p.startNewSubPath(x + s * 0.28f, y + s * 0.28f); p.lineTo(x + s * 0.72f, y + s * 0.72f);
        p.startNewSubPath(x + s * 0.72f, y + s * 0.28f); p.lineTo(x + s * 0.28f, y + s * 0.72f);
        g.strokePath(p, st);
    }
}

// The mark: a level held between two walls, the corridor. The walls in ink, the level in the accent.
void drawMark(Graphics& g, Rectangle<float> a, const Pal& c) {
    const float s = jmin(a.getWidth(), a.getHeight());
    const auto b = a.withSizeKeepingCentre(s, s);
    const float x = b.getX(), y = b.getY(), cy = b.getCentreY();
    g.setColour(c.text);
    g.fillRect(x, y + s * 0.06f, s, s * 0.12f);
    g.fillRect(x, y + s * 0.82f, s, s * 0.12f);
    Path p;
    for (int k = 0; k <= 30; ++k) {
        const float t = float(k) / 30.f, env = 1.f - t * 0.72f;
        const float px = x + s * t, py = cy - std::sin(t * 4.f * kPi) * s * 0.2f * env;
        if (k == 0) p.startNewSubPath(px, py); else p.lineTo(px, py);
    }
    g.setColour(c.accent);
    g.strokePath(p, PathStrokeType(jmax(1.5f, s * 0.09f), PathStrokeType::curved, PathStrokeType::rounded));
}

// ---------------------------------------------------------------- look and feel
class Look : public LookAndFeel_V4 {
public:
    const Pal* pal = &kDark;
    const Pal& p() const { return *pal; }

    // every font JUCE makes for us (tooltips, menus, editors) uses the interface typeface too
    Typeface::Ptr getTypefaceForFont(const Font& f) override { return f.isBold() ? fonts().sansSemi : fonts().sans; }

    void apply() {
        const Pal& c = p();
        setColour(Label::textColourId, c.text);
        setColour(Label::textWhenEditingColourId, c.text);
        setColour(Label::backgroundWhenEditingColourId, c.raised);
        setColour(Label::outlineWhenEditingColourId, c.text);
        setColour(TextEditor::textColourId, c.text);
        setColour(TextEditor::backgroundColourId, c.raised);
        setColour(TextEditor::outlineColourId, c.control);
        setColour(TextEditor::highlightColourId, c.text.withAlpha(0.25f));
        setColour(TextEditor::focusedOutlineColourId, c.text);
        setColour(CaretComponent::caretColourId, c.text);
        setColour(TooltipWindow::backgroundColourId, c.dark ? c.raised : c.surface);
        setColour(TooltipWindow::textColourId, c.text);
        setColour(TooltipWindow::outlineColourId, c.control);
        setColour(PopupMenu::backgroundColourId, c.dark ? c.raised : c.surface);
        setColour(PopupMenu::textColourId, c.text);
        setColour(PopupMenu::highlightedBackgroundColourId, c.hover);
        setColour(PopupMenu::highlightedTextColourId, c.text);
        setColour(PopupMenu::headerTextColourId, c.muted);
        setColour(HyperlinkButton::textColourId, c.text);
    }

    // the colour and the dash of the line a dial moves
    Colour roleColour(const String& role) const {
        const Pal& c = p();
        return role == "data" ? c.accent : role == "thr" ? kThrLine : role == "ceil" ? c.negative : c.muted;
    }

    // A dial as Pro-C draws one: a disc lit from above (lighter at the top, darker below, with a faint domed sheen),
    // a bevelled rim, a dark ring round it and a soft shadow under it, so it has weight. The value is a gold arc
    // just inside the rim and a gold dot is the pointer. The
    // value is a light arc just inside the rim (no track behind it) and a dot near the edge is the pointer;
    // the Target's arc and dot are gold, the screen's one data hue. Threshold and Target add a thin grey outer arc for the live level (the input on Threshold,
    // the output on Target). Keyboard focus brightens the disc's own rim.
    void drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s) override {
        const Pal& c = p();
        const float cx = float(x) + float(w) * 0.5f, cy = float(y) + float(h) * 0.5f;
        const float r = float(jmin(w, h)) * 0.5f - 9.f;  // the disc
        const float ang = a0 + pos * (a1 - a0);
        const String role = s.getProperties().getWithDefault("role", "");
        const bool hot = s.isMouseOverOrDragging(), focus = s.hasKeyboardFocus(false);
        Path disc; disc.addEllipse(cx - r, cy - r, r * 2.f, r * 2.f);
        // depth: a soft shadow under the dial, offset down
        DropShadow(Colours::black.withAlpha(0.8f), 14, {0, 5}).drawForPath(g, disc);
        auto arc = [&](float rad, float from, float to, float thick, const FillType& fill) {
            Path a; a.addCentredArc(cx, cy, rad, rad, 0.f, from, to, true);
            g.setFillType(fill); g.strokePath(a, PathStrokeType(thick, PathStrokeType::curved, PathStrokeType::butt));
        };
        // the live level, as a thin outer arc: on Threshold the input in green running to yellow, on Target grey
        const var live = s.getProperties()["live"];
        if (!live.isVoid()) {
            const double lv = double(live);
            if (lv > s.getMinimum()) {
                const float la = a0 + float(s.valueToProportionOfLength(jmin(lv, s.getMaximum()))) * (a1 - a0);
                if (role == "thr") {
                    ColourGradient gy(kCurve, cx - r, cy + r, Colour(0xffff9a2e), cx + r, cy + r, false);
                    gy.addColour(0.5, Colour(0xffffc21a));
                    arc(r + 5.5f, a0, la, 3.f, FillType(gy));
                } else {
                    arc(r + 5.5f, a0, la, 2.f, FillType(c.secondary));
                }
            }
        }
        // a dark ring round the disc, then the disc itself, lit from above: lighter at the top, darker below
        g.setColour(Colour(0xff08090a)); g.fillEllipse(cx - r - 1.5f, cy - r - 1.5f, (r + 1.5f) * 2.f, (r + 1.5f) * 2.f);
        {
            ColourGradient face(Colour(hot ? 0xff3e3f46 : 0xff36373d), cx, cy - r, Colour(hot ? 0xff222328 : 0xff1c1d21), cx, cy + r, false);
            g.setGradientFill(face); g.fillPath(disc);
            // a soft sheen in the upper half, like a slightly domed cap
            ColourGradient sheen(Colours::white.withAlpha(0.07f), cx, cy - r * 0.55f, Colours::white.withAlpha(0.f), cx, cy + r * 0.2f, false);
            g.setGradientFill(sheen); g.fillEllipse(cx - r * 0.86f, cy - r * 0.92f, r * 1.72f, r * 1.3f);
        }
        {   // the bevel: the rim catches the light at the top and falls into shade underneath
            ColourGradient bevel(Colours::white.withAlpha(focus ? 0.7f : hot ? 0.34f : 0.24f), cx, cy - r, Colours::black.withAlpha(0.5f), cx, cy + r, false);
            g.setGradientFill(bevel);
            g.drawEllipse(cx - r + 0.75f, cy - r + 0.75f, (r - 0.75f) * 2.f, (r - 0.75f) * 2.f, focus ? 2.f : 1.3f);
        }
        // the value: a gold arc just inside the rim, and a gold dot for the pointer
        if (pos > 0.003f) arc(r - 4.5f, a0, ang, 3.5f, FillType(c.accent));
        const float pr = r - 11.f, d = jmax(5.f, r * 0.15f);
        g.setColour(c.accent);
        g.fillEllipse(cx + std::sin(ang) * pr - d * 0.5f, cy - std::cos(ang) * pr - d * 0.5f, d, d);
    }

    // the thin sliders; with the "arc" property, the small curved sliders under the dials (Rise, Fall, Trim):
    // a thin grey arc with the value as a thicker gold stretch along it
    void drawLinearSlider(Graphics& g, int x, int y, int w, int h, float pos, float, float, Slider::SliderStyle, Slider& s) override {
        const Pal& c = p();
        if (bool(s.getProperties().getWithDefault("arc", false))) {
            const float x0 = float(x) + 4.f, x1 = float(x + w) - 4.f, base = float(y) + float(h) * 0.5f + 4.f, sag = 6.f;
            auto pt = [&](float t) { return Point<float>(x0 + (x1 - x0) * t, base - sag * 4.f * t * (1.f - t)); };
            Path track; track.startNewSubPath(pt(0.f));
            for (int k = 1; k <= 24; ++k) track.lineTo(pt(float(k) / 24.f));
            g.setColour(s.isMouseOverOrDragging() ? c.control.brighter(0.3f) : c.control);
            g.strokePath(track, PathStrokeType(1.f));
            const float t1 = jlimit(0.f, 1.f, (pos - x0) / (x1 - x0));
            const bool bipolar = bool(s.getProperties().getWithDefault("bipolar", false));
            const float ta = bipolar ? jmin(0.5f, t1) : 0.f, tb = bipolar ? jmax(0.5f, t1) : t1;
            if (tb - ta > 0.004f) {
                Path val; val.startNewSubPath(pt(ta));
                for (int k = 1; k <= 24; ++k) val.lineTo(pt(ta + (tb - ta) * float(k) / 24.f));
                g.setColour(c.accent); g.strokePath(val, PathStrokeType(3.f, PathStrokeType::curved, PathStrokeType::butt));
            }
            g.setColour(c.accent); const auto d = pt(t1); g.fillEllipse(d.x - 2.f, d.y - 2.f, 4.f, 4.f);
            if (s.hasKeyboardFocus(false)) { g.setColour(c.text); g.drawRoundedRectangle(s.getLocalBounds().toFloat().reduced(1.f), 3.f, 1.f); }
            return;
        }
        const float cy = std::round(float(y) + float(h) * 0.5f), x0 = float(x) + 6.f, x1 = float(x + w) - 6.f;
        const float px = jlimit(x0, x1, pos);
        g.setColour(c.track); g.fillRect(x0, cy - 1.f, x1 - x0, 2.f);
        g.setColour(kValueArc); g.fillRect(x0, cy - 1.f, px - x0, 2.f);
        const float tr = s.isMouseOverOrDragging() ? 7.f : 6.f;
        g.setColour(c.raised); g.fillEllipse(px - tr, cy - tr, tr * 2.f, tr * 2.f);
        g.setColour(s.isMouseOverOrDragging() ? c.secondary : kKnobRim); g.drawEllipse(px - tr + 0.75f, cy - tr + 0.75f, (tr - 0.75f) * 2.f, (tr - 0.75f) * 2.f, 1.5f);
        if (s.hasKeyboardFocus(false)) { g.setColour(c.text); g.drawEllipse(px - 10.f, cy - 10.f, 20.f, 20.f, 1.5f); }
    }

    // Buttons, by property "kind":
    //   control - a pill with a 1px edge (preset, Update); a toggle fills with ink when on, red for Bypass
    //   icon    - an icon alone; a quiet disc on hover (theme, bypass, undo, redo, close)
    //   primary - the one filled button on a panel: inverted ink (Analyze, Update in the prompt, Got it)
    //   switch  - a small toggle that fills with ink when on (return to 0 dB in silence)
    //   plain   - text only
    void drawButtonBackground(Graphics& g, Button& b, const Colour&, bool over, bool down) override {
        const Pal& c = p();
        const String kind = b.getProperties().getWithDefault("kind", "control");
        auto r = b.getLocalBounds().toFloat().reduced(0.5f);
        const bool on = b.getToggleState();
        if (kind == "switch") {
            const auto t = Rectangle<float>(r.getRight() - 32.f, r.getCentreY() - 9.f, 32.f, 18.f);
            g.setColour(on ? c.text : c.track); g.fillRoundedRectangle(t, 9.f);
            const float kx = on ? t.getRight() - 16.f : t.getX() + 2.f;
            g.setColour(on ? c.surface : c.secondary);
            g.fillEllipse(kx, t.getY() + 2.f, 14.f, 14.f);
            if (b.hasKeyboardFocus(false)) { g.setColour(c.text); g.drawRoundedRectangle(t.expanded(3.f), 12.f, 1.5f); }
            return;
        }
        if (kind == "chip") {
            const auto pill = r.reduced(0.5f);
            g.setColour(over || down ? c.hover : c.raised); g.fillRoundedRectangle(pill, pill.getHeight() * 0.5f);
            g.setColour(on ? c.accent.withAlpha(0.85f) : over ? c.secondary : c.control);
            g.drawRoundedRectangle(pill, pill.getHeight() * 0.5f, 1.f);
            if (b.hasKeyboardFocus(false)) { g.setColour(c.text); g.drawRoundedRectangle(pill.expanded(2.f), pill.getHeight() * 0.5f + 2.f, 1.f); }
            return;
        }
        if (kind == "bar") {
            if (over || down) { g.setColour(c.hover); g.fillRoundedRectangle(r.reduced(0.f, 3.f), 3.f); }
            if (b.hasKeyboardFocus(false)) { g.setColour(c.text); g.drawRoundedRectangle(r.reduced(0.f, 3.f), 3.f, 1.f); }
            return;
        }
        if (kind == "icon") {
            const float d = jmin(r.getWidth(), r.getHeight());
            const auto disc = r.withSizeKeepingCentre(d, d);
            const bool alarm = bool(b.getProperties().getWithDefault("danger", false)) && on;
            if (alarm) { g.setColour(c.negative.withAlpha(c.dark ? 0.18f : 0.12f)); g.fillEllipse(disc); }
            else if (bool(b.getProperties().getWithDefault("goldOn", false))) {  // a small round button with a rim
                g.setColour(over || down ? c.hover : c.raised); g.fillEllipse(disc);
                g.setColour(on ? c.accent.withAlpha(0.7f) : c.control); g.drawEllipse(disc.reduced(0.5f), 1.f);
            }
            else if (over || down) { g.setColour(c.hover); g.fillEllipse(disc); }
            if (b.hasKeyboardFocus(false)) { g.setColour(c.text); g.drawEllipse(disc.expanded(1.f), 1.5f); }
            return;
        }
        const float rad = kind == "primary" ? r.getHeight() * 0.5f : 6.f;
        if (kind == "primary") {
            g.setColour(!b.isEnabled() ? c.track : over || down ? c.text.withAlpha(0.86f) : c.text);
            g.fillRoundedRectangle(r, rad);
        } else if (kind == "control") {
            const bool danger = b.getProperties().getWithDefault("danger", false);
            if (on && b.getClickingTogglesState() && danger) { g.setColour(c.negative); g.fillRoundedRectangle(r, rad); }
            else {
                g.setColour(over || down ? c.hover : c.raised); g.fillRoundedRectangle(r, rad);
                g.setColour(c.control); g.drawRoundedRectangle(r, rad, 1.f);
            }
        } else if (over) {
            g.setColour(c.hover); g.fillRoundedRectangle(r, rad);
        }
        if (b.hasKeyboardFocus(false)) { g.setColour(c.text); g.drawRoundedRectangle(r.expanded(2.f), rad + 2.f, 1.5f); }
    }

    void drawButtonText(Graphics& g, TextButton& b, bool over, bool) override {
        const Pal& c = p();
        const String kind = b.getProperties().getWithDefault("kind", "control");
        if (kind == "switch") return;  // its label is drawn by the panel
        if (kind == "chip") {  // the word, gold when on
            g.setFont(text(10.f).withExtraKerningFactor(0.08f));
            g.setColour(b.getToggleState() ? c.accent : over ? c.text : c.secondary);
            g.drawText(b.getButtonText(), b.getLocalBounds().toFloat(), Justification::centred);
            return;
        }
        if (kind == "bar") {  // "Label|value": the label in grey, the value lighter (gold when on)
            const auto parts = StringArray::fromTokens(b.getButtonText(), "|", "");
            const Font lf = text(11.5f), vf = text(11.5f);
            const String l = parts[0] + ":  ", v = parts[1];
            const auto r = b.getLocalBounds().toFloat().reduced(8.f, 0.f);
            g.setFont(lf); g.setColour(c.muted);
            g.drawText(l, r, Justification::centredLeft);
            g.setFont(vf); g.setColour(b.getToggleState() || over ? c.text : c.secondary);
            g.drawText(v, r.withTrimmedLeft(widthOf(lf, l)), Justification::centredLeft);
            return;
        }
        const bool on = b.getToggleState();
        const bool alarm = bool(b.getProperties().getWithDefault("danger", false)) && on;
        const bool filledToggle = kind == "control" && on && b.getClickingTogglesState();
        const Colour col = !b.isEnabled() ? c.muted.withAlpha(0.6f)
                         : kind == "primary" ? c.surface
                         : filledToggle ? (alarm ? Colours::white : c.text)
                         : alarm ? c.negative
                         : kind == "icon" ? (on && bool(b.getProperties().getWithDefault("goldOn", false)) ? c.accent : over ? c.text : c.secondary)
                         : on || over ? c.text : c.secondary;
        const auto r = b.getLocalBounds().toFloat();
        const String icon = b.getProperties().getWithDefault("icon", "");
        const String trailing = b.getProperties().getWithDefault("trailing", "");
        const Font f = text(float(b.getProperties().getWithDefault("fontSize", 12.5)), kind == "primary");
        g.setFont(f);
        if (icon.isNotEmpty() && b.getButtonText().isEmpty()) {
            const float is = jmin(16.f, r.getHeight() * 0.55f);
            drawIcon(g, icon, r.withSizeKeepingCentre(is, is), col, p().dark);
            return;
        }
        if (trailing.isNotEmpty()) {  // text on the left, a chevron on the right
            g.setColour(col);
            g.drawFittedText(b.getButtonText(), r.reduced(14.f, 0.f).withTrimmedRight(16.f).toNearestInt(), Justification::centredLeft, 1, 0.9f);
            drawIcon(g, trailing, Rectangle<float>(r.getRight() - 27.f, r.getCentreY() - 7.f, 14.f, 14.f), c.muted);
            return;
        }
        if (icon.isNotEmpty()) {
            const float is = 14.f, tw = widthOf(f, b.getButtonText());
            const float x0 = r.getCentreX() - (is + 7.f + tw) * 0.5f;
            drawIcon(g, icon, Rectangle<float>(x0, r.getCentreY() - is * 0.5f, is, is), col, p().dark);
            g.setColour(col);
            g.drawText(b.getButtonText(), Rectangle<float>(x0 + is + 7.f, r.getY(), tw + 4.f, r.getHeight()), Justification::centredLeft);
            return;
        }
        g.setColour(col);
        g.drawText(b.getButtonText(), r, Justification::centred);
    }

    void drawPopupMenuBackground(Graphics& g, int w, int h) override {
        const Pal& c = p();
        g.fillAll(c.dark ? c.raised : c.surface);
        g.setColour(c.control); g.drawRect(0, 0, w, h, 1);
    }
    Font getPopupMenuFont() override { return text(12.5f); }
    int getPopupMenuBorderSize() override { return 6; }
    Font getLabelFont(Label& l) override { return l.getFont(); }
    void drawTooltip(Graphics& g, const String& t, int w, int h) override {
        const Pal& c = p();
        g.fillAll(c.dark ? c.raised : c.surface);
        g.setColour(c.control); g.drawRect(0, 0, w, h, 1);
        g.setColour(c.text); g.setFont(text(11.5f));
        g.drawFittedText(t, Rectangle<int>(0, 0, w, h).reduced(8, 4), Justification::centredLeft, 4);
    }
    Rectangle<int> getTooltipBounds(const String& t, Point<int> pos, Rectangle<int> parent) override {
        const int w = jmin(320, int(widthOf(text(11.5f), t)) + 20);
        const int lines = int(std::ceil(widthOf(text(11.5f), t) / float(w - 16))) ;
        const int h = 10 + 16 * jmax(1, lines);
        return Rectangle<int>(pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 12, pos.y + 16, w, h).constrainedWithin(parent);
    }
};

// ---------------------------------------------------------------- a button that opens an undo step before it acts
class PlainButton : public TextButton {
public:
    using TextButton::TextButton;
    std::function<void()> onPress;  // runs before the click changes anything
    void mouseDown(const MouseEvent& e) override { if (onPress && isEnabled()) onPress(); TextButton::mouseDown(e); }
    bool keyPressed(const KeyPress& k) override {
        if (onPress && isEnabled() && (k == KeyPress::spaceKey || k == KeyPress::returnKey)) onPress();
        return TextButton::keyPressed(k);
    }
};

// ---------------------------------------------------------------- dial slider: type a value, Alt-click to reset
class DialSlider : public Slider {
public:
    std::function<void()> onEdit, onGestureStart;
    double resetValue = 0.0;
    void mouseDown(const MouseEvent& e) override {
        if (e.mods.isAltDown()) {  // Alt-click resets
            if (onGestureStart) onGestureStart();
            setValue(resetValue, sendNotificationSync);
            return;
        }
        Slider::mouseDown(e);
    }
    void mouseDoubleClick(const MouseEvent&) override { if (onEdit) onEdit(); }
    bool keyPressed(const KeyPress& k) override {
        if (k == KeyPress::returnKey) { if (onEdit) onEdit(); return true; }
        if (onGestureStart && (k.isKeyCode(KeyPress::upKey) || k.isKeyCode(KeyPress::downKey) || k.isKeyCode(KeyPress::leftKey) ||
                               k.isKeyCode(KeyPress::rightKey) || k.isKeyCode(KeyPress::pageUpKey) || k.isKeyCode(KeyPress::pageDownKey)))
            onGestureStart();
        return Slider::keyPressed(k);
    }
    void mouseWheelMove(const MouseEvent& e, const MouseWheelDetails& w) override {
        const auto now = Time::getMillisecondCounter();
        if (onGestureStart && now - lastWheel > 600) onGestureStart();  // one undo step per burst of scrolling
        lastWheel = now;
        Slider::mouseWheelMove(e, w);
    }

private:
    uint32 lastWheel = 0;
};

// ---------------------------------------------------------------- dial with its name, value and editor
// Laid out in one column of the dial card: the name (with the mark of the line it moves), the dial,
// the value in figures.
class Knob : public Component {
public:
    Knob(CorridorAudioProcessor& proc, const char* id, String title_, std::function<String(double)> fmt, const char* role,
         std::pair<String, String> ends = {})
        : title(std::move(title_)), endLabels(std::move(ends)) {
        auto& st = proc.state();
        slider.getProperties().set("role", role);
        slider.setTitle(title);
        slider.setWantsKeyboardFocus(true);
        slider.setSliderStyle(Slider::RotaryVerticalDrag);
        slider.setRotaryParameters(kPi * 1.25f, kPi * 2.75f, true);
        slider.setTextBoxStyle(Slider::NoTextBox, false, 0, 0);
        slider.setMouseDragSensitivity(220);
        slider.setDoubleClickReturnValue(false, 0.0);
        addAndMakeVisible(slider);
        att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(st, id, slider);
        slider.textFromValueFunction = fmt;  // after the attachment, which installs the parameter's own
        if (auto* prm = st.getParameter(id)) slider.resetValue = prm->convertFrom0to1(prm->getDefaultValue());
        slider.onGestureStart = [&proc] { proc.undo.beginNewTransaction(); };
        slider.onDragStart = [&proc] { proc.undo.beginNewTransaction(); };
        slider.onEdit = [this] { openEditor(); };
        slider.onValueChange = [this] { repaint(); };
        // the editor: a small field over the value; Enter applies, Escape cancels
        editor.setJustification(Justification::centred);
        editor.setFont(num(12.5f));
        editor.setIndents(4, 3);
        editor.onReturnKey = [this, &proc] { commit(proc); };
        editor.onEscapeKey = [this] { closeEditor(); };
        editor.onFocusLost = [this, &proc] { if (editor.isVisible()) commit(proc); };
        addChildComponent(editor);
        setInterceptsMouseClicks(false, true);
    }
    void openEditor() {
        const double v = slider.getValue();
        editor.setText(std::abs(v) >= 100.0 ? String(roundToInt(v)) : String(v, 1), false);
        editor.setVisible(true);
        editor.grabKeyboardFocus();
        editor.selectAll();
    }
    void commit(CorridorAudioProcessor& proc) {
        String t = editor.getText().replace(",", ".").replace(String(CharPointer_UTF8("\xe2\x88\x92")), "-").trim();
        const bool seconds = t.endsWithIgnoreCase("s") && !t.endsWithIgnoreCase("ms");
        double v = t.retainCharacters("-+.0123456789").getDoubleValue();
        if (seconds && endLabels.first.isNotEmpty()) v *= 1000.0;  // "0.5 s" works for Response
        if (t.containsAnyOf("0123456789")) { proc.undo.beginNewTransaction(); slider.setValue(v, sendNotificationSync); }
        closeEditor();
    }
    void closeEditor() { editor.setVisible(false); slider.grabKeyboardFocus(); }
    bool isEditing() const { return editor.isVisible(); }
    bool inUse() const { return slider.isMouseOverOrDragging() || isEditing(); }
    void setLive(float db) { slider.getProperties().set("live", db); }

    // the dial on top, then its name in small grey capitals (led by the mark of the line it moves), then the value
    // sized as Pro-C sizes its main dials: an 80 px disc (the dial box adds room for the outer arc)
    static constexpr int kDial = 98, kDialTop = 0, kNameTop = 102, kValueTop = 118, kHeight = 138;
    void resized() override {
        slider.setBounds((getWidth() - kDial) / 2, kDialTop, kDial, kDial);
        editor.setBounds((getWidth() - 104) / 2, kValueTop - 2, 104, 22);
    }
    void paint(Graphics& g) override {
        auto* look = dynamic_cast<Look*>(&getLookAndFeel());
        if (look == nullptr) return;
        const Pal& c = look->p();
        const float w = float(getWidth()), cx = w * 0.5f;
        const String role = slider.getProperties()["role"].toString();
        const bool hot = slider.isMouseOverOrDragging() || isEditing();
        const Font tf = text(10.f).withExtraKerningFactor(0.06f);
        const var autoVar = slider.getProperties()["auto"];
        const bool autoOn = !autoVar.isVoid() && bool(autoVar);  // Threshold on Auto: the value shown is the auto one
        const String name = title.toUpperCase();
        const bool hasMark = role.isNotEmpty();
        const float tw = widthOf(tf, name) + (hasMark ? 18.f : 0.f);
        float tx = cx - tw * 0.5f;
        const float ny = float(kNameTop) + 8.f;
        if (hasMark) tx += 18.f;
        const String val = autoOn ? fmtDb(float(double(slider.getProperties()["autoValue"]))) + " dB" : slider.getTextFromValue(slider.getValue());
        if (hasMark) lineMark(g, Line<float>(tx - 18.f, ny, tx - 7.f, ny), look->roleColour(role), role != "data", 1.5f);
        g.setFont(tf); g.setColour(hot ? c.text : c.secondary);
        g.drawText(name, Rectangle<float>(tx, float(kNameTop), tw, 16.f), Justification::centredLeft);
        if (endLabels.first.isNotEmpty()) {  // which way is which: the start of the sweep is fast, the end slow
            const float dy = float(kDialTop) + float(kDial) - 4.f, half = float(kDial) * 0.5f;
            g.setFont(text(10.f)); g.setColour(c.muted);
            g.drawText(endLabels.first, Rectangle<float>(cx - half + 2.f, dy - 6.f, 34.f, 12.f), Justification::centredLeft);
            g.drawText(endLabels.second, Rectangle<float>(cx + half - 36.f, dy - 6.f, 34.f, 12.f), Justification::centredRight);
        }
        if (!isEditing())
            drawFigure(g, val, Rectangle<float>(0.f, float(kValueTop), w, 16.f), Justification::centred, 11.5f,
                       hot ? c.text : c.secondary, c.muted);
    }
    DialSlider slider;

private:
    String title;
    std::pair<String, String> endLabels;
    TextEditor editor;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att;
};

// ---------------------------------------------------------------- the small curved sliders under the dials (Rise, Fall, Trim)
class MiniArc : public Component {
public:
    MiniArc(CorridorAudioProcessor& proc, const char* id, String title_, std::function<String(double)> fmt, bool bipolar = false) : title(std::move(title_)) {
        slider.getProperties().set("arc", true);
        slider.getProperties().set("bipolar", bipolar);
        slider.setSliderStyle(Slider::LinearHorizontal);
        slider.setTextBoxStyle(Slider::NoTextBox, false, 0, 0);
        slider.setTitle(title);
        slider.setWantsKeyboardFocus(true);
        slider.setDoubleClickReturnValue(false, 0.0);
        addAndMakeVisible(slider);
        att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(proc.state(), id, slider);
        slider.textFromValueFunction = fmt;
        if (auto* prm = proc.state().getParameter(id)) slider.resetValue = prm->convertFrom0to1(prm->getDefaultValue());
        slider.onGestureStart = [&proc] { proc.undo.beginNewTransaction(); };
        slider.onDragStart = [&proc] { proc.undo.beginNewTransaction(); };
        slider.onValueChange = [this] { repaint(); };
        setInterceptsMouseClicks(false, true);
    }
    void resized() override { slider.setBounds(0, 0, getWidth(), 20); }
    void paint(Graphics& g) override {
        auto* look = dynamic_cast<Look*>(&getLookAndFeel());
        if (look == nullptr) return;
        const Pal& c = look->p();
        const bool hot = slider.isMouseOverOrDragging();
        const auto r = Rectangle<float>(0.f, 20.f, float(getWidth()), 14.f);
        const Font nf = text(10.f).withExtraKerningFactor(0.06f), vf = num(10.f);
        const String nm = title.toUpperCase() + "  ", v = slider.getTextFromValue(slider.getValue());
        const float nw = widthOf(nf, nm), vw = widthOf(vf, v), x = r.getCentreX() - (nw + vw) * 0.5f;
        g.setFont(nf); g.setColour(hot ? c.text : c.secondary); g.drawText(nm, Rectangle<float>(x, r.getY(), nw + 2.f, r.getHeight()), Justification::centredLeft);
        g.setFont(vf); g.setColour(hot ? c.text : c.muted); g.drawText(v, Rectangle<float>(x + nw, r.getY(), vw + 2.f, r.getHeight()), Justification::centredLeft);
    }
    DialSlider slider;

private:
    String title;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att;
};

// ---------------------------------------------------------------- underline tabs (Ride / Hold, A / B)
// The selected label is in ink with a 1px accent line exactly as wide as it, on the component's bottom
// edge, which is placed on the nearest existing rule.
class Tabs : public Component, public SettableTooltipClient {
public:
    explicit Tabs(StringArray labels_) : labels(std::move(labels_)) { setWantsKeyboardFocus(true); }
    std::function<void(int)> onSelect;
    int selected = 0;
    float fontSize = 14.f;
    float slotWidth = 0.f;  // 0 = share the width equally
    std::function<const Pal&()> pal;
    void setSelected(int s) {
        if (s == selected) return;
        selected = s;
        repaint();
        if (auto* h = getAccessibilityHandler()) h->notifyAccessibilityEvent(AccessibilityEvent::valueChanged);
    }
    std::unique_ptr<AccessibilityHandler> createAccessibilityHandler() override {
        struct Value : AccessibilityTextValueInterface {
            explicit Value(Tabs& o) : owner(o) {}
            bool isReadOnly() const override { return false; }
            String getCurrentValueAsString() const override { return owner.labels[owner.selected]; }
            void setValueAsString(const String& v) override { if (const int i = owner.labels.indexOf(v, true); i >= 0) owner.choose(i); }
            Tabs& owner;
        };
        return std::make_unique<AccessibilityHandler>(
            *this, AccessibilityRole::comboBox,
            AccessibilityActions().addAction(AccessibilityActionType::press, [this] { choose((selected + 1) % labels.size()); }),
            AccessibilityHandler::Interfaces{std::make_unique<Value>(*this)});
    }
    Rectangle<float> slot(int i) const {
        const float sw = slotWidth > 0.f ? slotWidth : float(getWidth()) / float(labels.size());
        return {float(i) * sw, 0.f, sw, float(getHeight())};
    }
    void paint(Graphics& g) override {
        const Pal& c = pal();
        const Font f = text(fontSize, true);
        g.setFont(f);
        for (int i = 0; i < labels.size(); ++i) {
            const auto r = slot(i);
            const bool sel = i == selected;
            g.setColour(sel ? c.text : hoverIndex == i ? c.secondary : c.muted);
            const float tw = widthOf(f, labels[i]);
            const float tx = r.getX();
            g.drawText(labels[i], Rectangle<float>(tx, 0.f, tw + 2.f, float(getHeight()) - 1.f), Justification::centredLeft);

        }
        if (hasKeyboardFocus(false)) {
            const auto r = slot(selected);
            g.setColour(c.text);
            g.drawRoundedRectangle(Rectangle<float>(r.getX() - 6.f, 4.f, widthOf(f, labels[selected]) + 12.f, float(getHeight()) - 9.f), 4.f, 1.5f);
        }
    }
    int indexAt(Point<float> p) const { for (int i = 0; i < labels.size(); ++i) if (slot(i).contains(p)) return i; return -1; }
    void mouseMove(const MouseEvent& e) override { hoverIndex = indexAt(e.position); repaint(); }
    void mouseExit(const MouseEvent&) override { hoverIndex = -1; repaint(); }
    void mouseDown(const MouseEvent& e) override { if (const int i = indexAt(e.position); i >= 0) choose(i); }
    bool keyPressed(const KeyPress& k) override {
        if (k.isKeyCode(KeyPress::leftKey)) { choose(jmax(0, selected - 1)); return true; }
        if (k.isKeyCode(KeyPress::rightKey)) { choose(jmin(labels.size() - 1, selected + 1)); return true; }
        if (k == KeyPress::spaceKey || k == KeyPress::returnKey) { choose((selected + 1) % labels.size()); return true; }
        return false;
    }
    void choose(int i) { if (i != selected && onSelect) onSelect(i); }

private:
    StringArray labels;
    int hoverIndex = -1;
};

// ---------------------------------------------------------------- the window ground, the cards and the level card's contents
struct MeterVals { float peakL = -120.f, peakR = -120.f, hold = -120.f; };

class Scene : public Component, public SettableTooltipClient {
public:
    Scene(CorridorAudioProcessor& p, const Pal*& pal_, const Geo& geo) : proc(p), pal(pal_), G(geo) { hist.reserve(kHist); }
    std::vector<corridor::Snapshot> hist;
    MeterVals in, out;
    bool analyzing = false, bypassed = false;
    float analyzeSeconds = 0.f;
    const char* hover = nullptr;
    const char* dragId = nullptr;
    Rectangle<float> kneeTab;   // where the KNEE tab was drawn, for dragging
    float curveSide = 0.f;      // the transfer curve's square, in px
    const char* emphasis = nullptr;  // a line whose dial is in use

    // the threshold in use: the parameter, or, with Auto on, the one the engine set from the noise floor
    float thresholdNow() const {
        return proc.state().getRawParameterValue(ids::autoThreshold)->load() > 0.5f ? proc.core().telemetry().threshold.load()
                                                                                     : proc.state().getRawParameterValue(ids::threshold)->load();
    }
    float levelOf(const char* id) const { return id == ids::threshold ? thresholdNow() : proc.state().getRawParameterValue(id)->load(); }

    // One surface: the ground, the two bars, and the graph between them (or, compact, the meter band).
    void paint(Graphics& g) override {
        const Pal& c = *pal;
        g.fillAll(c.ground);
        g.setColour(c.surface); g.fillRect(0.f, kTopBar, G.w, G.bar.getY() - kTopBar);
        if (G.compact) paintMeterBand(g, c);
        else paintLevel(g, c);
    }

    void paintLevel(Graphics& g, const Pal& c) {
        const float x0 = G.px0, x1 = G.px1;
        // grid: a line at every scale step (stronger every 10 dB when the step is finer) and every second;
        // one dB scale, small grey figures beside the meters
        const int step = G.dbStep();
        g.setFont(num(10.f));
        for (int v = 0; v >= -80; v -= step) {
            const float y = std::round(G.yOf(float(v)));
            g.setColour(v % 10 == 0 ? c.grid : c.grid.interpolatedWith(c.ground, 0.5f)); g.fillRect(x0, y, x1 - x0, 1.f);
            g.setColour(c.muted);
            g.drawText(fmtDb(float(v), 0), Rectangle<float>(x1 + 4.f, y - 7.f, G.outBarX - x1 - 10.f, 14.f), Justification::centredRight);
        }
        const int n = int(hist.size());
        const float sx = (x1 - x0) / float(kHist - 1);
        for (int sec = 1; sec < 10; ++sec) {
            g.setColour(c.grid.interpolatedWith(c.ground, 0.5f));
            g.fillRect(std::round(x1 - float(sec * 50) * sx), G.gt, 1.f, G.gb - G.gt);
        }
        auto X = [&](int k) { return x1 - float(n - 1 - k) * sx; };
        if (analyzing && n > 1) {  // the stretch being measured in Hold
            const int span = jmin(n - 1, int(analyzeSeconds * 50.f));
            const float ax = X(n - 1 - span);
            g.setColour(c.accent.withAlpha(0.07f));
            g.fillRect(Rectangle<float>(ax, G.gt, x1 - ax, G.gb - G.gt));
        }
        // the corridor: around the Target, the dead band where it holds still, inside the span of input levels
        // the Range can bring back to the target; two flat gold tints
        {
            auto& stc = proc.state();
            const float tgt = stc.getRawParameterValue(ids::target)->load(), rng = stc.getRawParameterValue(ids::range)->load();
            const float band = stc.getRawParameterValue(ids::response)->load() < 100.f ? 0.2f : 0.75f;
            const float yr0 = G.yOf(jmin(0.f, tgt + rng)), yr1 = G.yOf(tgt - rng);
            g.setColour(kTargetLine.withAlpha(0.045f)); g.fillRect(Rectangle<float>(x0, yr0, x1 - x0, yr1 - yr0));
            g.setColour(kTargetLine.withAlpha(0.06f));
            g.fillRect(Rectangle<float>(x0, std::round(yr0), x1 - x0, 1.f)); g.fillRect(Rectangle<float>(x0, std::round(yr1), x1 - x0, 1.f));
            const float yb0 = G.yOf(tgt + band), yb1 = G.yOf(tgt - band);
            g.setColour(kTargetLine.withAlpha(0.16f)); g.fillRect(Rectangle<float>(x0, yb0, x1 - x0, jmax(3.f, yb1 - yb0)));
        }
        // the traces: the input as a translucent grey area with its line, the output as a light grey line
        const bool peak = peakMode(proc);  // the graph draws what the target measures
        if (n > 1) {
            Path fillP, inP, outP;
            fillP.startNewSubPath(X(0), G.gb);
            for (int k = 0; k < n; ++k) {
                const auto& h = hist[size_t(k)];
                const float yi = G.yOf(peak ? h.inPk : h.inRms), yo = G.yOf(peak ? h.outPk : h.outRms);
                fillP.lineTo(X(k), yi);
                if (k == 0) { inP.startNewSubPath(X(k), yi); outP.startNewSubPath(X(k), yo); }
                else { inP.lineTo(X(k), yi); outP.lineTo(X(k), yo); }
            }
            fillP.lineTo(X(n - 1), G.gb); fillP.closeSubPath();
            g.setColour(Colours::white.withAlpha(0.07f)); g.fillPath(fillP);
            g.setColour(c.inLine); g.strokePath(inP, PathStrokeType(1.f, PathStrokeType::curved));
            g.setColour(kOutLine); g.strokePath(outP, PathStrokeType(2.f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        paintTransferCurve(g, c);
        // the bleed: the graph runs on behind the dials and fades gradually into the surface under them, so the
        // dials sit in the graph and every trace stays quiet behind their names and values
        {
            const float f0 = G.dials.getY() - 56.f, f1 = G.dials.getY() + 34.f;
            ColourGradient fade(c.surface.withAlpha(0.f), 0.f, f0, c.surface.withAlpha(0.86f), 0.f, f1, false);
            fade.addColour(0.55, c.surface.withAlpha(0.55f));
            g.setGradientFill(fade); g.fillRect(Rectangle<float>(x0, f0, x1 - x0, f1 - f0));
            g.setColour(c.surface.withAlpha(0.86f)); g.fillRect(Rectangle<float>(x0, f1, x1 - x0, G.gb - f1 + 1.f));
        }
        // the three reference lines, each with a round handle at the right end and its name at the left
        struct Ref { const char* id; const char* name; Colour col; bool dashed; };
        const Ref refs[3] = {{ids::ceiling, "CEILING", c.negative, true}, {ids::target, "TARGET", kTargetLine, false}, {ids::threshold, "THRESHOLD", kThrLine, true}};
        const float labelLimit = G.dials.getY() - 16.f;  // the names stay above the dial row
        float labelY[3];
        for (int i = 0; i < 3; ++i) {
            const float y = std::round(G.yOf(levelOf(refs[i].id))) + 0.5f;
            const bool hot = hover == refs[i].id || dragId == refs[i].id || emphasis == refs[i].id;
            lineMark(g, Line<float>(x0, y, x1, y), i == 1 && !hot ? refs[i].col.withAlpha(0.7f) : refs[i].col, refs[i].dashed, hot ? 2.f : 1.f);
            const float hr = hot ? 5.5f : 4.5f;
            g.setColour(c.surface); g.fillEllipse(x1 - 10.f - hr - 1.5f, y - hr - 1.5f, (hr + 1.5f) * 2.f, (hr + 1.5f) * 2.f);
            g.setColour(refs[i].col); g.fillEllipse(x1 - 10.f - hr, y - hr, hr * 2.f, hr * 2.f);
            labelY[i] = y - 15.f;
        }
        for (int i = 1; i < 3; ++i) labelY[i] = jmax(labelY[i], labelY[i - 1] + 14.f);  // never on top of each other
        for (int i = 2; i >= 0; --i) labelY[i] = jmin(labelY[i], i == 2 ? labelLimit : labelY[i + 1] - 14.f);  // nor behind the dials
        const Font lf = text(10.f).withExtraKerningFactor(0.06f);
        for (int i = 0; i < 3; ++i) {
            const float v = levelOf(refs[i].id);
            const bool autoThr = refs[i].id == ids::threshold && proc.state().getRawParameterValue(ids::autoThreshold)->load() > 0.5f;
            const String nm = autoThr ? String("AUTO THRESHOLD") : String(refs[i].name), fig = fmtDb(v);
            const float nw = widthOf(lf, nm), fw = widthOf(num(10.f), fig);
            const auto r = Rectangle<float>(x0 + 12.f, labelY[i], nw + fw + 14.f, 13.f);
            g.setColour(c.surface.withAlpha(0.9f)); g.fillRect(r);
            g.setFont(lf); g.setColour(refs[i].col);
            g.drawText(nm, r.withTrimmedLeft(3.f), Justification::centredLeft);
            g.setFont(num(10.f)); g.setColour(c.secondary);
            g.drawText(fig, r.withTrimmedLeft(nw + 9.f), Justification::centredLeft);
        }
        // the legend, at the right over the plot: each swatch is its mark
        {
            const Font gf = text(10.f);
            const float ly = G.gt - 18.f;
            float x = x1;
            auto item = [&](const String& label, std::function<void(float)> mark) {
                const float tw = widthOf(gf, label);
                x -= tw; g.setFont(gf); g.setColour(c.muted); g.drawText(label, Rectangle<float>(x, ly - 6.f, tw + 2.f, 12.f), Justification::centredLeft);
                x -= 20.f; mark(x); x -= 16.f;
            };
            item("Transfer", [&](float mx) { g.setColour(kCurve); g.fillRect(mx, ly - 1.f, 14.f, 2.f); });
            item("Corridor", [&](float mx) { g.setColour(kTargetLine.withAlpha(0.16f)); g.fillRect(mx, ly - 4.f, 14.f, 8.f); g.setColour(kTargetLine); g.fillRect(mx, ly - 0.75f, 14.f, 1.5f); });
            item("Input", [&](float mx) { g.setColour(Colours::white.withAlpha(0.07f)); g.fillRect(mx, ly - 4.f, 14.f, 8.f); g.setColour(c.inLine); g.fillRect(mx, ly - 4.f, 14.f, 1.f); });
            item("Output", [&](float mx) { g.setColour(kOutLine); g.fillRect(mx, ly - 1.f, 14.f, 2.f); });
        }
        if (bypassed) {  // bypassed: the graph steps back, and says why
            g.setColour(c.surface.withAlpha(0.65f)); g.fillRect(Rectangle<float>(x0, G.gt - 8.f, x1 - x0, G.gb - G.gt + 8.f));
            g.setFont(text(12.5f)); g.setColour(c.negative);
            g.drawText("Bypassed: the audio passes through unchanged", Rectangle<float>(x0, G.gt + 8.f, x1 - x0, 18.f), Justification::centred);
        }
        const float ceil = proc.state().getRawParameterValue(ids::ceiling)->load(), tgt = proc.state().getRawParameterValue(ids::target)->load();
        paintMeter(g, c, G.inBarX, in, "IN", ceil, tgt);
        paintMeter(g, c, G.outBarX, out, "OUT", ceil, tgt);
    }

    // The transfer curve, as a compressor draws it: input level across, output level up, on the graph's own dB
    // scale, in a square at the left of the plot. Below the threshold Corridor leaves the level alone (the
    // diagonal). Above it, quiet input is lifted by up to the Range, everything within the Range lands on the
    // Target (the flat stretch), and loud input is pulled down by up to the Range; nothing passes the ceiling.
    // The Knee is the arc where the curve leaves the diagonal: the correction eases in over that many dB above
    // the threshold, as the engine does. A dashed upright marks the threshold.
    void paintTransferCurve(Graphics& g, const Pal& c) {
        auto& st = proc.state();
        const float tgt = st.getRawParameterValue(ids::target)->load(), rng = st.getRawParameterValue(ids::range)->load();
        const float thr = thresholdNow(), cei = st.getRawParameterValue(ids::ceiling)->load();
        const float kn = st.getRawParameterValue(ids::knee)->load();
        curveSide = jmin(G.gb - G.gt, (G.px1 - G.px0) * 0.45f);
        auto xIn = [&](float v) { return G.px0 + (1.f - jlimit(0.f, kDbRange, -v) / kDbRange) * curveSide; };
        auto outOf = [&](float L) {
            if (L < thr) return L;
            float w = 1.f;
            if (kn > 0.f) { const float k = jlimit(0.f, 1.f, (L - thr) / kn); w = k * k * (3.f - 2.f * k); }
            return jmin(L + w * jlimit(-rng, rng, tgt - L), cei);
        };
        // green up through the knee and the lift, until the curve lands on the target; grey past that
        const float greenEnd = jmax(thr + kn, tgt - rng);
        Path green, grey;
        bool inGrey = false, first = true;
        for (float L = -kDbRange; L <= 0.001f; L += 0.25f) {
            const Point<float> pt(xIn(L), G.yOf(outOf(L)));
            if (first) { green.startNewSubPath(pt); first = false; }
            else if (L <= greenEnd) green.lineTo(pt);
            else { if (!inGrey) { grey.startNewSubPath(green.getCurrentPosition()); inGrey = true; } grey.lineTo(pt); }
        }
        g.setColour(c.secondary.withAlpha(0.8f)); g.strokePath(grey, PathStrokeType(1.5f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour(kCurve); g.strokePath(green, PathStrokeType(2.f, PathStrokeType::curved, PathStrokeType::rounded));
        // the threshold, a dashed upright; the end of the knee, a solid one with its KNEE tab at the top (drag it)
        const float xt = std::round(xIn(thr)) + 0.5f, xk = std::round(xIn(jmin(0.f, thr + kn))) + 0.5f;
        lineMark(g, Line<float>(xt, G.gt, xt, G.gb), kThrLine.withAlpha(0.55f), true, 1.f);
        const bool hot = hover == ids::knee || dragId == ids::knee;
        g.setColour(hot ? c.secondary : Colour(0xff4a4b52)); g.fillRect(xk - 0.5f, G.gt, 1.f, G.gb - G.gt);
        kneeTab = {xk, G.gt + 4.f, 17.f, 62.f};
        Path tab; tab.addRoundedRectangle(kneeTab.getX(), kneeTab.getY(), kneeTab.getWidth(), kneeTab.getHeight(), 4.f, 4.f, false, true, false, true);
        g.setColour(hot ? c.hover : c.raised); g.fillPath(tab);
        g.setColour(hot ? c.secondary : c.control); g.strokePath(tab, PathStrokeType(1.f));
        {
            Graphics::ScopedSaveState ss(g);
            g.addTransform(AffineTransform::rotation(kPi * 0.5f, kneeTab.getCentreX(), kneeTab.getCentreY()));
            const auto lr = Rectangle<float>(kneeTab.getCentreX() - 31.f, kneeTab.getCentreY() - 8.f, 62.f, 16.f);
            g.setFont(text(10.f).withExtraKerningFactor(0.12f)); g.setColour(hot ? c.text : c.secondary);
            g.drawText(String(CharPointer_UTF8("\xc2\xab ")) + "KNEE", lr, Justification::centred);
        }
    }

    // a meter: slim left and right bars on a dark track, in solid zones set by the ceiling (olive, then orange in
    // the last 6 dB under it, red past it), a gold tick at the target, a light peak-hold tick, and the peak in
    // small figures over it (red once it clips)
    void paintMeter(Graphics& g, const Pal& c, float bx, const MeterVals& m, const String& name, float ceil, float tgt) {
        const float top = G.gt, bot = G.gb;
        const bool clip = m.hold > -0.5f;
        const float pw = kBarW * 2.f + kBarGap;
        g.setFont(num(10.f)); g.setColour(clip ? c.negative : c.secondary);
        g.drawText(m.hold > -kDbRange ? fmtDb(float(roundToInt(m.hold)), 1).upToFirstOccurrenceOf(".", false, false) : kMinusInf,
                   Rectangle<float>(bx - 8.f, top - 30.f, pw + 16.f, 12.f), Justification::centred, false);
        g.setFont(text(10.f)); g.setColour(c.muted);
        g.drawText(name, Rectangle<float>(bx - 8.f, top - 18.f, pw + 16.f, 12.f), Justification::centred, false);
        const float pk[2] = {m.peakL, m.peakR};
        const float yWarn = G.yOf(ceil - 6.f), yCeil = G.yOf(ceil);
        for (int ch = 0; ch < 2; ++ch) {
            const float x = bx + float(ch) * (kBarW + kBarGap);
            g.setColour(c.track); g.fillRect(x, top, kBarW, bot - top);
            if (pk[ch] > -kDbRange) {
                const float v = jmin(0.f, pk[ch]);
                const float t = G.yOf(v);
                g.setColour(kMeterSafe); g.fillRect(x, jmax(t, yWarn), kBarW, bot - jmax(t, yWarn));
                if (v > ceil - 6.f) { g.setColour(kNearCeiling); g.fillRect(x, jmax(t, yCeil), kBarW, yWarn - jmax(t, yCeil)); }
                if (v > ceil) { g.setColour(c.negative); g.fillRect(x, t, kBarW, yCeil - t); }
                meterGloss(g, Rectangle<float>(x, t, kBarW, bot - t), true);
            }
            if (m.hold > -kDbRange) { g.setColour(c.text); g.fillRect(x, std::round(G.yOf(jmin(0.f, m.hold))) - 1.f, kBarW, 2.f); }
            g.setColour(clip ? c.negative : c.track); g.fillRect(x, top - 5.f, kBarW, 3.f);
        }
        g.setColour(kTargetLine); g.fillRect(bx - 2.f, std::round(G.yOf(tgt)) - 0.5f, pw + 4.f, 1.5f);
    }

    // Compact: no graph. Horizontal In, Out and Gain meters run under the dials, on one dB scale.
    void paintMeterBand(Graphics& g, const Pal& c) {
        const auto b = G.meterBand;
        const float lx = b.getX(), x0 = lx + 40.f, x1 = b.getRight() - 52.f;
        auto xOf = [&](float v) { return x0 + (1.f - jlimit(0.f, kDbRange, -v) / kDbRange) * (x1 - x0); };
        const float rowH = 7.f, gap = 8.f;
        float y = b.getY() + 6.f;
        auto label = [&](const String& s, float yy) {
            g.setFont(text(10.f).withExtraKerningFactor(0.06f)); g.setColour(c.muted);
            g.drawText(s, Rectangle<float>(lx, yy - 4.f, 36.f, rowH + 8.f), Justification::centredLeft);
        };
        auto peakText = [&](const MeterVals& m, float yy) {
            g.setFont(num(10.f)); g.setColour(m.hold > -0.5f ? c.negative : c.muted);
            g.drawText(m.hold > -kDbRange ? fmtDb(m.hold) : kMinusInf, Rectangle<float>(x1 + 6.f, yy - 4.f, 46.f, rowH + 8.f), Justification::centredRight);
        };
        const float ceil = proc.state().getRawParameterValue(ids::ceiling)->load(), tgt = proc.state().getRawParameterValue(ids::target)->load();
        auto meterRow = [&](const MeterVals& m, const String& name) {
            label(name, y);
            g.setColour(c.track); g.fillRect(x0, y, x1 - x0, rowH);
            const float v = jmin(0.f, jmax(m.peakL, m.peakR));
            if (v > -kDbRange) {
                const float t = xOf(v), xW = xOf(ceil - 6.f), xC = xOf(ceil);
                g.setColour(kMeterSafe); g.fillRect(x0, y, jmin(t, xW) - x0, rowH);
                if (v > ceil - 6.f) { g.setColour(kNearCeiling); g.fillRect(xW, y, jmin(t, xC) - xW, rowH); }
                if (v > ceil) { g.setColour(c.negative); g.fillRect(xC, y, t - xC, rowH); }
                meterGloss(g, Rectangle<float>(x0, y, t - x0, rowH), false);
            }
            if (m.hold > -kDbRange) { g.setColour(c.text); g.fillRect(std::round(xOf(jmin(0.f, m.hold))) - 1.f, y, 2.f, rowH); }
            g.setColour(kTargetLine); g.fillRect(std::round(xOf(tgt)) - 0.75f, y - 3.f, 1.5f, rowH + 6.f);
            peakText(m, y);
            y += rowH + gap;
        };
        {   // gain first, on its own scale: a red bar from the middle (0 dB), right for a boost, left for a cut
            label("GAIN", y);
            const float rng = proc.state().getRawParameterValue(ids::range)->load();
            const float scale = jmax(6.f, std::ceil(rng / 6.f) * 6.f), mid = std::round((x0 + x1) * 0.5f);
            g.setColour(c.track); g.fillRect(x0, y, x1 - x0, rowH);
            const float gn = hist.empty() ? 0.f : hist.back().gain;
            const float gx = mid + jlimit(-1.f, 1.f, gn / scale) * (x1 - x0) * 0.5f;
            g.setColour(kGainLine); g.fillRect(jmin(mid, gx), y, std::abs(gx - mid), rowH);
            g.setColour(c.muted); g.fillRect(mid, y - 2.f, 1.f, rowH + 4.f);
            g.setFont(num(10.f));
            g.drawText(fmtDb(gn, 1, true), Rectangle<float>(x1 + 6.f, y - 4.f, 46.f, rowH + 8.f), Justification::centredRight);
            g.setFont(num(10.f));
            g.drawText(fmtDb(-scale, 0), Rectangle<float>(x0, y + rowH + 1.f, 40.f, 11.f), Justification::centredLeft);
            g.drawText("0", Rectangle<float>(mid - 20.f, y + rowH + 1.f, 40.f, 11.f), Justification::centred);
            g.drawText("+" + String(int(scale)), Rectangle<float>(x1 - 40.f, y + rowH + 1.f, 40.f, 11.f), Justification::centredRight);
            y += rowH + gap + 8.f;
        }
        meterRow(in, "IN");
        meterRow(out, "OUT");
        y -= gap - 3.f;
        // the dB scale under the meters, as many figures as the width allows
        g.setFont(num(10.f)); g.setColour(c.muted);
        int step = 6;
        for (int st2 : {6, 12, 24}) { step = st2; if (float(st2) / kDbRange * (x1 - x0) >= 34.f) break; }
        for (int v = 0; v >= -78; v -= step) {
            const float x = xOf(float(v));
            g.drawText(fmtDb(float(v), 0), Rectangle<float>(x - 20.f, y, 40.f, 12.f), Justification::centred);
        }
    }

    // drag the Target, Threshold and Ceiling lines; click a meter to clear its peak hold
    const char* hit(Point<float> p) const {
        if (G.compact || p.x < G.px0 || p.x > G.px1 || p.y < G.gt - 8.f || p.y > G.gb + 8.f) return nullptr;
        if (kneeTab.expanded(3.f).contains(p)) return ids::knee;
        const char* best = nullptr; float bd = 8.f;
        for (const char* id : {ids::target, ids::threshold, ids::ceiling}) {
            const float d = std::abs(G.yOf(levelOf(id)) - p.y);
            if (d < bd) { bd = d; best = id; }
        }
        return best;
    }
    bool onMeter(Point<float> p) const {
        if (G.compact) return G.meterBand.contains(p);
        const float pw = kBarW * 2.f + kBarGap;
        return p.y >= G.gt - 32.f && p.y <= G.gb && ((p.x >= G.inBarX - 6.f && p.x <= G.inBarX + pw + 6.f) || (p.x >= G.outBarX - 6.f && p.x <= G.outBarX + pw + 6.f));
    }
    void mouseMove(const MouseEvent& e) override {
        hover = hit(e.position);
        const bool meter = onMeter(e.position);
        setTooltip(hover == ids::knee ? "Drag sideways to set the Knee: how gently the correction eases in above the threshold"
                   : hover == ids::target ? "Drag to set the Target"
                   : hover == ids::threshold ? "Drag to set the Threshold"
                   : hover == ids::ceiling ? "Drag to set the Ceiling"
                   : meter ? "Peak meters. Click to clear the peak holds." : String());
        setMouseCursor(hover == ids::knee ? MouseCursor::LeftRightResizeCursor : hover ? MouseCursor::UpDownResizeCursor : onMeter(e.position) ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
    }
    void mouseExit(const MouseEvent&) override { hover = nullptr; }
    void mouseDown(const MouseEvent& e) override {
        if (onMeter(e.position)) { proc.core().resetPeakHolds(); return; }
        dragId = hit(e.position);
        if (dragId) if (auto* p = proc.state().getParameter(dragId)) {
            proc.undo.beginNewTransaction();
            if (dragId == ids::threshold)  // setting the threshold by hand takes it off Auto
                if (auto* a = proc.state().getParameter(ids::autoThreshold); a != nullptr && a->getValue() > 0.5f) {
                    p->setValueNotifyingHost(p->convertTo0to1(thresholdNow()));
                    a->beginChangeGesture(); a->setValueNotifyingHost(0.f); a->endChangeGesture();
                }
            p->beginChangeGesture(); mouseDrag(e);
        }
    }
    void mouseDrag(const MouseEvent& e) override {
        if (dragId == ids::knee && curveSide > 0.f) {  // sideways: the knee ends where the tab is
            const float L = -(1.f - jlimit(0.f, 1.f, (e.position.x - G.px0) / curveSide)) * kDbRange;
            const float thr = thresholdNow();
            if (auto* p = proc.state().getParameter(ids::knee)) p->setValueNotifyingHost(p->convertTo0to1(jlimit(0.f, 24.f, L - thr)));
            return;
        }
        if (dragId) if (auto* p = proc.state().getParameter(dragId)) p->setValueNotifyingHost(p->convertTo0to1(G.vOf(e.position.y)));
    }
    void mouseUp(const MouseEvent&) override {
        if (dragId) if (auto* p = proc.state().getParameter(dragId)) p->endChangeGesture();
        dragId = nullptr;
    }

private:
    CorridorAudioProcessor& proc;
    const Pal*& pal;
    const Geo& G;
};

// ---------------------------------------------------------------- the bottom bar: its strip and the readouts at its right
// The buttons on its left (return in silence, RMS / peak) and the size menu at its end are separate children.
class Readouts : public Component {
public:
    explicit Readouts(const Pal*& p) : pal(p) { setInterceptsMouseClicks(false, false); }
    float outLevel = -120.f, gain = 0.f, fromTarget = 0.f;
    bool peak = false;      // the levels are peaks (dBFS) rather than RMS
    bool fromLive = false;  // there is a level to judge (not silence, Hold or bypass)
    bool onTarget = false;  // the engine says the output is on target: the figure goes gold
    String latency;
    float rightInset = 40.f;  // room for the size menu
    void paint(Graphics& g) override {
        const Pal& c = *pal;
        const float w = float(getWidth()), h = float(getHeight());
        g.setColour(kBarFill); g.fillRect(0.f, 0.f, w, h);
        // right to left: latency, gain, output, how far it is from the target; each "Label:  value unit"
        struct Item { String label, value, unit; bool gold = false; };
        const Item items[4] = {{"Latency", latency, " ms"},
                               {"Gain", fmtDb(gain, 1, true), " dB"},
                               {"Out", outLevel > kSilent ? fmtDb(outLevel) : kDash, peak ? " dBFS" : " dB RMS"},
                               {"From target", fromLive ? (std::abs(fromTarget) < 0.05f ? String("0.0") : fmtDb(fromTarget, 1, true)) : kDash,
                                fromLive ? " dB" : "", onTarget}};
        const Font lf = text(11.5f), vf = num(11.5f);
        float x = w - rightInset;
        for (const auto& it : items) {
            const String l = it.label + ":  ";
            const float lw = widthOf(lf, l), vw = widthOf(vf, it.value), uw = widthOf(lf, it.unit);
            x -= uw;
            g.setFont(lf); g.setColour(c.muted); g.drawText(it.unit, Rectangle<float>(x, 0.f, uw + 2.f, h), Justification::centredLeft);
            x -= vw;
            g.setFont(vf); g.setColour(it.gold ? kTargetLine : c.text); g.drawText(it.value, Rectangle<float>(x, 0.f, vw + 2.f, h), Justification::centredLeft);
            x -= lw;
            g.setFont(lf); g.setColour(c.muted); g.drawText(l, Rectangle<float>(x, 0.f, lw + 2.f, h), Justification::centredLeft);
            x -= 22.f;
        }
    }

private:
    const Pal*& pal;
};

// ---------------------------------------------------------------- the top bar: mark, name and the live status sentence
class Header : public Component, public SettableTooltipClient {
public:
    explicit Header(const Pal*& p) : pal(p) { setInterceptsMouseClicks(false, false); }
    String status, statusShort;
    Colour dot;
    Rectangle<float> statusArea;
    void paint(Graphics& g) override {
        const Pal& c = *pal;
        drawMark(g, Rectangle<float>(16.f, 16.f, 20.f, 20.f), c);
        const Font nf = text(15.f, true);
        g.setFont(nf); g.setColour(c.text);
        g.drawText("Corridor", Rectangle<float>(46.f, 0.f, 90.f, kTopBar - 1.f), Justification::centredLeft);
        g.setFont(text(15.f)); g.setColour(c.muted);
        g.drawText("Leveler", Rectangle<float>(46.f + widthOf(nf, "Corridor") + 5.f, 0.f, 80.f, kTopBar - 1.f), Justification::centredLeft);
        if (status.isNotEmpty() && statusArea.getWidth() > 60.f) {
            const bool full = statusArea.getWidth() >= 300.f;
            g.setColour(dot); g.fillEllipse(statusArea.getX(), statusArea.getCentreY() - 3.f, 6.f, 6.f);
            g.setFont(text(12.5f)); g.setColour(c.secondary);
            g.drawFittedText(full ? status : statusShort, statusArea.withTrimmedLeft(14.f).toNearestInt(), Justification::centredLeft, full ? 2 : 1, 0.92f);
        }
    }

private:
    const Pal*& pal;
};

// ---------------------------------------------------------------- first-run tip, floating over the level plot
class Tip : public Component {
public:
    explicit Tip(const Pal*& p) : pal(p) {
        ok.getProperties().set("kind", "primary");
        ok.onClick = [this] { if (onDismiss) onDismiss(); };
        addAndMakeVisible(ok);
        setTitle("Getting started");
    }
    std::function<void()> onDismiss;
    void resized() override { ok.setBounds(getWidth() - 16 - 76, (getHeight() - 32) / 2, 76, 32); }
    void paint(Graphics& g) override {
        const Pal& c = *pal;
        floating(g, c, getLocalBounds().toFloat().reduced(8.f, 6.f).withTrimmedTop(-6.f).withTrimmedBottom(10.f).withTrimmedLeft(-8.f).withTrimmedRight(-8.f));
        g.setFont(text(12.5f, true)); g.setColour(c.text);
        g.drawText("Getting started", Rectangle<int>(16, 12, getWidth() - 124, 18), Justification::centredLeft);
        g.setFont(text(12.5f)); g.setColour(c.secondary);
        g.drawFittedText("Set Target where you want your voice. Then lower Threshold until the room noise sits below its dashed line.",
                         Rectangle<int>(16, 32, getWidth() - 124, 36), Justification::topLeft, 2, 1.f);
    }

private:
    const Pal*& pal;
    PlainButton ok{"Got it"};
};

// ---------------------------------------------------------------- the Hold panel under the window
class Drawer : public Component {
public:
    Drawer(CorridorAudioProcessor& p, const Pal*& pal_) : proc(p), pal(pal_) {
        analyze.getProperties().set("kind", "primary");
        analyze.getProperties().set("fontSize", 14.0);
        analyze.setTitle("Analyze or lock");
        analyze.setTooltip("Shortcut A: analyze, then lock");
        analyze.onClick = [this] {
            if (proc.core().telemetry().analyzing.load()) proc.core().requestAnalyzeLock();
            else proc.core().requestAnalyzeStart();
        };
        addAndMakeVisible(analyze);
        setTitle("Analyze and hold");
    }
    std::vector<corridor::Snapshot> wave;
    PlainButton analyze{"Analyze"};
    Rectangle<float> panel() const { return {16.f, 0.f, float(getWidth()) - 32.f, float(getHeight()) - 16.f}; }
    void refresh() {
        const auto& t = proc.core().telemetry();
        const bool an = t.analyzing.load();
        analyze.setButtonText(an ? "Lock" : t.holdValid.load() ? "Analyze again" : "Analyze");
        repaint();
    }
    void resized() override { analyze.setBounds(32, 46, 168, 34); }
    void paint(Graphics& g) override {
        const Pal& c = *pal;
        const auto pr = panel();
        card(g, c, pr);
        const auto& t = proc.core().telemetry();
        g.setFont(text(15.f, true)); g.setColour(c.text);
        g.drawText("Analyze and hold", Rectangle<float>(32.f, 14.f, 220.f, 22.f), Justification::centredLeft);
        // what is happening, in words; the key figure in ink
        struct ReadLine { String text; bool key; };
        std::vector<ReadLine> lines;
        if (t.analyzing.load()) {
            lines = {{"Analyzing for " + String(t.analyzeSeconds.load(), 1) + " s", true},
                     {String(t.analyzeActiveSeconds.load(), 1) + " s above the threshold", false},
                     {"Locks by itself at 20 s", false}};
        } else if (t.analyzeFailed.load()) {
            lines = {{"Not enough sound above the threshold.", true}, {"Play a louder section and analyze again.", false}};
        } else if (t.holdValid.load()) {
            lines = {{"Holding " + fmtDb(t.holdGain.load(), 1, true) + " dB", true},
                     {"Measured " + fmtDb(t.holdMeasured.load(), 1) + " dB RMS", false},
                     {"over " + String(t.holdSeconds.load(), 1) + " s", false}};
        } else {
            lines = {{"Press Analyze, then play", true}, {"a typical section.", false}};
        }
        float y = 92.f;
        for (const auto& l : lines) {
            g.setFont(text(12.5f, l.key)); g.setColour(l.key ? c.text : c.muted);
            g.drawText(l.text, Rectangle<float>(32.f, y, 240.f, 16.f), Justification::centredLeft);
            y += 17.f;
        }
        // waveform: input peaks above the centre line, RMS below; the measured stretch in the accent
        const auto wr = Rectangle<float>(296.f, 14.f, pr.getRight() - 16.f - 296.f, pr.getBottom() - 14.f - 14.f);
        g.setFont(text(11.5f)); g.setColour(c.muted);
        g.drawText("Input, last 6 s", Rectangle<float>(wr.getX(), wr.getY(), 200.f, 16.f), Justification::centredLeft);
        g.drawText("Peak above the line, RMS below. Dashed: the threshold.", Rectangle<float>(wr.getRight() - 360.f, wr.getY(), 360.f, 16.f), Justification::centredRight);
        const auto plot = wr.withTrimmedTop(24.f);
        g.setColour(c.dark ? c.ground : c.raised); g.fillRect(plot);
        const float mid = std::round(plot.getCentreY()), half = plot.getHeight() * 0.5f - 6.f;
        auto amp = [](float db) { return jlimit(0.f, 1.f, (db + 66.f) / 60.f); };  // -66 dB at the centre, -6 at the edge
        g.setColour(c.track); g.fillRect(plot.getX(), mid, plot.getWidth(), 1.f);
        const float thr = proc.state().getRawParameterValue(ids::threshold)->load(), ta = amp(thr) * half;
        lineMark(g, Line<float>(plot.getX(), mid - ta, plot.getRight(), mid - ta), c.warning, true, 1.f);
        lineMark(g, Line<float>(plot.getX(), mid + ta, plot.getRight(), mid + ta), c.warning, true, 1.f);
        const int n = int(wave.size());
        const float step = (plot.getWidth() - 8.f) / float(kWaveEntries);
        for (int i = 0; i < n; ++i) {
            const auto& s = wave[size_t(i)];
            const bool act = s.inRms >= thr;
            g.setColour((s.analyzing ? c.accent.withMultipliedAlpha(0.55f) : c.inLine.withMultipliedAlpha(0.7f)).withMultipliedAlpha(act ? 1.f : 0.45f));
            const float x = plot.getRight() - 4.f - float(n - i) * step;
            const float up = amp(s.inPeak) * half, down = amp(s.inRms) * half;
            g.fillRect(x, mid - up, step + 0.4f, up + down);
        }
    }

private:
    CorridorAudioProcessor& proc;
    const Pal*& pal;
};

// ---------------------------------------------------------------- updates: About panel and prompt
class AboutPanel : public Component {
public:
    AboutPanel(updates::Checker& c, const Pal*& p) : checker(c), pal(p) {
        for (auto* b : {&action, &close}) addAndMakeVisible(*b);
        close.getProperties().set("icon", "close");
        close.getProperties().set("kind", "icon");
        close.setTitle("Close");
        close.setButtonText({});
        action.onClick = [this] { if (checker.known().valid()) checker.install(); else checker.check(true); };
        close.onClick = [this] { setVisible(false); };
        link.setFont(text(12.5f), false, Justification::centredLeft);
        addAndMakeVisible(link);
    }
    void refresh() {
        const auto r = checker.known();
        const auto ph = checker.phase();
        action.setButtonText(ph == updates::Checker::Phase::Checking ? "Checking..."
                             : ph == updates::Checker::Phase::Downloading ? "Downloading " + String(int(checker.progress() * 100.f)) + "%"
                             : r.valid() ? "Update to " + r.version : "Check for updates");
        action.setEnabled(ph == updates::Checker::Phase::Idle);
        action.getProperties().set("icon", r.valid() ? "download" : "");
        action.getProperties().set("kind", r.valid() ? "primary" : "control");
        link.setURL(URL(r.valid() ? r.page : String(updates::kReleasesPage)));
        link.setColour(HyperlinkButton::textColourId, pal->text);
        repaint();
    }
    void resized() override {
        close.setBounds(getWidth() - 48, 18, 30, 30);
        action.setBounds(24, getHeight() - 58, 180, 32);
        link.setButtonText("Release page");
        link.setBounds(220, getHeight() - 58, 120, 32);
    }
    void paint(Graphics& g) override {
        const Pal& c = *pal;
        floating(g, c, getLocalBounds().toFloat().reduced(8.f));
        drawMark(g, Rectangle<float>(24.f, 24.f, 20.f, 20.f), c);
        g.setColour(c.text); g.setFont(text(15.f, true));
        g.drawText("Corridor Leveler", Rectangle<float>(54.f, 20.f, 160.f, 28.f), Justification::centredLeft);
        g.setFont(num(12.5f)); g.setColour(c.muted);
        g.drawText(updates::currentVersion(), Rectangle<float>(54.f + widthOf(text(15.f, true), "Corridor Leveler") + 8.f, 20.f, 100.f, 28.f), Justification::centredLeft);
        g.setFont(text(12.5f)); g.setColour(c.text);
        g.drawFittedText(checker.status(), Rectangle<int>(24, 58, getWidth() - 48, 36), Justification::topLeft, 2);
        const String msg = checker.message();
        g.setColour(c.muted); g.setFont(text(11.5f));
        g.drawFittedText(msg.isNotEmpty() ? msg : "The check is a plain request to GitHub. Nothing about you or your computer is sent.",
                         Rectangle<int>(24, 96, getWidth() - 48, 32), Justification::topLeft, 2);
    }

private:
    updates::Checker& checker;
    const Pal*& pal;
    PlainButton action{"Check for updates"}, close{"x"};
    HyperlinkButton link{"Release page", URL(updates::kReleasesPage)};
};

class UpdatePrompt : public Component {
public:
    UpdatePrompt(updates::Checker& c, const Pal*& p) : checker(c), pal(p) {
        for (auto* b : {&update, &ignore}) { b->getProperties().set("fontSize", 13.0); addAndMakeVisible(*b); }
        update.getProperties().set("kind", "primary");
        update.getProperties().set("icon", "download");
        update.onClick = [this] { checker.install(); };
        ignore.onClick = [this] { checker.ignoreKnown(); };
        setWantsKeyboardFocus(true);
    }
    void refresh() {
        const bool busy = checker.phase() == updates::Checker::Phase::Downloading;
        update.setEnabled(!busy); ignore.setEnabled(!busy);
        repaint();
    }
    Rectangle<int> box() const { return getLocalBounds().withSizeKeepingCentre(480, 196); }
    void resized() override {
        const auto b = box();
        update.setBounds(b.getX() + 24, b.getBottom() - 56, 124, 34);
        ignore.setBounds(b.getX() + 160, b.getBottom() - 56, 96, 34);
    }
    void mouseDown(const MouseEvent& e) override {
        if (!box().contains(e.getPosition()) && checker.phase() != updates::Checker::Phase::Downloading) checker.dismissPrompt();
    }
    bool keyPressed(const KeyPress& k) override {
        if (k == KeyPress::escapeKey && checker.phase() != updates::Checker::Phase::Downloading) { checker.dismissPrompt(); return true; }
        return false;
    }
    void paint(Graphics& g) override {
        const Pal& c = *pal;
        g.fillAll(Colours::black.withAlpha(c.dark ? 0.55f : 0.35f));
        const auto b = box().toFloat();
        floating(g, c, b);
        const auto r = checker.known();
        g.setColour(c.text); g.setFont(text(15.f, true));
        g.drawText("Version " + r.version + " is available", b.reduced(24.f).withHeight(28.f), Justification::centredLeft);
        g.setFont(text(12.5f)); g.setColour(c.secondary);
        String body;
        if (checker.phase() == updates::Checker::Phase::Downloading)
            body = "Downloading " + String(int(checker.progress() * 100.f)) + "%. The installer opens when it's done.";
        else {
            const String size = r.bytes > 0 ? " (" + String(double(r.bytes) / 1048576.0, 1) + " MB)" : String();
            body = "You have " + updates::currentVersion() + ". Update downloads the new version" + size +
                   " and opens its installer. When it asks, close OBS or your DAW. Your settings and sessions are kept.";
            if (checker.message().isNotEmpty()) body = checker.message();
        }
        g.drawFittedText(body, b.reduced(24.f).withTrimmedTop(38.f).withHeight(60.f).toNearestInt(), Justification::topLeft, 3);
        if (checker.phase() == updates::Checker::Phase::Downloading) {
            const auto bar = Rectangle<float>(b.getX() + 24.f, b.getBottom() - 86.f, b.getWidth() - 48.f, 6.f);
            g.setColour(c.track); g.fillRoundedRectangle(bar, 3.f);
            g.setColour(c.accent); g.fillRoundedRectangle(bar.withWidth(bar.getWidth() * checker.progress()), 3.f);
        }
    }

private:
    updates::Checker& checker;
    const Pal*& pal;
    PlainButton update{"Update"}, ignore{"Ignore"};
};

// per-user settings (the one-time tip): opened when needed and closed straight away,
// so nothing outlives the plugin
PropertiesFile::Options settingsOptions() {
    PropertiesFile::Options o;
    o.applicationName = "settings";
    o.filenameSuffix = "settings";
    o.folderName = "CorridorLeveler";
    o.osxLibrarySubFolder = "Application Support";
    return o;
}
bool tipSeen() { PropertiesFile f(settingsOptions()); return f.getBoolValue("tipSeen", false); }
void markTipSeen() { PropertiesFile f(settingsOptions()); f.setValue("tipSeen", true); f.saveIfNeeded(); }

}  // namespace

// ---------------------------------------------------------------- content (design size)
class CorridorContent : public Component, private ChangeListener {
public:
    explicit CorridorContent(CorridorAudioProcessor& p)
        : proc(p), pal(&kDark), scene(p, pal, geo), readouts(pal), header(pal),
          threshold(p, ids::threshold, "Threshold", [](double v) { return fmtDb(float(v)) + " dB"; }, "thr"),
          response(p, ids::response, "Response", [](double v) { return String(roundToInt(v)) + " ms" + kDot + speedWord(v); }, "", {"Fast", "Slow"}),
          target(p, ids::target, "Target", [&p](double v) { return fmtDb(float(v)) + levelUnit(p); }, "data"),
          range(p, ids::range, "Range", [](double v) { return kPlusMinus + fmtDb(float(v)) + " dB"; }, ""),
          ceiling(p, ids::ceiling, "Ceiling", [](double v) { return fmtDb(float(v)) + " dBFS"; }, "ceil"),
          knee(p, ids::knee, "Knee", [](double v) { return v < 0.05 ? String("Hard") : fmtDb(float(v), 1) + " dB"; }),
          rise(p, ids::rise, "Rise", [](double v) { return String(roundToInt(v)) + " ms"; }),
          fall(p, ids::fall, "Fall", [](double v) { return String(roundToInt(v)) + " ms"; }),
          trim(p, ids::trim, "Trim", [](double v) { return fmtDb(float(v), 1, true) + " dB"; }, true),
          ab({"A", "B"}), rideTabs({"Ride", "Hold"}), tip(pal), drawer(p, pal), about(*checker, pal), prompt(*checker, pal) {
        look.pal = pal;
        look.apply();
        setLookAndFeel(&look);
        setWantsKeyboardFocus(true);

        addAndMakeVisible(scene);
        addAndMakeVisible(readouts);
        addAndMakeVisible(header);
        for (auto* k : {&threshold, &response, &target, &range, &ceiling}) addAndMakeVisible(*k);
        for (auto* m : {&knee, &rise, &fall, &trim}) addAndMakeVisible(*m);
        knee.slider.setTooltip("Knee: how gently the correction eases in above the threshold. Hard: all at once; 12 dB: it reaches full size 12 dB above the threshold.");
        rise.slider.setTooltip("Rise: how fast quiet passages are lifted");
        fall.slider.setTooltip("Fall: how fast loud passages are pulled down. A slow rise and a fast fall suit voice.");
        trim.slider.setTooltip("Output trim: a final change after the leveler, still under the ceiling");
        // Ride / Hold: tabs in the top bar, beside A / B
        rideTabs.setTitle("Ride or Hold");
        rideTabs.setTooltip("Ride: the gain follows the level continuously. Hold: analyze a section, then hold one fixed correction.");
        rideTabs.slotWidth = 50.f;
        rideTabs.pal = [this]() -> const Pal& { return *pal; };
        rideTabs.onSelect = [this](int i) { setParam(ids::mode, float(i)); };
        addAndMakeVisible(rideTabs);
        // the bottom bar: label-and-value buttons at its left, the window-size menu at its end
        easeBtn.getProperties().set("kind", "bar");
        easeBtn.setTitle("Return to 0 dB in silence");
        easeBtn.setTooltip("Off: the gain freezes below the threshold. On: after 2 s of silence it glides back to 0 dB.");
        easeBtn.onClick = [this] { setParam(ids::ease, proc.state().getRawParameterValue(ids::ease)->load() > 0.5f ? 0.f : 1.f); };
        addAndMakeVisible(easeBtn);
        detectBtn.getProperties().set("kind", "bar");
        detectBtn.setTitle("Target measures RMS or peak");
        detectBtn.setTooltip("RMS: the average loudness lands on the target. Peak: the highest peaks land on the target.");
        detectBtn.onClick = [this] { setParam(ids::detect, peakMode(proc) ? 0.f : 1.f); };
        addAndMakeVisible(detectBtn);
        sizeBtn.getProperties().set("kind", "icon"); sizeBtn.getProperties().set("icon", "resize");
        sizeBtn.setButtonText({});
        sizeBtn.setTitle("Window size"); sizeBtn.setTooltip("Window size: compact, small, medium or large");
        sizeBtn.onClick = [this] { showSizes(); };
        addAndMakeVisible(sizeBtn);
        // Auto threshold: a small AUTO button at the Threshold dial's top left, gold while it is on
        autoBtn.getProperties().set("kind", "chip");
        autoBtn.setTitle("Auto threshold");
        autoBtn.setTooltip("Auto threshold: listens to the room and keeps the threshold 10 dB above its noise floor. Turning the dial or dragging the line sets it by hand again.");
        autoBtn.onClick = [this] { setParam(ids::autoThreshold, proc.state().getRawParameterValue(ids::autoThreshold)->load() > 0.5f ? 0.f : 1.f); };
        addAndMakeVisible(autoBtn);
        {   // turning the Threshold dial by hand takes it off Auto, starting from the value Auto had found
            auto prev = threshold.slider.onDragStart;
            threshold.slider.onDragStart = [this, prev] {
                if (prev) prev();
                if (proc.state().getRawParameterValue(ids::autoThreshold)->load() > 0.5f) {
                    if (auto* a = proc.state().getParameter(ids::autoThreshold)) { a->beginChangeGesture(); a->setValueNotifyingHost(0.f); a->endChangeGesture(); }
                }
            };
        }

        // top bar controls
        presetBtn.getProperties().set("trailing", "chevron-down");
        presetBtn.setTitle("Presets");
        presetBtn.onClick = [this] { showPresets(); };
        addAndMakeVisible(presetBtn);
        ab.setTitle("Settings A or B");
        ab.slotWidth = 30.f;
        ab.pal = [this]() -> const Pal& { return *pal; };
        ab.onSelect = [this](int i) { proc.switchSlot(i); };
        addAndMakeVisible(ab);
        for (auto* b : {&undoBtn, &redoBtn}) { b->getProperties().set("kind", "icon"); b->setButtonText({}); addAndMakeVisible(*b); }
        undoBtn.getProperties().set("icon", "undo"); undoBtn.setTitle("Undo"); undoBtn.setTooltip("Undo (Ctrl+Z)");
        redoBtn.getProperties().set("icon", "redo"); redoBtn.setTitle("Redo"); redoBtn.setTooltip("Redo (Ctrl+Shift+Z)");
        undoBtn.onClick = [this] { proc.undo.undo(); };
        redoBtn.onClick = [this] { proc.undo.redo(); };
        bypassBtn.getProperties().set("kind", "control"); bypassBtn.getProperties().set("danger", true);
        bypassBtn.setTitle("Bypass"); bypassBtn.setTooltip("Bypass (B). Keeps the same latency, so nothing jumps.");
        addAndMakeVisible(bypassBtn);
        bypassBtn.setClickingTogglesState(true);
        bypassBtn.onPress = [this] { proc.undo.beginNewTransaction(); };
        bypassAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(p.state(), ids::bypass, bypassBtn);
        aboutBtn.getProperties().set("kind", "plain");
        aboutBtn.setTitle("About Corridor Leveler and updates");
        aboutBtn.setTooltip("Version " + updates::currentVersion() + " and updates");
        aboutBtn.onClick = [this] { about.refresh(); about.setVisible(!about.isVisible()); about.toFront(false); };
        aboutBtn.setAlpha(0.f);  // the header draws the name; the button only takes the click
        addAndMakeVisible(aboutBtn);
        updateBtn.getProperties().set("icon", "download");
        updateBtn.getProperties().set("fontSize", 12.5);
        updateBtn.onClick = [this] { checker->showPrompt(); };  // asks first: Update or Ignore
        addChildComponent(updateBtn);

        // the one-time tip
        tip.setVisible(!p.tipDismissedThisRun && !tipSeen());
        tip.onDismiss = [this] { tip.setVisible(false); proc.tipDismissedThisRun = true; markTipSeen(); };
        addChildComponent(tip);

        addChildComponent(drawer);
        addChildComponent(about);
        addChildComponent(prompt);
        checker->addChangeListener(this);
        checker->check(false);  // silent; at most one prompt per host session
        setSize(CorridorEditor::designW, CorridorEditor::designH);
        sendLookAndFeelChange();
        addMouseListener(this, true);  // a click anywhere lets Ctrl+Z and A reach the window
    }
    void mouseDown(const MouseEvent&) override {
        if (auto* f = Component::getCurrentlyFocusedComponent(); f == nullptr || !isParentOf(f)) grabKeyboardFocus();
    }
    ~CorridorContent() override { checker->removeChangeListener(this); setLookAndFeel(nullptr); }

    std::function<void(bool)> onDrawerChange;
    std::function<void(int, int)> onSizeRequest;  // the size menu asks the editor for a window size

    void setParam(const char* id, float v) {
        proc.undo.beginNewTransaction();
        if (auto* prm = proc.state().getParameter(id)) { prm->beginChangeGesture(); prm->setValueNotifyingHost(prm->convertTo0to1(v)); prm->endChangeGesture(); }
    }
    // the window sizes; dragging the corner still sizes the window freely
    void showSizes() {
        struct Size { const char* name; int w, h; };
        static const Size sizes[] = {{"Compact", 1120, kCompactH}, {"Small", 860, 540}, {"Medium", 1120, 630}, {"Large", 1440, 860}};
        const int W = getWidth(), H = getHeight() - drawerSpace;
        PopupMenu m;
        m.addSectionHeader("Window size");
        for (int i = 0; i < 4; ++i) m.addItem(i + 1, sizes[i].name, true, (i == 0 && H < kCompactBelow) || (W == sizes[i].w && H == sizes[i].h));
        m.showMenuAsync(PopupMenu::Options().withTargetComponent(&sizeBtn).withMinimumWidth(160), [this](int r) {
            if (r > 0 && onSizeRequest) onSizeRequest(sizes[r - 1].w, sizes[r - 1].h);
        });
    }
    int drawerSpace = 0;  // the height the Hold panel takes at the bottom, set by the editor

    void changeListenerCallback(ChangeBroadcaster*) override {
        const auto r = checker->known();
        updateBtn.setVisible(r.valid());
        updateBtn.setButtonText(checker->phase() == updates::Checker::Phase::Downloading
                                    ? "Downloading " + String(int(checker->progress() * 100.f)) + "%"
                                    : "Update to " + r.version);
        const bool showPrompt = checker->promptVisible() || (checker->phase() == updates::Checker::Phase::Downloading && prompt.isVisible());
        prompt.setVisible(showPrompt && r.valid());
        if (prompt.isVisible()) { prompt.toFront(true); prompt.refresh(); }
        about.refresh();
        resized();
    }

    void showPresets() {
        PopupMenu m;
        m.addSectionHeader("Presets");
        const auto& list = CorridorAudioProcessor::presets();
        for (int i = 0; i < int(list.size()); ++i) m.addItem(i + 1, list[size_t(i)].name, true, proc.presetName == list[size_t(i)].name);
        m.showMenuAsync(PopupMenu::Options().withTargetComponent(&presetBtn).withMinimumWidth(210),
                        [this](int r) { if (r > 0) proc.applyPreset(r - 1); });
    }

    bool keyPressed(const KeyPress& k) override {
        const auto mods = k.getModifiers();
        const int code = k.getKeyCode();
        if (mods.isCommandDown() && (code == 'Z' || code == 'z')) { mods.isShiftDown() ? proc.undo.redo() : proc.undo.undo(); return true; }
        if (mods.isCommandDown() && (code == 'Y' || code == 'y')) { proc.undo.redo(); return true; }
        if (!mods.isAnyModifierKeyDown() && (code == 'A' || code == 'a') && drawer.isVisible()) { drawer.analyze.triggerClick(); return true; }
        if (!mods.isAnyModifierKeyDown() && (code == 'B' || code == 'b')) { setParam(ids::bypass, proc.state().getRawParameterValue(ids::bypass)->load() > 0.5f ? 0.f : 1.f); return true; }
        return false;
    }

    // a plain edge round the window, lighter than the ground, so it stands apart from a black host
    void paintOverChildren(Graphics& g) override { g.setColour(kFrame); g.drawRect(getLocalBounds().toFloat(), 1.5f); }

    void resized() override {
        const int W = getWidth(), H = getHeight() - drawerSpace;
        geo.layout(float(W), float(H));
        scene.setBounds(0, 0, W, H);
        header.setBounds(0, 0, W, int(kTopBar));
        // top bar, left to right: name (About), preset, A / B, Ride / Hold, undo, redo, update, the status ... bypass
        aboutBtn.setBounds(12, 8, 160, 36);
        const bool narrow = W < 1000;
        const int presetW = narrow ? 124 : 172, gap = narrow ? 16 : 24, abX = 196 + presetW + gap;
        presetBtn.setBounds(196, 11, presetW, 30);
        ab.setBounds(abX, 0, 60, int(kTopBar));        // their bottom edges are the top bar's rule
        rideTabs.setBounds(abX + 64, 0, 104, int(kTopBar));
        undoBtn.setBounds(abX + 176, 11, 30, 30);
        redoBtn.setBounds(abX + 210, 11, 30, 30);
        int statusX = abX + 256;
        const int bypassW = narrow ? 88 : 100;
        bypassBtn.setBounds(W - 16 - bypassW, 11, bypassW, 30);
        const int statusRight = bypassBtn.getX() - 24;  // nothing crowds Bypass
        if (updateBtn.isVisible()) { updateBtn.setBounds(statusX, 11, 150, 30); statusX += 162; }
        header.statusArea = statusRight - statusX >= 110 ? Rectangle<float>(float(statusX), 6.f, float(statusRight - statusX), kTopBar - 13.f)
                                                         : Rectangle<float>();
        // the dial row: five dials gathered in the middle of the graph at one spacing (closer together on a narrow
        // window). Under them, the small arcs that refine each one: Knee under Threshold (it softens the
        // threshold), Rise under Response and Fall under Target (how fast it moves towards the target), Trim
        // under Ceiling (the last step before it)
        const auto d = geo.dials;
        const int slot = jlimit(108, 120, int(d.getWidth() / 5.f)), dy = int(d.getY());  // Pro-C's spacing: about 118 px
        int x = int(d.getCentreX()) - slot * 5 / 2;
        auto place = [&](Knob& k) { k.setBounds(x, dy, slot, Knob::kHeight); x += slot; return k.getX(); };
        const int xThr = place(threshold), xResp = place(response), xTgt = place(target);
        autoBtn.setBounds(xThr + (slot - Knob::kDial) / 2 - 22, dy - 2, 40, 18);
        place(range); const int xCeil = place(ceiling);
        const int my = dy + Knob::kHeight + 2, mw = jmin(slot - 14, 100);
        knee.setBounds(xThr + (slot - mw) / 2, my, mw, 36);
        rise.setBounds(xResp + (slot - mw) / 2, my, mw, 36);
        fall.setBounds(xTgt + (slot - mw) / 2, my, mw, 36);
        trim.setBounds(xCeil + (slot - mw) / 2, my, mw, 36);
        // the bottom bar
        const auto b = geo.bar.toNearestInt();
        readouts.setBounds(b);
        easeBtn.setBounds(b.getX() + 8, b.getY() + 1, 200, b.getHeight() - 1);
        detectBtn.setBounds(easeBtn.getRight() + 8, b.getY() + 1, 120, b.getHeight() - 1);
        sizeBtn.setBounds(b.getRight() - 34, b.getY() + 2, 24, 24);
        tip.setVisible(tip.isVisible() && !geo.compact);
        tip.setBounds(int(geo.px0) + 24, int(geo.gt) + 20, jmin(500, int(geo.px1 - geo.px0) - 48), 92);
        about.setBounds(8, 46, 420, 196);
        prompt.setBounds(getLocalBounds());
        drawer.setBounds(0, H, W, CorridorEditor::drawerH);
    }

    void tick() {
        auto& dsp = proc.core();
        const auto& t = dsp.telemetry();
        const int n = dsp.copyHistory(scratch, kHist);
        scene.hist.assign(scratch, scratch + n);
        scene.analyzing = t.analyzing.load() && proc.state().getRawParameterValue(ids::mode)->load() > 0.5f;  // only Hold measures
        scene.analyzeSeconds = t.analyzeSeconds.load();

        const bool byp = proc.state().getRawParameterValue(ids::bypass)->load() > 0.5f;
        scene.bypassed = byp;
        scene.in = {t.inPeakL.load(), t.inPeakR.load(), t.inPeakHold.load()};
        scene.out = byp ? scene.in : MeterVals{t.outPeakL.load(), t.outPeakR.load(), t.outPeakHold.load()};
        // the level the engine steers (what From target and the Target dial's live dot compare)
        const bool pkMode = peakMode(proc);
        const float steered = t.levelValid.load() ? t.level.load() + (byp ? 0.f : t.gain.load()) : (pkMode ? t.outPk.load() : t.outRms.load());
        target.setLive(steered);
        threshold.setLive(t.inRms.load());
        {
            const bool autoOn = proc.state().getRawParameterValue(ids::autoThreshold)->load() > 0.5f;
            autoBtn.setToggleState(autoOn, dontSendNotification);
            threshold.slider.getProperties().set("auto", autoOn);
            threshold.slider.getProperties().set("autoValue", t.threshold.load());
        }
        const int det = pkMode ? 1 : 0;
        if (det != lastDetect) { target.repaint(); lastDetect = det; }  // its value shows the unit
        detectBtn.setButtonText(String("Target|") + (pkMode ? "Peak" : "RMS"));
        const bool easeOn = proc.state().getRawParameterValue(ids::ease)->load() > 0.5f;
        easeBtn.setButtonText(String("Return to 0 dB in silence|") + (easeOn ? "On" : "Off"));
        easeBtn.setToggleState(easeOn, dontSendNotification);
        bypassBtn.setButtonText(byp ? "Bypassed" : "Bypass");
        scene.emphasis = target.inUse() ? ids::target : threshold.inUse() ? ids::threshold : ceiling.inUse() ? ids::ceiling : nullptr;

        const bool holdMode = proc.state().getRawParameterValue(ids::mode)->load() > 0.5f;
        ab.setSelected(proc.slot);
        presetBtn.setButtonText(proc.presetName + (proc.presetEdited() ? " (edited)" : ""));
        undoBtn.setEnabled(proc.undo.canUndo());
        redoBtn.setEnabled(proc.undo.canRedo());
        rideTabs.setSelected(holdMode ? 1 : 0);

        if (holdMode != drawer.isVisible()) {
            drawer.setVisible(holdMode);
            if (onDrawerChange) onDrawerChange(holdMode);
        }
        if (holdMode) {
            const int w = jmin(n, kWaveEntries);
            drawer.wave.assign(scratch + (n - w), scratch + n);
            drawer.refresh();
        }

        // readouts
        const float g = byp ? 0.f : t.gain.load();
        const float out = steered;
        readouts.peak = pkMode;
        readouts.outLevel = out;
        readouts.gain = g;
        {   // how far from the target (the bottom bar) and the short status, both from the engine's own state
            const float tgt = proc.state().getRawParameterValue(ids::target)->load(), thr = proc.state().getRawParameterValue(ids::threshold)->load();
            const bool active = !holdMode && !byp && t.inRms.load() >= thr && out > kSilent;
            const float dist = out - tgt;
            // the verdict comes from the engine's own state, so it always agrees with the status sentence
            const auto st = corridor::State(t.state.load());
            const bool onTarget = st == corridor::State::OnTarget;
            const String way = st == corridor::State::Boosting ? "Lifting" : st == corridor::State::Cutting ? "Lowering"
                             : st == corridor::State::Ceiling ? "Held by the ceiling" : st == corridor::State::Range ? "At the range"
                             : st == corridor::State::Returning ? "Returning to 0 dB" : "Measuring";
            readouts.fromLive = active;
            readouts.fromTarget = dist;
            readouts.onTarget = active && onTarget;
            header.statusShort = byp ? String("Bypassed")
                               : holdMode ? (t.holdValid.load() ? "Holding " + fmtDb(t.holdGain.load(), 1, true) + " dB" : String("Hold"))
                               : !active ? String("Below threshold")
                               : (onTarget ? String("On target") : way) + kDot + fmtDb(g, 1, true) + " dB";
        }
        const double fs = dsp.sampleRate();
        readouts.latency = String(1000.0 * dsp.latencySamples() / fs, 1);

        header.status = sentence(byp, holdMode);
        header.dot = stateColour(byp, holdMode);
        header.setTitle("Status");
        header.setDescription(header.status);  // screen readers hear the full sentence
        header.setTooltip(header.status + "\nLatency " + readouts.latency + " ms (" + String(dsp.latencySamples()) + " samples at " + String(fs / 1000.0, 1) + " kHz).");

        repaint();
    }

    Colour stateColour(bool byp, bool holdMode) const {
        const Pal& c = *pal;
        if (byp) return c.negative;
        if (holdMode) return c.text;
        switch (corridor::State(proc.core().telemetry().state.load())) {
            case corridor::State::OnTarget: return c.accent;
            case corridor::State::Boosting:
            case corridor::State::Cutting: return c.secondary;
            case corridor::State::Ceiling: return c.negative;
            case corridor::State::Range: return kNearCeiling;
            case corridor::State::Returning: return c.secondary;
            case corridor::State::Waiting:
            case corridor::State::Held:
            case corridor::State::Analyzing:
            case corridor::State::Unset:
            default: return c.muted;
        }
    }

    // the status as one plain sentence; its figures are the same values the readouts show
    String sentence(bool byp, bool holdMode) const {
        const auto& t = proc.core().telemetry();
        auto& st = proc.state();
        const float in = peakMode(proc) ? t.inPk.load() : t.inRms.load(), g = t.gain.load();
        const float tgt = st.getRawParameterValue(ids::target)->load();
        const float thr = st.getRawParameterValue(ids::threshold)->load();
        const float cei = st.getRawParameterValue(ids::ceiling)->load();
        const float rng = st.getRawParameterValue(ids::range)->load();
        if (byp) return "Bypassed. The audio passes through unchanged, still delayed by the latency so nothing jumps.";
        if (holdMode) {
            if (t.analyzing.load())
                return "Analyzing: " + String(t.analyzeSeconds.load(), 1) + " s, " + String(t.analyzeActiveSeconds.load(), 1) +
                       " s above the threshold. Press Lock after a typical section; it locks by itself at 20 s.";
            if (t.analyzeFailed.load()) return "Not enough sound above the threshold. Play a louder section, or lower the threshold, and analyze again.";
            if (t.holdValid.load()) {
                const int lim = t.holdLimit.load();
                return "Holding " + fmtDb(t.holdGain.load(), 1, true) + " dB, measured at " + fmtDb(t.holdMeasured.load(), 1) + " dB RMS over " +
                       String(t.holdSeconds.load(), 1) + " s." + (lim == 1 ? " Limited by the ceiling." : lim == 2 ? " Limited by the range." : "");
            }
            return "Holding " + fmtDb(g, 1, true) + " dB. Play a typical section and press Analyze.";
        }
        switch (corridor::State(t.state.load())) {
            case corridor::State::OnTarget:
                return "On target with " + fmtDb(g, 1, true) + " dB applied." +
                       (t.percussive.load() ? " Percussive material: following the groove, not single hits." : "");
            case corridor::State::Boosting: return "Coming in at " + fmtDb(in, 1) + levelUnit(proc) + ", below the " + fmtDb(tgt, 1) + " dB target. Lifting it, " + fmtDb(g, 1, true) + " dB so far.";
            case corridor::State::Cutting: return "Coming in at " + fmtDb(in, 1) + levelUnit(proc) + ", above the " + fmtDb(tgt, 1) + " dB target. Lowering it, " + fmtDb(g, 1, true) + " dB so far.";
            case corridor::State::Ceiling: return "More boost would push peaks over " + String(int(corridor::kPeakLimitDb)) + " dB into the " + fmtDb(cei, 1) + " dBFS ceiling's limiter. Held at " + fmtDb(g, 1, true) + " dB.";
            case corridor::State::Range: return "It needs more than the " + kPlusMinus + String(rng, 1) + " dB range allows. Held at " + fmtDb(g, 1, true) + " dB.";
            case corridor::State::Returning: return "Silent for over 2 s. Returning to 0 dB, now " + fmtDb(g, 1, true) + " dB.";
            case corridor::State::Waiting:
            case corridor::State::Held:
            case corridor::State::Analyzing:
            case corridor::State::Unset:
            default:
                return t.inRms.load() < thr ? "Below the " + fmtDb(thr, 1) + " dB threshold: silence, breaths or noise. Not adjusting; the gain stays at " + fmtDb(g, 1, true) + " dB."
                                : "Sound just started. Measuring it before acting.";
        }
    }

private:
    CorridorAudioProcessor& proc;
    SharedResourcePointer<FontSet> fontHold;  // the typefaces live as long as the window
    const Pal* pal;
    Geo geo;  // declared before everything that reads it
    Look look;
    Scene scene;
    Readouts readouts;
    Header header;
    Knob threshold, response, target, range, ceiling;
    MiniArc knee, rise, fall, trim;
    Tabs ab, rideTabs;
    PlainButton presetBtn{"Default"}, undoBtn{"Undo"}, redoBtn{"Redo"}, bypassBtn{"Bypass"};
    PlainButton easeBtn{"Return to 0 dB in silence|Off"}, detectBtn{"Target|RMS"}, sizeBtn{""}, autoBtn{"AUTO"};
    int lastDetect = -1;
    PlainButton aboutBtn{""}, updateBtn{"Update"};
    Tip tip;
    Drawer drawer;
    TooltipWindow tooltips{this, 600};
    SharedResourcePointer<updates::Checker> checker;  // declared before the panels that use it
    AboutPanel about;
    UpdatePrompt prompt;
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> bypassAtt;
    corridor::Snapshot scratch[kHist];
};

// ---------------------------------------------------------------- editor
CorridorEditor::CorridorEditor(CorridorAudioProcessor& p) : AudioProcessorEditor(&p), proc(p) {
    const int savedW = p.editorWidth, savedH = p.editorHeight;  // read first: setting limits triggers resized()
    content = std::make_unique<CorridorContent>(p);
    content->onDrawerChange = [this](bool open) { applyDrawer(open); };
    content->onSizeRequest = [this](int w, int h) { setSize(jlimit(minW, maxW, w), jlimit(minH, maxH, h) + drawerSpace()); };
    addAndMakeVisible(*content);
    setResizable(true, true);
    setWantsKeyboardFocus(false);
    size0 = {jlimit(minW, maxW, savedW), jlimit(minH, maxH, savedH)};
    drawerOpen = p.state().getRawParameterValue(ids::mode)->load() > 0.5f;
    applyDrawer(drawerOpen);
    content->tick();  // fill the window before it is first shown
    startTimerHz(30);
}

CorridorEditor::~CorridorEditor() { stopTimer(); }

int CorridorEditor::drawerSpace() const { return drawerOpen ? drawerH : 0; }

// Hold mode opens the analysis panel under the window: the window grows by its height and keeps its width.
// The window resizes freely; its contents are laid out again at the new size, never scaled.
void CorridorEditor::applyDrawer(bool open) {
    const int mainH = getHeight() > 0 ? getHeight() - drawerSpace() : size0.y;
    const int w = getWidth() > 0 ? getWidth() : size0.x;
    drawerOpen = open;
    setResizeLimits(minW, minH + drawerSpace(), maxW, maxH + drawerSpace());
    setSize(w, mainH + drawerSpace());
    resized();
}

void CorridorEditor::paint(Graphics& g) { g.fillAll(kDark.ground); }

void CorridorEditor::resized() {
    content->drawerSpace = drawerSpace();
    content->setBounds(getLocalBounds());
    if (getWidth() > 0) { proc.editorWidth = getWidth(); proc.editorHeight = getHeight() - drawerSpace(); }
}

void CorridorEditor::timerCallback() { content->tick(); }

