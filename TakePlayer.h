#pragma once

#include "Take.h"
#include <limits>

namespace mateo
{
/** Plays the edited choir (and the tuned lead) from a transferred take, following the DAW timeline. */
class TakePlayer
{
public:
    TakePlayer();

    void prepare (double sampleRate);
    void reset();

    /** Renders [t0, t0 + n) of the DAW timeline (n <= 512).
        dryL/dryR: the original vocal, already aligned to t0 (used where the lead is not edited).
        stems: optional 6 mono buffers (5 voices + tuned lead), dry and unpanned.
        playing: false outputs only the dry signal (the timeline is not moving). */
    void process (const RenderModel& model, int64_t t0, int n,
                  const float* dryL, const float* dryR, float* outL, float* outR,
                  const GlobalParams& gp, const std::array<SectionState, kNumSections>& sections,
                  bool playing, DisplayData* display, float* const* stems = nullptr, bool useReverb = true);

private:
    struct Track
    {
        std::vector<float> ola;
        double  nextS = -1.0;
        int64_t expect = std::numeric_limits<int64_t>::min();
        size_t  noteIdx = 0;
        int64_t markIdx = 0;
        int     lastNote = -1;
        int64_t lastNoteEnd = 0;
        float tgtSm = -1000.0f;
        float delay = 0, varCur = 0, varTarget = 0, personal = 0;
        float detuneFixed = 0, drift = 0, driftTarget = 0;
        float vibPhase = 0, stab = 0;
        float lifeF = 0, lifeFTarget = 0, lifeA = 0, lifeATarget = 0, lifeClock = 0;
        float tiltLp = 0, gainL = 0, gainR = 0, level = 0;
        juce::Random rng;
    };

    void renderTrack (int track, const RenderModel& m, int64_t t0, int n, float* out,
                      const GlobalParams& gp, const std::array<SectionState, kNumSections>& sections);
    TakeMark nearestMark (const RenderModel& m, double ta, int64_t& cacheIdx) const;
    float coverAt (const RenderModel& m, int64_t t, size_t& cacheIdx) const;

    double sr = 44100.0;
    int minLag = 40, uvPeriod = 245;
    double hMax = 900.0;
    static constexpr int kOla = 1 << 15;
    static constexpr int kOlaMask = kOla - 1;

    std::array<Track, kNumTracks> tracks;
    uint64_t lastVersion = 0;
    size_t coverIdx = 0;
    juce::Reverb reverb;
    float srcGainSm = 1.0f, choirGainSm = 1.0f;
};

} // namespace mateo
