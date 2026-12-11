#include "Take.h"
#include "PitchDetector.h"
#include <algorithm>
#include <cmath>

namespace mateo
{
namespace
{
    const TakeHop  kNoHop;
    const TakeMeta kNoMeta;

    float periodAtHops (const std::vector<TakeHop>& hops, int hop, double sr, int64_t t)
    {
        if (hops.empty()) return 0.0f;
        const double kf = (double) t / (double) hop;
        const int64_t last = (int64_t) hops.size() - 1;
        const int64_t k0 = juce::jlimit ((int64_t) 0, last, (int64_t) std::floor (kf));
        const int64_t k1 = juce::jmin (last, k0 + 1);
        const double frac = juce::jlimit (0.0, 1.0, kf - (double) k0);
        const auto& a = hops[(size_t) k0];
        const auto& b = hops[(size_t) k1];
        float midi = 0;
        if (a.voiced && b.voiced) midi = (float) (a.midi + (b.midi - a.midi) * frac);
        else if (frac < 0.5)      midi = a.voiced ? a.midi : 0.0f;
        else                      midi = b.voiced ? b.midi : 0.0f;
        if (midi <= 0) return 0.0f;
        const double f0 = 440.0 * std::pow (2.0, (midi - 69.0) / 12.0);
        return (float) (sr / f0);
    }
}

int RenderModel::hopIndex (int64_t t) const noexcept
{
    if (hops == nullptr || hops->empty()) return 0;
    return (int) juce::jlimit ((int64_t) 0, (int64_t) hops->size() - 1, (int64_t) std::llround ((double) t / hop));
}

const TakeHop& RenderModel::hopAt (int64_t t) const noexcept
{
    if (hops == nullptr || hops->empty()) return kNoHop;
    return (*hops)[(size_t) hopIndex (t)];
}

const TakeMeta& RenderModel::metaAt (int64_t t) const noexcept
{
    if (meta == nullptr || meta->empty()) return kNoMeta;
    const auto k = (size_t) juce::jlimit ((int64_t) 0, (int64_t) meta->size() - 1, (int64_t) std::llround ((double) t / hop));
    return (*meta)[k];
}

int laneMaskAtPpq (const SectionState& sec, double ppq, double beatsPerBar)
{
    const int bars = juce::jlimit (1, kMaxBars, sec.bars);
    const int bar = (int) std::floor (ppq / juce::jmax (1.0, beatsPerBar)) - (sec.startBar - 1);
    const int idx = ((bar % bars) + bars) % bars;
    return chordMaskFromCode (sec.chords[(size_t) idx]);
}

//==============================================================================
void analyseTake (const std::vector<float>& audio, double sr, std::vector<TakeHop>& hops, std::vector<TakeMark>& marks,
                  const std::atomic<bool>* cancel, std::atomic<float>* progress)
{
    PitchDetector det;
    det.prepare (sr);
    const int hop = det.hopSize();
    const int N = det.frameLength();
    const int64_t len = (int64_t) audio.size();
    const size_t numHops = (size_t) (len / hop + 1);

    hops.assign (numHops, {});
    std::vector<float> frame ((size_t) N, 0.0f);

    for (size_t k = 0; k < numHops; ++k)
    {
        if ((k & 255) == 0)
        {
            if (cancel != nullptr && cancel->load()) return;
            if (progress != nullptr) progress->store (0.9f * (float) k / (float) numHops);
        }
        const int64_t begin = (int64_t) k * hop - N / 2;
        float peak = 0.0f;
        for (int i = 0; i < N; ++i)
        {
            const int64_t idx = begin + i;
            const float x = (idx >= 0 && idx < len) ? audio[(size_t) idx] : 0.0f;
            frame[(size_t) i] = x;
            peak = juce::jmax (peak, std::abs (x));
        }
        if (peak < 0.002f)
            continue;

        float rms = 0;
        const float f0 = det.analyse (frame.data(), rms);
        auto& h = hops[k];
        h.rms = rms;
        if (f0 > 0.0f)
        {
            h.voiced = true;
            h.midi = 69.0f + 12.0f * std::log2 (f0 / 440.0f);
        }
    }

    // octave / twelfth slips: fold hops that jump away from the pitch just before or just after them
    {
        std::vector<float> orig ((size_t) numHops);
        for (size_t k = 0; k < numHops; ++k) orig[k] = hops[k].midi;
        std::vector<float> win;
        auto sideMedian = [&] (size_t k, int dir) -> float
        {
            win.clear();
            for (int j = 1; j <= 8; ++j)
            {
                const auto idx = (int64_t) k + dir * j;
                if (idx < 0 || idx >= (int64_t) numHops) break;
                if (! hops[(size_t) idx].voiced) break;
                win.push_back (orig[(size_t) idx]);
            }
            if (win.size() < 4) return -1000.0f;
            std::nth_element (win.begin(), win.begin() + (std::ptrdiff_t) win.size() / 2, win.end());
            return win[win.size() / 2];
        };
        for (size_t k = 0; k < numHops; ++k)
        {
            if (! hops[k].voiced) continue;
            for (float ref : { sideMedian (k, -1), sideMedian (k, 1) })
            {
                if (ref < -100.0f) continue;
                const float d = orig[k] - ref;
                bool folded = false;
                for (float jump : { 12.0f, 19.02f, 24.0f })
                {
                    if (std::abs (d - jump) < 1.2f) { hops[k].midi = orig[k] - jump; folded = true; break; }
                    if (std::abs (d + jump) < 1.2f) { hops[k].midi = orig[k] + jump; folded = true; break; }
                }
                if (folded) break;
            }
        }
    }

    // median of three against octave slips
    std::vector<float> m ((size_t) numHops);
    for (size_t k = 0; k < numHops; ++k) m[k] = hops[k].midi;
    for (size_t k = 1; k + 1 < numHops; ++k)
        if (hops[k - 1].voiced && hops[k].voiced && hops[k + 1].voiced)
        {
            float a = m[k - 1], b = m[k], c = m[k + 1];
            hops[k].midi = juce::jmax (juce::jmin (a, b), juce::jmin (juce::jmax (a, b), c));
        }

    // drop voiced islands shorter than 3 hops (noise, breaths)
    for (size_t k = 0; k < numHops;)
    {
        if (! hops[k].voiced) { ++k; continue; }
        size_t e = k;
        while (e < numHops && hops[e].voiced) ++e;
        if (e - k < 3)
            for (size_t j = k; j < e; ++j) { hops[j].voiced = false; hops[j].midi = 0; }
        k = e;
    }

    // zero-phase smoothing of the pitch = drift curve
    const float a = 1.0f - std::exp (-(float) hop / (float) sr / 0.12f);
    for (size_t k = 0; k < numHops;)
    {
        if (! hops[k].voiced) { ++k; continue; }
        size_t e = k;
        while (e < numHops && hops[e].voiced) ++e;
        std::vector<float> fwd (e - k), bwd (e - k);
        float st = hops[k].midi;
        for (size_t j = k; j < e; ++j) { st += (hops[j].midi - st) * a; fwd[j - k] = st; }
        st = hops[e - 1].midi;
        for (size_t j = e; j-- > k;) { st += (hops[j].midi - st) * a; bwd[j - k] = st; }
        for (size_t j = k; j < e; ++j) hops[j].slow = 0.5f * (fwd[j - k] + bwd[j - k]);
        k = e;
    }

    // pitch marks (one per period, on waveform peaks of the low-passed vocal)
    std::vector<float> lp ((size_t) len);
    const float lpCoef = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 900.0f / (float) sr);
    float state = 0;
    for (int64_t i = 0; i < len; ++i) { state += lpCoef * (audio[(size_t) i] - state); lp[(size_t) i] = state; }

