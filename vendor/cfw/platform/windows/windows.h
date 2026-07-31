#ifndef PLATFORM_WINDOWS_WINDOWS_H
#define PLATFORM_WINDOWS_WINDOWS_H

#if defined(_WIN32) || defined(OS_WINDOWS)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif // WIN32_LEAN_AND_MEAN

#include <winsock2.h>
#include <windows.h>
#endif // _WIN32 || OS_WINDOWS

#endif // PLATFORM_WINDOWS_WINDOWS_H
