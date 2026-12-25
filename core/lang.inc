// What only the page's language tells (part of improved mode ONEOCR_LEXICON=1, off by default; research/program5/README.md).
//
// Vietnamese. The letters of a syllable are seldom misread, its marks often are: one syllable of letters stands for up to twenty words (sach:
// sách, sạch), and the detector's box cuts the marks off. So every word may take the marks of the other Vietnamese words with
// the same letters: what the recognizer sees in a slightly higher picture of the line decides, together with which word follows
// which (counted in FineWeb-2, ODC-BY 1.0: section "wvi" of wordseq.oolx), for the whole line at once. Letters never change.
//
// Spanish and Portuguese. The raised circle after n and after a number is an o there (nº 5, 1º), the same sign as a degree in
// print; in web text they are written so 7 to 9 times in 10 (French and Italian: 1 in 40, these stay as read).
//
// Included by oneocr_core.cpp after consensus.inc.

static bool lang_ordinals(U32& u) {
    bool any = false;
    auto letter = [](uint32_t c) { return c < 0x80 ? std::isalpha((int)c) != 0 : c >= 0xC0 && c < 0x250 && c != 0xD7 && c != 0xF7; };
    auto digit = [](uint32_t c) { return c >= '0' && c <= '9'; };
    for (size_t i = 1; i < u.size(); i++) {
        if (u[i] != 0xB0) continue;
        size_t k = i;  // the character before it, past a full stop and a space
        while (k > 0 && i - k < 2 && (u[k - 1] == '.' || u[k - 1] == ' ')) k--;
        if (!k) continue;
        bool o = (u[k - 1] == 'n' || u[k - 1] == 'N') && (k < 2 || !letter(u[k - 2]));
        if (!o && k == i && digit(u[i - 1])) {
            size_t a = i;
            while (a > 0 && digit(u[a - 1])) a--;
            size_t b = i + 1;  // a temperature, an angle, a direction
            while (b < u.size() && u[b] == ' ') b++;
            const uint32_t c = b < u.size() ? u[b] : 0;
            const bool unit = c && std::strchr("CFKNSEOWL'\"", c < 0x80 ? (int)c : 1) != nullptr && (b + 1 >= u.size() || !letter(u[b + 1]));
            o = i - a <= 2 && !(a > 0 && (u[a - 1] == '.' || u[a - 1] == ',' || u[a - 1] == '-' || u[a - 1] == '+')) && !unit && !(c && (digit(c) && b == i + 1)) && c != 0x2019 && c != 0x2032;
        }
        if (o) u[i] = 0xBA, any = true;
    }
    return any;
}

