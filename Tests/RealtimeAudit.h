#pragma once

/**
 * RealtimeAudit: counts heap operations and lock acquisitions made by one thread.
 *
 * On Windows it patches the import table of the test executable, so it sees every
 * malloc / new (HeapAlloc), juce::CriticalSection and std::mutex used by the plugin
 * code, JUCE included. It needs the static C++ runtime (Release builds); isWorking()
 * reports whether the current build can be audited at all.
 */
namespace RealtimeAudit
{
    struct Counts
    {
        int heapOps = 0;   // allocations, reallocations and frees
        int locks   = 0;   // critical sections and SRW locks (std::mutex)
    };

    /** Installs the hooks and checks that a deliberate malloc and lock are both detected. */
    bool isWorking();

    void   begin();   // start counting on the calling thread
    Counts end();     // stop counting and return the totals

    /** What the whole process holds at this moment. */
    struct Resources
    {
        long long heapBlocks = 0, heapBytes = 0;
        int gdiObjects = 0, userObjects = 0; // Windows drawing objects and windows
    };
    Resources getResources();

    /** Delivers every message that is waiting for this thread, timers included. */
    void dispatchPendingMessages();
}
