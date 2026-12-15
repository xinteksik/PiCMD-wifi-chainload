// SPDX-License-Identifier: GPL-3.0-or-later
#include "boot_config.h"
#include <string.h>
#include <ctype.h>
#include <stdio.h>
bool NormalizeRootFile(const char* input,char* out,size_t cap) {
    if(!input||!out||cap<3)return false;
    if(*input=='/')++input;
    size_t n=strlen(input);
    if(!n||n+2>cap||input[0]=='.'||input[n-1]=='.')return false;
    out[0]='/';
    for(size_t i=0;i<n;++i) {
        unsigned char c=(unsigned char)input[i];
        if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'))return false;
        out[i+1]=(char)toupper(c);
    }
    out[n+1]=0;
    return strstr(out,"..")==0;
}
static bool Error(char* out,size_t cap,unsigned line,const char* why){snprintf(out,cap,"line %u: %s",line,why);return false;}
bool AllowedTimeOutput(const char* path) {
    char normalized[64];if(!NormalizeRootFile(path,normalized,sizeof(normalized))||strcmp(path,normalized))return false;
    const char* protectedNames[]={"/CONFIG.TXT","/OPTIONS.TXT","/WIFIBOOT.TXT","/KERNEL.IMG","/WIFIBOOT.IMG","/PICMD.IMG"};
    for(const char* name:protectedNames)if(!strcmp(path,name))return false;
    const char* extension=strrchr(path,'.');return extension&&!strcmp(extension,".TXT");
}
static bool NetworkKey(const char* key) {
    const char* names[]={"NTPServer","UTCOffsetMinutes","DSTOffset","DSTRule","WiFiSSID","WiFiPassword","WiFiCountry","wifiSdioTest","WiFiEnabled"};
    for(const char* name:names)if(!strcmp(key,name))return true;
    return false;
}
bool ParseBootConfig(const char* text,BootConfig& c,char* error,size_t cap) {
    memset(&c,0,sizeof(c));c.mode=BootMode::Test;c.writeResults=true;
    strcpy(c.timeFile,"/PICMD-RTC.TXT");strcpy(c.profile,"PICMD_ARM32");
    char network[8192]={};size_t used=0;unsigned line=0;bool version=false;
    unsigned seen=0;
    if(strlen(text)>=3&&!memcmp(text,"\xef\xbb\xbf",3))text+=3;
    while(*text) {
        ++line;const char* end=strchr(text,'\n');if(!end)end=text+strlen(text);
        size_t len=(size_t)(end-text);if(len>255)return Error(error,cap,line,"line too long");
        char buffer[256];memcpy(buffer,text,len);buffer[len]=0;
        const char* original=text;text=*end?end+1:end;
        if(used+2>sizeof(network))return Error(error,cap,line,"configuration too large");
        network[used++]='\n';network[used]=0; // keep network error line numbers
        char* key=buffer;while(isspace((unsigned char)*key))++key;
        if(!*key||*key=='#'||(key[0]=='/'&&key[1]=='/'))continue;
        char* equals=strchr(key,'=');if(!equals)return Error(error,cap,line,"expected key = value");
        char* stop=equals;while(stop>key&&isspace((unsigned char)stop[-1]))--stop;*stop=0;
        if(NetworkKey(key)) {
            --used;
            if(used+len+2>sizeof(network))return Error(error,cap,line,"configuration too large");
            memcpy(network+used,original,len);used+=len;network[used++]='\n';network[used]=0;continue;
        }
        char* value=equals+1;while(isspace((unsigned char)*value))++value;
        char* last=value+strlen(value);while(last>value&&isspace((unsigned char)last[-1]))--last;*last=0;
        if(*value=='"'||*value=='\'') {
            char quote=*value++;if(last<=value||last[-1]!=quote)return Error(error,cap,line,"unmatched quote");*--last=0;
        }
        unsigned bit=0;
        if(!strcmp(key,"ConfigVersion")){bit=1;if(strcmp(value,"1"))return Error(error,cap,line,"unsupported ConfigVersion");version=true;}
        else if(!strcmp(key,"BootMode")){bit=2;if(!strcmp(value,"TEST"))c.mode=BootMode::Test;else if(!strcmp(value,"CHAINLOAD"))c.mode=BootMode::Chainload;else return Error(error,cap,line,"invalid BootMode");}
        else if(!strcmp(key,"TimeOutputFile")){bit=4;if(!NormalizeRootFile(value,c.timeFile,sizeof(c.timeFile)))return Error(error,cap,line,"time path must be a root filename without aliases");}
        else if(!strcmp(key,"TimeOutputFormat")){bit=8;if(strcmp(value,"PICMD_RTC"))return Error(error,cap,line,"unsupported time format");}
        else if(!strcmp(key,"NextKernel")){bit=16;if(*value&&!NormalizeRootFile(value,c.nextKernel,sizeof(c.nextKernel)))return Error(error,cap,line,"kernel path must be a root filename without aliases");}
        else if(!strcmp(key,"NextKernelProfile")){bit=32;if(strcmp(value,"PICMD_ARM32"))return Error(error,cap,line,"unsupported kernel profile");}
        else if(!strcmp(key,"OnSyncFailure")){bit=64;if(!strcmp(value,"BOOT_NEXT"))c.bootOnSyncFailure=true;else if(!strcmp(value,"HALT"))c.bootOnSyncFailure=false;else return Error(error,cap,line,"invalid OnSyncFailure");}
        else if(!strcmp(key,"WriteResults")){bit=128;if(!strcmp(value,"0"))c.writeResults=false;else if(!strcmp(value,"1"))c.writeResults=true;else return Error(error,cap,line,"WriteResults must be 0 or 1");}
        else return Error(error,cap,line,"unknown option");
        if(seen&bit)return Error(error,cap,line,"duplicate loader option");
        seen|=bit;
    }
    if(!version)return Error(error,cap,line,"ConfigVersion is required");
    if(!AllowedTimeOutput(c.timeFile))return Error(error,cap,line,"protected or unsupported time output path");
    char temp[80],backup[80];snprintf(temp,sizeof(temp),"%s.WBT",c.timeFile);snprintf(backup,sizeof(backup),"%s.WBB",c.timeFile);
    if(c.nextKernel[0]&&(!strcmp(c.timeFile,c.nextKernel)||!strcmp(temp,c.nextKernel)||!strcmp(backup,c.nextKernel)))return Error(error,cap,line,"output/kernel path collision");
    if(c.mode==BootMode::Chainload) {
        if(!c.nextKernel[0])return Error(error,cap,line,"NextKernel is required in CHAINLOAD");
        if(!strcmp(c.nextKernel,"/WIFIBOOT.IMG"))return Error(error,cap,line,"next kernel may refer to loader");
    }
    return ParseConfig(network,c.network,error,cap);
}
