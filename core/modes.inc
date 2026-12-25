// oneocr_core: the improved modes besides accent mode, all off by default (they are not the DLL's behaviour):
// size fix (OneOCR._run_sized, ONEOCR_SIZEFIX) and crop mode (OneOCR._run_crop and its EXPERIMENTAL fallback
// _crop_fallback, ONEOCR_CROP / ONEOCR_CROP_FALLBACK). M2b of research/port/PLAN.md: the same result as the Python
// engine in each mode (research/port/M2B_MODES.md). Part of oneocr_core.cpp.

// ONEOCR_SIZEFIX: "" / "0" off, "1" = "scale50", else asis | scaleN | padN
static bool parse_size_fix(const std::string& v, std::string& out) {
    if (v.empty() || v == "0") {
        out.clear();
        return true;
    }
    std::string m = v == "1" ? "scale50" : v;
    auto digits = [](const std::string& s) {
        if (s.empty() || s.size() > 6) return false;  // (up to 999999: a larger canvas is not a real use)
        for (char c : s)
            if (c < '0' || c > '9') return false;
        return true;
    };
    if (m == "asis" || (m.compare(0, 5, "scale") == 0 && digits(m.substr(5))) ||
        (m.compare(0, 3, "pad") == 0 && digits(m.substr(3)))) {
        out = m;
        return true;
    }
    return false;
}

// np.median(border, axis=0).astype(np.uint8) of the image's first and last rows and columns (2 (w + h) pixels:
// always an even count, the mean of the two middle values, truncated)
static void median_border(const u8* img, int w, int h, u8 out[3]) {
    for (int c = 0; c < 3; c++) {
        std::vector<int> v;
        v.reserve((size_t)2 * (w + h));
        for (int x = 0; x < w; x++) v.push_back(img[(size_t)x * 3 + c]);
        for (int x = 0; x < w; x++) v.push_back(img[((size_t)(h - 1) * w + x) * 3 + c]);
        for (int y = 0; y < h; y++) v.push_back(img[(size_t)y * w * 3 + c]);
        for (int y = 0; y < h; y++) v.push_back(img[((size_t)y * w + w - 1) * 3 + c]);
        size_t n = v.size(), k = n / 2;
        std::nth_element(v.begin(), v.begin() + k, v.end());
        int hi = v[k];
        int lo = *std::max_element(v.begin(), v.begin() + k);
        out[c] = (u8)(int)(((double)lo + (double)hi) / 2.0);
    }
}

// boxes back to the source image: (b * (fx, fy) - (dx, dy)) * (sx, sy), np.clip to [0, w] x [0, h]
static void map_back(PageOut& P, double fx, double fy, double dx, double dy, double sx, double sy, int w, int h) {
    auto back = [&](double* q) {
        for (int k = 0; k < 4; k++) {
            double x = (q[2 * k] * fx - dx) * sx, y = (q[2 * k + 1] * fy - dy) * sy;
            x = x != x ? x : (x > 0.0 ? x : 0.0);
            y = y != y ? y : (y > 0.0 ? y : 0.0);
            q[2 * k] = x != x ? x : (x < (double)w ? x : (double)w);
            q[2 * k + 1] = y != y ? y : (y < (double)h ? y : (double)h);
        }
    };
    for (OutLine& L : P.lines) {
        back(L.box);
        for (OutWord& wd : L.words)
            if (wd.has_box) back(wd.box);
    }
}

static bool crop_lexicon(Core& C, NEng& E, const u8* rgb, int w, int h, PageOut& out);
static bool auto_line(Core& C, const u8* rgb, int W, int H, PageOut& out);  // core/consensus.inc
// The page, or in lexicon mode the one line a small image is
static const int AUTO_LINE_H = 200;
static bool run_page(Core& C, const u8* rgb, int W, int H, bool limits, PageOut& out) {
    if (C.mode.lexicon && H <= AUTO_LINE_H && 50 <= std::min(H, W) && W <= 10000) return auto_line(C, rgb, W, H, out);
    return run_page_out(C, rgb, W, H, limits, out);
}

