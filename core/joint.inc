// oneocr_core: a word looked up in the word list with all the readings of its line at once (core/consensus.inc; off by
// default). What no single reading proposed can win that way: the probabilities (CTC forward) of the text before the word,
// in every reading, are carried letter by letter along the trie and meet those of the text behind it. Part of
// oneocr_core.cpp.

// The best ln p of any word at or below a node, in one language or in any (as the list has it: tenths, 255 none).
// Made when first asked for, about 10 ms and one byte per node each.
const std::vector<u8>& LexAhead::get(const Lexicon& X, int lang) {
    std::lock_guard<std::mutex> g(mu);
    std::vector<u8>& B = at[lang];
    if (!B.empty()) return B;
    B.assign(X.nnode, 255);
    size_t k = 0;
    for (uint32_t v = 0; v < X.nnode; v++) {
        if (!X.term.get(v)) continue;
        for (;; k++) {
            if (lang < 0 || X.pl[k] == lang) B[v] = std::min(B[v], X.pv[k]);
            if (X.plast.get(k)) break;
        }
        k++;
    }
    uint32_t p = X.nnode;  // groups of children lie in the order of their parents
    for (uint32_t v = X.nnode; v-- > 1;) {
        if (X.last.get(v))
            do p--;
            while (p && !X.child.get(p));
        B[p] = std::min(B[p], B[v]);
    }
    return B;
}

