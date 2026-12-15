// SPDX-License-Identifier: GPL-3.0-or-later
#include "config.h"
#include "ntpclient.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>

void ConfigDefaults(Config& c) {
    memset(&c, 0, sizeof(c));
    strcpy(c.server, "162.159.200.1"); strcpy(c.country, "PL"); strcpy(c.dstRule, "EU");
    c.utcOffset=60; c.dstOffset=60; c.enabled=true; c.debug=true;
}
static bool Fail(char* out,size_t n,unsigned line,const char* why) {
    snprintf(out,n,"line %u: %s",line,why); return false;
}
bool ParseConfig(const char* text,Config& c,char* error,size_t cap) {
    ConfigDefaults(c);
    if(strlen(text)>=3&&!memcmp(text,"\xef\xbb\xbf",3))text+=3;
    unsigned line=0;
    while (*text) {
        ++line;
        const char* end=strchr(text,'\n'); if(!end)end=text+strlen(text);
        if((size_t)(end-text)>255)return Fail(error,cap,line,"line too long");
        char buffer[256]; memcpy(buffer,text,end-text);buffer[end-text]=0;
        text=*end?end+1:end;
        char* p=buffer;while(isspace((unsigned char)*p))++p;
        if(!*p||*p=='#'||(p[0]=='/'&&p[1]=='/'))continue;
        char* equals=strchr(p,'=');if(!equals)return Fail(error,cap,line,"expected key = value");
        char* keyEnd=equals;while(keyEnd>p&&isspace((unsigned char)keyEnd[-1]))--keyEnd;*keyEnd=0;
        char* value=equals+1;while(isspace((unsigned char)*value))++value;
        char* last=value+strlen(value);while(last>value&&isspace((unsigned char)last[-1]))--last;*last=0;
        // Spaces and #, //, = within values are literal. Comments use their own lines.
        // Optional matching outer quotes; no escape processing (backslashes remain literal).
        if(*value=='"'||*value=='\'') {
            char quote=*value++;if(last<=value||last[-1]!=quote)return Fail(error,cap,line,"unmatched quote");
            *--last=0;
        }
        char* dest=0;size_t n=0;
        if(!strcmp(p,"WiFiSSID")){dest=c.ssid;n=sizeof(c.ssid);}
        else if(!strcmp(p,"WiFiPassword")){dest=c.password;n=sizeof(c.password);}
        else if(!strcmp(p,"WiFiCountry")){dest=c.country;n=sizeof(c.country);}
        else if(!strcmp(p,"NTPServer")){dest=c.server;n=sizeof(c.server);}
        else if(!strcmp(p,"DSTRule")){dest=c.dstRule;n=sizeof(c.dstRule);}
        if(dest) {
            if(strlen(value)>=n)return Fail(error,cap,line,"value too long");
            strcpy(dest,value);continue;
        }
        if(strcmp(p,"UTCOffsetMinutes")&&strcmp(p,"DSTOffset")&&strcmp(p,"WiFiEnabled")&&strcmp(p,"wifiSdioTest"))
            return Fail(error,cap,line,"unknown option");
        char* tail=0;long number=strtol(value,&tail,10);
        if(!*value||*tail||number < -1440||number>1440)return Fail(error,cap,line,"invalid number");
        if(!strcmp(p,"UTCOffsetMinutes"))c.utcOffset=(s32)number;
        else if(!strcmp(p,"DSTOffset")){if(number<0)return Fail(error,cap,line,"negative DSTOffset");c.dstOffset=(s32)number;}
        else {
            if(number!=0&&number!=1)return Fail(error,cap,line,"boolean must be 0 or 1");
            if(!strcmp(p,"WiFiEnabled"))c.enabled=number!=0;else c.debug=number!=0;
        }
    }
    if(strcmp(c.dstRule,"OFF")&&strcmp(c.dstRule,"EU")&&strcmp(c.dstRule,"US")&&strcmp(c.dstRule,"AU"))
        return Fail(error,cap,line,"DSTRule must be OFF, EU, US or AU");
    if(strlen(c.country)!=2||c.country[0]<'A'||c.country[0]>'Z'||c.country[1]<'A'||c.country[1]>'Z')
        return Fail(error,cap,line,"WiFiCountry must be two uppercase letters");
    u8 ip[4];if(c.server[0]&&!ParseIPv4(c.server,ip))return Fail(error,cap,line,"NTPServer must be IPv4");
    if(c.enabled&&c.server[0]&&(!c.ssid[0]||strlen(c.password)<8))return Fail(error,cap,line,"SSID or WPA2 passphrase missing/invalid");
    if(c.enabled&&c.server[0]&&(!strcmp(c.ssid,"SSID")||!strcmp(c.password,"Password")))
        return Fail(error,cap,line,"replace SSID and Password placeholders");
    if(cap)error[0]=0;
    return true;
}
