#define DESKGLADE_TEST
#include "../src/main.cpp"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

static void preview(Desktop& app, int w, int h, UINT dpi, const wchar_t* name) {
    app.resize(w,h,dpi);
    HDC screen=GetDC(nullptr), dc=CreateCompatibleDC(screen);
    HBITMAP bitmap=CreateCompatibleBitmap(screen,w,h);
    auto old=SelectObject(dc,bitmap);
    app.render(dc,w,h,false);
    SelectObject(dc,old);
    // Built-in GDI+ PNG encoder. Render only synthetic content for this fixture.
    const CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    { gp::Bitmap output(bitmap,nullptr); assert(output.Save(name,&png)==gp::Ok); }
    DeleteObject(bitmap); DeleteDC(dc); ReleaseDC(nullptr,screen);
}

static void drop(HWND window, const std::wstring& path) {
    size_t size=sizeof(DROPFILES)+(path.size()+2)*sizeof(wchar_t);
    HGLOBAL mem=GlobalAlloc(GHND,size);
    auto data=static_cast<DROPFILES*>(GlobalLock(mem));
    assert(data);
    data->pFiles=sizeof(DROPFILES); data->fWide=TRUE;
    memcpy(data+1,path.data(),path.size()*sizeof(wchar_t));
    GlobalUnlock(mem);
    SendMessageW(window,WM_DROPFILES,reinterpret_cast<WPARAM>(mem),0);
}

