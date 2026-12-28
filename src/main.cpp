#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <objbase.h>
#include <shobjidl.h>
#include <shellapi.h>
#include "surface.h"
#include "virtual_desktop.h"

namespace {
constexpr wchar_t caption[] = L"DeskGlade";
constexpr wchar_t windowClass[] = L"DeskGlade.Shortcuts.Main";
constexpr UINT trayMessage = WM_APP+1, activateMessage = WM_APP+2, quitMessage = WM_APP+3;
enum Command { PickFile=1, PickFolder, Return, Exit, Launch, Remove, Show,
               NewDesktop, Unbind, CancelNew, DesktopBase=100 };
constexpr UINT_PTR setupTimeout=81, desktopChanged=82;
const UINT taskbarRestart = RegisterWindowMessageW(L"TaskbarCreated");

struct Desktop : Surface {
    NOTIFYICONDATAW tray{};
    bool hasTray=false, hasHotkey=false, modal=false;
    Workspaces views;
    GUID binding{},plainDesktop{};
    std::vector<GUID> previous;
    bool listening=false, parked=false;
    void warn(const wchar_t* message) {
        modal=true;
        MessageBoxW(hwnd,message,caption,MB_OK|MB_ICONINFORMATION);
        modal=false;
    }
    void refresh() { InvalidateRect(hwnd,nullptr,FALSE); }

    void cancelSetup() {
        KillTimer(hwnd,setupTimeout);
        previous.clear();
        waitingForDesktop=false;
        refresh();
    }
    void explain() {
        warn(L"用 Win + Ctrl + ← 或 → 切换系统桌面。\n按 Win + Tab 可以查看全部桌面。");
    }
    void notify(const std::wstring& message) {
        if (!hasTray) return;
        NOTIFYICONDATAW info{};
        info.cbSize=sizeof(info); info.hWnd=hwnd; info.uID=1;
        info.uFlags=NIF_INFO;
        lstrcpynW(info.szInfoTitle,caption,ARRAYSIZE(info.szInfoTitle));
        lstrcpynW(info.szInfo,message.c_str(),ARRAYSIZE(info.szInfo));
        Shell_NotifyIconW(NIM_MODIFY,&info);
    }
    void withdraw() {
        ShowWindow(hwnd,SW_HIDE);
        release();
        selected=hot=None;
    }
    // WS_EX_TOOLWINDOW keeps the surface out of the taskbar. Explorer doesn't
    // assign such windows a desktop ID, so show the surface only on its saved
    // desktop. Never steal focus from applications when a desktop becomes active.
    void present(const GUID& active) {
        if (parked || active!=binding) { withdraw(); return; }
        if (!IsWindowVisible(hwnd) || IsIconic(hwnd)) {
            fit();
            SetWindowPos(hwnd,HWND_BOTTOM,0,0,0,0,
                         SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW);
            refresh();
        }
    }
    bool attach(const GUID& id, bool persist) {
        if (id==GUID_NULL || !listening || !views.query() || !views.number(id)) return false;
        binding=id; desktopNumber=views.number(id);
        parked=false;
        cancelSetup();
        if (persist && !Workspaces::save(links.file,id))
            notify(L"这次绑定已生效，但无法保存到下次启动。");
        present(views.current);
        refresh();
        return true;
    }
    void detach() {
        cancelSetup();
        binding=GUID_NULL; desktopNumber=0;
        if (!Workspaces::save(links.file,GUID_NULL)) notify(L"无法清除上次保存的桌面绑定。");
        hide();
    }
    void beginSetup() {
        if (!listening || !views.query()) {
            warn(L"请先用 Win + Ctrl + D 新建系统桌面，再从托盘菜单选择要绑定的桌面。");
            return;
        }
        previous=views.order;
        waitingForDesktop=true;
        SetTimer(hwnd,setupTimeout,60000,nullptr);
        notify(L"一分钟内按 Win + Ctrl + D，DeskGlade 将移到新建的系统桌面。");
        refresh();
    }
    void syncDesktop() {
        if (!views.query()) {
            if (desktopNumber) withdraw();
            return;
        }
        if (waitingForDesktop && views.order.size()>previous.size() &&
            std::find(previous.begin(),previous.end(),views.current)==previous.end()) {
            GUID fresh=views.current;
            if (!attach(fresh,true)) {
                cancelSetup();
                notify(L"系统桌面已创建。请在托盘菜单里选择新桌面重新绑定。");
            }
            return;
        }
        if (binding==GUID_NULL) {
            if (IsWindowVisible(hwnd) && plainDesktop!=GUID_NULL && plainDesktop!=views.current)
                withdraw();
            return;
        }
        if (!views.number(binding)) {
            detach();
            notify(L"绑定的桌面已关闭，DeskGlade 已收起。");
            return;
        }
        desktopNumber=views.number(binding);
        present(views.current);
    }

