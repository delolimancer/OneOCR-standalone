// oneocr_core: dictionary decoding (improved mode ONEOCR_LEXICON=1, off by default; core/lexicon.inc has the decoder,
// research/program2/README.md the measurements). The word lists are the files lexicon.oolx and wordseq.oolx of the model
// folder, or else those that come with the library (list_paths). Part of oneocr_core.cpp.

// Letters of the Greek and Cyrillic alphabets that look like a Latin one: in a line of Latin text they are that one
static const std::map<uint32_t, uint32_t>& lex_same() {
    static const std::map<uint32_t, uint32_t> m = [] {
        std::map<uint32_t, uint32_t> r;
        const std::pair<const char32_t*, const char*> t[] = {
            {U"\u0391\u0392\u0395\u0396\u0397\u0399\u039a\u039c\u039d\u039f\u03a1\u03a4\u03a5\u03a7", "ABEZHIKMNOPTYX"},
            {U"\u03b1\u03b5\u03b9\u03ba\u03bd\u03bf\u03c1\u03c4\u03c5\u03c7\u03b3\u03c9\u03ac\u03ad\u03af\u03cc\u03cd", "aeikvoptuxywaeiou"},
            {U"\u0410\u0412\u0415\u041a\u041c\u041d\u041e\u0420\u0421\u0422\u0423\u0425\u0406\u0408\u0405", "ABEKMHOPCTYXIJS"},
            {U"\u0430\u0435\u043a\u043e\u0440\u0441\u0442\u0443\u0445\u0456\u0458\u0455\u0438\u043f", "aekopctyxijsun"}};
        for (auto& p : t)
            for (size_t i = 0; p.first[i]; i++) r[(uint32_t)p.first[i]] = (uint32_t)p.second[i];
        return r;
    }();
    return m;
}

