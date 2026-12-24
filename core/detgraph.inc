// The detector's graph, written so that ONNX Runtime wastes less time on it; the numbers are the same bit for bit
// (research/program3/README.md). Its 3 x 3 layers run near what the processor can do, a few others do not:
//   - the first layer (7 x 7, stride 2, 3 channels) is five times slower than its arithmetic: fed 2 x 2 pixels as 12
//     channels it is a 4 x 4 layer of stride 1, which takes the fast path;
//   - the pixels go in as floats that are normalised and turned into 8-bit numbers by three single layers: we make those
//     numbers while the page is resized, and never hold it as floats;
//   - the three enlargements by 2 take a slow general path: picking every row and column twice (Gather) does the same.
// The model file is changed in memory when it is loaded. A model that does not look as expected is left as it is.
struct DetGraph {
    bool on = false;
    float mean[3] = {0, 0, 0}, std[3] = {1, 1, 1}, scale = 1;
    int zp = 0;
    std::vector<std::string> up_y, up_x;  // the index inputs of the enlargements, from the smallest
};

struct PbField {  // a field of a protocol buffer message
    int tag = 0, wire = 0;
    uint64_t v = 0;
    std::string_view s, all;  // the content (wire type 2 or 5), the whole field
    bool next(std::string_view& m) {
        const char* p0 = m.data();
        size_t at = 0;
        uint64_t k;
        if (m.empty() || !varint(m, at, k)) return false;
        tag = (int)(k >> 3), wire = (int)(k & 7), v = 0;
        if (wire == 0) {
            if (!varint(m, at, v)) return false;
        } else {
            uint64_t n = wire == 1 ? 8 : 4;
            if (wire == 2 && !varint(m, at, n)) return false;
            if ((wire != 1 && wire != 2 && wire != 5) || n > m.size() - at) return false;
            s = m.substr(at, (size_t)n), at += (size_t)n;
        }
        all = std::string_view(p0, at);
        m.remove_prefix(at);
        return true;
    }
    static bool varint(std::string_view m, size_t& at, uint64_t& v) {
        v = 0;
        for (int b = 0; b < 64 && at < m.size(); b += 7) {
            const u8 c = (u8)m[at++];
            v |= (uint64_t)(c & 127) << b;
            if (c < 128) return true;
        }
        return false;
    }
};
static void pb_varint(std::string& o, uint64_t v) {
    for (; v > 127; v >>= 7) o += (char)(u8)(v | 128);
    o += (char)(u8)v;
}
static void pb_int(std::string& o, int tag, i64 v) { pb_varint(o, (uint64_t)tag << 3), pb_varint(o, (uint64_t)v); }
static void pb_str(std::string& o, int tag, std::string_view s) { pb_varint(o, (uint64_t)tag << 3 | 2), pb_varint(o, s.size()), o.append(s); }

