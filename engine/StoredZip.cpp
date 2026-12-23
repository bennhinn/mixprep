#include "StoredZip.h"
#include <array>

namespace mixprep
{
using juce::File;
using juce::String;
using juce::uint32;

namespace
{
    constexpr int blockSize = 1 << 20;

    /** The zip checksum, eight bytes at a time. */
    uint32 crc32 (uint32 crc, const void* data, size_t size)
    {
        static const auto tables = []
        {
            std::array<std::array<uint32, 256>, 8> t {};
            for (uint32 i = 0; i < 256; ++i)
            {
                auto c = i;
                for (int bit = 0; bit < 8; ++bit)
                    c = (c >> 1) ^ ((c & 1) != 0 ? 0xedb88320u : 0u);
                t[0][i] = c;
            }
            for (size_t n = 1; n < 8; ++n)
                for (size_t i = 0; i < 256; ++i)
                    t[n][i] = (t[n - 1][i] >> 8) ^ t[0][t[n - 1][i] & 255];
            return t;
        }();

        auto* p = static_cast<const juce::uint8*> (data);
        crc = ~crc;
        for (; size >= 8; size -= 8, p += 8)
        {
            const auto a = crc ^ juce::ByteOrder::littleEndianInt (p), b = juce::ByteOrder::littleEndianInt (p + 4);
            crc = tables[7][a & 255] ^ tables[6][(a >> 8) & 255] ^ tables[5][(a >> 16) & 255] ^ tables[4][a >> 24]
                ^ tables[3][b & 255] ^ tables[2][(b >> 8) & 255] ^ tables[1][(b >> 16) & 255] ^ tables[0][b >> 24];
        }
        while (size-- > 0)
            crc = (crc >> 8) ^ tables[0][(crc ^ *p++) & 255];
        return ~crc;
    }
}

StoredZip::StoredZip (const File& destination)
    : out (destination.createOutputStream()), buffer (blockSize)
{
    const auto now = juce::Time::getCurrentTime();
    date = now.getDayOfMonth() | ((now.getMonth() + 1) << 5) | ((now.getYear() - 1980) << 9);
    time = (now.getSeconds() / 2) | (now.getMinutes() << 5) | (now.getHours() << 11);
}

void StoredZip::writeHeader (const Entry& e, bool inDirectory)
{
    out->writeInt (inDirectory ? 0x02014b50 : 0x04034b50);
    if (inDirectory)
        out->writeShort (20);           // made by
    out->writeShort (10);               // version needed
    out->writeShort (1 << 11);          // names are UTF-8
    out->writeShort (0);                // stored
    out->writeShort ((short) time);
    out->writeShort ((short) date);
    out->writeInt ((int) e.crc);
    out->writeInt ((int) e.size);       // stored
    out->writeInt ((int) e.size);       // original
    out->writeShort ((short) e.name.getNumBytesAsUTF8());
    out->writeShort (0);                // extra field
    if (inDirectory)
    {
        out->writeShort (0);            // comment
        out->writeShort (0);            // disk
        out->writeShort (0);            // internal attributes
        out->writeInt (0);              // external attributes
        out->writeInt ((int) e.position);
    }
    out->write (e.name.toRawUTF8(), e.name.getNumBytesAsUTF8());
}

bool StoredZip::add (const String& name, juce::InputStream& source)
{
    if (out == nullptr || out->getPosition() > maxSize)
        return false;

    Entry e { name, 0, 0, (uint32) out->getPosition() };
    writeHeader (e, false);
    juce::int64 size = 0;
    for (;;)
    {
        const auto n = source.read (buffer, blockSize);
        if (n < 0 || size + n > maxSize)
            return false;
        if (n == 0)
            break;
        e.crc = crc32 (e.crc, buffer, (size_t) n);
        size += n;
        if (! out->write (buffer, (size_t) n))
            return false;
    }

    // The checksum and size are only known now.
    e.size = (uint32) size;
    const auto end = out->getPosition();
    if (! out->setPosition (e.position))
        return false;
    writeHeader (e, false);
    if (! out->setPosition (end))
        return false;
    entries.push_back (e);
    return out->getStatus().wasOk();
}

bool StoredZip::add (const String& name, const File& source, const std::function<bool()>& shouldStop)
{
    struct Stoppable final : juce::InputStream
    {
        Stoppable (const File& f, const std::function<bool()>& s) : in (f), stop (s) {}
        juce::int64 getTotalLength() override       { return in.getTotalLength(); }
        juce::int64 getPosition() override          { return in.getPosition(); }
        bool setPosition (juce::int64 p) override   { return in.setPosition (p); }
        bool isExhausted() override                 { return in.isExhausted(); }
        int read (void* data, int size) override
        {
            if (stop && stop())
                return -1;
            const auto n = in.read (data, size);
            return in.getStatus().wasOk() ? n : -1;
        }
        juce::FileInputStream in;
        const std::function<bool()>& stop;
    };
    Stoppable in (source, shouldStop);
    return in.in.openedOk() && add (name, in);
}

bool StoredZip::finish()
{
    if (out == nullptr)
        return false;
    const auto start = out->getPosition();
    for (auto& e : entries)
        writeHeader (e, true);
    const auto size = out->getPosition() - start;
    out->writeInt (0x06054b50);
    out->writeShort (0);
    out->writeShort (0);
    out->writeShort ((short) entries.size());
    out->writeShort ((short) entries.size());
    out->writeInt ((int) size);
    out->writeInt ((int) (uint32) start);
    out->writeShort (0);
    // Moving writes out what is still buffered, so errors show up here. Not flush(): on Windows
    // that waits until the drive has physically stored the whole file, which can take minutes.
    const bool ok = out->setPosition (0) && out->getStatus().wasOk();
    out.reset();
    return ok;
}

} // namespace mixprep