// A profile's classes in the word list's terms; other: the recognizer of another script reading Latin text
static std::shared_ptr<LexMap> lex_map(const Lexicon& X, const Vocab& v, bool other) {
    std::map<uint32_t, int> lo, up;
    for (int i = 0; i < X.nlab; i++) lo[X.lower[(size_t)i]] = i, up[X.upper[(size_t)i]] = i;
    std::shared_ptr<LexMap> M = std::make_shared<LexMap>();
    size_t n = v.alphabet.size();
    M->lx = &X, M->trash = (int)v.trash, M->space = (int)v.space;
    M->lab.assign(n, LX_OTHER), M->up.assign(n, LXC_NONE), M->cls.assign((size_t)X.nlab, {-1, -1}), M->key.resize(n);
    if (other) M->same = lex_same();
    for (size_t i = 0; i < n; i++) {
        U32 c = utf8_cps(v.alphabet[i]);
        M->key[i] = -10 - (c.size() == 1 ? (int)c[0] : 0x200000 + (int)i);
        if ((i64)i == v.blank) {
            M->lab[i] = LX_NONE;
            continue;
        }
        if ((i64)i == v.space || (i64)i == v.trash) {
            if ((i64)i == v.space) M->chr.emplace(' ', (int)i);
            M->lab[i] = LX_SPACE, M->key[i] = -10 - ' ';
            continue;
        }
        if (c.size() != 1) continue;
        auto z = M->same.find(c[0]);
        const bool alike = z != M->same.end();
        const uint32_t x = alike ? z->second : c[0];
        if (!alike) M->chr.emplace(x, (int)i);
        auto a = lo.find(x), b = up.find(x);
        if (a != lo.end() || b != up.end()) {
            bool u = a == lo.end();
            int l = u ? b->second : a->second;
            M->lab[i] = (int16_t)l, M->up[i] = u ? LXC_UPPER : LXC_NONE;
            if (!alike && M->cls[(size_t)l][u] < 0) M->cls[(size_t)l][u] = (int)i;
        } else if (x >= '0' && x <= '9') {
            M->up[i] = LXC_DIGIT;
        } else if (x == '@') {
            M->up[i] = LXC_AT;
        } else if (x == '.') {
            M->up[i] = LXC_DOT;
        } else if (x >= 0x2E80 && !(x >= 0xFF00 && x < 0xFF66)) {
            M->lab[i] = LX_FAR;
        }
    }
    if (other) {
        const std::pair<const char32_t*, const char*> t[] = {
            {U"\u201c\u201d\u201e\u00ab\u00bb\u2033", "\""}, {U"\u2018\u2019\u201a\u2039\u203a\u2032\u00b4`", "'"}, {U"\u2013\u2014\u2212\u2010\u2011", "-"},
            {U"\u2022middle dot\u2027\u25cf", "."}, {U"\u00d7", "x"}, {U"\u00bf", "?"}, {U"\u00a1", "i"}, {U"\u00a7", "S"}, {U"\u00b0\u00ba", "o"}, {U"\u00aa", "a"}, {U"\u00b9", "1"}, {U"\u00b2", "2"}, {U"\u00b3", "3"}};
        for (auto& p : t)
            for (size_t i = 0; p.first[i]; i++)
                if (!M->chr.count((uint32_t)p.first[i])) {
                    const uint32_t a = p.first[i] == 0xBA && M->chr.count(0xB0) ? 0xB0 : (uint32_t)p.second[0];
                    auto l = lo.find(a), u = up.find(a);
                    M->alike[-10 - (int)p.first[i]] = l != lo.end() ? l->second : u != up.end() ? u->second : -10 - (int)a;
                }
        M->base.resize((size_t)X.nlab);
        for (int l = 0; l < X.nlab; l++) {
            M->base[(size_t)l] = l;
            if (M->cls[(size_t)l][0] >= 0) continue;
            const uint32_t ch = X.lower[(size_t)l];
            const U32 d = py_nfd(U32{ch});
            auto a = lo.find(ch == 0x111 ? 'd' : ch == 0x142 ? 'l' : ch == 0xF8 ? 'o' : ch == 0x131 ? 'i' : ch == 0xDF ? 'b' : d.empty() ? ch : (uint32_t)d[0]);
            if (a != lo.end() && M->cls[(size_t)a->second][0] >= 0) M->base[(size_t)l] = a->second;
        }
    }
    return M;
}

#if defined(_WIN32)  // (declared here instead of pulling in <windows.h>)
extern "C" {
__declspec(dllimport) void* __stdcall CreateFileW(const wchar_t*, unsigned long, unsigned long, void*, unsigned long, unsigned long, void*);
__declspec(dllimport) int __stdcall GetFileSizeEx(void*, i64*);
__declspec(dllimport) void* __stdcall CreateFileMappingW(void*, void*, unsigned long, unsigned long, unsigned long, const wchar_t*);
__declspec(dllimport) void* __stdcall MapViewOfFile(void*, unsigned long, unsigned long, unsigned long, size_t);
__declspec(dllimport) int __stdcall UnmapViewOfFile(const void*);
__declspec(dllimport) int __stdcall CloseHandle(void*);
__declspec(dllimport) int __stdcall GetModuleHandleExW(unsigned long, const wchar_t*, void**);
__declspec(dllimport) unsigned long __stdcall GetModuleFileNameW(void*, wchar_t*, unsigned long);
}
#elif defined(__linux__) || defined(__APPLE__)
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
// The file in memory: mapped, so that only what is looked at is read and kept, or else read
static bool map_file(const std::string& path, Blob& b) {
#if defined(_WIN32)
    // read access; readers, renaming and deleting are free to others; the file must exist
    void* f = CreateFileW(wide_of(path).c_str(), 0x80000000ul, 1 | 4, nullptr, 3, 0x80, nullptr);
    if (f == (void*)(intptr_t)-1) return false;
    i64 n = 0;
    void* m = GetFileSizeEx(f, &n) && n > 0 ? CreateFileMappingW(f, nullptr, 2, 0, 0, nullptr) : nullptr;  // (read only)
    const void* p = m ? MapViewOfFile(m, 4, 0, 0, 0) : nullptr;
    if (m) CloseHandle(m);
    CloseHandle(f);
    if (p) return b.keep.reset(p, [](const void* q) { UnmapViewOfFile(q); }), b.p = (const u8*)p, b.n = (size_t)n, true;
#elif defined(__linux__) || defined(__APPLE__)
    const int f = open(path.c_str(), O_RDONLY);
    if (f < 0) return false;
    struct stat s;
    const size_t n = fstat(f, &s) == 0 && s.st_size > 0 ? (size_t)s.st_size : 0;
    void* p = n ? mmap(nullptr, n, PROT_READ, MAP_PRIVATE, f, 0) : MAP_FAILED;
    close(f);
    if (p != MAP_FAILED) return b.keep.reset((const void*)p, [n](const void* q) { munmap(const_cast<void*>(q), n); }), b.p = (const u8*)p, b.n = n, true;
#endif
    std::shared_ptr<std::string> t = std::make_shared<std::string>();
    if (!read_file(path, *t)) return false;
    b.keep = t, b.p = (const u8*)t->data(), b.n = t->size();
    return true;
}