struct PbNode {  // NodeProto
    std::string op, name, domain;
    std::vector<std::string> in, out;
    std::map<std::string, std::vector<i64>> ints;
    std::map<std::string, std::string> str;
    explicit PbNode(std::string_view m) {
        for (PbField f; f.next(m);) {
            if (f.tag == 1) in.emplace_back(f.s);
            if (f.tag == 2) out.emplace_back(f.s);
            if (f.tag == 3) name = f.s;
            if (f.tag == 4) op = f.s;
            if (f.tag == 7) domain = f.s;
            if (f.tag != 5) continue;
            std::string an, as;
            std::vector<i64> ai;
            std::string_view a = f.s;
            for (PbField g; g.next(a);) {
                if (g.tag == 1) an = g.s;
                if (g.tag == 4) as = g.s;
                if (g.tag == 3 || (g.tag == 8 && g.wire == 0)) ai.push_back((i64)g.v);
                if (g.tag == 8 && g.wire == 2) {
                    uint64_t v;
                    for (size_t at = 0; at < g.s.size() && PbField::varint(g.s, at, v);) ai.push_back((i64)v);
                }
            }
            ints[an] = ai, str[an] = as;
        }
    }
};
static std::string pb_node(const char* op, const std::string& name, const std::vector<std::string>& in, const std::vector<std::string>& out,
                           const std::vector<std::pair<const char*, std::vector<i64>>>& ints, const std::vector<std::pair<const char*, i64>>& one = {}) {
    std::string n;
    for (auto& s : in) pb_str(n, 1, s);
    for (auto& s : out) pb_str(n, 2, s);
    pb_str(n, 3, name), pb_str(n, 4, op);
    for (auto& a : ints) {
        std::string t;
        pb_str(t, 1, a.first);
        for (i64 v : a.second) pb_int(t, 8, v);
        pb_int(t, 20, 7), pb_str(n, 5, t);
    }
    for (auto& a : one) {
        std::string t;
        pb_str(t, 1, a.first), pb_int(t, 3, a.second), pb_int(t, 20, 2), pb_str(n, 5, t);
    }
    return n;
}
// A graph input: elem type and dims (0: any size)
static std::string pb_input(const std::string& name, int elem, const std::vector<int>& dims) {
    std::string sh, tt, ty, v;
    int k = 0;
    for (int d : dims) {
        std::string x;
        if (d) pb_int(x, 1, d);
        else pb_str(x, 2, name + "_" + std::to_string(k));
        pb_str(sh, 1, x), k++;
    }
    pb_int(tt, 1, elem), pb_str(tt, 2, sh), pb_str(ty, 1, tt), pb_str(v, 1, name), pb_str(v, 2, ty);
    return v;
}
struct PbTensor {  // TensorProto: raw data, or floats or one integer in its lists
    std::vector<i64> dims;
    int type = 0, num = -1;
    std::string_view raw;
    std::string list;
    explicit PbTensor(std::string_view m) {
        for (PbField f; f.next(m);) {
            if (f.tag == 1 && f.wire == 0) dims.push_back((i64)f.v);
            if (f.tag == 1 && f.wire == 2) {
                uint64_t v;
                for (size_t at = 0; at < f.s.size() && PbField::varint(f.s, at, v);) dims.push_back((i64)v);
            }
            if (f.tag == 2) type = (int)f.v;
            if (f.tag == 9) raw = f.s;
            if (f.tag == 4) list.append(f.s);
            if (f.tag == 5 && f.wire == 0) num = (int)f.v;
            if (f.tag == 5 && f.wire == 2 && f.s.size() && (u8)f.s[0] < 128) num = (u8)f.s[0];
        }
    }
    bool floats(float* o, size_t n) const {
        const std::string_view d = raw.empty() ? std::string_view(list) : raw;
        return type == 1 && d.size() == 4 * n && (std::memcpy(o, d.data(), 4 * n), true);
    }
};

