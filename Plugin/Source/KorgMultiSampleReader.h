#pragma once

#include <juce_core/juce_core.h>

#include <cstdint>
#include <vector>
#include <string>
#include <algorithm>

namespace sazar
{
namespace korg
{

struct KorgKmpZone
{
    int sampleIndex = -1;

    int originalKey = 60;
    int lowKey = 0;
    int highKey = 127;

    int tune = 0;
    int level = 0;

    std::string sampleFile;
};

struct KorgKmpData
{
    bool valid = false;

    std::string name;

    int sampleCount = 0;
    int attributes = 0;

    std::vector<KorgKmpZone> zones;

    std::string error;
};

class KorgMultiSampleReader
{
public:

    static KorgKmpData Read(const juce::File& file)
    {
        KorgKmpData result;

        if (!file.existsAsFile())
        {
            result.error = "KMP file does not exist.";
            return result;
        }

        juce::FileInputStream stream(file);

        if (!stream.openedOk())
        {
            result.error = "Cannot open KMP file.";
            return result;
        }

        const int64_t fileSize = file.getSize();

        if (fileSize < 26)
        {
            result.error = "KMP file is too small.";
            return result;
        }

        bool foundMSP = false;
        bool foundRLP = false;

        while (stream.getPosition() + 8 <= fileSize)
        {
            char id[5] = {};

            if (stream.read(id, 4) != 4)
                break;

            uint32_t chunkSize = 0;

            if (!readBE32(stream, chunkSize))
            {
                result.error = "Cannot read chunk size.";
                return result;
            }

            const int64_t dataOffset = stream.getPosition();

            if (chunkSize >
                static_cast<uint64_t>(fileSize - dataOffset))
            {
                result.error = "Invalid KMP chunk size.";
                return result;
            }

            const std::string chunkId(id, 4);

            if (chunkId == "MSP1")
            {
                if (chunkSize != 18)
                {
                    result.error = "Invalid MSP1 chunk.";
                    return result;
                }

                char name[17] = {};

                if (stream.read(name, 16) != 16)
                {
                    result.error = "Cannot read multisample name.";
                    return result;
                }

                result.name.assign(name, 16);

                while (!result.name.empty() &&
                       (result.name.back() == '\0' ||
                        result.name.back() == ' '))
                {
                    result.name.pop_back();
                }

                uint8_t count = 0;
                uint8_t attributes = 0;

                if (!readU8(stream, count) ||
                    !readU8(stream, attributes))
                {
                    result.error = "Invalid MSP1 parameters.";
                    return result;
                }

                result.sampleCount = count;
                result.attributes = attributes;

                foundMSP = true;
            }
            else if (chunkId == "RLP1")
            {
                if (!foundMSP)
                {
                    result.error = "RLP1 found before MSP1.";
                    return result;
                }

                if (chunkSize !=
                    static_cast<uint32_t>(
                        result.sampleCount * 18))
                {
                    result.error = "Invalid RLP1 chunk size.";
                    return result;
                }

                int previousTopKey = -1;

                for (int i = 0;
                     i < result.sampleCount;
                     ++i)
                {
                    KorgKmpZone zone;

                    uint8_t originalKey = 0;
                    uint8_t topKey = 0;
                    uint8_t tune = 0;
                    uint8_t level = 0;
                    uint8_t pan = 0;
                    uint8_t filter = 0;

                    if (!readU8(stream, originalKey) ||
                        !readU8(stream, topKey) ||
                        !readU8(stream, tune) ||
                        !readU8(stream, level) ||
                        !readU8(stream, pan) ||
                        !readU8(stream, filter))
                    {
                        result.error = "Cannot read KMP zone.";
                        return result;
                    }

                    char sampleName[13] = {};

                    if (stream.read(sampleName, 12) != 12)
                    {
                        result.error = "Cannot read KSF filename.";
                        return result;
                    }

                    zone.sampleIndex = i;

                    zone.originalKey =
                        originalKey & 0x7F;

                    zone.lowKey =
                        previousTopKey + 1;

                    zone.highKey =
                        std::clamp(
                            static_cast<int>(topKey),
                            0,
                            127
                        );

                    zone.tune =
                        static_cast<int8_t>(tune);

                    zone.level =
                        static_cast<int8_t>(level);

                    zone.sampleFile.assign(
                        sampleName,
                        12
                    );

                    while (!zone.sampleFile.empty() &&
                           (zone.sampleFile.back() == '\0' ||
                            zone.sampleFile.back() == ' '))
                    {
                        zone.sampleFile.pop_back();
                    }

                    if (zone.highKey < zone.lowKey)
                    {
                        result.error = "Invalid KMP key range.";
                        return result;
                    }

                    previousTopKey = zone.highKey;

                    result.zones.push_back(zone);
                }

                foundRLP = true;
            }

            if (!stream.setPosition(
                dataOffset + chunkSize))
            {
                result.error = "Cannot seek to next chunk.";
                return result;
            }
        }

        if (!foundMSP)
        {
            result.error = "MSP1 chunk not found.";
            return result;
        }

        if (!foundRLP)
        {
            result.error = "RLP1 chunk not found.";
            return result;
        }

        result.valid =
            result.sampleCount > 0 &&
            result.zones.size() ==
                static_cast<size_t>(result.sampleCount);

        if (!result.valid)
            result.error = "Invalid KMP multisample.";

        return result;
    }

private:

    static bool readU8(
        juce::InputStream& stream,
        uint8_t& value)
    {
        const int byte = stream.readByte();

        if (byte < 0)
            return false;

        value = static_cast<uint8_t>(byte);
        return true;
    }

    static bool readBE32(
        juce::InputStream& stream,
        uint32_t& value)
    {
        uint8_t a, b, c, d;

        if (!readU8(stream, a) ||
            !readU8(stream, b) ||
            !readU8(stream, c) ||
            !readU8(stream, d))
            return false;

        value =
            (static_cast<uint32_t>(a) << 24) |
            (static_cast<uint32_t>(b) << 16) |
            (static_cast<uint32_t>(c) << 8) |
            static_cast<uint32_t>(d);

        return true;
    }
};

}
}
