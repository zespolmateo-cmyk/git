#include "Components.h"
#include <cmath>

namespace mateo::ui
{
using namespace juce;

namespace
{
    const float kRotStart = MathConstants<float>::pi * 1.25f;
    const float kRotEnd   = MathConstants<float>::pi * 2.75f;



}

//==============================================================================
Knob::Knob (const String& c, Colour accent, bool bipolar, int ticks) : caption (c)
{
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (kRotStart, kRotEnd, true);
    slider.setColour (Slider::rotarySliderFillColourId, accent);
    slider.getProperties().set ("bipolar", bipolar);
    slider.getProperties().set ("ticks", ticks);
    slider.setMouseDragSensitivity (220);
    slider.setVelocityBasedMode (false);
    slider.addListener (this);
    slider.addMouseListener (this, false);
    slider.onValueChange = [this] { if (onChange) onChange (slider.getValue()); };
    addAndMakeVisible (slider);
}

Knob::~Knob()
{
    slider.removeListener (this);
    slider.removeMouseListener (this);
}

void Knob::setValueQuiet (double v)
{
    if (! slider.isMouseButtonDown() && std::abs (slider.getValue() - v) > 1.0e-6)
        slider.setValue (v, dontSendNotification);
}

void Knob::resized()
{
    slider.setBounds (getLocalBounds().withTrimmedBottom (18));
}

void Knob::paint (Graphics& g)
{
    const bool showValue = slider.isMouseOverOrDragging();
    String text = caption;
    if (showValue)
        text = format ? format (slider.getValue()) : slider.getTextFromValue (slider.getValue());
    g.setColour (showValue ? col::gold : col::text.withAlpha (0.9f));
    g.setFont (font (12.0f, true));
    g.drawText (text, getLocalBounds().removeFromBottom (18), Justification::centred, false);
}

//==============================================================================
void LedButton::paintButton (Graphics& g, bool, bool)
{
    auto r = getLocalBounds().toFloat();
    const float d = jmin (r.getWidth(), r.getHeight()) - 6.0f;
    drawLed (g, r.withSizeKeepingCentre (d, d), colour, getToggleState());
}

void SoloButton::paintButton (Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.5f).translated (0.0f, down ? 0.5f : 0.0f);
    const bool on = getToggleState();
    if (on)
    {
        ColourGradient grad (Colour (0xffffe36a), 0, r.getY(), Colour (0xffd9a300), 0, r.getBottom(), false);
        g.setGradientFill (grad);
    }
    else
    {
        g.setColour (Colour (0xff2a090c).brighter (over ? 0.3f : 0.0f));
    }
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (on ? Colour (0xfffff3b0) : Colours::white.withAlpha (0.2f));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    g.setColour (on ? Colour (0xff2a1500) : col::textDim);
    g.setFont (font (r.getHeight() * 0.62f, true));
    g.drawText ("S", r, Justification::centred, false);
}

//==============================================================================
FaceView::FaceView (FaceStore& s, Colour a, bool c) : store (s), accent (a), compact (c)
{
    store.addChangeListener (this);
    setMouseCursor (MouseCursor::PointingHandCursor);
    setTooltip ("Click: photo menu. Dice: download a new random face.");
}

FaceView::~FaceView() { store.removeChangeListener (this); }

void FaceView::setSinger (int s)
{
    if (s != singer) { singer = s; repaint(); }
}

void FaceView::tick()
{
    if (store.isBusy (singer)) { spin += 0.25f; repaint(); }
}

Rectangle<float> FaceView::diceArea() const
{
    const float s = compact ? 0.0f : 30.0f;
    return { (float) getWidth() - s - 6.0f, (float) getHeight() - s - 6.0f, s, s };
}

