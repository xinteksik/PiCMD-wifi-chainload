// SPDX-License-Identifier: GPL-3.0-or-later
#include "rtc_fatfs.h"
#include "ff.h"
#include <stdio.h>
#include <string.h>
static bool Path(const char* relative,char output[104]) {
    if(!relative||relative[0]!='/'||strlen(relative)>80)return false;
    snprintf(output,104,"SD:%s",relative);return true;
}
static RtcRead Read(const char* name,char* bytes,u32 capacity,u32* length) {
    char path[104];*length=0;if(!Path(name,path))return RtcRead::Error;
    FILINFO info;FRESULT state=f_stat(path,&info);
    if(state==FR_NO_FILE||state==FR_NO_PATH)return RtcRead::Missing;
    if(state!=FR_OK||(info.fattrib&AM_DIR))return RtcRead::Error;
    if(info.fsize>capacity)return RtcRead::TooLarge;
    FIL f;if(f_open(&f,path,FA_READ)!=FR_OK)return RtcRead::Error;
    UINT got=0;bool ok=f_read(&f,bytes,(UINT)info.fsize,&got)==FR_OK&&got==info.fsize;
    if(f_close(&f)!=FR_OK)ok=false;
    if(!ok)return RtcRead::Error;
    *length=got;return RtcRead::Ok;
}
static bool Write(const char* name,const char* bytes,u32 length) {
    char path[104];if(!Path(name,path))return false;
    FIL f;if(f_open(&f,path,FA_WRITE|FA_CREATE_NEW)!=FR_OK)return false;
    UINT written=0;bool ok=f_write(&f,bytes,length,&written)==FR_OK&&written==length;
    if(f_sync(&f)!=FR_OK)ok=false;
    if(f_close(&f)!=FR_OK)ok=false;
    return ok;
}
static bool Remove(const char* name) {
    char path[104];if(!Path(name,path))return false;
    FRESULT result=f_unlink(path);return result==FR_OK||result==FR_NO_FILE;
}
static bool Rename(const char* from,const char* to) {
    char source[104],target[104];return Path(from,source)&&Path(to,target)&&f_rename(source,target)==FR_OK;
}
const RtcFileOps& FatfsRtcOps(){static const RtcFileOps ops={Read,Write,Remove,Rename};return ops;}