// The marks of a text (words with one space between them) in the language la, from the frames lv of a picture of it; true:
// changed. lv null: could any word change?
static bool lang_marks(const Lexicon& X, const LexMap& M, const std::vector<int>& nomark, int la, const LexView* lv, std::string& text) {
    const bool pairs = la == X.lang("vi");  // (the other languages have no table of word pairs: only words that are none may change)
    const float STAY = 0.5f, NEW = 1e-7f;  // for the word as read; p of a word that is in no list
    const float FAR = 3.f;                 // (no pairs) how much more common, in nats, a word must be than the one read
    const size_t MOST = 40, LONG = pairs ? 8 : 30, LEAST = pairs ? 1 : 3;  // words with the same letters; letters of a word
    struct Tok {
        size_t a, e;
        bool alone;  // something other than a space before it
        std::vector<std::vector<int>> w;
        std::vector<uint32_t> node;
        std::vector<float> p, ev;  // ln p of the word, what the picture says for it
    };
    const U32 u = utf8_cps(text);
    std::vector<int> key;
    for (uint32_t c : u) key.push_back(lx_key_of(M, c));
    std::vector<Tok> T;
    std::vector<float> pr((size_t)X.nlang);
    bool open = false;
    for (size_t i = 0; i < u.size();) {
        if (key[i] < 0) {
            i++;
            continue;
        }
        Tok t;
        t.a = i;
        while (i < u.size() && key[i] >= 0) i++;
        t.e = i, t.alone = T.empty();
        for (size_t j = T.empty() ? 0 : T.back().e; j < t.a; j++) t.alone = t.alone || u[j] != ' ';
        const std::vector<int> own(key.begin() + (long)t.a, key.begin() + (long)t.e);
        auto put = [&](const std::vector<int>& w) {
            const uint32_t nd = X.find(w);
            float p = -99.f;
            if (nd) X.probs(nd, -99.f, pr.data()), p = pr[(size_t)la];
            if (!t.w.empty() && (p < -98.f || (!pairs && p < std::max(t.p[0], -20.f) + FAR))) return;
            for (size_t j = 0; !pairs && !t.w.empty() && t.p[0] > -98.f && j < w.size(); j++)  // (Tél is no Tel, Pará no para)
                if (w[j] != t.w[0][j] && nomark[(size_t)t.w[0][j]] != t.w[0][j]) return;
            t.w.push_back(w), t.node.push_back(p < -98.f ? 0 : nd), t.p.push_back(p), t.ev.push_back(0.f);
        };
        put(own);
        if (own.size() >= LEAST && own.size() <= LONG) {
            std::vector<std::vector<int>> c;
            X.marked(own, nomark, 4 * MOST, c);
            for (const std::vector<int>& w : c)
                if (w != own && t.w.size() < MOST) put(w);
        }
        open = open || t.w.size() > 1;
        T.push_back(std::move(t));
    }
    if (!open || !lv) return open;
    LxLocal S(*lv, key);
    const float s0 = S.ok ? S.own() : lx_view_score(*lv, key);
    for (Tok& t : T)
        for (size_t j = 1; j < t.w.size(); j++) {
            if (S.ok) {
                t.ev[j] = S.score((int)t.a, (int)t.e, t.w[j]) - s0;
                continue;
            }
            std::vector<int> q = key;
            std::copy(t.w[j].begin(), t.w[j].end(), q.begin() + (long)t.a);
            t.ev[j] = lx_view_score(*lv, q) - s0;
        }
    // the best words for the whole line
    std::vector<std::vector<float>> V(T.size());
    std::vector<std::vector<int>> from(T.size());
    for (size_t n = 0; n < T.size(); n++) {
        const Tok& t = T[n];
        for (size_t j = 0; j < t.w.size(); j++) {
            float best = -1e30f;
            int b = 0;
            const size_t before = n ? T[n - 1].w.size() : 1;
            for (size_t i = 0; i < before; i++) {
                const float q = t.p[j] < -98.f ? 0.f : t.p[j] + (t.alone || !n || !pairs ? 0.f : X.pair_vi(T[n - 1].node[i], t.node[j]));
                const float s = (n ? V[n - 1][i] : 0.f) + std::log((t.p[j] < -98.f ? 0.f : std::exp(q)) + NEW);
                if (s > best) best = s, b = (int)i;
            }
            V[n].push_back(best + t.ev[j] + (j ? 0.f : STAY)), from[n].push_back(b);
        }
    }
    U32 r = u;
    int j = (int)(std::max_element(V.back().begin(), V.back().end()) - V.back().begin());
    for (size_t n = T.size(); n--; j = from[n][(size_t)j]) {
        if (!j) continue;
        const Tok& t = T[n];
        for (size_t i = t.a; i < t.e; i++) {
            const int c = t.w[(size_t)j][i - t.a];
            if (c != key[i]) r[i] = u[i] == X.upper[(size_t)key[i]] && u[i] != X.lower[(size_t)key[i]] ? X.upper[(size_t)c] : X.lower[(size_t)c];
        }
    }
    if (r == u) return false;
    text.clear();
    for (uint32_t c : r) utf8_put(text, c);
    return true;
}
// The line's words take its new text (the same letters and spaces); W: OWord or OutWord
template <class W>
static void lang_words(const std::string& text, std::vector<W>& words) {
    const std::vector<std::string> w = py_split_space(text);
    for (size_t j = 0; w.size() == words.size() && j < w.size(); j++) words[j].text = w[j];
}
template <class W>
static bool lang_whole(const std::string& text, const std::vector<W>& words) {  // is the text its words?
    std::string all;
    for (const W& w : words) all += (all.empty() ? "" : " ") + w.text;
    return all == text;
}
static bool lang_ordinals(std::string& text) {
    U32 u = utf8_cps(text);
    if (!lang_ordinals(u)) return false;
    text.clear();
    for (uint32_t c : u) utf8_put(text, c);
    return true;
}
static const float LANG = 0.5f;  // least share of a language in the page's mixture
// The language whose marks are to be looked at: Vietnamese, or one with marks that has most of the page; -1: none
static int lang_marked(const Lexicon& X, const std::vector<float>& pi) {
    const int l = (int)(std::max_element(pi.begin(), pi.end()) - pi.begin());
    if (pi[(size_t)l] < LANG) return -1;
    for (const char* n : {"en", "nl", "id", "ms", "fil"})
        if (l == X.lang(n)) return -1;
    return l != X.lang("vi") || X.seq.wvi.m ? l : -1;
}

