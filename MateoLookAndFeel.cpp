#include "MateoLookAndFeel.h"
#include <cmath>

namespace mateo::ui
{
using namespace juce;

Colour col::voice (int index)
{
    static const Colour c[5] = { Colour (0xfff6c445), Colour (0xff4fe0a8), Colour (0xff4fc8f6),
                                 Colour (0xffbd98ff), Colour (0xffffa36e) };
    return c[jlimit (0, 4, index)];
}

Font font (float height, bool bold)
{
    return Font (FontOptions (height, bold ? Font::bold : Font::plain));
}

//==============================================================================
void drawScrew (Graphics& g, Point<float> c, float r, float angle)
{
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillEllipse (c.x - r + 0.8f, c.y - r + 1.5f, r * 2.0f, r * 2.0f);
    ColourGradient grad (Colour (0xfff4f1ec), c.x - r * 0.6f, c.y - r * 0.7f,
                         Colour (0xff6d6a66), c.x + r * 0.7f, c.y + r * 0.8f, false);
    g.setGradientFill (grad);
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 0.8f);
    const auto d = Point<float> (std::cos (angle), std::sin (angle)) * (r * 0.75f);
    g.setColour (Colour (0xff3b3836));
    g.drawLine (Line<float> (c - d, c + d), 1.6f);
    g.setColour (Colours::white.withAlpha (0.35f));
    g.drawLine (Line<float> (c - d * 0.9f + Point<float> (0.4f, 0.6f), c + d * 0.9f + Point<float> (0.4f, 0.6f)), 0.6f);
}

void drawInset (Graphics& g, Rectangle<float> a, float corner)
{
    g.setColour (Colours::black.withAlpha (0.26f));
    g.fillRoundedRectangle (a, corner);
    ColourGradient shade (Colours::black.withAlpha (0.28f), a.getX(), a.getY(),
                          Colours::transparentBlack, a.getX(), a.getY() + 14.0f, false);
    g.setGradientFill (shade);
    g.fillRoundedRectangle (a, corner);
    g.setColour (Colours::black.withAlpha (0.45f));
    g.drawRoundedRectangle (a.reduced (0.5f), corner, 1.0f);
    g.setColour (Colours::white.withAlpha (0.09f));
    g.drawLine (a.getX() + corner, a.getBottom() + 0.5f, a.getRight() - corner, a.getBottom() + 0.5f, 1.0f);
}

void drawLed (Graphics& g, Rectangle<float> a, Colour c, bool on)
{
    const auto centre = a.getCentre();
    const float r = jmin (a.getWidth(), a.getHeight()) * 0.5f;
    if (on)
    {
        ColourGradient glow (c.withAlpha (0.55f), centre.x, centre.y, c.withAlpha (0.0f), centre.x + r * 1.9f, centre.y, true);
        g.setGradientFill (glow);
        g.fillEllipse (a.expanded (r * 0.9f));
    }
    g.setColour (Colours::black.withAlpha (0.6f));
    g.fillEllipse (a.expanded (1.2f));
    ColourGradient body (on ? c.brighter (0.9f) : c.darker (2.2f), centre.x - r * 0.3f, centre.y - r * 0.4f,
                         on ? c : c.darker (3.5f), centre.x + r * 0.6f, centre.y + r * 0.7f, true);
    g.setGradientFill (body);
    g.fillEllipse (a);
    g.setColour (Colours::white.withAlpha (on ? 0.7f : 0.2f));
    g.fillEllipse (centre.x - r * 0.45f, centre.y - r * 0.6f, r * 0.5f, r * 0.35f);
}

void drawMeter (Graphics& g, Rectangle<float> a, float level, Colour c, bool vertical)
{
    g.setColour (Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (a, 2.0f);
    const float db = level > 0.001f ? 20.0f * std::log10 (level) : -60.0f;
    const float norm = jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);
    if (norm <= 0.0f)
        return;
    auto fill = a.reduced (1.0f);
    fill = vertical ? fill.removeFromBottom (fill.getHeight() * norm) : fill.removeFromLeft (fill.getWidth() * norm);
    const Colour hot = db > -3.0f ? Colour (0xffff4a3d) : c;
    g.setColour (hot.withAlpha (0.9f));
    g.fillRoundedRectangle (fill, 1.5f);
}

