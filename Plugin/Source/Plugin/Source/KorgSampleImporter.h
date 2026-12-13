#pragma once

#include "KorgPcmDecoder.h"
#include "Engine/SampleZoneEngine.h"

#include <memory>
#include <vector>
#include <algorithm>
#include <string>
#include <cstddef>

namespace sazar
{
    namespace korg
    {
        struct KorgSampleImportResult
        {
            bool success = false;
            std::string error;

            int sampleRate = 0;
            int sampleCount = 0;
            int rootKey = 60;

            int lowKey = 0;
            int highKey = 127;

            int lowVelocity = 1;
            int highVelocity = 127;
        };

        class KorgSampleImporter
        {
        public:

            static KorgSampleImportResult ImportDecodedPCM(
                SampleZoneEngine& engine,
                const PCMDecodeResult& decoded,
                int rootKey,
                int lowKey,
                int highKey,
                int lowVelocity = 1,
                int highVelocity = 127,
                bool looping = false)
            {
                KorgSampleImportResult result;

                if (!decoded.success)
                {
                    result.error = "KORG PCM decoding failed.";
                    return result;
                }

                if (decoded.samples.empty())
                {
                    result.error = "Decoded sample contains no audio data.";
                    return result;
                }

                if (decoded.sampleRate <= 0)
                {
                    result.error = "Invalid sample rate.";
                    return result;
                }

                rootKey = std::clamp(rootKey, 0, 127);
                lowKey = std::clamp(lowKey, 0, 127);
                highKey = std::clamp(highKey, 0, 127);

                lowVelocity = std::clamp(lowVelocity, 1, 127);
                highVelocity = std::clamp(highVelocity, 1, 127);

                if (lowKey > highKey)
                {
                    result.error = "Invalid keyboard zone.";
                    return result;
                }

                if (lowVelocity > highVelocity)
                {
                    result.error = "Invalid velocity range.";
                    return result;
                }

                auto audioData =
                    std::make_shared<std::vector<float>>(decoded.samples);

                SampleZone zone;

                zone.samples = audioData;

                zone.rootKey = rootKey;

                zone.lowKey = lowKey;
                zone.highKey = highKey;

                zone.lowVelocity = lowVelocity;
                zone.highVelocity = highVelocity;

                zone.sampleRate = decoded.sampleRate;

                zone.loopStart = std::clamp(
                    decoded.loopStart,
                    0,
                    static_cast<int>(audioData->size())
                );

                zone.loopEnd = static_cast<int>(audioData->size());

                zone.looping =
                    looping &&
                    zone.loopEnd > zone.loopStart;

                engine.addZone(zone);

                result.success = true;
                result.sampleRate = decoded.sampleRate;
                result.sampleCount =
                    static_cast<int>(audioData->size());

                result.rootKey = rootKey;
                result.lowKey = lowKey;
                result.highKey = highKey;

                result.lowVelocity = lowVelocity;
                result.highVelocity = highVelocity;

                return result;
            }
        };
    }
}