static void exercise(bool live) {
    Desktop app;
    assert(createWindow(app,GetModuleHandleW(nullptr)));
    auto style=GetWindowLongPtrW(app.hwnd,GWL_EXSTYLE);
    assert((style&WS_EX_TOOLWINDOW) && !(style&WS_EX_APPWINDOW));
    auto testDir=fs::current_path()/(L"fixture-"+std::to_wstring(GetCurrentProcessId()));
    assert(fs::create_directory(testDir));
    app.links.file=(testDir/L"links.txt").wstring();
    assert(app.links.read() && app.links.entries.empty());
    assert(!fs::exists(app.links.file));
    assert(!Links::valid(L"https://example.com"));
    assert(!Links::valid(L"relative.txt"));
    assert(!Links::valid(L"C:\\demo.txt\nC:\\hidden"));
    assert(Links::valid(L"\\\\server\\share\\document"));
    assert(Links::label(L"C:\\Tools\\My App.LNK")==L"My App");
    preview(app,1280,720,96,L"preview.png");
    assert(app.hit(app.dockX()+180,app.dockY()+25)==Add);
    assert(app.hit(app.dockX()+260,app.dockY()+25)==Back);
    assert(app.hit(30,30)==None);
    fs::path sample=testDir/L"项目计划 01.txt";
    fs::path folder=testDir/L"参考资料";
    fs::create_directory(folder);
    { std::ofstream out(sample); out<<"unmodified"; }
    drop(app.hwnd,sample.wstring());
    drop(app.hwnd,sample.wstring());
    drop(app.hwnd,folder.wstring());
    assert(app.links.entries.size()==2);
    Links copy; copy.file=app.links.file;
    assert(copy.read() && copy.entries==app.links.entries);
    assert(!copy.add((testDir/L"项目计划 01.TXT").wstring()));
    app.desktopNumber=2;
    preview(app,1440,900,144,L"populated.png");
    app.desktopNumber=0;
    assert(app.hit(65,65)==0);
    assert(app.hit(65,210)==1);
    assert(app.hit(int((app.dockX()+365)*1.5f),int((app.dockY()+26)*1.5f))==More);
    app.select(0);
    SendMessageW(app.hwnd,WM_KEYDOWN,VK_DOWN,0);
    assert(app.selected==1);
    SendMessageW(app.hwnd,WM_KEYDOWN,VK_DELETE,0);
    assert(copy.read() && copy.entries.size()==1 && copy.entries[0]==sample.wstring());
    app.select(0); app.removeLink();
    assert(copy.read() && copy.entries.empty());
    std::string content;
    { std::ifstream in(sample); in>>content; }
    assert(content=="unmodified" && fs::is_directory(folder));
    std::vector<std::wstring> items;
    for (int i=0;i<app.capacity()+1;++i) items.push_back(L"C:\\demo\\"+std::to_wstring(i));
    app.add(items);
    app.turn(1);
    assert(app.page==1 && app.hit(65,65)==app.capacity());
    app.removeLink();
    assert(app.page==0 && app.pages()==1);
    app.hasHotkey=true; app.hide(); app.hasHotkey=false;
    assert(!app.backdrop && app.icons.empty());
    GUID first={1234}, second={5678};
    Workspaces sampleViews;
    sampleViews.order={first,second};
    assert(sampleViews.number(second)==2 && sampleViews.number(GUID_NULL)==0);
    assert(Workspaces::saved(app.links.file)==GUID_NULL);
    assert(Workspaces::save(app.links.file,second));
    assert(Workspaces::saved(app.links.file)==second);
    assert(Workspaces::save(app.links.file,GUID_NULL));
    assert(Workspaces::saved(app.links.file)==GUID_NULL);
    if (live) {
        assert(app.views.query() && app.views.order.size()>=2);
        app.listening=app.views.listen();
        assert(app.listening);
        GUID original=app.views.current;
        GUID away=app.views.order[original==app.views.order[0]?1:0];
        app.links.entries.clear();
        app.hasHotkey=true;
        assert(!app.attach(GUID_NULL,true));
        assert(app.attach(away,true));
        assert(!IsWindowVisible(app.hwnd) && app.binding==away);
        app.hasTray=true;
        app.present(away);
        assert(IsWindowVisible(app.hwnd));
        app.present(original);
        assert(!IsWindowVisible(app.hwnd) && !app.parked);
        app.present(away);
        assert(IsWindowVisible(app.hwnd));
        SendMessageW(app.hwnd,WM_SYSCOMMAND,SC_MINIMIZE,0);
        assert(!IsWindowVisible(app.hwnd) && IsWindow(app.hwnd) && app.binding==away && app.parked);
        app.present(away);
        assert(!IsWindowVisible(app.hwnd));
        assert(app.attach(away,false));
        app.present(away);
        SendMessageW(app.hwnd,WM_CLOSE,0,0);
        assert(!IsWindowVisible(app.hwnd) && IsWindow(app.hwnd) && app.binding==away && app.parked);
        assert(app.attach(away,false));
        app.hasTray=false;
        assert(Workspaces::saved(app.links.file)==away);
        app.syncDesktop();
        assert(app.views.query() && app.views.current==original);
        assert(app.desktopNumber==app.views.number(away) && !IsWindowVisible(app.hwnd));
        app.beginSetup();
        assert(app.waitingForDesktop);
        app.key(VK_ESCAPE);
        assert(!app.waitingForDesktop && app.binding==away);
        app.detach();
        assert(!IsWindowVisible(app.hwnd) && Workspaces::saved(app.links.file)==GUID_NULL);
        app.hasHotkey=false;
        std::puts("PASS: tray-only taskbar state, minimize, close, restore, native workspace placement, persistence, detach");
    }
    fs::remove(Workspaces::settings(app.links.file));
    { std::ofstream out(app.links.file.c_str(),std::ios::binary); out.put(-1); }
    assert(!copy.read());
    DestroyWindow(app.hwnd);
    fs::remove(app.links.file); fs::remove(sample); fs::remove(folder); fs::remove(testDir);
}
int main(int argc, char** argv) {
    assert(SUCCEEDED(OleInitialize(nullptr)));
    gp::GdiplusStartupInput input;
    ULONG_PTR token=0;
    assert(gp::GdiplusStartup(&token,&input,nullptr)==gp::Ok);
    exercise(argc==2 && !strcmp(argv[1],"--live"));
    gp::GdiplusShutdown(token);
    OleUninitialize();
    std::puts("PASS: Unicode, duplicate drop, file safety, persistence, pagination, hit testing, hidden cache, invalid list");
}
