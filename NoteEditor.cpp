#include "NoteEditor.h"
#include <cmath>
#include <climits>

namespace mateo::ui
{
using namespace juce;

namespace
{
    constexpr float kKeysW = 44.0f, kRulerH = 16.0f, kLaneH = 13.0f, kScrollH = 12.0f;

    Colour trackColour (int t)  { return t < kNumVoices ? col::voice (t) : col::source; }

    bool inScaleUI (int note, int key, int scale)
    {
        return nearestScaleNote ((float) note, key, scale) == note;
    }

    String noteText (float pitch)
    {
        const int n = (int) std::lround (pitch);
        const int cents = (int) std::lround ((pitch - (float) n) * 100.0f);
        return String (keyName (n)) + String (n / 12 - 1) + (cents == 0 ? String() : (cents > 0 ? " +" : " ") + String (cents) + " ct");
    }

    const Colour sectionColours[kNumSections] = { Colour (0xfff6c445), Colour (0xff4fe0a8), Colour (0xff4fc8f6), Colour (0xffbd98ff),
                                                  Colour (0xffffa36e), Colour (0xffff6f91), Colour (0xff9be15d), Colour (0xffb0b0b0) };

    /** Melodyne-style Correct Pitch macro: pitch centre and pitch drift sliders with live preview. */
    class CorrectPitchPanel : public Component
    {
    public:
        std::function<void (float, float)> onChange;

        CorrectPitchPanel()
        {
            for (auto* s : { &centre, &drift })
            {
                s->setSliderStyle (Slider::LinearHorizontal);
                s->setRange (0.0, 100.0, 1.0);
                s->setTextBoxStyle (Slider::TextBoxRight, false, 48, 20);
                s->setTextValueSuffix (" %");
                s->setColour (Slider::trackColourId, col::gold);
                s->setColour (Slider::thumbColourId, col::text);
                s->setColour (Slider::textBoxTextColourId, col::text);
                s->onValueChange = [this] { if (onChange) onChange ((float) centre.getValue() / 100.0f, (float) drift.getValue() / 100.0f); };
                addAndMakeVisible (s);
            }
            centre.setValue (0.0, dontSendNotification);
            drift.setValue (0.0, dontSendNotification);
            setSize (320, 110);
        }

        void paint (Graphics& g) override
        {
            g.setColour (col::text);
            g.setFont (font (13.0f, true));
            g.drawText ("CORRECT PITCH", 12, 6, 200, 18, Justification::centredLeft);
            g.setColour (col::textDim);
            g.setFont (font (11.0f, true));
            g.drawText ("Pitch centre", 12, 32, 90, 20, Justification::centredLeft);
            g.drawText ("Pitch drift", 12, 66, 90, 20, Justification::centredLeft);
            g.setFont (font (10.0f));
            g.drawText ("selected notes, or the whole track when nothing is selected", 12, 92, 300, 14, Justification::centredLeft);
        }

        void resized() override
        {
            centre.setBounds (100, 30, 210, 24);
            drift.setBounds (100, 64, 210, 24);
        }

