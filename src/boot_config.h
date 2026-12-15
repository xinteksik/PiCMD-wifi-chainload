#pragma once
#include "config.h"
enum class BootMode { Test, Chainload };
struct BootConfig {
    Config network;
    BootMode mode;
    bool bootOnSyncFailure;
    bool writeResults;
    char timeFile[64],nextKernel[64],profile[24];
};
bool ParseBootConfig(const char*,BootConfig&,char* error,size_t capacity);
// First implementation: root-only ASCII names, no FAT short-name aliases.
bool NormalizeRootFile(const char*,char* output,size_t capacity);
bool AllowedTimeOutput(const char* normalizedPath);
