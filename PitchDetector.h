#pragma once

#include <juce_dsp/juce_dsp.h>
#include <memory>
#include <vector>

namespace mateo
{
/** YIN pitch detector (difference function computed with an FFT), shared by the live
    engine and by the analysis of transferred vocals. */
class PitchDetector
{
public:
    void prepare (double sampleRate);

    /** frame must hold frameLength() samples. Returns f0 in Hz, 0 when unvoiced. */
    float analyse (const float* frame, float& rmsOut);

    int frameLength() const noexcept   { return N; }
    int hopSize() const noexcept       { return hop; }
    int maxLagSamples() const noexcept { return maxLag; }
    int minLagSamples() const noexcept { return minLag; }
    double sampleRate() const noexcept { return sr; }

private:
    double sr = 44100.0;
    int hop = 256, W = 1024, maxLag = 630, minLag = 40, N = 1656;
    int fftSize = 4096;
    float fftScale = 1.0f;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<juce::dsp::Complex<float>> ca, cb, cA, cB, cR;
    std::vector<float> prefix, dprime;
};

} // namespace mateo
