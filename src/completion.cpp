// SPDX-License-Identifier: GPL-3.0-or-later
#include "completion.h"
CompletionResult CompleteRun(const CompletionOps& ops) {
    if(!ops.saveSummary||!ops.unmount||!ops.announceReady||!ops.halt)return CompletionResult::InvalidOperations;
    if(!ops.saveSummary())return CompletionResult::SaveFailed;
    if(!ops.unmount())return CompletionResult::UnmountFailed;
    ops.announceReady();
    ops.halt();
    return CompletionResult::Completed; // The hardware implementation never returns.
}
