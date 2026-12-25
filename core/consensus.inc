// oneocr_core: a crop read several times (crop mode with ONEOCR_LEXICON=1, off by default; research/program2/README.md
// has the measurements). An unsure reading is repeated on slightly different pictures of the same line - the line as the
// detector outlines it, 1.25 times as wide, cut 6 % at the top and bottom - and the text that all the readings' scores
// (CTC forward) and the word prior like best wins, whole or word by word. Part of oneocr_core.cpp.

struct CsCfg {
    // the readings together: a text's score is the power mean of its probabilities in the readings (exponent 0: the mean
    // of their ln p), first over one recognizer's pictures, then over the recognizers, plus the word prior
    float pictures = 0.5f;                 // the exponent over the pictures; that over the recognizers is 0
    float line_ev = 3.f;                   // weight of a line's readings: the recognizers' errors are independent there
    float other = 1.6f;                    // weight of another script's recognizer against the Latin one's
    float word_prior = 0.5f, line_prior = 3.f;
    float word_keep = 0.5f;                // how much better than a word's first reading the best one must be
    // ln p per word that needs no other recognizer (a first reading) / no other picture (all of them): real words, anything
    float sure_known = -0.2f, sure = -0.02f;
    float word_known = -0.5f, word_any = -0.1f, same_known = -0.8f, same_any = -0.3f, line_known = -4.f, line_any = -3.f;
    int readers = 1 << 3 | 1 << 6;  // the other recognizers (bits: script): Cyrillic, Greek
    int line_w = 360;               // crops wider than this (60 px high) are lines of several words
    int wv = 3, lv = 9;            // extra pictures, words / lines: 1 outline, 2 wide, 4 cut, 8 sheared
    // page lines: ln p per word that needs no other recognizer
    float p_known = -1.f, p_any = LX_SURE, page_prior = 1.f;
    // a page line's own words return when their score is no more than this below the others' (up to two words / more), when
    // the readings alone prefer them by this (words in the list; others: p_unk), or the line's own frames by this
    float p_keep[2] = {0.2f, 1.f}, p_ev[2] = {10.f, 5.f}, p_unk = 2.f, p_own[2] = {10.f, 6.f};
    float r_conf = 0.9f, r_lp = -1.5f, r_margin = 2.f, r_lp2 = -0.5f, r_alike = 0.75f;  // Latin rescue
    float o_sure = 0.8f, o_conf = 0.5f, o_less = 0.05f;  // another script in page mode: least confidence that is certain,
                                                         // that can be taken, and how much it may be under the page's
    // the page pipeline found nothing: least ln p per letter of real words / of any text, of one character, of a text
    // where the detector saw a line (that was then rejected); a word confidence that is enough by itself. No text in
    // 997 text-free windows of photos passes. Four words or more (e_long): 1582 such windows never gave three.
    float e_known = -1.f, e_any = -0.2f, e_one = -0.3f, e_line = -1.2f, e_long = -2.5f, e_conf = 0.5f;
    float a_fill = 0.35f, a_gap = 1.5f;  // page mode: when an image is one line
    // a letter or digit, a mark (words / lines): CTC readings lose characters far more often than they add any (on a set of
    // handwritten lines 1,256 lost and 29 added), so every character that a text has counts for it. Not in printed page lines
    float len[2] = {1.f, 8.f}, mark[2] = {0.5f, 8.f};
    // the search in the word list with all the readings (core/joint.inc): the texts kept at every letter / at the end, the
    // readings of one recognizer that propose, the rounds; a word with a prior above rare that all of them read is sure
    bool search = true;
    int keep = 48, last = 12, propose = 2, rounds = 3;
    float rare = -12.f;
    float own_case[2] = {3.f, 12.f};  // least evidence for a word's own mix of capitals and small letters (words / lines)
    float common[2] = {-7.f, -8.f};  // LexCfg::cap (words / lines); none in printed page lines ("Il" is no "II")
    float hw = 4.f;           // a line this likely to be handwriting is (log odds)
    bool own_stays = true;    // a page line's own words win when it is close (print); else only its numbers do
};

#include "joint.inc"

struct CsProp {  // a proposed text: its words with boxes and the words' keys
    OutLine o;
    std::vector<std::vector<int>> key;
};
struct CsView {
    NLine L;
    std::vector<CsProp> p;  // as read, with the dictionary's words, with them at almost any price
    const std::vector<const LexLine*>* page = nullptr;  // the lines that show the languages (else this one)
    int reader = 2;  // the script whose recognizer read it
    int b = 0;  // which picture
    bool mapped = false, done = false;
    double mp[4] = {0, 0, 1, 1};  // of the outline: cs_map_back's dx, dy, sx, sy
};
typedef std::pair<const CsProp*, int> CsTok;  // a word of a proposal

static bool cs_prop(const LexMap& M, const OutLine& o, CsProp& p) {
    p.o = o;
    p.key.clear();
    std::vector<std::string> ws = py_split_space(o.text);
    if (ws.empty() || ws.size() != o.words.size()) return false;
    for (const std::string& s : ws) {
        std::vector<int> k;
        for (uint32_t c : utf8_cps(s)) k.push_back(lx_key_of(M, c));
        p.key.push_back(k);
    }
    return true;
}

// The Latin reading of one picture of the line (by V.reader's recognizer) with its proposals; false: an error. V.p is empty when nothing was read.
static bool cs_read(Core& C, NEng& E, bool flipped, CsView& V) {
    V.p.clear();
    V.L.view = true;
    V.L.view_loss = LX_VIEW_LOSS;
    Item it;
    OutLine o;
    const bool other = V.reader != 2;
    if (other && !lex_other(C, E, V.reader)) return true;
    int k = crop_read(C, E, V.L, V.reader, flipped, it, o);
    if (k < 0) return false;
    if (k != 1) return true;
    const NProf& NP = *E.profile(it.P->idx);
    const LexMap& M = other ? *NP.lxv : *NP.lxm;
    auto latin = [&](OutLine& q) {  // letters of that script that look like Latin ones
        if (!other) return;
        auto fix = [&](std::string& s) {
            std::string r;
            for (uint32_t c : utf8_cps(s)) {
                auto a = M.same.find(c);
                utf8_put(r, a == M.same.end() ? c : a->second);
            }
            s = r;
        };
        fix(q.text);
        for (OutWord& w : q.words) fix(w.text);
    };
    latin(o);
    CsProp p;
    if (!cs_prop(M, o, p)) return true;
    V.p.push_back(p);
    LexCfg loose;
    loose.maxloss = LX_VIEW_LOSS, loose.delta = loose.dshort = -3.f, loose.dodd = loose.djoin = 0.f;
    for (int pass = 0; pass < 2; pass++) {
        const LexCfg cf = pass ? loose : LexCfg();
        std::vector<std::vector<LexSub>> subs;
        lx_choose(*C.lex, cf, {&V.L.lex}, subs, V.page);
        if (subs[0].empty()) continue;
        Item t = it;
        if (!lex_apply(it.P->v, V.L.rid, subs[0], t)) return core_err(C, "lexicon pass: bad reading"), false;
        if (t.text == it.text) continue;
        OutLine q = o;
        q.text = t.text;
        join_words(q.words, t.joins);
        std::vector<std::string> ws = py_split_space(t.text);
        if (ws.size() != q.words.size()) continue;
        for (size_t j = 0; j < ws.size(); j++) q.words[j].text = ws[j];
        latin(q);
        if (cs_prop(M, q, p)) V.p.push_back(p);
    }
    return true;
}

// The widest of the detector's lines, drawn out along its ends to the picture's edges bx0 and bx1: its picture in L;
// false when no line spans 0.7 of the width
static bool cs_outline(NEng& E, const std::vector<PageReg>& regs, const u8* img, int IW, int IH, double bx0, double bx1, NLine& L) {
    const PageReg* r = nullptr;
    double best = 0.7;
    for (const PageReg& q : regs) {
        double x0 = 1e30, x1 = -1e30;
        for (size_t i = 0; i < q.up.size(); i += 2)
            for (const std::vector<float>* s : {&q.up, &q.lo}) x0 = std::min(x0, (double)(*s)[i]), x1 = std::max(x1, (double)(*s)[i]);
        double c = (std::min(x1, bx1) - std::max(x0, bx0)) / (bx1 - bx0);
        if (q.up.size() >= 4) {  // upside down or up / down the picture: it is read as it stands or turned
            const float dx = q.up[q.up.size() - 2] - q.up[0], dy = q.up[q.up.size() - 1] - q.up[1];
            if (2 * dx <= std::fabs(dy)) continue;
        }
        if (c >= best) best = c, r = &q;
    }
    if (!r) return false;
    int m = (int)r->up.size() / 2;
    std::vector<double> T(r->up.begin(), r->up.end()), B((size_t)2 * m);
    for (int i = 0; i < m; i++) B[2 * i] = r->lo[2 * (m - 1 - i)], B[2 * i + 1] = r->lo[2 * (m - 1 - i) + 1];
    for (int e = 0; e < 2; e++) {
        int a = e ? m - 1 : 0, b = e ? m - 2 : 1;
        double dx = ((T[2 * a] - T[2 * b]) + (B[2 * a] - B[2 * b])) / 2, dy = ((T[2 * a + 1] - T[2 * b + 1]) + (B[2 * a + 1] - B[2 * b + 1])) / 2;
        double mid = (T[2 * a] + B[2 * a]) / 2;
        if (std::fabs(dx) < 2 * std::fabs(dy) || std::fabs(dx) < 1e-6) continue;
        double gap = dx > 0 ? bx1 - mid : mid - bx0;
        if (gap <= 0) continue;
        double sx = dx > 0 ? gap : -gap, sy = dy / std::fabs(dx) * gap;
        T[2 * a] += sx, B[2 * a] += sx, T[2 * a + 1] += sy, B[2 * a + 1] += sy;
    }
    for (std::vector<double>* s : {&T, &B})  // (the rectifier leaves out a piece with a corner outside the image)
        for (int i = 0; i < m; i++)
            (*s)[2 * i] = std::min(std::max((*s)[2 * i], 0.0), IW - 1.0), (*s)[2 * i + 1] = std::min(std::max((*s)[2 * i + 1], 0.0), IH - 1.0);
    double x0 = 1e30, y0 = 1e30, x1 = -1e30, y1 = -1e30;
    L.n = r->n, L.m = m;
    L.up.resize((size_t)2 * m), L.lo.resize((size_t)2 * m);
    for (int i = 0; i < m; i++) {
        L.up[2 * i] = (float)T[2 * i], L.up[2 * i + 1] = (float)T[2 * i + 1];
        L.lo[2 * (m - 1 - i)] = (float)B[2 * i], L.lo[2 * (m - 1 - i) + 1] = (float)B[2 * i + 1];
        for (const std::vector<double>* s : {&T, &B})
            x0 = std::min(x0, (*s)[2 * i]), x1 = std::max(x1, (*s)[2 * i]), y0 = std::min(y0, (*s)[2 * i + 1]), y1 = std::max(y1, (*s)[2 * i + 1]);
    }
    L.x0 = std::max((int)std::floor(x0), 0), L.y0 = std::max((int)std::floor(y0), 0);
    L.x1 = std::min((int)std::ceil(x1), IW - 1), L.y1 = std::min((int)std::ceil(y1), IH - 1);
    NPage pg;
    pg.E = &E, pg.rgb = img, pg.H = IH, pg.W = IW;
    return (L.n < 2 ? n_rectify_rect(pg, L) : n_rectify_poly(pg, L)) == 1;
}
struct CsPage {        // page mode: the image the picture was cut from at (x0, y0), with the detector's lines, and
    bool read = false;  // once it has run, the page pipeline's result (lines in the picture's coordinates, left to right)
    PageOut P;
    std::vector<PageReg> regs;
    const u8* rgb;
    int W, H, x0, y0;
};

static void cs_map_back(CsView& V, double dx, double dy, double sx, double sy, int w, int h) {
    PageOut P;
    for (CsProp& p : V.p) P.lines.push_back(p.o);
    map_back(P, 1.0, 1.0, dx, dy, sx, sy, w, h);
    for (size_t k = 0; k < V.p.size(); k++) V.p[k].o = P.lines[k];
}

