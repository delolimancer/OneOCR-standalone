// Dictionary decoding (improved mode ONEOCR_LEXICON=1, off by default; research/program2/README.md): the words the
// recognizer was unsure of are searched again in the frames they were read from, along a trie of real words, and a word
// of the page's languages replaces the reading when the model's own scores plus the word prior say so. The technique is
// Tesseract's (its word DAWGs steer the CTC beam); no model runs again. Included by oneocr_native.cpp.
//
// The search (lx_line) runs while the line's log probabilities are still there and keeps only a short list per doubtful
// word; the choice (lx_choose) is made when the whole page is read, with the page's language mixture.

#include "ngram.inc"

struct LexAhead {  // (core/joint.inc)
    std::mutex mu;
    std::map<int, std::vector<u8>> at;
    const std::vector<u8>& get(const struct Lexicon& X, int lang);
};
struct Lexicon {
    LexAhead ahead;
    Blob buf;
    int nlang = 0, nlab = 0;
    uint32_t nnode = 0, nterm = 0, npair = 0;
    std::vector<uint32_t> lower, upper;
    const u8 *label = nullptr, *pl = nullptr, *pv = nullptr;
    struct Bits {
        const uint64_t* w = nullptr;
        size_t nw = 0;
        std::vector<uint32_t> r;  // ones before each word
        void init(const uint64_t* p, size_t n) {
            w = p, nw = (n + 63) / 64;
            r.resize(nw + 1);
            uint32_t s = 0;
            for (size_t i = 0; i < nw; i++) r[i] = s, s += pop(w[i]);
            r[nw] = s;
        }
        static uint32_t pop(uint64_t x) {
            x = x - ((x >> 1) & 0x5555555555555555ull);
            x = (x & 0x3333333333333333ull) + ((x >> 2) & 0x3333333333333333ull);
            return (uint32_t)((((x + (x >> 4)) & 0x0f0f0f0f0f0f0f0full) * 0x0101010101010101ull) >> 56);
        }
        bool get(size_t i) const { return w[i >> 6] >> (i & 63) & 1; }
        uint32_t rank(size_t i) const {  // ones in [0, i)
            uint64_t m = i & 63 ? w[i >> 6] & ((1ull << (i & 63)) - 1) : 0;
            return r[i >> 6] + pop(m);
        }
        size_t select(uint32_t k) const {  // position of the k-th one (from 0)
            size_t lo = std::upper_bound(r.begin(), r.end(), k) - r.begin() - 1;
            uint64_t x = w[lo];
            for (uint32_t j = k - r[lo]; j; j--) x &= x - 1;
            size_t b = 0;
            while (!(x >> b & 1)) b++;
            return lo * 64 + b;
        }
    } child, last, term, plast;
    Sequences seq;  // (core/ngram.inc)
    float pair(uint32_t a, uint32_t b) const {  // terminal nodes: ln p(b | a) - ln p(b)
        if (!seq.word.m || !a || !b) return 0;
        const uint64_t x = (uint64_t)term.rank(a) << 21;
        const u8* v = seq.word.find(x | term.rank(b));
        if (!v) v = seq.word.find(x | 0x1FFFFF);
        return v ? (float)(int8_t)*v / 10.f : 0.f;
    }
    float pair_vi(uint32_t a, uint32_t b) const {  // the same for Vietnamese
        if (!a || !b) return 0;
        const uint64_t x = (uint64_t)term.rank(a) << 21;
        const u8* v = seq.wvi.find(x | term.rank(b));
        if (!v) v = seq.wvi.find(x | 0x1FFFFF);
        return v ? (float)(int8_t)*v / 10.f : 0.f;
    }
    int lang(const char* n) const {  // a language's number, -1: not in the list
        for (int i = 0; i < nlang; i++)
            if (std::strncmp((const char*)&buf[28 + 4 * (size_t)i], n, 4) == 0) return i;
        return -1;
    }

    bool load(const Blob& f) {
        const u8* p = f.p;
        const size_t n = f.n;
        if (n < 28 || std::memcmp(p, "OOLX0001", 8) != 0) return false;
        uint32_t h[5];
        std::memcpy(h, p + 8, 20);
        nlang = (int)h[0], nlab = (int)h[1], nnode = h[2], nterm = h[3], npair = h[4];
        if (nlang < 1 || nlang > 64 || nlab < 1 || nlab > 254 || !nnode || !nterm) return false;
        auto words = [](size_t k) { return (k + 63) / 64 * 8; };
        size_t a = 28 + (size_t)4 * nlang + (size_t)8 * nlab;
        a = (a + 7) / 8 * 8;
        size_t lab = a, bc = lab + ((size_t)nnode + 7) / 8 * 8, bl = bc + words(nnode), bt = bl + words(nnode),
               bp = bt + words(nnode), bpl = bp + words(npair), bpv = bpl + npair;
        if (bpv + npair != n) return false;
        buf = f;
        lower.resize(nlab), upper.resize(nlab);
        for (int i = 0; i < nlab; i++) {
            std::memcpy(&lower[i], &buf[28 + 4 * (size_t)nlang + 8 * (size_t)i], 4);
            std::memcpy(&upper[i], &buf[32 + 4 * (size_t)nlang + 8 * (size_t)i], 4);
        }
        label = &buf[lab], pl = &buf[bpl], pv = &buf[bpv];
        child.init((const uint64_t*)&buf[bc], nnode), last.init((const uint64_t*)&buf[bl], nnode);
        term.init((const uint64_t*)&buf[bt], nnode), plast.init((const uint64_t*)&buf[bp], npair);
        return true;
    }
    // children of a node: [a, b) (labels ascending)
    void kids(uint32_t v, uint32_t& a, uint32_t& b) const {
        if (!child.get(v)) return void(a = b = 0);
        uint32_t g = child.rank(v);
        a = (uint32_t)last.select(g) + 1, b = (uint32_t)last.select(g + 1) + 1;
    }
    uint32_t step(uint32_t v, int c) const {  // 0: no such child (the root is nobody's child)
        uint32_t a, b;
        kids(v, a, b);
        const u8* q = std::lower_bound(label + a, label + b, (u8)c);
        return q != label + b && *q == c ? (uint32_t)(q - label) : 0;
    }
    uint32_t find(const std::vector<int>& w) const {
        uint32_t v = 0;
        for (int c : w)
            if (c < 0 || !(v = step(v, c))) return 0;
        return v && term.get(v) ? v : 0;
    }
    // the words that are w but for their marks (bare: label -> the letter without marks); at most `most`
    void marked(const std::vector<int>& w, const std::vector<int>& bare, size_t most, std::vector<std::vector<int>>& out) const {
        std::vector<int> cur;
        std::function<void(uint32_t)> go = [&](uint32_t v) {
            if (out.size() >= most) return;
            if (cur.size() == w.size()) {
                if (term.get(v)) out.push_back(cur);
                return;
            }
            uint32_t a, b;
            kids(v, a, b);
            const int c = bare[(size_t)w[cur.size()]];
            for (; a < b; a++)
                if (bare[label[a]] == c) cur.push_back(label[a]), go(a), cur.pop_back();
        };
        if (!w.empty()) go(0);
    }
    // ln p of the word at terminal node v per language (dflt where the language does not have it)
    void probs(uint32_t v, float dflt, float* out) const {
        for (int i = 0; i < nlang; i++) out[i] = dflt;
        uint32_t t = term.rank(v);
        size_t k = t ? plast.select(t - 1) + 1 : 0;
        for (;; k++) {
            out[pl[k]] = -(float)pv[k] / 10.f;
            if (plast.get(k)) break;
        }
    }
};

