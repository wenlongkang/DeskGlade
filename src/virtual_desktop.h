#pragma once
#include <windows.h>
#include <shobjidl.h>
#include <vector>
#include <algorithm>
#include <string>

// Explorer publishes desktop order here on current Windows builds. Treat this
// as optional, read-only state. Only the public COM API moves our own window.
struct Workspaces {
    IVirtualDesktopManager* manager = nullptr;
    std::vector<GUID> order;
    GUID current{};
    HKEY key=nullptr;
    HANDLE changed=nullptr;
    Workspaces() = default;
    Workspaces(const Workspaces&) = delete;
    Workspaces& operator=(const Workspaces&) = delete;
    ~Workspaces() {
        if (key) RegCloseKey(key);
        if (changed) CloseHandle(changed);
        if (manager) manager->Release();
    }

    // A notification wakes the normal message loop. No periodic registry scans.
    bool listen() {
        if (!key && RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\VirtualDesktops",
            0,KEY_NOTIFY,&key)!=ERROR_SUCCESS) return false;
        if (!changed) changed=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        return changed && RegNotifyChangeKeyValue(key,FALSE,REG_NOTIFY_CHANGE_LAST_SET,
                                                   changed,TRUE)==ERROR_SUCCESS;
    }
    static std::wstring settings(const std::wstring& list) {
        return list.substr(0,list.rfind(L'\\')+1)+L"workspace.ini";
    }
    static GUID saved(const std::wstring& list) {
        wchar_t code[48]{};
        GUID id{};
        if (GetPrivateProfileStringW(L"Windows",L"Desktop",L"",code,ARRAYSIZE(code),
                                     settings(list).c_str())!=38 || code[0]!=L'{' ||
            FAILED(IIDFromString(code,&id))) return GUID_NULL;
        return id;
    }
    static bool save(const std::wstring& list,const GUID& id) {
        if (list.empty()) return false;
        auto dir=list.substr(0,list.rfind(L'\\'));
        if (!CreateDirectoryW(dir.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS) return false;
        wchar_t code[48]{};
        if (!StringFromGUID2(id,code,ARRAYSIZE(code))) return false;
        return WritePrivateProfileStringW(L"Windows",L"Desktop",code,settings(list).c_str())!=FALSE;
    }

    static bool read(const std::wstring& key, const wchar_t* name, void* to, DWORD& size) {
        return RegGetValueW(HKEY_CURRENT_USER,key.c_str(),name,RRF_RT_REG_BINARY,
                            nullptr,to,&size)==ERROR_SUCCESS;
    }
    int number(const GUID& id) const {
        auto it=std::find(order.begin(),order.end(),id);
        return it==order.end() ? 0 : int(it-order.begin())+1;
    }
    bool query() {
        order.clear(); current=GUID_NULL;
        if (!manager && FAILED(CoCreateInstance(CLSID_VirtualDesktopManager,nullptr,CLSCTX_ALL,
                                               IID_PPV_ARGS(&manager)))) return false;
        const std::wstring base=L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\";
        std::wstring path=base+L"VirtualDesktops";
        DWORD bytes=0;
        if (!read(path,L"VirtualDesktopIDs",nullptr,bytes) || !bytes ||
            bytes%sizeof(GUID) || bytes>sizeof(GUID)*1024) return false;
        std::vector<GUID> ids(bytes/sizeof(GUID));
        if (!read(path,L"VirtualDesktopIDs",ids.data(),bytes) || bytes!=ids.size()*sizeof(GUID)) return false;
        DWORD length=sizeof(current);
        if (!read(path,L"CurrentVirtualDesktop",&current,length) || length!=sizeof(current)) {
            DWORD session=0;
            if (!ProcessIdToSessionId(GetCurrentProcessId(),&session)) return false;
            length=sizeof(current);
            path=base+L"SessionInfo\\"+std::to_wstring(session)+L"\\VirtualDesktops";
            if (!read(path,L"CurrentVirtualDesktop",&current,length) || length!=sizeof(current)) return false;
        }
        if (current==GUID_NULL || std::find(ids.begin(),ids.end(),current)==ids.end()) return false;
        order.swap(ids);
        return true;
    }
    GUID owner(HWND window) const {
        GUID id{};
        if (!manager || FAILED(manager->GetWindowDesktopId(window,&id))) return GUID_NULL;
        return id;
    }
    bool moveOwn(HWND window, const GUID& id) const {
        DWORD pid=0; GetWindowThreadProcessId(window,&pid);
        if (!manager || pid!=GetCurrentProcessId() || !number(id)) return false;
        if (owner(window)==id) return true;
        return SUCCEEDED(manager->MoveWindowToDesktop(window,id)) && owner(window)==id;
    }
};