// OneOCR._run_sized: an image with a side outside 50..10000 is brought inside (see ONEOCR_SIZEFIX) and read
static bool run_sized(Core& C, const u8* rgb, int w, int h, PageOut& out) {
    const int lo = 50, hi = 10000;
    if (lo <= h && h <= hi && lo <= w && w <= hi) return run_page(C, rgb, w, h, true, out);
    const std::string& mode = C.mode.size_fix;
    std::vector<u8> a, b;
    const u8* img = rgb;
    int w2 = w, h2 = h;
    if (std::max(h, w) > hi) {  // scale down into the limit
        double r = (double)hi / std::max(h, w);
        int nw = (int)std::max(1.0, std::min((double)hi, std::nearbyint((double)w * r)));
        int nh = (int)std::max(1.0, std::min((double)hi, std::nearbyint((double)h * r)));
        a.resize((size_t)nw * nh * 3);
        if (!cv_resize_area_u8(rgb, w, h, 3, a.data(), nw, nh)) return C.err = "size fix: resize not ported", false;
        img = a.data(), w2 = nw, h2 = nh;
    }
    int iw = w2, ih = h2, dx = 0, dy = 0;
    bool padded = false;
    if (std::min(h2, w2) < lo && mode != "asis") {
        bool scale = mode.compare(0, 5, "scale") == 0;
        long long n = std::stoll(scale ? mode.substr(5) : mode.substr(3));
        if (scale) {
            double r = (double)n / std::min(h2, w2);
            long long nw = std::max(n, (long long)std::nearbyint((double)w2 * r));
            long long nh = std::max(n, (long long)std::nearbyint((double)h2 * r));
            if (std::max(nw, nh) > hi) {
                r = (double)hi / std::max(w2, h2);
                nw = std::max(1LL, (long long)std::nearbyint((double)w2 * r));
                nh = std::max(1LL, (long long)std::nearbyint((double)h2 * r));
            }
            if (nw < 1 || nh < 1) return C.err = "size fix: empty scaled image", false;
            b.resize((size_t)nw * nh * 3);
            cv_resize_u8(img, w2, h2, 3, b.data(), (int)nw, (int)nh);
            iw = (int)nw, ih = (int)nh;
        } else {
            u8 med[3];
            median_border(img, w2, h2, med);
            int nh = std::max<long long>(h2, n), nw = std::max<long long>(w2, n);
            b.resize((size_t)nw * nh * 3);
            for (size_t p = 0; p < (size_t)nw * nh; p++) std::memcpy(&b[p * 3], med, 3);
            dy = (nh - h2) / 2, dx = (nw - w2) / 2;
            for (int y = 0; y < h2; y++)
                std::memcpy(&b[((size_t)(dy + y) * nw + dx) * 3], img + (size_t)y * w2 * 3, (size_t)w2 * 3);
            iw = nw, ih = nh;
            padded = true;
        }
        img = b.data();
    }
    double sx = (double)w / w2, sy = (double)h / h2;
    double fx = padded ? 1.0 : (double)w2 / iw, fy = padded ? 1.0 : (double)h2 / ih;
    if (!run_page(C, img, iw, ih, false, out)) return false;
    map_back(out, fx, fy, dx, dy, sx, sy, w, h);
    return true;
}

// The crop scaled to height 64 on a 16 px border of its median border colour (the benchmark's normalize_crop)
static const int NORM_H = 64, NORM_PAD = 16;
static void norm_crop(const u8* rgb, int w, int h, std::vector<u8>& img, int& nw, int& IW, int& IH) {
    const int height = NORM_H, pad = NORM_PAD;
    nw = std::max(1, (int)std::nearbyint((double)w * height / h));
    u8 med[3];
    median_border(rgb, w, h, med);
    IW = nw + 2 * pad, IH = height + 2 * pad;
    img.resize((size_t)IW * IH * 3);
    std::vector<u8> rs((size_t)nw * height * 3);
    for (size_t p = 0; p < (size_t)IW * IH; p++) std::memcpy(&img[p * 3], med, 3);
    cv_resize_cubic_u8(rgb, w, h, 3, rs.data(), nw, height);
    for (int y = 0; y < height; y++)
        std::memcpy(&img[((size_t)(pad + y) * IW + pad) * 3], &rs[(size_t)y * nw * 3], (size_t)nw * 3);
}