// The recognizer's classes in the lexicon's terms (per profile)
enum { LX_NONE = -1, LX_SPACE = -2, LX_OTHER = -3, LX_FAR = -4 };  // blank / trash, space, anything that is not a listed
                                                                   // letter, a character of another script
struct LexMap {
    const Lexicon* lx = nullptr;
    std::map<uint32_t, int> chr;             // character -> class
    int trash = -1, space = -1;              // a run of the trash class is read as a space
    std::vector<int16_t> lab;                // class -> label or LX_*
    std::vector<int> key;                    // class that has no label -> -10 - its character (see lx_key_of)
    std::vector<int> base;                   // (another script's recognizer) label -> the label it has for it: without marks
    std::map<int, int> alike;                // (another script's recognizer) key of a character it does not have -> of the closest one
    std::map<uint32_t, uint32_t> same;       // (another script's recognizer) its letters that look like a Latin one
    std::vector<std::array<int, 2>> cls;     // label -> class id of the lower / upper case letter (-1: none)
    std::vector<u8> up;                      // LXC_*
};
enum { LXC_NONE = 0, LXC_UPPER = 1, LXC_DIGIT = 2, LXC_AT = 3, LXC_DOT = 4 };  // upper case letter, digit, @, full stop

struct LexCand {
    uint32_t node;
    float lp;               // ln p of the word in the window's frames (forward algorithm)
    std::vector<i64> ids;   // class ids, with case, as this word would have been read there
};
struct LexWord {            // one doubtful stretch of the line
    int r0, r1;             // greedy runs [r0, r1)
    int kind;               // 0: a run of letters; 1: letters with one other character between / beside them; 2: a space
    float lp;               // ln p of the reading
    std::vector<uint32_t> node;  // its words in the trie (0: not a word), one per letter run
    std::vector<int> len;        // and their lengths
    std::vector<LexCand> c;
};
struct LexWin {             // every letter run, for the page's language mixture and word counts
    int r0, r1;
    uint32_t node;
    bool sure;
    std::string key;        // its labels
};
struct LexLine {
    std::vector<LexWord> words;
    std::vector<LexWin> wins;
    struct Alt {
        int run, id;  // a character run of the reading could also be this class
        float m;      // ln p of it less that of the reading
    };
    std::vector<Alt> alt;  // (CJK recognizer only)
};
struct LexSub {             // a chosen word: greedy runs [r0, r1) are replaced by these class ids
    int r0, r1, kind;
    float gain, loss;
    std::vector<i64> ids;
};

struct LexCfg {  // chosen on the development halves (research/program2/README.md)
    int width = 24, keep = 8;
    float sure = -0.4f;  // ln p of a reading that counts as evidence of the page's language
    float reach = 9.f, loss = 5.5f;
    float lam = 0.5f, p0 = -6.f, plen = 2.6f, known = -16.5f;
    float delta = 0.f, dshort = 1.5f, dodd = 2.5f, djoin = 3.0f;  // least gain: a word, one of up to 3 letters, kinds 1, 2
    float maxloss = 5.0f;   // most model evidence overruled
    float repeat = -99.f;                                           // least prior of a word read the same way twice
    float pair = 1.f, code = 0.f, space = 4.f, comma = 4.f, mark = 4.f;  // weight of the word pairs; cost of a letter next to digits (0: as a word), of a space, of . and , , of any other mark
    // how common a word is counts no further than this ln p where the language has no word pairs (all but English)
    float cap = 0.f;
    float freq(float m, float pair, float en) const { return m > cap ? en * m + (1 - en) * cap + pair : m + pair; }
    float oov = 40.f, unk = 0.15f;                                  // more gain per unknown word of the page above `unk`
};

static inline float lx_add(float a, float b) {
    if (a < b) std::swap(a, b);
    return b < a - 20.f ? a : a + std::log1p(std::exp(b - a));
}

struct LxFrame {
    int n = 0;
    int lab[16];
    float v[16];
    float blank, fl, mx;       // mx: the best class
    double p[16], pb, pf;      // the same as probabilities relative to the best class
    float up[16], lo[16];      // the best upper / lower case class of the label
};
static const float LX_NI = -1e30f;

static inline float lx_max(const float* row, int C) {  // (eight lanes: compilers make SIMD of it on every target)
    float m[8];
    int c = 8;
    if (C < 8) {
        float x = row[0];
        for (int k = 1; k < C; k++) x = std::max(x, row[k]);
        return x;
    }
    for (int k = 0; k < 8; k++) m[k] = row[k];
    for (; c + 8 <= C; c += 8)
        for (int k = 0; k < 8; k++) m[k] = m[k] < row[c + k] ? row[c + k] : m[k];
    float x = m[0];
    for (int k = 1; k < 8; k++) x = std::max(x, m[k]);
    for (; c < C; c++) x = std::max(x, row[c]);
    return x;
}