        Slider centre, drift;
    };
}

//==============================================================================
NoteRoll::NoteRoll (MateoChoirProcessor& p) : proc (p), take (p.take)
{
    setWantsKeyboardFocus (true);
    hScroll.addListener (this);
    hScroll.setAutoHide (false);
    hScroll.setColour (ScrollBar::thumbColourId, col::gold.withAlpha (0.6f));
    addAndMakeVisible (hScroll);
}

NoteRoll::~NoteRoll()
{
    hScroll.removeListener (this);
}

Rectangle<float> NoteRoll::rollArea() const
{
    auto b = getLocalBounds().toFloat().reduced (3.0f);
    b.removeFromTop (kRulerH + kLaneH);
    b.removeFromBottom (kScrollH);
    b.removeFromLeft (kKeysW);
    return b;
}

float NoteRoll::rowHeight() const              { return rollArea().getHeight() / noteRange; }
float NoteRoll::xOf (double t) const           { return rollArea().getX() + (float) ((t - viewStart) / spp); }
double NoteRoll::timeAt (float x) const        { return viewStart + (double) (x - rollArea().getX()) * spp; }
float NoteRoll::yOf (float note) const         { const auto r = rollArea(); return r.getBottom() - (note - lowNote) / noteRange * r.getHeight(); }
float NoteRoll::noteAt (float y) const         { const auto r = rollArea(); return lowNote + (r.getBottom() - y) / r.getHeight() * noteRange; }

Rectangle<float> NoteRoll::noteBounds (const ChoirNote& n) const
{
    const float rh = rowHeight();
    const float x0 = xOf ((double) n.start), x1 = xOf ((double) n.end);
    return { x0, yOf (n.pitch) - rh * 0.5f, jmax (2.0f, x1 - x0), rh };
}

int NoteRoll::hitNote (int track, Point<float> p, bool& nearLeft, bool& nearRight) const
{
    nearLeft = nearRight = false;
    const auto& notes = take.getNotes()[(size_t) track];
    int best = -1;
    float bestDist = 1.0e9f;
    for (int i = 0; i < (int) notes.size(); ++i)
    {
        const auto& n = notes[(size_t) i];
        const auto r = noteBounds (n).expanded (2.0f, rowHeight() * 0.15f);
        if (! r.contains (p)) continue;
        const float d = std::abs (p.y - r.getCentreY());
        if (d < bestDist) { bestDist = d; best = i; }
    }
    if (best >= 0)
    {
        const auto r = noteBounds (notes[(size_t) best]);
        if (r.getWidth() > 16.0f)
        {
            nearLeft = p.x - r.getX() < 6.0f;
            nearRight = r.getRight() - p.x < 6.0f;
        }
    }
    return best;
}

float NoteRoll::snapPitch (float p, bool forceGrid) const
{
    int grid = pitchGrid;
    if (forceGrid && grid == 2) grid = 1;
    if (grid == 2) return p;
    if (grid == 1) return std::round (p);
    const int key = (int) proc.apvts.getRawParameterValue ("key")->load();
    const int scale = (int) proc.apvts.getRawParameterValue ("scale")->load();
    return (float) nearestScaleNote (p, key, scale);
}

double NoteRoll::ppqAt (int64_t t) const
{
    auto m = take.getModel();
    if (m == nullptr) return 0.0;
    const auto& mt = m->metaAt (t);
    const double k = std::round ((double) t / m->hop);
    return mt.ppq + ((double) t - k * m->hop) / m->sampleRate * mt.bpm / 60.0;
}

int64_t NoteRoll::sampleAtPpq (double ppq) const
{
    auto m = take.getModel();
    if (m == nullptr || m->meta == nullptr || m->meta->empty()) return 0;
    const auto& meta = *m->meta;
    size_t lo = 0, hi = meta.size() - 1;
    while (lo < hi)
    {
        const size_t mid = (lo + hi) / 2;
        if (meta[mid].ppq < ppq) lo = mid + 1; else hi = mid;
    }
    const size_t k = lo > 0 ? lo - 1 : 0;
    const double secs = (ppq - meta[k].ppq) * 60.0 / jmax (1.0, meta[k].bpm);
    return (int64_t) k * m->hop + (int64_t) std::llround (secs * m->sampleRate);
}

int64_t NoteRoll::snapTime (int64_t t) const
{
    if (timeGrid == 0) return t;
    auto m = take.getModel();
    if (m == nullptr) return t;
    const auto& mt = m->metaAt (t);
    if (! mt.hasPpq) return t;
    const double grid = timeGrid == 1 ? mt.beatsPerBar : (timeGrid == 2 ? 1.0 : (timeGrid == 3 ? 0.5 : 0.25));
    return sampleAtPpq (std::round (ppqAt (t) / grid) * grid);
}

//==============================================================================
void NoteRoll::initView()
{
    auto m = take.getModel();
    if (m == nullptr) return;
    const double sr = m->sampleRate;
    const double len = (double) (take.getRangeEnd() - take.getRangeStart());
    const double visible = jlimit (sr * 4.0, sr * 14.0, len + sr);
    spp = visible / jmax (100.0f, rollArea().getWidth());
    viewStart = (double) take.getRangeStart() - sr * 0.3;

    std::vector<float> centres;
    for (auto& s : take.getSourceNotes()) centres.push_back (s.centre);
    if (! centres.empty())
    {
        std::nth_element (centres.begin(), centres.begin() + (std::ptrdiff_t) centres.size() / 2, centres.end());
        lowNote = std::round (centres[centres.size() / 2] - noteRange * 0.5f);
    }
    viewInitialised = true;
}

void NoteRoll::tick()
{
    playhead = proc.playheadSample.load();
    playing = proc.hostPlaying.load();

    if (! take.hasTake() || take.getModel() == nullptr)
        viewInitialised = false;
    else if (! viewInitialised)
        initView();

    if (take.getVersion() != seenVersion && drag == Drag::none)
    {
        const auto& notes = take.getNotes()[(size_t) selectedTrack];
        selection.erase (std::remove_if (selection.begin(), selection.end(), [&] (int i) { return i < 0 || i >= (int) notes.size(); }), selection.end());
        seenVersion = take.getVersion();
    }

    if (follow && playing && viewInitialised && drag == Drag::none)
    {
        const double visible = rollArea().getWidth() * spp;
        if ((double) playhead < viewStart || (double) playhead > viewStart + visible * 0.92)
            viewStart = (double) playhead - visible * 0.08;
    }
    updateScrollBar();
    repaint();
}

void NoteRoll::updateScrollBar()
{
    auto m = take.getModel();
    if (m == nullptr) { hScroll.setRangeLimits (0.0, 1.0); hScroll.setCurrentRange (0.0, 1.0); return; }
    const double sr = m->sampleRate;
    const double lo = jmin (viewStart, (double) take.getRangeStart() - sr * 2.0);
    const double visible = rollArea().getWidth() * spp;
    const double hi = jmax (viewStart + visible, (double) take.getRangeEnd() + sr * 2.0);
    hScroll.setRangeLimits (lo, hi, dontSendNotification);
    hScroll.setCurrentRange (viewStart, visible, dontSendNotification);
}

void NoteRoll::scrollBarMoved (ScrollBar*, double newRangeStart)
{
    viewStart = newRangeStart;
    repaint();
}

void NoteRoll::resized()
{
    const auto b = getLocalBounds().reduced (3);
    hScroll.setBounds (b.getX() + (int) kKeysW, b.getBottom() - (int) kScrollH, b.getWidth() - (int) kKeysW, (int) kScrollH);
}

void NoteRoll::setTrack (int t)
{
    t = jlimit (0, kNumTracks - 1, t);
    if (t == selectedTrack) return;
    selectedTrack = t;
    selection.clear();
    if (onTrackChanged) onTrackChanged (t);
    repaint();
}

void NoteRoll::selectAll()
{
    selection.clear();
    for (int i = 0; i < (int) take.getNotes()[(size_t) selectedTrack].size(); ++i)
        selection.push_back (i);
    repaint();
}

String NoteRoll::describe (const ChoirNote& n) const
{
    String s = noteText (n.pitch);
    s << "   vibrato " << roundToInt (n.modulation * 100.0f) << "%   drift " << roundToInt (n.drift * 100.0f) << "%";
    if (std::abs (n.formant) > 0.01f) s << "   formant " << (n.formant > 0 ? "+" : "") << String (n.formant, 1) << " st";
    if (std::abs (n.gainDb) > 0.05f)  s << "   " << (n.gainDb > 0 ? "+" : "") << String (n.gainDb, 1) << " dB";
    if (n.end - n.start != n.srcEnd - n.srcStart)
        s << "   stretch " << roundToInt (100.0 * (double) n.length() / (double) jmax ((int64_t) 1, n.srcEnd - n.srcStart)) << "%";
    if (n.muted) s << "   MUTED";
    if (n.edited) s << "   (edited)";
    return s;
}

//==============================================================================
void NoteRoll::paint (Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    drawInset (g, bounds, 8.0f);
    const auto roll = rollArea();
    const auto keys = Rectangle<float> (roll.getX() - kKeysW, roll.getY(), kKeysW, roll.getHeight());
    const auto ruler = Rectangle<float> (roll.getX(), bounds.getY() + 3.0f, roll.getWidth(), kRulerH);
    const auto lane = Rectangle<float> (roll.getX(), ruler.getBottom(), roll.getWidth(), kLaneH);
    const int key = (int) proc.apvts.getRawParameterValue ("key")->load();
    const int scale = (int) proc.apvts.getRawParameterValue ("scale")->load();
    const float rh = rowHeight();
    auto m = take.getModel();

    // ---- pitch rows
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (roll.toNearestInt());
        for (int n = (int) std::floor (lowNote) - 1; n <= (int) std::ceil (lowNote + noteRange) + 1; ++n)
        {
            const float y0 = yOf ((float) n + 0.5f), y1 = yOf ((float) n - 0.5f);
            g.setColour (inScaleUI (n, key, scale) ? Colours::white.withAlpha (0.05f) : Colours::black.withAlpha (0.2f));
            g.fillRect (roll.getX(), y0, roll.getWidth(), y1 - y0);
            g.setColour (Colours::black.withAlpha ((((n - key) % 12) + 12) % 12 == 0 ? 0.55f : 0.22f));
            g.drawHorizontalLine ((int) y1, roll.getX(), roll.getRight());
        }
    }

