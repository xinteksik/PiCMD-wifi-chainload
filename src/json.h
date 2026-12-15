#pragma once
#include <stddef.h>
// Small checked JSON builder; all externally supplied strings are escaped.
class Json {
    char* buffer;size_t capacity,used;bool valid;
public:
    Json(char* p,size_t n):buffer(p),capacity(n),used(0),valid(n>0){if(n)*p=0;}
    void Raw(const char*);
    void String(const char*);
    void Number(unsigned long long);
    bool Ok()const{return valid;}
    size_t Size()const{return used;}
};