// One frame as folded label scores: the classes within `reach` of the best one (at most 16), the blank apart; what is
// not listed scores fl
static void lx_frame(const float* row, int C, const LexMap& M, float mx, float reach, LxFrame& f) {
    float th = mx - reach;
    static thread_local std::vector<int> ids;
    if ((int)ids.size() < C) ids.resize((size_t)C);
    int *id = ids.data(), n = 0;
    auto put = [&](int c) {
        if (row[c] >= th) id[n++] = c;
    };
    int c = 0;
    for (; c + 16 <= C; c += 16) {
        int any = 0;
        for (int k = 0; k < 16; k++) any |= row[c + k] >= th;
        if (any)
            for (int k = 0; k < 16; k++) put(c + k);
    }
    for (; c < C; c++) put(c);
    auto more = [&](int x, int y) { return row[x] != row[y] ? row[x] > row[y] : x < y; };
    if (n > 16) std::nth_element(id, id + 16, id + n, more), n = 16;
    std::sort(id, id + n, more);
    f.mx = mx, f.fl = th - 1.f, f.blank = LX_NI, f.n = 0;
    for (int k = 0; k < n; k++) {
        int l = M.lab[(size_t)id[k]];
        float v = row[id[k]];
        if (l == LX_NONE) {
            f.blank = v;
            continue;
        }
        const bool upper = l >= 0 && M.up[(size_t)id[k]] == LXC_UPPER;
        if (l < 0) l = M.key[(size_t)id[k]];  // another character
        int j = 0;
        while (j < f.n && f.lab[j] != l) j++;
        if (j < f.n) f.v[j] = lx_add(f.v[j], v);
        else f.lab[f.n] = l, f.up[f.n] = f.lo[f.n] = LX_NI, f.v[f.n++] = v;
        float& z = upper ? f.up[j] : f.lo[j];
        z = std::max(z, v);
    }
    if (f.blank == LX_NI) f.blank = f.fl;
    for (int k = 0; k < f.n; k++) f.p[k] = std::exp((double)(f.v[k] - mx));
    f.pb = std::exp((double)(f.blank - mx)), f.pf = std::exp((double)(f.fl - mx));
}
static inline float lx_at(const LxFrame& f, int l) {
    for (int k = 0; k < f.n; k++)
        if (f.lab[k] == l) return f.v[k];
    return f.fl;
}

static inline double lx_prob(const LxFrame& f, int l) {
    for (int k = 0; k < f.n; k++)
        if (f.lab[k] == l) return f.p[k];
    return f.pf;
}

// ln p of the labels w in frames F[0, T); `path`: the frames' best classes summed (the probabilities are relative to it)
static float lx_forward(const LxFrame* F, int T, const int* w, int n, float path) {
    static thread_local std::vector<double> st;
    st.assign((size_t)2 * (n + 1), 0.0);
    double *b = st.data(), *s = b + n + 1;
    b[0] = 1;
    for (int t = 0; t < T; t++) {
        const LxFrame& f = F[t];
        double pb0 = b[0], ps0 = 0;  // the prefix one shorter, at the frame before
        b[0] *= f.pb;
        int hi = std::min(n, t + 1);
        for (int i = 1; i <= hi; i++) {
            double in = i > 1 && w[i - 2] == w[i - 1] ? pb0 : pb0 + ps0;
            pb0 = b[i], ps0 = s[i];
            double all = in + ps0;
            s[i] = all > 0 ? all * lx_prob(f, w[i - 1]) : 0;
            b[i] = (pb0 + ps0) * f.pb;
        }
    }
    double r = b[n] + s[n];
    return r > 1e-300 ? (float)std::log(r) + path : -700.f;
}

struct LxBeam {
    uint32_t node, a, b;  // trie node, its children [a, b) (a == 1, b == 0: not looked up yet)
    double bl, sy;        // p of the prefix ending in a blank / in its last symbol, relative to the best path
    int len;
    u8 w[40];
};

// The words of the trie in frames F[0, T), best first: prefix beam search along the trie. A prefix is dropped as soon
// as it is `budget` below the best path so far: no completion of it can come back.
static void lx_search(const Lexicon& X, const LexCfg& cf, const LxFrame* F, int T, float budget, int minlen,
                      std::vector<LxBeam>& out) {
    static thread_local std::vector<LxBeam> B, N;
    B.clear();
    B.push_back({0, 1, 0, 1.0, 0.0, 0, {0}});
    int tab[256];
    const double lim = std::exp(-(double)budget);
    for (int t = 0; t < T; t++) {
        const LxFrame& f = F[t];
        N.clear();
        std::memset(tab, -1, sizeof tab);
        auto slot = [&](const LxBeam& p, uint32_t node, int c) -> LxBeam& {
            uint32_t h = (node * 2654435761u) >> 24;
            while (tab[h] >= 0) {
                if (N[(size_t)tab[h]].node == node) return N[(size_t)tab[h]];
                h = (h + 1) & 255;
            }
            tab[h] = (int)N.size();
            N.push_back(p);
            LxBeam& q = N.back();
            q.bl = q.sy = 0;
            if (c >= 0) q.node = node, q.a = 1, q.b = 0, q.w[q.len++] = (u8)c;
            return q;
        };
        for (LxBeam& p : B) {
            double tot = p.bl + p.sy;
            if (tot * f.pb >= lim) slot(p, p.node, -1).bl += tot * f.pb;
            int lc = p.len ? p.w[p.len - 1] : -1;
            for (int k = 0; k < f.n; k++) {
                int l = f.lab[k];
                double in = tot;
                if (l < 0) continue;
                if (l == lc) {
                    if (p.sy * f.p[k] >= lim) slot(p, p.node, -1).sy += p.sy * f.p[k];
                    in = p.bl;
                }
                if (in * f.p[k] < lim || p.len >= 39 || N.size() >= 200) continue;
                if (p.a == 1 && p.b == 0) X.kids(p.node, p.a, p.b);
                const u8 *e = X.label + p.b, *q0 = std::lower_bound(X.label + p.a, e, (u8)l);
                if (p.a >= p.b || q0 == e || *q0 != l) continue;
                slot(p, (uint32_t)(q0 - X.label), l).sy += in * f.p[k];
            }
        }
        if ((int)N.size() > cf.width) {
            std::nth_element(N.begin(), N.begin() + cf.width, N.end(), [](const LxBeam& a, const LxBeam& b) {
                return a.bl + a.sy != b.bl + b.sy ? a.bl + a.sy > b.bl + b.sy : a.node < b.node;
            });
            N.resize((size_t)cf.width);
        }
        B.swap(N);
        if (B.empty()) break;
    }
    out.clear();
    for (const LxBeam& p : B)
        if (p.len >= minlen && X.term.get(p.node) && p.bl + p.sy >= lim) out.push_back(p);
    std::sort(out.begin(), out.end(), [](const LxBeam& a, const LxBeam& b) {
        return a.bl + a.sy != b.bl + b.sy ? a.bl + a.sy > b.bl + b.sy : a.node < b.node;
    });
}