    void fit() {
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
        SetWindowPos(hwnd,nullptr,work.left,work.top,work.right-work.left,work.bottom-work.top,
                     SWP_NOACTIVATE|SWP_NOZORDER);
    }
    void reveal() {
        if (modal) return;
        if (desktopNumber && (!views.query() || views.current!=binding)) {
            parked=false;
            notify(L"DeskGlade 在桌面 "+std::to_wstring(desktopNumber)+
                   L"。请按 Win + Ctrl + ← 或 → 切换，或按 Win + Tab 选择。");
            return;
        }
        parked=false;
        if (!desktopNumber) plainDesktop=views.query()?views.current:GUID_NULL;
        fit();
        ShowWindow(hwnd,SW_RESTORE);
        SetForegroundWindow(hwnd);
        refresh();
    }
    void hide() {
        if (modal) return;
        if (!hasTray && !hasHotkey) { DestroyWindow(hwnd); return; }
        parked=true;
        withdraw();
    }
    void toggle() {
        if (desktopNumber) { reveal(); return; }
        if (IsWindowVisible(hwnd) && GetForegroundWindow()==hwnd) hide(); else reveal();
    }
    void installTray() {
        tray.cbSize=sizeof(tray); tray.hWnd=hwnd; tray.uID=1;
        tray.uCallbackMessage=trayMessage; tray.hIcon=logo;
        tray.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;
        std::wstring tip=L"DeskGlade  ·  " + (hasHotkey ? keyName : std::wstring(L"单击打开"));
        lstrcpynW(tray.szTip,tip.c_str(),ARRAYSIZE(tray.szTip));
        hasTray = Shell_NotifyIconW(NIM_ADD,&tray)!=FALSE;
    }
    void start(int requested, bool hidden) {
        listening=views.listen();
        hasHotkey = RegisterHotKey(hwnd,1,MOD_ALT|MOD_NOREPEAT,'W')!=FALSE;
        if (!hasHotkey) {
            hasHotkey=RegisterHotKey(hwnd,1,MOD_ALT|MOD_CONTROL|MOD_NOREPEAT,'W')!=FALSE;
            keyName = hasHotkey ? L"Ctrl+Alt+W" : L"Esc";
        }
        installTray();
        GUID id=Workspaces::saved(links.file);
        if (requested>0) {
            if (!views.query() || requested>int(views.order.size())) {
                notify(L"目标桌面不存在，未改变绑定。");
                return;
            }
            id=views.order[requested-1];
        }
        if (id!=GUID_NULL) {
            if (attach(id,requested>0)) return;
            notify(L"找不到绑定的系统桌面。请用托盘菜单重新选择。");
            if (hasTray) return;
        }
        if (!hidden || !hasTray) reveal();
    }

