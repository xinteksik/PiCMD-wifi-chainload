// SPDX-License-Identifier: GPL-3.0-or-later
#include "json.h"
#include <stdio.h>
#include <string.h>
void Json::Raw(const char* s){size_t n=strlen(s);if(!valid||n>=capacity-used){valid=false;return;}memcpy(buffer+used,s,n+1);used+=n;}
void Json::String(const char* s) {
    Raw("\"");
    while(*s){unsigned char c=(unsigned char)*s++;
        if(c=='"')Raw("\\\"");else if(c=='\\')Raw("\\\\");
        else if(c>=128) {
            // Preserve valid UTF-8. Invalid firmware strings are byte-escaped.
            unsigned continuation=c>=0xc2&&c<=0xdf?1:c>=0xe0&&c<=0xef?2:c>=0xf0&&c<=0xf4?3:0;
            bool good=continuation!=0;
            for(unsigned i=0;good&&i<continuation;++i)if(((unsigned char)s[i]&0xc0)!=0x80)good=false;
            if(good&&((c==0xe0&&(unsigned char)s[0]<0xa0)||(c==0xed&&(unsigned char)s[0]>=0xa0)||(c==0xf0&&(unsigned char)s[0]<0x90)||(c==0xf4&&(unsigned char)s[0]>=0x90)))good=false;
            if(good){char utf8[5]={(char)c,0,0,0,0};for(unsigned i=0;i<continuation;++i)utf8[i+1]=*s++;Raw(utf8);}
            else {char escaped[7];snprintf(escaped,sizeof(escaped),"\\u%04x",c);Raw(escaped);}
        }
        else if(c<32){char escaped[7];snprintf(escaped,sizeof(escaped),"\\u%04x",c);Raw(escaped);}
        else {char one[2]={(char)c,0};Raw(one);}
    }Raw("\"");
}
void Json::Number(unsigned long long n){char tmp[32];snprintf(tmp,sizeof(tmp),"%llu",n);Raw(tmp);}
