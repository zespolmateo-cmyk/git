#include "FaceStore.h"
#include "MateoChoirData.h"

namespace mateo::ui
{
using namespace juce;

FaceStore::FaceStore()
{
    for (auto& b : busy)
        b.store (false);

    for (int s = 0; s < kNumSingers; ++s)
    {
        Image img;
        const auto f = cacheFile (s);
        if (f.existsAsFile())
            img = ImageFileFormat::loadFrom (f);
        if (! img.isValid())
            img = embedded (s);
        if (img.isValid())
            images[(size_t) s] = squareCrop (img, 256);
    }
}

FaceStore::~FaceStore()
{
    pool.removeAllJobs (true, 6000);
}

File FaceStore::faceDirectory()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory)
               .getChildFile ("Mateo").getChildFile ("Mateo Choir").getChildFile ("Faces");
}

File FaceStore::cacheFile (int singer)
{
    return faceDirectory().getChildFile ("face_" + String (singer) + ".jpg");
}

Image FaceStore::embedded (int singer) const
{
    int size = 0;
    for (auto ext : { "_jpg", "_png" })
    {
        const String name = "face_" + String (singer) + ext;
        if (auto* data = MateoChoirData::getNamedResource (name.toRawUTF8(), size))
            if (auto img = ImageFileFormat::loadFrom (data, (size_t) size); img.isValid())
                return img;
    }
    return {};
}

Image FaceStore::squareCrop (const Image& src, int size)
{
    if (! src.isValid())
        return {};
    const int side = jmin (src.getWidth(), src.getHeight());
    const int sx = (src.getWidth() - side) / 2;
    const int sy = jmax (0, (src.getHeight() - side) / 3);   // keep faces a bit higher
    Image out (Image::ARGB, size, size, true);
    Graphics g (out);
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    g.drawImage (src, 0, 0, size, size, sx, sy, side, side);
    return out;
}

Image FaceStore::get (int singer) const          { return images[(size_t) jlimit (0, kNumSingers - 1, singer)]; }
bool FaceStore::isBusy (int singer) const        { return busy[(size_t) jlimit (0, kNumSingers - 1, singer)].load(); }
bool FaceStore::lastFailed (int singer) const    { return failed[(size_t) jlimit (0, kNumSingers - 1, singer)]; }

void FaceStore::install (int singer, Image image)
{
    images[(size_t) singer] = std::move (image);
    sendChangeMessage();
}

void FaceStore::requestRandom (int singer)
{
   #if MATEO_SNAPSHOT
    ignoreUnused (singer);
   #else
    singer = jlimit (0, kNumSingers - 1, singer);
    if (busy[(size_t) singer].exchange (true))
        return;
    failed[(size_t) singer] = false;
    sendChangeMessage();

    const bool female = singerInfo (singer).female;
    WeakReference<FaceStore> weak (this);

    pool.addJob ([weak, singer, female]
    {
        const String gender = female ? "female" : "male";
        const StringArray urls {
            "https://fakeface.rest/face/view?gender=" + gender + "&minimum_age=20&maximum_age=45",
            "https://thispersondoesnotexist.com/"
        };

        Image result;
        MemoryBlock bytes;
        for (const auto& u : urls)
        {
            int status = 0;
            auto options = URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                               .withConnectionTimeoutMs (5000)
                               .withNumRedirectsToFollow (5)
                               .withStatusCode (&status)
                               .withExtraHeaders ("User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) MateoChoir/1.0\r\n"
                                                  "Accept: image/jpeg,image/png,image/*\r\n");
            if (auto stream = URL (u).createInputStream (options))
            {
                bytes.reset();
                stream->readIntoMemoryBlock (bytes, 6 * 1024 * 1024);
                if ((status == 0 || status == 200) && bytes.getSize() > 4000)
                {
                    auto img = ImageFileFormat::loadFrom (bytes.getData(), bytes.getSize());
                    if (img.isValid() && img.getWidth() >= 128 && img.getHeight() >= 128)
                    {
                        result = squareCrop (img, 256);
                        break;
                    }
                }
            }
            if (auto* job = ThreadPoolJob::getCurrentThreadPoolJob(); job != nullptr && job->shouldExit())
                return;
        }

        if (result.isValid())
        {
            const auto file = cacheFile (singer);
            file.getParentDirectory().createDirectory();
            if (auto out = file.createOutputStream())
            {
                out->setPosition (0);
                out->truncate();
                JPEGImageFormat jpeg;
                jpeg.setQuality (0.9f);
                jpeg.writeImageToStream (result, *out);
            }
        }

        MessageManager::callAsync ([weak, singer, result]
        {
            if (auto* self = weak.get())
            {
                self->busy[(size_t) singer].store (false);
                if (result.isValid())
                    self->install (singer, result);
                else
                {
                    self->failed[(size_t) singer] = true;
                    self->sendChangeMessage();
                }
            }
        });
    });
   #endif
}

void FaceStore::loadFile (int singer, const File& file)
{
    singer = jlimit (0, kNumSingers - 1, singer);
    auto img = squareCrop (ImageFileFormat::loadFrom (file), 256);
    if (! img.isValid())
        return;

    const auto dest = cacheFile (singer);
    dest.getParentDirectory().createDirectory();
    if (auto out = dest.createOutputStream())
    {
        out->setPosition (0);
        out->truncate();
        JPEGImageFormat jpeg;
        jpeg.setQuality (0.92f);
        jpeg.writeImageToStream (img, *out);
    }
    install (singer, img);
}

void FaceStore::resetToOriginal (int singer)
{
    singer = jlimit (0, kNumSingers - 1, singer);
    cacheFile (singer).deleteFile();
    auto img = embedded (singer);
    if (img.isValid())
        install (singer, squareCrop (img, 256));
    else
        requestRandom (singer);
}

void FaceStore::fetchMissing()
{
    if (fetchedMissing)
        return;
    fetchedMissing = true;
    for (int s = 0; s < kNumSingers; ++s)
        if (! images[(size_t) s].isValid())
            requestRandom (s);
}

} // namespace mateo::ui