struct Joint {
    static const int MAXK = 40;
    struct View {
        const LexView* V = nullptr;
        int reader = 2, T = 0, n = 0;
        std::vector<float> rows, floor, pb;    // probabilities relative to the frame's best class: [row][frame]
        std::map<int, int> row;                // the recognizer's label -> row
        std::vector<int> own, at;              // the text in that recognizer's labels; position in the text -> in own
        std::vector<double> fs, fb, H;         // [i][t]: own[0, i) seen after t frames, in its last label / in a blank;
                                               // own[i..] from frame t on, own[i] at frame t
        const float* prob(int key) const {
            auto it = row.find(key);
            return it == row.end() ? floor.data() : &rows[(size_t)it->second * (size_t)T];
        }
        bool has(const std::vector<int>& k) const {  // does the recognizer know all these characters?
            for (int c : k)
                if (V->M && !lx_key_has(*V->M, c)) return false;
            return true;
        }
        int in(int k) const { return V->M ? lx_key_in(*V->M, k) : k; }
        void init(const LexView& v, int r) {
            V = &v, reader = r, T = (int)v.F.size();
            floor.resize((size_t)T), pb.resize((size_t)T);
            for (const LxFrame& f : v.F)
                for (int i = 0; i < f.n; i++) row.emplace(f.lab[i], (int)row.size());
            rows.resize(row.size() * (size_t)T);
            for (int t = 0; t < T; t++) {
                const LxFrame& f = v.F[(size_t)t];
                floor[(size_t)t] = (float)f.pf, pb[(size_t)t] = (float)f.pb;
                for (size_t q = 0; q < row.size(); q++) rows[q * (size_t)T + (size_t)t] = (float)f.pf;
                for (int i = f.n; i-- > 0;) rows[(size_t)row[f.lab[i]] * (size_t)T + (size_t)t] = (float)f.p[i];
            }
        }
        void text(const std::vector<int>& k) {
            own.clear(), at.assign(1, 0);
            for (int c : k) {
                if (!V->M || lx_key_has(*V->M, c)) own.push_back(in(c));
                at.push_back((int)own.size());
            }
            n = (int)own.size();
            const size_t W = (size_t)T + 1;
            fs.assign(W * (size_t)(n + 1), 0.0), fb = fs, H = fs;
            // only the frames that matter: less than 1e-40 of the row's largest sum is nothing
            const double none = 1e-40;
            int lo = 0, hi = 1;  // the row before: its sums are 0 outside [lo, hi)
            for (int i = 0; i <= n; i++) {
                double *s = &fs[W * (size_t)i], *b = &fb[W * (size_t)i], mx = i ? 0 : 1;
                if (!i) b[0] = 1;
                const double *ps = i ? s - W : s, *q = i ? b - W : b;
                const bool same = i > 1 && own[(size_t)i - 1] == own[(size_t)i - 2];
                const float* P = i ? prob(own[(size_t)i - 1]) : floor.data();
                int e = lo;
                for (int t = lo; t < T; t++, e = t) {
                    if (i) s[t + 1] = (s[t] + q[t] + (same ? 0.0 : ps[t])) * (double)P[t];
                    b[t + 1] = (b[t] + s[t]) * (double)pb[(size_t)t];
                    const double y = s[t + 1] + b[t + 1];
                    mx = std::max(mx, y);
                    if (t >= hi && y < none * mx) break;
                }
                if (!(mx > 1e-280)) break;  // (the rows behind it stay 0: no such text)
                hi = std::min(e + 1, T) + 1;
                while (lo < hi && s[lo] + b[lo] < none * mx) s[lo] = b[lo] = 0, lo++;
                while (hi > lo && s[hi - 1] + b[hi - 1] < none * mx) hi--, s[hi] = b[hi] = 0;
            }
            std::vector<double> A(W + 1, 0.0), B(W + 1, 0.0);  // behind own[i]: still in it / in a blank, from frame t on
            lo = hi = T;  // (of the row behind)
            for (int i = n; i-- > 0;) {
                double *h = &H[W * (size_t)i], *h1 = h + W, mx = 0;
                const bool same = i + 1 < n && own[(size_t)i] == own[(size_t)i + 1];
                const float* P = prob(own[(size_t)i]);
                const int top = i == n - 1 ? T : hi;
                A[(size_t)top] = B[(size_t)top] = i == n - 1;
                int e = top;
                for (int t = top; t-- > 0; e = t) {
                    const double nx = i + 1 < n ? h1[t] : 0.0, x = (double)pb[(size_t)t] * B[(size_t)t + 1];
                    h[t] = (double)P[t] * A[(size_t)t + 1];
                    A[(size_t)t] = h[t] + x + (same ? 0.0 : nx);
                    B[(size_t)t] = x + nx;
                    mx = std::max(mx, h[t]);
                    if (t < lo && h[t] < none * mx && A[(size_t)t] < none * mx) break;
                }
                if (!(mx > 1e-280)) break;
                lo = std::max(e, 0), hi = top;
                while (lo < hi && h[lo] < none * mx) h[lo] = 0, lo++;
                while (hi > lo && h[hi - 1] < none * mx) hi--, h[hi] = 0;
            }
        }
        // the frames that a text for [x0, x1) can take: [a, e)
        bool span(size_t x0, size_t x1, int& a, int& e) const {
            const size_t W = (size_t)T + 1;
            const double *s = &fs[W * (size_t)at[x0]], *b = &fb[W * (size_t)at[x0]], *h = at[x1] < n ? &H[W * (size_t)at[x1]] : nullptr;
            double top = 0, x = 0;
            if (!h) {
                e = T;
                for (int t = 0; t <= T; t++) top = std::max(top, s[t] + b[t]);
                if (!(top > 0)) return false;
                for (a = 0; a < T && s[a] + b[a] < 1e-7 * top; a++) {}
                return a < T;
            }
            for (int t = 0; t < T; t++) x = std::max(x, s[t] + b[t]), top = std::max(top, x * h[t]);
            if (!(top > 0)) return false;
            x = 0, a = T, e = 0;
            for (int t = 0; t < T; t++) {
                x = std::max(x, s[t] + b[t]);
                if (x * h[t] > 1e-9 * top) e = t;
            }
            x = 0;
            for (int t = T; t-- > 0;) {
                x = std::max(x, h[t]);
                if (x * (s[t] + b[t]) > 1e-9 * top) a = t;
            }
            return a < e;
        }
    };
    struct Found {
        double s;  // the whole text's score with it
        std::vector<int> k;
    };
    const Lexicon& X;
    const LexMap& M;
    const std::vector<float>& pi;
    const std::vector<View>& vs;
    LexCfg pc;
    double A = 1, L = 1, I = 0, IM = 0;        // weights: the readings, the prior, a letter or digit, a mark
    static float gain(const std::vector<int>& k, double letter, double mark, int space) {
        int n = 0, m = 0;
        for (int c : k)
            if (c >= 0 || (c <= -10 - '0' && c >= -10 - '9')) n++;
            else if (c != space) m++;
        return (float)(letter * n + mark * m);
    }
    std::function<double(const std::vector<double>&)> mix;  // the views' ln p -> the readings' ln p
    std::vector<int> nomark;
    std::vector<int> gen;                       // the views that propose
    std::vector<std::pair<const std::vector<u8>*, float>> la;
    int width = 32, keep = 12;
    int space;