    if (m != nullptr && m->hops != nullptr && m->meta != nullptr)
    {
        const double sr = m->sampleRate;
        const double t0 = timeAt (roll.getX()), t1 = timeAt (roll.getRight());
        const auto& hops = *m->hops;
        const auto& meta = *m->meta;
        const int hop = m->hop;

        // ---- bars, beats, sections
        {
            Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (roll.getUnion (ruler).getUnion (lane).toNearestInt());
            const int k0 = jmax (0, (int) std::floor (t0 / hop)), k1 = jmin ((int) meta.size() - 1, (int) std::ceil (t1 / hop));
            int lastBar = INT_MIN, lastBeat = INT_MIN, runSection = -1;
            float runX = roll.getX();
            const double pxPerBeat = 60.0 / jmax (1.0, meta.empty() ? 120.0 : meta[(size_t) jmax (0, k0)].bpm) * sr / spp;
            for (int k = k0; k <= k1 + 1; ++k)
            {
                const bool end = k > k1;
                const auto& mt = meta[(size_t) jmin (k, (int) meta.size() - 1)];
                const float x = xOf ((double) k * hop);
                if (! end && mt.hasPpq)
                {
                    const int bar = (int) std::floor (mt.ppq / jmax (1.0, mt.beatsPerBar));
                    const int beat = (int) std::floor (mt.ppq);
                    if (bar != lastBar && lastBar != INT_MIN)
                    {
                        g.setColour (Colours::white.withAlpha (0.14f));
                        g.drawVerticalLine ((int) x, roll.getY(), roll.getBottom());
                        g.setColour (col::textDim);
                        g.setFont (font (10.0f, true));
                        g.drawText (String (bar + 1), Rectangle<float> (x + 3.0f, ruler.getY(), 40.0f, ruler.getHeight()), Justification::centredLeft, false);
                        g.drawVerticalLine ((int) x, ruler.getY() + 3.0f, ruler.getBottom());
                    }
                    else if (beat != lastBeat && lastBeat != INT_MIN && pxPerBeat > 18.0)
                    {
                        g.setColour (Colours::white.withAlpha (0.05f));
                        g.drawVerticalLine ((int) x, roll.getY(), roll.getBottom());
                        g.setColour (col::textDim.withAlpha (0.5f));
                        g.drawVerticalLine ((int) x, ruler.getBottom() - 4.0f, ruler.getBottom());
                    }
                    lastBar = bar;
                    lastBeat = beat;
                }
                const int sec = mt.written ? mt.section : -1;
                if (end || sec != runSection)
                {
                    if (runSection >= 0)
                    {
                        const auto r = Rectangle<float> (runX, lane.getY() + 1.0f, x - runX, lane.getHeight() - 2.0f);
                        g.setColour (sectionColours[runSection].withAlpha (0.55f));
                        g.fillRoundedRectangle (r, 3.0f);
                        if (r.getWidth() > 60.0f)
                        {
                            g.setColour (Colour (0xff1c0507));
                            g.setFont (font (9.5f, true));
                            g.drawText (String::charToString ((juce_wchar) ('A' + runSection)) + "  " + proc.getSectionName (runSection).toUpperCase(),
                                        r.reduced (4.0f, 0.0f), Justification::centredLeft, false);
                        }
                    }
                    runSection = sec;
                    runX = x;
                }
            }
        }

        // ---- loudness reference for the blob thickness
        float maxRms = 0.02f;
        for (auto& h : hops) maxRms = jmax (maxRms, h.rms);

        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (roll.toNearestInt());

        // original vocal pitch, for reference
        if (selectedTrack != kSourceTrack)
        {
            Path orig; bool started = false;
            const int k0 = jmax (0, (int) std::floor (t0 / hop)), k1 = jmin ((int) hops.size() - 1, (int) std::ceil (t1 / hop));
            for (int k = k0; k <= k1; ++k)
            {
                const auto& h = hops[(size_t) k];
                if (! h.voiced) { started = false; continue; }
                const Point<float> pt (xOf ((double) k * hop), yOf (h.midi));
                if (! started) { orig.startNewSubPath (pt); started = true; } else orig.lineTo (pt);
            }
            g.setColour (col::source.withAlpha (0.28f));
            g.strokePath (orig, PathStrokeType (1.2f));
        }

        auto drawTrack = [&] (int t, bool active)
        {
            const auto& notes = take.getNotes()[(size_t) t];
            const auto c = trackColour (t);
            for (int i = 0; i < (int) notes.size(); ++i)
            {
                const auto& n = notes[(size_t) i];
                if ((double) n.end < t0 || (double) n.start > t1) continue;
                const auto r = noteBounds (n);
                const float yc = r.getCentreY();
                const bool sel = active && std::find (selection.begin(), selection.end(), i) != selection.end();
                const bool sourceUnedited = t == kSourceTrack && ! n.edited;

                // blob shaped by the loudness of the vocal it uses
                Path blob;
                const double srcLen = (double) (n.srcEnd - n.srcStart), len = (double) n.length();
                std::vector<Point<float>> top, bottom;
                for (float x = r.getX(); ; x += 3.0f)
                {
                    const float xx = jmin (x, r.getRight());
                    const double tl = (double) n.start + (double) (xx - r.getX()) * spp;
                    const double ts = (double) n.srcStart + (tl - (double) n.start) * srcLen / len;
                    const float rms = hops[(size_t) jlimit (0, (int) hops.size() - 1, (int) std::lround (ts / hop))].rms;
                    const float th = rh * (0.10f + 0.36f * std::sqrt (jlimit (0.0f, 1.0f, rms / maxRms)));
                    top.push_back ({ xx, yc - th });
                    bottom.push_back ({ xx, yc + th });
                    if (xx >= r.getRight()) break;
                }
                blob.startNewSubPath (top.front());
                for (auto& pt : top) blob.lineTo (pt);
                for (auto it = bottom.rbegin(); it != bottom.rend(); ++it) blob.lineTo (*it);
                blob.closeSubPath();
                blob = blob.createPathWithRoundedCorners (3.0f);

                if (n.muted)
                {
                    g.setColour (Colours::white.withAlpha (active ? 0.35f : 0.15f));
                    Path dashed;
                    const float dashes[] = { 3.0f, 3.0f };
                    PathStrokeType (1.0f).createDashedStroke (dashed, blob, dashes, 2);
                    g.fillPath (dashed);
                    continue;
                }

                const float fillA = active ? (sourceUnedited ? 0.35f : 0.6f) : 0.16f;
                g.setColour (c.withAlpha (fillA));
                g.fillPath (blob);
                g.setColour (sel ? Colours::white : c.withAlpha (active ? (n.edited ? 1.0f : 0.75f) : 0.3f));
                g.strokePath (blob, PathStrokeType (sel ? 2.0f : (n.edited && active ? 1.5f : 1.0f)));

                // the pitch line it will sing
                if (active && r.getWidth() > 8.0f)
                {
                    Path line; bool started = false;
                    const int k0 = jmax (0, (int) ((n.srcStart + hop - 1) / hop)), k1 = jmin ((int) hops.size() - 1, (int) (n.srcEnd / hop));
                    for (int k = k0; k <= k1; ++k)
                    {
                        const auto& h = hops[(size_t) k];
                        if (! h.voiced || std::abs (h.midi - n.centre) > 3.0f) { started = false; continue; }
                        const float v = n.pitch + (h.slow - n.centre) * n.drift + (h.midi - h.slow) * n.modulation;
                        const double tt = (double) n.start + ((double) k * hop - (double) n.srcStart) * len / jmax (1.0, srcLen);
                        const Point<float> pt (xOf (tt), yOf (v));
                        if (! started) { line.startNewSubPath (pt); started = true; } else line.lineTo (pt);
                    }
                    g.setColour (Colours::black.withAlpha (0.55f));
                    g.strokePath (line, PathStrokeType (2.2f));
                    g.setColour (Colours::white.withAlpha (0.9f));
                    g.strokePath (line, PathStrokeType (1.0f));
                }
            }
        };

        for (int t = 0; t < kNumTracks; ++t)
            if (t != selectedTrack)
                drawTrack (t, false);
        drawTrack (selectedTrack, true);

        // playhead
        if ((double) playhead >= t0 && (double) playhead <= t1)
        {
            g.setColour (col::gold);
            g.drawVerticalLine ((int) xOf ((double) playhead), roll.getY(), roll.getBottom());
        }

        if (drag == Drag::band)
        {
            const auto band = Rectangle<float> (dragStart, bandEnd);
            g.setColour (col::gold.withAlpha (0.12f));
            g.fillRect (band);
            g.setColour (col::gold.withAlpha (0.7f));
            g.drawRect (band, 1.0f);
        }

        // info about the note under the mouse (or the first selected)
        const auto& notes = take.getNotes()[(size_t) selectedTrack];
        int info = hoverIdx >= 0 ? hoverIdx : (selection.empty() ? -1 : selection.front());
        if (info >= 0 && info < (int) notes.size())
        {
            const auto text = describe (notes[(size_t) info]);
            const auto tr = Rectangle<float> (roll.getX() + 6.0f, roll.getBottom() - 22.0f, jmin (roll.getWidth() - 12.0f, 560.0f), 18.0f);
            g.setColour (Colours::black.withAlpha (0.6f));
            g.fillRoundedRectangle (tr, 4.0f);
            g.setColour (col::text);
            g.setFont (font (11.5f, true));
            g.drawText (text, tr.reduced (8.0f, 0.0f), Justification::centredLeft, false);
        }
    }
    else
    {
        g.setColour (col::textDim.withAlpha (0.85f));
        g.setFont (font (16.0f, true));
        const String line1 = take.isAnalysing() ? take.statusText() : "1.  Press TRANSFER     2.  Play your vocal in the DAW     3.  Stop";
        g.drawText (line1, roll.withTrimmedBottom (roll.getHeight() * 0.5f), Justification::centredBottom, false);
        g.setFont (font (12.5f));
        g.drawText ("The notes of all five voices and of your lead vocal then appear here, ready to move, tune and reshape.",
                    roll.withTrimmedTop (roll.getHeight() * 0.5f + 8.0f), Justification::centredTop, false);
    }

