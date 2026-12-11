#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace mateo;

namespace
{
    const char* kDefaultSectionNames[kNumSections] =
        { "Verse", "Pre-Chorus", "Chorus", "Bridge", "Verse 2", "Chorus 2", "Outro", "Extra" };
}

juce::AudioProcessorValueTreeState::ParameterLayout MateoChoirProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    StringArray sectionChoices;
    for (int i = 0; i < kNumSections; ++i)
        sectionChoices.add (String::charToString ((juce_wchar) ('A' + i)));

    StringArray keys, scales;
    for (int i = 0; i < 12; ++i) keys.add (keyName (i));
    for (int i = 0; i < kNumScales; ++i) scales.add (scaleName (i));

    auto pct = [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; };
    auto db  = [] (float v, int) { return v <= -59.5f ? String ("-inf dB") : String (v, 1) + " dB"; };

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "section", 1 }, "Section", sectionChoices, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 }, "Key", keys, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Scale", scales, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "chordSource", 1 }, "Chord Source",
                                                        StringArray { "Chord Lane", "MIDI In", "Key Only" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "harmonize", 1 }, "Harmonize",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.5f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (
                                                           [] (float v, int) { return v < 0.34f ? String ("Chord") : (v > 0.66f ? String ("Melody") : String ("Blend")); })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "smooth", 1 }, "Smooth",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.35f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "vibrato", 1 }, "Vibrato",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.15f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "life", 1 }, "Life",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.35f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "width", 1 }, "Width",
                                                       NormalisableRange<float> (0.0f, 1.5f), 1.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "sourceVol", 1 }, "Source Volume",
                                                       NormalisableRange<float> (-60.0f, 6.0f, 0.0f, 2.5f), 0.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (db)));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "sourceOn", 1 }, "Source On", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "takeOn", 1 }, "Play Edited Notes", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "sourceSolo", 1 }, "Source Solo", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "choirVol", 1 }, "Choir Volume",
                                                       NormalisableRange<float> (-60.0f, 6.0f, 0.0f, 2.5f), 0.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (db)));
    return layout;
}

MateoChoirProcessor::MateoChoirProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (int i = 0; i < kNumSections; ++i)
        sectionNames[(size_t) i] = kDefaultSectionNames[i];

    // a few different default arrangements, so sections feel different out of the box
    sections[2].voices[3].on = true;                       // Chorus: 4 voices
    sections[2].reverb = 0.35f;
    sections[3].voices[0].part = partUp2;                  // Bridge: open voicing
    sections[3].voices[1].part = partDown2;
    sections[5] = sections[2];
    sections[5].voices[4].on = true;                       // Chorus 2: full five

    pSection    = apvts.getRawParameterValue ("section");
    pKey        = apvts.getRawParameterValue ("key");
    pScale      = apvts.getRawParameterValue ("scale");
    pChordSrc   = apvts.getRawParameterValue ("chordSource");
    pHarmonize  = apvts.getRawParameterValue ("harmonize");
    pSmooth     = apvts.getRawParameterValue ("smooth");
    pVibrato    = apvts.getRawParameterValue ("vibrato");
    pLife       = apvts.getRawParameterValue ("life");
    pWidth      = apvts.getRawParameterValue ("width");
    pSourceVol  = apvts.getRawParameterValue ("sourceVol");
    pSourceOn   = apvts.getRawParameterValue ("sourceOn");
    pSourceSolo = apvts.getRawParameterValue ("sourceSolo");
    pChoirVol   = apvts.getRawParameterValue ("choirVol");
    pTakeOn     = apvts.getRawParameterValue ("takeOn");

    audioSection = sections[0];
}

bool MateoChoirProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    const bool inOk  = in  == juce::AudioChannelSet::mono() || in  == juce::AudioChannelSet::stereo();
    const bool outOk = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    return inOk && outOk;
}

void MateoChoirProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const int block = juce::jmax (64, samplesPerBlock);
    monoBuffer.assign ((size_t) block, 0.0f);
    tempRight.assign ((size_t) block, 0.0f);
    dryL.assign ((size_t) block, 0.0f);
    dryR.assign ((size_t) block, 0.0f);
    engine.prepare (sampleRate, block);
    player.prepare (sampleRate);
    take.setSampleRate (sampleRate);
    setLatencySamples (engine.getLatencySamples());
    for (auto& r : bypassRing)
        r.assign ((size_t) juce::jmax (1, engine.getLatencySamples()), 0.0f);
    bypassPos = 0;
    internalTime = 0;
    wasUsingTake = false;
}

