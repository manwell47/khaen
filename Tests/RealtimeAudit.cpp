#include "RealtimeAudit.h"

#if defined(_WIN32)

#ifndef NOMINMAX
 #define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
 #define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace
{
    thread_local bool auditing = false;
    thread_local int  heapOps  = 0;
    thread_local int  locks    = 0;

    void countHeap() { if (auditing) ++heapOps; }
    void countLock() { if (auditing) ++locks; }

    decltype(&HeapAlloc)                  realHeapAlloc   = nullptr;
    decltype(&HeapReAlloc)                realHeapReAlloc = nullptr;
    decltype(&HeapFree)                   realHeapFree    = nullptr;
    decltype(&EnterCriticalSection)       realEnterCs     = nullptr;
    decltype(&TryEnterCriticalSection)    realTryEnterCs  = nullptr;
    decltype(&AcquireSRWLockExclusive)    realSrwEx       = nullptr;
    decltype(&TryAcquireSRWLockExclusive) realTrySrwEx    = nullptr;
    decltype(&AcquireSRWLockShared)       realSrwShared   = nullptr;

    LPVOID WINAPI hookHeapAlloc(HANDLE h, DWORD f, SIZE_T n)             { countHeap(); return realHeapAlloc(h, f, n); }
    LPVOID WINAPI hookHeapReAlloc(HANDLE h, DWORD f, LPVOID p, SIZE_T n) { countHeap(); return realHeapReAlloc(h, f, p, n); }
    BOOL   WINAPI hookHeapFree(HANDLE h, DWORD f, LPVOID p)              { countHeap(); return realHeapFree(h, f, p); }
    void   WINAPI hookEnterCs(LPCRITICAL_SECTION cs)                     { countLock(); realEnterCs(cs); }
    BOOL   WINAPI hookTryEnterCs(LPCRITICAL_SECTION cs)                  { countLock(); return realTryEnterCs(cs); }
    void   WINAPI hookSrwEx(PSRWLOCK l)                                  { countLock(); realSrwEx(l); }
    BOOLEAN WINAPI hookTrySrwEx(PSRWLOCK l)                              { countLock(); return realTrySrwEx(l); }
    void   WINAPI hookSrwShared(PSRWLOCK l)                              { countLock(); realSrwShared(l); }

    template <typename Fn>
    void patchImport(const char* name, Fn hook, Fn& original)
    {
        auto* base = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
        auto* nt   = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
        const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (dir.VirtualAddress == 0)
            return;

        for (auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); d->Name != 0; ++d)
        {
            if (d->OriginalFirstThunk == 0)
                continue;

            auto* names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + d->OriginalFirstThunk);
            auto* addrs = reinterpret_cast<IMAGE_THUNK_DATA*>(base + d->FirstThunk);

            for (; names->u1.AddressOfData != 0; ++names, ++addrs)
            {
                if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal))
                    continue;

                auto* import = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
                if (std::strcmp(reinterpret_cast<const char*>(import->Name), name) != 0)
                    continue;

                DWORD oldProtect = 0;
                if (! VirtualProtect(&addrs->u1.Function, sizeof(void*), PAGE_READWRITE, &oldProtect))
                    continue;

                original = reinterpret_cast<Fn>(addrs->u1.Function);
                addrs->u1.Function = reinterpret_cast<ULONG_PTR>(hook);
                VirtualProtect(&addrs->u1.Function, sizeof(void*), oldProtect, &oldProtect);
            }
        }
    }

    bool installAndSelfCheck()
    {
        patchImport("HeapAlloc",                  &hookHeapAlloc,   realHeapAlloc);
        patchImport("HeapReAlloc",                &hookHeapReAlloc, realHeapReAlloc);
        patchImport("HeapFree",                   &hookHeapFree,    realHeapFree);
        patchImport("EnterCriticalSection",       &hookEnterCs,     realEnterCs);
        patchImport("TryEnterCriticalSection",    &hookTryEnterCs,  realTryEnterCs);
        patchImport("AcquireSRWLockExclusive",    &hookSrwEx,       realSrwEx);
        patchImport("TryAcquireSRWLockExclusive", &hookTrySrwEx,    realTrySrwEx);
        patchImport("AcquireSRWLockShared",       &hookSrwShared,   realSrwShared);

        std::mutex m;
        CRITICAL_SECTION cs;
        InitializeCriticalSection(&cs);

        RealtimeAudit::begin();
        void* volatile p = std::malloc(64);
        std::free(p);
        const auto heap = RealtimeAudit::end();

        RealtimeAudit::begin();
        m.lock();
        m.unlock();
        const auto mutexLock = RealtimeAudit::end();

        RealtimeAudit::begin();
        EnterCriticalSection(&cs);
        LeaveCriticalSection(&cs);
        const auto csLock = RealtimeAudit::end();

        DeleteCriticalSection(&cs);
        return heap.heapOps == 2 && mutexLock.locks == 1 && csLock.locks == 1;
    }
}

bool RealtimeAudit::isWorking()
{
    static const bool working = installAndSelfCheck();
    return working;
}

void RealtimeAudit::begin()
{
    heapOps = locks = 0;
    auditing = true;
}

RealtimeAudit::Counts RealtimeAudit::end()
{
    auditing = false;
    return { heapOps, locks };
}

RealtimeAudit::Resources RealtimeAudit::getResources()
{
    Resources r;
    const HANDLE heap = GetProcessHeap(); // the one that malloc and new use
    PROCESS_HEAP_ENTRY entry {};
    HeapLock(heap);
    while (HeapWalk(heap, &entry))
        if ((entry.wFlags & PROCESS_HEAP_ENTRY_BUSY) != 0)
        {
            ++r.heapBlocks;
            r.heapBytes += entry.cbData;
        }
    HeapUnlock(heap);
    r.gdiObjects  = static_cast<int>(GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS));
    r.userObjects = static_cast<int>(GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS));
    return r;
}

void RealtimeAudit::dispatchPendingMessages()
{
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

#else

RealtimeAudit::Resources RealtimeAudit::getResources() { return {}; }
void RealtimeAudit::dispatchPendingMessages()          {}
bool RealtimeAudit::isWorking()               { return false; }
void RealtimeAudit::begin()                   {}
RealtimeAudit::Counts RealtimeAudit::end()    { return {}; }

#endif