    // ---- keyboard
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (keys.toNearestInt());
        for (int n = (int) std::floor (lowNote) - 1; n <= (int) std::ceil (lowNote + noteRange) + 1; ++n)
        {
            const float y0 = yOf ((float) n + 0.5f), y1 = yOf ((float) n - 0.5f);
            const int pc = ((n % 12) + 12) % 12;
            const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
            g.setColour (black ? Colour (0xff1a1a1a) : Colour (0xffeee8e2));
            g.fillRect (keys.getX(), y0, black ? keys.getWidth() * 0.62f : keys.getWidth(), y1 - y0);
            g.setColour (Colours::black.withAlpha (0.35f));
            g.drawHorizontalLine ((int) y1, keys.getX(), keys.getRight());
            if (pc == 0 && rh > 7.0f)
            {
                g.setColour (Colour (0xff5a0a10));
                g.setFont (font (jmin (10.0f, rh), true));
                g.drawText (String (keyName (n)) + String (n / 12 - 1), Rectangle<float> (keys.getX(), y0, keys.getWidth() - 3.0f, y1 - y0),
                            Justification::centredRight, false);
            }
        }
    }

    // ruler / lane labels
    g.setColour (col::textDim.withAlpha (0.8f));
    g.setFont (font (9.0f, true));
    g.drawText ("BAR", Rectangle<float> (keys.getX(), ruler.getY(), kKeysW - 4.0f, ruler.getHeight()), Justification::centredRight, false);
    g.drawText ("SECT", Rectangle<float> (keys.getX(), lane.getY(), kKeysW - 4.0f, lane.getHeight()), Justification::centredRight, false);
}