void drawMLogo (Graphics& g, Point<float> c, float r)
{
    g.setColour (Colours::black.withAlpha (0.5f));
    g.fillEllipse (c.x - r + 1.0f, c.y - r + 2.5f, r * 2.0f, r * 2.0f);
    ColourGradient ring (Colour (0xfffbfbfb), c.x - r * 0.7f, c.y - r * 0.8f, Colour (0xff6a6a6a), c.x + r * 0.7f, c.y + r * 0.9f, false);
    g.setGradientFill (ring);
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    const float ri = r * 0.80f;
    ColourGradient inner (Colour (0xff2a0508), c.x, c.y - ri, Colour (0xff7d0c13), c.x, c.y + ri, false);
    g.setGradientFill (inner);
    g.fillEllipse (c.x - ri, c.y - ri, ri * 2.0f, ri * 2.0f);
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawEllipse (c.x - ri, c.y - ri, ri * 2.0f, ri * 2.0f, 1.0f);
    g.setColour (col::text);
    g.setFont (font (r * 1.15f, true));
    g.drawText ("M", Rectangle<float> (c.x - r, c.y - r * 0.95f, r * 2.0f, r * 2.0f), Justification::centred, false);
    g.setColour (Colours::white.withAlpha (0.18f));
    g.fillEllipse (c.x - ri * 0.65f, c.y - ri * 0.85f, ri * 1.0f, ri * 0.45f);
}

Image makeWood (int w, int h, bool horizontal, int seed)
{
    Image img (Image::RGB, jmax (1, w), jmax (1, h), false);
    Image::BitmapData bd (img, Image::BitmapData::writeOnly);
    Random rng (seed);
    const int across = horizontal ? h : w;
    const int along  = horizontal ? w : h;
    std::vector<float> fineLines ((size_t) across * 4 + 8);
    for (auto& f : fineLines) f = rng.nextFloat();

    const Colour dark (0xff3a1e0c), mid (0xff6a3d1b), light (0xff94602f);
    const float s = (float) seed;

    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            const float a = (float) (horizontal ? y : x);
            const float b = (float) (horizontal ? x : y);
            const float warp = 6.0f * std::sin (b * 0.009f + s) + 2.2f * std::sin (b * 0.033f + a * 0.07f + s * 1.7f);
            const float t = (a + warp) * 0.55f;
            const float ring = 0.5f + 0.5f * std::sin (t + 1.8f * std::sin (t * 0.27f + s));
            const int li = jlimit (0, (int) fineLines.size() - 1, (int) ((a + warp * 0.6f + 2.0f) * 4.0f));
            const float fine = fineLines[(size_t) li];
            float v = 0.55f * ring + 0.30f * fine + 0.15f * (0.5f + 0.5f * std::sin (b * 0.002f + a * 0.2f));
            Colour c = v < 0.5f ? dark.interpolatedWith (mid, v * 2.0f) : mid.interpolatedWith (light, (v - 0.5f) * 2.0f);
            const float edge = jmin (a, (float) across - 1.0f - a);
            if (edge < 3.0f)
                c = c.darker (0.6f - edge * 0.18f);
            if (along > 0 && (b < 2.0f || b > (float) along - 3.0f))
                c = c.darker (0.4f);
            bd.setPixelColour (x, y, c);
        }
    }
    return img;
}

Image makePanel (int w, int h)
{
    Image img (Image::RGB, jmax (1, w), jmax (1, h), false);
    {
        Graphics g (img);
        ColourGradient grad (col::panelTop, 0.0f, 0.0f, col::panelBottom, 0.0f, (float) h, false);
        grad.addColour (0.5, Colour (0xff8a0f17));
        g.setGradientFill (grad);
        g.fillAll();

        ColourGradient glow (Colours::white.withAlpha (0.09f), (float) w * 0.28f, (float) h * 0.05f,
                             Colours::transparentWhite, (float) w * 0.28f, (float) h * 0.85f, true);
        g.setGradientFill (glow);
        g.fillRect (0, 0, w, h);

        Random rng (11);
        for (int y = 0; y < h; ++y)
        {
            const bool lightLine = rng.nextBool();
            g.setColour ((lightLine ? Colours::white : Colours::black).withAlpha (rng.nextFloat() * 0.035f));
            g.drawHorizontalLine (y, 0.0f, (float) w);
        }
    }
    Image::BitmapData bd (img, Image::BitmapData::readWrite);
    Random rng (5);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            const float n = (rng.nextFloat() - 0.5f) * 0.06f;
            auto c = bd.getPixelColour (x, y);
            bd.setPixelColour (x, y, n > 0 ? c.brighter (n) : c.darker (-n));
        }
    return img;
}

