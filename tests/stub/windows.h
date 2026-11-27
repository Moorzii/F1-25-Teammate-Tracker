#pragma once
#include <cstdint>
typedef void *HMODULE; typedef void *FARPROC; typedef unsigned long DWORD; typedef int BOOL; typedef void *HANDLE; typedef void *LPVOID;
inline HMODULE GetModuleHandleW(const wchar_t *) { return nullptr; }
inline HMODULE GetModuleHandleA(const char *) { return nullptr; }
inline FARPROC GetProcAddress(HMODULE, const char *) { return nullptr; }