// The folder of the library (or program) this code is in, "" when unknown
static std::string own_dir() {
    std::string p;
#if defined(_WIN32)
    void* m = nullptr;
    std::vector<wchar_t> w(32768);
    if (!GetModuleHandleExW(4 | 2, (const wchar_t*)(const void*)&own_dir, &m)) return "";  // (by address, no reference kept)
    const unsigned long n = GetModuleFileNameW(m, w.data(), (unsigned long)w.size());
    if (n < w.size()) p = utf8_of16((const uint16_t*)w.data(), n);
#elif defined(__linux__) || defined(__APPLE__)
    Dl_info d;
    if (dladdr((const void*)&own_dir, &d) && d.dli_fname) p = d.dli_fname;
#endif
    const size_t k = p.find_last_of("/\\");
    return k == std::string::npos ? "" : p.substr(0, k);
}

// Where a word list can be: what the environment variable names, or else the model folder, next to the library, wordlists/
// next to it or next to its folder (bin/ and lib/ of the release packages)
static std::vector<std::string> list_paths(const Core& C, const char* env, const char* name) {
    if (const char* e = std::getenv(env))
        if (*e) return {e};
    std::vector<std::string> r{path_join(C.M.dir, name)};
    const std::string d = own_dir();
    if (!d.empty())
        for (const char* s : {"", "wordlists/", "../wordlists/"}) r.push_back(path_join(d, s) + name);
    return r;
}

// The word list and the class maps of the profiles that read Latin letters, once per handle, before the first line is
// read. Latin at once; CJK (the Latin words of a Chinese, Japanese or Korean page) when that profile is first used
// (native_prof): its labels alone take longer than all the rest.
static bool lex_send(Core& C) {
    if (C.lex) return true;
    Blob f, g;
    const std::vector<std::string> lp = list_paths(C, "ONEOCR_LEXICON_FILE", "lexicon.oolx");
    size_t li = 0;
    while (li < lp.size() && !map_file(lp[li], f)) li++;
    if (li == lp.size()) return C.err = "lexicon mode: cannot read " + lp[0], false;
    std::shared_ptr<Lexicon> X = std::make_shared<Lexicon>();
    if (!X->load(f)) return C.err = "lexicon mode: bad file " + lp[li], false;
    const std::string &latin = C.M.script_profile[2], &cjk = C.M.script_profile[1];
    NEng* E = eng_get(C.eng);
    NativeProf* P = latin.empty() ? nullptr : native_prof(C, latin);
    NProf* NP = P && P->idx >= 0 && E ? E->profile(P->idx) : nullptr;
    if (!NP) return C.err = "lexicon mode: no Latin profile", false;
    NP->lxm = lex_map(*X, P->v, false);
    on_eng_script_profile(C.eng, 2, P->idx);  // (known from the first page on: n_classify_quick)
    for (const std::string& p : list_paths(C, "ONEOCR_SEQUENCE_FILE", "wordseq.oolx"))
        if (map_file(p, g)) {
            if (!X->seq.load(g)) return C.err = "lexicon mode: bad file " + p, false;
            break;
        }
    std::lock_guard<std::mutex> lk(C.mx);
    auto it = C.profs.find(cjk);
    if (it != C.profs.end() && it->second->idx >= 0) E->profile(it->second->idx)->lxm = lex_map(*X, it->second->v, false);
    C.lex = X;
    return true;
}

