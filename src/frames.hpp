// Read-only block source shared by all methods in the compression experiment.
// One cached frame per query. A probe can decode at most one frame.
#include <zstd.h>
struct BlockSource {
    int n = 0, step = 0, loaded = -1;
    const double *raw = nullptr;
    vector<unsigned char> data;
    vector<size_t> starts;
    array<double, 512> scratch;
    ZSTD_DCtx *decoder = ZSTD_createDCtx();
    LL probes = 0, decodes = 0, zbytes = 0;
    BlockSource() { assert(decoder); }
    ~BlockSource() { ZSTD_freeDCtx(decoder); }
    BlockSource(const BlockSource &) = delete;
    BlockSource &operator=(const BlockSource &) = delete;
    void reset() {
        probes = decodes = zbytes = 0;
        loaded = -1;
    }
    void prepare(const vd &src, int count) {
        n = (int)src.size();
        step = count;
        reset();
        assert(step == 0 || step == 64 || step == 512);
        data.clear();
        starts.clear();
        raw = nullptr;
        if (!step) {
            raw = src.data();
            return;
        }
        static_assert(sizeof(size_t) == 8 && sizeof(double) == 8);
        auto *c = ZSTD_createCCtx();
        assert(c);
        data.reserve((size_t)n * 8);
        vector<unsigned char> buffer(ZSTD_compressBound(step * 8));
        for (int i = 0; i < n; i += step) {
            const size_t chunk = size_t(min(step, n - i)) * 8;
            const auto r =
                ZSTD_compressCCtx(c, buffer.data(), buffer.size(), src.data() + i, chunk, 1);
            assert(!ZSTD_isError(r));
            starts.push_back(data.size());
            data.insert(data.end(), buffer.begin(), buffer.begin() + r);
        }
        starts.push_back(data.size());
        ZSTD_freeCCtx(c);
        for (int i = 0; i < n; i += step)
            assert(memcmp(get(i), src.data() + i, size_t(min(step, n - i)) * 8) == 0);
        assert(size_t(decodes) + 1 == starts.size());
        reset();
    }
    LL bytes() const { return step ? data.size() + 8 * starts.size() : LL(n) * 8; }
    const double *get(int base) {
        assert(0 <= base && base < n && base % 64 == 0);
        ++probes;
        if (!step)
            return raw + base;
        const int h = base / step;
        if (h != loaded) {
            const auto off = starts[h], len = starts[h + 1] - off;
            const size_t count =
                ZSTD_decompressDCtx(decoder, scratch.data(), 8 * step, data.data() + off, len);
            assert(count == 8u * min(step, n - h * step)); // Includes an error check.
            loaded = h;
            ++decodes;
            zbytes += len;
        }
        return scratch.data() + (base - h * step);
    }
    uint64_t mask(int base, double t) {
        const auto *p = get(base);
        uint64_t bits = 0;
        const int len = min(n - base, 64);
        int j = 0;
#ifdef __AVX2__
        auto threshold = _mm256_set1_pd(t);
        if (len == 64) {
#pragma GCC unroll 16
            for (; j < 64; j += 4)
                bits |= uint64_t(_mm256_movemask_pd(
                            _mm256_cmp_pd(_mm256_loadu_pd(p + j), threshold, _CMP_LE_OQ)))
                        << j;
            return bits;
        }
#endif
        for (; j < len; ++j)
            bits |= uint64_t(p[j] <= t) << j;
        return bits;
    }
    void all(double t, int k, Out &o) {
        airshort::Sink sink{k, o};
        for (int base = 0; base < n; base += 64)
            sink.add(mask(base, t), base);
        if (sink.start >= 0)
            o.emplace_back(sink.start, sink.last);
    }
};
static BlockSource blocks;
