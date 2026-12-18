// OneOCR desktop setup. Build with build.cmd in a Visual Studio developer prompt.
#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0A00
#define NOMINMAX
#include "install.hpp"
#include <commdlg.h>
#include <shellapi.h>
#include <gdiplus.h>
#include <thread>

namespace setup {
using namespace Gdiplus;
constexpr int CW = 584, CH = 478;
constexpr UINT Step = WM_APP + 1, Completed = WM_APP + 2;
constexpr int Primary = 101, Secondary = 102, Language = 103, Drop = 104;
enum class Page { Start, Busy, Ready, Result, Failed };
enum class Task { Install, Check, Image };

struct Outcome {
    bool ok = false;
    Error error = Error::Other;
    Text text;
};

Path home() {
    Text buf(32768, L'\0');
    DWORD n = GetModuleFileNameW(nullptr, buf.data(), DWORD(buf.size()));
    require(n && n < buf.size(), Error::Package);
    return Path(buf.substr(0, n)).parent_path();
}
Outcome perform(Task task, const Path& input, const Progress& report) {
    Outcome o;
    try {
        auto root = home();
        if (task == Task::Install) install(root, input, report);
        else if (task == Task::Check) smoke(root, root / L"model");
        else o.text = recognize(root, root / L"model", input, false);
        o.ok = true;
    } catch (Error e) { o.error = e; }
      catch (const fs::filesystem_error&) { o.error = Error::Write; }
      catch (...) { o.error = Error::Other; }
    return o;
}

bool vi = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_VIETNAMESE;
const wchar_t* tr(const wchar_t* en, const wchar_t* vn) { return vi ? vn : en; }
const wchar_t* message(Error e) {
    switch (e) {
    case Error::Input: return tr(L"Choose one readable .onemodel file from Windows Snipping Tool.",
        L"Hãy chọn một tệp .onemodel đọc được từ Windows Snipping Tool.");
    case Error::Format: return tr(L"This file is incomplete or unsupported. Select the original oneocr.onemodel file.",
        L"Tệp bị thiếu dữ liệu hoặc sai định dạng. Hãy chọn tệp oneocr.onemodel gốc.");
    case Error::Crypto: return tr(L"Windows could not decode this model. Check the original file and try again.",
        L"Windows không giải mã được model này. Hãy kiểm tra tệp gốc rồi thử lại.");
    case Error::Write: return tr(L"Unzip the full package into a writable folder with at least 100 MB free, then retry.",
        L"Hãy giải nén toàn bộ gói vào thư mục có quyền ghi và còn trống ít nhất 100 MB.");
    case Error::Verify: return tr(L"The saved files failed verification. Check your disk and try again.",
        L"Dữ liệu ghi ra không khớp. Hãy kiểm tra ổ đĩa rồi thử lại.");
    case Error::Existing: return tr(L"Your model folder was kept intact. Rename it or unpack the ZIP in a new folder to set up another model.",
        L"Thư mục model hiện có được giữ nguyên. Đổi tên thư mục đó hoặc giải nén ZIP vào nơi khác để cài model mới.");
    case Error::Package: return tr(L"Unzip the entire Windows download. Keep Setup next to bin and selftest.",
        L"Hãy giải nén toàn bộ gói Windows. Đặt Setup cạnh hai thư mục bin và selftest.");
    case Error::Smoke: return tr(L"OCR could not read the sample correctly. Check the model and unpack the full Windows ZIP.",
        L"OCR không đọc đúng ảnh mẫu. Hãy kiểm tra model và giải nén đầy đủ gói Windows.");
    case Error::Image: return tr(L"Could not read this image. Try a different PNG or JPEG file.",
        L"Không đọc được ảnh này. Hãy thử một ảnh PNG hoặc JPEG khác.");
    default: return tr(L"Setup could not finish. Close other applications and try again.",
        L"Không thể hoàn tất. Hãy đóng bớt ứng dụng rồi thử lại.");
    }
}

constexpr DWORD ink = 0xff162344, muted = 0xff52627b, blue = 0xff3059d9;
constexpr DWORD green = 0xff087957, red = 0xffb4352b, white = 0xffffffff;
struct Canvas {
    Graphics g;
    Canvas(HDC dc, float scale) : g(dc) {
        g.SetPageUnit(UnitPixel);
        g.ScaleTransform(scale, scale);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    }
    void box(float x, float y, float w, float h, float r, DWORD fill, DWORD edge = 0, bool dashed = false) {
        GraphicsPath path;
        float d = r * 2;
        path.AddArc(x,y,d,d,180,90);
        path.AddArc(x+w-d,y,d,d,270,90);
        path.AddArc(x+w-d,y+h-d,d,d,0,90);
        path.AddArc(x,y+h-d,d,d,90,90);
        path.CloseFigure();
        SolidBrush b(fill);
        g.FillPath(&b,&path);
        if (edge) {
            Pen pen(edge, dashed ? 1.5f : 1.f);
            if (dashed) pen.SetDashStyle(DashStyleDash);
            g.DrawPath(&pen,&path);
        }
    }
    void label(const Text& text, float x, float y, float w, float h, float size, DWORD color,
               bool strong = false, bool centered = false, bool wrap = false) {
        Font font(strong ? L"Segoe UI Semibold" : L"Segoe UI", size, FontStyleRegular, UnitPixel);
        StringFormat fmt;
        fmt.SetAlignment(centered ? StringAlignmentCenter : StringAlignmentNear);
        fmt.SetLineAlignment(StringAlignmentCenter);
        if (!wrap) fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        fmt.SetTrimming(StringTrimmingEllipsisCharacter);
        SolidBrush b(color);
        g.DrawString(text.c_str(), -1, &font, RectF(x,y,w,h), &fmt, &b);
    }
    void line(float x, float y, float xx, float yy, DWORD color, float weight = 2) {
        Pen p(color, weight);
        p.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
        g.DrawLine(&p,x,y,xx,yy);
    }
    void mark(float x,float y) {
        box(x,y,34,34,9,blue);
        for (int i : {-1,1}) for(int j : {-1,1}) {
            float a=x+17+i*9, b=y+17+j*9;
            line(a,b,a-5*i,b,white); line(a,b,a,b-5*j,white);
        }
        line(x+10,y+17,x+24,y+17,white,2.5f);
    }
};

struct Window {
    HWND hwnd{}, primary{}, secondary{}, language{}, area{}, edit{};
    HFONT font{};
    float scale = 1;
    Page page = Page::Start;
    Task task = Task::Install;
    Outcome last;
    int progress = 0;
    Text filename;
    std::thread job;
    bool busy() const { return page == Page::Busy; }
    bool existing() const { return page == Page::Failed && (task == Task::Check || last.error == Error::Existing); }
    int px(int n) const { return int(n*scale + .5f); }
    ~Window() { if (job.joinable()) job.join(); if (font) DeleteObject(font); }

