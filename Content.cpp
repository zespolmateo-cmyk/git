#include "Content.h"
#include <cmath>

namespace mateo::ui
{
using namespace juce;

//==============================================================================
Content::Content (MateoChoirProcessor& p, FaceStore& f)
    : proc (p), faces (f), tabs (p),
      sourceStrip (p, "SOURCE", "sourceVol", "sourceOn", "sourceSolo", col::source, false),
      choirStrip (p, "CHOIR", "choirVol", {}, {}, col::gold, true),
      sourceRow (p), takeView (p)
{
    woodLeft   = makeWood (24, H, false, 3);
    woodRight  = makeWood (24, H, false, 9);
    woodTop    = makeWood (W - 48, 12, true, 4);
    woodBottom = makeWood (W - 48, 12, true, 6);
    panel      = makePanel (W - 48, H - 24);

    addAndMakeVisible (tabs);

    for (auto* b : { &mixerButton, &editorButton })
    {
        b->setClickingTogglesState (false);
        b->setColour (TextButton::buttonOnColourId, col::gold);
        addAndMakeVisible (b);
    }
    mixerButton.onClick  = [this] { setEditorView (false); };
    editorButton.onClick = [this] { setEditorView (true); };

    addAndMakeVisible (sourceStrip);
    addAndMakeVisible (choirStrip);
    for (int v = 0; v < kNumVoices; ++v)
    {
        addAndMakeVisible (cards.add (new VoiceCard (p, f, v)));
        auto* row = rows.add (new VoiceRow (p, f, v));
        row->onSelect = [this, v] { selectTrack (v); };
        addChildComponent (row);
    }
    sourceRow.onSelect = [this] { selectTrack (kSourceTrack); };
    addChildComponent (sourceRow);
    addChildComponent (takeView);
    takeView.onTrackChanged = [this] (int t) { selectTrack (t); };

    // ---- ensemble (per section)
    timing.slider.setRange (0, 4, 1);
    timing.format = [] (double v) { static const char* n[] = { "AHEAD", "SLIGHTLY AHEAD", "BALANCED", "SLIGHTLY BEHIND", "BEHIND" }; return String (n[jlimit (0, 4, (int) v)]); };
    timing.slider.setDoubleClickReturnValue (true, 2);
    timing.slider.setTooltip ("Timing: where the choir sits against your lead - ahead, balanced or behind");
    timing.onChange = [this] (double v) { proc.editSection (proc.getActiveSection(), [v] (SectionState& s) { s.timing = (int) v; }); };

    auto setupPct = [this] (Knob& k, double def, const String& tip, std::function<void (SectionState&, float)> setter)
    {
        k.slider.setRange (0.0, 1.0, 0.001);
        k.slider.setDoubleClickReturnValue (true, def);
        k.format = [] (double v) { return String (roundToInt (v * 100)) + " %"; };
        k.slider.setTooltip (tip);
        k.onChange = [this, setter] (double v) { proc.editSection (proc.getActiveSection(), [&] (SectionState& s) { setter (s, (float) v); }); };
    };
    setupPct (variation, 0.35, "Variation: natural micro-timing differences on every note onset",
              [] (SectionState& s, float v) { s.variation = v; });
    setupPct (detune, 0.30, "Detune: pitch spread between singers (low / medium / high)",
              [] (SectionState& s, float v) { s.detune = v; });
    setupPct (reverb, 0.25, "Reverb: ensemble room on the choir",
              [] (SectionState& s, float v) { s.reverb = v; });
    detune.format = [] (double v) { return String (v < 0.02 ? "OFF" : (v < 0.34 ? "LOW " : (v < 0.67 ? "MEDIUM " : "HIGH "))) + (v < 0.02 ? String() : String (roundToInt (v * 14)) + " ct"); };

    for (auto* k : { &timing, &variation, &detune, &reverb, &harmonize, &smooth, &vibrato, &life, &width })
        addAndMakeVisible (k);

    // ---- harmony engine (automatable)
    for (int i = 0; i < 12; ++i) keyBox.addItem (keyName (i), i + 1);
    for (int i = 0; i < kNumScales; ++i) scaleBox.addItem (scaleName (i), i + 1);
    chordBox.addItem ("Chord Lane", 1);
    chordBox.addItem ("MIDI In", 2);
    chordBox.addItem ("Key Only", 3);
    keyBox.setTooltip ("Key of the song");
    scaleBox.setTooltip ("Scale used for in-tune voices and scale harmonies");
    chordBox.setTooltip ("Where chords come from: the Chord Lane, MIDI notes sent to the plugin, or only the key");
    for (auto* c : { &keyBox, &scaleBox, &chordBox })
    {
        c->setJustificationType (Justification::centred);
        addAndMakeVisible (c);
    }
    keyAtt   = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, "key", keyBox);
    scaleAtt = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, "scale", scaleBox);
    chordAtt = std::make_unique<APVTS::ComboBoxAttachment> (proc.apvts, "chordSource", chordBox);

    detectButton.setColour (TextButton::buttonOnColourId, col::gold);
    detectButton.setTooltip ("Guess the key from the last ~45 s of your vocal");
    detectButton.onClick = [this] { detectKey(); };
    addAndMakeVisible (detectButton);

    harmonizeAtt = std::make_unique<APVTS::SliderAttachment> (proc.apvts, "harmonize", harmonize.slider);
    smoothAtt    = std::make_unique<APVTS::SliderAttachment> (proc.apvts, "smooth", smooth.slider);
    vibratoAtt   = std::make_unique<APVTS::SliderAttachment> (proc.apvts, "vibrato", vibrato.slider);
    lifeAtt      = std::make_unique<APVTS::SliderAttachment> (proc.apvts, "life", life.slider);
    widthAtt     = std::make_unique<APVTS::SliderAttachment> (proc.apvts, "width", width.slider);
    harmonize.slider.setTooltip ("Harmonize: CHORD = voices land on chord tones, MELODY = voices move in parallel with your line");
    smooth.slider.setTooltip ("Smooth: how gently voices glide between notes");
    vibrato.slider.setTooltip ("Vibrato added to the choir voices");
    life.slider.setTooltip ("Life (auto-character): slowly varies each singer's tone and level so the stack never sounds mechanical");
    width.slider.setTooltip ("Stereo width of the choir");

    setEditorView (false);
    selectTrack (0);
}

