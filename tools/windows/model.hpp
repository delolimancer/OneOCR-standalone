// Windows implementation of oneocr_extract.py. All input and output are local.
#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <array>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace setup {
namespace fs = std::filesystem;
using Path = fs::path;
using Bytes = std::vector<unsigned char>;
using Text = std::wstring;
using Progress = std::function<void(int)>;

enum class Error { Input, Format, Crypto, Write, Verify, Existing, Package, Smoke, Image, Other };
inline void require(bool ok, Error e = Error::Format) { if (!ok) throw e; }

inline Text wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), nullptr, 0);
    require(n > 0);
    Text result(n, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), result.data(), n);
    return result;
}

inline Bytes read(const Path& path, Error failure = Error::Input) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    const std::streamoff n = f.tellg();
    require(n > 0 && n <= (1LL << 30), failure);
    Bytes b(static_cast<size_t>(n));
    require(bool(f.seekg(0).read(reinterpret_cast<char*>(b.data()), n)), failure);
    return b;
}

struct View {
    const unsigned char* p;
    size_t n;
    View(const unsigned char* start, size_t count) : p(start), n(count) {}
    View(const Bytes& b) : p(b.data()), n(b.size()) {}
    View take(uint64_t k) {
        require(k <= n);
        View a(p, size_t(k));
        p += k;
        n -= k;
        return a;
    }
    uint64_t number() {
        uint64_t v;
        std::memcpy(&v, take(8).p, 8);  // both Windows targets are little-endian
        return v;
    }
    View blob() { return take(number()); }
    PUCHAR ptr() const { return const_cast<PUCHAR>(p); }
};

inline void crypto(NTSTATUS status) { require(status >= 0, Error::Crypto); }
struct Algorithm {
    BCRYPT_ALG_HANDLE h = nullptr;
    explicit Algorithm(LPCWSTR name) { crypto(BCryptOpenAlgorithmProvider(&h, name, nullptr, 0)); }
    Algorithm(const Algorithm&) = delete;
    ~Algorithm() { BCryptCloseAlgorithmProvider(h, 0); }
};
struct Key {
    BCRYPT_KEY_HANDLE h = nullptr;
    ~Key() { if (h) BCryptDestroyKey(h); }
};

struct Decoder {
    Algorithm hash{BCRYPT_SHA256_ALGORITHM}, aes{BCRYPT_AES_ALGORITHM};
    bool cfb = false;
    using Digest = std::array<unsigned char, 32>;
    Digest digest(View b) const {
        Digest d{};
        crypto(BCryptHash(hash.h, nullptr, 0, b.ptr(), ULONG(b.n), d.data(), ULONG(d.size())));
        return d;
    }
    std::string hex(View b) const {
        static constexpr char digits[] = "0123456789abcdef";
        std::string s;
        for (auto c : digest(b)) { s += digits[c >> 4]; s += digits[c & 15]; }
        return s;
    }
    void mode(bool legacy) {
        cfb = legacy;
        LPCWSTR value = cfb ? BCRYPT_CHAIN_MODE_CFB : BCRYPT_CHAIN_MODE_CBC;
        crypto(BCryptSetProperty(aes.h, BCRYPT_CHAINING_MODE,
            reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(value)), ULONG((wcslen(value) + 1) * sizeof(wchar_t)), 0));
    }

    // As in the Python reader, the index has a password, resource records
    // carry their own headers, and resource names omit the salt.
    enum class Kind { Index, Payload, Name };
    Bytes decode(View r, Kind kind) const {
        static constexpr char password[] = "kj)TGtrK>f]b[Piow.gU+nC@s" "\"\"\"\"\"\"" "4";
        static_assert(sizeof(password) == 33);
        const bool index = kind == Kind::Index;
        auto salt = r.take(kind == Kind::Name ? 0 : 16);
        auto header = r.take(index ? 0 : 16);
        Bytes seed;
        if (index) seed.assign(password, password + sizeof(password) - 1);
        else seed.assign(header.p, header.p + header.n);
        seed.insert(seed.end(), salt.p, salt.p + salt.n);
        auto material = digest(seed);
        Key key;
        crypto(BCryptGenerateSymmetricKey(aes.h, &key.h, nullptr, 0, material.data(), ULONG(material.size()), 0));
        SecureZeroMemory(material.data(), material.size());
        require(r.n > 0);
        if (cfb) {
            DWORD block = 16;
            crypto(BCryptSetProperty(key.h, BCRYPT_MESSAGE_BLOCK_LENGTH,
                reinterpret_cast<PUCHAR>(&block), sizeof(block), 0));
        }
        unsigned char iv[] = "Copyright @ OneO";
        const size_t count = cfb ? r.n : r.n / 16 * 16;
        require(count >= 8);
        Bytes plain(r.p, r.p + count);
        // CNG works in full blocks. Only consume the bytes present in the original CFB stream.
        plain.resize((count + 15) / 16 * 16);
        ULONG written = 0;
        crypto(BCryptDecrypt(key.h, plain.data(), ULONG(plain.size()), nullptr, iv, 16,
                             plain.data(), ULONG(plain.size()), &written, 0));
        require(written >= count);
        View body(plain.data(), count);
        View& sizes = index ? body : header;
        const auto length = sizes.number(), total = sizes.number();
        require(length <= (1ULL << 30) && total == length + 24 && body.number() == 0x252B081A4AULL);
        const auto payload = body.take(length);
        require(cfb ? body.n == 0 : body.n <= 16);
        return Bytes(payload.p, payload.p + payload.n);
    }
};