    void commit(Links& changed, int focus) {
        if (!changed.save()) {
            warn(L"未能保存快捷方式列表，已保留上次的内容。请检查本地磁盘空间或写入权限。");
            return;
        }
        links.entries.swap(changed.entries);
        releaseIcons();
        selected=focus;
        page=focus>=0 ? focus/capacity() : std::min(page,pages()-1);
        hot=None;
        refresh();
    }
    void add(const std::vector<std::wstring>& paths) {
        if (paths.empty()) return;
        Links changed=links;
        for (const auto& path : paths) changed.add(path);
        if (changed.entries.size()!=links.entries.size())
            commit(changed,int(links.entries.size()));
        else {
            for (int i=0;i<int(links.entries.size());++i)
                if (!_wcsicmp(links.entries[i].c_str(),paths.front().c_str())) {
                    select(i); break;
                }
        }
    }
    void removeLink() {
        if (selected<0 || selected>=int(links.entries.size())) return;
        Links changed=links;
        changed.entries.erase(changed.entries.begin()+selected);
        commit(changed,None);
    }
    void select(int index) {
        if (index>=int(links.entries.size())) return;
        selected=index;
        if (index>=0 && page!=index/capacity()) {
            releaseIcons();
            page=index/capacity();
            hot=None;
        }
        refresh();
    }
    void turn(int delta) {
        int target=std::clamp(page+delta,0,pages()-1);
        if (target!=page) select(target*capacity());
    }
    void launch() {
        if (selected<0 || selected>=int(links.entries.size())) return;
        std::wstring path=links.entries[selected];
        SHELLEXECUTEINFOW exec{sizeof(exec)};
        exec.fMask=SEE_MASK_FLAG_NO_UI;
        exec.hwnd=hwnd; exec.lpFile=path.c_str(); exec.nShow=SW_SHOWNORMAL;
        if (!ShellExecuteExW(&exec)) warn(L"无法打开此项目。请检查原文件是否已移动，或是否有可用的打开方式。");
    }