    void look(LexAhead& D) {  // the languages that the line can be in, any other one at the weight of the likeliest
        float rest = 0;
        for (int l = 0; l < X.nlang; l++) {
            if (pi[(size_t)l] > 0.2f) la.emplace_back(&D.get(X, l), std::log(pi[(size_t)l]));
            else rest = std::max(rest, pi[(size_t)l]);
        }
        if (rest > 0) la.emplace_back(&D.get(X, -1), std::log(rest));
    }
    float word(uint32_t node, uint32_t before, std::vector<float>& pr) const {  // as lx_key_prior has it
        const float m = lx_mix(X, pi, node, pr);
        return pc.freq(m, pc.pair * X.pair(before, node), lx_en(pi, pr, m));
    }
    float ahead(uint32_t v) const {
        float m = -40;
        for (const auto& a : la)
            if ((*a.first)[v] != 255) m = std::max(m, a.second - (float)(*a.first)[v] / 10.f);
        return m;
    }
    struct Path {
        uint32_t node = 0, first = 0;  // first: the word before, when it is the second of two
        int n = 0;
        int k[MAXK];
        double g = 0;                  // the prior of the word before
        std::vector<float> c;          // [view]: in the last label [0, W], in a blank [0, W]; the largest sum is 1
        std::vector<double> lg;        // the columns' scale
        std::vector<int> lo, hi;       // [view]: the columns are 0 outside [lo, hi)
    };
    // The largest sum of the columns that N labels with the probabilities z give after the columns ps, pb
    template <int N> static void lanes(const float* const* z, const float* same, const float* ps, const float* pb, const float* bl, int lo, int hi, int W, float* mx) {
        float s[N] = {0}, b[N] = {0}, m[N] = {0}, buf[8 * N];
        for (int t = lo; t < W;) {
            const int n = std::min(8, W - t);
            for (int j = 0; j < N; j++)
                for (int i = 0; i < n; i++) buf[i * N + j] = z[j][t + i];
            for (int i = 0; i < n; i++) {
                const float *q = buf + i * N, ib = pb[t + i], is = ps[t + i], bt = bl[t + i];
                for (int j = 0; j < N; j++) {
                    const float s1 = (s[j] + ib + same[j] * is) * q[j], b1 = (s[j] + b[j]) * bt;
                    s[j] = s1 > 1e-30f ? s1 : 0.f, b[j] = b1 > 1e-30f ? b1 : 0.f;
                    const float y = s[j] + b[j];
                    m[j] = y > m[j] ? y : m[j];
                }
            }
            t += n;
            if (t < hi) continue;
            bool live = false;  // (nothing comes in any more)
            for (int j = 0; j < N; j++) live = live || s[j] + b[j] > 0.25f * m[j];
            if (!live) break;
        }
        std::copy(m, m + N, mx);
    }
    // The best `keep` texts of one or two words of the list for the text's [x0, x1); k: the text, base: its keys' prior
    void words(const std::vector<int>& k, size_t x0, size_t x1, std::vector<Found>& out) const {
        out.clear();
        uint32_t before = 0;  // the word before
        if (x0 > 1 && k[x0 - 1] == space && k[x0 - 2] >= 0) {
            size_t a = x0 - 1;
            while (a > 0 && k[a - 1] >= 0) a--;
            before = x0 - 1 - a < 40 ? X.find(std::vector<int>(k.begin() + (long)a, k.begin() + (long)x0 - 1)) : 0;
        }
        struct Win {
            const View* v;
            int a, W;
            size_t off;
        };
        std::vector<Win> G;
        size_t sz = 0;
        for (int g : gen) {
            Win w;
            int e;
            w.v = &vs[(size_t)g];
            if (!w.v->span(x0, x1, w.a, e)) continue;
            w.W = e - w.a, w.off = sz;
            sz += (size_t)2 * (w.W + 1);
            G.push_back(w);
        }
        if (G.empty()) return;
        const size_t ng = G.size();
        std::vector<char> see((size_t)X.nlab, 0);
        for (const Win& w : G)
            for (const auto& r : w.v->row) {
                if (r.first < 0 || r.first >= X.nlab) continue;
                const float* P = &w.v->rows[(size_t)r.second * (size_t)w.v->T];
                for (int t = w.a; t < w.a + w.W && !see[(size_t)r.first]; t++)
                    if (P[t] > w.v->floor[(size_t)t]) see[(size_t)r.first] = 1;
            }
        for (int l = 0; l < X.nlab; l++)
            if (nomark[(size_t)l] >= 0 && see[(size_t)nomark[(size_t)l]]) see[(size_t)l] = 1;
        // [view][label], the space last: its probabilities from the window's first frame on and what the recognizer calls it
        const size_t NL = (size_t)X.nlab + 1;
        std::vector<const float*> row(ng * NL, nullptr);
        std::vector<int> name(ng * NL, 0);
        for (size_t g = 0; g < ng; g++)
            for (size_t l = 0; l < NL; l++)
                if (l + 1 == NL || see[l]) name[g * NL + l] = G[g].v->in(l + 1 == NL ? space : (int)l), row[g * NL + l] = G[g].v->prob(name[g * NL + l]) + G[g].a;
        auto at = [&](int l) { return l == space ? NL - 1 : (size_t)l; };
        std::vector<Path> B((size_t)width + 1), N((size_t)width + 1);
        size_t nB = 1, nN = 0;
        auto clean = [&](Path& q, size_t g) {  // the columns' ends that no text will need
            const int W = G[g].W;
            float *s = &q.c[G[g].off], *b = s + W + 1;
            int lo = 0, hi = W + 1;
            while (lo < hi && s[lo] + b[lo] < 1e-14f) s[lo] = b[lo] = 0, lo++;
            while (hi > lo && s[hi - 1] + b[hi - 1] < 1e-14f) hi--, s[hi] = b[hi] = 0;
            q.lo[g] = lo, q.hi[g] = hi;
        };
        for (std::vector<Path>* V : {&B, &N})
            for (Path& q : *V) q.c.assign(sz, 0.f), q.lg.assign(ng, 0.0), q.lo.assign(ng, 0), q.hi.assign(ng, 0);
        for (size_t g = 0; g < ng; g++) {
            const Win& w = G[g];
            const size_t W = (size_t)w.v->T + 1;
            const double *s = &w.v->fs[W * (size_t)w.v->at[x0]] + w.a, *b = &w.v->fb[W * (size_t)w.v->at[x0]] + w.a;
            double m = 0;
            for (int t = 0; t <= w.W; t++) m = std::max(m, s[t] + b[t]);
            if (!(m > 0)) return;
            for (int t = 0; t <= w.W; t++) B[0].c[w.off + (size_t)t] = (float)(s[t] / m), B[0].c[w.off + (size_t)(w.W + 1 + t)] = (float)(b[t] / m);
            clean(B[0], g);
        }
        std::vector<float> pr((size_t)X.nlang);
        struct Child {
            int p, l;
            uint32_t node, first;
            double g, e, r;
        };
        std::vector<Child> C;
        std::vector<Found> F;
        double top = -1e30;
        const int LN = 16;
        for (int len = 0; len < MAXK - 1 && nB; len++) {
            C.clear();
            for (size_t q = 0; q < nB; q++) {
                const Path& p = B[q];
                uint32_t a, b;
                X.kids(p.node, a, b);
                for (uint32_t z = a; z < b; z++)
                    if (see[X.label[z]]) C.push_back({(int)q, X.label[z], z, p.first, p.g, 0, 0});
                if (p.node && !p.first && X.term.get(p.node))
                    C.push_back({(int)q, space, 0, p.node, L * (word(p.node, before, pr) - pc.space), 0, 0});
            }
            // the children's ln p, up to sixteen of one parent at a time
            for (size_t c0 = 0; c0 < C.size();) {
                size_t c1 = c0;
                while (c1 < C.size() && c1 - c0 < (size_t)LN && C[c1].p == C[c0].p) c1++;
                const Path& p = B[(size_t)C[c0].p];
                const int m = (int)(c1 - c0);
                for (size_t g = 0; g < ng; g++) {
                    const Win& w = G[g];
                    const float *ps = &p.c[w.off], *pb = ps + w.W + 1, *bl = w.v->pb.data() + w.a, *z[LN];
                    const int last = p.n ? name[g * NL + at(p.k[p.n - 1])] : w.v->at[x0] ? w.v->own[(size_t)w.v->at[x0] - 1] : -1000000;
                    float same[LN], mx[LN];
                    const int n = m > 8 ? LN : m > 4 ? 8 : 4;
                    for (int j = 0; j < n; j++) {
                        const size_t l = g * NL + at(C[c0 + (size_t)std::min(j, m - 1)].l);
                        z[j] = row[l], same[j] = name[l] == last ? 0.f : 1.f;
                    }
                    if (n == LN) lanes<LN>(z, same, ps, pb, bl, p.lo[g], p.hi[g], w.W, mx);
                    else if (n == 8) lanes<8>(z, same, ps, pb, bl, p.lo[g], p.hi[g], w.W, mx);
                    else lanes<4>(z, same, ps, pb, bl, p.lo[g], p.hi[g], w.W, mx);
                    for (int j = 0; j < m; j++) C[c0 + (size_t)j].e += mx[j] > 0 ? std::log((double)mx[j]) + p.lg[g] : -1e9;
                }
                c0 = c1;
            }
            size_t m = 0;
            for (Child& c : C) {
                if (c.e < -1e8) continue;
                c.r = A * c.e / (double)ng + c.g + L * (c.l == space ? ahead(0) : (double)ahead(c.node)) + I * (len + (c.first ? 0 : 1));
                if (c.r > top - 40) C[m++] = c;
            }
            C.resize(m);
            auto more = [](const Child& a, const Child& b) { return a.r != b.r ? a.r > b.r : a.p != b.p ? a.p < b.p : a.node != b.node ? a.node < b.node : a.l < b.l; };
            if ((int)C.size() > width) std::nth_element(C.begin(), C.begin() + width, C.end(), more), C.resize((size_t)width);
            std::sort(C.begin(), C.end(), more);
            nN = 0;
            for (const Child& c : C) {
                const Path& p = B[(size_t)c.p];
                Path& q = N[nN];
                q.node = c.node, q.first = c.first, q.g = c.g, q.n = p.n + 1;
                std::copy(p.k, p.k + p.n, q.k);
                q.k[p.n] = c.l;
                double e = 0;
                bool live = true, fin = c.l != space && X.term.get(c.node);
                for (size_t g = 0; g < ng; g++) {
                    const Win& w = G[g];
                    const size_t l = g * NL + at(c.l);
                    const float *ps = &p.c[w.off], *pb = ps + w.W + 1, *bl = w.v->pb.data() + w.a, *z = row[l];
                    const int last = p.n ? name[g * NL + at(p.k[p.n - 1])] : w.v->at[x0] ? w.v->own[(size_t)w.v->at[x0] - 1] : -1000000;
                    const float same = name[l] == last ? 0.f : 1.f;
                    float *s = &q.c[w.off], *b = s + w.W + 1, mx = 0;
                    std::fill(s, s + 2 * (w.W + 1), 0.f);
                    for (int t = p.lo[g]; t < w.W; t++) {
                        const float s1 = (s[t] + pb[t] + same * ps[t]) * z[t], b1 = (s[t] + b[t]) * bl[t];
                        s[t + 1] = s1 > 1e-30f ? s1 : 0.f, b[t + 1] = b1 > 1e-30f ? b1 : 0.f;
                        mx = std::max(mx, s[t + 1] + b[t + 1]);
                        if (t >= p.hi[g] && s[t + 1] + b[t + 1] < 1e-14f * mx) break;
                    }
                    if (!(mx > 0)) {
                        live = false;
                        break;
                    }
                    const float up = 1 / mx;
                    for (int t = 0; t < 2 * (w.W + 1); t++) s[t] *= up;
                    clean(q, g);
                    q.lg[g] = p.lg[g] + std::log((double)mx);
                    if (fin) e += meet(*w.v, x1, w.a, w.W, s, b) + q.lg[g];
                }
                if (!live) continue;
                if (fin && e > -1e8) {
                    const double pg = L * word(c.node, c.first ? c.first : before, pr);
                    Found f;
                    f.s = A * e / (double)ng + c.g + pg + I * (q.n - (c.first ? 1 : 0));
                    top = std::max(top, f.s);
                    f.k.assign(q.k, q.k + q.n);
                    F.push_back(std::move(f));
                }
                nN++;
            }
            B.swap(N), nB = nN;
        }
        auto best = [](const Found& a, const Found& b) { return a.s != b.s ? a.s > b.s : a.k < b.k; };
        std::sort(F.begin(), F.end(), best);
        if ((int)F.size() > keep) F.resize((size_t)keep);
        // with all the readings, and the prior of the whole text
        std::vector<int> t;
        for (Found& f : F) {
            std::vector<double> z(vs.size());
            for (size_t r = 0; r < vs.size(); r++) z[r] = whole(vs[r], x0, x1, f.k);
            t.assign(k.begin(), k.begin() + (long)x0);
            t.insert(t.end(), f.k.begin(), f.k.end());
            t.insert(t.end(), k.begin() + (long)x1, k.end());
            f.s = A * mix(z) + L * lx_key_prior(X, M, pc, pi, t).p + gain(t, I, IM, space);
        }
        std::sort(F.begin(), F.end(), best);
        out = std::move(F);
    }
    // ln of what the columns s, b give with the text behind x1
    static double meet(const View& v, size_t x1, int a, int W, const float* s, const float* b) {
        double z = 0;
        if (v.at[x1] == v.n) {
            z = (double)s[W] + b[W];
        } else {
            const double* h = &v.H[((size_t)v.T + 1) * (size_t)v.at[x1]] + a;
            double m = 0;
            for (int t = 0; t < W; t++) m = std::max(m, h[t]);
            if (!(m > 0)) return -1e9;
            for (int t = 0; t < W; t++) z += ((double)s[t] + b[t]) * (h[t] / m);
        }
        return z > 0 ? std::log(z) : -1e9;
    }
    // ln p of the view's whole text with w in place of [x0, x1)
    static double whole(const View& v, size_t x0, size_t x1, const std::vector<int>& w) {
        int a, e;
        if (!v.span(x0, x1, a, e)) return -700;
        const size_t W = (size_t)v.T + 1;
        const int n = e - a;
        static thread_local std::vector<double> st;
        st.resize((size_t)4 * (n + 1));
        double *s = st.data(), *b = s + n + 1, *s2 = b + n + 1, *b2 = s2 + n + 1;
        std::copy(&v.fs[W * (size_t)v.at[x0]] + a, &v.fs[W * (size_t)v.at[x0]] + e + 1, s);
        std::copy(&v.fb[W * (size_t)v.at[x0]] + a, &v.fb[W * (size_t)v.at[x0]] + e + 1, b);
        int last = v.at[x0] ? v.own[(size_t)v.at[x0] - 1] : -1000000;
        for (int c : w) {
            if (v.V->M && !lx_key_has(*v.V->M, c) && !v.V->M->alike.count(c)) continue;
            const int l = v.in(c);
            const float *P = v.prob(l) + a, *bl = v.pb.data() + a;
            const double same = l == last ? 0.0 : 1.0;
            s2[0] = b2[0] = 0;
            for (int t = 0; t < n; t++) s2[t + 1] = (s2[t] + b[t] + same * s[t]) * (double)P[t], b2[t + 1] = (s2[t] + b2[t]) * (double)bl[t];
            std::swap(s, s2), std::swap(b, b2), last = l;
        }
        double z = 0;
        if (v.at[x1] == v.n) {
            z = s[n] + b[n];
        } else {
            const double* h = &v.H[W * (size_t)v.at[x1]] + a;
            for (int t = 0; t < n; t++) z += (s[t] + b[t]) * h[t];
        }
        return z > 0 ? std::log(z) + (double)v.V->path : -700;
    }
};
