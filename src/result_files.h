#pragma once
#include "types.h"
// Diagnostic persistence only. RTC output and its recovery are independent.
class ResultFiles {
    bool enabled=false,started=false;
    char path[128]={};
public:
    bool Begin(bool writeResults);
    bool Enabled() const {return enabled;}
    const char* Path() const {return path;}
    bool SaveSummary(const char* json,u32 size,bool initial);
    bool StorageCheck(const char* filename,const char* expected);
};
