#include "core/cocotte.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <stdexcept>
#include <vector>

namespace sr {
namespace {

constexpr int kTblShift = 7;

constexpr std::array<int, 257> kInitFreq = {
    1400, 640, 320, 240, 160, 120, 80, 64, 48, 40, 32, 24, 20, 20, 20, 20,
    16, 16, 16, 16, 12, 12, 12, 12, 12, 12, 8, 8, 8, 8, 8, 8,
    6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
    5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5,
    4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
    4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
    3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
    3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
    3, 3, 3, 3, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    2,
};

class QSModel {
public:
    QSModel(int n, int lgTotf, int rescale, const int* init)
        : n_(n), targetRescale_(rescale), searchShift_(std::max(0, lgTotf - kTblShift)),
          cf_(static_cast<std::size_t>(n + 1), 0),
          newf_(static_cast<std::size_t>(n + 1), 0),
          search_(static_cast<std::size_t>((1 << kTblShift) + 1), 0) {
        cf_[static_cast<std::size_t>(n_)] = static_cast<std::uint16_t>(1u << lgTotf);
        cf_[0] = 0;
        search_[static_cast<std::size_t>(1 << kTblShift)] = static_cast<std::uint16_t>(n_ - 1);
        reset(init);
    }

    void reset(const int* init) {
        rescale_ = (n_ >> 4) | 2;
        nextLeft_ = 0;
        for (int i = 0; i < n_; ++i) {
            newf_[static_cast<std::size_t>(i)] = static_cast<std::uint16_t>(init[i]);
        }
        doRescale();
    }

    void doRescale() {
        if (nextLeft_ != 0) {
            ++incr_;
            left_ = nextLeft_;
            nextLeft_ = 0;
            return;
        }
        if (rescale_ < targetRescale_) {
            rescale_ <<= 1;
            if (rescale_ > targetRescale_) {
                rescale_ = targetRescale_;
            }
        }

        int cf = cf_[static_cast<std::size_t>(n_)];
        int missing = cf;
        for (int i = n_ - 1; i != 0; --i) {
            int tmp = newf_[static_cast<std::size_t>(i)];
            cf -= tmp;
            cf_[static_cast<std::size_t>(i)] = static_cast<std::uint16_t>(cf);
            tmp = (tmp >> 1) | 1;
            missing -= tmp;
            newf_[static_cast<std::size_t>(i)] = static_cast<std::uint16_t>(tmp);
        }
        if (cf != newf_[0]) {
            throw std::runtime_error("Cocotte: QSModel rescale invariant failed");
        }
        newf_[0] = static_cast<std::uint16_t>((newf_[0] >> 1) | 1);
        missing -= newf_[0];
        incr_ = missing / rescale_;
        nextLeft_ = missing % rescale_;
        left_ = rescale_ - nextLeft_;

        int i = n_;
        while (i != 0) {
            int end = (cf_[static_cast<std::size_t>(i)] - 1) >> searchShift_;
            --i;
            int start = cf_[static_cast<std::size_t>(i)] >> searchShift_;
            while (start <= end) {
                search_[static_cast<std::size_t>(start)] = static_cast<std::uint16_t>(i);
                ++start;
            }
        }
    }

    void getFreq(int sym, int& sy, int& lt) const {
        lt = cf_[static_cast<std::size_t>(sym)];
        sy = cf_[static_cast<std::size_t>(sym + 1)] - lt;
    }

    int getSym(int lt) const {
        int tmp = lt >> searchShift_;
        int lo = search_[static_cast<std::size_t>(tmp)];
        int hi = search_[static_cast<std::size_t>(tmp + 1)] + 1;
        while (lo + 1 < hi) {
            int mid = (lo + hi) >> 1;
            if (lt < cf_[static_cast<std::size_t>(mid)]) {
                hi = mid;
            } else {
                lo = mid;
            }
        }
        return lo;
    }

