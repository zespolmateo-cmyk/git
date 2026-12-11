#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace mateo::ui
{
namespace col
{
    const juce::Colour panelTop    { 0xffa8141e };
    const juce::Colour panelBottom { 0xff5e080e };
    const juce::Colour text        { 0xfff7ece0 };
    const juce::Colour textDim     { 0xffdcb4a4 };
    const juce::Colour darkInset   { 0xff1c0507 };
    const juce::Colour knobRed     { 0xffc8141e };
    const juce::Colour gold        { 0xfff6c445 };
    const juce::Colour source      { 0xfff3ede6 };

    juce::Colour voice (int index);
}

juce::Font font (float height, bool bold = false);

void drawScrew (juce::Graphics&, juce::Point<float> centre, float radius, float angle);
void drawInset (juce::Graphics&, juce::Rectangle<float> area, float corner = 8.0f);
void drawLed (juce::Graphics&, juce::Rectangle<float> area, juce::Colour colour, bool on);
void drawMeter (juce::Graphics&, juce::Rectangle<float> area, float level, juce::Colour colour, bool vertical);
void drawMLogo (juce::Graphics&, juce::Point<float> centre, float radius);
juce::Image makeWood (int width, int height, bool horizontalGrain, int seed);
juce::Image makePanel (int width, int height);

class MateoLookAndFeel : public juce::LookAndFeel_V4
{
public:
    MateoLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float rotaryStartAngle, float rotaryEndAngle, juce::Slider&) override;

    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float minSliderPos, float maxSliderPos, juce::Slider::SliderStyle, juce::Slider&) override;
    int getSliderThumbRadius (juce::Slider&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                               bool isMouseOverButton, bool isButtonDown) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool isMouseOverButton, bool isButtonDown) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
};

} // namespace mateo::ui