// The changed model file, or "" (then G.on is false)
static std::string det_graph(const std::string& file, DetGraph& G) {
    G = DetGraph();
    std::string_view model(file), graph;
    std::string head, tail;
    bool seen = false;
    for (PbField f; f.next(model);) {
        if (f.tag == 7 && f.wire == 2) graph = f.s, seen = true;
        else (seen ? tail : head).append(f.all);
    }
    if (!seen || !model.empty()) return "";
    std::map<std::string, std::string_view> init;
    std::vector<PbNode> nodes;
    {
        std::string_view m = graph;
        for (PbField f; f.next(m);) {
            if (f.tag == 1) nodes.emplace_back(f.s);
            if (f.tag != 5) continue;
            std::string_view t = f.s;
            for (PbField g; g.next(t);)
                if (g.tag == 8) init[std::string(g.s)] = f.s;
        }
        if (!m.empty()) return "";
    }
    auto val = [&](const std::string& n, float* o, size_t k) { return init.count(n) && PbTensor(init[n]).floats(o, k); };
    // data - mean, / std, to 8 bits, the first layer
    std::map<std::string, int> uses;
    for (auto& n : nodes)
        for (auto& i : n.in) uses[i]++;
    int at[4] = {-1, -1, -1, -1};
    const char* ops[4] = {"Sub", "Div", "QuantizeLinear", "QLinearConv"};
    std::string cur = "data";
    for (int k = 0; k < 4; k++) {
        if (uses[cur] != 1) return "";
        for (size_t i = 0; i < nodes.size(); i++)
            if (nodes[i].op == ops[k] && !nodes[i].in.empty() && nodes[i].in[0] == cur) at[k] = (int)i;
        if (at[k] < 0 || nodes[(size_t)at[k]].out.size() != 1) return "";
        cur = nodes[(size_t)at[k]].out[0];
    }
    const PbNode &sub = nodes[(size_t)at[0]], &dv = nodes[(size_t)at[1]], &ql = nodes[(size_t)at[2]], &cv = nodes[(size_t)at[3]];
    typedef std::vector<i64> V;
    auto is = [](const PbNode& n, const char* a, const V& v) { return n.ints.count(a) && n.ints.at(a) == v; };
    if (sub.in.size() != 2 || dv.in.size() != 2 || ql.in.size() != 3 || cv.in.size() < 8 || !init.count(ql.in[2]) || !init.count(cv.in[3])) return "";
    if (!val(sub.in[1], G.mean, 3) || !val(dv.in[1], G.std, 3) || !val(ql.in[1], &G.scale, 1)) return "";
    const PbTensor z(init[ql.in[2]]), w(init[cv.in[3]]);
    const int zp = z.raw.size() == 1 ? (u8)z.raw[0] : z.raw.empty() ? z.num : -1;
    if (z.type != 2 || zp < 0 || zp > 255 || w.type != 3 || w.dims.size() != 4 || w.dims[1] != 3 || w.dims[2] != 7 || w.dims[3] != 7) return "";
    const size_t O = (size_t)w.dims[0];
    if (w.raw.size() != O * 147 || cv.in[1] != ql.in[1] || cv.in[2] != ql.in[2] || !is(cv, "kernel_shape", {7, 7}) || !is(cv, "strides", {2, 2}) ||
        !is(cv, "pads", {3, 3, 3, 3}) || !is(cv, "dilations", {1, 1}) || !is(cv, "group", {1}))
        return "";
    G.zp = zp;
    // its weights: rows and columns 2y - 4 .. 2y + 3 of the pixels (the first of them 0), pixel (dy, dx, c) of a 2 x 2 block
    // at channel 6 dy + 3 dx + c
    std::string w4(O * 192, '\0');
    for (size_t o = 0; o < O; o++)
        for (size_t c = 0; c < 3; c++)
            for (size_t y = 1; y < 8; y++)
                for (size_t x = 1; x < 8; x++)
                    w4[((o * 12 + (y % 2) * 6 + (x % 2) * 3 + c) * 4 + y / 2) * 4 + x / 2] = w.raw[((o * 3 + c) * 7 + y - 1) * 7 + x - 1];
    std::string wt;
    for (i64 d : {(i64)O, (i64)12, (i64)4, (i64)4}) pb_int(wt, 1, d);
    pb_int(wt, 2, 3), pb_str(wt, 8, cv.in[3]), pb_str(wt, 9, w4);
    if (uses[cv.in[3]] != 1) return "";
    // the enlargements
    std::vector<char> up(nodes.size(), 0);
    for (size_t i = 0; i < nodes.size(); i++) {
        const PbNode& n = nodes[i];
        float s[4];
        if (n.op != "Resize") continue;
        auto st = [&](const char* a) { return n.str.count(a) ? n.str.at(a) : std::string(); };
        if (n.in.size() != 3 || !n.in[1].empty() || !val(n.in[2], s, 4) || s[0] != 1 || s[1] != 1 || s[2] != 2 || s[3] != 2 || st("mode") != "nearest" ||
            st("nearest_mode") != "floor" || st("coordinate_transformation_mode") != "asymmetric")
            return "";
        up[i] = 1;
        G.up_y.push_back("up_y_" + n.out[0]), G.up_x.push_back("up_x_" + n.out[0]);
    }
    if (G.up_y.size() != 3) return "";
    std::string g;
    size_t i = 0;
    std::string_view m = graph;
    for (PbField f; f.next(m);) {
        if (f.tag == 13) continue;  // (shapes noted for the old layers)
        if (f.tag == 5 && f.s.data() == init[cv.in[3]].data()) {
            pb_str(g, 5, wt);
            continue;
        }
        if (f.tag == 11) {
            std::string_view t = f.s;
            bool data = false;
            for (PbField q; q.next(t);) data = data || (q.tag == 1 && q.s == "data");
            if (data) {
                pb_str(g, 11, pb_input("data", 2, {0, 12, 0, 0}));
                continue;
            }
        }
        if (f.tag == 1) {
            const size_t k = i++;
            const PbNode& n = nodes[k];
            if ((int)k == at[0] || (int)k == at[1] || (int)k == at[2]) continue;
            if ((int)k == at[3]) {
                std::vector<std::string> in = n.in;
                in[0] = "data";
                pb_str(g, 1, pb_node("QLinearConv", n.name, in, n.out, {{"kernel_shape", {4, 4}}, {"pads", {2, 2, 1, 1}}, {"strides", {1, 1}}, {"dilations", {1, 1}}}, {{"group", 1}}));
                continue;
            }
            if (up[k]) {
                const std::string& o = n.out[0];
                pb_str(g, 1, pb_node("Transpose", o + "_ta", {n.in[0]}, {o + "_a"}, {{"perm", {0, 2, 3, 1}}}));
                pb_str(g, 1, pb_node("Gather", o + "_gy", {o + "_a", "up_y_" + o}, {o + "_b"}, {}, {{"axis", 1}}));
                pb_str(g, 1, pb_node("Gather", o + "_gx", {o + "_b", "up_x_" + o}, {o + "_c"}, {}, {{"axis", 2}}));
                pb_str(g, 1, pb_node("Transpose", o + "_tc", {o + "_c"}, {o}, {{"perm", {0, 3, 1, 2}}}));
                continue;
            }
        }
        g.append(f.all);
    }
    for (size_t k = 0; k < 3; k++) pb_str(g, 11, pb_input(G.up_y[k], 7, {0})), pb_str(g, 11, pb_input(G.up_x[k], 7, {0}));
    pb_str(head, 7, g);
    head += tail;
    G.on = true;
    return head;
}