// The recognizer of another script (1..) as a reader of Latin text: false when it cannot
static bool lex_other(Core& C, NEng& E, int script) {
    const std::string& name = C.M.script_profile[script];
    NativeProf* P = name.empty() ? nullptr : native_prof(C, name);
    NProf* NP = P && P->idx >= 0 ? E.profile(P->idx) : nullptr;
    if (!NP) return false;
    if (!NP->lxv) NP->lxv = lex_map(*C.lex, P->v, true);
    return true;
}

// The chosen words into the item's text: ids: the line's greedy class ids. A line whose marks accent mode has set keeps
// them (only words it left alone change); joins: the output words k and k + 1 become one.
static bool lex_apply(const Vocab& v, const std::vector<i64>& ids, std::vector<LexSub> subs, Item& it) {
    std::string t0;
    if (!text_from_ids(ids, v, t0)) return false;
    bool marks = it.text != t0;
    if (marks) subs.erase(std::remove_if(subs.begin(), subs.end(), [](const LexSub& s) { return s.kind == 2; }), subs.end());
    std::vector<std::string> w0 = py_split_space(t0);
    for (;;) {
        if (subs.empty()) return true;
        std::vector<i64> nw = ids;
        std::vector<int> joins;
        for (size_t k = subs.size(); k-- > 0;) {  // (from the right: the run indices left of a change stay valid)
            const LexSub& s = subs[k];
            if (s.kind == 2) {
                std::string h;
                std::vector<i64> head(ids.begin(), ids.begin() + s.r0 + 1);
                if (!text_from_ids(head, v, h)) return false;
                joins.push_back((int)py_split_space(h).size() - 1);
            }
            nw.erase(nw.begin() + s.r0, nw.begin() + s.r1);
            nw.insert(nw.begin() + s.r0, s.ids.begin(), s.ids.end());
        }
        std::string t1;
        if (!text_from_ids(nw, v, t1)) return false;
        std::vector<std::string> w1 = py_split_space(t1);
        if (w1.size() + joins.size() != w0.size()) {  // the words no longer correspond: without the joins, else as read
            size_t n = subs.size();
            subs.erase(std::remove_if(subs.begin(), subs.end(), [](const LexSub& s) { return s.kind == 2; }), subs.end());
            if (subs.size() == n) return true;
            continue;
        }
        if (marks) {
            std::vector<std::string> cur = py_split_space(it.text);
            if (cur.size() != w0.size() || w1.size() != w0.size()) return true;
            t1.clear();
            for (size_t k = 0; k < cur.size(); k++) t1 += (k ? " " : "") + (cur[k] != w0[k] ? cur[k] : w1[k]);
        }
        if (t1 == it.text) return true;
        if (!it.has_old) it.old = it.text, it.has_old = true;
        it.text = t1, it.joins = joins;  // (descending)
        return true;
    }
}