inline std::string quotedJSON(const std::string& value) {
    std::string out = "\"";
    for (unsigned char c : value) {
        require(c >= 32);
        if (c == '\\' || c == '"') out += '\\';
        out += char(c);
    }
    return out + "\"";
}
inline std::string resourceName(const std::string& original, size_t id) {
    std::string leaf = original.substr(original.find_last_of("\\/") + 1);
    require(!leaf.empty() && leaf.size() < 225 && leaf.find_first_of("<>:\"/\\|?*") == std::string::npos
            && leaf.back() != '.' && leaf.back() != ' ' && leaf.find('\0') == std::string::npos);
    wide(leaf);  // validate UTF-8
    if (leaf.find_last_of('.') == std::string::npos) leaf += ".bin";
    return (id < 10 ? "00" : id < 100 ? "0" : "") + std::to_string(id) + "_" + leaf;
}

// Write exclusively into a new staging directory. Check the bytes from disk,
// including config and manifest, before attempting to run the engine.
inline std::string store(const Decoder& d, const Path& file, const Bytes& data) {
    require(!data.empty());
    const auto wanted = d.hex(data);
    std::ofstream f(file, std::ios::binary);
    f.write(reinterpret_cast<const char*>(data.data()), data.size());
    f.close();
    require(bool(f), Error::Write);
    require(d.hex(read(file, Error::Verify)) == wanted, Error::Verify);
    return wanted;
}

inline void extract(const Path& input, const Path& out, const Progress& progress) {
    progress(5);
    auto data = read(input);
    View file(data);
    const auto encryptedIndex = file.blob();
    auto body = file.blob();
    require(!file.n && encryptedIndex.n <= 16 * 1024 * 1024);
    Decoder d;
    d.mode(false);
    Bytes decoded;
    try { decoded = d.decode(encryptedIndex, Decoder::Kind::Index); }
    catch (Error e) {
        if (e != Error::Format) throw;
        d.mode(true);
        decoded = d.decode(encryptedIndex, Decoder::Kind::Index);
    }
    View index(decoded);
    auto config = d.decode(index.blob(), Decoder::Kind::Payload);
    const auto count = index.number();
    require(count > 0 && count <= 4096);
    const auto sourceHash = d.hex(data);
    const auto configHash = store(d, out / L"config.pb", config);
    require(fs::create_directory(out / L"resources"), Error::Write);
    std::string manifest =
        "{\r\n  \"schema\": \"oneocr.extract.v1\",\r\n  \"cipher\": \"" + std::string(d.cfb ? "cfb" : "cbc") +
        "\",\r\n  \"sourceSha256\": \"" + sourceHash + "\",\r\n  \"configSha256\": \"" + configHash +
        "\",\r\n  \"resources\": [\r\n";
    std::set<std::string> seen;
    auto initial = body.n;
    for (size_t i = 0; i < count; ++i) {
        auto bytes = d.decode(index.blob(), Decoder::Kind::Name);
        std::string name(bytes.begin(), bytes.end());
        auto offset = index.number(), size = index.number();
        require(*index.take(1).p == 1 && seen.insert(name).second && offset == initial - body.n);
        auto filename = resourceName(name, i);
        auto payload = d.decode(body.take(size), Decoder::Kind::Payload);
        auto hash = store(d, out / L"resources" / wide(filename), payload);
        if (i) manifest += ",\r\n";
        manifest += "    {\r\n      \"id\": " + std::to_string(i) +
            ",\r\n      \"originalName\": " + quotedJSON(name) +
            ",\r\n      \"file\": " + quotedJSON(filename) +
            ",\r\n      \"size\": " + std::to_string(payload.size()) +
            ",\r\n      \"sha256\": \"" + hash + "\"\r\n    }";
        progress(15 + int((initial - body.n) * 68 / initial));
    }
    require(!body.n && !index.n);
    manifest += "\r\n  ]\r\n}";
    store(d, out / L"manifest.json", Bytes(manifest.begin(), manifest.end()));
    progress(85);
}
}  // namespace setup
