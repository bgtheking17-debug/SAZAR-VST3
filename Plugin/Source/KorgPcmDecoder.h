#pragma once

#include <cstdint>
#include <vector>
#include <string>
#include <limits>
#include <algorithm>

namespace sazar
{
namespace korg
{

enum class PCMFormat
{
    LinearPCM16BE = 16,
    Compressed = 128
};

struct PCMDecodeResult
{
    bool success = false;
    std::string error;
    std::vector<float> samples;

    uint32_t sampleRate = 0;
    uint32_t loopStart = 0;
    uint32_t sampleCount = 0;
};

class KorgPcmDecoder
{
public:

    static PCMDecodeResult Decode(
        const std::vector<uint8_t>& input,
        PCMFormat format,
        uint32_t sampleRate,
        uint32_t sampleCount,
        uint32_t loopStart = 0)
    {
        PCMDecodeResult result;

        result.sampleRate = sampleRate;
        result.loopStart = loopStart;
        result.sampleCount = sampleCount;

        if (sampleRate == 0)
        {
            result.error = "Invalid sample rate";
            return result;
        }

        if (sampleCount == 0)
        {
            result.error = "Empty KORG sample";
            return result;
        }

        if (format == PCMFormat::Compressed)
        {
            result.error =
                "Compressed KORG PCM requires the KORG compression decoder";

            return result;
        }

        if (format != PCMFormat::LinearPCM16BE)
        {
            result.error = "Unsupported KORG PCM format";
            return result;
        }

        if (sampleCount > input.size() / 2)
        {
            result.error = "PCM data is incomplete";
            return result;
        }

        result.samples.resize(sampleCount);

        for (uint32_t i = 0; i < sampleCount; ++i)
        {
            const uint32_t offset = i * 2;

            const uint16_t raw =
                (static_cast<uint16_t>(input[offset]) << 8) |
                 static_cast<uint16_t>(input[offset + 1]);

            const int16_t value = static_cast<int16_t>(raw);

            result.samples[i] =
                static_cast<float>(value) / 32768.0f;
        }

        if (loopStart >= sampleCount)
            result.loopStart = 0;

        result.success = true;
        return result;
    }

};

}
}