// OneOCR._crop_fallback: the page pipeline on the crop scaled to height 64 on a 16 px border of its median border
// colour; taken when it is one line spanning >= 0.7 of the crop's width with a mean word confidence above conf.
// false: an error (C.err); `taken` false: no fallback result.
static bool crop_fallback(Core& C, const u8* rgb, int w, int h, double conf, PageOut& out, bool& taken) {
    taken = false;
    if (C.mode.crop_fallback <= 0) return true;
    std::vector<u8> img;
    int nw, IW, IH;
    norm_crop(rgb, w, h, img, nw, IW, IH);
    const int height = NORM_H, pad = NORM_PAD;
    if (!(50 <= IH && IH <= 10000 && 50 <= IW && IW <= 10000)) return true;  // (_run's ValueError)
    PageOut P;
    if (!run_page_out(C, img.data(), IW, IH, true, P)) return false;
    if (P.lines.size() != 1) return true;
    const OutLine& L = P.lines[0];
    double xmin = L.box[0], xmax = L.box[0];
    for (int k = 1; k < 4; k++) xmin = std::min(xmin, L.box[2 * k]), xmax = std::max(xmax, L.box[2 * k]);
    double hiw = xmax < (double)(pad + nw) ? xmax : (double)(pad + nw), low = xmin > (double)pad ? xmin : (double)pad;
    if ((hiw - low) / nw < 0.7) return true;
    std::vector<double> cs;
    for (const OutWord& wd : L.words) cs.push_back(wd.conf);
    double mean = cs.empty() ? -1.0 : np_sum(cs.data(), (i64)cs.size(), 1) / (double)cs.size();
    if (mean <= conf) return true;
    map_back(P, 1.0, 1.0, pad, pad, (double)w / nw, (double)h / height, w, h);
    out = P;
    taken = true;
    return true;
}

// The whole image as one line crop: 60 px high, its crop -> image map (the line stage's own crops are made the same way)
static bool crop_line(Core& C, const u8* rgb, int w, int h, NLine& L) {
    int cw = std::max(1, (int)std::nearbyint((double)w * 60 / h));
    L.n = 1, L.m = 2, L.x0 = 0, L.y0 = 0, L.x1 = w, L.y1 = h;
    L.up = {0.f, 0.f, (float)w, 0.f};
    L.lo = {(float)w, (float)h, 0.f, (float)h};
    L.cw = cw;
    L.crop.resize((size_t)60 * cw * 3);
    if (!cv_resize_rgb(rgb, w, h, L.crop.data(), cw, 60, h < 60 ? CV_INTER_LINEAR : CV_INTER_AREA))
        return C.err = "crop mode: resize not ported", false;
    float A[6] = {(float)((double)w / cw), 0.f, 0.f, 0.f, (float)((double)h / 60), 0.f};
    std::memcpy(L.A, A, sizeof A);
    L.piece = false, L.mx0 = 0.f, L.my0 = 0.f;
    return true;
}

