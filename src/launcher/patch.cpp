#include "patch.hpp"
#include <QtEndian>
#include <array>
#include <lzma.h>
#include <stdexcept>

namespace patch {
quint32 crc(QByteArrayView data) {
    static constexpr auto table = [] {
        std::array<quint32,256> values{};
        for (unsigned i = 0; i < 256; ++i) {
            quint32 v = i;
            for (int j = 0; j < 8; ++j) v = (v >> 1) ^ ((v & 1) ? 0xedb88320u : 0);
            values[i] = v;
        }
        return values;
    }();
    quint32 result = ~0u;
    for (unsigned char c : data) result = table[(result ^ c) & 255] ^ (result >> 8);
    return ~result;
}

namespace {
void require(bool ok) {
    if (!ok) throw std::runtime_error("Invalid, truncated or oversized patch.");
}

struct Reader {
    QByteArrayView bytes;
    int pos = 0;
    int byte() {
        require(pos < bytes.size());
        return static_cast<unsigned char>(bytes[pos++]);
    }
    int big(int count) {
        int n = 0;
        while (count--) n = n*256 + byte();
        return n;
    }
    int varint() {
        qint64 value = 0;
        for (int i=0; i<5; ++i) {
            const int b = byte();
            value = value*128+(b & 127);
            require(value <= 0x7fffffff);
            if (!(b & 128)) return int(value);
        }
        throw std::runtime_error("Invalid VCDIFF integer.");
    }
    int number() {
        qint64 value = 0;
        for (qint64 step = 1; step <= (1LL << 28); step *= 128) {
            int b = byte();
            value += (b & 127)*step;
            require(value <= 0x7fffffff);
            if (b & 128) return int(value);
            value += step*128;
        }
        throw std::runtime_error("Invalid patch number.");
    }
    QByteArrayView take(int n) {
        require(n <= bytes.size()-pos);
        pos += n;
        return bytes.sliced(pos-n,n);
    }
};

// xdelta3 maintains independent LZMA streams across windows for each section.
struct Section {
    lzma_stream stream = LZMA_STREAM_INIT;
    QByteArray buffer;
    ~Section() { lzma_end(&stream); }

