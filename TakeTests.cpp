// End-to-end checks of the Transfer -> notes -> edit -> playback -> export -> save/load flow.
#include "../Source/PluginProcessor.h"
#include <cstdio>

using namespace mateo;

struct FakePlayHead : juce::AudioPlayHead
{
    int64_t time = 0;
    bool playing = true;
    double sr = 44100.0, bpm = 120.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setTimeInSamples (time);
        p.setPpqPosition ((double) time / sr * bpm / 60.0);
        p.setBpm (bpm);
        p.setIsPlaying (playing);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};

static std::vector<float> makeVoice (double sr, const std::vector<int>& notes, double noteSec, double leadIn)
{
    const int total = (int) (sr * (leadIn + noteSec * (double) notes.size() + 0.5));
    std::vector<float> out ((size_t) total, 0.0f);
    const double formants[3][3] = { { 700, 110, 1.0 }, { 1220, 120, 0.5 }, { 2600, 160, 0.25 } };
    double phase = 0;
    for (int n = 0; n < total; ++n)
    {
        const double t = n / sr - leadIn;
        if (t < 0 || t >= noteSec * (double) notes.size()) continue;
        const int idx = (int) (t / noteSec);
        const double inNote = std::fmod (t, noteSec);
        const double env = juce::jmin (1.0, inNote / 0.02) * juce::jmin (1.0, (noteSec - inNote) / 0.03);
        const double vib = 0.2 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.5 * t);
        const double f0 = 440.0 * std::pow (2.0, (notes[(size_t) idx] + vib - 69.0) / 12.0);
        phase += f0 / sr;
        double s = 0;
        for (int k = 1; k <= 30; ++k)
        {
            const double fk = f0 * k;
            if (fk > sr * 0.45) break;
            double amp = 0;
            for (auto& f : formants) amp += f[2] / (1.0 + std::pow ((fk - f[0]) / f[1], 2.0));
            s += amp * std::sin (2.0 * juce::MathConstants<double>::pi * phase * k) / std::sqrt ((double) k);
        }
        out[(size_t) n] = (float) (0.25 * s * env);
    }
    return out;
}

static float detectMidi (const std::vector<float>& x, int start, double sr)
{
    const int W = 2048, maxLag = (int) (sr / 60.0), minLag = (int) (sr / 1100.0);
    if (start < 0 || start + W + maxLag >= (int) x.size()) return -1;
    std::vector<double> dp ((size_t) maxLag + 1, 1.0);
    double run = 0; int best = -1;
    for (int tau = 1; tau <= maxLag; ++tau)
    {
        double s = 0;
        for (int j = 0; j < W; ++j) { const double e = x[(size_t) (start + j)] - x[(size_t) (start + j + tau)]; s += e * e; }
        run += s;
        dp[(size_t) tau] = run > 0 ? s * tau / run : 1.0;
    }
    for (int tau = minLag; tau < maxLag; ++tau)
        if (dp[(size_t) tau] < 0.15) { while (tau + 1 < maxLag && dp[(size_t) tau + 1] < dp[(size_t) tau]) ++tau; best = tau; break; }
    if (best < 0) return -1;
    if (best * 2 + 3 < maxLag && dp[(size_t) best] > 0.04)
    {
        int bb = best * 2;
        for (int t = best * 2 - 2; t <= best * 2 + 2; ++t) if (dp[(size_t) t] < dp[(size_t) bb]) bb = t;
        if (dp[(size_t) bb] < dp[(size_t) best] * 0.35) best = bb;
    }
    return (float) (69.0 + 12.0 * std::log2 (sr / best / 440.0));
}

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("%s %s\n", ok ? "ok  " : "FAIL", what); if (! ok) ++failures; }