// One line crop (classified) read by the script's recognizer, without line rejection: 1 with the line in `o` and its
// item in `it`, 0: no text, 2: left to the Python code, -1: an error (C.err)
static int crop_read(Core& C, NEng& E, NLine& L, int script, bool flipped, Item& it, OutLine& o) {
    std::string prof = C.M.profile_for(script);
    NativeProf* P = prof.empty() ? nullptr : native_prof(C, prof);
    NProf* NP = P && P->idx >= 0 ? E.profile(P->idx) : nullptr;
    if (!NP) return 2;  // (read by the Python code)
    int rr;
    g_tl_noreject = true;  // no line rejection: the caller says there is text
    g_tl_judge = C.mode.judged();
    try {
        rr = n_read(E, *NP, L, flipped, script == 1);
    } catch (...) {
        rr = -1;
    }
    g_tl_noreject = g_tl_judge = false;
    if (rr < 0) return core_err(C, "crop mode: recognizer failed"), -1;
    int layout = L.layout == 0 ? 2 : L.layout;
    std::string text;
    if (!P->v.ok || !text_from_ids(L.rid, P->v, text) || (!text.empty()) != L.text) return 2;
    if (text.empty()) return 0;
    it.text = text, it.script = script, it.prof = prof, it.P = P;
    if (script_rtl(script)) {
        std::string logical;
        std::vector<BidiWord> bw;
        if (dll_bidi(text, logical, bw)) it.visual = text, it.text = logical, it.bidi = bw, it.has_bidi = true;
    }
    // line_result (n_result with the Thai word bounds and the bidi words as _native_results gives them)
    const Vocab& v = P->v;
    std::vector<i64> bounds, bidi;
    bool thai = false;
    for (const NWord& wd : L.words)
        for (const Run& r : wd) thai = thai || v.thai[(size_t)r.id];
    if (thai) {
        std::string s;
        bool first = true;
        for (const NWord& wd : L.words) {
            if (wd.empty()) continue;
            if (!first) s += ' ';
            first = false;
            for (const Run& r : wd) s += v.disp[(size_t)r.id];
        }
        std::vector<i64> bb;
        if (dll_thai_breaks(s, bb)) bounds = bb;
    }
    for (auto& bw : it.bidi) bidi.push_back(bw.owner), bidi.push_back(bw.off), bidi.push_back(bw.cnt);
    bounds.push_back(0);
    if (bidi.empty()) bidi = {0, 0, 0};
    L.flipped = flipped;
    int q = n_result(E, *NP, L, layout, bounds.data(), (int)bounds.size() - 1, thai, bidi.data(),
                     it.has_bidi ? (int)it.bidi.size() : 0, it.has_bidi && !it.bidi.empty());
    if (q != 1) return core_err(C, "crop mode: line result failed"), -1;
    int n_out = (int)L.oconf.size(), n_feat = (int)L.fn.size();
    std::vector<std::string> texts = py_split_space(it.has_bidi ? it.visual : it.text);
    if ((int)texts.size() != n_feat) {
        texts.clear();
        size_t e = 0;
        for (int k = 0; k < n_feat; k++) {
            std::string s, t;
            for (int z = 0; z < L.fn[k]; z++) s += v.alphabet[(size_t)L.fids[e + z]];
            e += L.fn[k];
            if (!nfc(s, t)) t = s;
            texts.push_back(t);
        }
    }
    if (it.has_bidi) {
        texts.clear();
        for (auto& bw : it.bidi) texts.push_back(bw.text);
    }
    o = OutLine();
    o.text = it.text;
    for (int k = 0; k < 8; k++) o.box[k] = L.q[k];
    size_t nw = std::min((size_t)n_out, texts.size());
    for (size_t k = 0; k < nw; k++) {
        OutWord x;
        x.text = texts[k];
        for (int z = 0; z < 8; z++) x.box[z] = L.boxes[k * 8 + z];
        x.conf = L.oconf[k];
        o.words.push_back(x);
    }
    if (C.mode.lexicon && L.view && !script_rtl(script) && script != 1) unsplit_punct(v, L.rid, o.text, o.words);
    o.line_angle = L.angle;
    o.style = L.style, o.has_sconf = L.has_sconf, o.sconf = L.sconf;
    o.script = script, o.hw_score = py_round(L.hw, 3), o.has_score = false, o.score = 0;
    it.wgt = L.fwgt, it.wconf = L.fconf, it.has_wconf = L.has_conf;
    return 1;
}

