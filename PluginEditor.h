#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "MateoLookAndFeel.h"
#include "FaceStore.h"
#include "Content.h"

class MateoChoirEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MateoChoirEditor (MateoChoirProcessor&);
    ~MateoChoirEditor() override;

    void paint (juce::Graphics&) override {}
    void resized() override;

    // used by the snapshot tool
    void refreshNow()                   { content.tick(); }
    void showEditorView (bool editor)   { content.setEditorView (editor); }

private:
    void timerCallback() override;

    MateoChoirProcessor& proc;
    mateo::ui::MateoLookAndFeel lookAndFeel;
    juce::SharedResourcePointer<mateo::ui::FaceStore> faces;
    mateo::ui::Content content;
    juce::TooltipWindow tooltips { this, 700 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MateoChoirEditor)
};
