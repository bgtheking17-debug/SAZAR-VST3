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

struct KorgKsfResult
{
    bool success = false;
    juce::String error;

    juce::String sampleName;

    int sampleRate = 0;
    int sampleCount = 0;
    int sampleSize = 0;
    int channels = 0;

    int loopStart = 0;
    int loopEnd = 0;

    bool compressed = false;

    std::vector<float> samples;
};

class KorgKsfReader
{
public:

    static KorgKsfResult Read(const juce::File& file)
    {
        KorgKsfResult result;

        if (!file.existsAsFile())
        {
            result.error = "KSF file does not exist.";
            return result;
        }

        juce::FileInputStream stream(file);

        if (!stream.openedOk())
        {
            result.error = "Cannot open KSF file.";
            return result;
        }

        const int64_t fileSize = file.getSize();

        bool foundSMP = false;
        bool foundSMD = false;

        while (stream.getPosition() + 8 <= fileSize)
        {
            char id[5] = {};

            if (stream.read(id, 4) != 4)
                break;

            uint32_t chunkSize = 0;

            if (!readBE32(stream, chunkSize))
            {
                result.error = "Invalid chunk header.";
                return result;
            }

            const int64_t dataOffset = stream.getPosition();

            if (chunkSize > fileSize - dataOffset)
            {
                result.error = "Chunk exceeds file boundaries.";
                return result;
            }

            const juce::String chunkId =
                juce::String::fromUTF8(id, 4);

            if (chunkId == "SMP1")
            {
                if (chunkSize != 32)
                {
                    result.error = "Invalid SMP1 chunk.";
                    return result;
                }

                char name[17] = {};

                if (stream.read(name, 16) != 16)
                {
                    result.error = "Cannot read sample name.";
                    return result;
                }

                result.sampleName =
                    juce::String::fromUTF8(name, 16).trim();

                uint8_t defaultBank = 0;

                if (!readU8(stream, defaultBank))
                    return fail(result, "Invalid SMP1 bank.");

                uint32_t startAddress = 0;
                uint32_t secondStart = 0;
                uint32_t loopStart = 0;
                uint32_t loopEnd = 0;

                if (!readBE24(stream, startAddress) ||
                    !readBE32(stream, secondStart) ||
                    !readBE32(stream, loopStart) ||
                    !readBE32(stream, loopEnd))
                {
                    return fail(result, "Invalid SMP1 parameters.");
                }

                result.loopStart = static_cast<int>(loopStart);
                result.loopEnd = static_cast<int>(loopEnd);

                foundSMP = true;
            }
            else if (chunkId == "SMD1")
            {
                if (chunkSize < 12)
                    return fail(result, "Invalid SMD1 chunk.");

                uint32_t sampleRate = 0;
                uint8_t attributes = 0;
                uint8_t loopTune = 0;
                uint8_t channels = 0;
                uint8_t sampleSize = 0;
                uint32_t sampleCount = 0;

                if (!readBE32(stream, sampleRate) ||
                    !readU8(stream, attributes) ||
                    !readU8(stream, loopTune) ||
                    !readU8(stream, channels) ||
                    !readU8(stream, sampleSize) ||
                    !readBE32(stream, sampleCount))
                {
                    return fail(result, "Cannot read SMD1 parameters.");
                }

                result.sampleRate = static_cast<int>(sampleRate);
                result.sampleCount = static_cast<int>(sampleCount);
                result.channels = channels;
                result.sampleSize = sampleSize;

                result.compressed =
                    (attributes & 0x10) != 0;

                if (result.compressed)
                    return fail(result,
                        "Compressed KSF samples are not supported yet.");

                if (channels != 1)
                    return fail(result,
                        "Only mono KSF samples are supported.");

                if (sampleRate == 0 || sampleCount == 0)
                    return fail(result, "Invalid sample dimensions.");

                if (sampleSize != 8 && sampleSize != 16)
                    return fail(result, "Unsupported sample bit depth.");

                const uint64_t bytesPerSample =
                    sampleSize / 8;

                const uint64_t expectedBytes =
                    static_cast<uint64_t>(sampleCount) *
                    bytesPerSample;

                if (expectedBytes != chunkSize - 12)
                    return fail(result, "SMD1 sample data size mismatch.");

                if (expectedBytes >
                    static_cast<uint64_t>(stream.getTotalLength() -
                                          stream.getPosition()))
                {
                    return fail(result, "Sample data exceeds file size.");
                }

                result.samples.resize(sampleCount);

                for (uint32_t i = 0; i < sampleCount; ++i)
                {
                    if (sampleSize == 16)
                    {
                        uint16_t raw = 0;

                        if (!readBE16(stream, raw))
                            return fail(result, "Cannot read PCM16 data.");

                        const int16_t signedValue =
                            static_cast<int16_t>(raw);

                        result.samples[i] =
                            static_cast<float>(signedValue) / 32768.0f;
                    }
                    else
                    {
                        uint8_t raw = 0;

                        if (!readU8(stream, raw))
                            return fail(result, "Cannot read PCM8 data.");

                        const int8_t signedValue =
                            static_cast<int8_t>(raw);

                        result.samples[i] =
                            static_cast<float>(signedValue) / 128.0f;
                    }
                }

                foundSMD = true;
            }

            if (!stream.setPosition(dataOffset + chunkSize))
                return fail(result, "Cannot seek to next chunk.");
        }

        if (!foundSMP)
            return fail(result, "SMP1 chunk not found.");

        if (!foundSMD)
            return fail(result, "SMD1 chunk not found.");

        result.loopStart = std::clamp(
            result.loopStart, 0, result.sampleCount);

        result.loopEnd = std::clamp(
            result.loopEnd, result.loopStart, result.sampleCount);

        result.success = true;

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

    static bool readBE16(
        juce::InputStream& stream,
        uint16_t& value)
    {
        uint8_t a = 0, b = 0;

        if (!readU8(stream, a) || !readU8(stream, b))
            return false;

        value = (static_cast<uint16_t>(a) << 8) | b;
        return true;
    }

    static bool readBE24(
        juce::InputStream& stream,
        uint32_t& value)
    {
        uint8_t a = 0, b = 0, c = 0;

        if (!readU8(stream, a) ||
            !readU8(stream, b) ||
            !readU8(stream, c))
            return false;

        value =
            (static_cast<uint32_t>(a) << 16) |
            (static_cast<uint32_t>(b) << 8) |
            c;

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
            d;

        return true;
    }

    static KorgKsfResult fail(
        KorgKsfResult result,
        const juce::String& message)
    {
        result.error = message;
        result.success = false;
        result.samples.clear();
        return result;
    }
};

}
}