// Japanese and Chinese lines: how much likelier their characters are as Japanese than as Chinese
static float lex_japanese(const Lexicon& X, const LexMap& M, const std::vector<i64>& ids) {
    float s = 0;
    int a[2] = {-1, -1}, b[2] = {-1, -1};
    for (i64 i : ids) {
        const uint32_t c = (uint32_t)(-10 - M.key[(size_t)i]);
        const bool in = seq_cjk(c);
        if (c == 0xB7) s += 2.5f;  // (its frequency in the two languages' texts: 35 and 2.8 in 10,000 characters)
        for (int l = 0; l < 2; l++) {
            const SeqChars& S = l ? X.seq.zh : X.seq.ja;
            const int k = in ? S.id(c) : -1;
            if (in) s += (l ? -1.f : 1.f) * S.ln(a[l], b[l], k);
            a[l] = b[l], b[l] = k;
        }
    }
    return s;
}
static const float LEX_ALIKE = 0.5f, LEX_DOT = 1.f;  // weight of the character sequences; how much more Japanese than Chinese a middle dot needs
// Of the characters that look alike the ones that make the likelier text; returns its score
static float lex_alike(const SeqChars& S, const LexMap& M, const std::vector<i64>& ids, const LexLine& L, float lam, std::vector<LexSub>& out) {
    struct Hyp {
        float s;
        int a, b;
        std::vector<int> c;  // the classes taken where there is a choice
    };
    std::vector<Hyp> H{{0.f, -1, -1, {}}}, N;
    size_t q = 0;
    std::vector<int> at;
    for (size_t i = 0; i < ids.size(); i++) {
        size_t e = q;
        while (e < L.alt.size() && L.alt[e].run == (int)i) e++;
        if (e > q) at.push_back((int)i);
        N.clear();
        for (const Hyp& h : H)
            for (size_t k = q; k <= e; k++) {  // (k == e: as read)
                const int id = k < e ? L.alt[k].id : (int)ids[i];
                const uint32_t c = (uint32_t)(-10 - M.key[(size_t)id]);
                Hyp n{h.s + (k < e ? L.alt[k].m : 0.f), h.b, -1, h.c};
                if (seq_cjk(c)) n.b = S.id(c), n.s += lam * S.ln(h.a, h.b, n.b);
                if (e > q) n.c.push_back(id);
                bool worse = false;
                for (Hyp& o : N)
                    if (o.a == n.a && o.b == n.b && (n.b >= 0 || o.c == n.c)) {
                        if (n.s > o.s) o = n;
                        worse = true;
                        break;
                    }
                if (!worse) N.push_back(std::move(n));
            }
        q = e;
        std::sort(N.begin(), N.end(), [](const Hyp& x, const Hyp& y) { return x.s > y.s; });
        if (N.size() > 8) N.resize(8);
        H.swap(N);
    }
    for (size_t k = 0; k < at.size(); k++)
        if (H[0].c[k] != (int)ids[(size_t)at[k]]) out.push_back({at[k], at[k] + 1, 0, 0.f, 0.f, {(i64)H[0].c[k]}});
    return H[0].s;
}
// The Japanese middle dot, which the recognizer writes as the Latin one
static std::string lex_dots(const std::string& s) {
    std::string r;
    for (uint32_t c : utf8_cps(s)) utf8_put(r, c == 0xB7 ? 0x30FB : c);
    return r;
}

