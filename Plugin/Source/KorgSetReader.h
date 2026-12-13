#pragma once

#include <JuceHeader.h>

#include <vector>
#include <string>
#include <cstdint>
#include <utility>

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
    juce::String relativePath;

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
    int unknownCount = 0;

    int totalFiles() const noexcept
    {
        return static_cast<int>(files.size());
    }
};

class KorgSetReader
{
public:

    static KorgSetScanResult Scan(const juce::File& folder)
    {
        KorgSetScanResult result;

        result.setFolder = folder;

        if (!folder.exists())
        {
            result.error = "KORG SET folder does not exist.";
            return result;
        }

        if (!folder.isDirectory())
        {
            result.error = "Selected path is not a directory.";
            return result;
        }

        scanDirectory(folder, folder, result);

        if (result.files.empty())
        {
            result.error = "No files were found in the selected folder.";
            return result;
        }

        result.success = true;

        return result;
    }

private:

    static juce::String normalizeName(const juce::String& value)
    {
        return value.trim().toUpperCase();
    }

    static KorgFileType detectType(
        const juce::String& extension,
        const juce::String& relativePath)
    {
        const juce::String ext = normalizeName(extension);
        const juce::String path = normalizeName(relativePath);

        // Explicit file extensions.

        if (ext == "PCG")
            return KorgFileType::PCG;

        if (ext == "PCM")
            return KorgFileType::PCM;

        if (ext == "MS" || ext == "MULTISAMPLE")
            return KorgFileType::MultiSample;

        if (ext == "STY" || ext == "STYLE")
            return KorgFileType::Style;

        // KORG SET directory structure.
        // Many KORG files do not have conventional extensions.

        if (path.contains("MULTISMP")
            || path.contains("MULTISAMPLE"))
        {
            return KorgFileType::MultiSample;
        }

        if (path.contains("PCM"))
        {
            return KorgFileType::PCM;
        }

        if (path.contains("STYLE"))
        {
            return KorgFileType::Style;
        }

        if (path.contains("SOUND")
            || path.contains("GLOBAL"))
        {
            return KorgFileType::PCG;
        }

        return KorgFileType::Unknown;
    }

    static void scanDirectory(
        const juce::File& rootFolder,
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
                scanDirectory(rootFolder, child, result);
                continue;
            }

            if (!child.existsAsFile())
                continue;

            KorgFileEntry entry;

            entry.file = child;
            entry.name = child.getFileName();

            entry.extension = child.getFileExtension()
                                  .fromFirstOccurrenceOf(".", false, false);

            entry.relativePath = child.getRelativePathFrom(rootFolder);

            entry.fileSize = child.getSize();

            entry.type = detectType(
                entry.extension,
                entry.relativePath
            );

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
                    ++result.unknownCount;
                    break;
            }

            result.files.push_back(std::move(entry));
        }
    }
};

}
}
