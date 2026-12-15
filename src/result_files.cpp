#include "result_files.h"
#include "ff.h"
#include <stdio.h>
#include <string.h>
static bool Save(const char* path,const void* data,UINT size,BYTE mode) {
    FIL file;if(f_open(&file,path,FA_WRITE|mode)!=FR_OK)return false;
    UINT written=0;bool ok=f_write(&file,data,size,&written)==FR_OK&&written==size;
    if(f_sync(&file)!=FR_OK)ok=false;
    if(f_close(&file)!=FR_OK)ok=false;
    return ok;
}
bool ResultFiles::Begin(bool writeResults) {
    enabled=writeResults;started=false;path[0]=0;
    if(!enabled)return true;
    FRESULT r=f_mkdir("SD:/results");if(r!=FR_OK&&r!=FR_EXIST)return false;
    for(u32 n=1;n<100000000;++n) {
        snprintf(path,sizeof(path),"SD:/results/%08lu",(unsigned long)n);
        r=f_mkdir(path);if(r==FR_OK){started=true;return true;}if(r!=FR_EXIST)return false;
    }
    return false;
}
bool ResultFiles::SaveSummary(const char* json,u32 size,bool initial) {
    if(!enabled)return true;
    if(!started||!json||!size)return false;
    char file[160];snprintf(file,sizeof(file),"%s/%s",path,initial?"started.json":"summary.json");
    return Save(file,json,size,FA_CREATE_NEW);
}
bool ResultFiles::StorageCheck(const char* filename,const char* expected) {
    if(!enabled)return true;
    if(!started||!filename||!expected)return false;
    if(strcmp(filename,"before.txt")&&strcmp(filename,"after.txt"))return false;
    size_t size=strlen(expected);if(!size||size>256)return false;
    char file[160];snprintf(file,sizeof(file),"%s/%s",path,filename);
    if(!Save(file,expected,(UINT)size,FA_CREATE_ALWAYS))return false;
    FIL input;if(f_open(&input,file,FA_READ)!=FR_OK)return false;
    char got[257];UINT read=0;bool ok=f_read(&input,got,sizeof(got),&read)==FR_OK&&read==size&&!memcmp(got,expected,size);
    if(f_close(&input)!=FR_OK)ok=false;
    return ok;
}
