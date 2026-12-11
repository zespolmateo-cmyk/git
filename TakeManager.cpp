#include "TakeManager.h"
#include "TakePlayer.h"
#include "PluginProcessor.h"

namespace mateo
{
using namespace juce;

namespace
{
    int hopForRate (double sr) { return sr <= 50000.0 ? 256 : (sr <= 100000.0 ? 512 : 1024); }

    String timeString (double seconds)
    {
        const int s = (int) std::floor (seconds);
        return String (s / 60) + ":" + String (s % 60).paddedLeft ('0', 2);
    }
}

TakeManager::TakeManager (MateoChoirProcessor& p) : proc (p)
{
    sampleBuf.resize ((size_t) kFifoSamples);
    headerBuf.resize ((size_t) kFifoHeaders);
    startTimerHz (30);
}

TakeManager::~TakeManager()
{
    stopTimer();
    cancel.store (true);
    pool.removeAllJobs (true, 20000);
}

File TakeManager::takeDirectory()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory)
               .getChildFile ("Mateo").getChildFile ("Mateo Choir").getChildFile ("Takes");
}

//==============================================================================
void TakeManager::pushTransfer (int64_t time, const float* mono, int n, const BlockInfo& info) noexcept
{
    if (n <= 0 || time < 0)
        return;
    if (headerFifo.getFreeSpace() < 1 || sampleFifo.getFreeSpace() < n)
    {
        overflow.store (true);
        return;
    }
    int s1, z1, s2, z2;
    sampleFifo.prepareToWrite (n, s1, z1, s2, z2);
    std::copy (mono, mono + z1, sampleBuf.begin() + s1);
    std::copy (mono + z1, mono + z1 + z2, sampleBuf.begin() + s2);
    sampleFifo.finishedWrite (z1 + z2);

    headerFifo.prepareToWrite (1, s1, z1, s2, z2);
    auto& h = headerBuf[(size_t) (z1 > 0 ? s1 : s2)];
    h.time = time;
    h.n = n;
    h.info = info;
    headerFifo.finishedWrite (1);
}

bool TakeManager::modelForAudio (std::shared_ptr<const RenderModel>& out) noexcept
{
    const SpinLock::ScopedTryLockType tl (modelLock);
    if (! tl.isLocked())
        return false;
    out = model;
    return true;
}

std::shared_ptr<const RenderModel> TakeManager::getModel() const
{
    const SpinLock::ScopedLockType l (const_cast<SpinLock&> (modelLock));
    return model;
}

//==============================================================================
void TakeManager::setArmed (bool shouldArm)
{
    if (shouldArm)
    {
        if (armed.load()) return;
        const double sr = sampleRateAtomic.load();
        if (hasTake() && std::abs (takeRate - sr) > 1.0)
            clearTake();                     // a take must keep one sample rate
        takeRate = sr;
        hop = hopForRate (sr);
        received = false;
        overflow.store (false);
        writing.reset();
        armed.store (true);
    }
    else
    {
        armed.store (false);
        drainFifo();
        if (received)
            finishTransfer();
    }
}

void TakeManager::drainFifo()
{
    std::vector<float> scratch;
    while (headerFifo.getNumReady() > 0)
    {
        int s1, z1, s2, z2;
        headerFifo.prepareToRead (1, s1, z1, s2, z2);
        const Header h = headerBuf[(size_t) (z1 > 0 ? s1 : s2)];
        headerFifo.finishedRead (1);

        scratch.resize ((size_t) h.n);
        sampleFifo.prepareToRead (h.n, s1, z1, s2, z2);
        std::copy (sampleBuf.begin() + s1, sampleBuf.begin() + s1 + z1, scratch.begin());
        std::copy (sampleBuf.begin() + s2, sampleBuf.begin() + s2 + z2, scratch.begin() + z1);
        sampleFifo.finishedRead (z1 + z2);

        const int64_t maxLen = (int64_t) (takeRate * 60.0 * 30.0);
        if (h.time < 0 || h.time + h.n > maxLen)
            continue;

        if (writing == nullptr)
            writing = audio != nullptr ? std::make_shared<std::vector<float>> (*audio) : std::make_shared<std::vector<float>>();

        const auto needed = (size_t) (h.time + h.n);
        if (writing->size() < needed)
        {
            if (writing->capacity() < needed)
                writing->reserve (needed + (size_t) (takeRate * 20.0));
            writing->resize (needed, 0.0f);
        }
        std::copy (scratch.begin(), scratch.begin() + h.n, writing->begin() + (std::ptrdiff_t) h.time);

        // transfer log: the newest pass over a range wins
        auto it = blockLog.lower_bound (h.time);
        if (it != blockLog.begin())
        {
            auto prev = std::prev (it);
            if (prev->first + prev->second.numSamples > h.time)
                prev->second.numSamples = (int) (h.time - prev->first);
        }
        while (it != blockLog.end() && it->first < h.time + h.n)
            it = blockLog.erase (it);
        BlockInfo bi = h.info;
        bi.numSamples = h.n;
        blockLog[h.time] = bi;
        received = true;
    }

    if (! blockLog.empty())
    {
        rangeStart = blockLog.begin()->first;
        rangeEnd = blockLog.rbegin()->first + blockLog.rbegin()->second.numSamples;
    }
}