void FaceView::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const float corner = compact ? 7.0f : 10.0f;

    g.setColour (Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (b.translated (1.0f, 2.5f), corner);

    {
        Graphics::ScopedSaveState ss (g);
        Path clip;
        clip.addRoundedRectangle (b.reduced (2.0f), corner - 1.5f);
        g.reduceClipRegion (clip);

        const auto img = store.get (singer);
        if (img.isValid())
        {
            g.setImageResamplingQuality (Graphics::highResamplingQuality);
            g.drawImage (img, b.reduced (2.0f), RectanglePlacement::fillDestination);
        }
        else
        {
            ColourGradient bg (accent.darker (1.2f), b.getX(), b.getY(), accent.darker (3.2f), b.getX(), b.getBottom(), false);
            g.setGradientFill (bg);
            g.fillRect (b);
            const auto c = b.getCentre();
            const float w = b.getWidth();
            g.setColour (accent.withAlpha (0.45f));
            g.fillEllipse (c.x - w * 0.17f, b.getY() + b.getHeight() * 0.18f, w * 0.34f, w * 0.40f);
            Path body;
            body.addRoundedRectangle (c.x - w * 0.33f, b.getY() + b.getHeight() * 0.62f, w * 0.66f, b.getHeight() * 0.5f, w * 0.25f);
            g.fillPath (body);
            const bool female = singerInfo (singer).female;
            if (female)
            {
                g.setColour (accent.withAlpha (0.3f));
                g.fillEllipse (c.x - w * 0.24f, b.getY() + b.getHeight() * 0.14f, w * 0.48f, w * 0.56f);
                g.setColour (accent.withAlpha (0.5f));
                g.fillEllipse (c.x - w * 0.17f, b.getY() + b.getHeight() * 0.18f, w * 0.34f, w * 0.40f);
            }
        }

        ColourGradient fade (Colours::transparentBlack, 0.0f, b.getBottom() - b.getHeight() * 0.35f,
                             Colours::black.withAlpha (0.45f), 0.0f, b.getBottom(), false);
        g.setGradientFill (fade);
        g.fillRect (b);

        if (store.isBusy (singer))
        {
            g.setColour (Colours::black.withAlpha (0.45f));
            g.fillRect (b);
            const auto c = b.getCentre();
            const float r = jmin (b.getWidth(), b.getHeight()) * 0.16f;
            Path arc;
            arc.addCentredArc (c.x, c.y, r, r, spin, 0.0f, MathConstants<float>::pi * 1.4f, true);
            g.setColour (accent);
            g.strokePath (arc, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        else if (! img.isValid() && ! compact)
        {
            g.setColour (col::text.withAlpha (0.8f));
            g.setFont (font (11.0f, true));
            g.drawText (store.lastFailed (singer) ? "OFFLINE - CLICK DICE" : "NO PHOTO",
                        b.withTrimmedTop (b.getHeight() * 0.06f).removeFromTop (16.0f), Justification::centred, false);
        }
    }

    g.setColour (Colours::black.withAlpha (0.8f));
    g.drawRoundedRectangle (b.reduced (1.0f), corner, 1.5f);
    g.setColour (accent.withAlpha (0.9f));
    g.drawRoundedRectangle (b.reduced (2.5f), corner - 1.5f, compact ? 1.5f : 2.0f);

    if (! compact)
    {
        const auto d = diceArea();
        g.setColour (Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (d.translated (1.0f, 2.0f), 6.0f);
        ColourGradient grad (Colour (0xfffdfdfd), d.getX(), d.getY(), Colour (0xffbdbdbd), d.getX(), d.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (d, 6.0f);
        g.setColour (col::knobRed);
        const float pr = d.getWidth() * 0.09f;
        auto dot = [&] (float fx, float fy) { g.fillEllipse (d.getX() + d.getWidth() * fx - pr, d.getY() + d.getHeight() * fy - pr, pr * 2.0f, pr * 2.0f); };
        dot (0.28f, 0.28f); dot (0.72f, 0.28f); dot (0.5f, 0.5f); dot (0.28f, 0.72f); dot (0.72f, 0.72f);
    }
}

void FaceView::mouseUp (const MouseEvent& e)
{
    if (! compact && diceArea().contains (e.position))
    {
        store.requestRandom (singer);
        return;
    }

    PopupMenu m;
    m.addSectionHeader (String (singerInfo (singer).name) + " - photo");
    m.addItem (1, "New random face (download)");
    m.addItem (2, "Load my own photo...");
    m.addItem (3, "Reset photo");
    SafePointer<FaceView> safe (this);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [safe] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) safe->store.requestRandom (safe->singer);
        if (r == 3) safe->store.resetToOriginal (safe->singer);
        if (r == 2)
        {
            safe->chooser = std::make_unique<FileChooser> ("Choose a photo",
                File::getSpecialLocation (File::userPicturesDirectory), "*.jpg;*.jpeg;*.png");
            safe->chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                [safe] (const FileChooser& fc)
                {
                    if (safe != nullptr && fc.getResult().existsAsFile())
                        safe->store.loadFile (safe->singer, fc.getResult());
                });
        }
    });
}

