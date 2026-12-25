// What follows what (improved mode ONEOCR_LEXICON=1, off by default; research/program3/README.md): how much more often one
// word follows another than its frequency says, and, for Japanese and Chinese, how likely a character is after the two
// before it. Counted in public web text (FineWeb, FineWeb-2: ODC-BY 1.0) by research/program3; the file is wordseq.oolx in
// the model folder. Without it the mode works with single words only. Included by core/lexicon.inc.

struct SeqTab {  // ascending keys in blocks of 32, each entry with `w` values
    uint32_t m = 0, w = 0, nb = 0;
    const u8 *first = nullptr, *off = nullptr, *b = nullptr;
    template <class T>
    static T at(const u8* p, size_t i) {
        T v;
        std::memcpy(&v, p + i * sizeof(T), sizeof(T));
        return v;
    }
    bool init(const u8* p, size_t n) {
        if (n < 16) return false;
        m = at<uint32_t>(p, 0), w = at<uint32_t>(p, 1), nb = at<uint32_t>(p, 2);
        const size_t h = 16 + (size_t)12 * nb + 4;
        if (h > n || nb != (m + 31) / 32 || w > 4) return false;
        first = p + 16, off = first + (size_t)8 * nb, b = off + (size_t)4 * nb + 4;
        return h + at<uint32_t>(off, nb) <= n;
    }
    const u8* find(uint64_t k) const {  // the entry's values
        uint32_t lo = 0, hi = nb;  // the last block that starts at or before k
        while (lo < hi) {
            const uint32_t mid = (lo + hi) / 2;
            if (at<uint64_t>(first, mid) <= k) lo = mid + 1; else hi = mid;
        }
        if (!lo) return nullptr;
        uint64_t x = at<uint64_t>(first, --lo);
        const u8 *q = b + at<uint32_t>(off, lo), *e = b + at<uint32_t>(off, lo + 1);
        for (bool head = true; q < e; q += w, head = false) {
            if (!head) {
                uint64_t d = 0;
                for (int s = 0; q < e; s += 7) {
                    const u8 c = *q++;
                    d |= (uint64_t)(c & 127) << s;
                    if (!(c & 128)) break;
                }
                x += d;
            }
            if (x == k) return q + w <= e ? q : nullptr;
            if (x > k) return nullptr;
        }
        return nullptr;
    }
};
struct SeqChars {  // a language's characters: ln p(c | the two before it), backed off
    std::vector<uint32_t> cp;
    const u8 *p = nullptr, *bo = nullptr;
    SeqTab t2, t3;
    int id(uint32_t c) const {
        auto i = std::lower_bound(cp.begin(), cp.end(), c);
        return i != cp.end() && *i == c ? (int)(i - cp.begin()) : -1;
    }
    float ln(int a, int b, int c) const {  // -1: none
        if (c < 0) return -14.f;
        float o = 0;
        const u8* v;
        if (b >= 0) {
            const uint64_t bc = (uint64_t)b << 14 | (uint64_t)c;
            if (a >= 0 && (v = t2.find((uint64_t)a << 14 | (uint64_t)b))) {
                const u8* t = t3.find((uint64_t)a << 28 | bc);
                if (t) return -(float)*t / 10.f;
                o = (float)(int8_t)v[1] / 10.f;
            }
            if ((v = t2.find(bc))) return o - (float)v[0] / 10.f;
            o += (float)(int8_t)bo[b] / 10.f;
        }
        return o - (float)p[c] / 10.f;
    }
};
// A file's bytes, mapped or read (map_file in core/lexmode.inc)
struct Blob {
    std::shared_ptr<const void> keep;
    const u8* p = nullptr;
    size_t n = 0;
    const u8& operator[](size_t i) const { return p[i]; }
    const u8* data() const { return p; }
    size_t size() const { return n; }
};
struct Sequences {
    Blob buf;
    SeqTab word, wvi;  // English word pairs, Vietnamese ones
    SeqChars ja, zh;
    bool load(const Blob& f) {
        buf = f;
        if (buf.size() < 12 || std::memcmp(buf.data(), "OOLC0001", 8) != 0) return false;
        uint32_t n = SeqTab::at<uint32_t>(&buf[8], 0);
        size_t o = 12;
        for (; n; n--) {
            if (o + 8 > buf.size()) return false;
            const std::string name((const char*)&buf[o], strnlen((const char*)&buf[o], 4));
            const size_t len = SeqTab::at<uint32_t>(&buf[o + 4], 0);
            const u8* d = &buf[o] + 8;
            if (o + 8 + len > buf.size() || len < 8) return false;
            o += 8 + len;
            if (name == "word") {
                if (!word.init(d, len) || word.w != 1) return false;
                continue;
            }
            if (name == "wvi") {
                if (!wvi.init(d, len) || wvi.w != 1) return false;
                continue;
            }
            const std::string l = name.substr(1);
            SeqChars* S = l == "ja" ? &ja : l == "zh" ? &zh : nullptr;
            if (!S) continue;
            if (name[0] == 'c') {
                const size_t c = SeqTab::at<uint32_t>(d, 0);
                if (4 + 6 * c > len) return false;
                S->cp.resize(c);
                std::memcpy(S->cp.data(), d + 4, 4 * c);
                S->p = d + 4 + 4 * c, S->bo = S->p + c;
            } else if (!(name[0] == '2' ? S->t2 : S->t3).init(d, len) || (name[0] == '2' ? S->t2.w != 2 : S->t3.w != 1)) {
                return false;
            }
        }
        return true;
    }
};
// The characters the CJK sequences are made of
static inline bool seq_cjk(uint32_t c) { return (c >= 0x3040 && c < 0x3100 && c != 0x30FB) || (c >= 0x3400 && c < 0xA000) || (c >= 0x3005 && c <= 0x3007); }
