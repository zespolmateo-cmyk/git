// Renders the Mateo Choir editor to PNG files (mixer view, and the note editor after a transfer).
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

struct FakePlayHead : juce::AudioPlayHead
{
    int64_t time = 0;
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setTimeInSamples (time);
        p.setPpqPosition ((double) time / 44100.0 * 2.0);
        p.setBpm (120.0);
        p.setIsPlaying (playing);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};

static void writePng (const juce::Image& img, const juce::File& f)
{
    f.deleteFile();
    juce::FileOutputStream out (f);
    juce::PNGImageFormat png;
    png.writeImageToStream (img, out);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());
    const double sr = 44100.0;

    MateoChoirProcessor proc;
    proc.setPlayConfigDetails (2, 2, sr, 512);
    proc.prepareToPlay (sr, 512);
    FakePlayHead ph;
    proc.setPlayHead (&ph);
    proc.take.synchronous = true;

    proc.editSection (0, [] (mateo::SectionState& s)
    {
        s.chords[0] = 0 * 16 + 0; s.chords[1] = 9 * 16 + 1; s.chords[2] = 5 * 16 + 0; s.chords[3] = 7 * 16 + 0;
        s.voices[3].on = true;
    });

    // sung test phrase: two phrases with a breath between them
    const int notes[] = { 60, 62, 64, 67, -1, 69, 67, 64, 65, 67, 72, 71, 67, -1, 64, 62, 60 };
    const int numNotes = (int) (sizeof (notes) / sizeof (notes[0]));
    const double noteSec = 0.42, leadIn = 1.0;
    const int total = (int) (sr * (leadIn + noteSec * numNotes + 1.0));
    std::vector<float> vocal ((size_t) total, 0.0f);
    double phase = 0;
    for (int n = 0; n < total; ++n)
    {
        const double t = n / sr - leadIn;
        if (t < 0 || t >= noteSec * numNotes) continue;
        const int idx = (int) (t / noteSec);
        if (notes[idx] < 0) continue;
        const double inNote = std::fmod (t, noteSec);
        const double env = juce::jmin (1.0, inNote / 0.03) * juce::jmin (1.0, (noteSec - inNote) / 0.04);
        const double f0 = 440.0 * std::pow (2.0, (notes[idx] + 0.18 * std::sin (t * 34.0) + 0.1 * std::sin (t * 3.1) - 69.0) / 12.0);
        phase += f0 / sr;
        double s = 0;
        for (int k = 1; k < 25; ++k)
            s += std::sin (juce::MathConstants<double>::twoPi * phase * k) / (k * (1.0 + std::pow ((f0 * k - 800.0) / 300.0, 2.0)));
        vocal[(size_t) n] = (float) (0.3 * s * env * (0.7 + 0.3 * std::sin (t * 2.0)));
    }

    auto play = [&] (bool transfer)
    {
        if (transfer) proc.take.setArmed (true);
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        ph.playing = true;
        for (int pos = 0; pos < total; pos += 512)
        {
            const int n = juce::jmin (512, total - pos);
            buf.setSize (2, n, false, false, true);
            for (int i = 0; i < n; ++i) { buf.setSample (0, i, vocal[(size_t) (pos + i)]); buf.setSample (1, i, vocal[(size_t) (pos + i)]); }
            ph.time = pos;
            proc.processBlock (buf, midi);
            if (! transfer && pos > (int) (sr * 4.6)) break;    // stop with the playhead mid-way
        }
        ph.playing = false;
        proc.processBlock (buf, midi);
        proc.take.pump();
    };

    play (true);

    // a few hand edits so the screenshot shows them
    {
        auto& t = proc.take;
        t.beginEdit();
        auto v0 = t.getNotes()[0];
        if (v0.size() > 6) { v0[5].pitch += 2.0f; v0[5].edited = true; v0[2].muted = true; v0[2].edited = true; }
        t.setTrackNotes (0, v0);
        auto lead = t.getNotes()[mateo::kSourceTrack];
        if (lead.size() > 3) { lead[3].pitch = std::round (lead[3].pitch); lead[3].drift = 0; lead[3].edited = true; }
        t.setTrackNotes (mateo::kSourceTrack, lead);
        t.commit();
    }
    play (false);

    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    auto* editor = dynamic_cast<MateoChoirEditor*> (ed.get());
    editor->setSize (1180, 760);
    for (int i = 0; i < 5; ++i) editor->refreshNow();
    writePng (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f), outDir.getChildFile ("mixer.png"));

    editor->showEditorView (true);
    for (int i = 0; i < 10; ++i) editor->refreshNow();
    writePng (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f), outDir.getChildFile ("editor.png"));

    // empty editor (before any transfer)
    MateoChoirProcessor fresh;
    fresh.setPlayConfigDetails (2, 2, sr, 512);
    fresh.prepareToPlay (sr, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed2 (fresh.createEditor());
    auto* editor2 = dynamic_cast<MateoChoirEditor*> (ed2.get());
    editor2->setSize (1180, 760);
    editor2->showEditorView (true);
    for (int i = 0; i < 3; ++i) editor2->refreshNow();
    writePng (ed2->createComponentSnapshot (ed2->getLocalBounds(), true, 1.0f), outDir.getChildFile ("editor_empty.png"));

    std::printf ("notes per track:");
    for (auto& tr : proc.take.getNotes()) std::printf (" %d", (int) tr.size());
    std::printf ("\nstatus: %s\n", proc.take.statusText().toRawUTF8());
    ed.reset();
    ed2.reset();
    proc.setPlayHead (nullptr);
    return 0;
}