Content::~Content() = default;

void Content::setEditorView (bool e)
{
    editorView = e;
    mixerButton.setToggleState (! e, dontSendNotification);
    editorButton.setToggleState (e, dontSendNotification);
    sourceStrip.setVisible (! e);
    choirStrip.setVisible (! e);
    for (auto* c : cards) c->setVisible (! e);
    for (auto* r : rows) r->setVisible (e);
    sourceRow.setVisible (e);
    takeView.setVisible (e);
    repaint();
}

void Content::selectTrack (int track)
{
    if (takeView.roll.selectedTrack != track)
    {
        takeView.roll.selectedTrack = track;
        takeView.roll.repaint();
    }
    for (int v = 0; v < rows.size(); ++v)
        rows[v]->setSelected (v == track);
    sourceRow.setSelected (track == kSourceTrack);
}

void Content::detectKey()
{
    static const float major[12] = { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f };
    static const float minor[12] = { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };

    float w[12], total = 0;
    for (int i = 0; i < 12; ++i) { w[i] = proc.engine.display.pcWeight[(size_t) i].load(); total += w[i]; }
    if (total < 1.0f)
    {
        detectButton.setButtonText ("SING FIRST...");
        detectFlash = 60;
        return;
    }

    auto corr = [&] (const float* prof, int root)
    {
        float mw = total / 12.0f, mp = 0;
        for (int i = 0; i < 12; ++i) mp += prof[i];
        mp /= 12.0f;
        float num = 0, dw = 0, dp = 0;
        for (int i = 0; i < 12; ++i)
        {
            const float a = w[(i + root) % 12] - mw, b = prof[i] - mp;
            num += a * b; dw += a * a; dp += b * b;
        }
        return num / std::sqrt (jmax (1.0e-9f, dw * dp));
    };

    float best = -2.0f; int bestKey = 0, bestScale = 0;
    for (int root = 0; root < 12; ++root)
    {
        const float cM = corr (major, root), cm = corr (minor, root);
        if (cM > best) { best = cM; bestKey = root; bestScale = 0; }
        if (cm > best) { best = cm; bestKey = root; bestScale = 1; }
    }

    auto setParam = [this] (const char* id, int index)
    {
        if (auto* prm = proc.apvts.getParameter (id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) index));
            prm->endChangeGesture();
        }
    };
    setParam ("key", bestKey);
    setParam ("scale", bestScale);
    detectButton.setButtonText (String (keyName (bestKey)) + " " + scaleName (bestScale));
    detectFlash = 90;
}