//==============================================================================
void VoiceEditorBase::edit (const std::function<void (VoiceState&)>& fn)
{
    proc.editSection (proc.getActiveSection(), [&] (SectionState& s) { fn (s.voices[(size_t) index]); });
}

void VoiceEditorBase::showSingerMenu (Component& target, int current)
{
    PopupMenu m;
    m.addSectionHeader ("Singer");
    for (int s = 0; s < kNumSingers; ++s)
    {
        const auto& si = singerInfo (s);
        m.addItem (s + 1, String (si.name) + "  -  " + si.range, true, s == current);
    }
    SafePointer<VoiceEditorBase> safe (this);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&target), [safe] (int r)
    {
        if (safe != nullptr && r > 0)
            safe->edit ([r] (VoiceState& v) { v.singer = r - 1; });
    });
}

void VoiceEditorBase::setupPartBox (ComboBox& box)
{
    for (int p = 0; p < kNumParts; ++p)
        box.addItem (partName (p), p + 1);
    box.setJustificationType (Justification::centred);
    box.setColour (ComboBox::outlineColourId, accent.withAlpha (0.55f));
    box.setColour (ComboBox::arrowColourId, accent);
    box.setColour (ComboBox::textColourId, accent.brighter (0.4f));
    box.setTooltip ("Part: Lead follows your pitch, Unison doubles in tune, +1/+2/+3 sing above, -1/-2/-3 below, Octave +/- doubles an octave away.");
    box.onChange = [this, &box] { const int id = box.getSelectedId(); if (id > 0) edit ([id] (VoiceState& v) { v.part = id - 1; }); };
}

//==============================================================================
VoiceCard::VoiceCard (MateoChoirProcessor& p, FaceStore& fs, int idx)
    : VoiceEditorBase (p, idx), face (fs, accent, false)
{
    addAndMakeVisible (face);

    singerButton.setColour (TextButton::buttonOnColourId, accent);
    singerButton.setTooltip ("Choose the singer for this voice");
    singerButton.onClick = [this] { showSingerMenu (singerButton, singer); };
    addAndMakeVisible (singerButton);

    setupPartBox (partBox);
    addAndMakeVisible (partBox);

    character.slider.setRange (-1.0, 1.0, 0.001);
    character.slider.setDoubleClickReturnValue (true, 0.0);
    character.format = [] (double v) { return v < -0.05 ? "Darker " + String (roundToInt (-v * 100)) : (v > 0.05 ? "Brighter " + String (roundToInt (v * 100)) : String ("Natural")); };
    character.onChange = [this] (double v) { edit ([v] (VoiceState& s) { s.character = (float) v; }); };
    character.slider.setTooltip ("Character: timbre of the singer (formants) - darker / brighter");

    volume.slider.setRange (-60.0, 6.0, 0.1);
    volume.slider.setSkewFactorFromMidPoint (-12.0);
    volume.slider.setDoubleClickReturnValue (true, -3.0);
    volume.format = [] (double v) { return v <= -59.5 ? String ("-inf dB") : String (v, 1) + " dB"; };
    volume.onChange = [this] (double v) { edit ([v] (VoiceState& s) { s.volumeDb = (float) v; }); };

    pan.slider.setRange (-1.0, 1.0, 0.01);
    pan.slider.setDoubleClickReturnValue (true, 0.0);
    pan.format = [] (double v) { return std::abs (v) < 0.01 ? String ("C") : (v < 0 ? "L " : "R ") + String (roundToInt (std::abs (v) * 100)); };
    pan.onChange = [this] (double v) { edit ([v] (VoiceState& s) { s.pan = (float) v; }); };

    for (auto* k : { &character, &volume, &pan })
        addAndMakeVisible (k);

    power.setTooltip ("Voice on/off");
    power.onClick = [this] { const bool on = power.getToggleState(); edit ([on] (VoiceState& v) { v.on = on; }); };
    solo.setTooltip ("Solo this voice");
    solo.onClick = [this] { const bool s = solo.getToggleState(); edit ([s] (VoiceState& v) { v.solo = s; }); };
    addAndMakeVisible (power);
    addAndMakeVisible (solo);
}