// The line's text over its words, character by character, where characters were only exchanged
template <class W>
static void lex_spread(const std::string& t, std::vector<W>& words) {
    U32 c, o;
    for (uint32_t x : utf8_cps(t)) if (x != ' ') c.push_back(x);
    std::vector<size_t> n;
    for (const W& w : words) {
        size_t k = 0;
        for (uint32_t x : utf8_cps(w.text)) k += x != ' ';
        n.push_back(k);
    }
    if (std::accumulate(n.begin(), n.end(), (size_t)0) != c.size()) return;
    size_t at = 0;
    for (size_t k = 0; k < words.size(); k++) {
        std::string s;
        for (size_t i = 0; i < n[k]; i++) utf8_put(s, c[at++]);
        words[k].text = s;
    }
}
static void lex_words(const std::string& t, std::vector<OWord>& words) { lex_spread(t, words); }
// A single Japanese or Chinese line
static void lex_crop(Core& C, NEng& E, const NLine& L, Item& it, OutLine& o) {
    const LexMap* M = E.profile(it.P->idx)->lxm.get();
    if (!M || it.has_bidi) return;
    float ja = lex_japanese(*C.lex, *M, L.rid);
    std::vector<LexSub> s, z;
    if (std::fabs(ja) < 25.f) {  // (misread characters say little about the language: the better of both texts)
        const float a = lex_alike(C.lex->seq.ja, *M, L.rid, L.lex, LEX_ALIKE, s), b = lex_alike(C.lex->seq.zh, *M, L.rid, L.lex, LEX_ALIKE, z);
        ja = (a - b) / LEX_ALIKE + 2.5f * (float)std::count_if(L.rid.begin(), L.rid.end(), [&](i64 i) { return M->key[(size_t)i] == -10 - 0xB7; });
        if (ja <= 0) s = z;
    } else {
        lex_alike(ja > 0 ? C.lex->seq.ja : C.lex->seq.zh, *M, L.rid, L.lex, LEX_ALIKE, s);
    }
    std::string t = it.text;
    if (!s.empty() && lex_apply(it.P->v, L.rid, s, it)) t = it.text;
    if (ja > LEX_DOT) t = lex_dots(t);
    o.text = t;
    lex_spread(t, o.words);
}

static bool cs_again(const NPage& pg, const NLine& P, NLine& L);
// Handwritten Chinese and Japanese on a page: letters of one hand are not as even as print, and the detector's outline cuts
// the tops and the feet off. A line in doubt is cut out a second time, higher than the outline, and read again; what a
// character could be is then the mean of both pictures. (The sequences of characters choose among these: lex_alike)
static bool lex_higher(NEng& E, const NPage& pg, NLine& L) {
    const float HW = 4.f, MORE = 0.15f, NONE = -10.f;  // handwriting (log odds), of the line's height, not among the likely ones
    if (L.hw <= HW || L.lex.alt.empty() || L.flipped) return true;
    NLine B;
    B.n = L.n, B.m = L.m, B.up = L.up, B.lo = L.lo;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int i = 0; i < L.m; i++) {
        float *u = &B.up[(size_t)i * 2], *l = &B.lo[(size_t)(L.m - 1 - i) * 2];
        for (int c = 0; c < 2; c++) {
            const float d = (l[c] - u[c]) * MORE;
            u[c] -= d, l[c] += d;
        }
        for (const float* p : {u, l}) x0 = std::min(x0, p[0]), x1 = std::max(x1, p[0]), y0 = std::min(y0, p[1]), y1 = std::max(y1, p[1]);
    }
    B.x0 = std::min(L.x0, (int)x0), B.y0 = std::min(L.y0, (int)y0), B.x1 = std::max(L.x1, (int)x1), B.y1 = std::max(L.y1, (int)y1);
    NLine A;
    if (!cs_again(pg, B, A)) return true;
    A.script = L.script, A.hw = L.hw;
    if (n_read(E, *E.profile(L.prof), A, false, true) < 0) return false;
    // which run of the second reading a run of the first one is: the same characters in the same order, others between them
    const std::vector<i64>&a = L.rid, &b = A.rid;
    const size_t n = a.size(), m = b.size(), w = m + 1;
    std::vector<int> D((n + 1) * w), at(n, -1);
    for (size_t i = 0; i <= n; i++)
        for (size_t j = 0; j <= m; j++) {
            int& d = D[i * w + j];
            d = !i ? (int)j : !j ? (int)i : std::min(D[(i - 1) * w + j - 1] + (a[i - 1] != b[j - 1]), std::min(D[(i - 1) * w + j], D[i * w + j - 1]) + 1);
        }
    for (size_t i = n, j = m; i && j;) {
        const int d = D[i * w + j];
        if (d == D[(i - 1) * w + j - 1] + (a[i - 1] != b[j - 1])) at[--i] = (int)--j;
        else if (d == D[(i - 1) * w + j] + 1) i--;
        else j--;
    }
    std::vector<LexLine::Alt> out;
    typedef std::vector<std::pair<int, float>> List;
    auto list = [&](const LexLine& X, int run, int own) {
        List r{{own, 0.f}};
        for (const LexLine::Alt& q : X.alt)
            if (q.run == run) r.push_back({q.id, q.m});
        return r;
    };
    auto value = [&](const List& r, int id) {
        for (const auto& q : r)
            if (q.first == id) return q.second;
        return NONE;
    };
    const LexMap& M = *E.profile(L.prof)->lxm;
    for (size_t i = 0; i < n; i++) {
        const int own = (int)a[i];
        const List p = list(L.lex, (int)i, own), q = at[i] < 0 ? p : list(A.lex, at[i], (int)b[(size_t)at[i]]);
        const float o = value(p, own) + value(q, own);
        for (const List* s : {&p, &q})
            for (const auto& c : *s) {
                if (c.first == own || !seq_cjk((uint32_t)(-10 - M.key[(size_t)c.first])) || !seq_cjk((uint32_t)(-10 - M.key[(size_t)own])) || (s == &q && value(p, c.first) > NONE)) continue;
                const float v = (value(p, c.first) + value(q, c.first) - o) / 2;
                if (v > -8.f) out.push_back({(int)i, c.first, v});
            }
    }
    L.lex.alt.swap(out);
    return true;
}

