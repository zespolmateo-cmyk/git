#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "FaceStore.h"
#include "MateoLookAndFeel.h"

namespace mateo::ui
{
using APVTS = juce::AudioProcessorValueTreeState;

//==============================================================================
class Knob : public juce::Component, private juce::Slider::Listener
{
public:
    Knob (const juce::String& caption, juce::Colour accent, bool bipolar = false, int ticks = 11);
    ~Knob() override;

    juce::Slider slider;
    std::function<juce::String (double)> format;
    std::function<void (double)> onChange;

    void setValueQuiet (double v);
    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override  { repaint(); }
    void mouseExit (const juce::MouseEvent&) override   { repaint(); }

private:
    void sliderValueChanged (juce::Slider*) override    { repaint(); }
    juce::String caption;
};

//==============================================================================
class LedButton : public juce::Button
{
public:
    explicit LedButton (juce::Colour c) : juce::Button ("led"), colour (c) { setClickingTogglesState (true); }
    void paintButton (juce::Graphics&, bool, bool) override;
    juce::Colour colour;
};

class SoloButton : public juce::Button
{
public:
    SoloButton() : juce::Button ("S") { setClickingTogglesState (true); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

//==============================================================================
class FaceView : public juce::Component, public juce::SettableTooltipClient, private juce::ChangeListener
{
public:
    FaceView (FaceStore& store, juce::Colour accent, bool compact);
    ~FaceView() override;

    void setSinger (int s);
    void tick();
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { repaint(); }
    juce::Rectangle<float> diceArea() const;

    FaceStore& store;
    juce::Colour accent;
    bool compact;
    int singer = 0;
    float spin = 0;
    std::unique_ptr<juce::FileChooser> chooser;
};

//==============================================================================
class VoiceEditorBase : public juce::Component, public juce::SettableTooltipClient
{
public:
    VoiceEditorBase (MateoChoirProcessor& p, int idx) : proc (p), index (idx), accent (col::voice (idx)) {}

protected:
    void edit (const std::function<void (VoiceState&)>& fn);
    void showSingerMenu (juce::Component& target, int current);
    void setupPartBox (juce::ComboBox& box);

    MateoChoirProcessor& proc;
    const int index;
    const juce::Colour accent;
};

class VoiceCard : public VoiceEditorBase
{
public:
    VoiceCard (MateoChoirProcessor&, FaceStore&, int index);
    void refresh (const SectionState&);
    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    FaceView face;
    juce::TextButton singerButton;
    juce::ComboBox partBox;
    Knob character { "CHARACTER", accent, true, 9 };
    Knob volume    { "VOLUME", accent, false, 11 };
    Knob pan       { "PAN", accent, true, 9 };
    LedButton power { accent };
    SoloButton solo;
    float level = 0;
    bool  isOn = true;
    int   singer = 0;
};

class VoiceRow : public VoiceEditorBase
{
public:
    VoiceRow (MateoChoirProcessor&, FaceStore&, int index);
    ~VoiceRow() override;
    void refresh (const SectionState&);
    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override  { if (onSelect) onSelect(); }
    void setSelected (bool s)                          { if (s != selected) { selected = s; repaint(); } }
    std::function<void()> onSelect;

private:
    FaceView face;
    juce::TextButton singerButton;
    juce::ComboBox partBox;
    LedButton power { accent };
    SoloButton solo;
    float level = 0;
    bool  isOn = true;
    bool  selected = false;
    int   singer = 0;
};

/** The lead vocal in the editor's track list (select it to tune your own vocal). */
class SourceRow : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit SourceRow (MateoChoirProcessor&);
    ~SourceRow() override;
    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override  { if (onSelect) onSelect(); }
    void setSelected (bool s)                          { if (s != selected) { selected = s; repaint(); } }
    std::function<void()> onSelect;

private:
    MateoChoirProcessor& proc;
    LedButton power { col::source };
    SoloButton solo;
    std::unique_ptr<APVTS::ButtonAttachment> powerAtt, soloAtt;
    float level = 0;
    bool selected = true;
};

//==============================================================================
class ChannelStrip : public juce::Component
{
public:
    ChannelStrip (MateoChoirProcessor&, const juce::String& title, const juce::String& volumeId,
                  const juce::String& onId, const juce::String& soloId, juce::Colour accent, bool stereoMeter);
    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    MateoChoirProcessor& proc;
    juce::String title;
    juce::Colour accent;
    bool stereo;
    juce::Slider fader;
    LedButton power;
    SoloButton solo;
    std::unique_ptr<APVTS::SliderAttachment> faderAtt;
    std::unique_ptr<APVTS::ButtonAttachment> powerAtt, soloAtt;
    float levelL = 0, levelR = 0;
};

//==============================================================================
class SectionTabs : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit SectionTabs (MateoChoirProcessor&);
    void tick();
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> tabRect (int i) const;
    void rename (int i);
    MateoChoirProcessor& proc;
    int active = -1;
    juce::StringArray names;
};

//==============================================================================
class ChordLane : public juce::Component
{
public:
    explicit ChordLane (MateoChoirProcessor&);
    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> cellRect (int i) const;
    void setChord (int bar, int code);
    MateoChoirProcessor& proc;
    juce::TextButton minus { "-" }, plus { "+" }, startButton;
    SectionState state;
    int currentBar = -1;
    bool playing = false;
};

} // namespace mateo::ui