static std::vector<int> cs_nomark(const Lexicon& X) {
    std::map<uint32_t, int> lo;
    for (int i = 0; i < X.nlab; i++) lo[X.lower[(size_t)i]] = i;
    std::vector<int> r((size_t)X.nlab);
    for (int i = 0; i < X.nlab; i++) {
        const uint32_t ch = X.lower[(size_t)i];
        const U32 d = py_nfd(U32{ch});
        auto a = lo.find(ch == 0x111 ? 'd' : ch == 0x142 ? 'l' : ch == 0xF8 ? 'o' : ch == 0x131 ? 'i' : ch == 0xDF ? 'b' : d.empty() ? ch : (uint32_t)d[0]);
        r[(size_t)i] = a == lo.end() ? i : a->second;
    }
    return r;
}
// The best text of the readings
struct Consensus {
    const Lexicon& X;
    const LexMap& M;
    CsCfg cf;
    std::vector<float> pi;
    std::vector<const CsView*> vs;
    const std::map<std::vector<int>, int>* seen = nullptr;  // the page's words and how often it has them
    const CsView* more = nullptr;  // proposals of a reading without frames
    std::map<std::vector<int>, std::pair<float, float>> memo;  // score, the readings' part of it
    float evidence(const std::vector<CsTok>& t, bool mean) { return score(t, mean), memo[key(t)].second; }
    int space;
    std::vector<int> nomark;  // label -> the letter without marks
    static std::vector<CsTok> whole(const CsProp& p) {
        std::vector<CsTok> t;
        for (size_t k = 0; k < p.key.size(); k++) t.emplace_back(&p, (int)k);
        return t;
    }
    std::vector<int> key(const std::vector<CsTok>& t) const { return key_of(t, space); }
    static std::vector<int> key_of(const std::vector<CsTok>& t, int space) {
        std::vector<int> k;
        for (size_t i = 0; i < t.size(); i++) {
            if (i) k.push_back(space);
            const std::vector<int>& w = t[i].first->key[(size_t)t[i].second];
            k.insert(k.end(), w.begin(), w.end());
        }
        return k;
    }
    LexCfg prior_cfg(bool mean) const {
        LexCfg c;
        c.code = 3.3f, c.pair = 0.7f, c.space = 1.f, c.comma = 1.f, c.mark = 3.f;
        c.cap = cf.common[mean];
        return c;
    }
    // The readings' tables for one text, and what most of the texts to be compared have in common with it (core/joint.inc)
    struct Local {
        std::vector<const CsView*> of;  // the readings
        std::vector<Joint::View> v;
        std::vector<char> ok;
        std::vector<int> k;
    } loc;
    void base(const std::vector<CsTok>& cur) {
        if (loc.of != vs) {
            loc.of = vs, loc.k.clear(), loc.v.clear(), loc.v.resize(vs.size()), loc.ok.assign(vs.size(), 0);
            par_for((int)vs.size(), threads, nullptr, [&](int i) { loc.v[(size_t)i].init(vs[(size_t)i]->L.lv, vs[(size_t)i]->reader); });
        }
        std::vector<int> k = key(cur);
        if (k == loc.k) return;
        loc.k = std::move(k);
        par_for((int)vs.size(), threads, nullptr, [&](int i) {
            Joint::View& v = loc.v[(size_t)i];
            v.text(loc.k);
            const size_t end = v.fs.size() - 1;
            loc.ok[(size_t)i] = v.T > 0 && v.fs[end] + v.fb[end] > 1e-200 && v.has(loc.k);
        });
    }
    // The readings' ln p of the text (CsCfg) plus its prior; mean: a line, of more than two words. need: a text below that is
    // of no interest, any value below it will do
    float score(const std::vector<CsTok>& t, bool mean, float need = -1e30f) {
        const std::vector<int> k = key(t);
        auto it = memo.find(k);
        if (it != memo.end()) return it->second.first;
        // where it differs from the text of the tables: whole words
        const bool local = !loc.k.empty() && loc.of == vs;
        size_t x0 = 0, x1 = loc.k.size(), e = k.size();
        std::vector<int> mid;
        if (local) {
            while (x0 < std::min(x1, e) && loc.k[x0] == k[x0]) x0++;
            while (x0 && k[x0 - 1] != space) x0--;
            while (x1 > x0 && e > x0 && loc.k[x1 - 1] == k[e - 1]) x1--, e--;
            while (e < k.size() && k[e] != space) x1++, e++;
            mid.assign(k.begin() + (long)x0, k.begin() + (long)e);
        }
        auto lnp = [&](size_t i) {
            if (local && loc.ok[i] && loc.v[i].has(mid)) {
                const double z = Joint::whole(loc.v[i], x0, x1, mid);
                if (z > -690) return (float)z;
            }
            return lx_view_score(vs[i]->L.lv, k);
        };
        const float rest = (mean ? cf.line_prior : cf.word_prior) * lx_key_prior(X, M, prior_cfg(mean), pi, k).p + Joint::gain(k, cf.len[mean], cf.mark[mean], space);
        int count[K_SCRIPTS] = {0}, nr = 0;
        float ev = 0, w = 0;
        for (const CsView* q : vs)
            if (!count[q->reader]++) w += q->reader == 2 ? 1.f : cf.other, nr++;
        const float by = (nr > 1 && mean ? cf.line_ev : 1.f) / w;
        for (int r : {2, 1, 3, 4, 5, 6, 7, 8, 9}) {
            if (!count[r]) continue;
            float z = 0;
            int n = 0;
            for (size_t i = 0; i < vs.size(); i++) {
                if (vs[i]->reader != r) continue;
                const float x = cf.pictures * lnp(i);
                z = n++ ? lx_add(z, x) : x;
            }
            ev += (r == 2 ? 1.f : cf.other) * (z - std::log((float)n)) / cf.pictures;
            if (ev * by + rest < need - 0.01f) return ev * by + rest;  // (the other readings can only lower it)
        }
        ev *= by;
        const float s = ev + rest;
        memo[k] = {s, ev};
        return s;
    }
    std::vector<CsTok> best(bool wide = true) {
        size_t most = 0;
        std::vector<const CsView*> all = vs;
        if (more) all.push_back(more);
        for (const CsView* v : all)
            for (const CsProp& p : v->p) most = std::max(most, p.key.size());
        bool mean = most > 2;
        std::vector<CsTok> cur;
        float cs = -1e30f;
        for (const CsView* v : all)
            for (const CsProp& p : v->p) {
                std::vector<CsTok> t = whole(p);
                float s = score(t, mean, cs);
                if (s > cs) cs = s, cur = t;
            }
        if (most < 2) {
            if (wide && cf.search && !cur.empty()) explore(cur, cs, mean);
            return cur;
        }
        for (int round = 0; round < 2; round++) {
            bool changed = false;
            for (const CsView* v : all)
                for (const CsProp& p : v->p) changed = merge(cur, cs, whole(p), mean) || changed;
            if (!changed) break;
        }
        if (wide && cf.search) explore(cur, cs, mean);
        return cur;
    }
    // Joint search (core/joint.inc): a word that the readings do not agree on, or that is a rare one, is looked up in the
    // word list with all of them at once, by itself and together with its neighbour
    std::deque<CsProp> made;
    int threads = 1;
    // the tokens [i0, i1) with the text `nk` (keys; its characters u) in their place
    std::vector<CsTok> place(const std::vector<CsTok>& cur, size_t i0, size_t i1, const std::vector<int>& nk, const U32& u) {
        CsProp p;
        std::vector<std::string> ps(1);
        p.o.like(cur[i0].first->o);
        p.key.resize(1);
        for (size_t q = 0; q < nk.size(); q++) {
            if (nk[q] == space) p.key.emplace_back(), ps.emplace_back();
            else p.key.back().push_back(nk[q]), utf8_put(ps.back(), u[q]);
        }
        const OutWord &a = cur[i0].first->o.words[(size_t)cur[i0].second], &b = cur[i1 - 1].first->o.words[(size_t)cur[i1 - 1].second];
        const double len = (double)nk.size();
        double pos = 0;
        for (size_t q = 0; q < ps.size(); q++) {
            OutWord x = a;
            x.text = ps[q];
            for (size_t e = i0; e < i1; e++) x.conf = std::min(x.conf, cur[e].first->o.words[(size_t)cur[e].second].conf);
            const double q0 = pos / len, q1 = (pos + (double)p.key[q].size()) / len;
            pos += (double)p.key[q].size() + 1;
            if (ps.size() == i1 - i0) {
                const OutWord& o = cur[i0 + q].first->o.words[(size_t)cur[i0 + q].second];
                std::copy(o.box, o.box + 8, x.box);
            } else {
                for (int d = 0; d < 2; d++) {
                    x.box[d] = a.box[d] + (b.box[2 + d] - a.box[d]) * q0, x.box[2 + d] = a.box[d] + (b.box[2 + d] - a.box[d]) * q1;
                    x.box[6 + d] = a.box[6 + d] + (b.box[4 + d] - a.box[6 + d]) * q0, x.box[4 + d] = a.box[6 + d] + (b.box[4 + d] - a.box[6 + d]) * q1;
                }
            }
            p.o.words.push_back(x);
            p.o.text += (q ? " " : "") + ps[q];
        }
        made.push_back(p);
        std::vector<CsTok> t(cur.begin(), cur.begin() + (long)i0);
        for (size_t q = 0; q < ps.size(); q++) t.emplace_back(&made.back(), (int)q);
        t.insert(t.end(), cur.begin() + (long)i1, cur.end());
        return t;
    }
    bool explore(std::vector<CsTok>& cur, float& cs, bool mean) {
        std::map<int, int> n;
        for (const CsView* v : vs) n[v->reader]++;
        if (n.size() < 2 || cur.empty()) return false;
        base(cur);
        Joint J{X, M, pi, loc.v};
        J.pc = prior_cfg(mean), J.A = mean ? cf.line_ev : 1, J.L = mean ? cf.line_prior : cf.word_prior, J.I = cf.len[mean], J.IM = cf.mark[mean];
        J.nomark = nomark, J.space = space, J.width = cf.keep, J.keep = cf.last;
        J.mix = [&](const std::vector<double>& z) {
            double ev = 0, w = 0;
            for (const auto& r : n) {
                double m = -1e30, t = 0;
                for (size_t i = 0; i < vs.size(); i++)
                    if (vs[i]->reader == r.first) m = std::max(m, z[i]);
                for (size_t i = 0; i < vs.size(); i++)
                    if (vs[i]->reader == r.first) t += std::exp(cf.pictures * (z[i] - m));
                const double wr = r.first == 2 ? 1 : cf.other;
                ev += wr * (m + std::log(t / r.second) / cf.pictures), w += wr;
            }
            return ev / w;
        };
        J.look(const_cast<Lexicon&>(X).ahead);
        std::map<int, int> g;
        for (size_t i = 0; i < vs.size(); i++)
            if (g[vs[i]->reader]++ < cf.propose) J.gen.push_back((int)i);
        bool changed = false;
        std::set<std::vector<int>> seen;
        for (int round = 0; round < cf.rounds; round++) {
            const std::vector<int> k = key(cur);
            base(cur);
            std::vector<size_t> at(1, 0);  // the tokens' places in the text
            for (const CsTok& t : cur) at.push_back(at.back() + t.first->key[(size_t)t.second].size() + 1);
            auto word = [](int c) { return c >= 0 || (c <= -10 - '0' && c >= -10 - '9'); };
            struct Win {
                size_t i0, i1, a, b;
            };
            std::vector<Win> win;  // places of the text to be read again
            auto add = [&](size_t i0, size_t i1, size_t a, size_t b) {
                while (a < b && !word(k[a])) a++;
                while (b > a && !word(k[b - 1])) b--;
                bool plain = a < b;
                for (size_t q = a; q < b; q++) plain = plain && (word(k[q]) || k[q] == space);
                for (const Win& w : win) plain = plain && !(w.a == a && w.b == b);
                if (plain) win.push_back({i0, i1, a, b});
            };
            std::vector<float> pr((size_t)X.nlang);
            for (size_t i = 0; i < cur.size(); i++) {
                const std::vector<int> &w = cur[i].first->key[(size_t)cur[i].second], bw = bare(w);
                std::vector<int> run;
                for (int c : w)
                    if (c >= 0) run.push_back(c);
                bool sure = true;
                for (const CsView* v : vs) {
                    bool has = false;
                    for (const std::vector<int>& x : v->p[0].key) has = has || bare(x) == bw;
                    sure = sure && has;
                }
                if (sure && !run.empty()) {
                    const uint32_t nd = X.find(run);
                    sure = nd && lx_mix(X, pi, nd, pr) > cf.rare;
                }
                if (sure) continue;
                const size_t a = at[i], b = a + w.size();
                add(i, i + 1, a, b);
                for (size_t q = a; q < b;) {  // the runs between marks
                    size_t e = q;
                    while (e < b && word(k[e])) e++;
                    if (e > q) add(i, i + 1, q, e);
                    q = std::max(e, q + 1);
                }
                if (i) add(i - 1, i + 1, at[i - 1], b);
                if (i + 1 < cur.size()) add(i, i + 2, a, at[i + 2] - 1);
            }
            win.erase(std::remove_if(win.begin(), win.end(), [&](const Win& w) {
                std::vector<int> z(k.begin() + (long)(w.a > 12 ? w.a - 12 : 0), k.begin() + (long)std::min(w.b + 4, k.size()));
                z.push_back((int)(w.b - w.a));
                return !seen.insert(z).second;
            }), win.end());
            if (win.empty()) break;
            std::vector<std::vector<Joint::Found>> F(win.size());
            par_for((int)win.size(), threads, nullptr, [&](int i) { J.words(k, win[(size_t)i].a, win[(size_t)i].b, F[(size_t)i]); });
            struct Take {
                double s;
                size_t w;
            };
            std::vector<Take> T;
            for (size_t i = 0; i < win.size(); i++) {
                if (!F[i].empty() && F[i][0].s > cs + 1e-2) T.push_back({F[i][0].s, i});
            }
            if (T.empty()) break;
            std::sort(T.begin(), T.end(), [](const Take& a, const Take& b) { return a.s != b.s ? a.s > b.s : a.w < b.w; });
            // the best changes that do not touch each other, from the right (the tokens left of a change keep their places)
            std::vector<size_t> use;
            for (const Take& t : T) {
                bool free = true;
                for (size_t u : use) free = free && (win[t.w].i1 <= win[u].i0 || win[u].i1 <= win[t.w].i0);
                if (free) use.push_back(t.w);
            }
            std::sort(use.begin(), use.end(), [&](size_t a, size_t b) { return win[a].i0 > win[b].i0; });
            bool any = false;
            for (size_t u : use) {
                const Win& w = win[u];
                U32 c;
                for (size_t q = w.i0; q < w.i1; q++) {
                    if (q > w.i0) c.push_back(' ');
                    for (uint32_t x : utf8_cps(cur[q].first->o.words[(size_t)cur[q].second].text)) c.push_back(x);
                }
                const size_t o0 = at[w.i0], o1 = at[w.i1] - 1;
                if (c.size() != o1 - o0) continue;
                U32 z(c.begin(), c.begin() + (long)(w.a - o0));
                std::vector<int> nk(k.begin() + (long)o0, k.begin() + (long)w.a);
                for (int l : F[u][0].k) z.push_back(l == space ? ' ' : X.lower[(size_t)l]), nk.push_back(l);
                z.insert(z.end(), c.begin() + (long)(w.b - o0), c.end());
                nk.insert(nk.end(), k.begin() + (long)w.b, k.begin() + (long)o1);
                const std::vector<CsTok> t = place(cur, w.i0, w.i1, nk, z);
                const float s = score(t, mean, cs);
                if (s > cs) cur = t, cs = s, changed = any = true;
            }
            if (!any) break;
        }
        return changed;
    }
    // The words' texts, each letter run lower case, with a capital, in capitals or as its reading has it: what all the
    // readings see best
    std::vector<std::string> cased(const std::vector<CsTok>& t) {
        const float cc = 1.f, ca = 2.f, cx = cf.own_case[t.size() > 2];  // least evidence for a first capital, for all capitals, for the reading's own case
        std::vector<int> k = key(t);
        std::vector<float> d(k.size(), 0.f), e;
        for (int r = 1; r < K_SCRIPTS; r++) {
            std::vector<float> z(k.size(), 0.f);
            int n = 0;
            for (const CsView* q : vs)
                if (q->reader == r) {
                    lx_view_case(q->L.lv, k, e), n++;
                    for (size_t i = 0; i < e.size(); i++) z[i] += e[i];
                }
            for (size_t i = 0; n && i < z.size(); i++) d[i] += (r == 2 ? 1.f : cf.other) * z[i] / (float)n;
        }
        std::vector<std::string> out;
        size_t at = 0;
        for (size_t w = 0; w < t.size(); w++) {
            if (w) at++;
            const std::vector<int>& kw = t[w].first->key[(size_t)t[w].second];
            U32 c = utf8_cps(t[w].first->o.words[(size_t)t[w].second].text);
            if (c.size() == kw.size())
                for (size_t i = 0; i < kw.size();) {
                    size_t j = i;
                    float up = 0, own = 0;
                    int nu = 0;
                    for (; j < kw.size() && kw[j] >= 0; j++) {
                        const bool u = c[j] == X.upper[(size_t)kw[j]] && X.upper[(size_t)kw[j]] != X.lower[(size_t)kw[j]];
                        up += d[at + j], own += u ? d[at + j] : 0.f, nu += u;
                    }
                    if (j == i) {
                        i++;
                        continue;
                    }
                    const float s[4] = {0.f, d[at + i] - cc, j - i > 1 ? up - ca : -1e9f, own - cx};
                    int b = (int)(std::max_element(s, s + 4) - s);
                    for (size_t x = i; b < 3 && x < j; x++) c[x] = b == 2 || (b == 1 && x == i) ? X.upper[(size_t)kw[x]] : X.lower[(size_t)kw[x]];
                    i = j;
                }
            size_t up = 0, low = 0;
            for (uint32_t x : c)
                if (x != 0x131) up += x >= 'A' && x <= 'Z', low += x >= 'a' && x <= 'z';
            for (uint32_t& x : c)
                if (x == 0x131 && up > 1 && !low) x = 'I';  // (the small letter among capitals)
            at += kw.size();
            std::string s;
            for (uint32_t x : c) utf8_put(s, x);
            out.push_back(s);
        }
        return out;
    }
    std::vector<int> bare(std::vector<int> w) const {
        for (int& c : w)
            if (c >= 0) c = nomark[(size_t)c];
        return w;
    }
    // Readings without marks: the same with the marks the word list knows, as the line's own reading sees them
    void marks(CsView& V, const LexView& own) {
        const size_t n = V.p.size();
        std::map<std::vector<int>, std::shared_ptr<LxLocal>> lines;
        for (size_t q = 0; q < n; q++) {
            CsProp p = V.p[q];
            bool any = false;
            for (size_t w = 0; w < p.key.size(); w++) {
                const std::vector<int> w0 = p.key[w];
                float bs = -1e30f;
                std::vector<int> bw = w0;
                for (size_t i = 0; i < w0.size();) {
                    size_t j = i;
                    std::vector<int> run;
                    while (j < w0.size() && w0[j] >= 0) run.push_back(w0[j++]);
                    std::vector<std::vector<int>> c;
                    if (run.size() > 1) X.marked(run, nomark, 12, c);
                    if (c.size() > (size_t)(X.find(run) != 0)) {
                        const std::vector<int> k = key(whole(p));  // the line; the run is at [f, f + run.size())
                        size_t f = i;
                        for (size_t u = 0; u < w; u++) f += p.key[u].size() + 1;
                        // the prior of the words around it is all of the prior that changes
                        size_t f0 = f, f1 = f + run.size();
                        for (int u = 0; u < 2 && f0; u++)
                            while (f0 && (k[--f0] != space)) {}
                        for (int u = 0; u < 2 && f1 < k.size(); u++)
                            while (f1 < k.size() && k[f1++] != space) {}
                        std::vector<int> z(k.begin() + (long)f0, k.begin() + (long)f1);
                        LxLocal& J = lines[k] ? *lines[k] : *(lines[k] = std::make_shared<LxLocal>(own, lines.find(k)->first));
                        auto see = [&](const std::vector<int>& x) {
                            std::copy(x.begin(), x.end(), p.key[w].begin() + (long)i), std::copy(x.begin(), x.end(), z.begin() + (long)(f - f0));
                            const float v = J.ok ? J.score((int)f, (int)(f + run.size()), x) : lx_view_score(own, key(whole(p)));
                            return v + 0.5f * lx_key_prior(X, M, LexCfg(), pi, z).p;
                        };
                        if (bs < -1e29f) bs = see(run);
                        for (const std::vector<int>& x : c) {
                            const float s = see(x);
                            if (s > bs) bs = s, bw = p.key[w];
                        }
                        p.key[w] = bw;
                    }
                    i = std::max(j, i + 1);
                }
                if (p.key[w] == w0) continue;
                U32 c = utf8_cps(p.o.words[w].text);
                if (c.size() != w0.size()) return;
                std::string s;
                for (size_t i = 0; i < w0.size(); i++) {
                    if (w0[i] != p.key[w][i]) c[i] = c[i] == X.upper[(size_t)w0[i]] ? X.upper[(size_t)p.key[w][i]] : X.lower[(size_t)p.key[w][i]];
                    utf8_put(s, c[i]);
                }
                p.o.words[w].text = s, any = true;
            }
            if (!any) continue;
            p.o.text.clear();
            for (size_t w = 0; w < p.o.words.size(); w++) p.o.text += (w ? " " : "") + p.o.words[w].text;
            V.p.push_back(p);
        }
    }
    // b is a with characters left out: the usual error of a second reading (letters it did not see), hardly ever a better one
    static bool lost(const std::vector<int>& a, const std::vector<int>& b) {
        size_t j = 0;
        for (size_t i = 0; i < a.size() && j < b.size(); i++) j += a[i] == b[j];
        return j == b.size() && b.size() < a.size();
    }
    float one(const LexView& v, const std::vector<CsTok>& t) const {
        const std::vector<int> k = key(t);
        return lx_view_score(v, k) + 0.5f * lx_key_prior(X, M, LexCfg(), pi, k).p;
    }
    // where the other text differs, its words in place of the current ones when that scores better
    bool merge(std::vector<CsTok>& cur, float& cs, const std::vector<CsTok>& b, bool mean, const float* back = nullptr) {
        if (mean) base(cur);
        // (back: b is the line's own reading; its words return unless the others beat them by back[0], or when the
        // readings alone prefer them by more than back[1] - back[2] where the new words are not all in the word list)
        const std::vector<CsTok> a = cur;
        size_t n = a.size(), m = b.size();
        auto k = [](const CsTok& t) -> const std::vector<int>& { return t.first->key[(size_t)t.second]; };
        std::vector<int> d((n + 1) * (m + 1), 0);  // longest common subsequence of the words from (i, j) on
        for (size_t i = n; i-- > 0;)
            for (size_t j = m; j-- > 0;)
                d[i * (m + 1) + j] = k(a[i]) == k(b[j]) || bare(k(a[i])) == bare(k(b[j])) ? 1 + d[(i + 1) * (m + 1) + j + 1] : std::max(d[(i + 1) * (m + 1) + j], d[i * (m + 1) + j + 1]);
        struct Gap {
            size_t i0, i1, j0, j1;
        };
        std::vector<Gap> gaps;
        size_t i = 0, j = 0, i0 = 0, j0 = 0;
        for (;;) {
            bool end = i == n || j == m;
            if (end || bare(k(a[i])) == bare(k(b[j]))) {
                size_t e = end ? n : i, f = end ? m : j;
                if (e > i0 || f > j0) gaps.push_back({i0, e, j0, f});
                if (end) break;
                if (k(a[i]) != k(b[j])) gaps.push_back({i, i + 1, j, j + 1});
                i0 = ++i, j0 = ++j;
            } else if (d[(i + 1) * (m + 1) + j] >= d[i * (m + 1) + j + 1]) {
                i++;
            } else {
                j++;
            }
        }
        bool changed = false;
        for (size_t g = gaps.size(); g-- > 0;) {  // (from the right: the positions left of a change stay valid)
            const Gap& G = gaps[g];
            std::vector<Gap> tr{G};
            if (G.i1 - G.i0 == G.j1 - G.j0 && G.i1 - G.i0 > 1)
                for (size_t q = 0; q < G.i1 - G.i0; q++) tr.push_back({G.i0 + q, G.i0 + q + 1, G.j0 + q, G.j0 + q + 1});
            if (back && tr.size() > 1) tr.erase(tr.begin());
            for (const Gap& T : tr) {
                std::vector<CsTok> t(cur.begin(), cur.begin() + T.i0);
                t.insert(t.end(), b.begin() + T.j0, b.begin() + T.j1);
                t.insert(t.end(), cur.begin() + T.i1, cur.end());
                if (t.empty()) continue;
                float s = score(t, mean, back ? -1e30f : cs);
                bool take = s > cs + 1e-3f;
                if (back) {
                    std::vector<CsTok> o(cur.begin() + T.i0, cur.begin() + T.i1);
                    const bool known = !o.empty() && lx_key_prior(X, M, LexCfg(), pi, key(o)).known;
                    take = s > cs - back[0] || evidence(t, mean) > evidence(cur, mean) + back[known ? 1 : 2] ||
                           lx_view_score(vs[0]->L.lv, key(t)) > lx_view_score(vs[0]->L.lv, key(cur)) + back[3];
                    std::vector<int> x = key(std::vector<CsTok>(b.begin() + (long)T.j0, b.begin() + (long)T.j1)), y = key(o);
                    for (std::vector<int>* z : {&x, &y}) z->erase(std::remove(z->begin(), z->end(), space), z->end());
                    const size_t dg = (size_t)std::count_if(x.begin(), x.end(), [](int c) { return c <= -10 - '0' && c >= -10 - '9'; });
                    const bool number = dg && 2 * dg >= x.size();
                    if (!cf.own_stays) take = number;  // (handwriting: only its numbers)
                    else
                    if (!take && T.i1 > T.i0) take = number && (lost(x, y) || lost(y, x));  // numbers, which no list can confirm, neither lose nor gain a digit
                    for (size_t q = T.j0; q < T.j1 && !take; q++) {
                        auto c = seen->find(k(b[q]));  // (a word that the page has several times)
                        take = c != seen->end() && c->second > 1 && c->first.size() > 4;
                    }
                }
                if (take) {
                    cur = t, cs = s, changed = true;
                    if (mean) base(cur);
                    if (!back && (T.i1 - T.i0 != T.j1 - T.j0 || &T == &tr[0])) break;
                }
            }
        }
        return changed;
    }
};

