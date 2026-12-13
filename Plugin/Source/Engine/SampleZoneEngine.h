#pragma once

#include <JuceHeader.h>
#include <vector>
#include <memory>
#include <algorithm>
#include <cstdint>

namespace sazar
{

struct SampleZone
{
    std::shared_ptr<std::vector<float>> samples;

    int rootKey = 60;

    int lowKey = 0;
    int highKey = 127;

    int lowVelocity = 1;
    int highVelocity = 127;

    int sampleRate = 44100;

    int loopStart = 0;
    int loopEnd = 0;

    bool looping = false;

    bool matches(int key, int velocity) const noexcept
    {
        return key >= lowKey
            && key <= highKey
            && velocity >= lowVelocity
            && velocity <= highVelocity
            && samples
            && !samples->empty();
    }
};

class SampleZoneEngine
{
public:

    void addZone(const SampleZone& zone)
    {
        if (!zone.samples || zone.samples->empty())
            return;

        zones.push_back(zone);
    }

    void clear()
    {
        zones.clear();
    }

    const SampleZone* findZone(int key, int velocity) const noexcept
    {
        for (const auto& zone : zones)
        {
            if (zone.matches(key, velocity))
                return &zone;
        }

        return nullptr;
    }

    size_t getNumZones() const noexcept
    {
        return zones.size();
    }

    bool isEmpty() const noexcept
    {
        return zones.empty();
    }

private:

    std::vector<SampleZone> zones;
};

}
