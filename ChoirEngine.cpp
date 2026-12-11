#include "ChoirEngine.h"
#include <cmath>
#include <limits>

namespace mateo
{
namespace
{
    const char* kPartNames[kNumParts] = { "Lead", "Unison", "Harmony +1", "Harmony +2", "Harmony +3",
                                          "Harmony -1", "Harmony -2", "Harmony -3", "Octave +", "Octave -" };
    const char* kPartShort[kNumParts] = { "LEAD", "UNI", "+1", "+2", "+3", "-1", "-2", "-3", "8VA", "8VB" };

    const SingerInfo kSingers[kNumSingers] =
    {
        { "Ola",    "Soprano",  true,   1.8f,  0.30f, 5.7f, -3.0f },
        { "Zuza",   "Mezzo",    true,   1.2f,  0.10f, 5.3f,  2.0f },
        { "Kasia",  "Alto",     true,   0.7f, -0.10f, 5.0f,  0.0f },
        { "Marta",  "Soprano",  true,   2.2f,  0.35f, 6.0f, -1.5f },
        { "Ewa",    "Mezzo",    true,   1.0f, -0.20f, 5.5f,  3.5f },
        { "Tomek",  "Tenor",    false, -0.8f,  0.20f, 5.5f, -1.0f },
        { "Kuba",   "Baritone", false, -1.6f, -0.10f, 5.1f,  2.5f },
        { "Bartek", "Tenor",    false, -1.0f,  0.30f, 5.9f, -3.5f },
        { "Piotr",  "Bass",     false, -2.5f, -0.30f, 4.8f,  1.5f },
        { "Adam",   "Baritone", false, -1.4f,  0.00f, 5.3f,  0.5f },
    };