//==============================================================================
void NoteRoll::mouseMove (const MouseEvent& e)
{
    mousePos = e.position;
    bool nl, nr;
    const int idx = rollArea().contains (e.position) ? hitNote (selectedTrack, e.position, nl, nr) : -1;
    if (idx != hoverIdx) { hoverIdx = idx; repaint(); }

    MouseCursor cur = MouseCursor::NormalCursor;
    if (tool == Tool::split && idx >= 0) cur = MouseCursor::CrosshairCursor;
    else if (tool == Tool::main && idx >= 0 && (nl || nr)) cur = MouseCursor::LeftRightResizeCursor;
    else if (idx >= 0 && tool != Tool::main) cur = MouseCursor::UpDownResizeCursor;
    else if (idx >= 0) cur = MouseCursor::DraggingHandCursor;
    setMouseCursor (cur);
}

void NoteRoll::mouseExit (const MouseEvent&)
{
    hoverIdx = -1;
    repaint();
}

void NoteRoll::ensureEditStarted()
{
    if (! editStarted)
    {
        take.beginEdit();
        editStarted = true;
    }
}

void NoteRoll::applyNotes (std::vector<ChoirNote> notes, const std::vector<int>& moved)
{
    std::vector<bool> fixed (notes.size(), false);
    for (size_t k = 0; k < moved.size(); ++k)
    {
        const int i = moved[k];
        if (i < 0 || i >= (int) notes.size()) continue;
        fixed[(size_t) i] = true;
        notes[(size_t) i].sourceIndex = -1000 - (int) k;      // tag to find it again after sorting
    }
    resolveOverlaps (notes, &fixed);

    selection.clear();
    for (int i = 0; i < (int) notes.size(); ++i)
        if (notes[(size_t) i].sourceIndex <= -1000)
        {
            selection.push_back (i);
            notes[(size_t) i].sourceIndex = -1;
        }
    take.setTrackNotes (selectedTrack, std::move (notes));
}

void NoteRoll::editSelected (const std::function<void (ChoirNote&)>& fn, bool commitNow)
{
    if (selection.empty()) return;
    take.beginEdit();
    auto notes = take.getNotes()[(size_t) selectedTrack];
    for (int i : selection)
        if (i >= 0 && i < (int) notes.size())
        {
            fn (notes[(size_t) i]);
            notes[(size_t) i].edited = true;
        }
    applyNotes (std::move (notes), selection);
    if (commitNow) take.commit();
}

void NoteRoll::splitAt (int idx, double t)
{
    auto notes = take.getNotes()[(size_t) selectedTrack];
    if (idx < 0 || idx >= (int) notes.size()) return;
    const auto n = notes[(size_t) idx];
    const int64_t at = (int64_t) t;
    const int64_t minLen = (int64_t) (0.02 * (take.getModel() != nullptr ? take.getModel()->sampleRate : 44100.0));
    if (at <= n.start + minLen || at >= n.end - minLen) return;
    const int64_t srcAt = n.srcStart + (int64_t) std::llround ((double) (at - n.start) * (double) (n.srcEnd - n.srcStart) / (double) n.length());
    auto a = n, b = n;
    a.end = at; a.srcEnd = srcAt; a.edited = true;
    b.start = at; b.srcStart = srcAt; b.edited = true;
    take.beginEdit();
    notes[(size_t) idx] = a;
    notes.insert (notes.begin() + idx + 1, b);
    applyNotes (std::move (notes), { idx, idx + 1 });
    take.commit();
}

void NoteRoll::mouseDown (const MouseEvent& e)
{
    grabKeyboardFocus();
    drag = Drag::none;
    editStarted = false;
    axisLocked = false;
    dragStart = e.position;
    if (take.getModel() == nullptr || ! rollArea().contains (e.position))
        return;

    bool nl = false, nr = false;
    int idx = hitNote (selectedTrack, e.position, nl, nr);
    if (idx < 0)
    {
        for (int t = 0; t < kNumTracks && idx < 0; ++t)
        {
            if (t == selectedTrack) continue;
            const int other = hitNote (t, e.position, nl, nr);
            if (other >= 0) { setTrack (t); idx = other; }
        }
    }

    if (e.mods.isPopupMenu())
    {
        if (idx >= 0)
        {
            if (std::find (selection.begin(), selection.end(), idx) == selection.end())
                selection = { idx };
            showNoteMenu (idx, e.position);
        }
        return;
    }

    if (idx < 0)
    {
        if (! e.mods.isShiftDown()) selection.clear();
        drag = Drag::band;
        bandEnd = e.position;
        repaint();
        return;
    }

    if (tool == Tool::split)
    {
        splitAt (idx, timeAt (e.position.x));
        return;
    }

    const bool already = std::find (selection.begin(), selection.end(), idx) != selection.end();
    if (e.mods.isShiftDown())
    {
        if (already) selection.erase (std::remove (selection.begin(), selection.end(), idx), selection.end());
        else selection.push_back (idx);
        if (already) { repaint(); return; }
    }
    else if (! already)
    {
        selection = { idx };
    }

    dragIdx = idx;
    dragOrig = take.getNotes()[(size_t) selectedTrack];
    dragSel = selection;
    if (tool == Tool::main)       drag = nl ? Drag::resizeLeft : (nr ? Drag::resizeRight : Drag::move);
    else if (tool == Tool::pitch) drag = Drag::pitchFine;
    else                          drag = Drag::param;
    repaint();
}