// crop_check (on in crop mode unless it is turned off): is there text in the crop at all? Three models have an opinion on the picture that was read: the classifier (it
// knows "no text"), the rejection model of page mode, and the confidence of the words. Each has a vote of up to 6 (log odds).
// When these do not settle it the detector is asked: it must see a line about as wide and high as the crop, which it is shown
// in three sizes. The crop's edge pixels are drawn out around it (on a border of one colour a piece of bare wall looks like a
// letter). Two kinds of real text would be lost by that: a short word that fills its crop (junk is read as a short word in a long
// picture), and a form's field with a few words and a lot of blank paper, where the detector sees a short line but is certain of
// it in more than one size. The numbers were chosen on one half of the pictures and checked on the others (research/program4/README.md).
static std::shared_ptr<CropSeen> crop_seen(const u8* rgb, int w, int h) {
    std::shared_ptr<CropSeen> s(new CropSeen());
    s->w = w, s->h = h;
    s->pic.assign(rgb, rgb + (size_t)w * h * 3);
    return s;
}
static float text_odds(const NLine& L) {
    float m = -1e30f;
    for (size_t k = 1; k < L.sc.size(); k++) m = std::max(m, L.sc[k]);
    return L.sc.size() > 1 ? m - L.sc[0] : 0;
}
// Does the ink of a picture run out of its left or right side?
static bool ink_leaves(const CropSeen& s) {
    u8 med[3];
    median_border(s.pic.data(), s.w, s.h, med);
    auto grey = [](const u8* p) { return 0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2]; };
    const double paper = grey(med);
    double most = 0, side = 0;
    for (int y = 0; y < s.h; y++)
        for (int x = 0; x < s.w; x++) {
            const double d = std::fabs(grey(&s.pic[((size_t)y * s.w + x) * 3]) - paper);
            most = std::max(most, d);
            if (x < 2 || x >= s.w - 2) side = std::max(side, d);
        }
    return side > 0.35 * most;
}
static bool crop_checked(Core& C, PageOut& out) {
    const double vote = 6, keep = 2, ask = -12, least = 0.1, high = 0.3, wide[3] = {0.5, 0.6, 0.7};
    const int height[3] = {NORM_H, 32, 44}, border[3] = {NORM_PAD, 48, 32};
    if (!out.seen || out.lines.empty()) return true;
    const CropSeen& s = *out.seen;
    double conf = 0;
    size_t n = 0;
    for (const OutLine& o : out.lines)
        for (const OutWord& w : o.words) conf += w.conf, n++;
    conf = n ? conf / (double)n : 0;
    // a dash, a row of dots that runs out of the picture is a piece of a ruled or dotted line; letters: the longest Latin word
    static const std::set<uint32_t> marks = {'-', '_', '=', '~', '.', ',', ':', ';', '\'', '`', '|', '"', 0xAF, 0xB7, 0x2010, 0x2011, 0x2012, 0x2013, 0x2014, 0x2015,
                                             0x2022, 0x2026, 0x30FB, 0x30FC, 0x4E00, 0x4E09, 0x4E28, 0x4E8C};
    bool mark = true;
    int letters = 0, digits = 0;
    for (const OutLine& o : out.lines)
        for (const OutWord& w : o.words) {
            int k = 0;
            for (uint32_t c : utf8_cps(w.text)) {
                mark = mark && marks.count(c);
                digits += c >= '0' && c <= '9';
                k += (c < 0x80 && std::isalpha((int)c)) || (c >= 0xC0 && c < 0x250 && c != 0xD7 && c != 0xF7) || (c >= 0x1E00 && c < 0x1F00);
            }
            letters = std::max(letters, k);
        }
    if (mark && ink_leaves(s)) return out.lines.clear(), out.angle = 0, true;
    auto cap = [&](double x) { return std::min(std::max(x, -vote), vote); };
    auto odds = [&](double p) { return p <= 0 ? -vote : p >= 1 ? vote : cap(std::log(p / (1 - p))); };
    const double z = cap(s.text) + (s.rej < 0 ? 0 : odds(s.rej)) + odds(conf);
    bool yes = z >= keep && conf >= least;  // (the classifier can be quite certain of a strip of plain grey)
    yes = yes || (letters >= 4 && conf >= 0.3 && z >= -7);  // (pictures give longer words too, but hardly ever with that confidence)
    const int signs = letters + digits;  // (one word)
    if (n == 1 && (double)s.w / s.h <= 0.8 * signs)
        yes = yes || (letters >= 4 && conf >= 0.15 && z >= -7) || (conf >= 0.4 && ((signs >= 3 && z >= -5) || (signs == 2 && z >= -1)));
    int certain = 0;  // sizes in which the detector is certain of a line
    for (int k = 0; k < 3 && !yes && z >= ask; k++) {
        const int hi = height[k], pad = border[k], wi = std::max(1, (int)std::nearbyint((double)s.w * hi / s.h));
        const int W = wi + 2 * pad, H = hi + 2 * pad;
        if (W < 50 || W > 10000) continue;
        std::vector<u8> img((size_t)W * H * 3), r((size_t)wi * hi * 3);
        if (!k || hi >= s.h || wi >= s.w) cv_resize_cubic_u8(s.pic.data(), s.w, s.h, 3, r.data(), wi, hi);
        else if (!cv_resize_rgb(s.pic.data(), s.w, s.h, r.data(), wi, hi, CV_INTER_AREA)) return C.err = "crop mode: resize not ported", false;
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) std::memcpy(&img[((size_t)y * W + x) * 3], &r[((size_t)std::min(std::max(y - pad, 0), hi - 1) * wi + std::min(std::max(x - pad, 0), wi - 1)) * 3], 3);
        std::vector<std::unique_ptr<Line>> pool;
        std::vector<Line*> ls;
        DetStats st;
        if (!detect_lines(C, img.data(), W, H, pool, ls, st)) return false;
        bool line = false;
        for (const Line* l : ls) {
            line = line || (l->score >= 0.9 && (double)(std::min<i64>(l->x1, pad + wi) - std::max<i64>(l->x0, pad)) >= 0.8 * hi &&
                            (double)(std::min<i64>(l->y1, pad + hi) - std::max<i64>(l->y0, pad)) >= 0.5 * hi);
            yes = yes || ((double)(std::min<i64>(l->x1, pad + wi) - std::max<i64>(l->x0, pad)) >= wide[k] * wi &&
                          (double)(std::min<i64>(l->y1, pad + hi) - std::max<i64>(l->y0, pad)) >= high * hi);
        }
        certain += line;
        yes = yes || (certain >= 2 && z >= -3);
    }
    if (!yes) out.lines.clear(), out.angle = 0;
    return true;
}

