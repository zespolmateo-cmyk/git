#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "ChoirEngine.h"

namespace mateo::ui
{
/** Singer photos. Order of lookup for each singer:
    1. a photo the user downloaded or loaded (saved in %APPDATA%/Mateo/Mateo Choir/Faces)
    2. a photo embedded at build time (Resources/faces/face_N.jpg, downloaded by the GitHub build)
    3. a random AI-generated face downloaded on first use (fakeface.rest / thispersondoesnotexist.com)
    4. a drawn silhouette while nothing is available. */
class FaceStore : public juce::ChangeBroadcaster
{
public:
    FaceStore();
    ~FaceStore() override;

    juce::Image get (int singer) const;
    bool isBusy (int singer) const;
    bool lastFailed (int singer) const;

    void requestRandom (int singer);
    void loadFile (int singer, const juce::File& file);
    void resetToOriginal (int singer);
    void fetchMissing();

    static juce::File faceDirectory();
    static juce::File cacheFile (int singer);

private:
    void install (int singer, juce::Image image);
    static juce::Image squareCrop (const juce::Image& src, int size);
    juce::Image embedded (int singer) const;

    std::array<juce::Image, kNumSingers> images;
    std::array<std::atomic<bool>, kNumSingers> busy;
    std::array<bool, kNumSingers> failed {};
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withNumberOfThreads (2).withThreadName ("MateoFaces") };
    bool fetchedMissing = false;

    JUCE_DECLARE_WEAK_REFERENCEABLE (FaceStore)
};

} // namespace mateo::ui