// A crop read on its own (core/consensus.inc): its language is what its own words say
static void lang_crop(const Lexicon& X, const LexMap& M, const NLine& L, OutLine& o) {
    const int vi = X.lang("vi"), es = X.lang("es"), pt = X.lang("pt");
    if (vi < 0 || es < 0 || pt < 0 || !lang_whole(o.text, o.words)) return;
    std::vector<float> pi;
    lx_mixture(X, {&L.lex}, pi);
    bool any = pi[(size_t)es] + pi[(size_t)pt] >= LANG && lang_ordinals(o.text);
    const int la = lang_marked(X, pi);
    any = (la >= 0 && !L.lv.F.empty() && lang_marks(X, M, cs_nomark(X), la, &L.lv, o.text)) || any;
    if (any) lang_words(o.text, o.words);
}

static bool lang_page(Core& C, void* page, std::vector<OLine>& ol) {
    const float HIGHER = 0.1f;  // of the line's height
    const Lexicon& X = *C.lex;
    const int vi = X.lang("vi"), es = X.lang("es"), pt = X.lang("pt");
    if (vi < 0 || es < 0 || pt < 0) return true;
    NEng* E = eng_get(C.eng);
    NPage& pg = *(NPage*)page;
    const std::string& lat = C.M.script_profile[2];
    std::vector<const LexLine*> ll;
    std::vector<int> todo;
    for (size_t k = 0; k < ol.size(); k++)
        if (ol[k].it->prof == lat && !ol[k].it->has_bidi) ll.push_back(&pg.L[(size_t)ol[k].it->i].lex), todo.push_back((int)k);
    if (todo.empty()) return true;
    std::vector<float> pi;
    lx_mixture(X, ll, pi);
    if (pi[(size_t)es] + pi[(size_t)pt] >= LANG) {
        for (int k : todo)
            if (lang_whole(ol[(size_t)k].text, ol[(size_t)k].words) && lang_ordinals(ol[(size_t)k].text)) lang_words(ol[(size_t)k].text, ol[(size_t)k].words);
    }
    const int la = lang_marked(X, pi);
    if (la < 0) return true;
    NProf& NP = *E->profile(native_prof(C, lat)->idx);
    const LexMap& M = *NP.lxm;
    const std::vector<int> nomark = cs_nomark(X);
    std::atomic<bool> fail(false);
    par_for((int)todo.size(), C.threads, nullptr, [&](int q) {
        OLine& O = ol[(size_t)todo[(size_t)q]];
        const NLine& L = pg.L[(size_t)O.it->i];
        try {
            if (!lang_whole(O.text, O.words) || !lang_marks(X, M, nomark, la, nullptr, O.text)) return;
            NLine B, A;
            B.n = L.n, B.m = L.m, B.up = L.up, B.lo = L.lo;
            float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
            for (int i = 0; i < L.m; i++) {
                float *a = &B.up[(size_t)i * 2], *b = &B.lo[(size_t)(L.m - 1 - i) * 2];
                for (int c = 0; c < 2; c++) {
                    const float d = (b[c] - a[c]) * HIGHER;
                    a[c] -= d, b[c] += d;
                }
                for (const float* p : {a, b}) x0 = std::min(x0, p[0]), x1 = std::max(x1, p[0]), y0 = std::min(y0, p[1]), y1 = std::max(y1, p[1]);
            }
            B.x0 = std::max(0, std::min(L.x0, (int)x0)), B.y0 = std::max(0, std::min(L.y0, (int)y0));
            B.x1 = std::min(pg.W - 1, std::max(L.x1, (int)x1)), B.y1 = std::min(pg.H - 1, std::max(L.y1, (int)y1));
            if (!cs_again(pg, B, A)) return;
            A.script = L.script, A.hw = L.hw, A.view = true, A.view_loss = LX_VIEW_LOSS;
            if (n_read(*E, NP, A, L.flipped, false) < 0) {
                fail = true;
                return;
            }
            if (!A.lv.F.empty() && lang_marks(X, M, nomark, la, &A.lv, O.text)) lang_words(O.text, O.words);
        } catch (...) {
            fail = true;
        }
    });
    return fail ? core_err(C, "marks: reading failed"), false : true;
}