void TakeManager::finishTransfer()
{
    received = false;
    if (writing == nullptr)
        return;
    audio = writing;
    writing.reset();
    takeId = Uuid().toString();
    filesMissing = false;
    startAnalysis();
    writeTakeFiles();
}

void TakeManager::startAnalysis()
{
    if (! hasTake())
        return;
    std::shared_ptr<const std::vector<float>> a = audio;
    const double rate = takeRate;
    const int gen = ++generation;
    analysing.store (true);
    progress.store (0.0f);
    cancel.store (false);

    auto work = [a, rate, this] (std::shared_ptr<std::vector<TakeHop>>& h, std::shared_ptr<std::vector<TakeMark>>& mk)
    {
        h = std::make_shared<std::vector<TakeHop>>();
        mk = std::make_shared<std::vector<TakeMark>>();
        analyseTake (*a, rate, *h, *mk, &cancel, &progress);
    };

    if (synchronous)
    {
        std::shared_ptr<std::vector<TakeHop>> h;
        std::shared_ptr<std::vector<TakeMark>> mk;
        work (h, mk);
        applyAnalysis (h, mk);
        return;
    }

    WeakReference<TakeManager> weak (this);
    pool.addJob ([work, weak, gen, this]
    {
        std::shared_ptr<std::vector<TakeHop>> h;
        std::shared_ptr<std::vector<TakeMark>> mk;
        work (h, mk);
        if (cancel.load())
            return;
        MessageManager::callAsync ([weak, gen, h, mk]
        {
            if (auto* self = weak.get())
                if (gen == self->generation)
                    self->applyAnalysis (h, mk);
        });
    });
}

void TakeManager::applyAnalysis (std::shared_ptr<std::vector<TakeHop>> h, std::shared_ptr<std::vector<TakeMark>> mk)
{
    hop = hopForRate (takeRate);
    analysisHops = h;
    hops = h;
    marks = mk;
    meta = std::make_shared<const std::vector<TakeMeta>> (buildMeta (blockLog, h->size(), hop, takeRate));
    analysing.store (false);
    progress.store (1.0f);
    regenerate (true);
}

GenerateSettings TakeManager::currentSettings() const
{
    GenerateSettings gs;
    gs.key = (int) proc.apvts.getRawParameterValue ("key")->load();
    gs.scale = (int) proc.apvts.getRawParameterValue ("scale")->load();
    gs.chordSource = (int) proc.apvts.getRawParameterValue ("chordSource")->load();
    gs.harmonize = proc.apvts.getRawParameterValue ("harmonize")->load();
    gs.sections = proc.getAllSections();
    return gs;
}

uint64_t TakeManager::hashSettings (const GenerateSettings& gs) const
{
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h] (int64_t v) { h ^= (uint64_t) v; h *= 1099511628211ull; };
    mix (gs.key); mix (gs.scale); mix (gs.chordSource);
    mix (gs.harmonize < 0.34f ? 0 : (gs.harmonize > 0.66f ? 2 : 1));
    for (const auto& s : gs.sections)
    {
        mix (s.bars); mix (s.startBar);
        for (int c : s.chords) mix (c);
        for (const auto& v : s.voices) { mix (v.on ? 1 : 0); mix (v.part); }
    }
    return h;
}

void TakeManager::regenerate (bool force)
{
    if (analysisHops == nullptr || meta == nullptr)
        return;
    const auto gs = currentSettings();
    const auto h = hashSettings (gs);
    if (! force && h == lastHash)
        return;
    lastHash = h;
    source = segmentNotes (*analysisHops, *meta, hop, takeRate, gs);
    auto withDrift = std::make_shared<std::vector<TakeHop>> (*analysisHops);
    computeNoteDrift (*withDrift, source, hop, takeRate);
    hops = withDrift;
    generateNotes (tracks, source, gs);
    publish();
}