void VoiceCard::refresh (const SectionState& sec)
{
    const auto& vs = sec.voices[(size_t) index];
    face.setSinger (vs.singer);
    if (singer != vs.singer || singerButton.getButtonText().isEmpty())
    {
        singer = vs.singer;
        singerButton.setButtonText (String (singerInfo (singer).name).toUpperCase() + "  " + String (juce::CharPointer_UTF8 ("\xe2\x96\xbe")));
    }
    if (! partBox.isPopupActive())
        partBox.setSelectedId (vs.part + 1, dontSendNotification);
    character.setValueQuiet (vs.character);
    volume.setValueQuiet (vs.volumeDb);
    pan.setValueQuiet (vs.pan);
    power.setToggleState (vs.on, dontSendNotification);
    solo.setToggleState (vs.solo, dontSendNotification);

    if (isOn != vs.on)
    {
        isOn = vs.on;
        for (auto* c : std::initializer_list<Component*> { &face, &singerButton, &partBox, &character, &volume, &pan })
            c->setAlpha (isOn ? 1.0f : 0.4f);
        repaint();
    }
}

void VoiceCard::tick()
{
    face.tick();
    const float l = proc.engine.display.voiceLevel[(size_t) index].load();
    if (std::abs (l - level) > 0.001f) { level = l; repaint (0, getHeight() - 30, getWidth(), 30); }
}

void VoiceCard::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    drawInset (g, b, 10.0f);
    g.setColour (accent.withAlpha (isOn ? 0.9f : 0.3f));
    g.fillRoundedRectangle (b.getX() + 14.0f, b.getY() + 1.0f, b.getWidth() - 28.0f, 2.5f, 1.2f);

    ColourGradient glow (accent.withAlpha (isOn ? 0.10f : 0.02f), b.getCentreX(), b.getY(),
                         Colours::transparentBlack, b.getCentreX(), b.getY() + 120.0f, false);
    g.setGradientFill (glow);
    g.fillRoundedRectangle (b.reduced (1.0f), 10.0f);

    g.setColour (col::textDim.withAlpha (0.8f));
    g.setFont (font (10.0f, true));
    g.drawText (String ("VOICE ") + String (index + 1) + "  " + singerInfo (singer).range,
                Rectangle<float> (b.getX(), 400.0f, b.getWidth(), 14.0f), Justification::centred, false);

    drawMeter (g, { 40.0f, b.getBottom() - 19.0f, b.getWidth() - 80.0f, 7.0f }, isOn ? level : 0.0f, accent, false);
}

void VoiceCard::resized()
{
    const int w = getWidth();
    face.setBounds ((w - 150) / 2, 10, 150, 150);
    singerButton.setBounds (10, 168, w - 20, 24);
    partBox.setBounds (10, 196, w - 20, 24);
    character.setBounds ((w - 104) / 2, 226, 104, 104);
    volume.setBounds (6, 326, 82, 76);
    pan.setBounds (w - 88, 326, 82, 76);
    power.setBounds (8, getHeight() - 28, 24, 24);
    solo.setBounds (w - 32, getHeight() - 27, 22, 22);
}

//==============================================================================
VoiceRow::~VoiceRow()
{
    for (auto* c : getChildren()) c->removeMouseListener (this);
}

VoiceRow::VoiceRow (MateoChoirProcessor& p, FaceStore& fs, int idx)
    : VoiceEditorBase (p, idx), face (fs, accent, true)
{
    addAndMakeVisible (face);
    singerButton.onClick = [this] { showSingerMenu (singerButton, singer); };
    addAndMakeVisible (singerButton);
    setupPartBox (partBox);
    addAndMakeVisible (partBox);
    power.onClick = [this] { const bool on = power.getToggleState(); edit ([on] (VoiceState& v) { v.on = on; }); };
    solo.onClick  = [this] { const bool s = solo.getToggleState(); edit ([s] (VoiceState& v) { v.solo = s; }); };
    addAndMakeVisible (power);
    addAndMakeVisible (solo);
    for (auto* c : getChildren()) c->addMouseListener (this, true);
    setTooltip ("Click to edit this voice's notes");
}

void VoiceRow::refresh (const SectionState& sec)
{
    const auto& vs = sec.voices[(size_t) index];
    face.setSinger (vs.singer);
    if (singer != vs.singer || singerButton.getButtonText().isEmpty())
    {
        singer = vs.singer;
        singerButton.setButtonText (String (singerInfo (singer).name).toUpperCase() + "  " + String (juce::CharPointer_UTF8 ("\xe2\x96\xbe")));
    }
    if (! partBox.isPopupActive())
        partBox.setSelectedId (vs.part + 1, dontSendNotification);
    power.setToggleState (vs.on, dontSendNotification);
    solo.setToggleState (vs.solo, dontSendNotification);
    if (isOn != vs.on)
    {
        isOn = vs.on;
        for (auto* c : std::initializer_list<Component*> { &face, &singerButton, &partBox })
            c->setAlpha (isOn ? 1.0f : 0.4f);
        repaint();
    }
}

