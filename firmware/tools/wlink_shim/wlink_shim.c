/* wlink_shim.c - WCHLinkDll.dll in front of the real one, so OpenOCD reaches the WCH-LinkE we chose.
 *
 * WCH's OpenOCD (tool-openocd-riscv-wch) opens the link with the number from wlink_set_index, then still talks to
 * link 0 (12-21: index 1 opens and goes silent). OpenOCD loads "WCHLinkDll.dll" by name, so this DLL beside a copy of
 * openocd.exe is found first. It loads the driver's DLL from SysWOW64 and sends every call to link WCH_LINK_INDEX
 * (environment). Without the variable it passes the number through unchanged.
 * Build: build.bat (MSVC, 32-bit, the same as openocd.exe). Used by ../wlink.sh. */
#include <windows.h>
#include <stdlib.h>

typedef HANDLE(WINAPI *OpenFn)(ULONG);
typedef VOID(WINAPI *CloseFn)(ULONG);
typedef BOOL(WINAPI *TimeoutFn)(ULONG, ULONG, ULONG);
typedef BOOL(WINAPI *EndPFn)(ULONG, ULONG, PVOID, PULONG);

static HMODULE   s_dll;
static OpenFn    s_open;
static CloseFn   s_close;
static TimeoutFn s_timeout;
static EndPFn    s_read, s_write;
static LONG      s_index = -1; /* -1: pass through */

static BOOL load(void)
{
    char path[MAX_PATH], v[16];
    if (s_dll) {
        return TRUE;
    }
    if (GetEnvironmentVariableA("WCH_LINK_INDEX", v, sizeof v) > 0) {
        s_index = atol(v);
    }
    if (GetSystemWow64DirectoryA(path, MAX_PATH) == 0) {
        GetSystemDirectoryA(path, MAX_PATH);   /* a 32-bit Windows: the driver DLL is in System32 */
    }
    lstrcatA(path, "\\WCHLinkDLL.DLL");
    s_dll = LoadLibraryA(path);
    if (!s_dll) {
        return FALSE;
    }
    s_open    = (OpenFn)GetProcAddress(s_dll, "CH375OpenDevice");
    s_close   = (CloseFn)GetProcAddress(s_dll, "CH375CloseDevice");
    s_timeout = (TimeoutFn)GetProcAddress(s_dll, "CH375SetTimeout");
    s_read    = (EndPFn)GetProcAddress(s_dll, "CH375ReadEndP");
    s_write   = (EndPFn)GetProcAddress(s_dll, "CH375WriteEndP");
    return s_open && s_close && s_timeout && s_read && s_write;
}

static ULONG idx(ULONG i) { return s_index >= 0 ? (ULONG)s_index : i; }

HANDLE WINAPI CH375OpenDevice(ULONG i) { return load() ? s_open(idx(i)) : INVALID_HANDLE_VALUE; }
VOID WINAPI   CH375CloseDevice(ULONG i)
{
    if (load()) {
        s_close(idx(i));
    }
}
BOOL WINAPI CH375SetTimeout(ULONG i, ULONG w, ULONG r) { return load() && s_timeout(idx(i), w, r); }
BOOL WINAPI CH375ReadEndP(ULONG i, ULONG pipe, PVOID b, PULONG n) { return load() && s_read(idx(i), pipe, b, n); }
BOOL WINAPI CH375WriteEndP(ULONG i, ULONG pipe, PVOID b, PULONG n) { return load() && s_write(idx(i), pipe, b, n); }
