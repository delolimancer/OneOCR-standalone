#pragma once
#include "model.hpp"
#include <objbase.h>

namespace setup {
struct Handle {
    HANDLE h = nullptr;
    Handle() = default;
    explicit Handle(HANDLE value) : h(value) {}
    Handle(const Handle&) = delete;
    void close() { if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h); h = nullptr; }
    ~Handle() { close(); }
};

inline void checkPackage(const Path& root) {
    for (const auto& f : {L"bin/oneocr_cli.exe", L"bin/onnxruntime.dll", L"selftest/images/en_small_line.png",
                          L"wordlists/lexicon.oolx", L"wordlists/wordseq.oolx"})
        require(fs::is_regular_file(root / f), Error::Package);
}

// Invoke the bundled CLI directly, with a fixed executable path and no command
// interpreter. Only its UTF-8 text result is returned to the desktop window.
inline Text recognize(const Path& root, const Path& model, const Path& image, bool test) {
    checkPackage(root);
    auto fail = test ? Error::Smoke : Error::Image;
    Path exe = root / L"bin/oneocr_cli.exe";
    auto arg = [](const Path& path) {
        require(path.native().find(L'"') == Text::npos, Error::Input);
        return L"\"" + path.native() + L"\"";
    };
    Text cmd = arg(exe) + (test ? L" --text " : L" --text --best ") + arg(model) + L" " + arg(image);
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    Handle reader, writer;
    require(CreatePipe(&reader.h, &writer.h, &sa, 0) != 0, fail);
    require(SetHandleInformation(reader.h, HANDLE_FLAG_INHERIT, 0) != 0, fail);
    Handle nul(CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_WRITE | FILE_SHARE_READ,
                            &sa, OPEN_EXISTING, 0, nullptr));
    require(nul.h != INVALID_HANDLE_VALUE, fail);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = si.hStdError = nul.h;
    si.hStdOutput = writer.h;
    PROCESS_INFORMATION pi{};
    require(CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                           root.c_str(), &si, &pi) != 0, Error::Package);
    Handle child(pi.hProcess), mainThread(pi.hThread);
    writer.close();
    auto start = GetTickCount64();
    std::string result;
    char buf[8192];
    for (;;) {
        DWORD available = 0;
        if (GetTickCount64() - start > 120000 || result.size() > 16 * 1024 * 1024) {
            TerminateProcess(child.h, 1);  // only this setup's own timed-out CLI instance
            WaitForSingleObject(child.h, 3000);
            throw fail;
        }
        bool exited = WaitForSingleObject(child.h, 0) == WAIT_OBJECT_0;
        if (PeekNamedPipe(reader.h, nullptr, 0, nullptr, &available, nullptr) && available) {
            DWORD count = 0;
            require(ReadFile(reader.h, buf, (std::min)(DWORD(sizeof(buf)), available), &count, nullptr) != 0, fail);
            result.append(buf, count);
        } else if (exited) break;
        else Sleep(12);
    }
    DWORD status;
    require(GetExitCodeProcess(child.h, &status) && status == 0, fail);
    while (!result.empty() && (result.back() == '\r' || result.back() == '\n')) result.pop_back();
    if (test) require(result == "Small single line 42", Error::Smoke);
    return wide(result);
}

inline void smoke(const Path& root, const Path& model) {
    recognize(root, model, root / L"selftest/images/en_small_line.png", true);
}

class Staging {
    Path parent;
    bool pending = false;
public:
    Path dir;
    explicit Staging(const Path& root) : parent(root) {
        GUID id;
        wchar_t tag[40];
        require(SUCCEEDED(CoCreateGuid(&id)) && StringFromGUID2(id, tag, 40), Error::Write);
        dir = root / (Text(L".oneocr-setup-") + tag);
        require(CreateDirectoryW(dir.c_str(), nullptr) != 0, Error::Write);
        pending = true;
    }
    Staging(const Staging&) = delete;
    void publish() {
        auto target = parent / L"model";
        for (int i = 0; i < 8; ++i) {
            if (MoveFileW(dir.c_str(), target.c_str())) { pending = false; return; }
            auto code = GetLastError();
            if (fs::exists(target)) throw Error::Existing;
            if (code != ERROR_SHARING_VIOLATION && code != ERROR_ACCESS_DENIED) break;
            Sleep(100);
        }
        throw Error::Write;
    }
    ~Staging() {
        // Only clean up the directory we created for this run.
        if (pending && dir.parent_path() == parent && dir.filename().native().find(L".oneocr-setup-{") == 0) {
            std::error_code ignored;
            fs::remove_all(dir, ignored);
        }
    }
};

inline void install(const Path& root, const Path& input, const Progress& progress) {
    checkPackage(root);
    require(!fs::exists(root / L"model"), Error::Existing);
    require(fs::is_regular_file(input), Error::Input);
    Staging tmp(root);
    extract(input, tmp.dir, progress);
    progress(90);
    smoke(root, tmp.dir);
    tmp.publish();
    progress(100);
}
}  // namespace setup