// B's picture and its place in the image, for another reading
static void cs_picture(NLine& N, const NLine& B) {
    N.n = B.n, N.m = B.m, N.x0 = B.x0, N.y0 = B.y0, N.x1 = B.x1, N.y1 = B.y1, N.up = B.up, N.lo = B.lo;
    N.cw = B.cw, N.crop = B.crop, N.piece = B.piece, N.mx0 = B.mx0, N.my0 = B.my0, N.mt = B.mt, N.mi = B.mi, N.ntri = B.ntri;
    std::memcpy(N.A, B.A, sizeof N.A);
}
// Another picture of the crop (rgb, w x h) that L shows: 2 wider, 4 the top and bottom 6 % cut, 8 sheared; ok: there is one
static bool cs_vary(Core& C, const u8* rgb, int w, int h, const NLine& L, int b, NLine& N, bool& ok) {
    ok = false;
    if (b == 4) {
        const int c = (int)std::nearbyint((double)h * 0.06);
        if (!c || h - 2 * c <= 4) return true;
        if (!crop_line(C, rgb + (size_t)c * w * 3, w, h - 2 * c, N)) return false;
        N.A[5] = (float)c;
        return ok = true;
    }
    N.n = L.n, N.m = L.m, N.x1 = L.x1, N.y1 = L.y1, N.up = L.up, N.lo = L.lo;
    ok = true;
    if (b == 2) {
        N.cw = std::max(1, (int)std::nearbyint(L.cw * 1.25));
        N.crop.resize((size_t)60 * N.cw * 3);
        cv_resize_u8(L.crop.data(), L.cw, 60, 3, N.crop.data(), N.cw, 60);
        N.A[0] = (float)((double)w / N.cw), N.A[4] = (float)((double)h / 60);
        return true;
    }
    // by 0.2 (11 degrees): sloping handwriting upright
    std::memcpy(N.A, L.A, sizeof N.A);
    N.cw = L.cw + 12;
    N.crop.resize((size_t)60 * N.cw * 3);
    for (int y = 0; y < 60; y++)
        for (int x = 0; x < N.cw; x++) {
            const double sx = std::min(std::max(x - 6 - 0.2 * (y - 29.5), 0.0), L.cw - 1.0);
            const int x0 = (int)sx, x1 = std::min(x0 + 1, L.cw - 1);
            const u8* s = &L.crop[(size_t)y * L.cw * 3];
            for (int c = 0; c < 3; c++) N.crop[((size_t)y * N.cw + x) * 3 + c] = (u8)std::nearbyint(s[x0 * 3 + c] * (1 - (sx - x0)) + s[x1 * 3 + c] * (sx - x0));
        }
    return true;
}
// Page mode: a Latin line that its reading leaves in doubt is read by the other recognizers too, and what all of them and
// the word prior like best takes its place, word by word. A word that differs in its marks only stays.
static std::string cs_bare(const std::string& s) {
    std::string r;
    for (uint32_t c : utf8_cps(s)) {
        if (c == 0xBF || c == 0xA1 || c == 0xAA || c == 0xBA || c == 0xB0 || c == 0xB9 || c == 0xB2 || c == 0xB3) continue;  // (the others do not have them)
        U32 d = py_nfd(U32{c});
        const uint32_t x = c == 0xDF ? 'b' : d.empty() ? c : d[0];
        utf8_put(r, x >= 'A' && x <= 'Z' ? x + 32 : x);
    }
    return r;
}
// The best text of a line's own reading (V0, words o) and the others' (X); false: the line stays as it is
// plain: Q is set up for handwriting, whose numbers are decided as in print, with these settings
static bool cs_better(Consensus& Q, const CsView& V0, std::vector<CsView>& X, const std::vector<OutWord>& o, std::vector<OutWord>& nw, const CsCfg* plain = nullptr) {
    const std::vector<CsTok> t0 = Consensus::whole(V0.p[0]);
    const std::vector<int> k0 = Q.key(t0);
    for (CsView& V : X) Q.marks(V, V0.L.lv);
    std::vector<CsTok> t;
    auto pick = [&](const std::vector<CsTok>& t0) {
        Q.memo.clear();
        t = Q.best();
        // the line's own words stay unless the others are better by that much
        size_t most = 0;
        for (const CsView* v : Q.vs)
            for (const CsProp& z : v->p) most = std::max(most, z.key.size());
        float cs = Q.score(t, most > 2);
        const int ln = most > 2;
        const float back[4] = {Q.cf.p_keep[ln], Q.cf.p_ev[ln], Q.cf.p_unk, Q.cf.p_own[ln]};
        Q.merge(t, cs, t0, most > 2, back);
    };
    if (plain) {
        for (const CsView& V : X)
            if (!V.b) Q.vs.push_back(&V);
        const CsCfg own = Q.cf;
        Q.cf = *plain;
        pick(t0);
        Q.cf = own, Q.vs.resize(1);
    }
    for (const CsView& V : X) Q.vs.push_back(&V);
    pick(plain ? std::vector<CsTok>(t) : t0);
    if (Q.key(t) == k0) return false;
    bool alnum = false;
    for (int c : k0) alnum = alnum || c >= 0 || (c <= -10 - '0' && c >= -10 - '9');
    const LexPrior np = lx_key_prior(Q.X, Q.M, LexCfg(), Q.pi, Q.key(t));
    if (!alnum && !(np.known && !np.mixed && np.letters >= 3)) return false;
    // the words that stay keep their marks, boxes and confidences
    nw.clear();
    for (const CsTok& w : t) nw.push_back(w.first->o.words[(size_t)w.second]);
    if (!Q.cf.own_stays) {
        const std::vector<std::string> ws = Q.cased(t);
        for (size_t i = 0; i < nw.size() && ws.size() == nw.size(); i++) nw[i].text = ws[i];
    }
    const size_t na = nw.size(), nb = o.size();  // (longest common subsequence)
    std::vector<std::string> ba, bb;
    for (const OutWord& w : nw) ba.push_back(cs_bare(w.text));
    for (const OutWord& w : o) bb.push_back(cs_bare(w.text));
    std::vector<int> d((na + 1) * (nb + 1), 0);
    for (size_t i = na; i-- > 0;)
        for (size_t j = nb; j-- > 0;)
            d[i * (nb + 1) + j] = ba[i] == bb[j] ? 1 + d[(i + 1) * (nb + 1) + j + 1] : std::max(d[(i + 1) * (nb + 1) + j], d[i * (nb + 1) + j + 1]);
    for (size_t i = 0, j = 0; i < na && j < nb;) {
        if (ba[i] == bb[j]) nw[i++] = o[j++];
        else if (d[(i + 1) * (nb + 1) + j] >= d[i * (nb + 1) + j + 1]) i++;
        else j++;
    }
    return true;
}
// A page line's picture again (it is dropped once the line has its result)
static bool cs_again(const NPage& pg, const NLine& P, NLine& L) {
    L.n = P.n, L.m = P.m, L.x0 = P.x0, L.y0 = P.y0, L.x1 = P.x1, L.y1 = P.y1, L.up = P.up, L.lo = P.lo;
    L.script = P.script, L.style = P.style, L.has_sconf = P.has_sconf, L.sconf = P.sconf, L.hw = P.hw;
    return (L.n < 2 ? n_rectify_rect(pg, L) : n_rectify_poly(pg, L)) == 1;
}
// The text of the greedy runs as folded labels, words with one space between them
static std::vector<int> cs_greedy(const LexMap& M, const std::vector<i64>& rid, int space, int& words) {
    std::vector<int> k;
    words = 0;
    bool gap = true;
    for (i64 id : rid) {
        const int l = M.lab[(size_t)id] >= 0 ? M.lab[(size_t)id] : M.key[(size_t)id];
        if (l == space || M.lab[(size_t)id] == LX_SPACE) {
            gap = true;
            continue;
        }
        if (gap && !k.empty()) k.push_back(space);
        words += gap, gap = false;
        k.push_back(l);
    }
    return k;
}
static bool cs_page(Core& C, void* page, std::vector<OLine>& ol) {
    CsCfg cf, hand;  // print, handwriting
    hand.own_stays = false;
    cf.line_prior = cf.page_prior, cf.len[0] = cf.len[1] = cf.mark[0] = cf.mark[1] = 0, cf.search = false, cf.common[0] = cf.common[1] = 0;
    NEng* E = eng_get(C.eng);
    NPage& pg = *(NPage*)page;
    const std::string& lat = C.M.script_profile[2];
    const std::shared_ptr<LexMap>& Mp = E->profile(native_prof(C, lat)->idx)->lxm;
    const LexMap& M = *Mp;
    std::vector<const LexLine*> ll;
    std::vector<int> todo;
    for (size_t k = 0; k < ol.size(); k++) {
        const Item& it = *ol[k].it;
        const LexView& lv = pg.L[(size_t)it.i].lv;
        if (it.has_bidi || (lv.F.empty() && !lv.sure) || !(it.prof == lat || (it.script == 1 && it.r->hor && !pg.L[(size_t)it.i].flipped))) continue;
        ll.push_back(&pg.L[(size_t)it.i].lex);
        todo.push_back((int)k);
    }
    if (todo.empty()) return true;
    std::vector<float> pi;
    lx_mixture(*C.lex, ll, pi);
    for (int r = 1; r < K_SCRIPTS; r++)
        if (cf.readers >> r & 1) lex_other(C, *E, r);
    const std::vector<int> nomark = cs_nomark(*C.lex);
    std::map<std::vector<int>, int> seen;
    for (int k : todo)
        for (const OWord& w : ol[(size_t)k].words) {
            std::vector<int> z;
            for (uint32_t c : utf8_cps(w.text)) z.push_back(lx_key_of(M, c));
            seen[z]++;
        }
    std::vector<OLine> neu(ol.size());
    std::vector<char> got(ol.size(), 0);
    std::atomic<bool> fail(false);
    // the reading of the picture B by the recognizer of script r
    auto read = [&](const NLine& B, bool flipped, int r, CsView& V) {
        try {
            V.reader = r, V.page = &ll;
            cs_picture(V.L, B);
            if (!cs_read(C, *E, flipped, V)) fail = true;
        } catch (...) {
            fail = true;
        }
    };
    std::vector<int> rs;
    for (int r = 1; r < K_SCRIPTS; r++)
        if (cf.readers >> r & 1) rs.push_back(r);
    // The Latin lines in three rounds: which are unsure, the readings (line by line and recognizer by recognizer, the
    // long ones first), the decisions
    struct Work {
        int k = 0;
        CsView V0;
        OutLine o;
        bool flipped = false, hand = false;
        std::vector<CsView> X;
        std::vector<CsView> P;  // handwriting: the sheared picture, one for each recognizer
    };
    std::vector<std::unique_ptr<Work>> work(ol.size());
    auto unsure = [&](int k) {
        const OLine& O = ol[(size_t)k];
        NLine& PL = pg.L[(size_t)O.it->i];
        std::unique_ptr<Work> W(new Work());
        W->k = k, W->flipped = PL.flipped, W->hand = PL.hw > cf.hw;
        W->o.text = O.text;
        for (const OWord& w : O.words) {
            OutWord x;
            x.text = w.text, x.conf = w.conf;
            for (int z = 0; z < 8; z++) x.box[z] = w.box[z];
            W->o.words.push_back(x);
        }
        CsProp p;
        if (!cs_prop(M, W->o, p)) return;
        W->V0.p.push_back(p);
        const std::vector<int> k0 = Consensus::key_of(Consensus::whole(W->V0.p[0]), lx_key_of(M, ' '));
        if (PL.lv.sure) {  // its frames were not kept: its text as read has more than its best path, which is enough
            int n;
            if (cs_greedy(M, PL.rid, lx_key_of(M, ' '), n) == k0) return;
            NLine A;  // another text by now (the dictionary, the accents)
            A.view = true;
            if (!cs_again(pg, PL, A) || n_read(*E, *E->profile(PL.prof), A, PL.flipped, false) < 0) {
                fail = true;
                return;
            }
            PL.lv = std::move(A.lv);
        }
        W->V0.L.lv = std::move(PL.lv);
        const LexPrior p0 = lx_key_prior(*C.lex, M, LexCfg(), pi, k0);
        if (lx_view_score(W->V0.L.lv, k0) > (p0.known ? cf.p_known : cf.p_any) * (float)p.key.size()) return;
        if (cs_again(pg, PL, W->V0.L)) work[(size_t)k] = std::move(W);
    };
    auto decide = [&](Work& W) {
        Consensus Q{*C.lex, M, W.hand ? hand : cf, pi, {&W.V0}, &seen, nullptr, {}, lx_key_of(M, ' '), nomark};
        std::vector<OutWord> nw;
        if (!cs_better(Q, W.V0, W.X, W.o.words, nw, W.hand ? &cf : nullptr)) return;
        OLine& N = neu[(size_t)W.k];
        for (const OutWord& w : nw) {
            OWord x;
            x.text = w.text, x.conf = (float)w.conf;
            for (int z = 0; z < 8; z++) x.box[z] = (float)w.box[z];
            N.text += (N.text.empty() ? "" : " ") + w.text;
            N.words.push_back(x);
        }
        got[(size_t)W.k] = N.text != ol[(size_t)W.k].text;
    };
    // The Latin words inside a Chinese or Japanese line: cut out and read by the recognizers of the alphabets
    auto inside = [&](int k) {
        OLine N = ol[(size_t)k];
        NLine& PL = pg.L[(size_t)N.it->i];
        if (PL.lv.sure) return;
        std::vector<Run> R;
        for (const NWord& w : PL.words) R.insert(R.end(), w.begin(), w.end());
        U32 c;
        std::vector<size_t> word;   // character -> word
        std::vector<char> gap;      // a space before it
        for (size_t w = 0; w < N.words.size(); w++)
            for (uint32_t x : utf8_cps(N.words[w].text)) c.push_back(x), word.push_back(w);
        {
            bool s = false;
            U32 u;
            for (uint32_t x : utf8_cps(N.text)) {
                if (x == ' ') s = true;
                else u.push_back(x), gap.push_back(s), s = false;
            }
            if (u != c || c.size() != R.size()) return;
        }
        auto letter = [&](uint32_t x) { return x < 0x250 && lx_key_of(M, x) >= 0; };
        auto part = [&](uint32_t x) { return letter(x) || (x > ' ' && x < 0x7F); };
        NLine L;
        bool cut = false;
        const bool hd = PL.hw > cf.hw;  // (handwriting: as the Latin lines of handwriting)
        for (size_t e = c.size(); e > 0;) {  // (from the right)
            if (!part(c[e - 1])) {
                e--;
                continue;
            }
            size_t a = e;
            while (a > 0 && part(c[a - 1])) a--;
            size_t i0 = a, i1 = e;
            e = a;
            while (i0 < i1 && !letter(c[i0])) i0++;
            while (i1 > i0 && !letter(c[i1 - 1])) i1--;
            if (i1 < i0 + 2) continue;
            CsView V0;
            V0.reader = 1;
            OutLine o;
            for (size_t i = i0; i < i1; i++) {
                if (i == i0 || gap[i]) o.words.emplace_back(), o.text += i == i0 ? "" : " ";
                utf8_put(o.words.back().text, c[i]), utf8_put(o.text, c[i]);
            }
            CsProp p;
            if (!cs_prop(M, o, p)) continue;
            V0.p.push_back(p);
            const int f0 = (int)R[i0].a, f1 = (int)R[i1 - 1].b, T = (int)PL.lv.F.size();
            if (f0 < 0 || f1 < f0 || f1 >= T) continue;
            V0.L.lv.F.assign(PL.lv.F.begin() + f0, PL.lv.F.begin() + f1 + 1);
            for (const LxFrame& f : V0.L.lv.F) V0.L.lv.path += f.mx;
            Consensus Q{*C.lex, M, hd ? hand : cf, pi, {&V0}, &seen, nullptr, {}, lx_key_of(M, ' '), nomark};
            const std::vector<int> k0 = Q.key(Consensus::whole(V0.p[0]));
            const LexPrior p0 = lx_key_prior(*C.lex, M, LexCfg(), pi, k0);
            if (lx_view_score(V0.L.lv, k0) > (p0.known ? cf.p_known : cf.p_any) * (float)p.key.size()) continue;
            if (!cut && !cs_again(pg, PL, L)) return;
            cut = true;
            // between the neighbours' frames
            const double fx = (double)L.cw / T, l = i0 ? ((double)R[i0 - 1].b + f0) / 2 + 0.5 : std::max(0.0, f0 - 3.0), r = i1 < R.size() ? ((double)f1 + R[i1].a) / 2 + 0.5 : std::min((double)T, f1 + 4.0);
            const int x0 = std::max(0, (int)(l * fx)), x1 = std::min(L.cw, (int)std::ceil(r * fx));
            if (x1 - x0 < 8) continue;
            NLine B;
            cs_picture(B, L);
            B.cw = x1 - x0;
            B.crop.resize((size_t)60 * B.cw * 3);
            for (int y = 0; y < 60; y++) std::memcpy(&B.crop[(size_t)y * B.cw * 3], &L.crop[((size_t)y * L.cw + x0) * 3], (size_t)B.cw * 3);
            std::vector<CsView> X;
            std::vector<OutWord> nw;
            for (int r = 1; r < K_SCRIPTS; r++)
                if ((cf.readers | 1 << 2) >> r & 1) {
                    CsView V;
                    read(B, false, r, V);
                    if (!V.p.empty()) X.push_back(std::move(V));
                }
            if (hd && !X.empty() && !fail) {  // still in doubt: the sheared picture too
                float m = lx_view_score(V0.L.lv, k0), n = 1;
                for (const CsView& V : X) m += lx_view_score(V.L.lv, k0), n++;
                const size_t nk = p.key.size();
                const float least = nk > 2 ? (p0.known ? hand.line_known : hand.line_any) : p0.known ? hand.word_known : hand.word_any;
                NLine S;
                bool ok = false;
                if (m / n <= least * (float)nk && cs_vary(C, nullptr, 0, 0, B, 8, S, ok) && ok)
                    for (int r = 1; r < K_SCRIPTS; r++)
                        if ((cf.readers | 1 << 2) >> r & 1) {
                            CsView V;
                            read(S, false, r, V);
                            V.b = 8;
                            if (!V.p.empty()) X.push_back(std::move(V));
                        }
            }
            if (fail) return;
            if (X.empty()) continue;
            if (!cs_better(Q, V0, X, o.words, nw, hd ? &cf : nullptr) || nw.empty()) continue;
            // the new words in the place of the characters [i0, i1) of the text and the words
            U32 u;
            size_t n = 0;
            for (uint32_t x : utf8_cps(N.text)) {
                if (x == ' ' && n > i0 && n < i1) continue;
                if (x != ' ' && n++ >= i0 && n <= i1) {
                    if (n - 1 == i0)
                        for (size_t j = 0; j < nw.size(); j++) {
                            if (j) u.push_back(' ');
                            for (uint32_t y : utf8_cps(nw[j].text)) u.push_back(y);
                        }
                    continue;
                }
                u.push_back(x);
            }
            N.text.clear();
            for (uint32_t x : u) utf8_put(N.text, x);
            const size_t w0 = word[i0], w1 = word[i1 - 1];
            std::vector<std::string> s;
            for (const OutWord& w : nw) s.push_back(w.text);
            std::string pre, post;  // (a segment further right in the same word may have been replaced already)
            const U32 cw0 = utf8_cps(N.words[w0].text), cw1 = utf8_cps(N.words[w1].text);
            const size_t b0 = std::lower_bound(word.begin(), word.end(), w0) - word.begin(), b1 = std::lower_bound(word.begin(), word.end(), w1) - word.begin();
            for (size_t i = 0; i < i0 - b0; i++) utf8_put(pre, cw0[i]);
            for (size_t i = i1 - b1; i < cw1.size(); i++) utf8_put(post, cw1[i]);
            s.front() = pre + s.front(), s.back() += post;
            std::vector<OWord> W(s.size());
            const OWord A = N.words[w0], Z = N.words[w1];
            float conf = 1;
            for (size_t w = w0; w <= w1; w++) conf = std::min(conf, N.words[w].conf);
            double all = 0, at = 0;
            for (const std::string& x : s) all += (double)utf8_cps(x).size() + 1;
            for (size_t j = 0; j < s.size(); j++) {
                W[j].text = s[j], W[j].conf = conf;
                if (s.size() == w1 - w0 + 1) {
                    std::memcpy(W[j].box, N.words[w0 + j].box, sizeof W[j].box);
                    continue;
                }
                const double len = (double)utf8_cps(s[j]).size() + 1, q0 = at / all, q1 = (at + len - 1) / (all - 1);
                at += len;
                for (int z = 0; z < 2; z++) {  // (corners: upper left, upper right, lower right, lower left)
                    W[j].box[z] = (float)(A.box[z] + (Z.box[2 + z] - A.box[z]) * q0), W[j].box[2 + z] = (float)(A.box[z] + (Z.box[2 + z] - A.box[z]) * q1);
                    W[j].box[6 + z] = (float)(A.box[6 + z] + (Z.box[4 + z] - A.box[6 + z]) * q0), W[j].box[4 + z] = (float)(A.box[6 + z] + (Z.box[4 + z] - A.box[6 + z]) * q1);
                }
            }
            N.words.erase(N.words.begin() + (long)w0, N.words.begin() + (long)w1 + 1);
            N.words.insert(N.words.begin() + (long)w0, W.begin(), W.end());
            got[(size_t)k] = 1;
        }
        if (got[(size_t)k]) neu[(size_t)k] = N;
    };
    par_for((int)todo.size(), C.threads, todo.data(), [&](int k) { ol[(size_t)k].it->prof == lat ? unsure(k) : inside(k); });
    std::vector<std::pair<int, int>> jobs;  // line, recognizer
    for (size_t k = 0; k < work.size(); k++)
        if (work[k]) {
            work[k]->X.resize(rs.size());
            for (size_t r = 0; r < rs.size(); r++) jobs.emplace_back((int)k, (int)r);
        }
    std::stable_sort(jobs.begin(), jobs.end(), [&](const std::pair<int, int>& a, const std::pair<int, int>& b) { return work[(size_t)a.first]->V0.L.cw > work[(size_t)b.first]->V0.L.cw; });
    if (!fail) par_for((int)jobs.size(), C.threads, nullptr, [&](int j) {
        Work& W = *work[(size_t)jobs[(size_t)j].first];
        const size_t r = (size_t)jobs[(size_t)j].second;
        read(W.V0.L, W.flipped, rs[r], W.X[r]);
    });
    // handwriting that is still in doubt: the sheared picture too
    std::vector<std::pair<int, int>> more;  // line, recognizer
    for (size_t k = 0; k < work.size() && !fail; k++) {
        if (!work[k] || !work[k]->hand) continue;
        Work& W = *work[k];
        const std::vector<int> k0 = Consensus::key_of(Consensus::whole(W.V0.p[0]), lx_key_of(M, ' '));
        const bool kn = lx_key_prior(*C.lex, M, LexCfg(), pi, k0).known;
        float m = lx_view_score(W.V0.L.lv, k0), n = 1;
        for (const CsView& V : W.X)
            if (!V.p.empty()) m += lx_view_score(V.L.lv, k0), n++;
        const size_t nw = W.V0.p[0].key.size();
        const float least = nw > 2 ? (kn ? hand.line_known : hand.line_any) : kn ? hand.word_known : hand.word_any;
        if (m / n > least * (float)nw) continue;
        W.P.resize(K_SCRIPTS);
        for (int r = 1; r < K_SCRIPTS; r++)
            if ((cf.readers | 1 << 2) >> r & 1) more.emplace_back((int)k, r);
    }
    if (!fail) par_for((int)more.size(), C.threads, nullptr, [&](int j) {
        Work& W = *work[(size_t)more[(size_t)j].first];
        CsView& V = W.P[(size_t)more[(size_t)j].second];
        NLine B;
        bool ok;
        if (!cs_vary(C, nullptr, 0, 0, W.V0.L, 8, B, ok) || !ok) return;
        read(B, W.flipped, more[(size_t)j].second, V);
        V.b = 8;
    });
    for (const std::pair<int, int>& j : more) work[(size_t)j.first]->X.push_back(std::move(work[(size_t)j.first]->P[(size_t)j.second]));
    std::vector<Work*> todo2;
    for (const std::unique_ptr<Work>& W : work) {
        if (!W) continue;
        W->X.erase(std::remove_if(W->X.begin(), W->X.end(), [](const CsView& V) { return V.p.empty(); }), W->X.end());
        if (!W->X.empty()) todo2.push_back(W.get());
    }
    if (!fail) par_for((int)todo2.size(), C.threads, nullptr, [&](int j) { decide(*todo2[(size_t)j]); });
    if (fail) return C.err = C.err.empty() ? "consensus pass failed" : C.err, false;
    for (size_t k = 0; k < ol.size(); k++)
        if (got[k]) ol[k].text = neu[k].text, ol[k].words = neu[k].words;
    return true;
}