void NoteRoll::mouseDrag (const MouseEvent& e)
{
    mousePos = e.position;
    if (drag == Drag::band)
    {
        bandEnd = e.position;
        const auto band = Rectangle<float> (dragStart, bandEnd);
        selection.clear();
        const auto& notes = take.getNotes()[(size_t) selectedTrack];
        for (int i = 0; i < (int) notes.size(); ++i)
            if (noteBounds (notes[(size_t) i]).intersects (band))
                selection.push_back (i);
        repaint();
        return;
    }
    if (drag == Drag::none || dragIdx < 0 || dragIdx >= (int) dragOrig.size())
        return;

    const float dx = e.position.x - dragStart.x;
    const float dyPx = dragStart.y - e.position.y;
    const float dy = dyPx / rowHeight();

    if (drag == Drag::move && ! axisLocked)
    {
        if (std::abs (dx) < 4.0f && std::abs (dyPx) < 4.0f) return;
        axisLocked = true;
        axisVertical = std::abs (dyPx) >= std::abs (dx);
    }

    auto notes = dragOrig;
    const auto& primary = dragOrig[(size_t) dragIdx];
    const double sr = take.getModel() != nullptr ? take.getModel()->sampleRate : 44100.0;
    const int64_t minLen = (int64_t) (0.03 * sr);
    std::vector<int> moved = dragSel;

    switch (drag)   // NOLINT
    {
        case Drag::move:
            if (axisVertical)
            {
                const float delta = snapPitch (primary.pitch + dy) - primary.pitch;
                for (int i : dragSel) notes[(size_t) i].pitch = dragOrig[(size_t) i].pitch + delta;
            }
            else
            {
                const int64_t newStart = snapTime (primary.start + (int64_t) std::llround (dx * spp));
                const int64_t dt = newStart - primary.start;
                for (int i : dragSel) { notes[(size_t) i].start += dt; notes[(size_t) i].end += dt; }
            }
            break;

        case Drag::resizeLeft:
            notes[(size_t) dragIdx].start = jmin (primary.end - minLen, snapTime (primary.start + (int64_t) std::llround (dx * spp)));
            moved = { dragIdx };
            break;

        case Drag::resizeRight:
            notes[(size_t) dragIdx].end = jmax (primary.start + minLen, snapTime (primary.end + (int64_t) std::llround (dx * spp)));
            moved = { dragIdx };
            break;

        case Drag::pitchFine:
        {
            float target = primary.pitch + dy * 0.5f;
            if (e.mods.isShiftDown()) target = snapPitch (target, true);
            const float delta = target - primary.pitch;
            for (int i : dragSel) notes[(size_t) i].pitch = dragOrig[(size_t) i].pitch + delta;
            break;
        }

        case Drag::param:
            for (int i : dragSel)
            {
                auto& n = notes[(size_t) i];
                const auto& o = dragOrig[(size_t) i];
                if (tool == Tool::modulation)   n.modulation = jlimit (0.0f, 2.0f, o.modulation + dyPx * 0.01f);
                else if (tool == Tool::drift)   n.drift = jlimit (0.0f, 2.0f, o.drift + dyPx * 0.01f);
                else if (tool == Tool::formant) n.formant = jlimit (-12.0f, 12.0f, o.formant + dyPx * 0.04f);
                else if (tool == Tool::gain)    n.gainDb = jlimit (-36.0f, 12.0f, o.gainDb + dyPx * 0.15f);
            }
            break;

        case Drag::none:
        case Drag::band:
            break;
    }

    for (int i : moved) notes[(size_t) i].edited = true;
    ensureEditStarted();
    applyNotes (std::move (notes), moved);
    repaint();
}

void NoteRoll::mouseUp (const MouseEvent&)
{
    if (editStarted)
        take.commit();
    // after a drag the original indices are no longer valid: start fresh next time
    drag = Drag::none;
    editStarted = false;
    dragOrig.clear();
    repaint();
}

void NoteRoll::mouseDoubleClick (const MouseEvent& e)
{
    bool nl, nr;
    const int idx = hitNote (selectedTrack, e.position, nl, nr);
    if (idx < 0 || tool == Tool::split) return;
    if (std::find (selection.begin(), selection.end(), idx) == selection.end())
        selection = { idx };

    if (tool == Tool::main || tool == Tool::pitch) editSelected ([this] (ChoirNote& n) { n.pitch = snapPitch (n.pitch, true); });
    else if (tool == Tool::modulation)             editSelected ([] (ChoirNote& n) { n.modulation = n.modulation > 0.01f ? 0.0f : 1.0f; });
    else if (tool == Tool::drift)                  editSelected ([] (ChoirNote& n) { n.drift = n.drift > 0.01f ? 0.0f : 1.0f; });
    else if (tool == Tool::formant)                editSelected ([] (ChoirNote& n) { n.formant = 0.0f; });
    else if (tool == Tool::gain)                   editSelected ([] (ChoirNote& n) { n.muted = ! n.muted; });
}

void NoteRoll::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    const auto roll = rollArea();
    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
    {
        const double anchor = timeAt (e.position.x);
        spp = jlimit (4.0, 20000.0, spp * std::pow (2.0, -(double) w.deltaY * 2.0));
        viewStart = anchor - (double) (e.position.x - roll.getX()) * spp;
    }
    else if (e.mods.isAltDown())
    {
        const float anchor = noteAt (e.position.y);
        noteRange = jlimit (12.0f, 72.0f, noteRange * std::pow (2.0f, -w.deltaY * 2.0f));
        lowNote = anchor - (roll.getBottom() - e.position.y) / roll.getHeight() * noteRange;
    }
    else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
    {
        const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
        viewStart -= (double) d * roll.getWidth() * spp * 0.5;
    }
    else
    {
        lowNote += w.deltaY * 10.0f;
    }
    lowNote = jlimit (12.0f, 108.0f - noteRange, lowNote);
    updateScrollBar();
    repaint();
}

void NoteRoll::mouseMagnify (const MouseEvent& e, float scale)
{
    const double anchor = timeAt (e.position.x);
    spp = jlimit (4.0, 20000.0, spp / (double) scale);
    viewStart = anchor - (double) (e.position.x - rollArea().getX()) * spp;
    repaint();
}

bool NoteRoll::keyPressed (const KeyPress& k)
{
    const auto mods = k.getModifiers();
    if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey)
    {
        editSelected ([] (ChoirNote& n) { n.muted = true; });
        return true;
    }
    if (k.getKeyCode() == KeyPress::upKey || k.getKeyCode() == KeyPress::downKey)
    {
        const float dir = k.getKeyCode() == KeyPress::upKey ? 1.0f : -1.0f;
        const float step = mods.isShiftDown() ? 12.0f : (mods.isAltDown() ? 0.1f : 1.0f);
        editSelected ([this, dir, step, mods] (ChoirNote& n)
        {
            n.pitch += dir * step;
            if (! mods.isAltDown() && pitchGrid != 2) n.pitch = snapPitch (n.pitch);
        });
        return true;
    }
    if (mods.isCommandDown() && k.getKeyCode() == 'Z')
    {
        if (mods.isShiftDown()) take.redo(); else take.undo();
        selection.clear();
        return true;
    }
    if (mods.isCommandDown() && k.getKeyCode() == 'Y') { take.redo(); selection.clear(); return true; }
    if (mods.isCommandDown() && k.getKeyCode() == 'A') { selectAll(); return true; }
    return false;
}