// OneOCR._run_crop: the image is one text line already cut out; read as the line stage reads a line crop
static bool run_crop(Core& C, const u8* rgb, int w, int h, PageOut& out) {
    out = PageOut();
    NEng* E = eng_get(C.eng);
    if (!E) return C.err = "no native engine", false;
    bool taken;
    if (C.mode.lexicon) return crop_lexicon(C, *E, rgb, w, h, out);
    NLine L;
    if (!crop_line(C, rgb, w, h, L)) return false;
    if (n_classify(*E, L) < 0) return C.err = "crop mode: classifier failed", false;
    int script = L.script;
    if (script <= 0) {  // NonText / Unknown: one line, no page: the classifier's own best script
        int zeros[K_SCRIPTS] = {0};
        script = fallback_script(L.sc.data(), zeros);
    }
    Item it;
    OutLine o;
    int k = crop_read(C, *E, L, script, L.flip <= (float)C.M.flip, it, o);
    if (k < 0) return false;
    if (C.mode.judged()) out.seen = crop_seen(rgb, w, h), out.seen->text = text_odds(L), out.seen->rej = L.has_mean ? L.mean : -1;
    if (k == 2) {
        out.fallback = 1;  // (read by the Python code)
        return true;
    }
    if (k == 0) {
        if (!crop_fallback(C, rgb, w, h, 0.0, out, taken)) return false;
        if (!taken) out = PageOut();
        return true;
    }
    if (C.mode.crop_fallback > 0) {
        double conf = line_confidence(it);
        if (conf < C.mode.crop_fallback) {
            if (!crop_fallback(C, rgb, w, h, conf, out, taken)) return false;
            if (taken) return true;
        }
    }
    out.angle = page_angle({L.angle});
    out.lines.push_back(o);
    return true;
}

// Crop mode's crop_min_conf: the lines whose words are less certain than that on average are left out. Crop mode takes every
// picture for text, so on one without any it answers with a letter or two it hardly believes itself
// (research/program4/keepconf.py).
static void drop_unsure(double least, PageOut& out) {
    out.lines.erase(std::remove_if(out.lines.begin(), out.lines.end(), [least](const OutLine& o) {
        double sum = 0;
        for (const OutWord& w : o.words) sum += w.conf;
        return o.words.empty() || !(sum / (double)o.words.size() >= least);
    }), out.lines.end());
    if (out.lines.empty()) out.angle = 0;
}