// The image as one text line, read as often as it needs. In page mode (cut) it is only taken when it is certain
// (taken = false otherwise), or, where the page pipeline has read the image too and that reading counts as one more
// proposal, when it beats it. In crop mode it always is.
struct CsSure {  // how a reading stands
    bool certain = false;
    int n = 0;        // its characters
    double conf = 0;  // mean word confidence
    int script = 0;   // its script, where that is not Latin
    bool latin = false;  // (asked for: read it as Latin whatever it looks like)
    bool skip[2] = {false, false};  // (then: the quarter turns that were read as Latin at once)
};
// Is the text made of letters that Latin ones look like (and Latin ones)? letters: how many; small: some look like small
// capitals only
static bool cs_alike(const std::string& t, int& letters, bool& small) {
    static const std::set<uint32_t> A = {0x410, 0x412, 0x415, 0x405, 0x406, 0x408, 0x41A, 0x41C, 0x41D, 0x41E, 0x420, 0x421, 0x422, 0x423, 0x425, 0x430, 0x435, 0x43E, 0x440, 0x441, 0x443, 0x445, 0x456, 0x458, 0x455, 0x391, 0x392, 0x395, 0x396, 0x397, 0x399, 0x39A, 0x39C, 0x39D, 0x39F, 0x3A1, 0x3A4, 0x3A5, 0x3A7, 0x3BF};
    static const std::set<uint32_t> B = {0x432, 0x43A, 0x43C, 0x43D, 0x442};
    letters = 0, small = false;
    for (uint32_t c : utf8_cps(t)) {
        const bool latin = c < 0x80 ? std::isalpha((int)c) != 0 : c < 0x250 && c != 0xD7 && c != 0xF7 && c >= 0xC0;
        if (c < 0xC0 && !latin) continue;
        if (!latin && !A.count(c) && !B.count(c)) return false;
        small = small || B.count(c), letters++;
    }
    return letters > 0;
}
// Crop mode with the lexicon. A crop much higher than wide is, unless it is a narrow character, a line written up or down
// the picture: it is read turned as well, either way (PaddleOCR turns every crop at least 1.5 times as high as wide). The
// more confident turned reading is taken when it is certain and the upright one is not, or is shorter. When neither is
// certain, its letters may stand one below the other. An uncertain word of another shape may climb, fall or bend.
// How sure a reading is: the mean confidence of its words by their length, the least one, its characters
struct CjkConf {
    double mean = 0, least = 1;
    int n = 0;
    bool cjk = false;  // it has Chinese characters, kana or Hangul
    explicit CjkConf(const PageOut& P) {
        for (const OutLine& o : P.lines)
            for (const OutWord& q : o.words) {
                const std::vector<uint32_t> c = utf8_cps(q.text);
                const int k = (int)c.size();
                for (uint32_t x : c) cjk = cjk || x >= 0x2E80;
                mean += q.conf * k, n += k, least = std::min(least, q.conf);
            }
        if (n) mean /= n; else least = 0;
    }
};
static bool cs_single() {  // everything runs on the caller's thread
#ifdef ONEOCR_WEBGPU
    return g_webgpu.load();
#elif defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
    return true;
#else
    return false;
#endif
}
static void lang_crop(const Lexicon& X, const LexMap& M, const NLine& L, OutLine& o);  // core/lang.inc
static bool crop_consensus(Core& C, NEng& E, const u8* rgb, int w, int h, const CsPage* cut, PageOut& out, bool& taken, CsSure* sure) {
    taken = true;
    const PageOut* page = cut && cut->read ? &cut->P : nullptr;
    if (!lex_send(C)) return false;
    const CsCfg cf;
    CsView V0;
    NLine& L = V0.L;
    struct Seen {  // for crop_check: filled in on every way out
        std::shared_ptr<CropSeen> s;
        PageOut& out;
        NLine& L;
        float rej = -1;
        void read() { if (s && L.has_mean) rej = std::max(rej, L.mean); }
        ~Seen() {
            read();
            if (s) s->rej = rej, out.seen = s;
        }
    } seen{C.mode.judged() ? crop_seen(rgb, w, h) : nullptr, out, L};
    if (!crop_line(C, rgb, w, h, L)) return false;
    // A word is nearly always Latin and upright: that recognizer reads it while the classifier has a look
    CsView early;
    bool have = false;
    if (C.threads > 1 && !cs_single() && L.cw <= cf.line_w) {
        cs_picture(early.L, L);
        std::atomic<bool> bad(false), none(false);
        par_for(2, 2, nullptr, [&](int k) {
            try {
                if (!k) none = n_classify(E, L) < 0;
                else bad = !cs_read(C, E, false, early);
            } catch (...) {
                (k ? bad : none) = true;
            }
        });
        if (none) return C.err = "crop mode: classifier failed", false;
        if (bad) return C.err = C.err.empty() ? "crop mode: reading failed" : C.err, false;
        have = true;
    } else if (n_classify(E, L) < 0) {
        return C.err = "crop mode: classifier failed", false;
    }
    if (seen.s) seen.s->text = text_odds(L);
    if (sure && sure->latin) L.script = 2;
    bool undecided = L.script <= 0, flipped = L.flip <= (float)C.M.flip;
    int script = L.script;
    if (undecided) {
        int zeros[K_SCRIPTS] = {0};
        script = fallback_script(L.sc.data(), zeros);
    }
    const std::string& lat = C.M.script_profile[2];
    PageOut own;
    double oconf = 0;
    bool latin = C.M.profile_for(script) == lat;
    bool page_latin = page && !page->lines.empty();
    double pconf = 0, pn = 0;
    if (page)
        for (const OutLine& o : page->lines) {
            page_latin = page_latin && C.M.profile_for(o.script) == lat;
            for (const OutWord& q : o.words) pconf += q.conf * (double)q.text.size(), pn += (double)q.text.size();
        }
    if (pn > 0) pconf /= pn;
    auto other_script = [&]() {  // the reading by another script's recognizer
        out = own;
        if (sure) {
            sure->script = script;
            for (const OutLine& o : own.lines)
                for (uint32_t c : utf8_cps(o.text)) sure->n += c != ' ';
            sure->conf = own.lines.empty() ? 0 : oconf;
            sure->certain = sure->conf >= cf.o_sure && (!undecided || sure->n >= 3);
        }
        if (cut) taken = !own.lines.empty() && !undecided && oconf >= (page ? cf.o_conf : cf.o_sure) && (!page || page->lines.empty() || oconf >= pconf - cf.o_less);
        return true;
    };
    bool alike = false;
    if (!latin) {
        Item it;
        OutLine o;
        int k = crop_read(C, E, L, script, flipped, it, o);
        if (k < 0) return false;
        seen.read();
        if (k == 2) return out.fallback = 1, taken = !cut, true;
        if (k == 1 && script == 1 && C.lex->seq.ja.p) lex_crop(C, E, L, it, o);
        if (k == 1) own.lines.push_back(o), own.angle = page_angle({L.angle}), oconf = line_confidence(it);
        // One letter alone, or a text its own recognizer is not certain of, that could as well be Latin: Latin, as nearly
        // always (real Cyrillic and Greek words of such letters are read with 0.85 or more)
        int letters;
        bool small;
        if (script != 1 && own.lines.size() == 1 && cs_alike(own.lines[0].text, letters, small)) alike = letters == 1 ? !small : undecided && oconf < cf.r_alike;
        if (!undecided && !alike) return other_script();
    }
    // One picture read by a recognizer; its places back in the crop where the picture is another one
    auto dress = [&](NLine& N) { N.script = L.script, N.style = L.style, N.has_sconf = L.has_sconf, N.sconf = L.sconf, N.hw = L.hw; };
    auto read_one = [&](CsView& v) {
        try {
            if (!cs_read(C, E, flipped, v)) return false;
            if (!v.p.empty() && v.mapped) cs_map_back(v, v.mp[0], v.mp[1], v.mp[2], v.mp[3], w, h);
        } catch (...) {
            return false;
        }
        return true;
    };
    auto read_all = [&](const std::vector<CsView*>& V) {
        std::atomic<bool> bad(false);
        par_for((int)V.size(), C.threads, nullptr, [&](int k) {
            if (!read_one(*V[(size_t)k])) bad = true;
        });
        if (bad) return C.err = C.err.empty() ? "crop mode: reading failed" : C.err, false;
        return true;
    };
    auto readers = [&](const CsView& s, std::vector<CsView>& Y) {  // the same picture for the other recognizers
        for (int r = 1; r < K_SCRIPTS; r++)
            if (cf.readers >> r & 1 && lex_other(C, E, r)) {
                Y.emplace_back();
                CsView& v = Y.back();
                v.reader = r, v.mapped = s.mapped, std::copy(s.mp, s.mp + 4, v.mp);
                cs_picture(v.L, s.L), dress(v.L);
            }
    };
    // A line of handwriting is hardly ever sure at first: all the recognizers at once
    std::vector<CsView> X;
    if (latin && !undecided && L.cw > cf.line_w && L.hw > cf.hw) readers(V0, X);
    if (have && !flipped && X.empty()) {
        NLine& N = early.L;
        dress(N), N.sc = L.sc, N.cat = L.cat, N.flip = L.flip;
        for (CsProp& p : early.p) p.o.style = L.style, p.o.has_sconf = L.has_sconf, p.o.sconf = L.sconf, p.o.hw_score = py_round(L.hw, 3);
        V0 = std::move(early);
    } else {
        std::vector<CsView*> V{&V0};
        for (CsView& v : X) V.push_back(&v);
        if (!read_all(V)) return false;
    }
    if (V0.p.empty()) return other_script();
    const LexMap& M = *E.profile(native_prof(C, lat)->idx)->lxm;
    CsView VP;  // the page's reading: proposals only, no frames of its own
    std::vector<std::pair<const CsProp*, int>> tp;
    if (page_latin) {
        OutLine o = page->lines[0];
        for (size_t k = 1; k < page->lines.size(); k++) {
            o.text += " " + page->lines[k].text;
            o.words.insert(o.words.end(), page->lines[k].words.begin(), page->lines[k].words.end());
        }
        CsProp p;
        if (cs_prop(M, o, p)) VP.p.push_back(p);
    }
    Consensus Q{*C.lex, M, cf, {}, {&V0}, nullptr, nullptr, {}, lx_key_of(M, ' '), cs_nomark(*C.lex)};
    if (!VP.p.empty()) Q.more = &VP;
    lx_mixture(*C.lex, {&V0.L.lex}, Q.pi);
    Q.threads = C.threads;
    std::vector<CsTok> t0 = Q.best();
    std::vector<int> k0 = Q.key(t0);
    LexPrior p0 = lx_key_prior(*C.lex, M, LexCfg(), Q.pi, k0);
    float lp = lx_view_score(V0.L.lv, k0);
    if (!latin) {
        // The classifier could not decide and its best guess was read without confidence, while the Latin reading is
        // made of real words: the script was misjudged (small or blurred words)
        const float* s = L.sc.data();
        float other = s[0];
        for (int k = 3; k < K_SCRIPTS; k++) other = std::max(other, s[k]);
        bool ok = p0.known && !p0.mixed && p0.letters >= 3 &&
                  ((oconf < cf.r_conf && lp > cf.r_lp * (float)p0.letters) ||
                   (other - s[2] < cf.r_margin && lp > cf.r_lp2 * (float)p0.letters));
        ok = ok || (alike && lp > -1.f * (float)std::max(1, p0.letters));
        if (!ok && !own.lines.empty()) return other_script();
    }
    bool outline = false;  // the detector sees a line that spans the picture
    auto drop = [](std::vector<CsView>& V) { V.erase(std::remove_if(V.begin(), V.end(), [](const CsView& v) { return v.p.empty(); }), V.end()); };
    const std::vector<CsTok> first = t0;
    auto vote = [&](bool wide) {
        Q.vs.assign(1, &V0);
        for (CsView& V : X)
            if (V.reader != 2 && !V.done) Q.marks(V, V0.L.lv), V.done = true;
        for (const CsView& V : X) Q.vs.push_back(&V);
        Q.memo.clear();
        t0 = Q.best(wide);
        size_t most = 0;
        for (const CsView* v : Q.vs)
            for (const CsProp& p : v->p) most = std::max(most, p.key.size());
        if (most <= 2 && ((p0.known && Q.score(t0, false) < Q.score(first, false) + cf.word_keep) || Consensus::lost(Q.bare(Q.key(first)), Q.bare(Q.key(t0))))) t0 = first;
    };
    bool unsure = !((p0.known && lp > cf.sure_known) || lp > cf.sure);
    if (unsure) {
        if (X.empty()) {
            readers(V0, X);
            std::vector<CsView*> V;
            for (CsView& v : X) V.push_back(&v);
            if (!read_all(V)) return false;
        }
        drop(X);
        vote(false);
        auto weak = [&]() {
            const std::vector<int> k = Q.key(t0);
            const bool kn = lx_key_prior(*C.lex, M, LexCfg(), Q.pi, k).known;
            float m = 0;
            for (const CsView* q : Q.vs) m += lx_view_score(q->L.lv, k);
            bool agree = t0.size() <= 2;  // every recognizer reads just that by itself
            const std::vector<int> bk = Q.bare(k);
            for (const CsView* q : Q.vs) agree = agree && Q.bare(Q.key(Consensus::whole(q->p[0]))) == bk;
            const float least = t0.size() > 2 ? (kn ? cf.line_known : cf.line_any) : agree ? (kn ? cf.same_known : cf.same_any) : kn ? cf.word_known : cf.word_any;
            return !(m / (float)Q.vs.size() > least * (float)t0.size());
        };
        unsure = weak();
        if (!unsure) vote(true), unsure = weak();  // (the word list is searched when nothing more is to be read)
    }
    if (unsure) {
        const int want = L.cw > cf.line_w ? cf.lv : cf.wv;  // (page mode has the outline already)
        std::vector<int> bs;
        for (int b = 1; b <= 8; b <<= 1)
            if (want & b) bs.push_back(b);
        std::vector<CsView> P(bs.size());
        std::vector<std::vector<CsView>> Y(bs.size());
        auto picture = [&](int b, CsView& V, char& has) {  // (false: an error)
            NLine& N = V.L;
            dress(N);
            if (b != 1) {
                bool ok;
                if (!cs_vary(C, rgb, w, h, L, b, N, ok)) return false;
                has = ok;
                return true;
            }
            if (cut) {  // the detector's outline of the line
                if (!cs_outline(E, cut->regs, cut->rgb, cut->W, cut->H, cut->x0, cut->x0 + w, N)) return true;
                outline = true;
                V.mapped = true, V.mp[0] = cut->x0, V.mp[1] = cut->y0;
            } else {
                std::vector<u8> img;
                int nw, IW, IH;
                norm_crop(rgb, w, h, img, nw, IW, IH);
                if (IW < 50 || IW > 10000) return true;
                std::vector<std::unique_ptr<Line>> pool;
                std::vector<Line*> ls;
                DetStats dst;
                if (!detect_lines(C, img.data(), IW, IH, pool, ls, dst)) return false;
                std::vector<PageReg> regs;
                for (const Line* r : ls)
                    if (r->m() >= 2) regs.push_back({r->n, r->up, r->lo});
                if (!cs_outline(E, regs, img.data(), IW, IH, NORM_PAD, NORM_PAD + nw, N)) return true;
                V.mapped = true, V.mp[0] = V.mp[1] = NORM_PAD, V.mp[2] = (double)w / nw, V.mp[3] = (double)h / NORM_H;
            }
            has = 1;
            return true;
        };
        // each picture is read as soon as it is there (the detector takes much longer than the others)
        std::mutex mu;
        std::condition_variable cv;
        std::vector<CsView*> todo;
        size_t next = 0, left = bs.size();
        bool bad = false;
        auto work = [&](int) {
            std::unique_lock<std::mutex> lk(mu);
            while (!bad) {
                if (next < bs.size()) {
                    const size_t k = next++;
                    lk.unlock();
                    char has = 0;
                    bool ok = false;
                    try {
                        ok = picture(bs[k], P[k], has);
                        P[k].b = bs[k];
                        if (ok && has) readers(P[k], Y[k]);
                    } catch (...) {
                        ok = false;
                    }
                    lk.lock();
                    bad = bad || !ok, left--;
                    if (ok && has) {
                        todo.push_back(&P[k]);
                        for (CsView& v : Y[k]) todo.push_back(&v);
                    }
                    cv.notify_all();
                } else if (!todo.empty()) {
                    CsView* v = todo.back();
                    todo.pop_back();
                    lk.unlock();
                    const bool ok = read_one(*v);
                    lk.lock();
                    if (!ok) bad = true, cv.notify_all();
                } else if (left) {
                    cv.wait(lk);
                } else {
                    return;
                }
            }
        };
        par_for(std::min(C.threads, 3 * (int)bs.size()), C.threads, nullptr, work);
        if (bad) return C.err = C.err.empty() ? "crop mode: reading failed" : C.err, false;
        for (size_t k = 0; k < P.size(); k++) {
            if (P[k].p.empty()) continue;  // (the Latin recognizer sees nothing there)
            drop(Y[k]);
            for (CsView& v : Y[k]) X.push_back(std::move(v));
            X.push_back(std::move(P[k]));
        }
        if (!X.empty()) vote(true);
    }
    bool one = true;
    for (const CsTok& t : t0) one = one && t.first == t0[0].first;
    OutLine o = t0[0].first->o;
    if (!one || t0.size() != o.words.size()) {  // words of several readings
        o = V0.p[0].o;
        o.text.clear(), o.words.clear();
        for (const CsTok& t : t0) {
            o.words.push_back(t.first->o.words[(size_t)t.second]);
            o.text += (o.text.empty() ? "" : " ") + o.words.back().text;
        }
    }
    if (!X.empty()) {
        std::vector<std::string> ws = Q.cased(t0);
        if (ws.size() == o.words.size()) {
            o.text.clear();
            for (size_t k = 0; k < ws.size(); k++) o.words[k].text = ws[k], o.text += (k ? " " : "") + ws[k];
        }
    }
    if (cut || sure) {
        if (one && Q.more && t0[0].first == &VP.p[0]) return taken = false, true;  // the page's reading is the best
        std::vector<int> k = Q.key(t0);
        LexPrior p = lx_key_prior(*C.lex, M, LexCfg(), Q.pi, k);
        float v = -1e30f, u = 0;  // the Latin recognizer's best ln p of the text, that of the one that sees it least
        for (int r = 1; r < K_SCRIPTS; r++) {
            float z = -1e30f;
            for (const CsView* q : Q.vs)
                if (q->reader == r) z = std::max(z, lx_view_score(q->L.lv, k));
            if (r == 2) v = z;
            if (z > -1e29f) u = std::min(u, z);
        }
        if (!page || page->lines.empty()) {
            auto conf = [](const std::vector<CsTok>& q) {
                double c = 0, n = 0;
                for (const CsTok& t : q) {
                    double z = (double)t.first->key[(size_t)t.second].size();
                    c += t.first->o.words[(size_t)t.second].conf * z, n += z;
                }
                return c / std::max(n, 1.0);
            };
            // (a reading that the other pictures and recognizers changed is no more certain than it was)
            const double wc = std::min(conf(t0), conf(first));
            float n = (float)k.size();
            bool ok = (p.known && p.letters >= 3 && !p.mixed && v > cf.e_known * (float)p.letters && u > 1.5f * cf.e_known * (float)p.letters) || wc > cf.e_conf ||
                      (v > (k.size() < 2 ? cf.e_one : cf.e_any * n) && u > cf.e_known * n) || (outline && v > cf.e_line * n) || (t0.size() >= 4 && v > cf.e_long * n);
            if (cut && !ok && !outline && v > cf.e_line * n) {  // (when no other picture was needed nobody has looked yet)
                NLine N;
                ok = cs_outline(E, cut->regs, cut->rgb, cut->W, cut->H, cut->x0, cut->x0 + w, N);
            }
            if (cut) taken = ok;
            if (sure) {
                sure->certain = ok, sure->conf = wc;
                for (int c : k) sure->n += c != Q.space;
            }
        }
        if (page && !page->lines.empty() && !page_latin) taken = p.known && p.letters >= 3 && !p.mixed && pconf < cf.r_conf && v > cf.r_lp * (float)p.letters;
    }
    o.script = 2, o.hw_score = py_round(L.hw, 3);
    lang_crop(*C.lex, M, L, o);
    out.angle = page_angle({L.angle});
    out.lines.push_back(o);
    return true;
}