// Class ids (with case) of the word w in frames [f0, f1): its best alignment, then per letter the stronger case there;
// a letter that no frame shows in either case takes the case of the reading
static void lx_realize(const float* lp, int C, int f0, const LxFrame* F, int T, const LexMap& M, const u8* w, int n,
                       bool upper, std::vector<i64>& ids) {
    int N = 2 * n + 1;
    std::vector<float> sc((size_t)N, LX_NI), ns((size_t)N);
    std::vector<int> bp((size_t)N * T, 0);
    auto em = [&](int t, int j) { return j % 2 ? lx_at(F[t], w[j / 2]) : F[t].blank; };
    sc[0] = em(0, 0);
    if (N > 1) sc[1] = em(0, 1);
    for (int t = 1; t < T; t++) {
        for (int j = 0; j < N; j++) {
            float b = sc[(size_t)j];
            int k = j;
            if (j && sc[(size_t)j - 1] > b) b = sc[(size_t)j - 1], k = j - 1;
            if (j > 1 && j % 2 && w[j / 2] != w[j / 2 - 1] && sc[(size_t)j - 2] > b) b = sc[(size_t)j - 2], k = j - 2;
            ns[(size_t)j] = b + em(t, j), bp[(size_t)t * N + j] = k;
        }
        sc.swap(ns);
    }
    std::vector<std::array<float, 2>> best((size_t)n, {LX_NI, LX_NI});
    int j = sc[(size_t)N - 1] >= sc[(size_t)N - 2] ? N - 1 : N - 2;
    for (int t = T - 1; t >= 0; t--) {
        if (j % 2) {
            const float* row = lp + (size_t)(f0 + t) * C;
            for (int u = 0; u < 2; u++) {
                int c = M.cls[w[j / 2]][(size_t)u];
                if (c >= 0) best[(size_t)(j / 2)][(size_t)u] = std::max(best[(size_t)(j / 2)][(size_t)u], row[c]);
            }
        }
        j = bp[(size_t)t * N + j];
    }
    ids.resize((size_t)n);
    for (int i = 0; i < n; i++) {
        const std::array<int, 2>& c = M.cls[w[i]];
        float lo = best[(size_t)i][0], hi = best[(size_t)i][1];
        bool u = hi > lo;
        if (std::max(lo, hi) < -4.f) u = upper;
        if (c[u ? 1 : 0] < 0) u = !u;
        ids[(size_t)i] = c[u ? 1 : 0];
    }
}

// The doubtful words of a line: rs / re / rid: the greedy runs' first and last frames and class ids
#ifndef LX_PROF
#define LX_PROF(k)
#endif
static void lx_line(const Lexicon& X, const LexMap& M, const LexCfg& cf, const float* lp, const float* peak, int T, int C, const i64* rs,
                    const i64* re, const i64* rid, int nr, LexLine& out) {
    std::vector<LexWord>& words = out.words;
    std::vector<LexWin>& wins = out.wins;
    words.clear(), wins.clear();
    // tokens that are not prose stay as read: 3 or more digits, an @, www / http, a full stop between letters
    std::vector<char> code((size_t)nr, 0);
    for (int i = 0; i < nr;) {
        if (M.lab[(size_t)rid[i]] == LX_SPACE) {
            i++;
            continue;
        }
        int j = i, nd = 0;
        bool c = false;
        std::u32string t;
        for (; j < nr && M.lab[(size_t)rid[j]] != LX_SPACE; j++) {
            int u = M.up[(size_t)rid[j]], l = M.lab[(size_t)rid[j]];
            nd += u == LXC_DIGIT;
            c = c || u == LXC_AT || (u == LXC_DOT && j > i && j + 1 < nr && M.lab[(size_t)rid[j - 1]] >= 0 && M.lab[(size_t)rid[j + 1]] >= 0);
            t += l >= 0 ? (char32_t)X.lower[(size_t)l] : U'\1';
        }
        c = c || nd >= 3 || t.find(U"www") != t.npos || t.find(U"http") != t.npos;
        for (; i < j; i++) code[(size_t)i] = c;
    }
    auto lab = [&](int r) { return (int)M.lab[(size_t)rid[r]]; };
    std::vector<std::pair<int, int>> L;  // letter runs
    for (int i = 0; i < nr;) {
        if (lab(i) < 0) {
            i++;
            continue;
        }
        int j = i;
        while (j < nr && lab(j) >= 0) j++;
        L.emplace_back(i, j);
        i = j;
    }
    if (L.empty()) return;
    static thread_local std::vector<LxFrame> FL;
    static thread_local std::vector<LxBeam> found;
    if ((int)FL.size() < T) FL.resize((size_t)T);
    LX_PROF(0);
    std::vector<char> done((size_t)T, 0);  // frames are folded when a doubtful window needs them
    std::vector<float> path((size_t)T + 1, 0.f);
    for (int t = 0; t < T; t++) path[(size_t)t + 1] = path[(size_t)t] + peak[t];
    LX_PROF(1);
    auto window = [&](int a, int b, int& f0, int& f1) {
        f0 = a ? (int)re[a - 1] + 1 : 0, f1 = b < nr ? (int)rs[b] : T;
    };
    auto upper = [&](int a, int b) {
        int u = 0, n = 0;
        for (int i = a; i < b; i++)
            if (lab(i) >= 0) n++, u += M.up[(size_t)rid[i]] == LXC_UPPER;
        return u * 2 > n;
    };
    auto run = [&](int a, int b, int kind, int minlen, std::vector<uint32_t> nodes, std::vector<int> lens) {
        int f0, f1;
        window(a, b, f0, f1);
        if (f1 <= f0) return;
        std::vector<int> g;
        for (int i = a; i < b; i++) g.push_back(lab(i) >= 0 ? lab(i) : M.key[(size_t)rid[i]]);
        // the reading's best path alone is a lower bound of its probability: enough when nothing else can come within
        // `loss` of it
        const float whole = path[(size_t)f1] - path[(size_t)f0];
        float g0 = whole;
        auto certain = [&](float g) { return std::log1p(-std::min(std::exp(g), 0.9999999f)) < g - cf.loss; };
        bool sure = certain(g0);
        const LxFrame* F = FL.data() + f0;
        if (!sure) {
            for (int t = f0; t < f1; t++)
                if (!done[(size_t)t]) lx_frame(lp + (size_t)t * C, C, M, peak[t], cf.reach, FL[(size_t)t]), done[(size_t)t] = 1;
            g0 = lx_forward(F, f1 - f0, g.data(), (int)g.size(), whole);
            sure = certain(g0);
        }
        if (kind == 0) {
            std::string key;
            for (int l : g) key += (char)(u8)l;
            wins.push_back({a, b, nodes[0], sure || g0 > cf.sure, key});
        }
        if (sure || (int)g.size() < 2 || code[(size_t)a] || code[(size_t)b - 1]) return;
        LX_PROF(2);
        lx_search(X, cf, F, f1 - f0, whole - (g0 - cf.loss) + 0.5f, minlen, found);
        LX_PROF(3);
        LexWord W;
        W.r0 = a, W.r1 = b, W.kind = kind, W.lp = g0, W.node = std::move(nodes), W.len = std::move(lens);
        for (const LxBeam& q : found) {
            if ((int)W.c.size() >= cf.keep) break;
            if (kind == 0 && q.node == W.node[0]) continue;
            LexCand c;
            c.node = q.node;
            int w[40];
            for (int i = 0; i < q.len; i++) w[i] = q.w[i];
            c.lp = lx_forward(F, f1 - f0, w, q.len, whole);
            if (c.lp < g0 - cf.loss) continue;
            lx_realize(lp, C, f0, F, f1 - f0, M, q.w, q.len, upper(a, b), c.ids);
            W.c.push_back(std::move(c));
        }
        if (!W.c.empty()) words.push_back(std::move(W));
        LX_PROF(4);
    };
    for (size_t k = 0; k < L.size(); k++) {
        int a = L[k].first, b = L[k].second;
        std::vector<int> w;
        for (int i = a; i < b; i++) w.push_back(lab(i));
        uint32_t nd = w.size() < 40 ? X.find(w) : 0;
        if (w.size() < 40) run(a, b, 0, 2, {nd}, {(int)w.size()});
        // letters with one other character inside or beside them (tota1, I/e), or two words with a space between them
        if (k + 1 < L.size() && L[k + 1].first == b + 1 && lab(b) != LX_FAR) {
            int c = L[k + 1].first, d = L[k + 1].second;
            std::vector<int> w2;
            for (int i = c; i < d; i++) w2.push_back(lab(i));
            if (w.size() + w2.size() < 38) {
                bool sp = lab(b) == LX_SPACE;
                run(a, d, sp ? 2 : 1, 4, {nd, X.find(w2)}, {(int)w.size(), (int)w2.size()});
            }
        }
        if (w.size() >= 3 && w.size() < 38) {
            bool l1 = a > 0 && lab(a - 1) == LX_OTHER && (a == 1 || lab(a - 2) == LX_SPACE);
            bool r1 = b < nr && lab(b) == LX_OTHER && (b + 1 == nr || lab(b + 1) == LX_SPACE);
            if (l1 && M.up[(size_t)rid[a - 1]] == LXC_DIGIT) run(a - 1, b, 1, 4, {nd}, {(int)w.size()});
            if (r1 && M.up[(size_t)rid[b]] == LXC_DIGIT) run(a, b + 1, 1, 4, {nd}, {(int)w.size()});
        }
    }
}