void VoiceRow::tick()
{
    face.tick();
    const float l = proc.engine.display.voiceLevel[(size_t) index].load();
    if (std::abs (l - level) > 0.001f) { level = l; repaint(); }
}

void VoiceRow::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    drawInset (g, b, 8.0f);
    if (selected)
    {
        g.setColour (accent.withAlpha (0.16f));
        g.fillRoundedRectangle (b.reduced (1.0f), 8.0f);
        g.setColour (accent);
        g.drawRoundedRectangle (b.reduced (1.0f), 8.0f, 2.0f);
    }
    g.setColour (accent.withAlpha (isOn ? 0.9f : 0.3f));
    g.fillRoundedRectangle (b.getX() + 1.0f, b.getY() + 10.0f, 3.0f, b.getHeight() - 20.0f, 1.5f);
    drawMeter (g, { 80.0f, b.getBottom() - 10.0f, b.getWidth() - 90.0f, 5.0f }, isOn ? level : 0.0f, accent, false);
}

void VoiceRow::resized()
{
    face.setBounds (8, 6, getHeight() - 12, getHeight() - 12);
    const int x = 80;
    singerButton.setBounds (x, 6, 104, 22);
    power.setBounds (getWidth() - 54, 5, 24, 24);
    solo.setBounds (getWidth() - 28, 6, 22, 22);
    partBox.setBounds (x, 32, getWidth() - x - 8, 22);
}

//==============================================================================
SourceRow::SourceRow (MateoChoirProcessor& p) : proc (p)
{
    addAndMakeVisible (power);
    addAndMakeVisible (solo);
    powerAtt = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, "sourceOn", power);
    soloAtt = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, "sourceSolo", solo);
    for (auto* c : getChildren()) c->addMouseListener (this, true);
    setTooltip ("Click to tune your lead vocal (like Melodyne)");
}

SourceRow::~SourceRow()
{
    for (auto* c : getChildren()) c->removeMouseListener (this);
}

void SourceRow::tick()
{
    const float l = proc.engine.display.sourceLevel.load();
    if (std::abs (l - level) > 0.001f) { level = l; repaint(); }
}

void SourceRow::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    drawInset (g, b, 8.0f);
    const auto c = col::source;
    if (selected)
    {
        g.setColour (c.withAlpha (0.12f));
        g.fillRoundedRectangle (b.reduced (1.0f), 8.0f);
        g.setColour (c);
        g.drawRoundedRectangle (b.reduced (1.0f), 8.0f, 2.0f);
    }

    // microphone icon
    const auto icon = Rectangle<float> (8.0f, 6.0f, b.getHeight() - 12.0f, b.getHeight() - 12.0f);
    ColourGradient bg (Colour (0xff3a0c10), icon.getX(), icon.getY(), Colour (0xff1c0507), icon.getX(), icon.getBottom(), false);
    g.setGradientFill (bg);
    g.fillRoundedRectangle (icon, 7.0f);
    g.setColour (c.withAlpha (0.8f));
    g.drawRoundedRectangle (icon.reduced (1.0f), 7.0f, 1.5f);
    const auto mc = icon.getCentre();
    const float s = icon.getWidth();
    g.fillRoundedRectangle (mc.x - s * 0.12f, icon.getY() + s * 0.16f, s * 0.24f, s * 0.40f, s * 0.12f);
    Path cup;
    cup.addCentredArc (mc.x, icon.getY() + s * 0.42f, s * 0.2f, s * 0.2f, 0.0f, MathConstants<float>::halfPi, MathConstants<float>::pi * 1.5f, true);
    g.strokePath (cup, PathStrokeType (2.0f));
    g.drawLine (mc.x, icon.getY() + s * 0.62f, mc.x, icon.getY() + s * 0.78f, 2.0f);
    g.drawLine (mc.x - s * 0.13f, icon.getY() + s * 0.78f, mc.x + s * 0.13f, icon.getY() + s * 0.78f, 2.0f);

    g.setColour (col::text);
    g.setFont (font (13.0f, true));
    g.drawText ("LEAD VOCAL", 80, 6, 120, 22, Justification::centredLeft, false);
    g.setColour (col::textDim);
    g.setFont (font (10.5f, true));
    g.drawText ("your voice - tune it here", 80, 32, 160, 20, Justification::centredLeft, false);
    drawMeter (g, { 80.0f, b.getBottom() - 10.0f, b.getWidth() - 90.0f, 5.0f }, level, c, false);
}