// The page's items with Latin words
static bool lex_pass(Core& C, void* page, std::vector<Item*>& items) {
    NEng* E = eng_get(C.eng);
    NPage& pg = *(NPage*)page;
    std::vector<Item*> li;
    std::vector<const LexLine*> ll;
    for (Item* it : items)
        if (E->profile(it->P->idx)->lxm && !it->has_bidi) li.push_back(it), ll.push_back(&pg.L[(size_t)it->i].lex);
    if (li.empty()) return true;
    std::vector<std::vector<LexSub>> subs;
    lx_choose(*C.lex, LexCfg(), ll, subs);
    if (C.lex->seq.ja.p) {
        std::vector<NLine*> hw;
        for (Item* it : li)
            if (it->script == 1 && it->r->hor) hw.push_back(&pg.L[(size_t)it->i]);
        std::atomic<bool> bad(false);
        par_for((int)hw.size(), C.threads, nullptr, [&](int k) {
            try {
                if (!lex_higher(*E, pg, *hw[(size_t)k])) bad = true;
            } catch (...) {
                bad = true;
            }
        });
        if (bad) return core_err(C, "lexicon pass: second reading failed"), false;
        float ja = 0;
        for (Item* it : li)
            if (it->script == 1) ja += lex_japanese(*C.lex, *E->profile(it->P->idx)->lxm, pg.L[(size_t)it->i].rid);
        for (size_t k = 0; k < li.size(); k++) {
            if (li[k]->script != 1) continue;
            const NLine& L = pg.L[(size_t)li[k]->i];
            std::vector<LexSub> s;
            lex_alike(ja > 0 ? C.lex->seq.ja : C.lex->seq.zh, *E->profile(li[k]->P->idx)->lxm, L.rid, L.lex, LEX_ALIKE, s);
            li[k]->japanese = ja > LEX_DOT;
            for (const LexSub& x : s) {
                bool clash = false;
                for (const LexSub& y : subs[k]) clash = clash || (x.r0 < y.r1 && y.r0 < x.r1);
                if (!clash) subs[k].push_back(x);
            }
            std::sort(subs[k].begin(), subs[k].end(), [](const LexSub& a, const LexSub& b) { return a.r0 < b.r0; });
        }
    }
    for (size_t k = 0; k < li.size(); k++)
        if (!subs[k].empty() && !lex_apply(li[k]->P->v, pg.L[(size_t)li[k]->i].rid, subs[k], *li[k]))
            return core_err(C, "lexicon pass: bad reading"), false;
    return true;
}