    Reader read(QByteArrayView bytes, bool compressed, int maximum) {
        if (!compressed) return {bytes};
        Reader input{bytes};
        const int size = input.varint();
        require(size > 0 && size <= maximum);
        if (!stream.internal && lzma_stream_decoder(&stream,96ull*1024*1024,0) != LZMA_OK)
            throw std::runtime_error("Cannot initialize xDelta decompression.");
        buffer.resize(size);
        stream.next_in = reinterpret_cast<const uint8_t*>(bytes.data()+input.pos);
        stream.avail_in = bytes.size()-input.pos;
        stream.next_out = reinterpret_cast<uint8_t*>(buffer.data());
        stream.avail_out = size;
        while (stream.avail_out) {
            const auto before = stream.avail_out;
            const auto result = lzma_code(&stream,LZMA_RUN);
            require(result == LZMA_OK || (result == LZMA_STREAM_END && !stream.avail_out));
            require(stream.avail_out < before);
        }
        require(!stream.avail_in);
        return {QByteArrayView(buffer)};
    }
};

// RFC 3284 default code table, with xdelta3's application header and Adler-32.
quint32 adler(QByteArrayView bytes) {
    quint32 a = 1, b = 0;
    for (unsigned char c : bytes) {
        a = (a+c)%65521;
        b = (b+a)%65521;
    }
    return (b<<16)|a;
}

QByteArray vcdiff(const QByteArray& source, Reader r, int limit) {
    require(r.byte() == 0);
    const int header = r.byte();
    require(!(header & ~7));
    const int compressor = header & 1 ? r.byte() : -1;
    Section literalStream, instructionStream, addressStream;
    if (header & 2) throw std::runtime_error("Custom VCDIFF code tables are unsupported.");
    if (header & 4) r.take(r.varint());
    QByteArray output;
    while (r.pos < r.bytes.size()) {
        const int flags = r.byte();
        require(!(flags & ~7) && (flags & 3) != 3);
        int length = 0, start = 0;
        const auto& dictionary = flags & 2 ? output : source;
        if (flags & 3) {
            length = r.varint();
            start = r.varint();
            require(start <= dictionary.size() && length <= dictionary.size()-start);
        }
        Reader delta{r.take(r.varint())};
        const int size = delta.varint();
        require(size > 0 && size <= limit-output.size());
        const int compression = delta.byte();
        require(!(compression & ~7));
        if (compression && compressor != 2)
            throw std::runtime_error("Unsupported xDelta compression. Use LZMA or no secondary compression.");
        const int literals = delta.varint(), instructions = delta.varint(), addresses = delta.varint();
        const auto checksum = flags & 4 ? qFromBigEndian<quint32>(delta.take(4).data()) : 0u;
        auto data = literalStream.read(delta.take(literals),compression & 1,size);
        auto code = instructionStream.read(delta.take(instructions),compression & 2,int(std::min<qint64>(limit,6LL*size)));
        auto addr = addressStream.read(delta.take(addresses),compression & 4,int(std::min<qint64>(limit,5LL*size)));
        require(delta.pos == delta.bytes.size());
        const int base = int(output.size());
        std::array<int,4> recent{};
        std::array<int,768> same{};
        int next = 0;
        auto count = [&](int fixed) {
            int n = fixed ? fixed : code.varint();
            require(n > 0 && n <= size-(output.size()-base));
            return n;
        };
        auto add = [&](int n) { output.append(data.take(count(n))); };
        auto copy = [&](int mode,int fixed) {
            const int n = count(fixed);
            const int here = length + int(output.size()-base);
            qint64 at;
            if (mode == 0) at = addr.varint();
            else if (mode == 1) at = here-addr.varint();
            else if (mode < 6) at = qint64(recent[mode-2])+addr.varint();
            else at = same[(mode-6)*256+addr.byte()];
            require(at >= 0 && at < here);
            recent[next] = int(at);
            next = (next+1)%4;
            same[at%768] = int(at);
            if (at < length) {
                require(n <= length-at);
                // For VCD_TARGET output may reallocate, so use an index after resizing.
                const auto old = output.size();
                output.resize(old+n);
                memcpy(output.data()+old,dictionary.constData()+start+at,n);
            } else {
                const int index = base+int(at)-length;
                const auto old = output.size();
                output.resize(old+n);
                char* bytes = output.data();
                for (int i=0; i<n; ++i) bytes[old+i] = bytes[index+i];
            }
        };
        while (code.pos < code.bytes.size()) {
            const int op = code.byte();
            if (!op) output.append(count(0),char(data.byte()));
            else if (op <= 18) add(op-1);
            else if (op <= 162) {
                int fixed = (op-19)%16;
                copy((op-19)/16,fixed ? fixed+3 : 0);
            } else if (op <= 234) {
                add(1+(op-163)%12/3);
                copy((op-163)/12,4+(op-163)%3);
            } else if (op <= 246) {
                add(1+(op-235)%4);
                copy(6+(op-235)/4,4);
            } else {
                copy(op-247,4);
                add(1);
            }
        }
        require(output.size() == base+size && data.pos == data.bytes.size() && addr.pos == addr.bytes.size());
        if ((flags & 4) && adler(QByteArrayView(output).sliced(base,size)) != checksum)
            throw std::runtime_error("xDelta checksum failed. Check the base ROM and patch.");
    }
    require(!output.isEmpty());
    return output;
}

QByteArray ips(QByteArray out, Reader r) {
    for (;;) {
        int offset = r.big(3);
        if (offset == 0x454f46) break;
        int length = r.big(2);
        bool run = !length;
        if (run) length = r.big(2);
        require(length && offset+length <= limit);
        if (out.size() < offset+length) out.resize(offset+length, 0);
        if (run) memset(out.data()+offset, r.byte(), length);
        else memcpy(out.data()+offset, r.take(length).data(), length);
    }
    if (r.pos != r.bytes.size()) out.resize(r.big(3), 0);
    require(r.pos == r.bytes.size());
    return out;
}

QByteArray bps(const QByteArray& source, int size, Reader r) {
    r.take(r.number());
    QByteArray out;
    out.reserve(size);
    int cursor[2]{};
    while (r.pos < r.bytes.size()) {
        int command = r.number(), mode = command & 3, length = (command >> 2)+1;
        require(length <= size-out.size());
        if (mode == 0) {
            require(out.size()+length <= source.size());
            out.append(source.constData()+out.size(), length);
        } else if (mode == 1) {
            out.append(r.take(length));
        } else {
            int delta = r.number();
            int& at = cursor[mode-2];
            at += (delta & 1) ? -(delta >> 1) : delta >> 1;
            require(at >= 0);
            if (mode == 2) {
                require(qint64(at)+length <= source.size());
                out.append(source.constData()+at, length);
                at += length;
            } else {
                require(at < out.size());
                // Target copies may overlap the bytes being appended.
                while (length--) out.append(out.at(at++));
            }
        }
    }
    require(out.size() == size);
    return out;
}
}

QByteArray apply(const QByteArray& source, const QByteArray& file, bool ds) {
    const int maxRom = ds ? dsLimit : limit;
    require(source.size() <= maxRom && file.size() <= (ds ? dsLimit : 2*limit));
    QByteArrayView bytes(file);
    if (file.startsWith("\xD6\xC3\xC4")) return vcdiff(source,{bytes,3},maxRom);
    if (file.startsWith("PATCH")) return ips(source,{bytes,5});
    bool ups = file.startsWith("UPS1");
    require((ups || file.startsWith("BPS1")) && file.size() >= 18);
    auto checksum = [&](int offset) {
        return qFromLittleEndian<quint32>(file.constData()+file.size()-offset);
    };
    if (checksum(4) != crc(bytes.first(file.size()-4)))
        throw std::runtime_error("Patch checksum failed.");
    Reader r{bytes.first(file.size()-12),4};
    int input = r.number(), size = r.number();
    require(input <= maxRom && size <= maxRom);
    auto from = checksum(12), to = checksum(8), actual = crc(source);
    if (ups && (actual != from || input != source.size())) {
        std::swap(input,size);
        std::swap(from,to);
    }
    if (input != source.size() || actual != from)
        throw std::runtime_error("This patch needs a different base ROM.");
    QByteArray out;
    if (ups) {
        out = source;
        out.resize(std::max(input,size), 0);
        qsizetype at = 0;
        while (r.pos < r.bytes.size()) {
            at += r.number();
            require(at < out.size());
            while (int mask = r.byte()) {
                require(at < out.size());
                out[at++] ^= char(mask);
            }
            ++at;
        }
        out.truncate(size);
    } else out = bps(source,size,r);
    if (crc(out) != to) throw std::runtime_error("Patched ROM checksum failed.");
    return out;
}
}