void MateoChoirProcessor::delayDry (const juce::AudioBuffer<float>& buffer, int start, int n, int numIn, float* outL, float* outR)
{
    const int len = (int) bypassRing[0].size();
    if (len <= 0)
        return;
    for (int c = 0; c < 2; ++c)
    {
        const int src = juce::jmin (c, numIn - 1);
        auto& ring = bypassRing[(size_t) c];
        float* out = c == 0 ? outL : outR;
        int pos = bypassPos;
        for (int i = 0; i < n; ++i)
        {
            const float x = src >= 0 ? buffer.getSample (src, start + i) : 0.0f;
            const float delayed = ring[(size_t) pos];
            ring[(size_t) pos] = x;
            if (out != nullptr) out[i] = delayed;
            if (++pos >= len) pos = 0;
        }
    }
    bypassPos = (bypassPos + n) % len;
}

void MateoChoirProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    const int maxSlice = (int) dryL.size();
    for (int pos = 0; pos < buffer.getNumSamples() && maxSlice > 0; pos += maxSlice)
    {
        const int n = juce::jmin (maxSlice, buffer.getNumSamples() - pos);
        delayDry (buffer, pos, n, numIn, dryL.data(), dryR.data());
        if (numOut > 0) std::copy (dryL.begin(), dryL.begin() + n, buffer.getWritePointer (0) + pos);
        if (numOut > 1) std::copy (dryR.begin(), dryR.begin() + n, buffer.getWritePointer (1) + pos);
    }
    for (int c = 2; c < numOut; ++c)
        buffer.clear (c, 0, buffer.getNumSamples());
}

GlobalParams MateoChoirProcessor::makeGlobalParams() const
{
    GlobalParams gp;
    gp.key         = (int) pKey->load();
    gp.scale       = (int) pScale->load();
    gp.chordSource = (int) pChordSrc->load();
    gp.harmonize   = pHarmonize->load();
    gp.smooth      = pSmooth->load();
    gp.vibrato     = pVibrato->load();
    gp.life        = pLife->load();
    gp.width       = pWidth->load();
    gp.sourceGain  = pSourceVol->load() <= -59.5f ? 0.0f : juce::Decibels::decibelsToGain (pSourceVol->load());
    gp.choirGain   = pChoirVol->load()  <= -59.5f ? 0.0f : juce::Decibels::decibelsToGain (pChoirVol->load());
    gp.sourceOn    = pSourceOn->load() > 0.5f;
    gp.sourceSolo  = pSourceSolo->load() > 0.5f;
    return gp;
}

std::array<SectionState, kNumSections> MateoChoirProcessor::getAllSections() const
{
    const juce::SpinLock::ScopedLockType sl (sectionLock);
    return sections;
}

//==============================================================================
SectionState MateoChoirProcessor::getSection (int index) const
{
    const juce::SpinLock::ScopedLockType sl (sectionLock);
    return sections[(size_t) juce::jlimit (0, kNumSections - 1, index)];
}

juce::String MateoChoirProcessor::getSectionName (int index) const
{
    const juce::SpinLock::ScopedLockType sl (sectionLock);
    return sectionNames[(size_t) juce::jlimit (0, kNumSections - 1, index)];
}

void MateoChoirProcessor::setSectionName (int index, const juce::String& name)
{
    const juce::SpinLock::ScopedLockType sl (sectionLock);
    sectionNames[(size_t) juce::jlimit (0, kNumSections - 1, index)] = name.substring (0, 20);
}

int MateoChoirProcessor::getActiveSection() const
{
    return juce::jlimit (0, kNumSections - 1, (int) pSection->load());
}

void MateoChoirProcessor::setActiveSection (int index)
{
    if (auto* p = apvts.getParameter ("section"))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::jlimit (0, kNumSections - 1, index)));
        p->endChangeGesture();
    }
}

