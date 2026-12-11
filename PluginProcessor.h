#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ChoirEngine.h"
#include "TakeManager.h"
#include "TakePlayer.h"

class MateoChoirProcessor : public juce::AudioProcessor
{
public:
    MateoChoirProcessor();
    ~MateoChoirProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                     { return true; }

    const juce::String getName() const override         { return "Mateo Choir"; }
    bool acceptsMidi() const override                   { return true; }
    bool producesMidi() const override                  { return false; }
    bool isMidiEffect() const override                  { return false; }
    double getTailLengthSeconds() const override        { return 3.0; }

    int getNumPrograms() override                       { return 1; }
    int getCurrentProgram() override                    { return 0; }
    void setCurrentProgram (int) override               {}
    const juce::String getProgramName (int) override    { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==========================================================================
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // ---- sections (arrangement data, edited by the UI, read by the audio thread)
    mateo::SectionState getSection (int index) const;
    template <typename Fn> void editSection (int index, Fn&& fn)
    {
        const juce::SpinLock::ScopedLockType sl (sectionLock);
        fn (sections[(size_t) juce::jlimit (0, mateo::kNumSections - 1, index)]);
    }
    juce::String getSectionName (int index) const;
    void setSectionName (int index, const juce::String& name);
    int  getActiveSection() const;
    void setActiveSection (int index);

    mateo::GlobalParams makeGlobalParams() const;
    std::array<mateo::SectionState, mateo::kNumSections> getAllSections() const;

    mateo::ChoirEngine engine;
    mateo::TakeManager take { *this };

    std::atomic<int64_t> playheadSample { 0 };
    std::atomic<bool>   takeActive { false }, transferActive { false };
    std::atomic<double> hostBpm { 120.0 };
    std::atomic<bool>   hostPlaying { false };
    std::atomic<int>    midiChordMask { 0 };

private:
    juce::SpinLock sectionLock;
    std::array<mateo::SectionState, mateo::kNumSections> sections;
    std::array<juce::String, mateo::kNumSections> sectionNames;
    mateo::SectionState audioSection;

    std::vector<float> monoBuffer, tempRight;
    std::vector<float> dryL, dryR;
    std::array<std::vector<float>, 2> bypassRing;   // keeps the dry signal aligned with the reported latency
    int bypassPos = 0;
    void delayDry (const juce::AudioBuffer<float>& buffer, int start, int n, int numIn, float* outL, float* outR);
    void loadTakeState (const juce::XmlElement& root);

    mateo::TakePlayer player;
    std::shared_ptr<const mateo::RenderModel> audioModel;
    std::array<mateo::SectionState, mateo::kNumSections> audioSections;
    int64_t internalTime = 0;
    bool wasUsingTake = false;
    std::array<bool, 128> heldNotes {};
    int latchedMask = 0;

    std::atomic<float>* pSection = nullptr;
    std::atomic<float>* pKey = nullptr;
    std::atomic<float>* pScale = nullptr;
    std::atomic<float>* pChordSrc = nullptr;
    std::atomic<float>* pHarmonize = nullptr;
    std::atomic<float>* pSmooth = nullptr;
    std::atomic<float>* pVibrato = nullptr;
    std::atomic<float>* pLife = nullptr;
    std::atomic<float>* pWidth = nullptr;
    std::atomic<float>* pSourceVol = nullptr;
    std::atomic<float>* pSourceOn = nullptr;
    std::atomic<float>* pSourceSolo = nullptr;
    std::atomic<float>* pChoirVol = nullptr;
    std::atomic<float>* pTakeOn = nullptr;

    JUCE_DECLARE_WEAK_REFERENCEABLE (MateoChoirProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MateoChoirProcessor)
};
