// SPDX-License-Identifier: GPL-3.0-or-later
// SD-only FatFs glue; no USB subsystem is linked into this diagnostic.
#include "diskio.h"
#include "wifi_sdio.h"
static CEMMCDevice* device;
void disk_setEMM(CEMMCDevice* d){device=d;}
DSTATUS disk_initialize(BYTE drive){return drive||!device||WifiSdio_IsOnWlanRoute()?STA_NOINIT:0;}
DSTATUS disk_status(BYTE drive){return disk_initialize(drive);}
DRESULT disk_read(BYTE drive,BYTE* data,DWORD sector,UINT count) {
    if(disk_status(drive)||!data||!count)return RES_NOTRDY;
    return device->DoRead(data,(size_t)count*512,sector)==(int)(count*512)?RES_OK:RES_ERROR;
}
DRESULT disk_write(BYTE drive,const BYTE* data,DWORD sector,UINT count) {
    if(disk_status(drive)||!data||!count)return RES_NOTRDY;
    return device->DoWrite((u8*)data,(size_t)count*512,sector)==(int)(count*512)?RES_OK:RES_ERROR;
}
DRESULT disk_ioctl(BYTE drive,BYTE cmd,void*) {
    if(disk_status(drive))return RES_NOTRDY;
    // Driver is synchronous; DoWrite waits for transfer completion.
    return cmd==CTRL_SYNC?RES_OK:RES_PARERR;
}
