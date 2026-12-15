#pragma once
// The only route to the completion indication: a committed summary followed
// by successful filesystem unmount. An incomplete run never signals ready.
struct CompletionOps {
    bool (*saveSummary)();
    bool (*unmount)();
    void (*announceReady)();
    void (*halt)();
};
enum class CompletionResult { Completed, SaveFailed, UnmountFailed, InvalidOperations };
CompletionResult CompleteRun(const CompletionOps&);
