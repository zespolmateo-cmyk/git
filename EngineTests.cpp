// DSP checks for the Mateo Choir engine: feeds a synthetic sung melody and checks
// the pitch of each generated part.
#include "../Source/ChoirEngine.h"
#include <cstdio>
#include <chrono>

using namespace mateo;

static std::vector<float> makeVoice (double sr, const std::vector<int>& notes, double noteSec)
{
    const int total = (int) (sr * noteSec * (double) notes.size());
    std::vector<float> out ((size_t) total);
    const double formants[3][3] = { { 700, 110, 1.0 }, { 1220, 120, 0.5 }, { 2600, 160, 0.25 } };
    double phase = 0;
    for (int n = 0; n < total; ++n)
    {
        const double t = n / sr;
        const int idx = juce::jmin ((int) notes.size() - 1, (int) (t / noteSec));
        const double vib = 0.2 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.5 * t);
        const double f0 = 440.0 * std::pow (2.0, (notes[(size_t) idx] + vib - 69.0) / 12.0);
        phase += f0 / sr;
        double s = 0;
        for (int k = 1; k <= 30; ++k)
        {
            const double fk = f0 * k;
            if (fk > sr * 0.45) break;
            double amp = 0;
            for (auto& f : formants)
                amp += f[2] / (1.0 + std::pow ((fk - f[0]) / f[1], 2.0));
            s += amp * std::sin (2.0 * juce::MathConstants<double>::pi * phase * k) / std::sqrt ((double) k);
        }
        out[(size_t) n] = (float) (0.25 * s);
    }
    return out;
}

