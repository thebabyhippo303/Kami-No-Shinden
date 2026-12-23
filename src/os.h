// SPDX-License-Identifier: GPL-3.0-only
// The few operating-system calls the host makes that differ between Linux and Windows. On Windows the dynamic
// loader calls (dlopen / dlsym / dlclose / dlerror) are LoadLibrary and GetProcAddress, so the code that loads the
// renderer and the lifted cores reads the same on both.
#ifndef KAMI_OS_H
#define KAMI_OS_H

#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>
#include <cstdio>

#define RTLD_NOW 0
#define RTLD_LOCAL 0

inline std::wstring kami_wide(const std::string& s) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 1 ? size_t(n - 1) : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}
inline std::string kami_utf8(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 1 ? size_t(n - 1) : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, &s[0], n, nullptr, nullptr);
    return s;
}
// A library's own folder is searched for the DLLs it needs (the renderer's SDL3 and Dawn sit beside it).
inline void* dlopen(const char* path, int) {
    return reinterpret_cast<void*>(LoadLibraryExW(kami_wide(path).c_str(), nullptr,
                                                  LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS));
}
inline void* dlsym(void* lib, const char* name) {
    return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(lib), name));
}
inline int dlclose(void* lib) { return FreeLibrary(static_cast<HMODULE>(lib)) ? 0 : -1; }
inline const char* dlerror() {
    static thread_local char text[48];
    std::snprintf(text, sizeof text, "Windows error %lu", static_cast<unsigned long>(GetLastError()));
    return text;
}
inline std::string kami_self_path() {
    wchar_t buf[MAX_PATH * 2];
    const DWORD n = GetModuleFileNameW(nullptr, buf, DWORD(sizeof buf / sizeof buf[0]));
    return n ? kami_utf8(std::wstring(buf, n)) : std::string();
}
inline std::string kami_host_name() {
    char buf[MAX_COMPUTERNAME_LENGTH + 1] = {};
    DWORD n = sizeof buf;
    return GetComputerNameA(buf, &n) ? std::string(buf, n) : std::string();
}
inline int kami_mkdir(const char* path) { return CreateDirectoryW(kami_wide(path).c_str(), nullptr) ? 0 : -1; }
inline FILE* kami_fopen(const char* path, const char* mode) { return _wfopen(kami_wide(path).c_str(), kami_wide(mode).c_str()); }
inline int kami_rename(const char* from, const char* to) { return MoveFileExW(kami_wide(from).c_str(), kami_wide(to).c_str(), MOVEFILE_REPLACE_EXISTING) ? 0 : -1; }
inline int kami_remove(const char* path) { return _wremove(kami_wide(path).c_str()); }
inline std::string kami_absolute(const std::string& path) {
    wchar_t buf[1024];
    const DWORD n = GetFullPathNameW(kami_wide(path).c_str(), 1024, buf, nullptr);
    return n && n < 1024 ? kami_utf8(std::wstring(buf, n)) : path;
}
#else
#include <cstdio>
#include <dlfcn.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
inline std::string kami_self_path() { return "/proc/self/exe"; }
inline std::string kami_host_name() {
    char buf[256] = {};
    gethostname(buf, sizeof buf - 1);
    return buf;
}
inline int kami_mkdir(const char* path) { return mkdir(path, 0777); }
inline FILE* kami_fopen(const char* path, const char* mode) { return std::fopen(path, mode); }
inline int kami_rename(const char* from, const char* to) { return std::rename(from, to); }
inline int kami_remove(const char* path) { return std::remove(path); }
inline std::string kami_absolute(const std::string& path) {
    char buf[4096];
    return path.empty() || path[0] == '/' || !getcwd(buf, sizeof buf) ? path : std::string(buf) + "/" + path;
}
#endif

#endif // KAMI_OS_H