// The letters and digits of a text, small
static std::string cs_plain(const std::string& t) {
    std::string k;
    for (uint32_t c : utf8_cps(t))
        if (c >= 0x80 || std::isalnum((int)c)) utf8_put(k, c < 0x80 ? (uint32_t)std::tolower((int)c) : c);
    return k;
}
// A picture read by the Latin recognizer alone: false: an error
static bool cs_glance(Core& C, NEng& E, const u8* rgb, int w, int h, std::string& key, double& conf) {
    NLine N;
    Item it;
    OutLine o;
    key.clear(), conf = 0;
    if (!crop_line(C, rgb, w, h, N)) return false;
    N.script = 2;
    const int k = crop_read(C, E, N, 2, false, it, o);
    if (k == 1) key = cs_plain(o.text), conf = line_confidence(it);
    return k >= 0;
}
// Letters that stand one below the other (shop signs, vertical Chinese and Japanese). Where the cuts between n of them lie:
// little ink in the row and even heights; ends: 0, the cuts, h
static bool stack_cuts(const std::vector<float>& ink, int n, std::vector<int>& ends) {
    const int H = (int)ink.size();
    const double m = (double)H / n, none = 1e18;
    const int lo = std::max(1, (int)(m * 0.55)), hi = std::max(lo, (int)std::ceil(m * 1.5));
    std::vector<double> D((size_t)(n + 1) * (H + 1), none);
    std::vector<int> B(D.size(), 0);
    D[0] = 0;
    for (int k = 1; k <= n; k++)
        for (int y = 1; y <= H; y++) {
            double best = none;
            int at = 0;
            for (int a = std::max(0, y - hi); a <= y - lo; a++) {
                const double d = D[(size_t)(k - 1) * (H + 1) + a], q = (y - a - m) / m;
                if (d < none && d + 0.3 * q * q < best) best = d + 0.3 * q * q, at = a;
            }
            if (best < none) D[(size_t)k * (H + 1) + y] = best + (y < H ? ink[(size_t)y] : 0), B[(size_t)k * (H + 1) + y] = at;
        }
    if (D.back() >= none) return false;
    ends.assign(1, H);
    for (int k = n, y = H; k > 0; k--) ends.push_back(y = B[(size_t)k * (H + 1) + y]);
    std::reverse(ends.begin(), ends.end());
    return true;
}
// The letters are laid side by side and read as a line, for every number of them that the shape allows, by one recognizer.
// The three pictures whose text has the most votes (confidence times length) are read by all of them; the certain text with the
// most votes wins. out stays as it is otherwise.
static bool crop_stack(Core& C, NEng& E, const u8* rgb, int w, int h, PageOut& out) {
    struct Stack {
        std::vector<u8> pic;
        std::vector<int> ends;
        std::string key;
        int cw = 0;
        double conf = 0, vote = 0;
    };
    std::vector<float> ink((size_t)h), v;
    const int x0 = w / 10, x1 = std::max(x0 + 1, w - w / 10);
    for (int y = 0; y < h; y++) {
        double s = 0, q = 0;
        for (int x = x0; x < x1; x++) {
            const u8* p = rgb + ((size_t)y * w + x) * 3;
            const double g = 0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2];
            s += g, q += g * g;
        }
        const double n = x1 - x0;
        ink[(size_t)y] = (float)std::sqrt(std::max(0.0, q / n - s / n * (s / n)));
    }
    if (h >= 90) {  // smoothed by a hundredth of the height
        const int r = h / 90;
        v = ink;
        for (int y = 0; y < h; y++) {
            float s = 0;
            for (int d = -r; d <= r; d++) s += v[(size_t)std::min(std::max(y + d, 0), h - 1)];
            ink[(size_t)y] = s / (float)(2 * r + 1);
        }
    }
    v = ink;
    std::nth_element(v.begin(), v.begin() + (long)(v.size() * 95 / 100), v.end());
    const float top = std::max(v[v.size() * 95 / 100], 1e-3f);
    for (float& x : ink) x = std::min(x / top, 1.f);
    const int n0 = std::max(2, (int)std::ceil(h / (1.9 * w))), n1 = std::min(16, (int)(h / (0.45 * w)));
    std::vector<Stack> S((size_t)std::max(0, n1 - n0 + 1));
    std::atomic<bool> bad(false);
    par_for((int)S.size(), C.threads, nullptr, [&](int i) {
        try {
            Stack& z = S[(size_t)i];
            const int n = n0 + i;
            if (!stack_cuts(ink, n, z.ends)) return;
            z.cw = std::max(8, (int)std::nearbyint((double)w * 60 * n / h));
            const int W = z.cw * n;
            z.pic.resize((size_t)60 * W * 3);
            std::vector<u8> one((size_t)60 * z.cw * 3);
            for (int k = 0; k < n; k++) {
                const int a = z.ends[(size_t)k], b = z.ends[(size_t)k + 1];
                cv_resize_u8(rgb + (size_t)a * w * 3, w, b - a, 3, one.data(), z.cw, 60);
                for (int y = 0; y < 60; y++) std::memcpy(&z.pic[((size_t)y * W + (size_t)k * z.cw) * 3], &one[(size_t)y * z.cw * 3], (size_t)z.cw * 3);
            }
            if (!cs_glance(C, E, z.pic.data(), W, 60, z.key, z.conf)) bad = true;
        } catch (...) {
            bad = true;
        }
    });
    if (bad) return C.err = C.err.empty() ? "crop mode: reading failed" : C.err, false;
    std::vector<Stack*> R;
    for (Stack& z : S) {
        const size_t len = utf8_cps(z.key).size();
        for (Stack& y : S)
            if (len > 1 && y.key == z.key) z.vote += y.conf * (double)len;
        if (z.vote >= 1) R.push_back(&z);  // (less is no text: a single letter, a picture)
    }
    std::stable_sort(R.begin(), R.end(), [](const Stack* a, const Stack* b) { return std::make_pair(a->vote, a->conf) > std::make_pair(b->vote, b->conf); });
    const Stack* best = nullptr;
    PageOut q[3];
    std::map<std::string, double> vote;
    double most = 0;
    CsSure sure[3];
    par_for((int)std::min(R.size(), (size_t)3), C.threads, nullptr, [&](int n) {
        try {
            bool taken;
            const Stack& z = *R[(size_t)n];
            if (!crop_consensus(C, E, z.pic.data(), z.cw * ((int)z.ends.size() - 1), 60, nullptr, q[n], taken, &sure[n])) bad = true;
        } catch (...) {
            bad = true;
        }
    });
    if (bad) return C.err = C.err.empty() ? "crop mode: reading failed" : C.err, false;
    for (size_t n = 0; n < std::min(R.size(), (size_t)3); n++) {
        const CsSure& s = sure[n];
        if (q[n].lines.size() != 1 || !s.certain || s.n < 2) continue;
        const double v = vote[cs_plain(q[n].lines[0].text)] += s.conf * s.n;
        if (v > most) most = v, best = R[n], out = q[n];
    }
    if (!best) return true;
    OutLine& o = out.lines[0];
    auto back = [&](double* q) {  // the letters from the cell at its left end to that at its right end
        const int n = (int)best->ends.size() - 1;
        const double x = std::min(q[0], q[6]) / best->cw, y = std::max(q[2], q[4]) / best->cw;
        const int a = std::min(std::max((int)(x + 0.3), 0), n - 1), b = std::min(std::max((int)std::ceil(y - 0.3), a + 1), n);
        const double z[8] = {0, (double)best->ends[(size_t)a], (double)w, (double)best->ends[(size_t)a], (double)w, (double)best->ends[(size_t)b], 0, (double)best->ends[(size_t)b]};
        std::copy(z, z + 8, q);
    };
    back(o.box);
    for (OutWord& q : o.words)
        if (q.has_box) back(q.box);
    return true;
}