static float detectMidi (const std::vector<float>& x, int start, double sr)
{
    const int W = 2048, maxLag = (int) (sr / 60.0), minLag = (int) (sr / 1100.0);
    if (start + W + maxLag >= (int) x.size()) return -1;
    std::vector<double> d ((size_t) maxLag + 1, 0.0);
    double run = 0; int best = -1;
    std::vector<double> dp ((size_t) maxLag + 1, 1.0);
    for (int tau = 1; tau <= maxLag; ++tau)
    {
        double s = 0;
        for (int j = 0; j < W; ++j) { const double e = x[(size_t) (start + j)] - x[(size_t) (start + j + tau)]; s += e * e; }
        d[(size_t) tau] = s; run += s;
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

struct Case { const char* name; int part; int chordSource; float harmonize; int chordCode; float character; std::vector<int> expect; };

int main()
{
    const double sr = 44100.0;
    const std::vector<int> melody { 60, 64, 67, 69 };
    const double noteSec = 0.8;
    auto input = makeVoice (sr, melody, noteSec);

    std::vector<Case> cases {
        { "Unison",                   partUnison, 2, 0.5f, -1, 0.0f, { 60, 64, 67, 69 } },
        { "Harmony +1 (scale)",       partUp1,    2, 0.5f, -1, 0.0f, { 64, 67, 71, 72 } },
        { "Harmony -1 (scale)",       partDown1,  2, 0.5f, -1, 0.0f, { 57, 60, 64, 65 } },
        { "Harmony +2 (scale)",       partUp2,    2, 0.5f, -1, 0.0f, { 67, 71, 74, 76 } },
        { "Harmony +1 (chord C)",     partUp1,    0, 0.0f,  0, 0.0f, { 64, 67, 72, 72 } },
        { "Harmony -1 (chord C)",     partDown1,  0, 0.0f,  0, 0.0f, { 55, 60, 64, 67 } },
        { "Harmony +1 (blend, C)",    partUp1,    0, 0.5f,  0, 0.0f, { 64, 67, 72, 72 } },
        { "Octave -",                 partOctDown,2, 0.5f, -1, 0.0f, { 48, 52, 55, 57 } },
        { "Unison char +1 (formant)", partUnison, 2, 0.5f, -1, 1.0f, { 60, 64, 67, 69 } },
        { "Unison char -1 (formant)", partUnison, 2, 0.5f, -1,-1.0f, { 60, 64, 67, 69 } },
        { "Lead",                     partLead,   2, 0.5f, -1, 0.0f, { 60, 64, 67, 69 } },
    };

    int failures = 0;
    ChoirEngine engine;
    engine.prepare (sr, 512);
    std::printf ("latency: %d samples (%.1f ms)\n", engine.getLatencySamples(), 1000.0 * engine.getLatencySamples() / sr);

    for (auto& c : cases)
    {
        engine.reset();
        SectionState sec;
        for (auto& v : sec.voices) v.on = false;
        sec.voices[0].on = true;
        sec.voices[0].part = c.part;
        sec.voices[0].character = c.character;
        sec.voices[0].volumeDb = 0;
        sec.voices[0].pan = 0;
        sec.voices[0].singer = 2;
        sec.detune = 0; sec.variation = 0; sec.reverb = 0; sec.timing = 2;
        sec.chords[0] = c.chordCode;

        GlobalParams gp;
        gp.sourceOn = false; gp.vibrato = 0; gp.life = 0; gp.smooth = 0.2f;
        gp.chordSource = c.chordSource; gp.harmonize = c.harmonize;
        HostInfo host;

        const int total = (int) input.size() + engine.getLatencySamples() + 4096;
        std::vector<float> in ((size_t) total, 0.0f), L ((size_t) total), R ((size_t) total);
        std::copy (input.begin(), input.end(), in.begin());
        for (int pos = 0; pos < total; pos += 512)
        {
            const int n = juce::jmin (512, total - pos);
            engine.process (in.data() + pos, L.data() + pos, R.data() + pos, n, host, gp, sec);
        }

        std::printf ("%-26s", c.name);
        for (size_t i = 0; i < melody.size(); ++i)
        {
            const int start = (int) ((i + 0.45) * noteSec * sr) + engine.getLatencySamples();
            const float m = detectMidi (L, start, sr);
            const int got = (int) std::lround (m);
            const bool ok = got == c.expect[i];
            failures += ok ? 0 : 1;
            std::printf ("  exp %d got %5.2f %s", c.expect[i], m, ok ? "ok" : "FAIL");
        }
        double rms = 0;
        for (auto x : L) rms += x * x;
        std::printf ("  rms %.3f\n", std::sqrt (rms / L.size()));
    }

    // Lead reconstruction quality: correlation with the delayed input
    {
        engine.reset();
        SectionState sec;
        for (auto& v : sec.voices) v.on = false;
        sec.voices[0] = VoiceState(); sec.voices[0].part = partLead; sec.voices[0].singer = 2;
        sec.voices[0].volumeDb = 0; sec.voices[0].pan = 0; sec.voices[0].character = -0.175f; // cancels Kasia's +0.7 st
        sec.detune = 0; sec.variation = 0; sec.reverb = 0;
        GlobalParams gp; gp.sourceOn = false; gp.vibrato = 0; gp.life = 0;
        HostInfo host;
        const int total = (int) input.size() + engine.getLatencySamples();
        std::vector<float> in ((size_t) total, 0.0f), L ((size_t) total), R ((size_t) total);
        std::copy (input.begin(), input.end(), in.begin());
        for (int pos = 0; pos < total; pos += 256)
            engine.process (in.data() + pos, L.data() + pos, R.data() + pos, juce::jmin (256, total - pos), host, gp, sec);
        double inE = 0, outE = 0;
        for (size_t i = 22050; i < input.size() - 22050; ++i) { inE += input[i] * input[i]; outE += L[i + engine.getLatencySamples()] * L[i + engine.getLatencySamples()]; }
        std::printf ("lead level ratio out/in: %.2f dB\n", 10.0 * std::log10 (outE / inE));
    }

    // CPU: all five voices, 20 s of audio
    {
        engine.reset();
        SectionState sec;
        for (auto& v : sec.voices) v.on = true;
        GlobalParams gp;
        HostInfo host;
        std::vector<float> in (512), L (512), R (512);
        const int blocks = (int) (20.0 * sr / 512);
        auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < 512; ++i) in[(size_t) i] = input[(size_t) ((b * 512 + i) % (int) input.size())];
            engine.process (in.data(), L.data(), R.data(), 512, host, gp, sec);
        }
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::printf ("CPU: 20 s of audio, 5 voices in %.2f s (%.1f%% of one core)\n", secs, 100.0 * secs / 20.0);
    }

    std::printf (failures == 0 ? "ALL TESTS PASSED\n" : "%d FAILURES\n", failures);
    return failures == 0 ? 0 : 1;
}
