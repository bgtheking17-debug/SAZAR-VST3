#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace sazar
{
namespace korg
{

enum class KorgMultiSampleFormatVersion
{
    Unknown = 0,
    Version1 = 1,
    Version3 = 3,
    Version5 = 5
};

struct KorgSampleEntry
{
    int sampleId = -1;

    std::string name;

    int originalNote = 60;

    float compressionCoefficient1 = 0.0f;
    float compressionCoefficient2 = 0.0f;
};

struct KorgKeyboardZoneEntry
{
    int sampleIndex = -1;

    int lowKey = 0;
    int highKey = 127;

    int originalNote = 60;

    int pitch = 0;
    int level = 0;
};

struct KorgMultiSampleEntry
{
    int multiSampleId = -1;

    std::string name;

    int zoneBaseIndex = 0;
    int zoneCount = 0;

    std::vector<int> zoneIndices;
};

struct KorgMultiSampleFormat
{
    KorgMultiSampleFormatVersion version =
        KorgMultiSampleFormatVersion::Unknown;

    std::vector<KorgSampleEntry> samples;

    std::vector<KorgMultiSampleEntry> multiSamples;

    std::vector<KorgKeyboardZoneEntry> keyboardZones;

    bool isValid() const
    {
        return !multiSamples.empty()
            && !keyboardZones.empty();
    }

    void clear()
    {
        samples.clear();
        multiSamples.clear();
        keyboardZones.clear();

        version = KorgMultiSampleFormatVersion::Unknown;
    }
};

}
}