// The page's language mixture, from the words read with certainty. Before any evidence: English 0.4, the other seven
// full lists 0.4 together, the smaller lists 0.2 together
static void lx_mixture(const Lexicon& X, const std::vector<const LexLine*>& lines, std::vector<float>& pi) {
    int n = X.nlang;
    std::vector<float> pr((size_t)n);
    std::vector<double> q((size_t)n, 0.0);
    pi.resize((size_t)n);
    for (int i = 0; i < n; i++) pi[(size_t)i] = i == 0 ? 0.4f : i < 8 ? 0.4f / 7 : 0.2f / (float)std::max(n - 8, 1);
    for (const LexLine* L : lines)
        for (const LexWin& w : L->wins) {
            if (!w.sure || !w.node || w.key.size() < 2) continue;
            X.probs(w.node, -16.f, pr.data());
            for (int i = 0; i < n; i++) q[(size_t)i] += 0.5 * std::max(pr[(size_t)i], -16.f);
        }
    double m = -1e300, t = 0;
    for (int i = 0; i < n; i++) q[(size_t)i] += std::log(pi[(size_t)i]), m = std::max(m, q[(size_t)i]);
    for (double& v : q) v = std::exp(v - m), t += v;
    for (int i = 0; i < n; i++) pi[(size_t)i] = (float)(0.9 * q[(size_t)i] / t + 0.1 * pi[(size_t)i]);
}
static float lx_mix(const Lexicon& X, const std::vector<float>& pi, uint32_t node, std::vector<float>& pr) {
    if (!node) return -99.f;
    X.probs(node, -99.f, pr.data());
    double t = 0;
    for (int i = 0; i < X.nlang; i++)
        if (pr[(size_t)i] > -98.f) t += (double)pi[(size_t)i] * std::exp((double)pr[(size_t)i]);
    return (float)std::log(t + 1e-40);
}

// The English share of lx_mix's sum m (pr as it left them)
static float lx_en(const std::vector<float>& pi, const std::vector<float>& pr, float m) {
    return m < -90 || pr[0] < -98.f ? 0.f : std::min(1.f, pi[0] * std::exp(pr[0] - m));
}

