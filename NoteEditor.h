#pragma once

#include "Components.h"

namespace mateo::ui
{
enum class Tool { main = 0, pitch, modulation, drift, formant, gain, split };

/** The note editor: every track's notes as blobs over the transferred vocal, edited Melodyne-style. */
class NoteRoll : public juce::Component, private juce::ScrollBar::Listener
{
public:
    NoteRoll (MateoChoirProcessor&);
    ~NoteRoll() override;

    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float scale) override;
    bool keyPressed (const juce::KeyPress&) override;

    Tool tool = Tool::main;
    int pitchGrid = 0;      // 0 scale, 1 chromatic, 2 off
    int timeGrid = 0;       // 0 off, 1 bar, 2 beat, 3 1/8, 4 1/16
    bool follow = true;
    int selectedTrack = 0;
    std::function<void (int)> onTrackChanged;

    std::vector<int> getSelection() const { return selection; }
    void selectAll();
    void openCorrectPitch (juce::Component& anchor);
    void showResetMenu (juce::Component& anchor);

private:
    enum class Drag { none, move, resizeLeft, resizeRight, pitchFine, param, band };

    juce::Rectangle<float> rollArea() const;
    float rowHeight() const;
    float xOf (double t) const;
    double timeAt (float x) const;
    float yOf (float note) const;
    float noteAt (float y) const;
    int hitNote (int track, juce::Point<float> p, bool& nearLeft, bool& nearRight) const;
    juce::Rectangle<float> noteBounds (const ChoirNote&) const;
    float snapPitch (float p, bool forceGrid = false) const;
    double ppqAt (int64_t t) const;
    int64_t sampleAtPpq (double ppq) const;
    int64_t snapTime (int64_t t) const;
    void applyNotes (std::vector<ChoirNote> notes, const std::vector<int>& moved);
    void ensureEditStarted();
    void editSelected (const std::function<void (ChoirNote&)>& fn, bool commitNow = true);
    void splitAt (int idx, double t);
    void setTrack (int t);
    void updateScrollBar();
    void scrollBarMoved (juce::ScrollBar*, double newRangeStart) override;
    void initView();
    juce::String describe (const ChoirNote&) const;
    void showNoteMenu (int idx, juce::Point<float> where);

    MateoChoirProcessor& proc;
    TakeManager& take;
    juce::ScrollBar hScroll { false };

    double viewStart = 0.0, spp = 400.0;
    float lowNote = 50.0f, noteRange = 22.0f;
    bool viewInitialised = false;
    uint64_t seenVersion = 0;

    std::vector<int> selection;
    Drag drag = Drag::none;
    std::vector<ChoirNote> dragOrig;
    std::vector<int> dragSel;
    int dragIdx = -1;
    juce::Point<float> dragStart, bandEnd;
    bool axisLocked = false, axisVertical = false, editStarted = false;
    int hoverIdx = -1;
    juce::Point<float> mousePos;
    int64_t playhead = 0;
    bool playing = false;
};

//==============================================================================
class DragFilesButton : public juce::TextButton
{
public:
    DragFilesButton() : juce::TextButton ("DRAG") {}
    std::function<juce::StringArray()> getFiles;
    void mouseDrag (const juce::MouseEvent&) override;
};

/** Toolbar + chord lane + note roll (the EDITOR page). */
class TakeView : public juce::Component
{
public:
    explicit TakeView (MateoChoirProcessor&);
    ~TakeView() override;
    void tick();
    void paint (juce::Graphics&) override;
    void resized() override;

    NoteRoll roll;
    std::function<void (int)> onTrackChanged;

private:
    MateoChoirProcessor& proc;
    TakeManager& take;
    ChordLane chordLane;
    juce::TextButton transferButton { "TRANSFER" }, playEdits { "PLAY EDITS" };
    juce::TextButton undoButton { "UNDO" }, redoButton { "REDO" }, followButton { "FOLLOW" }, exportButton { "EXPORT" };
    DragFilesButton dragButton;
    juce::OwnedArray<juce::TextButton> toolButtons;
    juce::ComboBox pitchGridBox, timeGridBox;
    juce::TextButton correctButton { "CORRECT PITCH" }, resetButton { "RESET" };
    std::unique_ptr<APVTS::ButtonAttachment> playEditsAtt;
    juce::String status;
    int blink = 0;
};

} // namespace mateo::ui