// plays the vocal through the processor from timeline 0, returns the output aligned to the timeline
static std::vector<float> play (MateoChoirProcessor& p, FakePlayHead& ph, const std::vector<float>& vocal)
{
    const int lat = p.getLatencySamples();
    const int total = (int) vocal.size() + lat;
    std::vector<float> out ((size_t) total, 0.0f);
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    ph.playing = true;
    for (int pos = 0; pos < total; pos += 512)
    {
        const int n = juce::jmin (512, total - pos);
        buf.setSize (2, n, false, false, true);
        for (int i = 0; i < n; ++i)
        {
            const float x = pos + i < (int) vocal.size() ? vocal[(size_t) (pos + i)] : 0.0f;
            buf.setSample (0, i, x); buf.setSample (1, i, x);
        }
        ph.time = pos;
        p.processBlock (buf, midi);
        for (int i = 0; i < n; ++i)
            if (pos + i - lat >= 0) out[(size_t) (pos + i - lat)] = 0.5f * (buf.getSample (0, i) + buf.getSample (1, i));
    }
    ph.playing = false;
    p.processBlock (buf, midi);
    return out;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    const double sr = 44100.0;
    const std::vector<int> melody { 60, 64, 67, 69 };
    const double noteSec = 0.6, leadIn = 0.5;
    auto vocal = makeVoice (sr, melody, noteSec, leadIn);
    auto noteMid = [&] (int i) { return (int) ((leadIn + (i + 0.45) * noteSec) * sr); };

    MateoChoirProcessor p;
    p.setPlayConfigDetails (2, 2, sr, 512);
    p.prepareToPlay (sr, 512);
    FakePlayHead ph;
    p.setPlayHead (&ph);
    p.take.synchronous = true;

    // only voice 1 (Harmony +1) sings, the lead is off
    p.editSection (0, [] (SectionState& s)
    {
        for (auto& v : s.voices) v.on = false;
        s.voices[0].on = true; s.voices[0].part = partUp1; s.voices[0].pan = 0; s.voices[0].volumeDb = 0;
        s.voices[0].character = -0.175f; s.voices[0].singer = 2;
        s.detune = 0; s.variation = 0; s.reverb = 0;
    });
    for (auto* id : { "vibrato", "life" })
        if (auto* prm = p.apvts.getParameter (id)) prm->setValueNotifyingHost (0.0f);
    if (auto* prm = p.apvts.getParameter ("chordSource")) prm->setValueNotifyingHost (1.0f);   // key only
    if (auto* prm = p.apvts.getParameter ("sourceOn")) prm->setValueNotifyingHost (0.0f);

    // ---- transfer
    p.take.setArmed (true);
    play (p, ph, vocal);
    p.take.pump();   // drains, sees the stop, analyses, builds notes
    check (p.take.hasTake(), "transfer captured audio");
    check (! p.take.armed.load(), "transfer disarms when playback stops");

    const auto& src = p.take.getSourceNotes();
    std::printf ("     source notes: %d ->", (int) src.size());
    for (auto& n : src) std::printf (" %.2f", n.centre);
    std::printf ("\n");
    check (src.size() == melody.size(), "one note per sung note");
    for (size_t i = 0; i < src.size() && i < melody.size(); ++i)
        check (std::abs (src[i].centre - (float) melody[i]) < 0.3f, "note centre matches the sung pitch");

    const auto& v0 = p.take.getNotes()[0];
    const int expectUp[] = { 64, 67, 71, 72 };
    check (v0.size() == 4, "voice 1 got 4 notes");
    for (size_t i = 0; i < v0.size() && i < 4; ++i)
        check ((int) std::lround (v0[i].pitch) == expectUp[i], "harmony +1 note pitch");
    check (p.take.getNotes()[1].empty(), "voices that are off get no notes");

    // ---- playback of generated notes
    auto out = play (p, ph, vocal);
    std::printf ("     playback:");
    for (int i = 0; i < 4; ++i) std::printf (" %.2f", detectMidi (out, noteMid (i), sr));
    std::printf ("\n");
    for (int i = 0; i < 4; ++i)
        check (std::lround (detectMidi (out, noteMid (i), sr)) == expectUp[i], "choir plays the generated notes");

    {
        auto avg = [&] (const std::vector<float>& x, int i)
        {
            double sum = 0; int cnt = 0;
            for (int k = 0; k < 30; ++k)
            {
                const float m = detectMidi (x, (int) ((leadIn + (i + 0.2 + 0.02 * k) * noteSec) * sr), sr);
                if (m > 0) { sum += m; ++cnt; }
            }
            return cnt > 0 ? (float) (sum / cnt) : -1.0f;
        };
        std::printf ("     averaged  in/out:");
        for (int i = 0; i < 4; ++i) std::printf ("  %.2f/%.2f", avg (vocal, i), avg (out, i));
        std::printf ("\n");
        for (int i = 0; i < 4; ++i)
            check (std::abs (avg (out, i) - (float) expectUp[i]) < 0.15f, "note-averaged pitch within 15 cents");
    }

    // ---- edit: move note 2 of voice 1 up two semitones, and move note 4 later by 50 ms
    p.take.beginEdit();
    auto notes = p.take.getNotes()[0];
    notes[1].pitch += 2.0f; notes[1].edited = true;
    p.take.setTrackNotes (0, notes);
    p.take.commit();
    out = play (p, ph, vocal);
    const float edited = detectMidi (out, noteMid (1), sr);
    std::printf ("     edited note plays %.2f\n", edited);
    check (std::lround (edited) == 69, "edited note is moved to A4");
    check (std::lround (detectMidi (out, noteMid (0), sr)) == 64, "neighbour note unchanged");

    // regeneration keeps the edit
    if (auto* prm = p.apvts.getParameter ("harmonize")) prm->setValueNotifyingHost (0.9f);
    p.take.pump();
    check (std::abs (p.take.getNotes()[0][1].pitch - 69.0f) < 0.01f && p.take.getNotes()[0][1].edited, "edited note survives regeneration");

    // undo / redo
    p.take.undo();
    check (std::abs (p.take.getNotes()[0][1].pitch - 67.0f) < 0.01f, "undo restores the note");
    p.take.redo();
    check (std::abs (p.take.getNotes()[0][1].pitch - 69.0f) < 0.01f, "redo re-applies the edit");

    // ---- tune the lead: first lead note +1 semitone, choir off
    p.editSection (0, [] (SectionState& s) { s.voices[0].on = false; });
    if (auto* prm = p.apvts.getParameter ("sourceOn")) prm->setValueNotifyingHost (1.0f);
    p.take.pump();
    p.take.beginEdit();
    auto lead = p.take.getNotes()[kSourceTrack];
    check (lead.size() == 4, "lead track has 4 notes");
    lead[0].pitch = 61.0f; lead[0].edited = true;
    lead[2].pitch = std::round (lead[2].pitch); lead[2].drift = 0.0f; lead[2].modulation = 0.0f; lead[2].edited = true;
    p.take.setTrackNotes (kSourceTrack, lead);
    p.take.commit();
    out = play (p, ph, vocal);
    std::printf ("     tuned lead:");
    for (int i = 0; i < 4; ++i) std::printf (" %.2f", detectMidi (out, noteMid (i), sr));
    std::printf ("\n");
    check (std::lround (detectMidi (out, noteMid (0), sr)) == 61, "lead note tuned up to C#4");
    check (std::lround (detectMidi (out, noteMid (1), sr)) == 64, "untouched lead note plays the original");
    {
        // vibrato removed on note 3: pitch spread across the note should shrink
        float lo = 1e9f, hi = -1e9f;
        for (int k = 0; k < 8; ++k)
        {
            const float m = detectMidi (out, (int) ((leadIn + (2 + 0.15 + 0.08 * k) * noteSec) * sr), sr);
            if (m > 0) { lo = juce::jmin (lo, m); hi = juce::jmax (hi, m); }
        }
        std::printf ("     note 3 pitch spread with modulation 0: %.3f semitones (sung vibrato is 0.4)\n", hi - lo);
        check (hi - lo < 0.2f, "modulation 0 flattens the vibrato");
    }

    // ---- export
    p.editSection (0, [] (SectionState& s) { s.voices[0].on = true; });
    p.take.pump();
    p.take.exportStems();
    const auto files = p.take.getLastExport();
    std::printf ("     %s\n", p.take.getLastExportMessage().toRawUTF8());
    check (files.size() == 3, "export wrote voice 1 + tuned lead + choir mix");
    for (auto& f : files)
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (f.createInputStream().release(), true));
        check (r != nullptr && r->lengthInSamples > (juce::int64) vocal.size(), f.getFileName().toRawUTF8());
    }

    // ---- save / load
    juce::MemoryBlock state;
    p.getStateInformation (state);
    MateoChoirProcessor q;
    q.take.synchronous = true;
    q.setPlayConfigDetails (2, 2, sr, 512);
    q.prepareToPlay (sr, 512);
    q.setStateInformation (state.getData(), (int) state.getSize());
    q.take.pump();
    check (q.take.hasTake(), "take reloaded from disk");
    const auto& qn = q.take.getNotes()[kSourceTrack];
    check (qn.size() == 4 && std::abs (qn[0].pitch - 61.0f) < 0.01f && qn[0].edited, "lead edits restored");
    check (q.take.getNotes()[0].size() == 4 && std::abs (q.take.getNotes()[0][1].pitch - 69.0f) < 0.01f, "voice edits restored");

    std::printf (failures == 0 ? "ALL TAKE TESTS PASSED\n" : "%d TAKE TEST FAILURES\n", failures);
    p.setPlayHead (nullptr);
    return failures == 0 ? 0 : 1;
}
