#pragma once
#include "types.h"
struct Config {
    char ssid[33], password[64], country[3], server[16], dstRule[4];
    s32 utcOffset, dstOffset;
    bool enabled, debug;
};
void ConfigDefaults(Config& c);
bool ParseConfig(const char* text, Config& c, char* error, size_t capacity);
