#pragma once

#include "KorgSampleImporter.h"

#include <vector>
#include <string>
#include <algorithm>

namespace sazar
{
namespace korg
{

struct KorgKeyboardZone
{
    int sampleId = -1;

    int lowKey = 0;
    int highKey = 127;

    int originalNote = 60;

    int lowVelocity = 1;
    int highVelocity = 127;

    bool looping = false;
};

struct KorgMultiSample
{
    int multiSampleId = -1;

    std::string name;

    std::vector<KorgKeyboardZone> zones;
};

struct KorgDecodedSample
{
    int sampleId = -1;

    PCMDecodeResult decoded;
};

struct KorgMultiSampleImportResult
{
    bool success = false;

    int importedZones = 0;
    int failedZones = 0;

    std::vector<std::string> errors;
};

class KorgMultiSampleImporter
{
public:

    static KorgMultiSampleImportResult Import(
        SampleZoneEngine& engine,
        const KorgMultiSample& multiSample,
        const std::vector<KorgDecodedSample>& samples)
    {
        KorgMultiSampleImportResult result;

        if (multiSample.zones.empty())
        {
            result.errors.push_back(
                "MultiSample contains no keyboard zones."
            );

            return result;
        }

        for (const auto& zone : multiSample.zones)
        {
            const auto sample = std::find_if(
                samples.begin(),
                samples.end(),
                [&zone](const KorgDecodedSample& item)
                {
                    return item.sampleId == zone.sampleId;
                }
            );

            if (sample == samples.end())
            {
                ++result.failedZones;

                result.errors.push_back(
                    "PCM sample ID not found: " +
                    std::to_string(zone.sampleId)
                );

                continue;
            }

            const auto importResult =
                KorgSampleImporter::ImportDecodedPCM(
                    engine,
                    sample->decoded,
                    zone.originalNote,
                    zone.lowKey,
                    zone.highKey,
                    zone.lowVelocity,
                    zone.highVelocity,
                    zone.looping
                );

            if (importResult.success)
            {
                ++result.importedZones;
            }
            else
            {
                ++result.failedZones;

                result.errors.push_back(
                    importResult.error
                );
            }
        }

        result.success = result.importedZones > 0;

        return result;
    }
};

}
}