// A word that climbs, falls or bends in its picture: the columns are moved up or down along a line or a parabola and the
// parts left over are cut off. One recognizer reads every such picture; when that looks better than the picture as it is, all
// of them read the three best ones, and a certain text that two of these give is taken. out stays as it is otherwise.
static bool crop_bent(Core& C, NEng& E, const u8* rgb, int w, int h, PageOut& out) {
    struct Bent {
        float s, c;  // the rise and the bow, in heights of the picture
        std::vector<u8> pic;
        int H = 0;
        double q = 0;
        PageOut out;
        CsSure a;
        std::string key;
        float top(float t) const { return (s > 0 ? s * t : -s * (1 - t)) + (c > 0 ? c * (2 * t - 1) * (2 * t - 1) : -c * (1 - (2 * t - 1) * (2 * t - 1))); }
    };
    std::vector<Bent> S;
    for (float f : {0.2f, 0.35f, 0.5f, 0.65f})
        for (float g : {f, -f}) S.emplace_back(), S.back().s = g, S.back().c = 0;
    for (float f : {0.25f, 0.45f})
        for (float g : {f, -f}) S.emplace_back(), S.back().s = 0, S.back().c = g;
    S.emplace_back(), S.back().s = S.back().c = 0;  // (the picture as it is, to compare)
    std::atomic<bool> bad(false);
    par_for((int)S.size(), C.threads, nullptr, [&](int n) {
        try {
            Bent& b = S[(size_t)n];
            b.H = std::max(4, (int)std::nearbyint((float)h * (1 - std::fabs(b.s) - std::fabs(b.c))));
            b.pic.resize((size_t)w * b.H * 3);
            for (int x = 0; x < w; x++) {
                const float y0 = (float)h * b.top(w > 1 ? (float)x / (float)(w - 1) : 0.f);
                for (int y = 0; y < b.H; y++) {
                    const float v = std::min(std::max(y0 + (float)y, 0.f), (float)(h - 1));
                    const int p = (int)v, q = std::min(p + 1, h - 1);
                    const float r = v - (float)p;
                    for (int k = 0; k < 3; k++) b.pic[((size_t)y * w + x) * 3 + k] = (u8)std::nearbyint((float)rgb[((size_t)p * w + x) * 3 + k] * (1 - r) + (float)rgb[((size_t)q * w + x) * 3 + k] * r);
                }
            }
            double c;
            if (!cs_glance(C, E, b.pic.data(), w, b.H, b.key, c)) return bad = true, void();
            const size_t m = utf8_cps(b.key).size();
            b.q = m > 1 && c >= 0.2 ? c * (double)std::min(m, (size_t)8) : 0;
        } catch (...) {
            bad = true;
        }
    });
    if (bad) return C.err = C.err.empty() ? "crop mode: reading failed" : C.err, false;
    const double own = S.back().q;
    S.pop_back();
    std::vector<Bent*> R;
    for (Bent& b : S)
        if (b.q > 0) R.push_back(&b);
    std::stable_sort(R.begin(), R.end(), [](const Bent* a, const Bent* b) { return a->q > b->q; });
    if (!R.empty() && out.lines.size() == 1 && R[0]->key == cs_plain(out.lines[0].text)) return true;  // (it reads the same)
    // two of them must read well, and one no worse than the picture as it is
    if (R.size() < 2 || R[0]->q < std::max(own, 1.0) || R[1]->q < 0.3 * R[0]->q) return true;
    const Bent* best = nullptr;
    int certain = 0;
    for (size_t n = 0; n < std::min(R.size(), (size_t)3) && !best; n++) {
        Bent& b = *R[n];
        bool taken;
        if (!crop_consensus(C, E, b.pic.data(), w, b.H, nullptr, b.out, taken, &b.a)) return false;
        b.key.clear();
        if (b.out.lines.size() == 1 && b.a.certain && (b.a.conf >= 0.3 || b.a.conf * b.a.n >= 2)) b.key = cs_plain(b.out.lines[0].text), certain++;
        if (n == 1 && !certain) break;  // (two that agree are no longer possible)
        for (size_t k = 0; k < n && !b.key.empty(); k++)
            if (R[k]->key == b.key) best = R[k]->a.conf >= b.a.conf ? R[k] : &b;
    }
    if (!best) return true;
    out = best->out;
    OutLine& o = out.lines[0];
    auto back = [&](double* q) {
        for (int k = 0; k < 4; k++) q[2 * k + 1] += h * (double)best->top((float)std::min(std::max(q[2 * k] / w, 0.0), 1.0));
    };
    back(o.box);
    for (OutWord& q : o.words)
        if (q.has_box) back(q.box);
    o.line_angle = std::fmod(std::atan2(o.box[3] - o.box[1], o.box[2] - o.box[0]) * 180.0 / 3.14159265358979323846 + 360.0, 360.0);
    out.angle = page_angle({(float)o.line_angle});
    return true;
}