// The image read in the handle's mode (OneOCR.run): crop mode, else size fix, else the page (accents inside)
static bool run_modes(Core& C, const u8* rgb, int W, int H, PageOut& out) {
    if (C.mode.crop) {
        if (!run_crop(C, rgb, W, H, out)) return false;
        if (C.mode.judged() && !out.fallback && !crop_checked(C, out)) return false;
        if (C.mode.crop_min_conf > 0 && !out.fallback) drop_unsure(C.mode.crop_min_conf, out);
        return true;
    }
    if (!C.mode.size_fix.empty()) return run_sized(C, rgb, W, H, out);
    return run_page(C, rgb, W, H, true, out);
}

// One mode setting (the environment variable's value syntax); false: an unknown name or a bad value (C.err)
static bool set_mode(Core& C, const std::string& name, const std::string& value) {
    if (name == "best" || name == "ONEOCR_BEST") {  // everything that reads better
        for (const char* m : {"accents", "lexicon", "smalltext", "sizefix"})
            if (!set_mode(C, m, value != "0" ? "1" : "0")) return false;
    } else if (name == "accents" || name == "ONEOCR_ACCENTS") {
        C.mode.accents = value != "0";
    } else if (name == "lexicon" || name == "ONEOCR_LEXICON") {
        C.mode.lexicon = value != "0";
        if (C.mode.lexicon && !lex_send(C)) return C.mode.lexicon = false;
    } else if (name == "smalltext" || name == "ONEOCR_SMALLTEXT") {
        C.mode.small_text = value != "0";
    } else if (name == "crop" || name == "ONEOCR_CROP") {
        C.mode.crop = value != "0";
    } else if (name == "crop_fallback" || name == "ONEOCR_CROP_FALLBACK") {
        char* end = nullptr;
        double v = std::strtod(value.c_str(), &end);
        while (end && (*end == ' ' || *end == '\t' || *end == '\n' || *end == '\r')) end++;
        if (value.empty() || !end || *end) return C.err = "ONEOCR_CROP_FALLBACK=" + value + ": not a number", false;
        C.mode.crop_fallback = v;
    } else if (name == "crop_check" || name == "ONEOCR_CROP_CHECK") {
        C.mode.crop_check = value != "0";
    } else if (name == "crop_min_conf" || name == "ONEOCR_CROP_MIN_CONF") {
        char* end = nullptr;
        const double v = std::strtod(value.c_str(), &end);
        if (value.empty() || !end || *end || !(v >= 0 && v <= 1)) return C.err = "ONEOCR_CROP_MIN_CONF=" + value + ": expected a number from 0 to 1", false;
        C.mode.crop_min_conf = v;
    } else if (name == "sizefix" || name == "size_fix" || name == "ONEOCR_SIZEFIX") {
        if (!parse_size_fix(value, C.mode.size_fix))
            return C.err = "ONEOCR_SIZEFIX=" + value + ": expected 0, 1, asis, scaleN or padN", false;
    } else if (name == "webgpu" || name == "ONEOCR_WEBGPU") {
        // (port M4; runtime choice, not a mode of the output) model roles run with ONNX Runtime's WebGPU EP: "0",
        // "all", or a comma list of det, cls, rec, rej, conf, lay. Process-wide; applies to the sessions made after
        // it (each is made on the first run that needs it), so set it before the first run.
        int m = 0;
        static const char* const kNames[] = {"det", "cls", "rec", "rej", "conf", "lay"};
        if (value == "all" || value == "1") {
            m = (1 << kRoleCount) - 1;
        } else if (value != "0" && !value.empty()) {
            size_t a = 0;
            while (a <= value.size()) {
                size_t b = value.find(',', a);
                if (b == std::string::npos) b = value.size();
                std::string w = value.substr(a, b - a);
                int r = -1;
                for (int k = 0; k < kRoleCount; k++)
                    if (w == kNames[k]) r = k;
                if (r < 0) return C.err = "ONEOCR_WEBGPU=" + value + ": expected 0, all or det,cls,rec,rej,conf,lay", false;
                m |= 1 << r;
                a = b + 1;
            }
        }
#ifdef ONEOCR_WEBGPU
        g_webgpu = m;
#else
        if (m) return C.err = "ONEOCR_WEBGPU: this build has no WebGPU (the WebAssembly + WebGPU build has)", false;
#endif
    } else {
        return C.err = "unknown mode " + name, false;
    }
    return true;
}