//==============================================================================
MateoLookAndFeel::MateoLookAndFeel()
{
    setColour (PopupMenu::backgroundColourId, Colour (0xff2a090c));
    setColour (PopupMenu::highlightedBackgroundColourId, Colour (0xffb3141f));
    setColour (PopupMenu::textColourId, col::text);
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (PopupMenu::headerTextColourId, col::gold);
    setColour (ComboBox::textColourId, col::text);
    setColour (ComboBox::outlineColourId, Colours::white.withAlpha (0.16f));
    setColour (ComboBox::arrowColourId, col::gold);
    setColour (ComboBox::backgroundColourId, col::darkInset);
    setColour (TextButton::textColourOffId, col::text);
    setColour (TextButton::textColourOnId, Colour (0xff1c0507));
    setColour (TextButton::buttonOnColourId, col::gold);
    setColour (TextButton::buttonColourId, Colour (0xff2a090c));
    setColour (Label::textColourId, col::text);
    setColour (Slider::rotarySliderFillColourId, col::gold);
    setColour (AlertWindow::backgroundColourId, Colour (0xff2a090c));
    setColour (AlertWindow::textColourId, col::text);
    setColour (AlertWindow::outlineColourId, col::gold);
    setColour (TextEditor::backgroundColourId, Colour (0xff12030a));
    setColour (TextEditor::textColourId, col::text);
    setColour (TextEditor::outlineColourId, Colours::white.withAlpha (0.2f));
    setColour (TextEditor::focusedOutlineColourId, col::gold);
    setColour (TooltipWindow::backgroundColourId, Colour (0xff2a090c));
    setColour (TooltipWindow::textColourId, col::text);
}

void MateoLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int width, int height, float pos,
                                         float a0, float a1, Slider& s)
{
    const auto b = Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
    const float size = jmin (b.getWidth(), b.getHeight());
    const auto c = b.getCentre();
    const float rOuter = size * 0.5f - 1.0f;
    const auto accent = s.findColour (Slider::rotarySliderFillColourId);
    const bool bipolar = (bool) s.getProperties().getWithDefault ("bipolar", false);
    const int ticks = (int) s.getProperties().getWithDefault ("ticks", 11);
    const float angle = a0 + pos * (a1 - a0);

    // scale ticks
    for (int i = 0; i < ticks; ++i)
    {
        const float t = ticks > 1 ? (float) i / (float) (ticks - 1) : 0.0f;
        const float a = a0 + t * (a1 - a0);
        const bool major = (i == 0 || i == ticks - 1 || (ticks % 2 == 1 && i == ticks / 2));
        g.setColour (col::text.withAlpha (major ? 0.75f : 0.45f));
        g.drawLine (Line<float> (c.getPointOnCircumference (rOuter, a), c.getPointOnCircumference (rOuter - (major ? 5.0f : 3.5f), a)), 1.2f);
    }

    // value arc
    const float rArc = rOuter - 8.0f;
    Path track;
    track.addCentredArc (c.x, c.y, rArc, rArc, 0.0f, a0, a1, true);
    g.setColour (Colours::black.withAlpha (0.45f));
    g.strokePath (track, PathStrokeType (3.4f, PathStrokeType::curved, PathStrokeType::rounded));

    const float from = bipolar ? (a0 + a1) * 0.5f : a0;
    if (std::abs (angle - from) > 0.01f && s.isEnabled())
    {
        Path val;
        val.addCentredArc (c.x, c.y, rArc, rArc, 0.0f, jmin (from, angle), jmax (from, angle), true);
        g.setColour (accent.withAlpha (0.25f));
        g.strokePath (val, PathStrokeType (7.5f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (accent);
        g.strokePath (val, PathStrokeType (2.6f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // knob body (3D silver)
    const float r = rArc - 5.0f;
    g.setColour (Colours::black.withAlpha (0.55f));
    g.fillEllipse (c.x - r + 1.5f, c.y - r + 4.0f, r * 2.0f, r * 2.0f);

    ColourGradient body (Colour (0xfff0f0f0), c.x - r * 0.7f, c.y - r * 0.85f,
                         Colour (0xff4f4f4f), c.x + r * 0.7f, c.y + r * 0.95f, false);
    g.setGradientFill (body);
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);

    g.setColour (Colours::black.withAlpha (0.20f));
    const int knurls = 40;
    for (int k = 0; k < knurls; ++k)
    {
        const float a = angle + (float) k * MathConstants<float>::twoPi / (float) knurls;
        g.drawLine (Line<float> (c.getPointOnCircumference (r * 0.84f, a), c.getPointOnCircumference (r * 0.99f, a)), 1.0f);
    }

    const float rc = r * 0.80f;
    ColourGradient cap (Colour (0xffffffff), c.x - rc * 0.35f, c.y - rc * 0.45f,
                        Colour (0xff8f8f8f), c.x + rc * 0.9f, c.y + rc * 1.0f, true);
    cap.addColour (0.45, Colour (0xffdedede));
    g.setGradientFill (cap);
    g.fillEllipse (c.x - rc, c.y - rc, rc * 2.0f, rc * 2.0f);

    for (float rr = rc * 0.18f; rr < rc - 1.0f; rr += 1.6f)
    {
        g.setColour (((int) (rr * 0.625f)) % 2 == 0 ? Colours::white.withAlpha (0.05f) : Colours::black.withAlpha (0.035f));
        g.drawEllipse (c.x - rr, c.y - rr, rr * 2.0f, rr * 2.0f, 0.8f);
    }

    g.setColour (Colours::black.withAlpha (0.35f));
    g.drawEllipse (c.x - rc, c.y - rc, rc * 2.0f, rc * 2.0f, 1.0f);
    g.setColour (Colours::black.withAlpha (0.65f));
    g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 1.0f);

    // pointer
    const auto p1 = c.getPointOnCircumference (rc * 0.20f, angle);
    const auto p2 = c.getPointOnCircumference (rc * 0.93f, angle);
    const float thick = jmax (2.0f, r * 0.13f);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.drawLine (Line<float> (p1 + Point<float> (0.6f, 1.0f), p2 + Point<float> (0.6f, 1.0f)), thick);
    g.setColour (s.isEnabled() ? col::knobRed : Colour (0xff7a6a6a));
    g.drawLine (Line<float> (p1, p2), thick);

    g.setColour (Colours::white.withAlpha (0.32f));
    g.fillEllipse (c.x - rc * 0.62f, c.y - rc * 0.78f, rc * 0.75f, rc * 0.42f);
}

void MateoLookAndFeel::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float sliderPos,
                                         float minPos, float maxPos, Slider::SliderStyle style, Slider& s)
{
    if (style != Slider::LinearVertical)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, minPos, maxPos, style, s);
        return;
    }

    const auto accent = s.findColour (Slider::rotarySliderFillColourId);
    const float cx = (float) x + (float) w * 0.5f;
    const float top = (float) y, bottom = (float) (y + h);

    // scale
    for (int i = 0; i <= 10; ++i)
    {
        const float ty = top + (bottom - top) * (float) i / 10.0f;
        const float len = (i % 5 == 0) ? 9.0f : 5.0f;
        g.setColour (col::text.withAlpha (i % 5 == 0 ? 0.6f : 0.35f));
        g.drawLine (cx - 14.0f - len, ty, cx - 14.0f, ty, 1.0f);
        g.drawLine (cx + 14.0f, ty, cx + 14.0f + len, ty, 1.0f);
    }

    const Rectangle<float> groove (cx - 3.5f, top - 4.0f, 7.0f, bottom - top + 8.0f);
    g.setColour (Colours::black.withAlpha (0.7f));
    g.fillRoundedRectangle (groove, 3.5f);
    g.setColour (Colours::white.withAlpha (0.08f));
    g.drawRoundedRectangle (groove.expanded (0.5f), 3.5f, 1.0f);

    auto fill = groove.reduced (1.5f).withTop (sliderPos);
    g.setColour (accent.withAlpha (0.85f));
    g.fillRoundedRectangle (fill, 2.5f);

    // fader cap
    const Rectangle<float> cap (cx - 18.0f, sliderPos - 11.0f, 36.0f, 22.0f);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (cap.translated (1.5f, 3.5f), 3.0f);
    ColourGradient grad (Colour (0xfff7f7f7), cap.getX(), cap.getY(), Colour (0xff767676), cap.getX(), cap.getBottom(), false);
    grad.addColour (0.48, Colour (0xffcfcfcf));
    grad.addColour (0.52, Colour (0xff9d9d9d));
    g.setGradientFill (grad);
    g.fillRoundedRectangle (cap, 3.0f);
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (cap, 3.0f, 1.0f);
    for (int i = -2; i <= 2; ++i)
    {
        if (i == 0) continue;
        g.setColour (Colours::black.withAlpha (0.25f));
        g.drawHorizontalLine ((int) (sliderPos + (float) i * 3.5f), cap.getX() + 5.0f, cap.getRight() - 5.0f);
    }
    g.setColour (col::knobRed);
    g.fillRect (cap.getX() + 3.0f, sliderPos - 1.0f, cap.getWidth() - 6.0f, 2.0f);
}