    HWND button(int id) {
        return CreateWindowExW(0, L"BUTTON", L"", WS_CHILD|WS_TABSTOP|BS_OWNERDRAW, 0,0,0,0,
                               hwnd, (HMENU)INT_PTR(id), nullptr, nullptr);
    }
    void init() {
        scale = GetDpiForWindow(hwnd) / 96.f;
        primary = button(Primary);
        secondary = button(Secondary);
        language = button(Language);
        area = button(Drop);
        edit = CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_TABSTOP|WS_VSCROLL|ES_MULTILINE|ES_AUTOVSCROLL|ES_READONLY,
                               0,0,0,0,hwnd,nullptr,nullptr,nullptr);
        DragAcceptFiles(hwnd,TRUE);
        refresh();
    }
    void place(HWND control, int x,int y,int w,int h, bool show, const wchar_t* text = nullptr) {
        if (text) SetWindowTextW(control,text);
        MoveWindow(control,px(x),px(y),px(w),px(h),TRUE);
        ShowWindow(control, show ? SW_SHOWNA : SW_HIDE);
        InvalidateRect(control,nullptr,TRUE);
    }
    void refresh() {
        const bool result = page == Page::Result, ready = page == Page::Ready;
        bool back = page == Page::Failed && task == Task::Image;
        const auto pick = tr(L"Choose model file",L"Chọn tệp model");
        const auto image = tr(L"Try an image",L"Đọc thử ảnh");
        const auto folder = tr(L"Open model folder",L"Mở thư mục model");
        const auto main = ready || back ? image : result ? tr(L"Copy text",L"Sao chép") :
            existing() ? tr(L"Check again",L"Kiểm tra lại") : pick;
        place(language,448,24,102,32,true,vi ? L"English" : L"Tiếng Việt");
        place(area,34,158,516,158,page == Page::Start,tr(L"Drop oneocr.onemodel here", L"Thả oneocr.onemodel vào đây"));
        place(primary,330,342,220,46,!busy(),main);
        EnableWindow(primary, !result || !last.text.empty());
        place(secondary,34,342,210,46,ready || result || existing() || back, result ? image :
              existing() ? tr(L"Open package",L"Mở thư mục gói") : folder);
        if (font) DeleteObject(font);
        font = CreateFontW(-px(15),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        SendMessageW(edit,WM_SETFONT,WPARAM(font),TRUE);
        place(edit,47,170,490,134,result);
        InvalidateRect(hwnd,nullptr,TRUE);
    }

    void paint(HDC dc) {
        Canvas c(dc,scale);
        c.g.Clear(Color(white));
        c.mark(34,23);
        c.label(L"OneOCR",80,20,100,38,22,ink,true);
        c.line(183,32,183,48,0xffcfd7e6,1);
        c.label(tr(L"Model setup",L"Cài đặt model"),197,22,200,34,14,muted,true);
        const bool start=page==Page::Start, success=page==Page::Ready, result=page==Page::Result;
        const bool image = task==Task::Image;
        const auto title = start ? tr(L"Add your OCR model",L"Thêm model OCR") :
            success ? tr(L"OneOCR is ready",L"OneOCR đã sẵn sàng") :
            result ? tr(L"Recognized text", L"Văn bản nhận dạng") :
            busy() ? (image ? tr(L"Reading your image",L"Đang đọc ảnh") :
                      task == Task::Check ? tr(L"Checking your model",L"Đang kiểm tra model") :
                      tr(L"Preparing your model", L"Đang chuẩn bị model")) :
            (image ? tr(L"Couldn’t read the image",L"Không đọc được ảnh") :
                     tr(L"Setup could not finish",L"Chưa thể hoàn tất cài đặt"));
        c.label(title,33,76,520,43,28,ink,true);
        Text sub = start ? tr(L"Select your original file from Windows Snipping Tool.",L"Chọn tệp gốc của bạn từ Windows Snipping Tool.") :
            success ? tr(L"Your local model passed the OCR test.",L"Model trên máy đã vượt qua bài kiểm tra OCR.") :
            result || busy() ? filename : tr(L"No existing model files were changed.",L"Các tệp model có sẵn vẫn được giữ nguyên.");
        c.label(sub,34,118,516,27,15,muted);
        if (start) {
            c.label(tr(L"Output folder",L"Thư mục đầu ra"),34,342,245,21,13,muted);
            c.label(L".\\model",34,364,245,24,15,ink,true);
        } else if (busy()) {
            c.box(34,158,516,158,14,0xfff3f6ff);
            auto action = image ? tr(L"Recognizing text…",L"Đang nhận dạng chữ…") :
                progress>=90 ? tr(L"Testing OCR on a sample image…",L"Đang thử OCR trên ảnh mẫu…") :
                progress>=15 ? tr(L"Extracting and verifying files…",L"Đang giải mã và kiểm tra tệp…") :
                tr(L"Reading the original file…",L"Đang đọc tệp gốc…");
            c.label(action,62,192,460,42,17,ink,true);
            c.box(62,248,460,8,4,0xffdce4fa);
            c.box(62,248,float((std::max)(10,progress*460/100)),8,4,blue);
            c.label(tr(L"Keep this window open until the check finishes.",L"Hãy giữ cửa sổ mở đến khi kiểm tra xong."),34,342,518,46,14,muted);
        } else if (result) {
            c.box(34,158,516,158,12,white,0xffc9d2e4);
        } else {
            const auto accent = success ? green : red;
            c.box(34,158,516,158,14,success ? 0xffedfaf5 : 0xfffff5f2);
            c.box(56,182,40,40,20,accent);
            if (success) {
                c.line(67,202,73,208,white,3);
                c.line(73,208,85,195,white,3);
            } else c.label(L"!",56,180,40,41,24,white,true,true);
            c.label(success ? tr(L"Sample text recognized", L"Đã đọc đúng ảnh mẫu") :
                    tr(L"Check your files",L"Kiểm tra lại tệp"),112,180,417,40,17,accent,true);
            c.label(success ? Text(L"“Small single line 42”\n") +
                    tr(L"Your model is in the model folder next to Setup.",L"Thư mục model nằm cạnh ứng dụng Setup.") :
                    message(last.error),112,216,410,83,15,ink,false,false,true);
        }
        c.line(34,414,550,414,0xffe5eaf4,1);
        c.box(36,441,13,10,2,muted);
        Pen p(muted,1.7f);
        c.g.DrawArc(&p,38.f,435.f,9.f,12.f,180.f,180.f);
        c.label(tr(L"Offline  ·  Your files stay on this device", L"Ngoại tuyến  ·  Tệp chỉ được xử lý trên máy này"),
                61,425,450,36,13,muted);
        c.label(L"1.0.0",505,425,45,36,13,muted,false,true);
    }

    void drawButton(const DRAWITEMSTRUCT& d) {
        Canvas c(d.hDC,scale);
        c.g.Clear(Color(white));
        float w=d.rcItem.right/scale,h=d.rcItem.bottom/scale;
        wchar_t name[160]={};
        GetWindowTextW(d.hwndItem,name,160);
        bool down=d.itemState&ODS_SELECTED, focus=d.itemState&ODS_FOCUS;
        bool main=d.CtlID==Primary, drop=d.CtlID==Drop;
        if (drop) {
            c.box(1,1,w-2,h-2,15,down ? 0xffe1e9ff : 0xfff4f7ff,0xff92abef,true);
            float x=w/2;
            c.box(x-22,22,44,44,12,0xffe2eaff);
            c.line(x,52,x,35,blue,2.4f); c.line(x,35,x-7,42,blue,2.4f); c.line(x,35,x+7,42,blue,2.4f);
            c.line(x-10,50,x-10,55,blue); c.line(x+10,50,x+10,55,blue); c.line(x-10,55,x+10,55,blue);
            c.label(name,8,73,w-16,32,18,ink,true,true);
            c.label(tr(L"or click here to browse", L"hoặc nhấn vào đây để chọn tệp"),8,105,w-16,26,14,muted,false,true);
        } else {
            DWORD fill = main ? (d.itemState&ODS_DISABLED ? 0xff91a5d0 : down ? 0xff183db9 : blue)
                              : (down ? 0xffe5ebfa : white);
            c.box(1,1,w-2,h-2,9,fill,main ? 0 : 0xffd6deed);
            c.label(name,1,0,w-2,h,d.CtlID==Language ? 13.f : 15.f,main ? white : ink,true,true);
        }
        if (focus && !(d.itemState&ODS_NOFOCUSRECT)) c.box(4,4,w-8,h-8,6,0,main ? white : blue,true);
    }

    void run(Task t, Path p = {}) {
        if (busy()) return;
        task = t;
        filename = t==Task::Check ? L".\\model" : p.filename().wstring();
        page = Page::Busy;
        progress = t==Task::Check ? 90 : t==Task::Image ? 50 : 1;
        refresh();
        try {
            job = std::thread([this,t,p]{
                last=perform(t,p,[this](int n){ PostMessageW(hwnd,Step,n,0); });
                PostMessageW(hwnd,Completed,0,0);
            });
        } catch (...) {
            last=Outcome{};
            page=Page::Failed;
            refresh();
        }
    }
    void finish() {
        if (!job.joinable()) return;
        job.join();
        page=!last.ok ? Page::Failed : task == Task::Image ? Page::Result : Page::Ready;
        if (page==Page::Result) {
            Text s;
            for (auto ch : last.text) { if (ch == '\n') s += '\r'; s += ch; }
            SetWindowTextW(edit, s.empty() ? tr(L"No text found.",L"Không tìm thấy chữ.") : s.c_str());
        }
        refresh();
        SetFocus(primary);
    }
    bool acceptsImage() const {
        return page==Page::Ready || page==Page::Result || (page==Page::Failed && task==Task::Image);
    }
    void choose() {
        if (busy()) return;
        if (existing()) { run(Task::Check); return; }
        bool img=acceptsImage();
        wchar_t file[32768]{};
        OPENFILENAMEW of{};
        of.lStructSize=sizeof(of); of.hwndOwner=hwnd; of.lpstrFile=file; of.nMaxFile=32768;
        of.lpstrTitle=img ? tr(L"Choose an image",L"Chọn ảnh") : tr(L"Choose oneocr.onemodel",L"Chọn oneocr.onemodel");
        of.lpstrFilter=img ? L"Images\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tga;*.ppm\0\0" :
            L"OneOCR (*.onemodel)\0*.onemodel\0\0";
        of.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER|OFN_DONTADDTORECENT;
        if (GetOpenFileNameW(&of)) run(img ? Task::Image : Task::Install,file);
    }
    void dropFile(HDROP drop) {
        wchar_t file[32768]{};
        if (DragQueryFileW(drop,0xffffffff,nullptr,0)==1) DragQueryFileW(drop,0,file,32768);
        DragFinish(drop);
        if (busy()) return;
        if (!*file || existing()) { MessageBeep(MB_ICONWARNING); return; }
        run(acceptsImage() ? Task::Image : Task::Install,file);
    }
    void command(int id) {
        if (id==Language) { vi=!vi; refresh(); return; }
        if (busy()) return;
        if (id==Secondary && page!=Page::Result) {
            auto p=home();
            if (!existing()) p/=L"model";
            ShellExecuteW(hwnd,L"open",p.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
        } else if (id==Primary && page==Page::Result) {
            SendMessageW(edit,EM_SETSEL,0,-1);
            SendMessageW(edit,WM_COPY,0,0);
            SetWindowTextW(primary,tr(L"Copied",L"Đã sao chép"));
        } else if (id==Primary || id==Drop || id==Secondary) choose();
    }
};

RECT frame(int dpi) {
    RECT r{0,0,MulDiv(CW,dpi,96),MulDiv(CH,dpi,96)};
    AdjustWindowRectExForDpi(&r,WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,FALSE,0,dpi);
    return {0,0,r.right-r.left,r.bottom-r.top};
}

LRESULT CALLBACK proc(HWND hwnd, UINT u, WPARAM w, LPARAM l) {
    Window* a = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if (u==WM_NCCREATE) {
        a=static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,LONG_PTR(a));
        a->hwnd=hwnd;
    }
    if (!a) return DefWindowProcW(hwnd,u,w,l);
    switch (u) {
    case WM_CREATE: a->init(); return 0;
    case WM_DPICHANGED: {
        a->scale=HIWORD(w)/96.f;
        RECT r=frame(HIWORD(w));
        auto p=reinterpret_cast<RECT*>(l);
        SetWindowPos(hwnd,nullptr,p->left,p->top,r.right,r.bottom,SWP_NOZORDER|SWP_NOACTIVATE);
        a->refresh();
        return 0;
    }
    case WM_CLOSE:
        if (a->busy()) { MessageBeep(MB_ICONINFORMATION); return 0; }
        break;
    case WM_DROPFILES: a->dropFile(reinterpret_cast<HDROP>(w)); return 0;
    case WM_DRAWITEM: a->drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(l)); return TRUE;
    case WM_COMMAND:
        if (HIWORD(w)==BN_CLICKED) a->command(LOWORD(w));
        return 0;
    case WM_CTLCOLORSTATIC:
        SetTextColor(HDC(w),RGB(22,35,68)); SetBkColor(HDC(w),RGB(255,255,255));
        return LRESULT(GetStockObject(WHITE_BRUSH));
    case Step: a->progress=int(w); InvalidateRect(hwnd,nullptr,FALSE); return 0;
    case Completed: a->finish(); return 0;
    case WM_ERASEBKGND: return TRUE;
    case WM_PRINTCLIENT: a->paint(HDC(w)); return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc=BeginPaint(hwnd,&ps);
        RECT r; GetClientRect(hwnd,&r);
        auto buf=CreateCompatibleDC(dc);
        auto bm=CreateCompatibleBitmap(dc,r.right,r.bottom);
        auto prev=SelectObject(buf,bm);
        a->paint(buf);
        BitBlt(dc,0,0,r.right,r.bottom,buf,0,0,SRCCOPY);
        SelectObject(buf,prev);
        DeleteObject(bm); DeleteDC(buf);
        EndPaint(hwnd,&ps);
        return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd,u,w,l);
}