void Content::tick()
{
    tabs.tick();
    const auto sec = proc.getSection (proc.getActiveSection());

    if (editorView)
    {
        for (auto* r : rows) { r->refresh (sec); r->tick(); }
        sourceRow.tick();
        takeView.tick();
    }
    else
    {
        for (auto* c : cards) { c->refresh (sec); c->tick(); }
        sourceStrip.tick();
        choirStrip.tick();
    }

    timing.setValueQuiet (sec.timing);
    variation.setValueQuiet (sec.variation);
    detune.setValueQuiet (sec.detune);
    reverb.setValueQuiet (sec.reverb);

    if (detectFlash > 0 && --detectFlash == 0)
        detectButton.setButtonText ("DETECT KEY");

    const double bpm = proc.hostBpm.load();
    if (std::abs (bpm - lastBpm) > 0.01)
    {
        lastBpm = bpm;
        repaint (975, 50, 175, 34);
    }
    const String mode = proc.transferActive.load() ? "T" : (proc.takeActive.load() ? "E" : (proc.take.armed.load() ? "A" : "L"));
    if (mode != lastMode) { lastMode = mode; repaint (1060, 50, 90, 34); }
}

void Content::paint (Graphics& g)
{
    g.drawImageAt (woodLeft, 0, 0);
    g.drawImageAt (woodRight, W - 24, 0);
    g.drawImageAt (woodTop, 24, 0);
    g.drawImageAt (woodBottom, 24, H - 12);
    g.drawImageAt (panel, 24, 12);

    // panel edge shading
    g.setColour (Colours::black.withAlpha (0.45f));
    g.drawRect (24, 12, W - 48, H - 24, 2);
    g.setColour (Colours::white.withAlpha (0.12f));
    g.drawHorizontalLine (14, 26.0f, (float) W - 26.0f);

    drawScrew (g, { 38.0f, 26.0f }, 6.0f, 0.6f);
    drawScrew (g, { (float) W - 38.0f, 26.0f }, 6.0f, 2.1f);
    drawScrew (g, { 38.0f, (float) H - 21.0f }, 6.0f, 1.3f);
    drawScrew (g, { (float) W - 38.0f, (float) H - 21.0f }, 6.0f, 0.2f);

    // header
    drawMLogo (g, { 86.0f, 49.0f }, 25.0f);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.setFont (font (30.0f, true));
    g.drawText ("MATEO", 122, 24, 200, 32, Justification::centredLeft, false);
    g.setColour (col::text);
    g.drawText ("MATEO", 121, 22, 200, 32, Justification::centredLeft, false);
    g.setColour (col::gold);
    g.setFont (Font (FontOptions (30.0f)).withExtraKerningFactor (0.08f));
    g.drawText ("CHOIR", 228, 22, 120, 32, Justification::centredLeft, false);
    g.setColour (col::textDim);
    g.setFont (Font (FontOptions (10.5f, Font::bold)).withExtraKerningFactor (0.25f));
    g.drawText ("VOCAL ENSEMBLE  -  5 SINGERS", 122, 54, 240, 14, Justification::centredLeft, false);

    // BPM / host
    g.setColour (col::textDim);
    g.setFont (font (10.0f, true));
    g.drawText ("TEMPO", 984, 52, 60, 12, Justification::centredLeft, false);
    g.setColour (col::text);
    g.setFont (font (16.0f, true));
    g.drawText (String (lastBpm, 1) + " BPM", 984, 63, 80, 18, Justification::centredLeft, false);

    // what the choir is doing right now
    {
        String mode = "LIVE";
        Colour mc = col::textDim;
        if (proc.transferActive.load())       { mode = "TRANSFER"; mc = Colour (0xffff6b60); }
        else if (proc.takeActive.load())      { mode = "EDITED NOTES"; mc = col::gold; }
        else if (proc.take.armed.load())      { mode = "TRANSFER ARMED"; mc = Colour (0xffff6b60); }
        g.setColour (col::textDim);
        g.setFont (font (10.0f, true));
        g.drawText ("MODE", 1066, 52, 70, 12, Justification::centredLeft, false);
        g.setColour (mc);
        g.setFont (font (11.0f, true));
        g.drawFittedText (mode, 1066, 64, 82, 16, Justification::centredLeft, 1, 0.7f);
    }

    // bottom modules
    auto module = [&] (Rectangle<float> r, const String& title)
    {
        drawInset (g, r, 10.0f);
        g.setColour (col::textDim);
        g.setFont (Font (FontOptions (11.0f, Font::bold)).withExtraKerningFactor (0.2f));
        g.drawText (title, r.withHeight (22.0f).translated (0, 4), Justification::centred, false);
        g.setColour (Colours::white.withAlpha (0.08f));
        g.drawHorizontalLine ((int) r.getY() + 26, r.getX() + 20.0f, r.getRight() - 20.0f);
    };
    module ({ 36.0f, 552.0f, 372.0f, 172.0f }, "ENSEMBLE  -  SECTION " + String::charToString ((juce_wchar) ('A' + proc.getActiveSection())));
    module ({ 418.0f, 552.0f, 404.0f, 172.0f }, "HARMONY ENGINE");
    module ({ 832.0f, 552.0f, 312.0f, 172.0f }, "PERFORMANCE");

    g.setColour (col::textDim);
    g.setFont (font (10.0f, true));
    g.drawText ("KEY", 432, 584, 60, 12, Justification::centredLeft, false);
    g.drawText ("SCALE", 516, 584, 80, 12, Justification::centredLeft, false);
    g.drawText ("CHORDS FROM", 432, 631, 120, 12, Justification::centredLeft, false);
    g.drawText ("CHORD", 646, 692, 40, 12, Justification::centredLeft, false);
    g.drawText ("MELODY", 700, 692, 50, 12, Justification::centredRight, false);
}