    void pick(bool folder) {
        IFileOpenDialog* dialog=nullptr;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,
                                    IID_PPV_ARGS(&dialog)))) return;
        FILEOPENDIALOGOPTIONS opts{};
        dialog->GetOptions(&opts);
        dialog->SetOptions(opts | FOS_FORCEFILESYSTEM | FOS_ALLOWMULTISELECT |
                           FOS_NODEREFERENCELINKS | FOS_DONTADDTORECENT |
                           (folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
        dialog->SetTitle(folder?L"添加文件夹":L"添加文件或快捷方式");
        dialog->SetOkButtonLabel(L"添加");
        IShellItem* desktop=nullptr;
        if (SUCCEEDED(SHGetKnownFolderItem(FOLDERID_Desktop,KF_FLAG_DEFAULT,nullptr,IID_PPV_ARGS(&desktop)))) {
            dialog->SetDefaultFolder(desktop);
            desktop->Release();
        }
        modal=true;
        HRESULT result=dialog->Show(hwnd);
        modal=false;
        std::vector<std::wstring> paths;
        IShellItemArray* items=nullptr;
        if (SUCCEEDED(result) && SUCCEEDED(dialog->GetResults(&items))) {
            DWORD count=0; items->GetCount(&count);
            for (DWORD i=0;i<count;++i) {
                IShellItem* item=nullptr;
                if (FAILED(items->GetItemAt(i,&item))) continue;
                PWSTR path=nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))) {
                    paths.emplace_back(path); CoTaskMemFree(path);
                }
                item->Release();
            }
            items->Release();
        }
        dialog->Release();
        add(paths);
    }
    static std::vector<std::wstring> readDrop(HDROP drop) {
        std::vector<std::wstring> paths;
        if (!drop) return paths;
        UINT count=DragQueryFileW(drop,0xffffffff,nullptr,0);
        for (UINT i=0;i<count;++i) {
            UINT len=DragQueryFileW(drop,i,nullptr,0);
            if (!len || len>32767) continue;
            std::wstring s(len+1,L'\0');
            if (DragQueryFileW(drop,i,s.data(),len+1)==len) {
                s.resize(len); paths.push_back(std::move(s));
            }
        }
        return paths;
    }
    void paste() {
        if (!OpenClipboard(hwnd)) return;
        auto paths=readDrop(static_cast<HDROP>(GetClipboardData(CF_HDROP)));
        CloseClipboard();
        add(paths);
    }
    void menu(int source, POINT pos, bool fromTray=false) {
        if (modal) return;
        HMENU popup=CreatePopupMenu();
        auto option=[popup](int id,const wchar_t* name) { AppendMenuW(popup,MF_STRING,id,name); };
        if (fromTray) option(Show,L"打开 DeskGlade");
        else if (source>=0) {
            select(source);
            option(Launch,L"打开");
            option(Remove,L"移除快捷方式（保留原文件）");
        } else {
            option(PickFile,L"添加文件或快捷方式…");
            option(PickFolder,L"添加文件夹…");
            if (source!=Add) {
                AppendMenuW(popup,MF_SEPARATOR,0,nullptr);
                if (!desktopNumber) option(Return,L"返回原桌面\tEsc");
            }
        }
        std::vector<GUID> targets;
        if (fromTray || (source<0 && source!=Add)) {
            if (views.query()) {
                targets=views.order;
                AppendMenuW(popup,MF_SEPARATOR,0,nullptr);
                option(waitingForDesktop?CancelNew:NewDesktop,
                       waitingForDesktop?L"取消新建":L"移到新建的系统桌面…");
                HMENU list=CreatePopupMenu();
                for (int n=0;n<int(targets.size());++n) {
                    std::wstring title=L"桌面 "+std::to_wstring(n+1);
                    if (targets[n]==views.current) title+=L"（当前）";
                    AppendMenuW(list,MF_STRING|(targets[n]==binding?MF_CHECKED:0),DesktopBase+n,title.c_str());
                }
                AppendMenuW(popup,MF_POPUP,reinterpret_cast<UINT_PTR>(list),L"绑定到已有桌面");
            }
            if (hasTray && IsWindowVisible(hwnd) && (fromTray || desktopNumber))
                option(Return,L"收起到系统托盘");
            if (desktopNumber) option(Unbind,L"解除绑定，恢复普通窗口模式");
            AppendMenuW(popup,MF_SEPARATOR,0,nullptr);
            option(Exit,L"退出 DeskGlade");
        }
        if (!desktopNumber || views.current==binding) SetForegroundWindow(hwnd);
        auto cmd=TrackPopupMenu(popup,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_NONOTIFY,
                                pos.x,pos.y,0,hwnd,nullptr);
        DestroyMenu(popup);
        PostMessageW(hwnd,WM_NULL,0,0);
        if (cmd>=DesktopBase && cmd-DesktopBase<int(targets.size())) {
            if (!attach(targets[cmd-DesktopBase],true)) notify(L"绑定失败，请检查桌面是否还存在。");
            return;
        }
        switch(cmd) {
            case NewDesktop: beginSetup(); break;
            case CancelNew: cancelSetup(); break;
            case Unbind: detach(); break;
            case PickFile: pick(false); break;
            case PickFolder: pick(true); break;
            case Launch: launch(); break;
            case Remove: removeLink(); break;
            case Return: hide(); break;
            case Exit: DestroyWindow(hwnd); break;
            case Show: reveal(); break;
        }
    }

    void key(WPARAM vk) {
        if (vk==VK_ESCAPE) {
            if (waitingForDesktop) cancelSetup();
            else if (desktopNumber) explain();
            else hide();
            return;
        }
        if (vk=='V' && (GetKeyState(VK_CONTROL)&0x8000)) { paste(); return; }
        if (vk==VK_INSERT) { pick(false); return; }
        if (vk==VK_RETURN) { launch(); return; }
        if (vk==VK_DELETE) { removeLink(); return; }
        if (vk==VK_PRIOR || vk==VK_NEXT) { turn(vk==VK_PRIOR?-1:1); return; }
        if (links.entries.empty()) return;
        int offset=0;
        switch (vk) {
            case VK_UP: offset=-1; break; case VK_DOWN: offset=1; break;
            case VK_LEFT: offset=-rows; break; case VK_RIGHT: offset=rows; break;
            default: return;
        }
        select(selected<0 ? page*capacity() : std::clamp(selected+offset,0,int(links.entries.size())-1));
    }

    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp) {
        if (msg==taskbarRestart) {
            installTray();
            if (views.manager) { views.manager->Release(); views.manager=nullptr; }
            SetTimer(hwnd,desktopChanged,500,nullptr); return 0;
        }
        switch(msg) {
        case quitMessage: DestroyWindow(hwnd); return 0;
        case WM_CLOSE:
            if (hasTray) hide(); else DestroyWindow(hwnd);
            return 0;
        case WM_TIMER:
            if (wp==setupTimeout) cancelSetup();
            if (wp==desktopChanged) { KillTimer(hwnd,desktopChanged); syncDesktop(); }
            return 0;
        case WM_SYSCOMMAND:
            if ((wp&0xfff0)==SC_MINIMIZE && hasTray) { hide(); return 0; }
            break;
        case WM_HOTKEY: toggle(); return 0;
        case activateMessage: reveal(); return 0;
        case trayMessage:
            if (lp==WM_LBUTTONUP) reveal();
            if (lp==WM_RBUTTONUP) { POINT p{}; GetCursorPos(&p); menu(None,p,true); }
            return 0;
        case WM_SETTINGCHANGE: case WM_DISPLAYCHANGE: case WM_DPICHANGED:
            release(); if (IsWindowVisible(hwnd)) fit(); refresh(); return 0;
        case WM_SIZE:
            if (wp==SIZE_MINIMIZED) { release(); return 0; }
            resize(LOWORD(lp),HIWORD(lp),GetDpiForWindow(hwnd)); refresh(); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PRINTCLIENT: {
            RECT r{}; GetClientRect(hwnd,&r);
            if (r.right && r.bottom) render(reinterpret_cast<HDC>(wp),r.right,r.bottom);
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{}; HDC dc=BeginPaint(hwnd,&ps);
            RECT r{}; GetClientRect(hwnd,&r);
            if (r.right && r.bottom && !IsRectEmpty(&ps.rcPaint)) {
                HDC buffer=CreateCompatibleDC(dc);
                HBITMAP bmp=CreateCompatibleBitmap(dc,r.right,r.bottom);
                HGDIOBJ old=SelectObject(buffer,bmp);
                render(buffer,r.right,r.bottom,true,&ps.rcPaint);
                auto& clip=ps.rcPaint;
                BitBlt(dc,clip.left,clip.top,clip.right-clip.left,clip.bottom-clip.top,
                       buffer,clip.left,clip.top,SRCCOPY);
                SelectObject(buffer,old); DeleteObject(bmp); DeleteDC(buffer);
            }
            EndPaint(hwnd,&ps); return 0;
        }
        case WM_MOUSEMOVE: {
            int next=hit(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));
            if (next!=hot) {
                hover(next);
                TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};
                TrackMouseEvent(&track);
            }
            SetCursor(LoadCursorW(nullptr,hot<None?IDC_HAND:IDC_ARROW)); return 0;
        }
        case WM_MOUSELEAVE: hover(None); return 0;
        case WM_MOUSEWHEEL: turn(GET_WHEEL_DELTA_WPARAM(wp)>0?-1:1); return 0;
        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
            int i=hit(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));
            if (i==Back) { if (desktopNumber) explain(); else hide(); }
            else if (i==More || i==Add) {
                POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)}; ClientToScreen(hwnd,&p); menu(i,p);
            } else {
                select(i);
                if (msg==WM_LBUTTONDBLCLK && i>=0) launch();
            }
            return 0;
        }
        case WM_CONTEXTMENU: {
            POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
            if (lp==-1) { GetCursorPos(&p); menu(selected,p); }
            else { POINT pt=p; ScreenToClient(hwnd,&pt); menu(hit(pt.x,pt.y),p); }
            return 0;
        }
        case WM_DROPFILES: {
            HDROP drop=reinterpret_cast<HDROP>(wp);
            auto paths=readDrop(drop); DragFinish(drop); add(paths); return 0;
        }
        case WM_KEYDOWN: key(wp); return 0;
        case WM_DESTROY:
            if (hasHotkey) UnregisterHotKey(hwnd,1);
            if (hasTray) Shell_NotifyIconW(NIM_DELETE,&tray);
            release(); PostQuitMessage(0); return 0;
        }
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
};

LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* app=reinterpret_cast<Desktop*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if (msg==WM_NCCREATE) {
        app=static_cast<Desktop*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        app->hwnd=hwnd;
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(app));
    }
    return app ? app->handle(msg,wp,lp) : DefWindowProcW(hwnd,msg,wp,lp);
}

bool createWindow(Desktop& app, HINSTANCE instance) {
    app.logo=LoadIconW(instance,MAKEINTRESOURCEW(101));
    WNDCLASSW wc{};
    wc.hInstance=instance; wc.lpfnWndProc=windowProc; wc.lpszClassName=windowClass;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW); wc.hIcon=app.logo;
    wc.style=CS_DBLCLKS;
    if (!RegisterClassW(&wc)) return false;
    return CreateWindowExW(WS_EX_ACCEPTFILES|WS_EX_TOOLWINDOW,windowClass,caption,WS_POPUP,
        0,0,0,0,nullptr,nullptr,instance,&app)!=nullptr;
}
}

#ifndef DESKGLADE_TEST
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR args,int show) {
    if (!_wcsicmp(args,L"--exit")) {
        HWND old=FindWindowW(windowClass,caption);
        if (old) PostMessageW(old,quitMessage,0,0);
        return 0;
    }
    HANDLE guard=CreateMutexW(nullptr,FALSE,L"Local\\DeskGlade.App.0");
    if (!guard) return 1;
    if (GetLastError()==ERROR_ALREADY_EXISTS) {
        HWND previous=FindWindowW(windowClass,caption);
        if (previous) {
            DWORD owner=0; GetWindowThreadProcessId(previous,&owner);
            AllowSetForegroundWindow(owner); PostMessageW(previous,activateMessage,0,0);
        }
        CloseHandle(guard); return 0;
    }
    if (FAILED(OleInitialize(nullptr))) return 1;
    gp::GdiplusStartupInput input;
    ULONG_PTR token=0;
    if (gp::GdiplusStartup(&token,&input,nullptr)!=gp::Ok) return 1;
    int result=0;
    {
        Desktop app;
        app.links.file=Links::location();
        if (!app.links.read()) {
            app.warn(L"无法读取本地快捷方式列表。请检查本地应用数据目录中的 DeskGlade 文件夹。原列表未被覆盖。");
            result=1;
        } else if (!createWindow(app,instance)) result=1;
        else {
            int requested=0;
            if (!wcsncmp(args,L"--desktop ",10)) requested=_wtoi(args+10);
            app.start(requested,show==SW_HIDE);
            MSG msg{};
            bool running=true;
            while (running) {
                DWORD count=app.listening ? 1 : 0;
                DWORD wake=MsgWaitForMultipleObjectsEx(count,&app.views.changed,INFINITE,
                                                        QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                if (wake==WAIT_FAILED) { result=1; break; }
                if (count && wake==WAIT_OBJECT_0) {
                    app.listening=app.views.listen();
                    if (app.desktopNumber || app.waitingForDesktop || IsWindowVisible(app.hwnd)) {
                        app.syncDesktop();
                        // Explorer may publish the order and the active ID separately.
                        SetTimer(app.hwnd,desktopChanged,180,nullptr);
                    }
                }
                while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                    if (msg.message==WM_QUIT) { running=false; break; }
                    TranslateMessage(&msg); DispatchMessageW(&msg);
                }
            }
        }
    }
    gp::GdiplusShutdown(token);
    OleUninitialize();
    CloseHandle(guard);
    return result;
}
#endif