// A Chinese or Japanese crop (one recognizer knows these: there is nobody to ask for a second opinion, but it can be shown the
// text in a better way). Fields of forms have two rows (a note in brackets, small letters that tell how to say the name), and
// pieces of the rows above and below stick into the picture: squeezed into one line all of it is lost. Every row of ink is read
// alone; when all of them are certain and say more than the whole did, their texts are the line's text, from top to bottom. A row
// cut off by the edge of the picture may be left out. (A reading that is certain stays: one character can look like two rows, 昌
// and 日 日.) Otherwise a reading that is not certain is compared with two other
// pictures: the ruled lines painted over; a little less at the top and at the bottom. The most confident one is taken, less the share
// of the characters that it has lost.
static bool crop_cjk(Core& C, NEng& E, const u8* rgb, int w, int h, bool certain, PageOut& out) {
    const CjkConf own(out);
    // (a bent word of Latin letters is often taken for Chinese)
    auto bent = [&]() { return certain || w > 5 * h || crop_bent(C, E, rgb, w, h, out); };
    if (h < 20 || w < 8 || (own.n && !own.cjk)) return bent();
    std::vector<u8> g((size_t)w * h);
    int hist[256] = {0}, dist[256] = {0};
    for (size_t k = 0; k < g.size(); k++) hist[g[k] = (u8)((rgb[3 * k] * 299 + rgb[3 * k + 1] * 587 + rgb[3 * k + 2] * 114 + 500) / 1000)]++;
    auto rank = [&](const int* H, double q) {
        size_t n = 0;
        int v = 0;
        while (v < 255 && (double)(n += (size_t)H[v]) <= q * (double)g.size()) v++;
        return v;
    };
    const int paper = rank(hist, 0.5);
    for (int v = 0; v < 256; v++) dist[std::abs(v - paper)] += hist[v];
    const double t = std::max(40.0, 0.4 * rank(dist, 0.995));
    auto ink = [&](int x, int y) { return std::abs((int)g[(size_t)y * w + x] - paper) > t; };
    std::vector<int> R((size_t)h, 0), K((size_t)w, 0);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (ink(x, y)) R[(size_t)y]++, K[(size_t)x]++;
    // (the ink of a row without the upright lines; a ring around a word may join two rows)
    std::vector<int> Q((size_t)h, 0);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) Q[(size_t)y] += K[(size_t)x] <= 0.9 * h && ink(x, y);
    const double few = std::max(1.0, 0.012 * w);
    // the rows of ink; ruled lines are none
    std::vector<std::pair<int, int>> B, S;
    for (int y = 0; y < h; y++) {
        if (R[(size_t)y] > 0.75 * w || Q[(size_t)y] <= few) continue;
        if (!B.empty() && y - B.back().second < std::max(1.0, 0.03 * h)) B.back().second = y + 1;
        else B.push_back({y, y + 1});
    }
    for (auto& b : B)
        if (b.second - b.first >= 0.12 * h) S.push_back(b);
    struct Way {
        std::vector<u8> pic;
        int x0 = 0, y0 = 0, w = 0, h = 0;
        PageOut out;
        bool edge = false;
    };
    auto part = [&](const u8* p, int x0, int y0, int x1, int y1) {
        Way v;
        v.x0 = x0, v.y0 = y0, v.w = x1 - x0, v.h = y1 - y0;
        v.pic.resize((size_t)v.w * v.h * 3);
        for (int y = 0; y < v.h; y++) std::memcpy(&v.pic[(size_t)y * v.w * 3], p + ((size_t)(y0 + y) * w + x0) * 3, (size_t)v.w * 3);
        return v;
    };
    auto read = [&](std::vector<Way>& V) {
        std::atomic<bool> bad(false);
        par_for((int)V.size(), C.threads, nullptr, [&](int k) {
            try {
                Way& v = V[(size_t)k];
                bool taken;
                if (!crop_consensus(C, E, v.pic.data(), v.w, v.h, nullptr, v.out, taken, nullptr)) bad = true;
                map_back(v.out, 1.0, 1.0, -v.x0, -v.y0, 1.0, 1.0, w, h);
            } catch (...) {
                bad = true;
            }
        });
        if (bad) return C.err = C.err.empty() ? "crop mode: reading failed" : C.err, false;
        return true;
    };
    std::vector<Way> V;
    if (S.size() > 1 && S.size() < 7) {
        for (size_t k = 0; k < S.size(); k++) {
            const int a = S[k].first, b = S[k].second, m = (b - a) / 4;
            const int y0 = std::max(k ? (S[k - 1].second + a) / 2 : 0, a - m - 1), y1 = std::min(k + 1 < S.size() ? (b + S[k + 1].first + 1) / 2 : h, b + m + 1);
            int x0 = w, x1 = 0;
            for (int x = 0; x < w; x++)
                for (int y = a; y < b; y++)
                    if (ink(x, y)) {
                        x0 = std::min(x0, x), x1 = x + 1;
                        break;
                    }
            V.push_back(part(rgb, std::max(0, x0 - m), std::max(0, y0), std::min(w, x1 + m), y1));
            V.back().edge = a == 0 || b == h;
        }
        if (!read(V)) return false;
        PageOut N;
        double votes = 0;
        int kept = 0;
        bool all = true;
        for (Way& v : V) {
            const CjkConf q(v.out);
            if (!q.n || q.mean < 0.9 || v.out.lines.size() != 1) {
                all = all && v.edge;
                continue;
            }
            votes += q.mean * q.n, kept++;
            const OutLine& o = v.out.lines[0];
            if (N.lines.empty()) N = v.out;
            else {
                N.lines[0].text += " " + o.text;
                N.lines[0].words.insert(N.lines[0].words.end(), o.words.begin(), o.words.end());
            }
        }
        if (all && kept && (kept == 1 || own.least < 0.95) && votes > own.mean * own.n + 0.5) {
            const double box[8] = {0, 0, (double)w, 0, (double)w, (double)h, 0, (double)h};
            std::copy(box, box + 8, N.lines[0].box);
            out = N;
            return true;
        }
    }
    const std::string t0 = out.lines.empty() ? std::string() : out.lines[0].text;
    if (!bent()) return false;
    if (own.least >= 0.9 || (out.lines.empty() ? std::string() : out.lines[0].text) != t0) return true;
    V.clear();
    // (solid lines only, and few: letters are neither as long nor as high as the picture)
    std::vector<int> ry, rx;
    for (int y = 0; y < h; y++)
        if (R[(size_t)y] > 0.6 * w) ry.push_back(y);
    for (int x = 0; x < w; x++)
        if (K[(size_t)x] > 0.9 * h) rx.push_back(x);
    if (ry.size() >= 0.15 * h) ry.clear();
    if (rx.size() >= 0.05 * w) rx.clear();
    if (!ry.empty() || !rx.empty()) {
        V.push_back(part(rgb, 0, 0, w, h));
        u8 c[3];
        for (int k = 0; k < 3; k++) {
            int q[256] = {0};
            for (size_t p = 0; p < g.size(); p++) q[rgb[3 * p + k]]++;
            c[k] = (u8)rank(q, 0.5);
        }
        u8* p = V.back().pic.data();
        for (int y : ry)
            for (int x = 0; x < w; x++) std::memcpy(p + ((size_t)y * w + x) * 3, c, 3);
        for (int x : rx)
            for (int y = 0; y < h; y++) std::memcpy(p + ((size_t)y * w + x) * 3, c, 3);
    }
    const int k = std::max(1, h / 10);
    V.push_back(part(rgb, 0, k / 2, w, h - k / 2));
    if (!read(V)) return false;
    double best = own.n ? own.mean : 0.9;  // (nothing read: there may be nothing)
    for (Way& v : V) {
        const CjkConf q(v.out);
        const double z = q.mean - (double)std::max(0, own.n - q.n) / std::max(1, own.n);
        if (q.n && z > best) best = z, out = v.out;
    }
    return true;
}
static bool crop_any(Core& C, NEng& E, const u8* rgb, int w, int h, PageOut& out, CsSure& a) {
    bool taken;
    if (h * 2 < w * 3) {
        if (!crop_consensus(C, E, rgb, w, h, nullptr, out, taken, &a)) return false;
        if (a.script == 1) return crop_cjk(C, E, rgb, w, h, a.certain, out);
        // (a word of another alphabet stays: straightened, it is still that word)
        bool other = false;
        if (out.lines.size() == 1 && a.n > 1)
            for (uint32_t c : utf8_cps(out.lines[0].text)) other = other || (c >= 0x370 && c < 0x1E00);
        return a.certain || other || w > 5 * h || crop_bent(C, E, rgb, w, h, out);
    }
    PageOut R, Q[2];
    CsSure b, q[2];
    q[0].latin = q[1].latin = a.latin;
    std::atomic<bool> bad(false);
    par_for(3, C.threads, nullptr, [&](int k) {  // as it is; a quarter turn counterclockwise, clockwise: h wide, w high
        try {
            bool all;
            if (!k) {
                if (!crop_consensus(C, E, rgb, w, h, nullptr, out, all, &a)) bad = true;
                return;
            }
            if (a.skip[k - 1]) return;
            std::vector<u8> t((size_t)w * h * 3);
            for (int y = 0; y < w; y++)
                for (int x = 0; x < h; x++)
                    std::memcpy(&t[((size_t)y * h + x) * 3], rgb + (k > 1 ? (size_t)(h - 1 - x) * w + y : (size_t)x * w + (w - 1 - y)) * 3, 3);
            if (!crop_consensus(C, E, t.data(), h, w, nullptr, Q[k - 1], all, &q[k - 1])) bad = true;
        } catch (...) {
            bad = true;
        }
    });
    if (bad) return C.err = C.err.empty() ? "crop mode: reading failed" : C.err, false;
    bool ccw = true;
    for (int d = 0; d < 2; d++)
        if (!Q[d].lines.empty() && q[d].certain && (!b.certain || q[d].conf > b.conf)) R = Q[d], b = q[d], ccw = !d;
    if (b.n < 2) b.certain = false;  // (one character: a narrow crop is what it is)
    if (!a.latin)
        for (int d = 0; d < 2; d++) a.skip[d] = !q[d].script;
    if (!a.certain && !b.certain && !a.latin && h * 10 >= w * 19) return crop_stack(C, E, rgb, w, h, out);
    if (!b.certain || (a.certain && a.n >= b.n)) return true;
    auto back = [&](double* q) {
        for (int k = 0; k < 4; k++) {
            double x = q[2 * k], y = q[2 * k + 1];
            q[2 * k] = ccw ? w - y : y, q[2 * k + 1] = ccw ? x : h - x;
        }
    };
    for (OutLine& o : R.lines) {
        back(o.box);
        for (OutWord& q : o.words)
            if (q.has_box) back(q.box);
        o.line_angle = std::fmod(o.line_angle + (ccw ? 90.0 : 270.0), 360.0);
    }
    R.angle = page_angle({(float)R.lines[0].line_angle});
    out = R;
    return true;
}