int MateoLookAndFeel::getSliderThumbRadius (Slider& s)
{
    return s.getSliderStyle() == Slider::LinearVertical ? 12 : LookAndFeel_V4::getSliderThumbRadius (s);
}

void MateoLookAndFeel::drawButtonBackground (Graphics& g, Button& button, const Colour&, bool over, bool down)
{
    auto b = button.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = button.getToggleState();
    const auto accent = button.findColour (TextButton::buttonOnColourId);

    if (on)
    {
        ColourGradient grad (accent.brighter (0.25f), 0.0f, b.getY(), accent.darker (0.35f), 0.0f, b.getBottom(), false);
        g.setGradientFill (grad);
    }
    else
    {
        ColourGradient grad (Colour (0xff3d0e12).brighter (over ? 0.25f : 0.0f), 0.0f, b.getY(),
                             Colour (0xff1c0507), 0.0f, b.getBottom(), false);
        g.setGradientFill (grad);
    }
    g.fillRoundedRectangle (b.translated (0.0f, down ? 0.5f : 0.0f), 4.0f);
    g.setColour (on ? accent.brighter (0.6f).withAlpha (0.8f) : Colours::white.withAlpha (over ? 0.25f : 0.13f));
    g.drawRoundedRectangle (b, 4.0f, 1.0f);
    if (! on)
    {
        g.setColour (Colours::white.withAlpha (0.06f));
        g.drawHorizontalLine ((int) b.getY() + 1, b.getX() + 3.0f, b.getRight() - 3.0f);
    }
}

void MateoLookAndFeel::drawButtonText (Graphics& g, TextButton& button, bool, bool)
{
    g.setFont (getTextButtonFont (button, button.getHeight()));
    g.setColour (button.findColour (button.getToggleState() ? TextButton::textColourOnId : TextButton::textColourOffId)
                     .withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));
    g.drawText (button.getButtonText(), button.getLocalBounds(), Justification::centred, false);
}

Font MateoLookAndFeel::getTextButtonFont (TextButton&, int h)
{
    return font (jmin (13.0f, (float) h * 0.55f), true);
}

void MateoLookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    const auto b = Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    g.setColour (col::darkInset);
    g.fillRoundedRectangle (b, 4.0f);
    ColourGradient shade (Colours::black.withAlpha (0.4f), 0.0f, 0.0f, Colours::transparentBlack, 0.0f, (float) h * 0.6f, false);
    g.setGradientFill (shade);
    g.fillRoundedRectangle (b, 4.0f);
    g.setColour (box.findColour (ComboBox::outlineColourId));
    g.drawRoundedRectangle (b, 4.0f, 1.0f);

    Path p;
    const float ax = (float) w - 12.0f, ay = (float) h * 0.5f;
    p.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (box.findColour (ComboBox::arrowColourId));
    g.fillPath (p);
}

Font MateoLookAndFeel::getComboBoxFont (ComboBox& box)
{
    return font (jmin (14.0f, (float) box.getHeight() * 0.56f), true);
}

void MateoLookAndFeel::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (4, 1, box.getWidth() - 22, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
    label.setJustificationType (box.getJustificationType());
}

Font MateoLookAndFeel::getPopupMenuFont()
{
    return font (15.0f);
}

void MateoLookAndFeel::drawPopupMenuBackground (Graphics& g, int w, int h)
{
    g.fillAll (findColour (PopupMenu::backgroundColourId));
    g.setColour (col::gold.withAlpha (0.35f));
    g.drawRect (0, 0, w, h, 1);
}

} // namespace mateo::ui