void SourceRow::resized()
{
    power.setBounds (getWidth() - 54, 5, 24, 24);
    solo.setBounds (getWidth() - 28, 6, 22, 22);
}

//==============================================================================
ChannelStrip::ChannelStrip (MateoChoirProcessor& p, const String& t, const String& volumeId,
                            const String& onId, const String& soloId, Colour a, bool st)
    : proc (p), title (t), accent (a), stereo (st), power (a)
{
    fader.setSliderStyle (Slider::LinearVertical);
    fader.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    fader.setColour (Slider::rotarySliderFillColourId, accent);
    fader.setDoubleClickReturnValue (true, 0.0);
    addAndMakeVisible (fader);
    faderAtt = std::make_unique<APVTS::SliderAttachment> (proc.apvts, volumeId, fader);
    fader.onValueChange = [this] { repaint(); };

    if (onId.isNotEmpty())
    {
        addAndMakeVisible (power);
        powerAtt = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, onId, power);
        power.setTooltip ("Original vocal on/off (off = choir only, like exporting stems)");
    }
    if (soloId.isNotEmpty())
    {
        addAndMakeVisible (solo);
        soloAtt = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, soloId, solo);
    }
}

void ChannelStrip::tick()
{
    float l, r;
    if (stereo) { l = proc.engine.display.outLevelL.load(); r = proc.engine.display.outLevelR.load(); }
    else        { l = r = proc.engine.display.sourceLevel.load(); }
    if (std::abs (l - levelL) > 0.001f || std::abs (r - levelR) > 0.001f)
    {
        levelL = l; levelR = r;
        repaint();
    }
}

void ChannelStrip::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    drawInset (g, b, 10.0f);
    g.setColour (accent.withAlpha (0.9f));
    g.fillRoundedRectangle (b.getX() + 14.0f, b.getY() + 1.0f, b.getWidth() - 28.0f, 2.5f, 1.2f);

    g.setColour (col::text);
    g.setFont (font (14.0f, true));
    g.drawText (title, Rectangle<float> (0, 10, b.getWidth(), 18), Justification::centred, false);

    const auto fb = fader.getBounds().toFloat();
    const float mx = b.getRight() - 14.0f;
    if (stereo)
    {
        drawMeter (g, { mx - 8.0f, fb.getY(), 5.0f, fb.getHeight() }, levelL, accent, true);
        drawMeter (g, { mx - 1.0f, fb.getY(), 5.0f, fb.getHeight() }, levelR, accent, true);
    }
    else
    {
        drawMeter (g, { mx - 4.0f, fb.getY(), 6.0f, fb.getHeight() }, levelL, accent, true);
    }

    const double v = fader.getValue();
    g.setColour (col::gold);
    g.setFont (font (12.0f, true));
    g.drawText (v <= -59.5 ? String ("-inf") : String (v, 1) + " dB",
                Rectangle<float> (0, b.getBottom() - 30.0f, b.getWidth(), 18), Justification::centred, false);
}

void ChannelStrip::resized()
{
    const int w = getWidth();
    power.setBounds (10, 34, 26, 26);
    solo.setBounds (w - 34, 36, 22, 22);
    fader.setBounds (8, 78, w - 26, getHeight() - 78 - 42);
}

//==============================================================================
SectionTabs::SectionTabs (MateoChoirProcessor& p) : proc (p)
{
    setTooltip ("Sections: each holds its own singers, parts, chords and feel. Right-click to rename / copy / reset.");
}

void SectionTabs::tick()
{
    StringArray n;
    for (int i = 0; i < kNumSections; ++i) n.add (proc.getSectionName (i));
    const int a = proc.getActiveSection();
    if (a != active || n != names) { active = a; names = n; repaint(); }
}

Rectangle<float> SectionTabs::tabRect (int i) const
{
    const float w = (float) getWidth() / (float) kNumSections;
    return { (float) i * w + 1.5f, 0.0f, w - 3.0f, (float) getHeight() };
}