    marks.clear();
    marks.reserve ((size_t) (len / 150 + 16));
    const float uvPeriod = (float) (sr / 180.0);
    int64_t last = 0;
    while (true)
    {
        float P = periodAtHops (hops, hop, sr, last);
        const bool v = P > 0.0f;
        if (! v) P = uvPeriod;
        const int64_t c = last + (int64_t) std::lround (P);
        if (c >= len) break;
        int64_t refined = c;
        if (v)
        {
            // the position whose waveform best matches the previous period keeps every mark on the same point of the cycle
            const int r = (int) (P * 0.25f);
            const int L = (int) (P * 0.5f);
            float best = -1.0e30f;
            for (int64_t k = c - r; k <= c + r; ++k)
            {
                if (k - L < 0 || k + L >= len || last - L < 0) continue;
                float score = 0;
                for (int j = -L; j <= L; ++j)
                    score += lp[(size_t) (last + j)] * lp[(size_t) (k + j)];
                if (score > best) { best = score; refined = k; }
            }
            if (refined - last < (int64_t) (P * 0.6f))
                refined = c;
        }
        marks.push_back ({ refined, P, v });
        last = refined;
        if ((marks.size() & 4095) == 0 && cancel != nullptr && cancel->load()) return;
    }
    if (progress != nullptr) progress->store (1.0f);
}

