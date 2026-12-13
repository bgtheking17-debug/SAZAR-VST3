#pragma once

#include <juce_core/juce_core.h>

#include <cstdint>
#include <vector>
#include <string>
#include <memory>
#include <algorithm>

namespace sazar
{
namespace korg
{

struct KorgBinaryChunk
{
    juce::String id;
    uint32_t size = 0;
    int64_t dataOffset = 0;
};

struct KorgMultiSampleReadResult
{
    bool success = false;
    juce::String error;

    juce::String fileName;

    int64_t fileSize = 0;

    std::vector<KorgBinaryChunk> chunks;

    int getChunkCount() const
    {
        return static_cast<int>(chunks.size());
    }
};

class KorgMultiSampleReader
{
public:

    static KorgMultiSampleReadResult Read(
        const juce::File& file)
    {
        KorgMultiSampleReadResult result;

        if (!file.existsAsFile())
        {
            result.error = "MultiSample file does not exist.";
            return result;
        }

        result.fileName = file.getFileName();
        result.fileSize = file.getSize();

        if (result.fileSize < 8)
        {
            result.error = "File is too small.";
            return result;
        }

        juce::FileInputStream stream(file);

        if (!stream.openedOk())
        {
            result.error = "Cannot open MultiSample file.";
            return result;
        }

        while (!stream.isExhausted())
        {
            const int64_t headerOffset = stream.getPosition();

            if (result.fileSize - headerOffset < 8)
                break;

            char idBytes[4] = {};

            if (stream.read(idBytes, 4) != 4)
                break;

            const uint32_t chunkSize =
                readBigEndian32(stream);

            const int64_t dataOffset =
                stream.getPosition();

            if (chunkSize >
                static_cast<uint64_t>(
                    result.fileSize - dataOffset))
            {
                result.error =
                    "Chunk size exceeds file boundaries.";

                return result;
            }

            KorgBinaryChunk chunk;

            chunk.id = juce::String::fromUTF8(
                idBytes, 4);

            chunk.size = chunkSize;
            chunk.dataOffset = dataOffset;

            result.chunks.push_back(chunk);

            if (!stream.setPosition(
                dataOffset + chunkSize))
            {
                result.error =
                    "Cannot seek to next chunk.";

                return result;
            }
        }

        result.success = !result.chunks.empty();

        if (!result.success)
            result.error = "No readable chunks found.";

        return result;
    }

private:

    static uint32_t readBigEndian32(
        juce::InputStream& stream)
    {
        const uint32_t b0 =
            static_cast<uint8_t>(stream.readByte());

        const uint32_t b1 =
            static_cast<uint8_t>(stream.readByte());

        const uint32_t b2 =
            static_cast<uint8_t>(stream.readByte());

        const uint32_t b3 =
            static_cast<uint8_t>(stream.readByte());

        return (b0 << 24)
             | (b1 << 16)
             | (b2 << 8)
             | b3;
    }
};

}
}
