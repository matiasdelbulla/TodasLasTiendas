#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <wchar.h>
#include <pthread.h>
#include <time.h>
#include <stdio.h>
typedef uint32_t DWORD; typedef int32_t LONG; typedef int64_t LONG64; typedef void *HANDLE,*LPVOID,*HINSTANCE; typedef const void *LPCVOID; typedef size_t SIZE_T; typedef int BOOL;
typedef union { int64_t QuadPart; } LARGE_INTEGER; typedef pthread_mutex_t CRITICAL_SECTION;
typedef struct { int wHour,wMinute,wSecond; } SYSTEMTIME; typedef struct { DWORD dwAllocationGranularity; } SYSTEM_INFO;
typedef struct { void *BaseAddress,*AllocationBase; size_t RegionSize; DWORD State; } MEMORY_BASIC_INFORMATION;
#define WINAPI
#define MAX_PATH 260
#define TRUE 1
#define MOVEFILE_REPLACE_EXISTING 1
#define MEM_COMMIT 1
#define MEM_RESERVE 2
#define MEM_FREE 4
#define PAGE_EXECUTE_READWRITE 64
#define DLL_PROCESS_ATTACH 1
#define INVALID_FILE_ATTRIBUTES 0xffffffffu
static void InitializeCriticalSection(CRITICAL_SECTION*c){pthread_mutex_init(c,0);}
static void EnterCriticalSection(CRITICAL_SECTION*c){if(pthread_mutex_trylock(c)){puts("DEADLOCK");_Exit(9);}}
static void LeaveCriticalSection(CRITICAL_SECTION*c){pthread_mutex_unlock(c);}
static int QueryPerformanceCounter(LARGE_INTEGER*q){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);q->QuadPart=t.tv_sec*1000000000ll+t.tv_nsec;return 1;}
static int QueryPerformanceFrequency(LARGE_INTEGER*q){q->QuadPart=1000000000;return 1;}
static void GetLocalTime(SYSTEMTIME*s){memset(s,0,sizeof*s);}
static HANDLE GetCurrentProcess(void){return 0;}
static int ReadProcessMemory(HANDLE h,LPCVOID a,void*o,size_t n,SIZE_T*g){(void)h;memcpy(o,a,n);*g=n;return 1;}
static int WriteProcessMemory(HANDLE h,void*a,const void*s,size_t n,SIZE_T*g){(void)h;memcpy(a,s,n);*g=n;return 1;}
#define InterlockedIncrement(p) __sync_add_and_fetch(p,1)
#define InterlockedExchange64(p,v) __sync_lock_test_and_set(p,v)
#define VirtualQuery(a,b,c) ((void)(b),0)
#define VirtualAlloc(a,b,c,d) ((void*)0)
#define VirtualProtect(a,b,c,d) ((void)(d),0)
#define GetSystemInfo(p) ((p)->dwAllocationGranularity=65536)
#define FlushInstructionCache(a,b,c) 0
#define GetLastError() 0u
#define MoveFileExW(a,b,c) 0
#define _snwprintf swprintf
#define _wfopen(a,b) ((FILE*)0)
#define GetFileAttributesW(a) 0u
#define GetPrivateProfileIntW(a,b,c,d) (c)
#define Sleep(a) (void)0
#define CreateThread(a,b,c,d,e,f) ((void)(c),(HANDLE)0)
#define CloseHandle(a) 0
#define DisableThreadLibraryCalls(a) (void)0
#define GetModuleFileNameW(a,b,c) 0

typedef struct { DWORD ExceptionCode; int NumberParameters; uint64_t ExceptionInformation[4]; } _er; typedef struct { uint64_t Rip,Rsp; } _cr;
typedef struct { _er*ExceptionRecord; _cr*ContextRecord; } EXCEPTION_POINTERS;
#define AddVectoredExceptionHandler(a,b) (void)(b)