void SectionTabs::paint (Graphics& g)
{
    for (int i = 0; i < kNumSections; ++i)
    {
        const auto r = tabRect (i);
        const bool on = i == active;
        if (on)
        {
            ColourGradient grad (col::gold.brighter (0.3f), 0, r.getY(), col::gold.darker (0.35f), 0, r.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (col::gold.withAlpha (0.35f));
            g.drawRoundedRectangle (r.expanded (1.5f), 7.0f, 2.0f);
        }
        else
        {
            g.setColour (Colours::black.withAlpha (0.3f));
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (Colours::white.withAlpha (0.1f));
            g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        }
        const Colour tc = on ? Colour (0xff2a0a05) : col::text;
        g.setColour (tc);
        g.setFont (font (17.0f, true));
        g.drawText (String::charToString ((juce_wchar) ('A' + i)), r.withHeight (r.getHeight() * 0.58f).translated (0, 2), Justification::centred, false);
        g.setColour (tc.withAlpha (on ? 0.85f : 0.65f));
        g.setFont (font (10.0f, true));
        g.drawFittedText (names[i].toUpperCase(), r.withTrimmedTop (r.getHeight() * 0.56f).reduced (2, 0).toNearestInt(), Justification::centredTop, 1, 0.8f);
    }
}

void SectionTabs::rename (int i)
{
    auto* aw = new AlertWindow ("Rename section", "Name for section " + String::charToString ((juce_wchar) ('A' + i)), MessageBoxIconType::NoIcon, this);
    aw->addTextEditor ("name", proc.getSectionName (i));
    aw->addButton ("OK", 1, KeyPress (KeyPress::returnKey));
    aw->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    SafePointer<SectionTabs> safe (this);
    aw->enterModalState (true, ModalCallbackFunction::create ([safe, aw, i] (int result)
    {
        if (safe != nullptr && result == 1)
        {
            const auto text = aw->getTextEditorContents ("name").trim();
            if (text.isNotEmpty())
                safe->proc.setSectionName (i, text);
        }
    }), true);
}

void SectionTabs::mouseUp (const MouseEvent& e)
{
    int hit = -1;
    for (int i = 0; i < kNumSections; ++i)
        if (tabRect (i).contains (e.position)) hit = i;
    if (hit < 0) return;

    if (! e.mods.isPopupMenu())
    {
        proc.setActiveSection (hit);
        return;
    }

    PopupMenu copyTo;
    for (int i = 0; i < kNumSections; ++i)
        if (i != hit)
            copyTo.addItem (100 + i, String::charToString ((juce_wchar) ('A' + i)) + "  " + proc.getSectionName (i));

    PopupMenu m;
    m.addSectionHeader ("Section " + String::charToString ((juce_wchar) ('A' + hit)));
    m.addItem (1, "Rename...");
    m.addSubMenu ("Copy settings to", copyTo);
    m.addItem (2, "Reset section");
    SafePointer<SectionTabs> safe (this);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [safe, hit] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& p = safe->proc;
        if (r == 1) safe->rename (hit);
        if (r == 2) p.editSection (hit, [] (SectionState& s) { s = SectionState(); });
        if (r >= 100)
        {
            const auto src = p.getSection (hit);
            p.editSection (r - 100, [&src] (SectionState& s) { s = src; });
        }
    });
}

//==============================================================================
ChordLane::ChordLane (MateoChoirProcessor& p) : proc (p)
{
    for (auto* b : { &minus, &plus, &startButton })
        addAndMakeVisible (b);
    minus.setTooltip ("Fewer bars in this section's chord loop");
    plus.setTooltip ("More bars in this section's chord loop");
    startButton.setTooltip ("DAW bar where this section's chord lane starts");
    minus.onClick = [this] { proc.editSection (proc.getActiveSection(), [] (SectionState& s) { s.bars = jmax (1, s.bars - 1); }); };
    plus.onClick  = [this] { proc.editSection (proc.getActiveSection(), [] (SectionState& s) { s.bars = jmin (kMaxBars, s.bars + 1); }); };
    startButton.onClick = [this]
    {
        PopupMenu m;
        m.addSectionHeader ("Chord lane starts at DAW bar");
        for (int b = 1; b <= 129; b += (b < 33 ? 1 : 8))
            m.addItem (b, "Bar " + String (b), true, b == state.startBar);
        SafePointer<ChordLane> safe (this);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&startButton), [safe] (int r)
        {
            if (safe != nullptr && r > 0)
                safe->proc.editSection (safe->proc.getActiveSection(), [r] (SectionState& s) { s.startBar = r; });
        });
    };
}

