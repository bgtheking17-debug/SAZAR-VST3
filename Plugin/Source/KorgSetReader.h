#pragma once

#include <JuceHeader.h>
#include <vector>

namespace sazar
{
namespace korg
{

enum class KorgFileType
{
    PCG,
    PCM,
    MultiSample,
    Style,
    Unknown
};

struct KorgFileEntry
{
    juce::File file;
    juce::String name;
    juce::String extension;
    KorgFileType type = KorgFileType::Unknown;
    int64_t fileSize = 0;
};

struct KorgSetScanResult
{
    bool success = false;
    juce::String error;
    juce::File setFolder;
    std::vector<KorgFileEntry> files;

    int pcgCount = 0;
    int pcmCount = 0;
    int multiSampleCount = 0;
    int styleCount = 0;
};

class KorgSetReader
{
public:

    static KorgSetScanResult Scan(const juce::File& folder)
    {
        KorgSetScanResult result;
        result.setFolder = folder;

        if (!folder.exists() || !folder.isDirectory())
        {
            result.error = "Invalid KORG SET folder.";
            return result;
        }

        scanDirectory(folder, result);

        result.success = true;
        return result;
    }

private:

    static KorgFileType detectType(const juce::String& extension)
    {
        const auto ext = extension.toLowerCase();

        if (ext == "pcg")
            return KorgFileType::PCG;

        if (ext == "pcm")
            return KorgFileType::PCM;

        if (ext == "ms" || ext == "multisample")
            return KorgFileType::MultiSample;

        if (ext == "sty" || ext == "style")
            return KorgFileType::Style;

        return KorgFileType::Unknown;
    }

    static void scanDirectory(
        const juce::File& directory,
        KorgSetScanResult& result)
    {
        juce::Array<juce::File> children;

        directory.findChildFiles(
            children,
            juce::File::findFilesAndDirectories,
            false
        );

        for (const auto& child : children)
        {
            if (child.isDirectory())
            {
                scanDirectory(child, result);
                continue;
            }

            const auto extension = child.getFileExtension()
                                       .fromFirstOccurrenceOf(".", false, false);

            KorgFileEntry entry;
            entry.file = child;
            entry.name = child.getFileName();
            entry.extension = extension;
            entry.type = detectType(extension);
            entry.fileSize = child.getSize();

            switch (entry.type)
            {
                case KorgFileType::PCG:
                    ++result.pcgCount;
                    break;

                case KorgFileType::PCM:
                    ++result.pcmCount;
                    break;

                case KorgFileType::MultiSample:
                    ++result.multiSampleCount;
                    break;

                case KorgFileType::Style:
                    ++result.styleCount;
                    break;

                default:
                    break;
            }

            result.files.push_back(std::move(entry));
        }
    }
};

}
}