// The script of a single odd letter or of a bad picture is often mistaken. A text of another alphabet read with less than 0.5 is
// hardly ever right (none of 1,280 real ones): it is read as Latin too, and the more confident reading taken.
static bool crop_lexicon(Core& C, NEng& E, const u8* rgb, int w, int h, PageOut& out) {
    CsSure a, b;
    if (!crop_any(C, E, rgb, w, h, out, a)) return false;
    const CjkConf own(out);
    if (!a.script || (own.n && own.mean >= 0.5)) return true;
    for (const OutLine& o : out.lines)  // (Cyrillic and Greek are full of letters that a Latin reader is quite certain of)
        for (uint32_t c : utf8_cps(o.text))
            if (c >= 0x370 && c < 0x530) return true;
    std::copy(a.skip, a.skip + 2, b.skip);
    PageOut R;
    bool taken;
    b.latin = true;
    if (!(h * 2 < w * 3 ? crop_consensus(C, E, rgb, w, h, nullptr, R, taken, &b) : crop_any(C, E, rgb, w, h, R, b))) return false;
    const CjkConf q(R);
    if (q.n && q.mean > (own.n ? own.mean : 0.5)) out = R;  // (nothing read there: a picture without text, more often than not)
    return true;
}

// Page mode with the lexicon: a small image whose text is one line (a word or a line someone cut out) is read as one.
// The detector is made for pages: it cuts the ends off such words, breaks the line up or finds nothing. Whatever is not
// certain is left to the page pipeline, which then decides together with this reading.
static bool auto_line(Core& C, const u8* rgb, int W, int H, PageOut& out) {
    const CsCfg cf;
    PageDet D;
    if (!detect_lines(C, rgb, W, H, D.pool, D.regions, D.st)) return false;
    auto as_page = [&]() { return run_page_out(C, rgb, W, H, false, out, &D); };
    if (W * 5 < H * 3) return as_page();
    // the uniform frame around the picture, if it has one, is not part of the line
    auto same = [&](int x, int y) {
        const u8 *p = rgb + ((size_t)y * W + x) * 3;
        return p[0] == rgb[0] && p[1] == rgb[1] && p[2] == rgb[2];
    };
    auto row = [&](int y) { for (int x = 0; x < W; x++) if (!same(x, y)) return false; return true; };
    int x0 = 0, y0 = 0, x1 = W, y1 = H;
    while (y0 < y1 && row(y0)) y0++;
    if (y0 == y1) return as_page();  // (nothing in it)
    while (row(y1 - 1)) y1--;
    auto col = [&](int x) { for (int y = y0; y < y1; y++) if (!same(x, y)) return false; return true; };
    while (col(x0)) x0++;
    while (col(x1 - 1)) x1--;
    int w = x1 - x0, h = y1 - y0;
    if (h < 8 || w < 8 || w * 5 < h * 3) return as_page();
    // the detector's lines: one row of pieces that stand close together, as high as a line of this picture is
    struct Box {
        double x0, y0, x1, y1;
    };
    auto one_row = [&](std::vector<Box> b) {
        std::sort(b.begin(), b.end(), [](const Box& p, const Box& q) { return p.x0 < q.x0; });
        for (size_t k = 0; k < b.size(); k++) {
            double th = b[k].y1 - b[k].y0;
            if (th < cf.a_fill * h) return false;  // (small text in a larger picture)
            if (!k) continue;
            double t = std::max(b[k].y0, b[k - 1].y0), e = std::min(b[k].y1, b[k - 1].y1), mh = std::min(th, b[k - 1].y1 - b[k - 1].y0);
            if (e - t < 0.5 * mh || b[k].x0 - b[k - 1].x1 > cf.a_gap * mh) return false;  // several lines / columns
        }
        return true;
    };
    CsPage P;
    P.rgb = rgb, P.W = W, P.H = H, P.x0 = x0, P.y0 = y0;
    std::vector<Box> bs;
    for (const Line* r : D.regions) {
        if (r->m() < 2) continue;
        P.regs.push_back({r->n, r->up, r->lo});
        Box b{1e30, 1e30, -1e30, -1e30};
        for (const std::vector<float>* s : {&r->up, &r->lo})
            for (size_t k = 0; k + 1 < s->size(); k += 2) {
                double x = (*s)[k], y = (*s)[k + 1];
                b = {std::min(b.x0, x), std::min(b.y0, y), std::max(b.x1, x), std::max(b.y1, y)};
            }
        bs.push_back(b);
    }
    std::vector<u8> pic((size_t)w * h * 3);
    for (int y = 0; y < h; y++) std::memcpy(&pic[(size_t)y * w * 3], rgb + ((size_t)(y0 + y) * W + x0) * 3, (size_t)w * 3);
    NEng* E = eng_get(C.eng);
    if (!E) return C.err = "no native engine", false;
    auto read = [&](bool& taken) {
        PageOut R;
        if (!crop_consensus(C, *E, pic.data(), w, h, &P, R, taken, nullptr)) return false;
        taken = taken && !R.lines.empty();
        if (!taken) return true;
        map_back(R, 1.0, 1.0, -x0, -y0, 1.0, 1.0, W, H);
        out = R;
        return true;
    };
    bool taken = false;
    if (one_row(bs)) {
        if (!read(taken)) return false;
        if (taken) return true;
    }
    if (!as_page()) return false;
    std::vector<OutLine*> ls;
    bs.clear();
    for (OutLine& o : out.lines) ls.push_back(&o);
    auto box = [](const OutLine* o) {
        const double* q = o->box;
        return Box{std::min(std::min(q[0], q[2]), std::min(q[4], q[6])), std::min(std::min(q[1], q[3]), std::min(q[5], q[7])),
                   std::max(std::max(q[0], q[2]), std::max(q[4], q[6])), std::max(std::max(q[1], q[3]), std::max(q[5], q[7]))};
    };
    std::sort(ls.begin(), ls.end(), [&](const OutLine* a, const OutLine* b) { return box(a).x0 < box(b).x0; });
    for (const OutLine* o : ls) bs.push_back(box(o)), P.P.lines.push_back(*o);
    if (!one_row(bs)) return true;
    for (OutLine& o : P.P.lines) {
        for (int k = 0; k < 8; k++) o.box[k] -= k % 2 ? y0 : x0;
        for (OutWord& q : o.words)
            if (q.has_box)
                for (int k = 0; k < 8; k++) q.box[k] -= k % 2 ? y0 : x0;
    }
    P.read = true;
    return read(taken);
}