void TakeManager::publish()
{
    std::shared_ptr<RenderModel> m;
    if (hasTake() && hops != nullptr)
    {
        m = std::make_shared<RenderModel>();
        m->sampleRate = takeRate;
        m->hop = hop;
        m->audio = audio;
        m->hops = hops;
        m->meta = meta;
        m->marks = marks;
        m->notes = tracks;
        m->start = rangeStart;
        m->end = rangeEnd;
        m->version = version + 1;
    }
    ++version;
    const SpinLock::ScopedLockType l (modelLock);
    if (model != nullptr)
        retired.push_back (model);
    model = m;
}

void TakeManager::timerCallback()
{
    drainFifo();

    if (armed.load() && received && ! proc.hostPlaying.load())
    {
        armed.store (false);
        drainFifo();
        finishTransfer();
    }

    if (! analysing.load())
        regenerate (false);

    if (dirty)
    {
        dirty = false;
        publish();
    }

    const SpinLock::ScopedLockType l (modelLock);
    retired.erase (std::remove_if (retired.begin(), retired.end(),
                                   [] (const std::shared_ptr<const RenderModel>& r) { return r.use_count() <= 1; }),
                   retired.end());
}

String TakeManager::statusText() const
{
    if (exporting.load())
        return "Exporting stems " + String (roundToInt (progress.load() * 100.0f)) + " %";
    if (armed.load())
        return received ? "TRANSFERRING  " + timeString ((double) (rangeEnd - rangeStart) / takeRate) + "  -  stop the DAW when done"
                        : "TRANSFER ARMED  -  start playback in the DAW";
    if (analysing.load())
        return "Analysing the vocal " + String (roundToInt (progress.load() * 100.0f)) + " %";
    if (filesMissing)
        return "Take files not found - press TRANSFER again";
    if (hasTake())
        return "Take " + timeString ((double) rangeStart / takeRate) + " - " + timeString ((double) rangeEnd / takeRate)
               + "   " + String ((int) source.size()) + " notes";
    return "No vocal yet - press TRANSFER and play your vocal in the DAW";
}

//==============================================================================
void TakeManager::beginEdit()
{
    undoStack.push_back (tracks);
    while (undoStack.size() > 100)
        undoStack.pop_front();
    redoStack.clear();
}

void TakeManager::setTrackNotes (int track, std::vector<ChoirNote> notes)
{
    tracks[(size_t) jlimit (0, kNumTracks - 1, track)] = std::move (notes);
    dirty = true;
}

void TakeManager::commit()
{
    dirty = false;
    publish();
}

void TakeManager::undo()
{
    if (undoStack.empty()) return;
    redoStack.push_back (tracks);
    tracks = undoStack.back();
    undoStack.pop_back();
    publish();
}

void TakeManager::redo()
{
    if (redoStack.empty()) return;
    undoStack.push_back (tracks);
    tracks = redoStack.back();
    redoStack.pop_back();
    publish();
}

void TakeManager::resetNotes (int track, const std::vector<int>& indices)
{
    beginEdit();
    auto& notes = tracks[(size_t) jlimit (0, kNumTracks - 1, track)];
    std::vector<ChoirNote> kept;
    for (int i = 0; i < (int) notes.size(); ++i)
        if (std::find (indices.begin(), indices.end(), i) == indices.end())
            kept.push_back (notes[(size_t) i]);
    notes = kept;
    regenerate (true);
}

void TakeManager::resetTrack (int track)
{
    beginEdit();
    auto& notes = tracks[(size_t) jlimit (0, kNumTracks - 1, track)];
    notes.erase (std::remove_if (notes.begin(), notes.end(), [] (const ChoirNote& n) { return n.edited; }), notes.end());
    regenerate (true);
}

void TakeManager::resetAll()
{
    beginEdit();
    for (auto& t : tracks)
        t.erase (std::remove_if (t.begin(), t.end(), [] (const ChoirNote& n) { return n.edited; }), t.end());
    regenerate (true);
}

