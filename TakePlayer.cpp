#include "TakePlayer.h"
#include <cmath>

namespace mateo
{
namespace
{
    constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
    const SingerInfo kLeadSinger { "Lead", "", false, 0.0f, 0.0f, 5.5f, 0.0f };
}

TakePlayer::TakePlayer()
{
    prepare (44100.0);
}

void TakePlayer::prepare (double sampleRate)
{
    sr = sampleRate > 0 ? sampleRate : 44100.0;
    minLag = (int) std::floor (sr / 1100.0);
    hMax = std::ceil (sr / 70.0) * 1.45;
    uvPeriod = (int) (sr / 180.0);
    for (int t = 0; t < kNumTracks; ++t)
    {
        tracks[(size_t) t].ola.assign (kOla, 0.0f);
        tracks[(size_t) t].rng.setSeed (0x5441 + t * 1013);
    }
    reverb.setSampleRate (sr);
    reset();
}

void TakePlayer::reset()
{
    static const float fixedDetune[kNumTracks] = { -1.0f, 0.7f, -0.45f, 1.0f, -0.8f, 0.0f };
    for (int t = 0; t < kNumTracks; ++t)
    {
        auto& tr = tracks[(size_t) t];
        std::fill (tr.ola.begin(), tr.ola.end(), 0.0f);
        tr.nextS = -1.0;
        tr.expect = std::numeric_limits<int64_t>::min();
        tr.noteIdx = 0;
        tr.markIdx = 0;
        tr.lastNote = -1;
        tr.lastNoteEnd = 0;
        tr.tgtSm = -1000.0f;
        tr.delay = tr.varCur = tr.varTarget = 0;
        tr.personal = tr.rng.nextFloat() * 2.0f - 1.0f;
        tr.detuneFixed = fixedDetune[t] * (0.8f + 0.4f * tr.rng.nextFloat());
        tr.drift = tr.driftTarget = 0;
        tr.vibPhase = tr.rng.nextFloat() * kTwoPi;
        tr.stab = 0;
        tr.lifeF = tr.lifeFTarget = tr.lifeA = tr.lifeATarget = tr.lifeClock = 0;
        tr.tiltLp = tr.gainL = tr.gainR = tr.level = 0;
    }
    reverb.reset();
    lastVersion = 0;
    coverIdx = 0;
}

TakeMark TakePlayer::nearestMark (const RenderModel& m, double ta, int64_t& cacheIdx) const
{
    if (m.marks == nullptr || m.marks->empty())
        return { (int64_t) ta, (float) uvPeriod, false };

    const auto& mk = *m.marks;
    const int64_t hi = (int64_t) mk.size() - 1;
    int64_t i = juce::jlimit ((int64_t) 0, hi, cacheIdx);
    if (std::abs ((double) mk[(size_t) i].pos - ta) > 20000.0)
    {
        auto it = std::lower_bound (mk.begin(), mk.end(), ta, [] (const TakeMark& a, double v) { return (double) a.pos < v; });
        i = juce::jlimit ((int64_t) 0, hi, (int64_t) (it - mk.begin()));
    }
    while (i < hi && (double) mk[(size_t) i + 1].pos <= ta) ++i;
    while (i > 0 && (double) mk[(size_t) i].pos > ta) --i;
    int64_t best = i;
    if (i < hi && std::abs ((double) mk[(size_t) i + 1].pos - ta) < std::abs ((double) mk[(size_t) i].pos - ta))
        best = i + 1;
    cacheIdx = i;
    return mk[(size_t) best];
}

float TakePlayer::coverAt (const RenderModel& m, int64_t t, size_t& idx) const
{
    const auto& notes = m.notes[(size_t) kSourceTrack];
    if (notes.empty()) return 0.0f;
    if (idx >= notes.size() || (idx > 0 && notes[idx - 1].end > t) || notes[idx].start > t + (int64_t) sr)
        idx = (size_t) (std::lower_bound (notes.begin(), notes.end(), t, [] (const ChoirNote& n, int64_t v) { return n.end <= v; }) - notes.begin());
    while (idx < notes.size() && notes[idx].end <= t) ++idx;
    if (idx >= notes.size()) return 0.0f;
    const auto& n = notes[idx];
    if (t < n.start || ! (n.edited || n.muted)) return 0.0f;
    const float fade = (float) (0.010 * sr);
    return juce::jlimit (0.0f, 1.0f, (float) juce::jmin (t - n.start, n.end - t) / fade);
}

//==============================================================================
void TakePlayer::renderTrack (int track, const RenderModel& m, int64_t t0, int n, float* out,
                              const GlobalParams& gp, const std::array<SectionState, kNumSections>& sections)
{
    auto& tr = tracks[(size_t) track];
    const auto& notes = m.notes[(size_t) track];
    const bool isSource = track == kSourceTrack;
    static const float timingMs[5] = { -22.0f, -11.0f, 0.0f, 11.0f, 22.0f };

    if (t0 != tr.expect)
    {
        std::fill (tr.ola.begin(), tr.ola.end(), 0.0f);
        tr.nextS = (double) t0 - hMax;
        tr.noteIdx = (size_t) (std::lower_bound (notes.begin(), notes.end(), (int64_t) tr.nextS,
                                                 [] (const ChoirNote& a, int64_t v) { return a.end <= v; }) - notes.begin());
        tr.lastNote = -1;
        tr.tgtSm = -1000.0f;
    }
    tr.expect = t0 + n;

    const auto audioLen = m.length();
    const float* audio = m.audio != nullptr ? m.audio->data() : nullptr;
    const double limit = (double) (t0 + n) + hMax;
    const float fadeLen = (float) (0.010 * sr);

    while (tr.nextS < limit && audio != nullptr)
    {
        const double s = tr.nextS;
        while (tr.noteIdx < notes.size() && (double) notes[tr.noteIdx].end <= s) ++tr.noteIdx;
        if (tr.noteIdx >= notes.size()) { tr.nextS = limit; break; }

        const auto& nt = notes[tr.noteIdx];
        if (s < (double) nt.start)
        {
            tr.nextS = (double) nt.start;
            continue;
        }
        if (nt.muted || (isSource && ! nt.edited))
        {
            tr.nextS = (double) nt.end;
            continue;
        }

        const int secIdx = juce::jlimit (0, kNumSections - 1, m.metaAt ((int64_t) s).section);
        const auto& sec = sections[(size_t) secIdx];
        const VoiceState vs = isSource ? VoiceState() : sec.voices[(size_t) track];
        const auto& si = isSource ? kLeadSinger : singerInfo (vs.singer);

        // ---- note onset
        if ((int) tr.noteIdx != tr.lastNote)
        {
            tr.stab = 0.0f;
            tr.varTarget = (tr.rng.nextFloat() * 2.0f - 1.0f) * sec.variation * 14.0f;
            if (nt.start - tr.lastNoteEnd > (int64_t) (0.1 * sr))
                tr.tgtSm = -1000.0f;
            tr.lastNote = (int) tr.noteIdx;
        }
        tr.lastNoteEnd = nt.end;

        // ---- timing (voices only)
        if (! isSource)
        {
            const float delayMs = timingMs[juce::jlimit (0, 4, sec.timing)] + si.timingMs * 0.6f
                                + tr.personal * (1.5f + 5.0f * sec.variation) + tr.varCur;
            const float target = juce::jlimit (-0.03f * (float) sr, 0.03f * (float) sr, delayMs * 0.001f * (float) sr);
            tr.delay += (target - tr.delay) * 0.08f;
        }
        else
        {
            tr.delay = 0.0f;
        }

        const double frac = (s - (double) nt.start) / (double) nt.length();
        const double ta = (double) nt.srcStart + frac * (double) (nt.srcEnd - nt.srcStart) - tr.delay;
        const TakeMark mk = nearestMark (m, ta, tr.markIdx);
        const TakeHop& h = m.hopAt (mk.pos);
        const float Pa = juce::jmax (mk.period, (float) minLag);
        const float dtA = Pa / (float) sr;

        float ratio = 1.0f;
        if (mk.voiced && h.voiced && h.midi > 0.0f)
        {
            const float tau = isSource ? 0.02f : 0.005f + gp.smooth * 0.08f;
            if (tr.tgtSm < -100.0f) tr.tgtSm = nt.pitch;
            else                    tr.tgtSm += (nt.pitch - tr.tgtSm) * (1.0f - std::exp (-dtA / tau));

            float outNote = tr.tgtSm + (h.slow - nt.centre) * nt.drift + (h.midi - h.slow) * nt.modulation;
            if (! isSource)
            {
                outNote += (tr.detuneFixed * 0.14f + tr.drift * 0.06f) * sec.detune;
                tr.stab = juce::jmin (1.0f, tr.stab + dtA / 0.45f);
                outNote += std::sin (tr.vibPhase) * gp.vibrato * 0.35f * tr.stab;
            }
            ratio = juce::jlimit (0.25f, 4.0f, std::pow (2.0f, (outNote - h.midi) / 12.0f));
        }

        const float Ps = juce::jmax (Pa / ratio, (float) minLag * 0.5f);
        const float dt = Ps / (float) sr;

        if (! isSource)
        {
            tr.vibPhase += kTwoPi * si.vibRate * (1.0f + 0.04f * (float) track) * dt;
            if (tr.vibPhase > kTwoPi) tr.vibPhase -= kTwoPi;
            tr.varCur += (tr.varTarget - tr.varCur) * juce::jmin (1.0f, dt / 0.06f);
            if (tr.rng.nextFloat() < dt * 1.5f) tr.driftTarget = tr.rng.nextFloat() * 2.0f - 1.0f;
            tr.drift += (tr.driftTarget - tr.drift) * juce::jmin (1.0f, dt / 0.4f);
            tr.lifeClock += dt;
            if (tr.lifeClock > 0.45f)
            {
                tr.lifeClock = 0;
                tr.lifeFTarget = tr.rng.nextFloat() * 2.0f - 1.0f;
                tr.lifeATarget = tr.rng.nextFloat() * 2.0f - 1.0f;
            }
            tr.lifeF += (tr.lifeFTarget - tr.lifeF) * juce::jmin (1.0f, dt / 0.35f);
            tr.lifeA += (tr.lifeATarget - tr.lifeA) * juce::jmin (1.0f, dt / 0.35f);
        }

        float fSemis = nt.formant;
        if (! isSource)
            fSemis += si.formantSemis + vs.character * 4.0f + tr.lifeF * gp.life * 1.2f;
        const float fr = juce::jlimit (0.6f, 1.7f, std::pow (2.0f, fSemis / 12.0f));
        const double H = juce::jmin ((double) (Pa / fr), hMax);
        float gain = juce::jlimit (0.2f, 2.5f, (float) (Ps / H)) * juce::Decibels::decibelsToGain (nt.gainDb);

        // fades only where the note does not join a neighbour
        const bool joinPrev = tr.noteIdx > 0 && notes[tr.noteIdx - 1].end >= nt.start - 16 && ! notes[tr.noteIdx - 1].muted
                              && ! (isSource && ! notes[tr.noteIdx - 1].edited);
        const bool joinNext = tr.noteIdx + 1 < notes.size() && notes[tr.noteIdx + 1].start <= nt.end + 16 && ! notes[tr.noteIdx + 1].muted
                              && ! (isSource && ! notes[tr.noteIdx + 1].edited);
        float edge = 1.0f;
        if (! joinPrev) edge = juce::jmin (edge, (float) (s - (double) nt.start) / fadeLen);
        if (! joinNext) edge = juce::jmin (edge, (float) ((double) nt.end - s) / fadeLen);
        gain *= juce::jlimit (0.0f, 1.0f, edge);

        if (gain > 0.0f)
        {
            int64_t kStart = (int64_t) std::ceil (s - H);
            const int64_t kEnd = (int64_t) std::floor (s + H);
            if (kStart < t0) kStart = t0;
            const double invH = juce::MathConstants<double>::pi / H;
            for (int64_t k = kStart; k <= kEnd; ++k)
            {
                const double u = (double) k - s;
                const float w = 0.5f * (1.0f + (float) std::cos (u * invH));
                const double pos = (double) mk.pos + u * fr;
                if (pos < 0.0 || pos >= (double) (audioLen - 1)) continue;
                const auto i0 = (int64_t) pos;
                const float f = (float) (pos - (double) i0);
                const float x = audio[i0] + f * (audio[i0 + 1] - audio[i0]);
                tr.ola[(size_t) (k & kOlaMask)] += x * w * gain;
            }
        }

        tr.nextS += Ps;
    }

    for (int i = 0; i < n; ++i)
    {
        const auto idx = (size_t) ((t0 + i) & kOlaMask);
        out[i] = tr.ola[idx];
        tr.ola[idx] = 0.0f;
    }
}

//==============================================================================
void TakePlayer::process (const RenderModel& model, int64_t t0, int numSamples,
                          const float* dryL, const float* dryR, float* outL, float* outR,
                          const GlobalParams& gp, const std::array<SectionState, kNumSections>& sections,
                          bool playing, DisplayData* display, float* const* stems, bool useReverb)
{
    if (model.version != lastVersion)
    {
        for (auto& tr : tracks) tr.noteIdx = 0;
        coverIdx = 0;
        lastVersion = model.version;
    }

    const auto& blockSec = sections[(size_t) juce::jlimit (0, kNumSections - 1, model.metaAt (t0).section)];

    juce::Reverb::Parameters rp;
    rp.roomSize = 0.82f; rp.damping = 0.42f; rp.wetLevel = blockSec.reverb * 0.45f; rp.dryLevel = 0.5f; rp.width = 1.0f;
    reverb.setParameters (rp);

    bool anySolo = gp.sourceSolo;
    for (const auto& vs : blockSec.voices)
        anySolo = anySolo || (vs.on && vs.solo);

    const float tiltCoef = 1.0f - std::exp (-kTwoPi * 1500.0f / (float) sr);
    const float smoothK = 1.0f - std::exp (-1.0f / (0.01f * (float) sr));
    const float meterDecay = std::exp (-128.0f / (0.3f * (float) sr));

    float srcPeak = 0, outPeakL = 0, outPeakR = 0;
    if (display != nullptr)
    {
        srcPeak = display->sourceLevel.load() * meterDecay;
        outPeakL = display->outLevelL.load() * meterDecay;
        outPeakR = display->outLevelR.load() * meterDecay;
    }

    int done = 0;
    while (done < numSamples)
    {
        const int chunk = juce::jmin (128, numSamples - done);
        const int64_t t = t0 + done;
        float cl[128] = {}, cr[128] = {}, tmp[128] = {}, lead[128] = {};

        if (playing)
        {
            for (int v = 0; v < kNumVoices; ++v)
            {
                auto& tr = tracks[(size_t) v];
                const auto& vs = blockSec.voices[(size_t) v];
                renderTrack (v, model, t, chunk, tmp, gp, sections);
                if (stems != nullptr && stems[v] != nullptr)
                    std::copy (tmp, tmp + chunk, stems[v] + done);

                const bool audible = vs.on && (! anySolo || vs.solo);
                const auto& si = singerInfo (vs.singer);
                const float b = juce::jlimit (-0.6f, 0.6f, si.brightness + vs.character * 0.15f);
                float g = (! audible || vs.volumeDb <= -59.5f) ? 0.0f : juce::Decibels::decibelsToGain (vs.volumeDb);
                g *= juce::Decibels::decibelsToGain (tr.lifeA * gp.life * 1.5f);
                const float p = juce::jlimit (-1.0f, 1.0f, vs.pan * gp.width);
                const float angle = (p + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
                const float gl = std::cos (angle) * g * 1.4142f, gr = std::sin (angle) * g * 1.4142f;

                float peak = tr.level * meterDecay;
                for (int i = 0; i < chunk; ++i)
                {
                    const float x = tmp[i];
                    tr.tiltLp += tiltCoef * (x - tr.tiltLp);
                    const float y = x + b * 1.5f * (x - tr.tiltLp);
                    tr.gainL += smoothK * (gl - tr.gainL);
                    tr.gainR += smoothK * (gr - tr.gainR);
                    cl[i] += y * tr.gainL;
                    cr[i] += y * tr.gainR;
                    peak = juce::jmax (peak, std::abs (y * g));
                }
                tr.level = peak;
                if (display != nullptr) display->voiceLevel[(size_t) v].store (peak);
            }

            renderTrack (kSourceTrack, model, t, chunk, lead, gp, sections);
        }
        else
        {
            for (auto& tr : tracks)
            {
                tr.expect = std::numeric_limits<int64_t>::min();
                tr.level *= meterDecay;
            }
            if (display != nullptr)
                for (int v = 0; v < kNumVoices; ++v) display->voiceLevel[(size_t) v].store (tracks[(size_t) v].level);
        }

        if (useReverb)
            reverb.processStereo (cl, cr, chunk);

        const bool srcAudible = gp.sourceOn && (! anySolo || gp.sourceSolo);
        const float srcTarget = srcAudible ? gp.sourceGain : 0.0f;
        for (int i = 0; i < chunk; ++i)
        {
            const float cover = playing ? coverAt (model, t + i, coverIdx) : 0.0f;
            const float dl = dryL != nullptr ? dryL[done + i] : 0.0f;
            const float dr = dryR != nullptr ? dryR[done + i] : dl;
            const float sl = dl * (1.0f - cover) + lead[i];
            const float sr2 = dr * (1.0f - cover) + lead[i];
            if (stems != nullptr && stems[kSourceTrack] != nullptr)
                stems[kSourceTrack][done + i] = 0.5f * (sl + sr2);

            srcGainSm += smoothK * (srcTarget - srcGainSm);
            choirGainSm += smoothK * (gp.choirGain - choirGainSm);
            const float l = sl * srcGainSm + cl[i] * choirGainSm;
            const float r = sr2 * srcGainSm + cr[i] * choirGainSm;
            if (outL != nullptr) outL[done + i] = l;
            if (outR != nullptr) outR[done + i] = r;
            srcPeak = juce::jmax (srcPeak, std::abs (0.5f * (sl + sr2) * srcGainSm));
            outPeakL = juce::jmax (outPeakL, std::abs (l));
            outPeakR = juce::jmax (outPeakR, std::abs (r));
        }
        done += chunk;
    }

    if (display != nullptr)
    {
        display->sourceLevel.store (srcPeak);
        display->outLevelL.store (outPeakL);
        display->outLevelR.store (outPeakR);
    }
}

} // namespace mateo
