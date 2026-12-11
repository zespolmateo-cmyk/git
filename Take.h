#pragma once

#include "ChoirEngine.h"
#include <map>

namespace mateo
{
constexpr int kSourceTrack = kNumVoices;          // track 5 = the lead (source) vocal
constexpr int kNumTracks   = kNumVoices + 1;

/** One analysis hop of the transferred vocal (hop k is centred on sample k * hop). */
struct TakeHop
{
    float midi = 0.0f;      // detected pitch, 0 = unvoiced
    float slow = 0.0f;      // smoothed pitch = drift curve
    float rms = 0.0f;
    bool  voiced = false;
};

/** What the DAW was doing while a block was transferred. */
struct BlockInfo
{
    int     numSamples = 0;
    double  ppq = 0.0, bpm = 120.0, beatsPerBar = 4.0;
    bool    hasPpq = false;
    int     section = 0;
    int     midiMask = 0;
};

/** Per-hop copy of BlockInfo. */
struct TakeMeta
{
    double ppq = 0.0, beatsPerBar = 4.0, bpm = 120.0;
    bool   hasPpq = false, written = false;
    int    section = 0, midiMask = 0;
};

struct TakeMark
{
    int64_t pos = 0;
    float period = 0;
    bool voiced = false;
};

/** An editable note ("blob") of one track. */
struct ChoirNote
{
    int64_t start = 0, end = 0;          // where it sounds on the DAW timeline (samples)
    int64_t srcStart = 0, srcEnd = 0;    // which part of the transferred vocal it uses
    float   pitch = 60.0f;               // pitch centre it is moved to (MIDI, may be fractional)
    float   centre = 60.0f;              // pitch centre of the sung note it comes from
    float   modulation = 1.0f;           // vibrato / fast pitch movement kept, 0..2
    float   drift = 1.0f;                // slow pitch wandering kept, 0..2
    float   formant = 0.0f;              // semitones
    float   gainDb = 0.0f;
    bool    muted = false;
    bool    edited = false;              // touched by hand: survives regeneration
    int     sourceIndex = -1;

    int64_t length() const noexcept      { return juce::jmax ((int64_t) 1, end - start); }
};

using NoteTracks = std::array<std::vector<ChoirNote>, kNumTracks>;

struct SourceNote
{
    int64_t start = 0, end = 0;
    int firstHop = 0, lastHop = 0;
    float centre = 60.0f;
    int mq = 60;
    int section = 0;
    int chordMask = 0;
};

/** Everything the audio thread needs to play the edited choir. Immutable once published. */
struct RenderModel
{
    double sampleRate = 44100.0;
    int hop = 256;
    std::shared_ptr<const std::vector<float>> audio;
    std::shared_ptr<const std::vector<TakeHop>> hops;
    std::shared_ptr<const std::vector<TakeMeta>> meta;
    std::shared_ptr<const std::vector<TakeMark>> marks;
    NoteTracks notes;
    int64_t start = 0, end = 0;          // transferred range
    uint64_t version = 0;

    int64_t length() const noexcept { return audio != nullptr ? (int64_t) audio->size() : 0; }
    int hopIndex (int64_t t) const noexcept;
    const TakeHop& hopAt (int64_t t) const noexcept;
    const TakeMeta& metaAt (int64_t t) const noexcept;
};

struct GenerateSettings
{
    int key = 0, scale = 0, chordSource = 0;
    float harmonize = 0.5f;
    std::array<SectionState, kNumSections> sections;
};

//==============================================================================
/** Pitch analysis of a whole transferred take. */
void analyseTake (const std::vector<float>& audio, double sampleRate,
                  std::vector<TakeHop>& hops, std::vector<TakeMark>& marks,
                  const std::atomic<bool>* cancel, std::atomic<float>* progress);

/** Per-hop DAW info from the transfer log. */
std::vector<TakeMeta> buildMeta (const std::map<int64_t, BlockInfo>& log, size_t numHops, int hop, double sampleRate);

/** Splits the sung vocal into notes (the blobs of the source track). */
std::vector<SourceNote> segmentNotes (const std::vector<TakeHop>& hops, const std::vector<TakeMeta>& meta,
                                      int hop, double sampleRate, const GenerateSettings& gs);

/** Drift curve (slow pitch movement) of every sung note, measured inside the note only. */
void computeNoteDrift (std::vector<TakeHop>& hops, const std::vector<SourceNote>& notes, int hop, double sampleRate);

/** Builds the notes of every track; notes edited by hand are kept. */
void generateNotes (NoteTracks& tracks, const std::vector<SourceNote>& source, const GenerateSettings& gs);

/** Keeps the notes of one track sorted and free of overlaps (fixed notes win). */
void resolveOverlaps (std::vector<ChoirNote>& notes, const std::vector<bool>* fixed = nullptr);

void setNoteStart (ChoirNote& n, int64_t newStart);
void setNoteEnd (ChoirNote& n, int64_t newEnd);

/** chord mask of the chord lane at a DAW position */
int laneMaskAtPpq (const SectionState& sec, double ppq, double beatsPerBar);

} // namespace mateo