void NoteRoll::showNoteMenu (int idx, Point<float>)
{
    PopupMenu vib, drift, form;
    for (int v : { 0, 50, 100, 150, 200 }) vib.addItem (100 + v, String (v) + " %");
    for (int v : { 0, 50, 100 })           drift.addItem (400 + v, String (v) + " %");
    for (int v : { -4, -2, 0, 2, 4 })      form.addItem (700 + v + 10, (v > 0 ? "+" : "") + String (v) + " st");

    const auto& notes = take.getNotes()[(size_t) selectedTrack];
    const bool muted = idx < (int) notes.size() && notes[(size_t) idx].muted;

    PopupMenu m;
    m.addSectionHeader (String (selection.size()) + (selection.size() == 1 ? " note" : " notes"));
    m.addItem (1, "Correct pitch (snap to grid)");
    m.addItem (2, muted ? "Unmute" : "Mute");
    m.addItem (3, "Split here");
    m.addSubMenu ("Vibrato (modulation)", vib);
    m.addSubMenu ("Pitch drift", drift);
    m.addSubMenu ("Formant", form);
    m.addSeparator();
    m.addItem (4, "Reset to the generated note");
    m.addItem (5, "Select all notes of this track");

    const double splitTime = timeAt (mousePos.x);
    SafePointer<NoteRoll> safe (this);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, idx, muted, splitTime] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& self = *safe;
        if (r == 1) self.editSelected ([&self] (ChoirNote& n) { n.pitch = self.snapPitch (n.pitch, true); });
        if (r == 2) self.editSelected ([muted] (ChoirNote& n) { n.muted = ! muted; });
        if (r == 3) self.splitAt (idx, splitTime);
        if (r == 4) { self.take.resetNotes (self.selectedTrack, self.selection); self.selection.clear(); }
        if (r == 5) self.selectAll();
        if (r >= 100 && r < 400) { const float v = (float) (r - 100) / 100.0f; self.editSelected ([v] (ChoirNote& n) { n.modulation = v; }); }
        if (r >= 400 && r < 700) { const float v = (float) (r - 400) / 100.0f; self.editSelected ([v] (ChoirNote& n) { n.drift = v; }); }
        if (r >= 700 && r < 800) { const float v = (float) (r - 710); self.editSelected ([v] (ChoirNote& n) { n.formant = v; }); }
    });
}

void NoteRoll::openCorrectPitch (Component& anchor)
{
    if (take.getModel() == nullptr) return;
    const auto snapshot = take.getNotes()[(size_t) selectedTrack];
    std::vector<int> targets = selection;
    if (targets.empty())
        for (int i = 0; i < (int) snapshot.size(); ++i) targets.push_back (i);
    if (targets.empty()) return;

    take.beginEdit();
    auto panel = std::make_unique<CorrectPitchPanel>();
    SafePointer<NoteRoll> safe (this);
    const int track = selectedTrack;
    panel->onChange = [safe, snapshot, targets, track] (float centre, float drift)
    {
        if (safe == nullptr || safe->selectedTrack != track) return;
        auto notes = snapshot;
        for (int i : targets)
        {
            auto& n = notes[(size_t) i];
            const auto& o = snapshot[(size_t) i];
            n.pitch = o.pitch + (safe->snapPitch (o.pitch, true) - o.pitch) * centre;
            n.drift = o.drift * (1.0f - drift);
            n.edited = o.edited || centre > 0.0f || drift > 0.0f;
        }
        safe->take.setTrackNotes (track, std::move (notes));
        safe->take.commit();
        safe->repaint();
    };
    CallOutBox::launchAsynchronously (std::move (panel), anchor.getScreenBounds(), nullptr);
}

void NoteRoll::showResetMenu (Component& anchor)
{
    PopupMenu m;
    m.addItem (1, "Reset selected notes", ! selection.empty());
    m.addItem (2, "Reset this track");
    m.addItem (3, "Reset all tracks");
    m.addSeparator();
    m.addItem (4, "Delete the transferred vocal");
    SafePointer<NoteRoll> safe (this);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&anchor), [safe] (int r)
    {
        if (safe == nullptr) return;
        auto& t = safe->take;
        if (r == 1) t.resetNotes (safe->selectedTrack, safe->selection);
        if (r == 2) t.resetTrack (safe->selectedTrack);
        if (r == 3) t.resetAll();
        if (r == 4) t.clearTake();
        safe->selection.clear();
    });
}

//==============================================================================
void DragFilesButton::mouseDrag (const MouseEvent& e)
{
    if (e.getDistanceFromDragStart() < 6 || ! getFiles) return;
    const auto files = getFiles();
    if (! files.isEmpty())
        DragAndDropContainer::performExternalDragDropOfFiles (files, false, this);
}