void ChordLane::tick()
{
    const auto s = proc.getSection (proc.getActiveSection());
    const int bar = proc.engine.display.currentBar.load();
    const bool pl = proc.hostPlaying.load();
    const bool changed = s.bars != state.bars || s.startBar != state.startBar || s.chords != state.chords;
    if (changed || bar != currentBar || pl != playing)
    {
        state = s; currentBar = bar; playing = pl;
        startButton.setButtonText ("BAR " + String (state.startBar));
        repaint();
    }
}

void ChordLane::resized()
{
    minus.setBounds (78, 8, 22, getHeight() - 16);
    plus.setBounds (128, 8, 22, getHeight() - 16);
    startButton.setBounds (156, 8, 62, getHeight() - 16);
}

Rectangle<float> ChordLane::cellRect (int i) const
{
    const float x0 = 226.0f, x1 = (float) getWidth() - 6.0f;
    const float w = (x1 - x0) / (float) jmax (1, state.bars);
    return { x0 + (float) i * w + 1.0f, 6.0f, w - 2.0f, (float) getHeight() - 12.0f };
}

void ChordLane::paint (Graphics& g)
{
    drawInset (g, getLocalBounds().toFloat(), 8.0f);
    g.setColour (col::textDim);
    g.setFont (font (12.0f, true));
    g.drawText ("CHORDS", Rectangle<float> (10, 0, 70, (float) getHeight()), Justification::centredLeft, false);
    g.setColour (col::text);
    g.setFont (font (14.0f, true));
    g.drawText (String (state.bars), Rectangle<float> (100, 0, 28, (float) getHeight()), Justification::centred, false);

    for (int i = 0; i < state.bars; ++i)
    {
        const auto r = cellRect (i);
        const bool now = playing && i == currentBar;
        const int code = state.chords[(size_t) i];
        g.setColour (now ? col::gold.withAlpha (0.85f) : (code >= 0 ? Colour (0xff3a0c10) : Colours::black.withAlpha (0.25f)));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (now ? col::gold.brighter (0.5f) : Colours::white.withAlpha (code >= 0 ? 0.22f : 0.08f));
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        g.setColour (now ? Colour (0xff2a0a05) : (code >= 0 ? col::text : col::textDim.withAlpha (0.5f)));
        g.setFont (font (code >= 0 ? 14.0f : 11.0f, true));
        g.drawText (chordLabel (code), r, Justification::centred, false);
        g.setColour ((now ? Colour (0xff2a0a05) : col::textDim).withAlpha (0.6f));
        g.setFont (font (9.0f, true));
        g.drawText (String (state.startBar + i), r.reduced (4, 2), Justification::topLeft, false);
    }
}

void ChordLane::setChord (int bar, int code)
{
    proc.editSection (proc.getActiveSection(), [bar, code] (SectionState& s) { s.chords[(size_t) bar] = code; });
}

void ChordLane::mouseUp (const MouseEvent& e)
{
    for (int i = 0; i < state.bars; ++i)
    {
        if (! cellRect (i).contains (e.position))
            continue;

        PopupMenu m;
        m.addSectionHeader ("Bar " + String (state.startBar + i) + " chord");
        m.addItem (1, "N.C. (no chord - follow the scale)");
        m.addSeparator();
        for (int root = 0; root < 12; ++root)
        {
            PopupMenu sub;
            for (int type = 0; type < kNumChordTypes; ++type)
            {
                const int code = root * 16 + type;
                sub.addItem (1000 + code, chordLabel (code), true, state.chords[(size_t) i] == code);
            }
            m.addSubMenu (keyName (root), sub);
        }
        m.addSeparator();
        m.addItem (2, "Copy this chord to all bars");
        m.addItem (3, "Clear all bars");

        SafePointer<ChordLane> safe (this);
        const int bar = i;
        m.showMenuAsync (PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (cellRect (i).toNearestInt())),
                         [safe, bar] (int r)
        {
            if (safe == nullptr || r == 0) return;
            auto& p = safe->proc;
            if (r == 1) safe->setChord (bar, -1);
            if (r >= 1000) safe->setChord (bar, r - 1000);
            if (r == 2) p.editSection (p.getActiveSection(), [bar] (SectionState& s) { const int c = s.chords[(size_t) bar]; s.chords.fill (c); });
            if (r == 3) p.editSection (p.getActiveSection(), [] (SectionState& s) { s.chords.fill (-1); });
        });
        return;
    }
}

} // namespace mateo::ui
