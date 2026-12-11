#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>
#include "PitchDetector.h"

namespace mateo
{
constexpr int kNumVoices   = 5;
constexpr int kNumSections = 8;
constexpr int kMaxBars     = 16;
constexpr int kNumSingers  = 10;
constexpr int kNumParts    = 10;
constexpr int kNumScales   = 7;
constexpr int kNumChordTypes = 9;
constexpr int kHistSize    = 2048;   // pitch-history hops kept for the editor view

enum Part
{
    partLead = 0, partUnison,
    partUp1, partUp2, partUp3,
    partDown1, partDown2, partDown3,
    partOctUp, partOctDown
};

const char* partName (int part);
const char* partShortName (int part);

struct SingerInfo
{
    const char* name;
    const char* range;
    bool  female;
    float formantSemis;   // base timbre shift
    float brightness;     // tilt -0.4..0.4
    float vibRate;        // Hz
    float timingMs;       // personal timing habit
};

const SingerInfo& singerInfo (int index);

const char* keyName (int key);
const char* scaleName (int scale);
const char* chordTypeName (int type);

/** chord code = root * 16 + type, or -1 for "no chord" */
int  chordMaskFromCode (int code);
juce::String chordLabel (int code);

int  nearestScaleNote (float midi, int key, int scale);
int  scaleStep (int note, int steps, int key, int scale);
int  chordToneStep (int note, int steps, int mask);
int  harmonyNote (int melodyNote, int steps, int chordMask, float harmonize, int key, int scale);

//==============================================================================
struct VoiceState
{
    bool  on        = true;
    bool  solo      = false;
    int   singer    = 0;
    int   part      = partUnison;
    float character = 0.0f;   // -1..1
    float volumeDb  = -3.0f;  // -60..+6
    float pan       = 0.0f;   // -1..1
};

struct SectionState
{
    int   bars      = 4;
    int   startBar  = 1;
    std::array<int, kMaxBars> chords {};
    std::array<VoiceState, kNumVoices> voices {};
    int   timing    = 2;      // 0 ahead .. 4 behind
    float variation = 0.35f;
    float detune    = 0.30f;
    float reverb    = 0.25f;

    SectionState();
};

struct GlobalParams
{
    int   key = 0, scale = 0, chordSource = 0;   // 0 lane, 1 MIDI, 2 key only
    float harmonize = 0.5f, smooth = 0.35f, vibrato = 0.15f, life = 0.35f, width = 1.0f;
    float sourceGain = 1.0f, choirGain = 1.0f;
    bool  sourceOn = true, sourceSolo = false;
};

struct HostInfo
{
    bool   hasPpq = false;
    double ppq = 0.0;
    double bpm = 120.0;
    double beatsPerBar = 4.0;
    bool   playing = false;
};

//==============================================================================
/** Data the editor reads (written by the audio thread, lock-free). */
struct DisplayData
{
    std::atomic<int64_t> writeHop { -1 };
    std::array<std::atomic<float>, kHistSize> source;
    std::array<std::array<std::atomic<float>, kHistSize>, kNumVoices> voice;
    std::array<std::atomic<float>, kNumVoices> voiceLevel;
    std::atomic<float> sourceLevel { 0 }, outLevelL { 0 }, outLevelR { 0 };
    std::array<std::atomic<float>, 12> pcWeight;
    std::atomic<int> chordMask { 0 };
    std::atomic<int> currentBar { 0 };
    std::atomic<float> hopSeconds { 0.0058f };

    DisplayData();
    void clear();
};

//==============================================================================
class ChoirEngine
{
public:
    ChoirEngine();

    void prepare (double sampleRate, int maxBlockSize);
    void reset();
    int  getLatencySamples() const noexcept       { return latency; }

    void setMidiChordMask (int mask) noexcept     { midiMask = mask; }

    /** inMono is read only; outL/outR receive the full mix (source + choir). */
    void process (const float* inMono, float* outL, float* outR, int numSamples,
                  const HostInfo& host, const GlobalParams& gp, const SectionState& sec);

    DisplayData display;

private:
    struct HopData
    {
        int64_t t = 0;
        float f0 = 0, midi = 0;
        int   mq = 60;
        bool  voiced = false;
        int   chordMask = 0;
    };

    struct Mark
    {
        int64_t pos = 0;
        float period = 0;
        bool voiced = false;
    };

    struct VoiceDSP
    {
        std::vector<float> ola;
        double  nextS = -1.0;
        int64_t markIdx = 0;
        float tgtSm = -1.0f;
        int   lastMq = -1;
        bool  wasVoiced = false;
        float delay = 0, varCur = 0, varTarget = 0, personal = 0;
        float detuneFixed = 0, drift = 0, driftTarget = 0;
        float vibPhase = 0, stab = 0;
        float lifeF = 0, lifeFTarget = 0, lifeA = 0, lifeATarget = 0, lifeClock = 0;
        float tiltLp = 0;
        float gainL = 0, gainR = 0;
        float level = 0;
        juce::Random rng;
    };

    void analyseHop (const HostInfo& host, const GlobalParams& gp, const SectionState& sec);
    void generateMarks();
    bool periodAt (int64_t t, float& period) const;
    const HopData& hopAt (int64_t t) const;
    int64_t hopIndexOf (int64_t t) const noexcept;
    Mark nearestMark (double ta, int64_t& cacheIdx) const;
    int  laneMaskAt (int64_t t, const HostInfo& host, const SectionState& sec) const;
    void synthVoice (int v, int64_t n0, int64_t n1, const GlobalParams& gp, const SectionState& sec);
    inline float readInterp (double pos) const noexcept;

    double sr = 44100.0;
    int hop = 256, W = 1024, maxLag = 630, minLag = 40, N = 1654;
    int latency = 4096, maxAhead = 1323, uvPeriod = 220;
    double hMax = 900.0;

    static constexpr int kRing = 1 << 17;
    static constexpr int kRingMask = kRing - 1;
    static constexpr int kOla = 1 << 15;
    static constexpr int kOlaMask = kOla - 1;
    static constexpr int kHopRing = 4096;
    static constexpr int kMarkRing = 16384;

    std::vector<float> inRing, lpRing;
    float lpState = 0, lpCoef = 0.1f;
    int64_t wpos = 0;
    int64_t nextHopAt = 0;

    // pitch analysis
    PitchDetector detector;
    std::vector<float> frame;
    float lastF0[3] { 0, 0, 0 };
    int   curMq = 60;
    bool  prevVoiced = false;

    std::vector<HopData> hops;
    int64_t hopCount = 0;
    std::vector<Mark> marks;
    int64_t markCount = 0;
    int64_t lastMarkPos = 0;

    std::array<VoiceDSP, kNumVoices> voices;
    juce::Reverb reverb;
    int midiMask = 0;

    // per-block host mapping
    int64_t blockStart = 0;
    float   srcGainSm = 1.0f, choirGainSm = 1.0f;
};

} // namespace mateo
