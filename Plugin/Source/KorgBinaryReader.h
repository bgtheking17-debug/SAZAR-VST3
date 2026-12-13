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

class KorgBinaryReader
{
public:

    explicit KorgBinaryReader(const juce::File& file)
    {
        stream = std::make_unique<juce::FileInputStream>(file);

        if (stream->openedOk())
        {
            fileSize = file.getSize();
            valid = true;
        }
    }

    bool isValid() const
    {
        return valid;
    }

    int64_t position() const
    {
        return valid ? stream->getPosition() : 0;
    }

    int64_t size() const
    {
        return fileSize;
    }

    int64_t remaining() const
    {
        return std::max<int64_t>(
            0,
            fileSize - position()
        );
    }

    bool seek(int64_t offset)
    {
        if (!valid || offset < 0 || offset > fileSize)
            return false;

        return stream->setPosition(offset);
    }

    bool readU8(uint8_t& value)
    {
        if (remaining() < 1)
            return false;

        value = static_cast<uint8_t>(stream->readByte());
        return true;
    }

    bool readBE16(uint16_t& value)
    {
        uint8_t a, b;

        if (!readU8(a) || !readU8(b))
            return false;

        value =
            (static_cast<uint16_t>(a) << 8) |
            static_cast<uint16_t>(b);

        return true;
    }

    bool readBE32(uint32_t& value)
    {
        uint8_t a, b, c, d;

        if (!readU8(a) ||
            !readU8(b) ||
            !readU8(c) ||
            !readU8(d))
            return false;

        value =
            (static_cast<uint32_t>(a) << 24) |
            (static_cast<uint32_t>(b) << 16) |
            (static_cast<uint32_t>(c) << 8) |
            static_cast<uint32_t>(d);

        return true;
    }

    bool readLE16(uint16_t& value)
    {
        uint8_t a, b;

        if (!readU8(a) || !readU8(b))
            return false;

        value =
            static_cast<uint16_t>(a) |
            (static_cast<uint16_t>(b) << 8);

        return true;
    }

    bool readLE32(uint32_t& value)
    {
        uint8_t a, b, c, d;

        if (!readU8(a) ||
            !readU8(b) ||
            !readU8(c) ||
            !readU8(d))
            return false;

        value =
            static_cast<uint32_t>(a) |
            (static_cast<uint32_t>(b) << 8) |
            (static_cast<uint32_t>(c) << 16) |
            (static_cast<uint32_t>(d) << 24);

        return true;
    }

    bool readBytes(
        std::vector<uint8_t>& destination,
        size_t count)
    {
        if (!valid || count > static_cast<size_t>(remaining()))
            return false;

        destination.resize(count);

        if (count == 0)
            return true;

        return stream->read(
            destination.data(),
            static_cast<int>(count)
        ) == static_cast<int>(count);
    }

    bool readFixedString(
        std::string& destination,
        size_t length)
    {
        std::vector<uint8_t> bytes;

        if (!readBytes(bytes, length))
            return false;

        destination.assign(
            bytes.begin(),
            bytes.end()
        );

        while (!destination.empty() &&
               destination.back() == '\0')
        {
            destination.pop_back();
        }

        return true;
    }

private:

    std::unique_ptr<juce::FileInputStream> stream;

    int64_t fileSize = 0;

    bool valid = false;
};

}
}