HWND create(HINSTANCE instance, Window& window) {
    WNDCLASSW wc{};
    wc.lpfnWndProc=proc;
    wc.hInstance=instance;
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.lpszClassName=L"OneOCR.Setup";
    if (!RegisterClassW(&wc)) return nullptr;
    RECT r=frame(GetDpiForSystem()), desk{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&desk,0);
    return CreateWindowExW(0,wc.lpszClassName,L"OneOCR Setup",
        WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN,
        desk.left + (desk.right-desk.left-r.right)/2, desk.top + (desk.bottom-desk.top-r.bottom)/2,
        r.right,r.bottom,nullptr,nullptr,instance,&window);
}

int runApp(HINSTANCE instance, int show, int argc, wchar_t** argv) {
    if (argc>1 && !wcscmp(argv[1],L"--check")) return perform(Task::Check,{},[](int){}).ok ? 0 : 1;
    if (argc>1 && !wcscmp(argv[1],L"--install")) {
        if (argc!=3) return 2;
        auto r=perform(Task::Install,argv[2],[](int){});
        return r.ok ? 0 : 10+int(r.error);
    }
    Window a;
    HWND hwnd=create(instance,a);
    if (!hwnd) return 1;
    ShowWindow(hwnd,show);
    SetFocus(a.primary);
    if (argc==2) a.run(Task::Install,argv[1]);
    else if (GetFileAttributesW((home()/L"model").c_str())!=INVALID_FILE_ATTRIBUTES) a.run(Task::Check);
    MSG msg;
    while (GetMessageW(&msg,nullptr,0,0)>0) {
        if (msg.message==WM_KEYDOWN && msg.wParam==VK_ESCAPE) { SendMessageW(hwnd,WM_CLOSE,0,0); continue; }
        if (msg.message==WM_KEYDOWN && msg.wParam==VK_RETURN && msg.hwnd!=a.edit) {
            SendMessageW(msg.hwnd, BM_CLICK,0,0); continue;
        }
        if (!IsDialogMessageW(hwnd,&msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    return 0;
}
} // namespace setup

int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,PWSTR,int show) {
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    ULONG_PTR token=0;
    Gdiplus::GdiplusStartupInput settings;
    if (Gdiplus::GdiplusStartup(&token,&settings,nullptr)!=Gdiplus::Ok) return 1;
    int argc=0;
    auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    int code=1;
    try { code=setup::runApp(inst,show,argc,argv); } catch (...) { code=1; }
    if (SUCCEEDED(hr)) CoUninitialize();
    if (argv) LocalFree(argv);
    Gdiplus::GdiplusShutdown(token);
    return code;
}