//==============================================================================
void MateoChoirProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    // ---- MIDI chords (latched until the next chord is played)
    bool changed = false;
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn())       { heldNotes[(size_t) msg.getNoteNumber()] = true;  changed = true; }
        else if (msg.isNoteOff()) { heldNotes[(size_t) msg.getNoteNumber()] = false; changed = true; }
    }
    if (changed)
    {
        int mask = 0;
        for (int n = 0; n < 128; ++n)
            if (heldNotes[(size_t) n])
                mask |= 1 << (n % 12);
        if (mask != 0)
            latchedMask = mask;
    }
    midiChordMask.store (latchedMask);
    engine.setMidiChordMask (latchedMask);

    // ---- host transport
    HostInfo host;
    int64_t hostTime = internalTime;
    bool hasTime = false;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm())          host.bpm = *bpm;
            if (auto ppq = pos->getPpqPosition()) { host.ppq = *ppq; host.hasPpq = true; }
            if (auto sig = pos->getTimeSignature())
                host.beatsPerBar = sig->numerator * 4.0 / juce::jmax (1, sig->denominator);
            if (auto ts = pos->getTimeInSamples()) { hostTime = *ts; hasTime = true; }
            host.playing = pos->getIsPlaying();
        }
    }
    hostBpm.store (host.bpm);
    hostPlaying.store (host.playing);

    const GlobalParams gp = makeGlobalParams();

    {
        const juce::SpinLock::ScopedTryLockType tl (sectionLock);
        if (tl.isLocked())
        {
            audioSection = sections[(size_t) getActiveSection()];
            audioSections = sections;
        }
    }

    {
        std::shared_ptr<const RenderModel> m;
        if (take.modelForAudio (m))
            audioModel = std::move (m);
    }

    const int lat = getLatencySamples();
    const bool transferring = take.armed.load() && host.playing;
    const bool useTake = ! transferring && audioModel != nullptr && audioModel->length() > 0
                         && pTakeOn->load() > 0.5f && std::abs (audioModel->sampleRate - getSampleRate()) < 1.0;
    if (useTake && ! wasUsingTake) player.reset();
    if (! useTake && wasUsingTake) engine.reset();
    wasUsingTake = useTake;
    takeActive.store (useTake);
    transferActive.store (transferring);
    playheadSample.store (hostTime - lat);

    BlockInfo info;
    info.bpm = host.bpm;
    info.beatsPerBar = host.beatsPerBar;
    info.hasPpq = host.hasPpq;
    info.section = getActiveSection();
    info.midiMask = latchedMask;

    // ---- audio, in slices that fit the prepared buffers
    const int maxSlice = (int) monoBuffer.size();
    for (int pos = 0; pos < numSamples; pos += maxSlice)
    {
        const int n = juce::jmin (maxSlice, numSamples - pos);

        if (numIn <= 0)
        {
            std::fill (monoBuffer.begin(), monoBuffer.begin() + n, 0.0f);
        }
        else
        {
            const float scale = 1.0f / (float) numIn;
            for (int i = 0; i < n; ++i)
            {
                float s = 0;
                for (int c = 0; c < numIn; ++c)
                    s += buffer.getReadPointer (c)[pos + i];
                monoBuffer[(size_t) i] = s * scale;
            }
        }

        if (transferring)
        {
            info.ppq = host.ppq + (double) pos / getSampleRate() * host.bpm / 60.0;
            take.pushTransfer (hostTime + pos, monoBuffer.data(), n, info);
        }

        delayDry (buffer, pos, n, numIn, dryL.data(), dryR.data());

        float* outL = buffer.getWritePointer (0) + pos;
        float* outR = numOut > 1 ? buffer.getWritePointer (1) + pos : tempRight.data();

        if (useTake)
            player.process (*audioModel, hostTime + pos - lat, n, dryL.data(), dryR.data(), outL, outR,
                            gp, audioSections, host.playing, &engine.display);
        else
            engine.process (monoBuffer.data(), outL, outR, n, host, gp, audioSection);

        if (numOut == 1)
            for (int i = 0; i < n; ++i)
                outL[i] = 0.5f * (outL[i] + outR[i]);
    }

    if (! hasTime)
        internalTime += numSamples;

    for (int c = 2; c < numOut; ++c)
        buffer.clear (c, 0, numSamples);
}

