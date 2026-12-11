#include "PitchDetector.h"
#include <cmath>

namespace mateo
{

void PitchDetector::prepare (double sampleRate)
{
    sr = sampleRate > 0 ? sampleRate : 44100.0;
    hop    = sr <= 50000.0 ? 256 : (sr <= 100000.0 ? 512 : 1024);
    W      = hop * 4;
    maxLag = (int) std::ceil (sr / 70.0);
    minLag = (int) std::floor (sr / 1100.0);
    N      = W + maxLag + 2;

    fftSize = juce::nextPowerOfTwo (N + W + 1);
    fft = std::make_unique<juce::dsp::FFT> ((int) std::log2 ((double) fftSize));
    ca.assign ((size_t) fftSize, {}); cb.assign ((size_t) fftSize, {});
    cA.assign ((size_t) fftSize, {}); cB.assign ((size_t) fftSize, {}); cR.assign ((size_t) fftSize, {});
    prefix.assign ((size_t) N + 1, 0.0f);
    dprime.assign ((size_t) maxLag + 2, 1.0f);

    // calibrate the inverse transform scaling of whichever FFT engine JUCE picked
    ca[0] = { 1.0f, 0.0f };
    fft->perform (ca.data(), cA.data(), false);
    fft->perform (cA.data(), cR.data(), true);
    fftScale = std::abs (cR[0].real()) > 1.0e-12f ? 1.0f / cR[0].real() : 1.0f;
}

float PitchDetector::analyse (const float* frame, float& rmsOut)
{
    double energy = 0;
    for (int i = 0; i < N; ++i)
        energy += (double) frame[i] * frame[i];
    const float rms = (float) std::sqrt (energy / N);
    rmsOut = rms;

    if (rms <= 0.0025f)
        return 0.0f;

    for (int i = 0; i < fftSize; ++i)
    {
        ca[(size_t) i] = { i < W ? frame[i] : 0.0f, 0.0f };
        cb[(size_t) i] = { i < N ? frame[i] : 0.0f, 0.0f };
    }
    fft->perform (ca.data(), cA.data(), false);
    fft->perform (cb.data(), cB.data(), false);
    for (int k = 0; k < fftSize; ++k)
        ca[(size_t) k] = std::conj (cA[(size_t) k]) * cB[(size_t) k];
    fft->perform (ca.data(), cR.data(), true);

    prefix[0] = 0;
    for (int i = 0; i < N; ++i)
        prefix[(size_t) i + 1] = prefix[(size_t) i] + frame[i] * frame[i];

    const float e0 = prefix[(size_t) W];
    double running = 0;
    dprime[0] = 1.0f;
    for (int tau = 1; tau <= maxLag; ++tau)
    {
        const float r = cR[(size_t) tau].real() * fftScale;
        const float et = prefix[(size_t) (tau + W)] - prefix[(size_t) tau];
        const float d = juce::jmax (0.0f, e0 + et - 2.0f * r);
        running += d;
        dprime[(size_t) tau] = running > 0 ? (float) (d * tau / running) : 1.0f;
    }

    int best = -1;
    for (int tau = juce::jmax (2, minLag); tau < maxLag; ++tau)
    {
        if (dprime[(size_t) tau] < 0.12f)
        {
            while (tau + 1 < maxLag && dprime[(size_t) tau + 1] < dprime[(size_t) tau])
                ++tau;
            best = tau;
            break;
        }
    }
    if (best < 0)
    {
        float mn = 1.0e9f;
        for (int tau = juce::jmax (2, minLag); tau < maxLag; ++tau)
            if (dprime[(size_t) tau] < mn) { mn = dprime[(size_t) tau]; best = tau; }
        if (mn > 0.3f)
            best = -1;
    }

    // octave guard: a strong 2nd harmonic makes the half period look periodic
    if (best > 1 && best * 2 + 3 < maxLag && dprime[(size_t) best] > 0.04f)
    {
        int bb = best * 2;
        for (int t = best * 2 - 2; t <= best * 2 + 2; ++t)
            if (dprime[(size_t) t] < dprime[(size_t) bb]) bb = t;
        if (dprime[(size_t) bb] < dprime[(size_t) best] * 0.35f)
            best = bb;
    }

    if (best > 1 && best < maxLag)
    {
        const float a = dprime[(size_t) best - 1], b = dprime[(size_t) best], c = dprime[(size_t) best + 1];
        const float denom = a - 2.0f * b + c;
        const float shift = std::abs (denom) > 1.0e-9f ? juce::jlimit (-1.0f, 1.0f, 0.5f * (a - c) / denom) : 0.0f;
        if (b < 0.3f)
            return (float) (sr / ((double) best + shift));
    }
    return 0.0f;
}

} // namespace mateo