// Rows [y0, y0 + n) of the resized page as the 8-bit numbers the first layer sees, in blocks of 2 x 2 pixels (12 x H/2 x
// W/2 at q); y0 and n even. x: these rows of the planes R, G, B, a plane every `rows` rows. As ONNX Runtime's Sub, Div and
// QuantizeLinear.
static void det_quant(const DetGraph& G, const float* x, i64 rows, int y0, int n, int W, int H, u8* q) {
    const float lo = (float)(0 - G.zp), hi = (float)(255 - G.zp), magic = 12582912.f;  // (adding it rounds to the nearest, ties to even)
    std::vector<int> t((size_t)W);
    const size_t half = (size_t)(W / 2), plane = half * (size_t)(H / 2);
    for (int c = 0; c < 3; c++)
        for (int r = 0; r < n; r++) {
            const float* p = x + ((size_t)(c * rows) + r) * W;
            int* o = t.data();
            for (int i = 0; i < W; i++) {
                float v = (p[i] - G.mean[c]) / G.std[c] / G.scale;
                v = v < lo ? lo : v;
                v = v > hi ? hi : v;
                v += magic;
                std::memcpy(&o[i], &v, 4);
            }
            const int base = 0x4B400000 - G.zp;
            const int y = y0 + r;
            u8 *a = q + (size_t)((y & 1) * 6 + c) * plane + (size_t)(y / 2) * half, *b = a + 3 * plane;
            for (size_t i = 0; i < half; i++) a[i] = (u8)(o[2 * i] - base), b[i] = (u8)(o[2 * i + 1] - base);
        }
}