//==============================================================================
TakeView::TakeView (MateoChoirProcessor& p) : roll (p), proc (p), take (p.take), chordLane (p)
{
    addAndMakeVisible (chordLane);
    addAndMakeVisible (roll);
    roll.onTrackChanged = [this] (int t) { if (onTrackChanged) onTrackChanged (t); };

    transferButton.setColour (TextButton::buttonOnColourId, Colour (0xffff3b30));
    transferButton.setColour (TextButton::textColourOnId, Colours::white);
    transferButton.setTooltip ("Like Melodyne's Transfer: arm, play the vocal in the DAW, stop. The plugin keeps its own copy to edit.");
    transferButton.onClick = [this] { take.setArmed (! take.armed.load()); };

    playEdits.setClickingTogglesState (true);
    playEdits.setColour (TextButton::buttonOnColourId, col::gold);
    playEdits.setTooltip ("On: the choir plays your edited notes. Off: the choir follows the vocal live (no transfer needed).");
    playEditsAtt = std::make_unique<APVTS::ButtonAttachment> (proc.apvts, "takeOn", playEdits);

    undoButton.onClick = [this] { take.undo(); };
    redoButton.onClick = [this] { take.redo(); };
    followButton.setClickingTogglesState (true);
    followButton.setToggleState (true, dontSendNotification);
    followButton.setColour (TextButton::buttonOnColourId, col::gold);
    followButton.onClick = [this] { roll.follow = followButton.getToggleState(); };
    followButton.setTooltip ("Scroll with the DAW playhead");
    exportButton.setTooltip ("Render every voice and the tuned lead to WAV files (start at 0:00 of the project)");
    exportButton.onClick = [this] { take.exportStems(); };
    dragButton.setTooltip ("Drag the exported WAV files into your DAW (click: show the folder)");
    dragButton.getFiles = [this]
    {
        StringArray s;
        for (auto& f : take.getLastExport()) s.add (f.getFullPathName());
        return s;
    };
    dragButton.onClick = [this] { if (! take.getLastExport().isEmpty()) take.getLastExport().getFirst().revealToUser(); };

    for (auto* b : { &transferButton, &playEdits, &undoButton, &redoButton, &followButton, &exportButton, (TextButton*) &dragButton })
        addAndMakeVisible (b);

    const char* names[] = { "MAIN", "PITCH", "MOD", "DRIFT", "FORMANT", "AMP", "SPLIT" };
    const char* tips[] = {
        "Main: drag a note up/down (semitones on the grid) or left/right, drag its ends to stretch, double-click to snap to the grid",
        "Pitch: fine-tune in cents (Shift snaps), double-click corrects to the nearest note",
        "Pitch modulation: drag up/down to scale the vibrato (0-200 %), double-click toggles 0 / 100 %",
        "Pitch drift: drag to keep or straighten slow wandering, double-click toggles 0 / 100 %",
        "Formant: drag to change the timbre without changing the pitch, double-click resets",
        "Amplitude: drag to change the level of a note, double-click mutes it",
        "Split: click inside a note to cut it in two" };
    for (int i = 0; i < 7; ++i)
    {
        auto* b = toolButtons.add (new TextButton (names[i]));
        b->setRadioGroupId (4711);
        b->setClickingTogglesState (true);
        b->setColour (TextButton::buttonOnColourId, col::gold);
        b->setTooltip (tips[i]);
        b->onClick = [this, i] { roll.tool = (Tool) i; };
        addAndMakeVisible (b);
    }
    toolButtons[0]->setToggleState (true, dontSendNotification);

    pitchGridBox.addItem ("Grid: Scale", 1);
    pitchGridBox.addItem ("Grid: Chromatic", 2);
    pitchGridBox.addItem ("Grid: Off", 3);
    pitchGridBox.setSelectedId (1, dontSendNotification);
    pitchGridBox.onChange = [this] { roll.pitchGrid = pitchGridBox.getSelectedId() - 1; };
    pitchGridBox.setTooltip ("Pitch grid: where notes land when you move them");
    timeGridBox.addItem ("Time: Off", 1);
    timeGridBox.addItem ("Time: Bar", 2);
    timeGridBox.addItem ("Time: Beat", 3);
    timeGridBox.addItem ("Time: 1/8", 4);
    timeGridBox.addItem ("Time: 1/16", 5);
    timeGridBox.setSelectedId (1, dontSendNotification);
    timeGridBox.onChange = [this] { roll.timeGrid = timeGridBox.getSelectedId() - 1; };
    timeGridBox.setTooltip ("Time grid for moving and stretching notes");
    for (auto* c : { &pitchGridBox, &timeGridBox })
    {
        c->setJustificationType (Justification::centred);
        addAndMakeVisible (c);
    }

    correctButton.setTooltip ("Correct Pitch macro: pull pitch centres to the grid and straighten drift");
    correctButton.onClick = [this] { roll.openCorrectPitch (correctButton); };
    resetButton.onClick = [this] { roll.showResetMenu (resetButton); };
    addAndMakeVisible (correctButton);
    addAndMakeVisible (resetButton);
}

TakeView::~TakeView() = default;

void TakeView::tick()
{
    ++blink;
    const bool armed = take.armed.load();
    transferButton.setToggleState (armed && (proc.transferActive.load() || (blink / 8) % 2 == 0), dontSendNotification);
    transferButton.setButtonText (armed ? (proc.transferActive.load() ? "REC..." : "ARMED") : "TRANSFER");
    undoButton.setEnabled (take.canUndo());
    redoButton.setEnabled (take.canRedo());
    exportButton.setEnabled (take.getModel() != nullptr && ! take.isExporting());
    dragButton.setEnabled (! take.getLastExport().isEmpty());

    String s = take.statusText();
    if (take.hadOverflow()) s << "   (part of the audio was lost)";
    if (! take.getLastExportMessage().isEmpty() && ! take.isExporting() && ! armed)
        dragButton.setTooltip (take.getLastExportMessage() + "\nDrag into the DAW, or click to open the folder.");
    if (s != status) { status = s; repaint (0, 0, getWidth(), 28); }

    chordLane.tick();
    roll.tick();
}

void TakeView::paint (Graphics& g)
{
    const auto r = Rectangle<float> (198.0f, 0.0f, 340.0f, 26.0f);
    drawInset (g, r, 5.0f);
    g.setColour (take.armed.load() ? Colour (0xffff6b60) : col::text);
    g.setFont (font (11.5f, true));
    g.drawFittedText (status, r.reduced (8.0f, 0.0f).toNearestInt(), Justification::centredLeft, 1, 0.8f);
}

void TakeView::resized()
{
    transferButton.setBounds (0, 0, 96, 26);
    playEdits.setBounds (100, 0, 94, 26);
    int x = 544;
    for (auto* b : { &undoButton, &redoButton })        { b->setBounds (x, 0, 52, 26); x += 56; }
    followButton.setBounds (x, 0, 62, 26); x += 66;
    exportButton.setBounds (x, 0, 64, 26); x += 68;
    dragButton.setBounds (x, 0, getWidth() - x, 26);

    x = 0;
    const int widths[] = { 52, 56, 48, 54, 74, 50, 54 };
    for (int i = 0; i < toolButtons.size(); ++i) { toolButtons[i]->setBounds (x, 30, widths[i], 26); x += widths[i] + 3; }
    pitchGridBox.setBounds (412, 30, 112, 26);
    timeGridBox.setBounds (528, 30, 92, 26);
    correctButton.setBounds (624, 30, 124, 26);
    resetButton.setBounds (752, 30, getWidth() - 752, 26);

    chordLane.setBounds (0, 60, getWidth(), 36);
    roll.setBounds (0, 100, getWidth(), getHeight() - 100);
}

} // namespace mateo::ui