//==============================================================================
void MateoChoirProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement root ("MateoChoir");
    root.setAttribute ("version", 1);

    if (auto params = apvts.copyState().createXml())
        root.addChildElement (params.release());

    auto* secs = root.createNewChildElement ("Sections");
    for (int s = 0; s < kNumSections; ++s)
    {
        const auto st = getSection (s);
        auto* e = secs->createNewChildElement ("Section");
        e->setAttribute ("name", getSectionName (s));
        e->setAttribute ("bars", st.bars);
        e->setAttribute ("startBar", st.startBar);
        e->setAttribute ("timing", st.timing);
        e->setAttribute ("variation", st.variation);
        e->setAttribute ("detune", st.detune);
        e->setAttribute ("reverb", st.reverb);
        juce::StringArray chords;
        for (int c : st.chords) chords.add (juce::String (c));
        e->setAttribute ("chords", chords.joinIntoString (","));
        for (const auto& v : st.voices)
        {
            auto* ve = e->createNewChildElement ("Voice");
            ve->setAttribute ("on", v.on);
            ve->setAttribute ("solo", v.solo);
            ve->setAttribute ("singer", v.singer);
            ve->setAttribute ("part", v.part);
            ve->setAttribute ("character", v.character);
            ve->setAttribute ("volume", v.volumeDb);
            ve->setAttribute ("pan", v.pan);
        }
    }
    take.saveState (root);
    copyXmlToBinary (root, destData);
}

void MateoChoirProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto root = getXmlFromBinary (data, sizeInBytes);
    if (root == nullptr || ! root->hasTagName ("MateoChoir"))
        return;

    if (auto* params = root->getChildByName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*params));

    if (auto* secs = root->getChildByName ("Sections"))
    {
        int s = 0;
        for (auto* e : secs->getChildWithTagNameIterator ("Section"))
        {
            if (s >= kNumSections) break;
            SectionState st;
            st.bars      = juce::jlimit (1, kMaxBars, e->getIntAttribute ("bars", 4));
            st.startBar  = juce::jmax (1, e->getIntAttribute ("startBar", 1));
            st.timing    = juce::jlimit (0, 4, e->getIntAttribute ("timing", 2));
            st.variation = (float) e->getDoubleAttribute ("variation", 0.35);
            st.detune    = (float) e->getDoubleAttribute ("detune", 0.3);
            st.reverb    = (float) e->getDoubleAttribute ("reverb", 0.25);
            auto chords = juce::StringArray::fromTokens (e->getStringAttribute ("chords"), ",", "");
            for (int c = 0; c < kMaxBars && c < chords.size(); ++c)
                st.chords[(size_t) c] = chords[c].getIntValue();
            int v = 0;
            for (auto* ve : e->getChildWithTagNameIterator ("Voice"))
            {
                if (v >= kNumVoices) break;
                auto& vs = st.voices[(size_t) v++];
                vs.on        = ve->getBoolAttribute ("on", true);
                vs.solo      = ve->getBoolAttribute ("solo", false);
                vs.singer    = juce::jlimit (0, kNumSingers - 1, ve->getIntAttribute ("singer", 0));
                vs.part      = juce::jlimit (0, kNumParts - 1, ve->getIntAttribute ("part", 1));
                vs.character = (float) ve->getDoubleAttribute ("character", 0.0);
                vs.volumeDb  = (float) ve->getDoubleAttribute ("volume", -3.0);
                vs.pan       = (float) ve->getDoubleAttribute ("pan", 0.0);
            }
            const auto name = e->getStringAttribute ("name", kDefaultSectionNames[s]);
            editSection (s, [&st] (SectionState& target) { target = st; });
            setSectionName (s, name);
            ++s;
        }
    }
    loadTakeState (*root);
}

void MateoChoirProcessor::loadTakeState (const juce::XmlElement& root)
{
    if (juce::MessageManager::getInstance()->isThisTheMessageThread())
    {
        take.loadState (root);
        return;
    }
    auto copy = std::make_shared<juce::XmlElement> (root);
    juce::WeakReference<MateoChoirProcessor> weak (this);
    juce::MessageManager::callAsync ([weak, copy] { if (auto* p = weak.get()) p->take.loadState (*copy); });
}

juce::AudioProcessorEditor* MateoChoirProcessor::createEditor()
{
    return new MateoChoirEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MateoChoirProcessor();
}