// The choice over the page (or the one line of a crop): per doubtful stretch the word that beats the reading
// page: the lines that show the page's languages, when they are not the same ones
static void lx_choose(const Lexicon& X, const LexCfg& cf, const std::vector<const LexLine*>& lines,
                      std::vector<std::vector<LexSub>>& out, const std::vector<const LexLine*>* page = nullptr) {
    std::vector<float> pi, pr((size_t)X.nlang);
    const std::vector<const LexLine*>& ev = page ? *page : lines;
    lx_mixture(X, ev, pi);
    std::map<std::string, int> count;
    int nsure = 0, nunk = 0;
    for (const LexLine* L : ev)
        for (const LexWin& w : L->wins) {
            count[w.key]++;
            if (w.sure && w.key.size() >= 4) nsure++, nunk += !w.node;
        }
    // a page whose certain words are often unknown is in a language the lexicon does not have (or is no prose): each
    // change must then win by more. A page of a listed language has 0 to 0.2 unknown, one of another 0.3 to 0.7.
    float p0 = cf.p0;
    float guard = cf.oov * std::max(0.f, ((float)nunk + 0.05f * 10) / ((float)nsure + 10) - cf.unk);
    auto mix = [&](uint32_t node) { return lx_mix(X, pi, node, pr); };
    auto prior = [&](float m, int len) { return lx_add(p0 - cf.plen * (float)len, m); };
    out.assign(lines.size(), {});
    for (size_t li = 0; li < lines.size(); li++) {
        std::vector<LexSub> all;
        for (const LexWord& W : lines[li]->words) {
            float g = 0;
            std::string key;
            for (size_t k = 0; k < W.node.size(); k++) g += prior(mix(W.node[k]), W.len[k]);
            if (W.kind == 0)
                for (const LexWin& w : lines[li]->wins)
                    if (w.r0 == W.r0 && w.r1 == W.r1 && count[w.key] >= 2) g = std::max(g, cf.repeat);
            if (W.kind == 1) g -= 4.f;
            if (W.kind == 0 && W.len[0] < 2) continue;
            LexSub best;
            best.gain = -1e30f;
            const LexCand* bc = nullptr;
            for (const LexCand& c : W.c) {
                int len = (int)c.ids.size();
                float m = mix(c.node);
                if (m <= std::max(cf.known, p0 - cf.plen * (float)len + 0.7f)) continue;
                float loss = W.lp - c.lp, gain = c.lp - W.lp + cf.lam * (prior(m, len) - g);
                float need = W.kind == 1 ? cf.dodd : W.kind == 2 ? cf.djoin : len <= 3 ? cf.dshort : cf.delta;
                if (loss > cf.maxloss || gain <= need + guard || gain <= best.gain) continue;
                best.gain = gain, best.loss = loss, bc = &c;
            }
            if (!bc) continue;
            best.r0 = W.r0, best.r1 = W.r1, best.kind = W.kind, best.ids = bc->ids;
            all.push_back(best);
        }
        std::stable_sort(all.begin(), all.end(), [](const LexSub& a, const LexSub& b) { return a.gain > b.gain; });
        for (LexSub& a : all) {
            bool clash = false;
            for (const LexSub& b : out[li]) clash = clash || (a.r0 < b.r1 && b.r0 < a.r1);
            if (!clash) out[li].push_back(std::move(a));
        }
        std::sort(out[li].begin(), out[li].end(), [](const LexSub& a, const LexSub& b) { return a.r0 < b.r0; });
    }
}