    const char* kKeys[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    const char* kScaleNames[kNumScales] = { "Major", "Minor", "Harm. Minor", "Dorian", "Mixolydian", "Phrygian", "Lydian" };
    const int kScales[kNumScales][7] =
    {
        { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 2, 3, 5, 7, 9, 10 },
        { 0, 2, 4, 5, 7, 9, 10 }, { 0, 1, 3, 5, 7, 8, 10 }, { 0, 2, 4, 6, 7, 9, 11 }
    };
    const char* kChordTypes[kNumChordTypes] = { "", "m", "7", "maj7", "m7", "sus2", "sus4", "dim", "aug" };
    const int kChordIntervals[kNumChordTypes][4] =
    {
        { 0, 4, 7, -1 }, { 0, 3, 7, -1 }, { 0, 4, 7, 10 }, { 0, 4, 7, 11 }, { 0, 3, 7, 10 },
        { 0, 2, 7, -1 }, { 0, 5, 7, -1 }, { 0, 3, 6, -1 }, { 0, 4, 8, -1 }
    };

    inline int pcOf (int note) noexcept { return ((note % 12) + 12) % 12; }

    bool inScale (int note, int key, int scale) noexcept
    {
        const int rel = pcOf (note - key);
        for (int i : kScales[juce::jlimit (0, kNumScales - 1, scale)])
            if (i == rel)
                return true;
        return false;
    }

    constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
    constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
}

const char* partName (int p)            { return kPartNames[juce::jlimit (0, kNumParts - 1, p)]; }
const char* partShortName (int p)       { return kPartShort[juce::jlimit (0, kNumParts - 1, p)]; }
const SingerInfo& singerInfo (int i)    { return kSingers[juce::jlimit (0, kNumSingers - 1, i)]; }
const char* keyName (int k)             { return kKeys[pcOf (k)]; }
const char* scaleName (int s)           { return kScaleNames[juce::jlimit (0, kNumScales - 1, s)]; }
const char* chordTypeName (int t)       { return kChordTypes[juce::jlimit (0, kNumChordTypes - 1, t)]; }

int chordMaskFromCode (int code)
{
    if (code < 0)
        return 0;
    const int root = pcOf (code / 16);
    const int type = juce::jlimit (0, kNumChordTypes - 1, code % 16);
    int mask = 0;
    for (int iv : kChordIntervals[type])
        if (iv >= 0)
            mask |= 1 << pcOf (root + iv);
    return mask;
}

juce::String chordLabel (int code)
{
    if (code < 0)
        return "N.C.";
    return juce::String (keyName (code / 16)) + chordTypeName (code % 16);
}

int nearestScaleNote (float midi, int key, int scale)
{
    const int r = (int) std::lround (midi);
    int best = r;
    float bestDist = 1.0e9f;
    for (int c = r - 3; c <= r + 3; ++c)
    {
        if (! inScale (c, key, scale))
            continue;
        const float d = std::abs ((float) c - midi);
        if (d < bestDist) { bestDist = d; best = c; }
    }
    return best;
}

int scaleStep (int note, int steps, int key, int scale)
{
    int n = note;
    int guard = 0;
    while (! inScale (n, key, scale) && guard++ < 12)
        --n;
    const int dir = steps >= 0 ? 1 : -1;
    for (int i = 0; i < std::abs (steps); ++i)
    {
        n += dir;
        guard = 0;
        while (! inScale (n, key, scale) && guard++ < 12)
            n += dir;
    }
    return n;
}

int chordToneStep (int note, int steps, int mask)
{
    if (mask == 0 || steps == 0)
        return note;
    const int dir = steps > 0 ? 1 : -1;
    int count = 0, n = note;
    for (int guard = 0; guard < 60 && count < std::abs (steps); ++guard)
    {
        n += dir;
        if ((mask >> pcOf (n)) & 1)
            ++count;
    }
    return n;
}

int harmonyNote (int mq, int steps, int mask, float harmonize, int key, int scale)
{
    static const int diaSteps[4] = { 0, 2, 4, 7 };   // third, fifth, octave
    const int a = juce::jlimit (0, 3, std::abs (steps));
    const int dia = scaleStep (mq, steps > 0 ? diaSteps[a] : -diaSteps[a], key, scale);

    if (mask == 0)
        return dia;

    const int chordNote = chordToneStep (mq, steps, mask);
    if (harmonize < 0.34f) return chordNote;     // CHORD: always chord tones
    if (harmonize > 0.66f) return dia;           // MELODY: parallel scale harmony
    return ((mask >> pcOf (mq)) & 1) ? chordNote : dia;   // BLEND
}

//==============================================================================
SectionState::SectionState()
{
    chords.fill (-1);

    auto set = [this] (int i, bool on, int singer, int part, float pan, float vol)
    {
        auto& v = voices[(size_t) i];
        v.on = on; v.singer = singer; v.part = part; v.pan = pan; v.volumeDb = vol;
    };
    set (0, true,  0, partUp1,    -0.35f, -3.0f);
    set (1, true,  5, partDown1,   0.35f, -3.0f);
    set (2, true,  1, partUnison, -0.70f, -6.0f);
    set (3, false, 6, partDown2,   0.70f, -4.0f);
    set (4, false, 3, partUp2,     0.00f, -5.0f);
}

DisplayData::DisplayData() { clear(); }

void DisplayData::clear()
{
    writeHop.store (-1);
    for (auto& s : source) s.store (kNaN);
    for (auto& v : voice) for (auto& s : v) s.store (kNaN);
    for (auto& l : voiceLevel) l.store (0.0f);
    for (auto& p : pcWeight) p.store (0.0f);
    sourceLevel.store (0); outLevelL.store (0); outLevelR.store (0);
    chordMask.store (0); currentBar.store (0);
}

//==============================================================================
ChoirEngine::ChoirEngine()
{
    prepare (44100.0, 512);
}

void ChoirEngine::prepare (double sampleRate, int)
{
    sr = sampleRate > 0 ? sampleRate : 44100.0;

    detector.prepare (sr);
    hop      = detector.hopSize();
    maxLag   = detector.maxLagSamples();
    minLag   = detector.minLagSamples();
    N        = detector.frameLength();
    W        = N - maxLag - 2;
    maxAhead = (int) (0.030 * sr);
    uvPeriod = (int) (sr / 180.0);
    hMax     = maxLag * 1.45;
    latency  = (int) std::ceil (hMax + maxAhead + N * 0.5 + hop + 1.5 * maxLag + 128 + 64);
    frame.assign ((size_t) N, 0.0f);

    inRing.assign (kRing, 0.0f);
    lpRing.assign (kRing, 0.0f);
    lpCoef = 1.0f - std::exp (-kTwoPi * 900.0f / (float) sr);

    hops.assign (kHopRing, {});
    marks.assign (kMarkRing, {});

    for (int v = 0; v < kNumVoices; ++v)
    {
        voices[(size_t) v].ola.assign (kOla, 0.0f);
        voices[(size_t) v].rng.setSeed (0x4d61746f + v * 7919);
    }

    reverb.setSampleRate (sr);
    display.hopSeconds.store ((float) (hop / sr));
    reset();
}

void ChoirEngine::reset()
{
    std::fill (inRing.begin(), inRing.end(), 0.0f);
    std::fill (lpRing.begin(), lpRing.end(), 0.0f);
    lpState = 0;
    wpos = 0;
    nextHopAt = hop;
    hopCount = 0;
    markCount = 0;
    lastMarkPos = 0;
    lastF0[0] = lastF0[1] = lastF0[2] = 0;
    curMq = 60;
    prevVoiced = false;

    static const float fixedDetune[kNumVoices] = { -1.0f, 0.7f, -0.45f, 1.0f, -0.8f };
    for (int v = 0; v < kNumVoices; ++v)
    {
        auto& vd = voices[(size_t) v];
        std::fill (vd.ola.begin(), vd.ola.end(), 0.0f);
        vd.nextS = -1.0;
        vd.markIdx = 0;
        vd.tgtSm = -1.0f;
        vd.lastMq = -1;
        vd.wasVoiced = false;
        vd.delay = vd.varCur = vd.varTarget = 0;
        vd.personal = vd.rng.nextFloat() * 2.0f - 1.0f;
        vd.detuneFixed = fixedDetune[v] * (0.8f + 0.4f * vd.rng.nextFloat());
        vd.drift = vd.driftTarget = 0;
        vd.vibPhase = vd.rng.nextFloat() * kTwoPi;
        vd.stab = 0;
        vd.lifeF = vd.lifeFTarget = vd.lifeA = vd.lifeATarget = vd.lifeClock = 0;
        vd.tiltLp = 0;
        vd.gainL = vd.gainR = 0;
        vd.level = 0;
    }
    reverb.reset();
    display.clear();
}

//==============================================================================
inline float ChoirEngine::readInterp (double pos) const noexcept
{
    const double fl = std::floor (pos);
    const auto i = (int64_t) fl;
    const float f = (float) (pos - fl);
    const float a = inRing[(size_t) (i & kRingMask)];
    const float b = inRing[(size_t) ((i + 1) & kRingMask)];
    return a + f * (b - a);
}

int64_t ChoirEngine::hopIndexOf (int64_t t) const noexcept
{
    return (int64_t) std::llround ((double) (t + N / 2) / (double) hop - 1.0);
}

const ChoirEngine::HopData& ChoirEngine::hopAt (int64_t t) const
{
    static const HopData none;
    if (hopCount == 0)
        return none;
    const int64_t k = juce::jlimit (juce::jmax ((int64_t) 0, hopCount - kHopRing + 1), hopCount - 1, hopIndexOf (t));
    return hops[(size_t) (k % kHopRing)];
}

bool ChoirEngine::periodAt (int64_t t, float& period) const
{
    if (hopCount == 0)
        return false;

    const int64_t lo = juce::jmax ((int64_t) 0, hopCount - kHopRing + 1), hi = hopCount - 1;
    const double kf = (double) (t + N / 2) / (double) hop - 1.0;
    const int64_t k0 = juce::jlimit (lo, hi, (int64_t) std::floor (kf));
    const int64_t k1 = juce::jmin (hi, k0 + 1);
    const double frac = juce::jlimit (0.0, 1.0, kf - (double) k0);

    const auto& a = hops[(size_t) (k0 % kHopRing)];
    const auto& b = hops[(size_t) (k1 % kHopRing)];
    float f = 0;
    if (a.voiced && b.voiced)  f = (float) (a.f0 + (b.f0 - a.f0) * frac);
    else if (frac < 0.5)       f = a.voiced ? a.f0 : 0.0f;
    else                       f = b.voiced ? b.f0 : 0.0f;

    if (f <= 0)
        return false;
    period = (float) (sr / f);
    return true;
}

ChoirEngine::Mark ChoirEngine::nearestMark (double ta, int64_t& cacheIdx) const
{
    if (markCount == 0)
    {
        Mark m;
        m.pos = (int64_t) ta;
        m.period = (float) uvPeriod;
        m.voiced = false;
        return m;
    }

    const int64_t lo = juce::jmax ((int64_t) 0, markCount - kMarkRing + 1), hi = markCount - 1;
    int64_t i = juce::jlimit (lo, hi, cacheIdx);
    auto at = [this] (int64_t k) -> const Mark& { return marks[(size_t) (k % kMarkRing)]; };

    while (i < hi && (double) at (i + 1).pos <= ta) ++i;
    while (i > lo && (double) at (i).pos > ta) --i;

    int64_t best = i;
    if (i < hi && std::abs ((double) at (i + 1).pos - ta) < std::abs ((double) at (i).pos - ta))
        best = i + 1;

    cacheIdx = i;
    return at (best);
}

int ChoirEngine::laneMaskAt (int64_t t, const HostInfo& host, const SectionState& sec) const
{
    if (! host.hasPpq)
        return chordMaskFromCode (sec.chords[0]);

    const double ppq = host.ppq + (double) (t - blockStart) / sr * host.bpm / 60.0;
    const int bars = juce::jlimit (1, kMaxBars, sec.bars);
    const int bar = (int) std::floor (ppq / juce::jmax (1.0, host.beatsPerBar)) - (sec.startBar - 1);
    const int idx = ((bar % bars) + bars) % bars;
    return chordMaskFromCode (sec.chords[(size_t) idx]);
}

//==============================================================================
void ChoirEngine::analyseHop (const HostInfo& host, const GlobalParams& gp, const SectionState& sec)
{
    for (int i = 0; i < N; ++i)
        frame[(size_t) i] = inRing[(size_t) ((wpos - N + i) & kRingMask)];

    float rms = 0;
    float f0 = detector.analyse (frame.data(), rms);
    const bool voiced = f0 > 0.0f;

    // 3-point median against octave slips
    lastF0[0] = lastF0[1];
    lastF0[1] = lastF0[2];
    lastF0[2] = voiced ? f0 : 0.0f;
    if (voiced && lastF0[0] > 0 && lastF0[1] > 0)
    {
        float a = lastF0[0], b = lastF0[1], c = lastF0[2];
        f0 = juce::jmax (juce::jmin (a, b), juce::jmin (juce::jmax (a, b), c));
    }

    auto& h = hops[(size_t) (hopCount % kHopRing)];
    h.t = wpos - N / 2;
    h.f0 = voiced ? f0 : 0.0f;
    h.voiced = voiced;

    const float hopSec = (float) (hop / sr);
    if (voiced)
    {
        h.midi = 69.0f + 12.0f * std::log2 (f0 / 440.0f);
        const int nearest = nearestScaleNote (h.midi, gp.key, gp.scale);
        if (! prevVoiced)
            curMq = nearest;
        else if (nearest != curMq && std::abs (h.midi - (float) curMq) > 0.65f)
            curMq = nearest;

        auto& w = display.pcWeight[(size_t) pcOf ((int) std::lround (h.midi))];
        w.store (w.load() + hopSec * juce::jmin (1.0f, rms * 10.0f));
    }
    else
    {
        h.midi = 0;
    }
    h.mq = curMq;
    prevVoiced = voiced;

    const float decay = std::exp (-hopSec / 45.0f);
    for (auto& w : display.pcWeight)
        w.store (w.load() * decay);

    int mask = 0;
    if (gp.chordSource == 0)       mask = laneMaskAt (h.t, host, sec);
    else if (gp.chordSource == 1)  mask = midiMask;
    h.chordMask = mask;
    display.chordMask.store (mask);

    const auto idx = (size_t) (hopCount % kHistSize);
    display.source[idx].store (voiced ? h.midi : kNaN);
    for (auto& v : display.voice)
        v[idx].store (kNaN);
    display.writeHop.store (hopCount);

    ++hopCount;
}

void ChoirEngine::generateMarks()
{
    if (hopCount == 0)
        return;

    const int64_t horizon = hops[(size_t) ((hopCount - 1) % kHopRing)].t;

    for (int guard = 0; guard < 4096; ++guard)
    {
        float P = 0;
        const bool v = periodAt (lastMarkPos, P);
        if (! v)
            P = (float) uvPeriod;

        const int64_t c = lastMarkPos + (int64_t) std::lround (P);
        if (c + (int64_t) (P * 0.5f) > horizon)
            break;

        int64_t refined = c;
        if (v)
        {
            const int r = (int) (P * 0.25f);
            float best = -1.0e9f;
            for (int64_t k = c - r; k <= c + r; ++k)
            {
                const float val = lpRing[(size_t) (k & kRingMask)];
                if (val > best) { best = val; refined = k; }
            }
            if (refined - lastMarkPos < (int64_t) (P * 0.6f))
                refined = c;
        }

        auto& m = marks[(size_t) (markCount % kMarkRing)];
        m.pos = refined;
        m.period = P;
        m.voiced = v;
        ++markCount;
        lastMarkPos = refined;
    }
}

//==============================================================================
void ChoirEngine::synthVoice (int v, int64_t n0, int64_t n1, const GlobalParams& gp, const SectionState& sec)
{
    auto& vd = voices[(size_t) v];
    const auto& vs = sec.voices[(size_t) v];
    const auto& si = singerInfo (vs.singer);
    static const float timingMs[5] = { -22.0f, -11.0f, 0.0f, 11.0f, 22.0f };

    if (vd.nextS < 0.0 || vd.nextS < (double) n0 - 1.0)
    {
        vd.nextS = (double) n0 + hMax;
        vd.markIdx = juce::jmax ((int64_t) 0, markCount - 1);
        vd.tgtSm = -1.0f;
        vd.wasVoiced = false;
    }

    while (vd.nextS < (double) n1 + hMax)
    {
        const double s = vd.nextS;

        // ---- timing: section feel + singer habit + personal offset + per-note variation
        const float delayMs = timingMs[juce::jlimit (0, 4, sec.timing)]
                            + si.timingMs * 0.6f
                            + vd.personal * (1.5f + 5.0f * sec.variation)
                            + vd.varCur;
        const float targetDelay = juce::jlimit ((float) -maxAhead, (float) maxAhead, delayMs * 0.001f * (float) sr);
        vd.delay += (targetDelay - vd.delay) * 0.08f;

        const double ta = s - (double) latency - (double) vd.delay;
        const Mark mk = nearestMark (ta, vd.markIdx);
        const HopData& hd = hopAt (mk.pos);
        const float Pa = juce::jmax (mk.period, (float) minLag);
        const float dtA = Pa / (float) sr;

        float ratio = 1.0f;
        const bool voiced = mk.voiced && hd.voiced && hd.f0 > 0.0f;

        if (voiced)
        {
            const float m = hd.midi;
            const int mq = hd.mq;

            if (! vd.wasVoiced || mq != vd.lastMq)
            {
                vd.stab = 0.0f;
                vd.varTarget = (vd.rng.nextFloat() * 2.0f - 1.0f) * sec.variation * 14.0f;
            }
            vd.lastMq = mq;

            float out = m;
            if (vs.part != partLead)
            {
                int base = mq;
                switch (vs.part)
                {
                    case partUp1:     base = harmonyNote (mq,  1, hd.chordMask, gp.harmonize, gp.key, gp.scale); break;
                    case partUp2:     base = harmonyNote (mq,  2, hd.chordMask, gp.harmonize, gp.key, gp.scale); break;
                    case partUp3:     base = harmonyNote (mq,  3, hd.chordMask, gp.harmonize, gp.key, gp.scale); break;
                    case partDown1:   base = harmonyNote (mq, -1, hd.chordMask, gp.harmonize, gp.key, gp.scale); break;
                    case partDown2:   base = harmonyNote (mq, -2, hd.chordMask, gp.harmonize, gp.key, gp.scale); break;
                    case partDown3:   base = harmonyNote (mq, -3, hd.chordMask, gp.harmonize, gp.key, gp.scale); break;
                    case partOctUp:   base = mq + 12; break;
                    case partOctDown: base = mq - 12; break;
                    default:          base = mq; break;
                }

                const float tau = 0.005f + gp.smooth * 0.08f;
                const float a = 1.0f - std::exp (-dtA / tau);
                if (vd.tgtSm < 0.0f || ! vd.wasVoiced)
                    vd.tgtSm = (float) base;
                else
                    vd.tgtSm += ((float) base - vd.tgtSm) * a;

                const float dev = juce::jlimit (-0.6f, 0.6f, m - (float) mq) * 0.85f;
                out = vd.tgtSm + dev;
            }

            out += (vd.detuneFixed * 0.14f + vd.drift * 0.06f) * sec.detune;

            const auto hIdx = hopIndexOf (mk.pos);
            if (hIdx >= 0 && hIdx < hopCount && hIdx > hopCount - kHistSize)
                display.voice[(size_t) v][(size_t) (hIdx % kHistSize)].store (out);

            vd.stab = juce::jmin (1.0f, vd.stab + dtA / 0.45f);
            out += std::sin (vd.vibPhase) * gp.vibrato * 0.35f * vd.stab;

            ratio = juce::jlimit (0.25f, 4.0f, std::pow (2.0f, (out - m) / 12.0f));
        }
        vd.wasVoiced = voiced;

        const float Ps = juce::jmax (Pa / ratio, (float) minLag * 0.5f);
        const float dt = Ps / (float) sr;

        // ---- slow modulators
        vd.vibPhase += kTwoPi * si.vibRate * (1.0f + 0.04f * (float) v) * dt;
        if (vd.vibPhase > kTwoPi) vd.vibPhase -= kTwoPi;
        vd.varCur += (vd.varTarget - vd.varCur) * juce::jmin (1.0f, dt / 0.06f);
        if (vd.rng.nextFloat() < dt * 1.5f)
            vd.driftTarget = vd.rng.nextFloat() * 2.0f - 1.0f;
        vd.drift += (vd.driftTarget - vd.drift) * juce::jmin (1.0f, dt / 0.4f);
        vd.lifeClock += dt;
        if (vd.lifeClock > 0.45f)
        {
            vd.lifeClock = 0;
            vd.lifeFTarget = vd.rng.nextFloat() * 2.0f - 1.0f;
            vd.lifeATarget = vd.rng.nextFloat() * 2.0f - 1.0f;
        }
        vd.lifeF += (vd.lifeFTarget - vd.lifeF) * juce::jmin (1.0f, dt / 0.35f);
        vd.lifeA += (vd.lifeATarget - vd.lifeA) * juce::jmin (1.0f, dt / 0.35f);

        // ---- formant / character
        const float fSemis = si.formantSemis + vs.character * 4.0f + vd.lifeF * gp.life * 1.2f;
        const float fr = juce::jlimit (0.7f, 1.45f, std::pow (2.0f, fSemis / 12.0f));

        const double H = juce::jmin ((double) (Pa / fr), hMax);
        const float gain = juce::jlimit (0.2f, 2.5f, (float) (Ps / H));

        // ---- overlap-add one grain
        int64_t kStart = (int64_t) std::ceil (s - H);
        const int64_t kEnd = (int64_t) std::floor (s + H);
        if (kStart < n0) kStart = n0;
        const double invH = juce::MathConstants<double>::pi / H;
        for (int64_t k = kStart; k <= kEnd; ++k)
        {
            const double u = (double) k - s;
            const float w = 0.5f * (1.0f + (float) std::cos (u * invH));
            const float x = readInterp ((double) mk.pos + u * fr);
            vd.ola[(size_t) (k & kOlaMask)] += x * w * gain;
        }

        vd.nextS += Ps;
    }
}

//==============================================================================
void ChoirEngine::process (const float* inMono, float* outL, float* outR, int numSamples,
                           const HostInfo& host, const GlobalParams& gp, const SectionState& sec)
{
    blockStart = wpos;

    if (host.hasPpq)
    {
        const int bars = juce::jlimit (1, kMaxBars, sec.bars);
        const int bar = (int) std::floor (host.ppq / juce::jmax (1.0, host.beatsPerBar)) - (sec.startBar - 1);
        display.currentBar.store (((bar % bars) + bars) % bars);
    }
    else
    {
        display.currentBar.store (0);
    }

    juce::Reverb::Parameters rp;
    rp.roomSize = 0.82f;
    rp.damping = 0.42f;
    rp.wetLevel = sec.reverb * 0.45f;
    rp.dryLevel = 0.5f;
    rp.width = 1.0f;
    reverb.setParameters (rp);

    bool anySolo = gp.sourceSolo;
    for (const auto& vs : sec.voices)
        anySolo = anySolo || (vs.on && vs.solo);

    const float tiltCoef  = 1.0f - std::exp (-kTwoPi * 1500.0f / (float) sr);
    const float smoothK   = 1.0f - std::exp (-1.0f / (0.01f * (float) sr));
    const float meterDecay = std::exp (-128.0f / (0.3f * (float) sr));

    float srcPeak = display.sourceLevel.load() * meterDecay;
    float outPeakL = display.outLevelL.load() * meterDecay, outPeakR = display.outLevelR.load() * meterDecay;

    int done = 0;
    while (done < numSamples)
    {
        const int chunk = juce::jmin (128, numSamples - done);

        for (int i = 0; i < chunk; ++i)
        {
            const float x = inMono[done + i];
            inRing[(size_t) (wpos & kRingMask)] = x;
            lpState += lpCoef * (x - lpState);
            lpRing[(size_t) (wpos & kRingMask)] = lpState;
            ++wpos;
            if (wpos >= nextHopAt)
            {
                analyseHop (host, gp, sec);
                nextHopAt += hop;
            }
        }
        generateMarks();

        const int64_t n0 = wpos - chunk, n1 = wpos;
        float cl[128] = {}, cr[128] = {};

        for (int v = 0; v < kNumVoices; ++v)
        {
            auto& vd = voices[(size_t) v];
            const auto& vs = sec.voices[(size_t) v];
            const bool audible = vs.on && (! anySolo || vs.solo);

            if (! audible)
            {
                if (vd.nextS >= 0.0)
                {
                    vd.nextS = -1.0;
                    std::fill (vd.ola.begin(), vd.ola.end(), 0.0f);
                }
                vd.level *= meterDecay;
                display.voiceLevel[(size_t) v].store (vd.level);
                continue;
            }

            synthVoice (v, n0, n1, gp, sec);

            const auto& si = singerInfo (vs.singer);
            const float b = juce::jlimit (-0.6f, 0.6f, si.brightness + vs.character * 0.15f);
            float g = vs.volumeDb <= -59.5f ? 0.0f : juce::Decibels::decibelsToGain (vs.volumeDb);
            g *= juce::Decibels::decibelsToGain (vd.lifeA * gp.life * 1.5f);
            const float p = juce::jlimit (-1.0f, 1.0f, vs.pan * gp.width);
            const float angle = (p + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            const float gl = std::cos (angle) * g * 1.4142f, gr = std::sin (angle) * g * 1.4142f;

            float peak = vd.level * meterDecay;
            for (int i = 0; i < chunk; ++i)
            {
                const auto idx = (size_t) ((n0 + i) & kOlaMask);
                const float s = vd.ola[idx];
                vd.ola[idx] = 0.0f;
                vd.tiltLp += tiltCoef * (s - vd.tiltLp);
                const float y = s + b * 1.5f * (s - vd.tiltLp);
                vd.gainL += smoothK * (gl - vd.gainL);
                vd.gainR += smoothK * (gr - vd.gainR);
                cl[i] += y * vd.gainL;
                cr[i] += y * vd.gainR;
                peak = juce::jmax (peak, std::abs (y * g));
            }
            vd.level = peak;
            display.voiceLevel[(size_t) v].store (peak);
        }

        reverb.processStereo (cl, cr, chunk);

        const bool srcAudible = gp.sourceOn && (! anySolo || gp.sourceSolo);
        const float srcTarget = srcAudible ? gp.sourceGain : 0.0f;

        for (int i = 0; i < chunk; ++i)
        {
            const float dry = inRing[(size_t) ((n0 + i - latency) & kRingMask)];
            srcGainSm += smoothK * (srcTarget - srcGainSm);
            choirGainSm += smoothK * (gp.choirGain - choirGainSm);
            const float l = dry * srcGainSm + cl[i] * choirGainSm;
            const float r = dry * srcGainSm + cr[i] * choirGainSm;
            outL[done + i] = l;
            outR[done + i] = r;
            srcPeak = juce::jmax (srcPeak, std::abs (dry * srcGainSm));
            outPeakL = juce::jmax (outPeakL, std::abs (l));
            outPeakR = juce::jmax (outPeakR, std::abs (r));
        }

        done += chunk;
    }

    display.sourceLevel.store (srcPeak);
    display.outLevelL.store (outPeakL);
    display.outLevelR.store (outPeakR);
}

} // namespace mateo
