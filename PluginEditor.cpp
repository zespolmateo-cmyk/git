#include "PluginEditor.h"

using mateo::ui::Content;

MateoChoirEditor::MateoChoirEditor (MateoChoirProcessor& p)
    : AudioProcessorEditor (&p), proc (p), content (p, *faces)
{
    setLookAndFeel (&lookAndFeel);
    addAndMakeVisible (content);

    setResizable (true, true);
    setResizeLimits (Content::W * 6 / 10, Content::H * 6 / 10, Content::W * 16 / 10, Content::H * 16 / 10);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) Content::W / (double) Content::H);
    setSize (Content::W, Content::H);

   #if ! MATEO_SNAPSHOT
    faces->fetchMissing();
   #endif
    startTimerHz (30);
}

MateoChoirEditor::~MateoChoirEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void MateoChoirEditor::resized()
{
    const float scale = (float) getWidth() / (float) Content::W;
    content.setBounds (0, 0, Content::W, Content::H);
    content.setTransform (juce::AffineTransform::scale (scale));
}

void MateoChoirEditor::timerCallback()
{
    content.tick();
}
