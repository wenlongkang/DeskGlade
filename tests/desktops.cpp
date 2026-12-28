// Manual integration check. Only aggregate window counts and DeskGlade's
// assignment are printed. No titles, desktop IDs, or application data.
#include <windows.h>
#include <dwmapi.h>
#include <cstdio>
#include "../src/virtual_desktop.h"
#pragma comment(lib, "dwmapi.lib")

struct Snapshot {
    Workspaces views;
    std::vector<int> counts;
    static BOOL CALLBACK count(HWND hwnd,LPARAM param) {
        auto& snap=*reinterpret_cast<Snapshot*>(param);
        if (!IsWindowVisible(hwnd) || GetWindow(hwnd,GW_OWNER) || hwnd==GetShellWindow()) return TRUE;
        if (GetWindowLongPtrW(hwnd,GWL_EXSTYLE)&WS_EX_TOOLWINDOW) return TRUE;
        int index=snap.views.number(snap.views.owner(hwnd));
        if (!index) return TRUE;
        wchar_t name[100]{};
        GetClassNameW(hwnd,name,100);
        if (!wcscmp(name,L"DeskGlade.Shortcuts.Main")) {
            BOOL current=FALSE; DWORD cloaked=0;
            snap.views.manager->IsWindowOnCurrentVirtualDesktop(hwnd,&current);
            DwmGetWindowAttribute(hwnd,DWMWA_CLOAKED,&cloaked,sizeof(cloaked));
            RECT r{}; GetWindowRect(hwnd,&r);
            printf("DeskGlade assigned=%d onCurrent=%d cloaked=%lu minimized=%d area=%ldx%ld\n",
                   index,current,cloaked,IsIconic(hwnd),r.right-r.left,r.bottom-r.top);
        } else if (GetWindowTextLengthW(hwnd)>0) ++snap.counts[index-1];
        return TRUE;
    }
    bool report() {
        if (!views.query()) return false;
        printf("Active desktop=%d\n",views.number(views.current));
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