std::vector<TakeMeta> buildMeta (const std::map<int64_t, BlockInfo>& log, size_t numHops, int hop, double sr)
{
    std::vector<TakeMeta> meta (numHops);
    TakeMeta prev;
    for (size_t k = 0; k < numHops; ++k)
    {
        const int64_t t = (int64_t) k * hop;
        auto it = log.upper_bound (t);
        TakeMeta m;
        m.section = prev.section;
        m.ppq = prev.ppq; m.bpm = prev.bpm; m.beatsPerBar = prev.beatsPerBar; m.hasPpq = prev.hasPpq;
        if (it != log.begin())
        {
            --it;
            const auto& b = it->second;
            if (t < it->first + b.numSamples)
            {
                m.written = true;
                m.section = b.section;
                m.midiMask = b.midiMask;
                m.bpm = b.bpm;
                m.beatsPerBar = b.beatsPerBar;
                m.hasPpq = b.hasPpq;
                m.ppq = b.ppq + (double) (t - it->first) / sr * b.bpm / 60.0;
            }
        }
        meta[k] = m;
        prev = m;
    }
    return meta;
}

//==============================================================================
std::vector<SourceNote> segmentNotes (const std::vector<TakeHop>& hops, const std::vector<TakeMeta>& meta,
                                      int hop, double sr, const GenerateSettings& gs)
{
    const int n = (int) hops.size();
    std::vector<int> mq ((size_t) n, -1);
    int cur = 60;
    bool prevVoiced = false;
    for (int k = 0; k < n; ++k)
    {
        if (! hops[(size_t) k].voiced) { prevVoiced = false; continue; }
        const int nearest = nearestScaleNote (hops[(size_t) k].midi, gs.key, gs.scale);
        if (! prevVoiced) cur = nearest;
        else if (nearest != cur && std::abs (hops[(size_t) k].midi - (float) cur) > 0.65f) cur = nearest;
        mq[(size_t) k] = cur;
        prevVoiced = true;
    }

    struct Seg { int a, b; bool runStart, runEnd; };
    std::vector<Seg> segs;
    const int minHops = 4;
    for (int k = 0; k < n;)
    {
        if (mq[(size_t) k] < 0) { ++k; continue; }
        int e = k;
        while (e < n && mq[(size_t) e] >= 0) ++e;           // voiced run [k, e)

        std::vector<Seg> runSegs;
        int segStart = k, segNote = mq[(size_t) k];
        for (int j = k + 1; j < e; ++j)
        {
            if (mq[(size_t) j] == segNote) continue;
            int hold = 0;                                     // does the new note hold?
            while (j + hold < e && mq[(size_t) (j + hold)] == mq[(size_t) j]) ++hold;
            if (hold >= minHops || j + hold >= e)
            {
                runSegs.push_back ({ segStart, j - 1, false, false });
                segStart = j;
                segNote = mq[(size_t) j];
            }
        }
        runSegs.push_back ({ segStart, e - 1, false, false });

        // merge too-short pieces into their neighbour
        std::vector<Seg> merged;
        for (auto& s : runSegs)
        {
            if (! merged.empty() && s.b - s.a + 1 < minHops) merged.back().b = s.b;
            else merged.push_back (s);
        }
        if (merged.size() > 1 && merged.front().b - merged.front().a + 1 < minHops)
        {
            merged[1].a = merged.front().a;
            merged.erase (merged.begin());
        }
        if (! merged.empty())
        {
            merged.front().runStart = true;
            merged.back().runEnd = true;
            if (! (merged.size() == 1 && merged[0].b - merged[0].a + 1 < minHops))
                for (auto& s : merged) segs.push_back (s);
        }
        k = e;
    }

    std::vector<SourceNote> notes;
    notes.reserve (segs.size());
    for (auto& s : segs)
    {
        SourceNote sn;
        sn.firstHop = s.a;
        sn.lastHop = s.b;
        sn.start = juce::jmax ((int64_t) 0, (int64_t) s.a * hop - hop / 2);
        sn.end = (int64_t) s.b * hop + hop / 2;

        std::vector<float> vals;
        const int len = s.b - s.a + 1;
        const int from = s.a + len / 5, to = s.b - len / 5;
        for (int k = from; k <= to; ++k) vals.push_back (hops[(size_t) k].midi);
        if (vals.empty()) vals.push_back (hops[(size_t) s.a].midi);
        std::nth_element (vals.begin(), vals.begin() + (std::ptrdiff_t) vals.size() / 2, vals.end());
        sn.centre = vals[vals.size() / 2];

        // the most common quantised note of the segment
        std::map<int, int> votes;
        for (int k = s.a; k <= s.b; ++k) ++votes[mq[(size_t) k]];
        int best = mq[(size_t) s.a], bestCount = 0;
        for (auto& [note, count] : votes) if (count > bestCount) { best = note; bestCount = count; }
        sn.mq = best;

        const auto& mm = meta.empty() ? TakeMeta() : meta[(size_t) juce::jlimit (0, (int) meta.size() - 1, (s.a + s.b) / 2)];
        const auto& ma = meta.empty() ? TakeMeta() : meta[(size_t) juce::jlimit (0, (int) meta.size() - 1, s.a)];
        sn.section = juce::jlimit (0, kNumSections - 1, mm.section);
        const auto& sec = gs.sections[(size_t) sn.section];
        if (gs.chordSource == 0)      sn.chordMask = ma.hasPpq ? laneMaskAtPpq (sec, ma.ppq + 0.01, ma.beatsPerBar) : chordMaskFromCode (sec.chords[0]);
        else if (gs.chordSource == 1) sn.chordMask = mm.midiMask;
        else                          sn.chordMask = 0;
        notes.push_back (sn);
    }

    // let the first and last notes of each phrase take their consonants with them
    const int64_t pre = (int64_t) (0.12 * sr), post = (int64_t) (0.08 * sr);
    for (size_t i = 0; i < notes.size(); ++i)
    {
        if (segs[i].runStart)
        {
            const int64_t prevEnd = i > 0 ? notes[i - 1].end : 0;
            const int64_t gap = notes[i].start - prevEnd;
            notes[i].start -= juce::jmin (pre, (int64_t) (gap * 0.7));
        }
        if (segs[i].runEnd)
        {
            const int64_t nextStart = i + 1 < notes.size() ? notes[i + 1].start : notes[i].end + post * 4;
            const int64_t gap = nextStart - notes[i].end;
            notes[i].end += juce::jmin (post, (int64_t) (gap * 0.3));
        }
    }
    return notes;
}

