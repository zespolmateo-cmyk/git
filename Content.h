#pragma once

#include "NoteEditor.h"

namespace mateo::ui
{
class Content : public juce::Component
{
public:
    static constexpr int W = 1180, H = 760;

    Content (MateoChoirProcessor&, FaceStore&);
    ~Content() override;

    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;
    void setEditorView (bool editor);

private:
    void detectKey();
    void selectTrack (int track);

    MateoChoirProcessor& proc;
    FaceStore& faces;

    juce::Image woodLeft, woodRight, woodTop, woodBottom, panel;

    SectionTabs tabs;
    juce::TextButton mixerButton { "MIXER" }, editorButton { "EDITOR" };

    ChannelStrip sourceStrip, choirStrip;
    juce::OwnedArray<VoiceCard> cards;
    juce::OwnedArray<VoiceRow> rows;
    SourceRow sourceRow;
    TakeView takeView;

    Knob timing    { "TIMING", col::gold, false, 5 };
    Knob variation { "VARIATION", col::gold };
    Knob detune    { "DETUNE", col::gold };
    Knob reverb    { "REVERB", col::gold };

    juce::ComboBox keyBox, scaleBox, chordBox;
    juce::TextButton detectButton { "DETECT KEY" };
    Knob harmonize { "HARMONIZE", col::gold, true, 3 };
    Knob smooth    { "SMOOTH", col::gold };

    Knob vibrato   { "VIBRATO", col::gold };
    Knob life      { "LIFE", col::gold };
    Knob width     { "WIDTH", col::gold };

    std::unique_ptr<APVTS::ComboBoxAttachment> keyAtt, scaleAtt, chordAtt;
    std::unique_ptr<APVTS::SliderAttachment> harmonizeAtt, smoothAtt, vibratoAtt, lifeAtt, widthAtt;

    bool editorView = false;
    double lastBpm = -1;
    int detectFlash = 0;
    juce::String lastMode;
};

} // namespace mateo::ui