void Content::resized()
{
    tabs.setBounds (366, 24, 600, 50);
    mixerButton.setBounds (982, 22, 72, 26);
    editorButton.setBounds (1058, 22, 72, 26);

    // mixer view
    sourceStrip.setBounds (36, 92, 84, 450);
    int x = 130;
    for (auto* c : cards) { c->setBounds (x, 92, 176, 450); x += 186; }
    choirStrip.setBounds (1060, 92, 84, 450);

    // editor view
    sourceRow.setBounds (36, 92, 260, 71);
    int y = 92 + 75;
    for (auto* r : rows) { r->setBounds (36, y, 260, 71); y += 75; }
    takeView.setBounds (306, 92, 838, 450);

    // bottom row
    const int ky = 582, kw = 88, kh = 100;
    timing.setBounds    (44, ky, kw, kh);
    variation.setBounds (134, ky, kw, kh);
    detune.setBounds    (224, ky, kw, kh);
    reverb.setBounds    (314, ky, kw, kh);

    keyBox.setBounds (432, 598, 74, 26);
    scaleBox.setBounds (512, 598, 118, 26);
    chordBox.setBounds (432, 645, 198, 26);
    detectButton.setBounds (432, 680, 198, 28);
    harmonize.setBounds (636, ky, 96, kh + 8);
    smooth.setBounds (728, ky, 88, kh);

    vibrato.setBounds (846, ky, kw, kh);
    life.setBounds    (944, ky, kw, kh);
    width.setBounds   (1042, ky, kw, kh);
}

} // namespace mateo::ui
