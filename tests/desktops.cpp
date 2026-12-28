// Manual integration check. Only aggregate window counts and DeskGlade's
// assignment are printed. No titles, desktop IDs, or application data.
#include <windows.h>
#include <cstdio>
#include <shellapi.h>
#include "../src/links.h"
#include "../src/virtual_desktop.h"

struct Snapshot {
    Workspaces views;
    std::vector<int> counts;
    static BOOL CALLBACK count(HWND hwnd,LPARAM param) {
        auto& snap=*reinterpret_cast<Snapshot*>(param);
        if (!IsWindowVisible(hwnd) || GetWindow(hwnd,GW_OWNER) || hwnd==GetShellWindow()) return TRUE;
        if (GetWindowLongPtrW(hwnd,GWL_EXSTYLE)&WS_EX_TOOLWINDOW) return TRUE;
        int index=snap.views.number(snap.views.owner(hwnd));
        if (!index) return TRUE;
        if (GetWindowTextLengthW(hwnd)>0) ++snap.counts[index-1];
        return TRUE;
    }
    bool report() {
        if (!views.query()) return false;
        printf("Active desktop=%d\n",views.number(views.current));
        HWND window=FindWindowW(L"DeskGlade.Shortcuts.Main",L"DeskGlade");
        if (window) {
            LONG_PTR style=GetWindowLongPtrW(window,GWL_EXSTYLE);
            NOTIFYICONIDENTIFIER icon{};
            icon.cbSize=sizeof(icon); icon.hWnd=window; icon.uID=1;
            RECT rect{};
            bool tray=SUCCEEDED(Shell_NotifyIconGetRect(&icon,&rect));
            printf("DeskGlade selected=%d visible=%d toolWindow=%d appWindow=%d tray=%d\n",
                views.number(Workspaces::saved(Links::location())),IsWindowVisible(window),
                !!(style&WS_EX_TOOLWINDOW),!!(style&WS_EX_APPWINDOW),tray);
        }
        counts.resize(views.order.size());
        EnumWindows(count,reinterpret_cast<LPARAM>(this));
        for (int i=0;i<int(counts.size());++i)
            printf("Desktop %d other app windows=%d\n",i+1,counts[i]);
        return true;
    }
};
int main() {
    if (FAILED(CoInitialize(nullptr))) return 1;
    int result=Snapshot().report() ? 0 : 1;
    CoUninitialize();
    return result;
}
