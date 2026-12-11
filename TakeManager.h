#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <deque>
#include "Take.h"

class MateoChoirProcessor;

namespace mateo
{
/** Owns the transferred vocal, its analysis and the editable notes. Lives on the message thread;
    the audio thread only pushes transferred audio and picks up finished RenderModels. */
class TakeManager : private juce::Timer
{
public:
    explicit TakeManager (MateoChoirProcessor&);
    ~TakeManager() override;

    void setSampleRate (double sampleRate)       { sampleRateAtomic.store (sampleRate); }

    // ---- audio thread
    void pushTransfer (int64_t time, const float* mono, int n, const BlockInfo& info) noexcept;
    /** true when it could look (the model may still be null = no take). */
    bool modelForAudio (std::shared_ptr<const RenderModel>& out) noexcept;
    std::atomic<bool> armed { false };

    // ---- message thread
    void setArmed (bool shouldArm);
    bool hasTake() const noexcept                { return audio != nullptr && ! audio->empty(); }
    bool isAnalysing() const noexcept            { return analysing.load(); }
    bool isExporting() const noexcept            { return exporting.load(); }
    float getProgress() const noexcept           { return progress.load(); }
    bool hadOverflow() const noexcept            { return overflow.load(); }
    juce::String statusText() const;

    const NoteTracks& getNotes() const noexcept  { return tracks; }
    const std::vector<SourceNote>& getSourceNotes() const noexcept { return source; }
    std::shared_ptr<const RenderModel> getModel() const;
    uint64_t getVersion() const noexcept         { return version; }
    double getSampleRate() const noexcept        { return takeRate; }
    int getHop() const noexcept                  { return hop; }
    int64_t getRangeStart() const noexcept       { return rangeStart; }
    int64_t getRangeEnd() const noexcept         { return rangeEnd; }
    const std::map<int64_t, BlockInfo>& getBlockLog() const noexcept { return blockLog; }

    // editing
    void beginEdit();
    void setTrackNotes (int track, std::vector<ChoirNote> notes);
    void commit();
    void undo();
    void redo();
    bool canUndo() const noexcept                { return ! undoStack.empty(); }
    bool canRedo() const noexcept                { return ! redoStack.empty(); }
    void resetNotes (int track, const std::vector<int>& indices);
    void resetTrack (int track);
    void resetAll();
    void clearTake();
    void setSectionForRange (int64_t from, int64_t to, int section);

    // export
    void exportStems();
    juce::Array<juce::File> getLastExport() const { return lastExport; }
    juce::String getLastExportMessage() const     { return lastExportMessage; }

    // persistence
    void saveState (juce::XmlElement& parent) const;
    void loadState (const juce::XmlElement& parent);

    // tests
    bool synchronous = false;
    void pump()                                   { timerCallback(); }

    static juce::File takeDirectory();

private:
    void timerCallback() override;
    void drainFifo();
    void finishTransfer();
    void startAnalysis();
    void applyAnalysis (std::shared_ptr<std::vector<TakeHop>>, std::shared_ptr<std::vector<TakeMark>>);
    void regenerate (bool force);
    void publish();
    GenerateSettings currentSettings() const;
    uint64_t hashSettings (const GenerateSettings&) const;
    void writeTakeFiles();
    void readTakeFiles();

    MateoChoirProcessor& proc;
    std::atomic<double> sampleRateAtomic { 44100.0 };
    double takeRate = 44100.0;
    int hop = 256;

    // transfer FIFO (audio -> message thread)
    struct Header { int64_t time = 0; int n = 0; BlockInfo info; };
    static constexpr int kFifoSamples = 1 << 20;
    static constexpr int kFifoHeaders = 1 << 13;
    juce::AbstractFifo sampleFifo { kFifoSamples };
    juce::AbstractFifo headerFifo { kFifoHeaders };
    std::vector<float> sampleBuf;
    std::vector<Header> headerBuf;
    std::atomic<bool> overflow { false };

    // take
    std::shared_ptr<std::vector<float>> audio, writing;
    std::map<int64_t, BlockInfo> blockLog;
    std::shared_ptr<const std::vector<TakeHop>> analysisHops, hops;
    std::shared_ptr<const std::vector<TakeMark>> marks;
    std::shared_ptr<const std::vector<TakeMeta>> meta;
    std::vector<SourceNote> source;
    NoteTracks tracks;
    int64_t rangeStart = 0, rangeEnd = 0;
    juce::String takeId;
    bool received = false;
    bool filesMissing = false;
    bool dirty = false;

    std::deque<NoteTracks> undoStack, redoStack;

    juce::SpinLock modelLock;
    std::shared_ptr<const RenderModel> model;
    std::vector<std::shared_ptr<const RenderModel>> retired;
    uint64_t version = 0;
    uint64_t lastHash = 0;

    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withNumberOfThreads (1).withThreadName ("MateoTake") };
    std::atomic<bool> analysing { false }, exporting { false }, cancel { false };
    std::atomic<float> progress { 0.0f };
    int generation = 0;

    juce::Array<juce::File> lastExport;
    juce::String lastExportMessage;

    JUCE_DECLARE_WEAK_REFERENCEABLE (TakeManager)
    JUCE_DECLARE_NON_COPYABLE (TakeManager)
};

} // namespace mateo
