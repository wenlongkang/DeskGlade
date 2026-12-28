#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <objbase.h>
#include <shobjidl.h>
#include <shellapi.h>
#include "surface.h"

namespace {
constexpr wchar_t caption[] = L"DeskGlade";
constexpr wchar_t windowClass[] = L"DeskGlade.Shortcuts.Main";
constexpr UINT trayMessage = WM_APP+1, activateMessage = WM_APP+2;
enum Command { PickFile=1, PickFolder, Return, Exit, Launch, Remove, Show };
const UINT taskbarRestart = RegisterWindowMessageW(L"TaskbarCreated");

struct Desktop : Surface {
    NOTIFYICONDATAW tray{};
    bool hasTray=false, hasHotkey=false, modal=false;

    void warn(const wchar_t* message) {
        modal=true;
        MessageBoxW(hwnd,message,caption,MB_OK|MB_ICONINFORMATION);
        modal=false;
    }
    void refresh() { InvalidateRect(hwnd,nullptr,FALSE); }

    void fit() {
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
        SetWindowPos(hwnd,nullptr,work.left,work.top,work.right-work.left,work.bottom-work.top,
                     SWP_NOACTIVATE|SWP_NOZORDER);
    }
    void reveal() {
        if (modal) return;
        fit();
        ShowWindow(hwnd,SW_RESTORE);
        SetForegroundWindow(hwnd);
        refresh();
    }
    void hide() {
        if (modal) return;
        if (!hasTray && !hasHotkey) { DestroyWindow(hwnd); return; }
        ShowWindow(hwnd,SW_HIDE);
        release();
        selected=hot=None;
    }
    void toggle() {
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
    void start() {
        hasHotkey = RegisterHotKey(hwnd,1,MOD_ALT|MOD_NOREPEAT,'W')!=FALSE;
        if (!hasHotkey) {
            hasHotkey=RegisterHotKey(hwnd,1,MOD_ALT|MOD_CONTROL|MOD_NOREPEAT,'W')!=FALSE;
            keyName = hasHotkey ? L"Ctrl+Alt+W" : L"Esc";
        }
        installTray();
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
                option(Return,L"返回原桌面\tEsc");
            }
        }
        if (fromTray || (source<0 && source!=Add)) option(Exit,L"退出 DeskGlade");
        SetForegroundWindow(hwnd);
        auto cmd=TrackPopupMenu(popup,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_NONOTIFY,
                                pos.x,pos.y,0,hwnd,nullptr);
        DestroyMenu(popup);
        PostMessageW(hwnd,WM_NULL,0,0);
        switch(cmd) {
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
        if (vk==VK_ESCAPE) { hide(); return; }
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
        if (msg==taskbarRestart) { installTray(); return 0; }
        switch(msg) {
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
            if (i==Back) hide();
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
    return CreateWindowExW(WS_EX_ACCEPTFILES|WS_EX_APPWINDOW,windowClass,caption,WS_POPUP,
        0,0,0,0,nullptr,nullptr,instance,&app)!=nullptr;
}
}

#ifndef DESKGLADE_TEST
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show) {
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
            app.start();
            if (show!=SW_HIDE || !app.hasTray) app.reveal();
            MSG msg{};
            while (GetMessageW(&msg,nullptr,0,0)>0) {
                TranslateMessage(&msg); DispatchMessageW(&msg);
            }
        }
    }
    gp::GdiplusShutdown(token);
    OleUninitialize();
    CloseHandle(guard);
    return result;
}
#endif