void computeNoteDrift (std::vector<TakeHop>& hops, const std::vector<SourceNote>& notes, int hop, double sr)
{
    for (auto& h : hops)
        h.slow = h.midi;
    const float a = 1.0f - std::exp (-(float) hop / (float) sr / 0.10f);
    std::vector<float> buf;
    for (const auto& n : notes)
    {
        const int first = juce::jlimit (0, (int) hops.size() - 1, n.firstHop);
        const int last  = juce::jlimit (first, (int) hops.size() - 1, n.lastHop);
        buf.resize ((size_t) (last - first + 1));
        for (int k = first; k <= last; ++k)
        {
            const auto& h = hops[(size_t) k];
            buf[(size_t) (k - first)] = h.voiced ? juce::jlimit (n.centre - 3.0f, n.centre + 3.0f, h.midi) : n.centre;
        }
        float st = buf.front();
        for (auto& v : buf) { st += (v - st) * a; v = st; }
        st = buf.back();
        for (size_t j = buf.size(); j-- > 0;) { st += (buf[j] - st) * a; buf[j] = st; }
        for (int k = first; k <= last; ++k)
            hops[(size_t) k].slow = buf[(size_t) (k - first)];
    }
}

//==============================================================================
void setNoteStart (ChoirNote& n, int64_t newStart)
{
    const double ratio = (double) (n.srcEnd - n.srcStart) / (double) n.length();
    n.srcStart += (int64_t) std::llround ((double) (newStart - n.start) * ratio);
    n.start = newStart;
}