    void update(int sym) {
        if (left_ <= 0) {
            doRescale();
        }
        --left_;
        newf_[static_cast<std::size_t>(sym)] =
            static_cast<std::uint16_t>((newf_[static_cast<std::size_t>(sym)] + incr_) & 0xffff);
    }

private:
    int n_;
    int left_ = 0;
    int nextLeft_ = 0;
    int rescale_ = 0;
    int targetRescale_;
    int incr_ = 0;
    int searchShift_;
    std::vector<std::uint16_t> cf_;
    std::vector<std::uint16_t> newf_;
    std::vector<std::uint16_t> search_;
};

class RangeDecoder {
public:
    explicit RangeDecoder(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {
        start();
    }

    bool eof() const { return index_ >= size_; }

    int decodeCulShift(int shift) {
        normalize();
        help_ = range_ >> shift;
        std::uint32_t tmp = low_ / help_;
        if ((tmp >> shift) != 0) {
            return (1 << shift) - 1;
        }
        return static_cast<int>(tmp);
    }

    void decodeUpdate(int sy, int lt, int tot) {
        std::uint32_t tmp = help_ * static_cast<std::uint32_t>(lt);
        low_ -= tmp;
        if (lt + sy < tot) {
            range_ = help_ * static_cast<std::uint32_t>(sy);
        } else {
            range_ -= tmp;
        }
    }

private:
    static constexpr std::uint32_t kBottom = (1u << 31) >> 8;

    void start() {
        getByte();
        buf_ = getByte().value_or(0);
        low_ = static_cast<std::uint32_t>(buf_ >> (8 - kExtraBits));
        range_ = 1u << kExtraBits;
    }

    std::optional<std::uint8_t> getByte() {
        if (index_ >= size_) {
            return std::nullopt;
        }
        return data_[index_++];
    }

    void normalize() {
        while (range_ <= kBottom) {
            low_ = (low_ << 8) | static_cast<std::uint32_t>((buf_ << kExtraBits) & 0xff);
            auto b = getByte();
            if (!b.has_value()) {
                return;
            }
            buf_ = *b;
            low_ |= static_cast<std::uint32_t>(buf_ >> (8 - kExtraBits));
            range_ <<= 8;
        }
    }

    static constexpr int kExtraBits = 7;

    const std::uint8_t* data_;
    std::size_t size_;
    std::size_t index_ = 0;
    std::uint32_t low_ = 0;
    std::uint32_t range_ = 0;
    std::uint32_t help_ = 0;
    std::uint8_t buf_ = 0;
};

void mtfDecode(std::vector<std::uint8_t>& data, std::size_t size,
               std::array<std::uint8_t, 256>& table) {
    for (std::size_t i = 0; i < size; ++i) {
        std::uint8_t n = data[i];
        std::uint8_t c = table[n];
        if (n > 0) {
            for (std::uint8_t j = n; j > 0; --j) {
                table[j] = table[j - 1];
            }
            table[0] = c;
        }
        data[i] = c;
    }
}

std::vector<std::uint8_t> bwtDecode(const std::vector<std::uint8_t>& src, std::size_t size) {
    if (size < 2) {
        throw std::runtime_error("Cocotte: BWT block too small");
    }
    std::size_t dataSize = size - 2;
    std::uint32_t top = static_cast<std::uint32_t>(src[0]) |
                        (static_cast<std::uint32_t>(src[1]) << 8);
    if (top >= dataSize) {
        throw std::runtime_error("Cocotte: BWT top out of range");
    }

    std::array<int, 256> count{};
    for (std::size_t i = 0; i < dataSize; ++i) {
        ++count[src[2 + i]];
    }
    for (int i = 1; i < 256; ++i) {
        count[static_cast<std::size_t>(i)] += count[static_cast<std::size_t>(i - 1)];
    }

    std::vector<int> sortTable(dataSize);
    for (std::size_t i = dataSize; i-- > 0;) {
        std::uint8_t c = src[2 + i];
        sortTable[static_cast<std::size_t>(--count[c])] = static_cast<int>(i);
    }

    std::vector<std::uint8_t> out(dataSize);
    int ptr = sortTable[top];
    for (std::size_t i = 0; i < dataSize; ++i) {
        out[i] = src[2 + static_cast<std::size_t>(ptr)];
        ptr = sortTable[static_cast<std::size_t>(ptr)];
    }
    return out;
}

std::uint16_t readU16(const std::vector<std::uint8_t>& data, std::size_t off) {
    if (off + 2 > data.size()) {
        throw std::runtime_error("Cocotte: truncated block header");
    }
    return static_cast<std::uint16_t>(data[off]) |
           static_cast<std::uint16_t>(data[off + 1] << 8);
}

} // namespace

std::vector<std::uint8_t> cocotteDecode(const std::vector<std::uint8_t>& input) {
    std::vector<std::uint8_t> output;
    QSModel model(257, 12, 2000, kInitFreq.data());
    std::array<std::uint8_t, 256> mtfTable{};
    for (int i = 0; i < 256; ++i) {
        mtfTable[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(i);
    }

    std::size_t cursor = 0;
    while (cursor < input.size()) {
        if (cursor + 4 >= input.size()) {
            throw std::runtime_error("Cocotte: truncated block");
        }
        std::uint16_t srcBlock = readU16(input, cursor);
        std::uint16_t dstBlock = readU16(input, cursor + 2);
        if (srcBlock <= 4 || dstBlock == 0) {
            throw std::runtime_error("Cocotte: invalid block size");
        }
        if (cursor + srcBlock > input.size()) {
            throw std::runtime_error("Cocotte: block exceeds input");
        }

        std::size_t compSize = srcBlock - 4;
        std::size_t decompSize = static_cast<std::size_t>(dstBlock) + 2;
        std::vector<std::uint8_t> block;
        block.reserve(decompSize);

        if (compSize == decompSize) {
            block.assign(input.begin() + static_cast<std::ptrdiff_t>(cursor + 4),
                         input.begin() + static_cast<std::ptrdiff_t>(cursor + 4 + compSize));
            model = QSModel(257, 12, 2000, kInitFreq.data());
        } else {
            RangeDecoder decoder(input.data() + cursor + 4, compSize);
            while (!decoder.eof()) {
                int lt = decoder.decodeCulShift(12);
                int ch = model.getSym(lt);
                if (ch == 256) {
                    break;
                }
                block.push_back(static_cast<std::uint8_t>(ch));
                int sy = 0;
                int freqLt = 0;
                model.getFreq(ch, sy, freqLt);
                decoder.decodeUpdate(sy, freqLt, 1 << 12);
                model.update(ch);
            }
            int sy = 0;
            int lt = 0;
            model.getFreq(256, sy, lt);
            decoder.decodeUpdate(sy, lt, 1 << 12);

            if (block.size() < decompSize) {
                block.resize(decompSize, 0);
            } else if (block.size() > decompSize) {
                block.resize(decompSize);
            }
        }

        const bool debug = std::getenv("SR_DEBUG_COCOTTE") != nullptr;
        if (debug) {
            std::fprintf(stderr, "block cursor=%zu src=%u dst=%u comp=%zu decomp=%zu top=%02x%02x\n",
                         cursor, srcBlock, dstBlock, compSize, decompSize, block[1], block[0]);
            std::fprintf(stderr, "  pre-mtf:");
            for (std::size_t i = 0; i < block.size() && i < 16; ++i) {
                std::fprintf(stderr, " %02x", block[i]);
            }
            std::fprintf(stderr, "\n");
        }

        mtfDecode(block, decompSize, mtfTable);
        if (debug) {
            std::fprintf(stderr, "  post-mtf:");
            for (std::size_t i = 0; i < block.size() && i < 16; ++i) {
                std::fprintf(stderr, " %02x", block[i]);
            }
            std::fprintf(stderr, "\n");
        }
        auto decoded = bwtDecode(block, decompSize);
        if (debug) {
            std::fprintf(stderr, "  post-bwt:");
            for (std::size_t i = 0; i < decoded.size() && i < 16; ++i) {
                std::fprintf(stderr, " %02x", decoded[i]);
            }
            std::fprintf(stderr, "\n");
        }
        output.insert(output.end(), decoded.begin(), decoded.end());
        cursor += srcBlock;
    }

    return output;
}

} // namespace sr