// ---------------------------------------------------------------- several readings of one line (core/consensus.inc)
// A reading keeps its frames as folded label scores; any text can then be scored in it with the CTC forward algorithm.
static const float LX_VIEW_LOSS = 9.f;
static const int LX_LOW = 8;
struct LexView {
    std::vector<LxFrame> F;
    float path = 0;  // the frames' best classes summed
    float low = 0, at = 0;  // the lowest sum over LX_LOW frames, the middle of these (0 to 1)
    bool sure = false;  // (a page's line) read with such certainty that nobody will ask: no frames
    const LexMap* M = nullptr;  // another script's recognizer: how it has the labels
};
// A page's line is not asked again when its reading has more than LX_SURE per word (Consensus: p_any)
static const float LX_SURE = -0.3f;
// (peak: the best class's score at each frame; frames outside [f0, f1) are left empty)
static void lx_view(const LexMap& M, const float* lp, int T, int C, const float* peak, LexView& V, int f0, int f1) {
    V.F.clear();
    V.F.resize((size_t)T);
    V.M = M.base.empty() ? nullptr : &M;
    for (int t = f0; t < f1; t++) lx_frame(lp + (size_t)t * C, C, M, peak[t], 14.f, V.F[(size_t)t]);
}
// A text as folded labels: a listed letter its label, any other character -10 - the character: the same in every recognizer
static int lx_key_of(const LexMap& M, uint32_t ch) {
    auto it = M.chr.find(ch);
    int l = it == M.chr.end() ? -1 : M.lab[(size_t)it->second];
    return l >= 0 ? l : -10 - (int)ch;
}
// The key as another script's recognizer has it
static inline int lx_key_in(const LexMap& M, int k) {
    if (k >= 0) return M.base[(size_t)k];
    auto a = M.alike.find(k);
    return a == M.alike.end() ? k : a->second;
}
static inline bool lx_key_has(const LexMap& M, int k) { return k > -10 || M.chr.count((uint32_t)(-10 - k)) != 0; }
// lx_forward over a whole line: only the prefixes within 1e-16 of the frame's most likely one are followed (a line has
// hundreds of frames and characters, of which a frame touches a few)
static float lx_view_score(const LexView& V, const std::vector<int>& text, bool drop = false) {
    std::vector<int> own;
    if (V.M) {  // a character that recognizer does not have: as the closest one or not seen at all
        bool lacks = false;
        for (int k : text) {
            const bool h = lx_key_has(*V.M, k);
            lacks = lacks || !h;
            if (h || !drop) own.push_back(k);
        }
        if (lacks && !drop) {
            const float a = lx_view_score(V, text, true);
            LexView const& W = V;
            float b = 0;
            {
                std::vector<int> t = text;
                bool all = true;
                for (int& k : t)
                    if (!lx_key_has(*V.M, k)) all = all && V.M->alike.count(k), k = lx_key_in(*V.M, k);
                b = all ? lx_view_score(W, t, true) : -700.f;
            }
            return std::max(a, b);
        }
        for (int& k : own) k = lx_key_in(*V.M, k);
    }
    const std::vector<int>& key = V.M ? own : text;
    const int T = (int)V.F.size(), n = (int)key.size();
    if (!T) return -700.f;
    static thread_local std::vector<double> st;
    st.assign((size_t)2 * (n + 2), 0.0);
    double *b = st.data(), *s = b + n + 2, scale = 0;
    b[0] = 1;
    int lo = 0, hi = 0;  // prefix lengths with a probability
    for (int t = 0; t < T; t++) {
        const LxFrame& f = V.F[(size_t)t];
        int h2 = std::min(n, hi + 1);
        double pb0 = 0, ps0 = 0, mx = 0;  // the prefix one shorter, at the frame before
        for (int i = lo; i <= h2; i++) {
            double in = 0;
            if (i) in = i > 1 && key[(size_t)i - 2] == key[(size_t)i - 1] ? pb0 : pb0 + ps0;
            pb0 = b[i], ps0 = s[i];
            double all = in + ps0;
            s[i] = i && all > 0 ? all * lx_prob(f, key[(size_t)i - 1]) : 0;
            b[i] = (pb0 + ps0) * f.pb;
            mx = std::max(mx, b[i] + s[i]);
        }
        if (!(mx > 0)) return -700.f;
        const double lim = mx * 1e-16;
        while (lo < h2 && b[lo] + s[lo] < lim) b[lo] = s[lo] = 0, lo++;
        while (h2 > lo && b[h2] + s[h2] < lim) b[h2] = s[h2] = 0, h2--;
        hi = h2;
        if (mx < 1e-100) {
            for (int i = lo; i <= hi; i++) b[i] *= 1e100, s[i] *= 1e100;
            scale += 1;
        }
    }
    double r = b[n] + s[n];
    return r > 0 ? (float)(std::log(r) - scale * 230.25850929940458 + V.path) : -700.f;
}
// lx_view_score of the many texts that differ from one text in one place: the sums over all alignments of what comes
// before the place and of what comes after it are kept, so that only the new letters are computed, and only at the frames
// where they can be
struct LxLocal {
    const LexView& V;
    const std::vector<int>& k;
    int T, n;
    double total = 0;
    std::vector<double> fb, fs, bs;  // [prefix length or letter][frame + 1]: before, ending in a blank / in the letter; after the letter at that frame
    std::map<int, std::vector<double>> pr;  // letter -> its probability at each frame
    bool ok = false;               // (false: numbers out of range, or another script's recognizer: lx_view_score)
    const double* prob(int l) {
        std::vector<double>& v = pr[l];
        if (v.empty()) {
            v.resize((size_t)T);
            for (int t = 0; t < T; t++) v[(size_t)t] = lx_prob(V.F[(size_t)t], l);
        }
        return v.data();
    }
    double* at(std::vector<double>& v, int i) { return v.data() + (size_t)i * (T + 1); }
    static double cut(double x) { return x < 1e-250 ? 0.0 : x; }
    // the columns of a letter l that follows the column (pb, ps), whose own letter is `same` as it or not; frames [a, e)
    void column(int l, bool same, const double* pb, const double* ps, double* cb, double* cs, int a, int e) {
        double b = 0, s = 0;
        const double* P = prob(l);
        cb[a] = cs[a] = 0;
        for (int t = a; t < e; t++) {
            const double in = pb[t] + (same ? 0.0 : ps[t]) + s;
            const double b1 = cut((b + s) * V.F[(size_t)t].pb);
            s = cut(in * P[t]);
            b = b1;
            cb[t + 1] = b, cs[t + 1] = s;
        }
    }
    LxLocal(const LexView& V_, const std::vector<int>& k_) : V(V_), k(k_), T((int)V_.F.size()), n((int)k_.size()) {
        if (V.M || !T || !n || V.path < -300.f) return;
        const size_t C = (size_t)(n + 2) * (T + 1);
        fb.assign(C, 0.0), fs.assign(C, 0.0), bs.assign(C, 0.0);
        double* z = at(fb, 0);
        z[0] = 1;
        for (int t = 0; t < T; t++) z[t + 1] = cut(z[t] * V.F[(size_t)t].pb);
        for (int i = 1; i <= n; i++) column(k[(size_t)i - 1], i > 1 && k[(size_t)i - 2] == k[(size_t)i - 1], at(fb, i - 1), at(fs, i - 1), at(fb, i), at(fs, i), 0, T);
        total = at(fb, n)[T] + at(fs, n)[T];
        if (!(total > 1e-200)) return;
        // bs(i)[t + 1]: the frames after t, when frame t is in letter i; bb: when it is in the blank behind letter i
        std::vector<double> nb((size_t)T + 1);
        for (int i = n; i >= 1; i--) {
            double *S = at(bs, i), *N = i < n ? at(bs, i + 1) : nullptr;
            const bool same = i < n && k[(size_t)i] == k[(size_t)i - 1];
            const double *P = prob(k[(size_t)i - 1]), *Q = N ? prob(k[(size_t)i]) : nullptr;
            nb[(size_t)T] = S[T] = i == n ? 1.0 : 0.0;
            for (int t = T - 1; t >= 1; t--) {  // (the state at frame t - 1)
                const double on = N ? Q[t] * N[t + 1] : 0.0, pb = V.F[(size_t)t].pb;
                nb[(size_t)t] = cut(pb * nb[(size_t)t + 1] + on);
                S[t] = cut(pb * nb[(size_t)t + 1] + P[t] * S[t + 1] + (same ? 0.0 : on));
            }
        }
        ok = true;
    }
    float own() const { return (float)(std::log(total) + V.path); }
    // k[0, p) + mid + k[q, n)
    float score(int p, int q, const std::vector<int>& mid) {
        static thread_local std::vector<double> w;
        const int m = (int)mid.size();
        const double *b = at(fb, p), *s = at(fs, p), *N = q < n ? at(bs, q + 1) : nullptr;
        // the first frame at which the prefix can be left and the last one at which the rest can begin
        const double lim = total * 1e-13;
        int a = 0, e = T;
        if (N) {
            double x = 0;
            e = 0;
            for (int t = 0; t < T; t++) x = std::max(x, b[t] + s[t]), e = x * N[t + 1] > lim ? t + 1 : e;
            x = 0, a = e;
            for (int t = e - 1; t >= 0; t--) x = std::max(x, N[t + 1]), a = x * (b[t] + s[t]) > lim ? t : a;
        } else {
            while (a < T && !(b[a] + s[a] > lim)) a++;
        }
        w.assign((size_t)4 * (T + 1), 0.0);
        double *c0 = w.data(), *c1 = c0 + T + 1, *d0 = c1 + T + 1, *d1 = d0 + T + 1;
        int last = p ? k[(size_t)p - 1] : -1000000;
        for (int i = 0; i < m; i++) {
            column(mid[(size_t)i], mid[(size_t)i] == last, b, s, d0, d1, a, e);
            last = mid[(size_t)i];
            std::swap(c0, d0), std::swap(c1, d1);
            b = c0, s = c1;
        }
        double r = 0;
        if (N) {
            const int l = k[(size_t)q];
            const double* P = prob(l);
            for (int t = a; t < e; t++) r += (b[t] + (l == last ? 0.0 : s[t])) * P[t] * N[t + 1];
        } else {
            r = b[T] + s[T];
        }
        return r > 0 ? (float)(std::log(r) + V.path) : -700.f;
    }
};
// Of a text's best alignment with the frames, per letter: how much more its upper case form was seen than the lower case one
static void lx_view_case(const LexView& V, const std::vector<int>& text, std::vector<float>& d) {
    const int T = (int)V.F.size(), n = (int)text.size(), N = 2 * n + 1;
    d.assign((size_t)n, 0.f);
    if (T < 2 || !n) return;
    std::vector<int> w = text;
    if (V.M)
        for (int& k : w) k = lx_key_in(*V.M, k);
    static thread_local std::vector<float> sc, ns;
    static thread_local std::vector<u8> bp;
    sc.assign((size_t)N, LX_NI), ns.resize((size_t)N), bp.assign((size_t)N * T, 0);
    std::vector<float> em((size_t)n);
    for (int t = 0; t < T; t++) {
        const LxFrame& f = V.F[(size_t)t];
        for (int i = 0; i < n; i++) em[(size_t)i] = lx_at(f, w[(size_t)i]);
        if (!t) {
            sc[0] = f.blank, sc[1] = em[0];
            continue;
        }
        for (int j = 0; j < N; j++) {
            float b = sc[(size_t)j];
            int k = 0;
            if (j && sc[(size_t)j - 1] > b) b = sc[(size_t)j - 1], k = 1;
            if (j > 1 && j % 2 && w[(size_t)(j / 2)] != w[(size_t)(j / 2 - 1)] && sc[(size_t)j - 2] > b) b = sc[(size_t)j - 2], k = 2;
            ns[(size_t)j] = b + (j % 2 ? em[(size_t)(j / 2)] : f.blank), bp[(size_t)t * N + j] = (u8)k;
        }
        sc.swap(ns);
    }
    std::vector<float> u((size_t)n, LX_NI), l((size_t)n, LX_NI);
    int j = sc[(size_t)N - 1] >= sc[(size_t)N - 2] ? N - 1 : N - 2;
    for (int t = T - 1; t >= 0; t--) {
        if (j % 2) {
            const LxFrame& f = V.F[(size_t)t];
            const size_t i = (size_t)(j / 2);
            for (int k = 0; k < f.n; k++)
                if (f.lab[k] == w[i]) u[i] = std::max(u[i], std::max(f.up[k], f.fl)), l[i] = std::max(l[i], std::max(f.lo[k], f.fl));
        }
        j -= bp[(size_t)t * N + j];
    }
    for (size_t i = 0; i < (size_t)n; i++)
        if (w[i] >= 0 && u[i] > LX_NI && l[i] > LX_NI) d[i] = std::min(std::max(u[i] - l[i], -8.f), 8.f);
}
// The other characters that a CJK line's runs could be
static void lx_alike(const LexMap& M, const float* lp, int C, const i64* rs, const i64* re, const i64* rid, int nf, LexLine& L) {
    for (int i = 0; i < nf; i++) {
        const int own = (int)rid[i];
        if (!seq_cjk((uint32_t)(-10 - M.key[(size_t)own]))) continue;
        float o = -1e30f;
        for (i64 t = rs[i]; t <= re[i]; t++) o = std::max(o, lp[(size_t)t * C + own]);
        if (o > -3e-4f) continue;
        const size_t n0 = L.alt.size();
        for (i64 t = rs[i]; t <= re[i]; t++) {
            const float *row = lp + (size_t)t * C, lim = o - 8.f;
            for (int c = 0; c < C; c++) {
                if (!(row[c] > lim) || c == own || !seq_cjk((uint32_t)(-10 - M.key[(size_t)c]))) continue;
                size_t k = n0;
                while (k < L.alt.size() && L.alt[k].id != c) k++;
                if (k == L.alt.size()) L.alt.push_back({i, c, row[c] - o});
                else L.alt[k].m = std::max(L.alt[k].m, row[c] - o);
            }
        }
        std::sort(L.alt.begin() + (long)n0, L.alt.end(), [](const LexLine::Alt& a, const LexLine::Alt& b) { return a.m > b.m; });
        if (L.alt.size() > n0 + 16) L.alt.resize(n0 + 16);
    }
}
// ln prior of a text: its letter runs as words, digits and other characters at a flat rate
struct LexPrior {
    float p = 0;
    int letters = 0;
    bool known = false;   // it has words and every one is in the list
    bool mixed = false;   // letters next to digits
};
static LexPrior lx_key_prior(const Lexicon& X, const LexMap& M, const LexCfg& cf, const std::vector<float>& pi,
                             const std::vector<int>& key) {
    LexPrior r;
    std::vector<float> pr((size_t)X.nlang);
    size_t n = key.size();
    int words = 0, unknown = 0;
    uint32_t prev = 0;  // the word before the one space
    auto digit = [&](size_t i) { return i < n && key[i] <= -10 - '0' && key[i] >= -10 - '9'; };
    for (size_t i = 0; i < n;) {
        size_t j = i;
        if (key[i] >= 0) {
            std::vector<int> w;
            while (j < n && key[j] >= 0) w.push_back(key[j++]);
            const uint32_t nd = w.size() < 40 ? X.find(w) : 0;
            const bool code = cf.code > 0 && ((i && digit(i - 1)) || digit(j));  // letters of a number, a code
            float flat = code ? -cf.code * (float)w.size() : cf.p0 - cf.plen * (float)w.size(), m = lx_mix(X, pi, nd, pr);
            r.p += lx_add(flat, cf.freq(m, cf.pair * X.pair(prev, nd), lx_en(pi, pr, m)));
            prev = nd;
            r.letters += (int)w.size(), words++, unknown += m <= flat + 0.7f;
            r.mixed = r.mixed || (i && digit(i - 1)) || digit(j) || (i > 1 && digit(i - 2)) || digit(j + 1);
        } else if (digit(i)) {
            while (digit(j)) j++;
            prev = 0;
            r.p -= 2.3f * (float)(j - i) + 3.f;
        } else {
            j = i + 1;
            if (key[i] == -10 - ' ') {
                r.p -= cf.space;
            } else {
                r.p -= key[i] == -10 - '.' || key[i] == -10 - ',' ? cf.comma : cf.mark;
                prev = 0;
            }
        }
        i = j;
    }
    r.known = words && !unknown;
    return r;
}