void TakeManager::clearTake()
{
    ++generation;
    cancel.store (true);
    armed.store (false);
    audio.reset();
    writing.reset();
    blockLog.clear();
    analysisHops.reset();
    hops.reset();
    marks.reset();
    meta.reset();
    source.clear();
    for (auto& t : tracks) t.clear();
    undoStack.clear();
    redoStack.clear();
    takeId.clear();
    rangeStart = rangeEnd = 0;
    received = false;
    filesMissing = false;
    analysing.store (false);
    publish();
}

void TakeManager::setSectionForRange (int64_t from, int64_t to, int section)
{
    for (auto& [t, b] : blockLog)
        if (t + b.numSamples > from && t < to)
            b.section = jlimit (0, kNumSections - 1, section);
    if (analysisHops != nullptr)
        meta = std::make_shared<const std::vector<TakeMeta>> (buildMeta (blockLog, analysisHops->size(), hop, takeRate));
    regenerate (true);
    writeTakeFiles();
}

//==============================================================================
void TakeManager::exportStems()
{
    auto m = getModel();
    if (m == nullptr || exporting.load())
        return;

    exporting.store (true);
    progress.store (0.0f);
    const auto sections = proc.getAllSections();
    GlobalParams gp = proc.makeGlobalParams();
    gp.sourceOn = false;
    gp.sourceSolo = false;
    gp.choirGain = 1.0f;

    StringArray names;
    for (int v = 0; v < kNumVoices; ++v)
    {
        int singer = sections[0].voices[(size_t) v].singer;
        if (! m->notes[(size_t) v].empty())
            singer = sections[(size_t) jlimit (0, kNumSections - 1, m->metaAt (m->notes[(size_t) v].front().start).section)].voices[(size_t) v].singer;
        names.add ("Voice " + String (v + 1) + " - " + singerInfo (singer).name);
    }

    const auto dir = File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Mateo Choir")
                         .getChildFile ("Exports").getChildFile (Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S"));
    const bool sync = synchronous;

    auto work = [m, sections, gp, names, dir, this]() -> std::pair<Array<File>, String>
    {
        if (! dir.createDirectory())
            return { {}, "Could not create " + dir.getFullPathName() };

        const double sr = m->sampleRate;
        TakePlayer player;
        player.prepare (sr);
        WavAudioFormat wav;
        Array<File> files;
        std::vector<std::unique_ptr<AudioFormatWriter>> writers;

        auto open = [&] (const String& name, int channels) -> AudioFormatWriter*
        {
            auto f = dir.getChildFile (name + ".wav");
            auto stream = f.createOutputStream();
            if (stream == nullptr) return nullptr;
            auto* w = wav.createWriterFor (stream.get(), sr, (unsigned int) channels, 24, {}, 0);
            if (w == nullptr) return nullptr;
            stream.release();
            files.add (f);
            writers.emplace_back (w);
            return w;
        };

        std::array<AudioFormatWriter*, kNumTracks> stemWriters {};
        for (int v = 0; v < kNumVoices; ++v)
        {
            bool any = false;
            for (auto& n : m->notes[(size_t) v]) any = any || ! n.muted;
            if (any) stemWriters[(size_t) v] = open (names[v], 1);
        }
        stemWriters[(size_t) kSourceTrack] = open ("Lead vocal - tuned", 1);
        auto* mixWriter = open ("Choir mix", 2);

        const int64_t total = m->end + (int64_t) (2.5 * sr);
        const int block = 512;
        std::vector<float> dry ((size_t) block), mixL ((size_t) block), mixR ((size_t) block);
        std::array<std::vector<float>, kNumTracks> stemBufs;
        std::array<float*, kNumTracks> stemPtrs {};
        for (int t = 0; t < kNumTracks; ++t) { stemBufs[(size_t) t].assign ((size_t) block, 0.0f); stemPtrs[(size_t) t] = stemBufs[(size_t) t].data(); }
        const auto& a = *m->audio;

        for (int64_t pos = 0; pos < total; pos += block)
        {
            if (cancel.load()) return { {}, "Export cancelled" };
            const int n = (int) jmin ((int64_t) block, total - pos);
            for (int i = 0; i < n; ++i)
            {
                const int64_t idx = pos + i;
                dry[(size_t) i] = idx < (int64_t) a.size() ? a[(size_t) idx] : 0.0f;
            }
            player.process (*m, pos, n, dry.data(), dry.data(), mixL.data(), mixR.data(), gp, sections,
                            true, nullptr, stemPtrs.data(), true);
            for (int t = 0; t < kNumTracks; ++t)
                if (auto* w = stemWriters[(size_t) t])
                {
                    const float* ch[] = { stemPtrs[(size_t) t] };
                    w->writeFromFloatArrays (ch, 1, n);
                }
            if (mixWriter != nullptr)
            {
                const float* ch[] = { mixL.data(), mixR.data() };
                mixWriter->writeFromFloatArrays (ch, 2, n);
            }
            if ((pos / block) % 64 == 0)
                progress.store ((float) pos / (float) total);
        }
        writers.clear();
        return { files, "Stems saved to " + dir.getFullPathName() + "  -  drop them at the very start of the project (0:00)" };
    };

    if (sync)
    {
        auto [files, msg] = work();
        lastExport = files;
        lastExportMessage = msg;
        exporting.store (false);
        return;
    }

    WeakReference<TakeManager> weak (this);
    pool.addJob ([work, weak]
    {
        auto result = work();
        MessageManager::callAsync ([weak, result]
        {
            if (auto* self = weak.get())
            {
                self->lastExport = result.first;
                self->lastExportMessage = result.second;
                self->exporting.store (false);
                if (! result.first.isEmpty())
                    result.first.getFirst().revealToUser();
            }
        });
    });
}

//==============================================================================
void TakeManager::writeTakeFiles()
{
    if (! hasTake() || takeId.isEmpty())
        return;
    std::shared_ptr<const std::vector<float>> a = audio;
    const auto log = blockLog;
    const double rate = takeRate;
    const auto id = takeId;
    const int64_t rs = rangeStart, re = rangeEnd;

    auto work = [a, log, rate, id, rs, re]
    {
        const auto dir = takeDirectory();
        dir.createDirectory();

        const auto audioFile = dir.getChildFile (id + ".flac");
        audioFile.deleteFile();
        if (auto stream = audioFile.createOutputStream())
        {
            FlacAudioFormat flac;
            if (auto* w = flac.createWriterFor (stream.get(), rate, 1, 24, {}, 5))
            {
                stream.release();
                std::unique_ptr<AudioFormatWriter> writer (w);
                const int block = 8192;
                std::vector<float> tmp ((size_t) block);
                for (size_t pos = 0; pos < a->size(); pos += (size_t) block)
                {
                    const int n = (int) jmin ((size_t) block, a->size() - pos);
                    for (int i = 0; i < n; ++i) tmp[(size_t) i] = jlimit (-1.0f, 1.0f, (*a)[pos + (size_t) i]);
                    const float* ch[] = { tmp.data() };
                    writer->writeFromFloatArrays (ch, 1, n);
                }
            }
        }

        const auto metaFile = dir.getChildFile (id + ".meta");
        metaFile.deleteFile();
        if (auto out = metaFile.createOutputStream())
        {
            out->writeInt (1);
            out->writeInt64 ((int64) a->size());
            out->writeInt64 (rs);
            out->writeInt64 (re);
            out->writeInt ((int) log.size());
            for (const auto& [t, b] : log)
            {
                out->writeInt64 (t);
                out->writeInt (b.numSamples);
                out->writeDouble (b.ppq);
                out->writeDouble (b.bpm);
                out->writeDouble (b.beatsPerBar);
                out->writeBool (b.hasPpq);
                out->writeInt (b.section);
                out->writeInt (b.midiMask);
            }
        }
    };

    if (synchronous) work();
    else pool.addJob (work);
}

void TakeManager::readTakeFiles()
{
    const auto id = takeId;
    WeakReference<TakeManager> weak (this);

    auto work = [id]() -> std::tuple<std::shared_ptr<std::vector<float>>, std::map<int64_t, BlockInfo>, double, int64_t, int64_t>
    {
        const auto dir = takeDirectory();
        std::shared_ptr<std::vector<float>> a;
        std::map<int64_t, BlockInfo> log;
        double rate = 0;
        int64_t rs = 0, re = 0;

        FlacAudioFormat flac;
        if (auto in = dir.getChildFile (id + ".flac").createInputStream())
        {
            if (auto* r = flac.createReaderFor (in.get(), true))
            {
                in.release();
                std::unique_ptr<AudioFormatReader> reader (r);
                rate = reader->sampleRate;
                a = std::make_shared<std::vector<float>> ((size_t) reader->lengthInSamples, 0.0f);
                const int block = 65536;
                AudioBuffer<float> buf (1, block);
                for (int64 pos = 0; pos < reader->lengthInSamples; pos += block)
                {
                    const int n = (int) jmin ((int64) block, reader->lengthInSamples - pos);
                    reader->read (&buf, 0, n, pos, true, false);
                    std::copy (buf.getReadPointer (0), buf.getReadPointer (0) + n, a->begin() + (std::ptrdiff_t) pos);
                }
            }
        }
        if (auto in = dir.getChildFile (id + ".meta").createInputStream())
        {
            if (in->readInt() == 1)
            {
                const auto len = in->readInt64();
                rs = in->readInt64();
                re = in->readInt64();
                const int count = in->readInt();
                for (int i = 0; i < count && ! in->isExhausted(); ++i)
                {
                    const int64_t t = in->readInt64();
                    BlockInfo b;
                    b.numSamples = in->readInt();
                    b.ppq = in->readDouble();
                    b.bpm = in->readDouble();
                    b.beatsPerBar = in->readDouble();
                    b.hasPpq = in->readBool();
                    b.section = in->readInt();
                    b.midiMask = in->readInt();
                    log[t] = b;
                }
                if (a != nullptr && (int64_t) a->size() < len)
                    a->resize ((size_t) len, 0.0f);
            }
        }
        return { a, log, rate, rs, re };
    };

    auto apply = [weak, id] (std::tuple<std::shared_ptr<std::vector<float>>, std::map<int64_t, BlockInfo>, double, int64_t, int64_t> r)
    {
        auto* self = weak.get();
        if (self == nullptr || self->takeId != id)
            return;
        auto& [a, log, rate, rs, re] = r;
        if (a == nullptr || rate <= 0)
        {
            self->filesMissing = true;
            return;
        }
        self->audio = a;
        self->blockLog = log;
        self->takeRate = rate;
        self->hop = hopForRate (rate);
        self->rangeStart = rs;
        self->rangeEnd = re;
        self->startAnalysis();
    };

    if (synchronous) { apply (work()); return; }
    pool.addJob ([work, apply]
    {
        auto r = work();
        MessageManager::callAsync ([apply, r] { apply (r); });
    });
}

void TakeManager::saveState (XmlElement& parent) const
{
    if (takeId.isEmpty())
        return;
    auto* e = parent.createNewChildElement ("Take");
    e->setAttribute ("id", takeId);
    e->setAttribute ("rate", takeRate);
    for (int t = 0; t < kNumTracks; ++t)
    {
        StringArray items;
        for (const auto& n : tracks[(size_t) t])
        {
            if (! n.edited) continue;
            items.add (String (n.start) + "," + String (n.end) + "," + String (n.srcStart) + "," + String (n.srcEnd) + ","
                       + String (n.pitch, 4) + "," + String (n.centre, 4) + "," + String (n.modulation, 3) + ","
                       + String (n.drift, 3) + "," + String (n.formant, 3) + "," + String (n.gainDb, 2) + ","
                       + String (n.muted ? 1 : 0));
        }
        if (! items.isEmpty())
        {
            auto* te = e->createNewChildElement ("Track");
            te->setAttribute ("index", t);
            te->setAttribute ("notes", items.joinIntoString (";"));
        }
    }
}

void TakeManager::loadState (const XmlElement& parent)
{
    auto* e = parent.getChildByName ("Take");
    if (e == nullptr)
        return;
    clearTake();
    takeId = e->getStringAttribute ("id");
    takeRate = e->getDoubleAttribute ("rate", 44100.0);
    hop = hopForRate (takeRate);
    for (auto* te : e->getChildWithTagNameIterator ("Track"))
    {
        const int t = te->getIntAttribute ("index", -1);
        if (t < 0 || t >= kNumTracks) continue;
        for (auto& item : StringArray::fromTokens (te->getStringAttribute ("notes"), ";", ""))
        {
            auto v = StringArray::fromTokens (item, ",", "");
            if (v.size() < 11) continue;
            ChoirNote n;
            n.start = v[0].getLargeIntValue(); n.end = v[1].getLargeIntValue();
            n.srcStart = v[2].getLargeIntValue(); n.srcEnd = v[3].getLargeIntValue();
            n.pitch = v[4].getFloatValue(); n.centre = v[5].getFloatValue();
            n.modulation = v[6].getFloatValue(); n.drift = v[7].getFloatValue();
            n.formant = v[8].getFloatValue(); n.gainDb = v[9].getFloatValue();
            n.muted = v[10].getIntValue() != 0;
            n.edited = true;
            tracks[(size_t) t].push_back (n);
        }
    }
    if (takeId.isNotEmpty())
        readTakeFiles();
}

} // namespace mateo
