#pragma once
#include <windows.h>
#include <shlobj.h>
#include <algorithm>
#include <string>
#include <vector>

// Only path references are ever written. One UTF-8 path per line, no shell commands.
struct Links {
    std::wstring file;
    std::vector<std::wstring> entries;

    static bool valid(const std::wstring& s) {
        if (s.size() < 3 || s.size() > 32767 || s.find_first_of(L"\r\n\"<>|*?") != s.npos ||
            s.find(L'\0') != s.npos) return false;
        bool drive = ((s[0] >= L'A' && s[0] <= L'Z') || (s[0] >= L'a' && s[0] <= L'z')) &&
                     s[1] == L':' && s[2] == L'\\' && s.find(L':', 2) == s.npos;
        bool unc = s.rfind(L"\\\\", 0) == 0 && s[2] != L'.' && s.find(L':') == s.npos;
        return drive || unc;
    }

    bool add(const std::wstring& path) {
        if (!valid(path)) return false;
        for (const auto& item : entries)
            if (CompareStringOrdinal(item.c_str(), -1, path.c_str(), -1, TRUE) == CSTR_EQUAL)
                return false;
        entries.push_back(path);
        return true;
    }

    static std::wstring label(const std::wstring& path) {
        auto name = path.substr(path.find_last_of(L'\\') + 1);
        if (name.empty()) return path;
        const auto ext = name.rfind(L'.');
        if (ext != name.npos && ext != 0 && !_wcsicmp(name.c_str() + ext, L".lnk"))
            name.resize(ext);
        return name;
    }

    static std::wstring location() {
        PWSTR root = nullptr;
        if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &root))) return {};
        std::wstring dir = std::wstring(root) + L"\\DeskGlade";
        CoTaskMemFree(root);
        return dir + L"\\links.txt";
    }

    static constexpr DWORD limit = 4 * 1024 * 1024;
    bool read() {
        if (file.empty()) return false;
        HANDLE h = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            DWORD e = GetLastError();
            return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND;
        }
        LARGE_INTEGER len{};
        if (!GetFileSizeEx(h, &len) || len.QuadPart > limit) { CloseHandle(h); return false; }
        std::string bytes(len.LowPart, '\0');
        DWORD n = 0;
        bool ok = ReadFile(h, bytes.data(), len.LowPart, &n, nullptr) && n == len.LowPart;
        CloseHandle(h);
        if (!ok) return false;
        int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), n, nullptr, 0);
        if (n && !count) return false;
        std::wstring data(count, L'\0');
        if (count) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), n, data.data(), count);
        std::vector<std::wstring> parsed;
        for (size_t i = 0; i < data.size();) {
            auto next = data.find(L'\n', i);
            auto path = data.substr(i, next-i);
            if (!path.empty() && path.back() == L'\r') path.pop_back();
            if (!path.empty()) {
                if (!valid(path)) return false;
                parsed.push_back(std::move(path));
            }
            if (next == data.npos) break;
            i = next + 1;
        }
        entries.swap(parsed);
        return true;
    }

    bool save() const {
        if (file.empty()) return false;
        std::wstring data;
        for (const auto& path : entries) {
            if (!valid(path)) return false;
            data += path + L'\n';
            if (data.size() > limit) return false;
        }
        int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, data.data(),
                    int(data.size()), nullptr, 0, nullptr, nullptr);
        if ((!size && !data.empty()) || size > int(limit)) return false;
        std::string bytes(size, '\0');
        if (size) WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, data.data(),
                    int(data.size()), bytes.data(), size, nullptr, nullptr);
        auto dir = file.substr(0, file.rfind(L'\\'));
        if (!CreateDirectoryW(dir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
            return false;
        auto tmp = file + L".tmp";
        HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        DWORD n = 0;
        bool ok = WriteFile(h, bytes.data(), size, &n, nullptr) && n == DWORD(size);
        CloseHandle(h);
        if (ok && MoveFileExW(tmp.c_str(), file.c_str(),
                               MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
        DeleteFileW(tmp.c_str());
        return false;
    }
};
