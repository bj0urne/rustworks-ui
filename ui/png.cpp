// =============================================================================
//  png.cpp — see png.h
// =============================================================================
#include "png.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>

namespace uipng {
// -----------------------------------------------------------------------------
// Inflate (RFC 1951): unpacking the compressed data inside a PNG
//
// Why write our own? It is the only place here that needs it, it is
// about 150 lines, and it saves a whole library.
//
// How the compression works, in short:
// - Things that repeat are stored as "go back 40 bytes and copy 12 from there"
//   instead of being written out again.
// - Common values get short codes of a few bits and rare ones get long codes.
//   That is "Huffman coding", like Morse code, where E is one dot.
//
// The data comes in blocks, and each block either isn't compressed ("stored"),
// uses a standard code table ("fixed") or brings its own ("dynamic").
// -----------------------------------------------------------------------------
namespace {
// -----------------------------------------------------------------------------
// BitReader: reads the data a few bits at a time
//
// Why: Huffman codes don't care about byte borders. One may be 5 bits long and
// the next 11.
//
// How: bytes are loaded into bitBuf until it holds enough, and the bits asked
// for are taken from its low end. If the data runs out, `overrun` is set and
// zeros are returned, so the caller can check once instead of after every read.
// -----------------------------------------------------------------------------
struct BitReader {
    const uint8_t* d;
    size_t n, pos = 0;
    uint32_t bitBuf = 0;
    int bitCount = 0;
    bool overrun = false;
    // bits: reads the next `need` bits (deflate doesn't care about whole bytes)
    //
    // How: `bitBuf` is a small store of bits. As long as there are too few in
    // it, put another byte on top. Then take the lowest ones off, and move the
    // rest down. If the data ends too early, `overrun` is set, and whoever
    // called this gives up.
    int bits(int need) {
        while (bitCount < need) {
            if (pos >= n) {
                overrun = true;
                return 0;
            }
            bitBuf |= uint32_t(d[pos++]) << bitCount;
            bitCount += 8;
        }
        const int v = int(bitBuf & ((1u << need) - 1));
        bitBuf >>= need;
        bitCount -= need;
        return v;
    }
};

// -----------------------------------------------------------------------------
// Huffman: one code table, and how to read with it
//
// Why: a file doesn't store the codes themselves, only how LONG the code of
// each symbol is. By agreement the codes are then handed out in order, short
// ones first ("canonical" Huffman), so the lengths are all we need.
//
// How: count[n] says how many codes are n bits long, and symbol[] lists the
// symbols in the order of their codes.
// -----------------------------------------------------------------------------
struct Huffman {
    short count[16]{};
    short symbol[320]{};
    // Makes the table from the code lengths. `left` checks that it adds up:
    // each extra bit doubles the number of possible codes, and using more than
    // there are means that the file is damaged. offs[] is where the symbols of
    // each length begin in the list.
    bool build(const short* lengths, int n) {
        std::memset(count, 0, sizeof count);
        for (int s = 0; s < n; ++s) count[lengths[s]]++;
        if (count[0] == n) return true;  // no codes (allowed for distances)
        int left = 1;
        for (int len = 1; len < 16; ++len) {
            left <<= 1;
            left -= count[len];
            if (left < 0) return false;  // over-subscribed
        }
        short offs[16];
        offs[1] = 0;
        for (int len = 1; len < 15; ++len) offs[len + 1] = short(offs[len] + count[len]);
        for (int s = 0; s < n; ++s)
            if (lengths[s]) symbol[offs[lengths[s]]++] = short(s);
        return true;
    }
    // Reads one symbol. It adds one bit at a time and checks whether the code
    // so far is one of the codes of that length. `first` is the first code of
    // the current length and `index` its place in the list. -1 means that no
    // code matched.
    int decode(BitReader& br) const {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len < 16; ++len) {
            code |= br.bits(1);
            if (br.overrun) return -1;
            const int c = count[len];
            if (code - c < first) return symbol[index + (code - first)];
            index += c;
            first += c;
            first <<= 1;
            code <<= 1;
        }
        return -1;
    }
};

// -----------------------------------------------------------------------------
// Tables from the standard: how long a copy is, and how far back it starts
//
// Why: "copy 100 bytes from 5000 back" would need a lot of different codes.
// Instead a code stands for a group of lengths (say 99 to 114), and a few extra
// bits say which one of the group it is. BASE is the start of each group and
// EXTRA the number of bits that follow.
// -----------------------------------------------------------------------------
const short LEN_BASE[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                            35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
const short LEN_EXTRA[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
const short DIST_BASE[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
                             257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
const short DIST_EXTRA[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

// -----------------------------------------------------------------------------
// inflateCodes: unpacks the contents of one compressed block
//
// How: read symbols one after the other.
// - 0 to 255: a plain byte, which goes straight to the output.
// - 256: the end of the block.
// - 257 and up: a copy. Work out the length and the distance, and copy bytes
//   from what we've already written. This is done one byte at a time on
//   purpose. The copy may overlap itself: "go back 1 and copy 50" repeats the
//   last byte 50 times.
//
// "return err = ..., false" stores the message and returns false in one line.
// -----------------------------------------------------------------------------
bool inflateCodes(BitReader& br, std::vector<uint8_t>& out, const Huffman& lit, const Huffman& dist, std::string& err) {
    for (;;) {
        int sym = lit.decode(br);
        if (sym < 0) return err = "corrupt deflate data", false;
        if (sym < 256) {
            out.push_back(uint8_t(sym));
        } else if (sym == 256) {
            return true;
        } else {
            sym -= 257;
            if (sym >= 29) return err = "bad length code", false;
            const int len = LEN_BASE[sym] + br.bits(LEN_EXTRA[sym]);
            const int ds = dist.decode(br);
            if (ds < 0 || ds >= 30) return err = "bad distance code", false;
            const size_t d = size_t(DIST_BASE[ds] + br.bits(DIST_EXTRA[ds]));
            if (br.overrun) return err = "deflate data ends early", false;
            if (d > out.size()) return err = "distance too far back", false;
            const size_t from = out.size() - d;
            for (int k = 0; k < len; ++k) out.push_back(out[from + size_t(k)]);
        }
    }
}
}  // namespace

// -----------------------------------------------------------------------------
// inflateZlib: unpacks a whole zlib stream
//
// How: zlib adds a two-byte header in front of the blocks. The header must say
// "deflate" (method 8), and the two bytes together must be divisible by 31,
// which is a cheap check that this really is zlib data. Then the blocks follow,
// and the last one is marked as such.
// -----------------------------------------------------------------------------
bool inflateZlib(const uint8_t* data, size_t size, std::vector<uint8_t>& out, std::string& err) {
    if (size < 2 || (data[0] & 0x0F) != 8 || ((data[0] << 8) | data[1]) % 31 != 0) return err = "not zlib data", false;
    if (data[1] & 0x20) return err = "zlib preset dictionary not supported", false;
    BitReader br{data + 2, size - 2};
    int last = 0;
    do {
        last = br.bits(1);
        const int type = br.bits(2);
        if (br.overrun) return err = "deflate data ends early", false;
        // Stored: skip to the next whole byte, then a length (and the same
        // length with all bits flipped, which we skip) and the plain bytes.
        if (type == 0) {  // stored
            br.bitBuf = 0;
            br.bitCount = 0;
            if (br.pos + 4 > br.n) return err = "deflate data ends early", false;
            const unsigned len = br.d[br.pos] | (br.d[br.pos + 1] << 8);
            br.pos += 4;
            if (br.pos + len > br.n) return err = "deflate data ends early", false;
            out.insert(out.end(), br.d + br.pos, br.d + br.pos + len);
            br.pos += len;
        // Fixed: the code lengths are given by the standard, so this table is
        // built once and kept.
        } else if (type == 1) {  // fixed Huffman
            static Huffman lit, dist;
            static bool ready = false;
            if (!ready) {
                short l[288];
                int s = 0;
                for (; s < 144; ++s) l[s] = 8;
                for (; s < 256; ++s) l[s] = 9;
                for (; s < 280; ++s) l[s] = 7;
                for (; s < 288; ++s) l[s] = 8;
                lit.build(l, 288);
                for (s = 0; s < 30; ++s) l[s] = 5;
                dist.build(l, 30);
                ready = true;
            }
            if (!inflateCodes(br, out, lit, dist, err)) return false;
        // Dynamic: the block brings its own tables. The lengths in them are
        // compressed with yet another small table, which comes first, in a
        // peculiar order that puts the rarely used ones last. Symbols 16, 17
        // and 18 mean "repeat the last length" or "a row of zeros".
        } else if (type == 2) {  // dynamic Huffman
            const int nlen = br.bits(5) + 257, ndist = br.bits(5) + 1, ncode = br.bits(4) + 4;
            static const short order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            short lengths[320] = {};
            for (int k = 0; k < ncode; ++k) lengths[order[k]] = short(br.bits(3));
            Huffman codeLen;
            if (!codeLen.build(lengths, 19)) return err = "bad code lengths", false;
            int index = 0;
            while (index < nlen + ndist) {
                const int sym = codeLen.decode(br);
                if (sym < 0) return err = "corrupt deflate data", false;
                if (sym < 16) {
                    lengths[index++] = short(sym);
                } else {
                    short len = 0;
                    int rep;
                    if (sym == 16) {
                        if (index == 0) return err = "repeat with no length", false;
                        len = lengths[index - 1];
                        rep = 3 + br.bits(2);
                    } else if (sym == 17) {
                        rep = 3 + br.bits(3);
                    } else {
                        rep = 11 + br.bits(7);
                    }
                    if (index + rep > nlen + ndist) return err = "too many lengths", false;
                    while (rep--) lengths[index++] = len;
                }
            }
            Huffman lit, dist;
            if (!lit.build(lengths, nlen) || !dist.build(lengths + nlen, ndist)) return err = "bad Huffman tables", false;
            if (!inflateCodes(br, out, lit, dist, err)) return false;
        } else {
            return err = "bad deflate block type", false;
        }
    } while (!last);
    return true;
}

// -----------------------------------------------------------------------------
// be32: reads a 32-bit number stored with the highest byte first
//
// Why: PNG stores its numbers that way ("big endian"), and our processors do it
// the other way around.
// -----------------------------------------------------------------------------
static uint32_t be32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]; }

// -----------------------------------------------------------------------------
// decodePng: the bytes of a PNG file -> RGBA pixels
//
// How: a PNG is a signature followed by blocks ("chunks"), and we need five
// kinds: IHDR (size and format), PLTE (the palette), tRNS (which colors are
// see-through), IDAT (the compressed pixels) and IEND.
// 1. Collect the chunks. The pixels may be spread over several IDATs.
// 2. Unpack the pixels.
// 3. Undo the filters (see below).
// 4. Turn whatever format it was into plain RGBA.
// -----------------------------------------------------------------------------
bool decodePng(const uint8_t* data, size_t size, PngImage& out, std::string& err) {
    static const uint8_t SIG[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (size < 8 || std::memcmp(data, SIG, 8) != 0) return err = "not a PNG file", false;
    uint32_t w = 0, h = 0;
    int depth = 0, ctype = 0, interlace = 0;
    std::vector<uint8_t> idat, palette, trns;
    size_t p = 8;
    while (p + 8 <= size) {
        const uint32_t len = be32(data + p);
        const char* type = reinterpret_cast<const char*>(data + p + 4);
        if (p + 12 + size_t(len) > size) return err = "PNG chunk runs past the end", false;
        const uint8_t* body = data + p + 8;
        if (!std::memcmp(type, "IHDR", 4) && len >= 13) {
            w = be32(body);
            h = be32(body + 4);
            depth = body[8];
            ctype = body[9];
            interlace = body[12];
        } else if (!std::memcmp(type, "PLTE", 4)) {
            palette.assign(body, body + len);
        } else if (!std::memcmp(type, "tRNS", 4)) {
            trns.assign(body, body + len);
        } else if (!std::memcmp(type, "IDAT", 4)) {
            idat.insert(idat.end(), body, body + len);
        } else if (!std::memcmp(type, "IEND", 4)) {
            break;
        }
        p += 12 + size_t(len);
    }
    if (!w || !h || w > 16384 || h > 16384) return err = "bad PNG size", false;
    if (interlace) return err = "interlaced PNGs are not supported (save it without interlacing)", false;
    // How many numbers make up a pixel: 1 for gray or a palette index, 2 for
    // gray with alpha, 3 for RGB and 4 for RGBA.
    int channels;
    switch (ctype) {
        case 0: channels = 1; break;
        case 2: channels = 3; break;
        case 3: channels = 1; break;
        case 4: channels = 2; break;
        case 6: channels = 4; break;
        default: return err = "unknown PNG color type", false;
    }
    if (!(depth == 1 || depth == 2 || depth == 4 || depth == 8 || depth == 16)) return err = "bad PNG bit depth", false;
    std::vector<uint8_t> raw;
    if (!inflateZlib(idat.data(), idat.size(), raw, err)) return err = "PNG: " + err, false;
    const size_t bitsPerPixel = size_t(channels) * depth;
    const size_t stride = (size_t(w) * bitsPerPixel + 7) / 8;
    const size_t bpp = std::max<size_t>(1, bitsPerPixel / 8);  // bytes back for filters
    if (raw.size() < (stride + 1) * h) return err = "PNG pixel data is too short", false;

    // Undo the filters. Before compressing, PNG replaces each byte with the
    // difference from a neighbor, because smooth pictures then turn into lots
    // of small, similar numbers. The first byte of each row says which
    // neighbor: a is the pixel to the left, b the one above and c the one above
    // to the left. Filter 4 ("Paeth") picks whichever of the three is closest
    // to a + b - c.
    std::vector<uint8_t> img(stride * h);
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t filter = raw[y * (stride + 1)];
        const uint8_t* src = &raw[y * (stride + 1) + 1];
        uint8_t* row = &img[y * stride];
        const uint8_t* prev = y ? &img[(y - 1) * stride] : nullptr;
        for (size_t x = 0; x < stride; ++x) {
            const int a = x >= bpp ? row[x - bpp] : 0;
            const int b = prev ? prev[x] : 0;
            const int c = (prev && x >= bpp) ? prev[x - bpp] : 0;
            int v = src[x];
            switch (filter) {
                case 0: break;
                case 1: v += a; break;
                case 2: v += b; break;
                case 3: v += (a + b) / 2; break;
                case 4: {
                    const int pp = a + b - c, pa = std::abs(pp - a), pb = std::abs(pp - b), pc = std::abs(pp - c);
                    v += (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
                    break;
                }
                default: return err = "bad PNG row filter", false;
            }
            row[x] = uint8_t(v);
        }
    }

    // Expand to RGBA. sample() reads one number of a pixel, also when several
    // pixels share a byte (images with 1, 2 or 4 bits per pixel).
    out.w = int(w);
    out.h = int(h);
    out.rgba.assign(size_t(w) * h * 4, 255);
    auto sample = [&](const uint8_t* row, uint32_t x, int ch) -> int {
        if (depth == 8) return row[x * channels + ch];
        if (depth == 16) return row[(x * channels + ch) * 2];  // high byte
        const size_t bit = size_t(x) * depth;  // 1/2/4-bit: gray or palette only
        return (row[bit / 8] >> (8 - depth - int(bit % 8))) & ((1 << depth) - 1);
    };
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t* row = &img[y * stride];
        for (uint32_t x = 0; x < w; ++x) {
            uint8_t* o = &out.rgba[(size_t(y) * w + x) * 4];
            switch (ctype) {
                case 0: {
                    int g = sample(row, x, 0);
                    if (depth < 8) g = g * 255 / ((1 << depth) - 1);
                    o[0] = o[1] = o[2] = uint8_t(g);
                    if (trns.size() >= 2 && depth <= 8 && sample(row, x, 0) == ((trns[0] << 8) | trns[1])) o[3] = 0;
                    break;
                }
                case 2:
                    o[0] = uint8_t(sample(row, x, 0));
                    o[1] = uint8_t(sample(row, x, 1));
                    o[2] = uint8_t(sample(row, x, 2));
                    break;
                case 3: {
                    const int i = sample(row, x, 0);
                    if (size_t(i) * 3 + 2 < palette.size()) {
                        o[0] = palette[i * 3];
                        o[1] = palette[i * 3 + 1];
                        o[2] = palette[i * 3 + 2];
                    }
                    if (size_t(i) < trns.size()) o[3] = trns[i];
                    break;
                }
                case 4:
                    o[0] = o[1] = o[2] = uint8_t(sample(row, x, 0));
                    o[3] = uint8_t(sample(row, x, 1));
                    break;
                case 6:
                    for (int k = 0; k < 4; ++k) o[k] = uint8_t(sample(row, x, k));
                    break;
            }
        }
    }
    return true;
}

// -----------------------------------------------------------------------------
// encodePng: RGBA pixels -> the bytes of a PNG file
//
// Why: the model tool writes weapon skins into glTF files, and the game can
// take screenshots.
//
// How: every chunk of a PNG ends with a checksum (CRC), so a table for that is
// made first. Then count the colors: with 256 or fewer, a pixel can be one byte
// that points into a palette. The pixel data is put in "stored" blocks, meaning
// not compressed at all. The files get bigger, but the code stays short.
// -----------------------------------------------------------------------------
std::vector<uint8_t> encodePng(int w, int h, const uint8_t* rgba) {
    static uint32_t crcTable[256];
    static bool tableReady = false;
    if (!tableReady) {
        for (uint32_t n = 0; n < 256; ++n) {
            uint32_t c = n;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            crcTable[n] = c;
        }
        tableReady = true;
    }
    // Is a palette possible? Collect the different colors until there are too
    // many. All see-through pixels count as one color, whatever is stored in
    // them. A half see-through pixel rules the palette out.
    std::map<uint32_t, int> colors;
    bool paletted = true;
    for (size_t i = 0; i < size_t(w) * h && paletted; ++i) {
        const uint8_t* p = rgba + i * 4;
        if (p[3] != 0 && p[3] != 255) paletted = false;
        const uint32_t key = p[3] ? (p[0] | (p[1] << 8) | (p[2] << 16) | 0xFF000000u) : 0;
        if (!colors.count(key)) {
            if (colors.size() >= 256) paletted = false;
            else colors[key] = 0;
        }
    }
    std::vector<uint8_t> plte, trns;
    if (paletted) {
        int index = 0;
        for (auto& kv : colors) {  // transparent (key 0) comes first
            kv.second = index++;
            plte.push_back(uint8_t(kv.first));
            plte.push_back(uint8_t(kv.first >> 8));
            plte.push_back(uint8_t(kv.first >> 16));
            trns.push_back(uint8_t(kv.first >> 24));
        }
        while (!trns.empty() && trns.back() == 255) trns.pop_back();
    }
    const int channels = paletted ? 1 : 4;
    // The pixel rows. Each one starts with a 0, meaning "no filter".
    std::vector<uint8_t> raw;
    raw.reserve(size_t(h) * (size_t(w) * channels + 1));
    for (int y = 0; y < h; ++y) {
        raw.push_back(0);
        for (int x = 0; x < w; ++x) {
            const uint8_t* p = rgba + (size_t(y) * w + x) * 4;
            if (paletted) {
                const uint32_t key = p[3] ? (p[0] | (p[1] << 8) | (p[2] << 16) | 0xFF000000u) : 0;
                raw.push_back(uint8_t(colors[key]));
            } else {
                raw.insert(raw.end(), p, p + 4);
            }
        }
    }
    // Wrap them as zlib data: the two-byte header, blocks of at most 65535
    // bytes with their length (and the length flipped), and a checksum
    // (Adler-32) at the end.
    std::vector<uint8_t> z = {0x78, 0x01};
    uint32_t a = 1, b = 0;
    for (size_t pos = 0; pos < raw.size();) {
        const size_t n = std::min<size_t>(65535, raw.size() - pos);
        z.push_back(pos + n == raw.size() ? 1 : 0);
        z.push_back(uint8_t(n));
        z.push_back(uint8_t(n >> 8));
        z.push_back(uint8_t(~n));
        z.push_back(uint8_t(~n >> 8));
        z.insert(z.end(), raw.begin() + long(pos), raw.begin() + long(pos + n));
        for (size_t i = pos; i < pos + n; ++i) {
            a = (a + raw[i]) % 65521;
            b = (b + a) % 65521;
        }
        pos += n;
    }
    const uint32_t adler = (b << 16) | a;
    for (int s = 24; s >= 0; s -= 8) z.push_back(uint8_t(adler >> s));

    // Put the file together. chunk() writes one block: length, name, contents
    // and checksum.
    std::vector<uint8_t> out = {137, 80, 78, 71, 13, 10, 26, 10};
    auto put32 = [&](uint32_t v) {
        for (int s = 24; s >= 0; s -= 8) out.push_back(uint8_t(v >> s));
    };
    auto chunk = [&](const char* type, const std::vector<uint8_t>& data) {
        put32(uint32_t(data.size()));
        const size_t start = out.size();
        out.insert(out.end(), type, type + 4);
        out.insert(out.end(), data.begin(), data.end());
        uint32_t c = 0xFFFFFFFFu;
        for (size_t i = start; i < out.size(); ++i) c = crcTable[(c ^ out[i]) & 0xFF] ^ (c >> 8);
        put32(c ^ 0xFFFFFFFFu);
    };
    const uint32_t uw = uint32_t(w), uh = uint32_t(h);
    chunk("IHDR", {uint8_t(uw >> 24), uint8_t(uw >> 16), uint8_t(uw >> 8), uint8_t(uw), uint8_t(uh >> 24), uint8_t(uh >> 16),
                   uint8_t(uh >> 8), uint8_t(uh), 8, uint8_t(paletted ? 3 : 6), 0, 0, 0});
    if (paletted) {
        chunk("PLTE", plte);
        if (!trns.empty()) chunk("tRNS", trns);
    }
    chunk("IDAT", z);
    chunk("IEND", {});
    return out;
}
}  // namespace uipng