void setNoteEnd (ChoirNote& n, int64_t newEnd)
{
    const double ratio = (double) (n.srcEnd - n.srcStart) / (double) n.length();
    n.srcEnd += (int64_t) std::llround ((double) (newEnd - n.end) * ratio);
    n.end = newEnd;
}

void resolveOverlaps (std::vector<ChoirNote>& notes, const std::vector<bool>* fixedIn)
{
    std::vector<size_t> order (notes.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort (order.begin(), order.end(), [&] (size_t a, size_t b) { return notes[a].start < notes[b].start; });

    std::vector<ChoirNote> sorted;
    std::vector<bool> fixed;
    for (auto i : order)
    {
        sorted.push_back (notes[i]);
        fixed.push_back (fixedIn != nullptr && i < fixedIn->size() && (*fixedIn)[i]);
    }

    const int64_t minLen = 64;
    std::vector<ChoirNote> out;
    std::vector<bool> outFixed;
    for (size_t i = 0; i < sorted.size(); ++i)
    {
        auto n = sorted[i];
        bool f = fixed[i];
        if (! out.empty() && n.start < out.back().end)
        {
            if (f && ! outFixed.back())
            {
                setNoteEnd (out.back(), n.start);
                if (out.back().length() < minLen) { out.pop_back(); outFixed.pop_back(); }
            }
            else
            {
                if (n.end <= out.back().end) continue;    // fully covered
                setNoteStart (n, out.back().end);
            }
        }
        if (n.length() >= minLen)
        {
            out.push_back (n);
            outFixed.push_back (f);
        }
    }
    notes = std::move (out);
}

void generateNotes (NoteTracks& tracks, const std::vector<SourceNote>& source, const GenerateSettings& gs)
{
    for (int track = 0; track < kNumTracks; ++track)
    {
        auto& notes = tracks[(size_t) track];
        std::vector<ChoirNote> result;
        for (auto& n : notes)
            if (n.edited)
                result.push_back (n);
        const size_t numEdited = result.size();

        for (size_t i = 0; i < source.size(); ++i)
        {
            const auto& sn = source[i];
            ChoirNote n;
            n.start = n.srcStart = sn.start;
            n.end = n.srcEnd = sn.end;
            n.centre = sn.centre;
            n.sourceIndex = (int) i;

            if (track == kSourceTrack)
            {
                n.pitch = sn.centre;
            }
            else
            {
                const auto& vs = gs.sections[(size_t) sn.section].voices[(size_t) track];
                if (! vs.on)
                    continue;
                int base = sn.mq;
                const int k = sn.chordMask;
                switch (vs.part)
                {
                    case partLead:    break;
                    case partUp1:     base = harmonyNote (sn.mq,  1, k, gs.harmonize, gs.key, gs.scale); break;
                    case partUp2:     base = harmonyNote (sn.mq,  2, k, gs.harmonize, gs.key, gs.scale); break;
                    case partUp3:     base = harmonyNote (sn.mq,  3, k, gs.harmonize, gs.key, gs.scale); break;
                    case partDown1:   base = harmonyNote (sn.mq, -1, k, gs.harmonize, gs.key, gs.scale); break;
                    case partDown2:   base = harmonyNote (sn.mq, -2, k, gs.harmonize, gs.key, gs.scale); break;
                    case partDown3:   base = harmonyNote (sn.mq, -3, k, gs.harmonize, gs.key, gs.scale); break;
                    case partOctUp:   base = sn.mq + 12; break;
                    case partOctDown: base = sn.mq - 12; break;
                    default:          break;
                }
                if (vs.part == partLead)
                {
                    n.pitch = sn.centre;
                }
                else
                {
                    n.pitch = (float) base;
                    n.modulation = 0.9f;
                    n.drift = 0.5f;
                }
            }

            bool covered = false;
            for (size_t e = 0; e < numEdited && ! covered; ++e)
                covered = result[e].start < n.end && n.start < result[e].end;
            if (! covered)
                result.push_back (n);
        }

        std::vector<bool> fixed (result.size(), false);
        for (size_t i = 0; i < numEdited; ++i) fixed[i] = true;
        resolveOverlaps (result, &fixed);
        notes = std::move (result);
    }
}

} // namespace mateo
