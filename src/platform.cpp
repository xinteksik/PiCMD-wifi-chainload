// SPDX-License-Identifier: GPL-3.0-or-later
#include "platform.h"
#include "radio_profile.h"
#include "indicator.h"
#include <string.h>
extern "C" {
#include "rpi-gpio.h"
#include "rpi-aux.h"
#include "cache.h"
#include "startup.h"
}
#include "rpihardware.h"
#include "xga_font_data.h"

u32 PlatformNow(){return read32(ARM_SYSTIMER_CLO);}
u64 PlatformNow64(){u32 hi,lo,next;do{hi=read32(ARM_SYSTIMER_CHI);lo=read32(ARM_SYSTIMER_CLO);next=read32(ARM_SYSTIMER_CHI);}while(hi!=next);return ((u64)hi<<32)|lo;}
void PlatformInit() {
    RPI_AuxMiniUartInit(115200,8);
    enable_MMU_and_IDCaches();_enable_unaligned_access();
}
BoardInfo PlatformBoard() {
    BoardInfo b={};b.model="Unknown/unsupported";
    RPI_PropertyInit();RPI_PropertyAddTag(TAG_GET_BOARD_REVISION);RPI_PropertyAddTag(TAG_GET_BOARD_SERIAL);RPI_PropertyProcess();
    rpi_mailbox_property_t* p=RPI_PropertyGet(TAG_GET_BOARD_REVISION);
    if(p&&p->byte_length>=4)b.revision=(u32)p->data.buffer_32[0];
    p=RPI_PropertyGet(TAG_GET_BOARD_SERIAL);
    if(p&&p->byte_length>=8){b.serialLow=(u32)p->data.buffer_32[0];b.serialHigh=(u32)p->data.buffer_32[1];}
    if(b.revision&(1u<<23)) {
        switch((b.revision>>4)&255) {
        case 8:b.model="Raspberry Pi 3 Model B";b.supported=true;break;
        case 13:b.model="Raspberry Pi 3 Model B+";b.supported=true;break;
        case 14:b.model="Raspberry Pi 3 Model A+";b.supported=true;break;
        case 9:b.model="Raspberry Pi Zero";break;
        case 12:b.model="Raspberry Pi Zero W";break;
        case 18:b.model="Raspberry Pi Zero 2 W";break;
        case 17:b.model="Raspberry Pi 4 Model B";break;
        case 19:b.model="Raspberry Pi 400";break;
        case 23:b.model="Raspberry Pi 5";break;
        }
    }
    b.supported=RadioCandidate(b.revision,0)!=0;
    return b;
}
void PlatformPrepareWifi(const BoardInfo& board) {
    if(((board.revision>>4)&255)==18) {
        // Zero 2 W WL_ON is a direct GPIO (41), unlike Pi 3's expander path.
        // Do not pulse/reset the radio or change the shared SD pins here.
        RPI_SetGpioHi(RPI_GPIO41);RPI_SetGpioOutput(RPI_GPIO41);
        delay_us(150000);
    }
}
static LedProfile indicator={LedBackend::None,0,false};
static bool indicatorReady;
static void SetIndicator(bool illuminated) {
    if(!indicatorReady)return;
    if(indicator.backend==LedBackend::VirtualGpio)RPI_GpioVirtSetLed(illuminated?1:0);
    else {
        rpi_gpio_pin_t gpio=(rpi_gpio_pin_t)indicator.pin;
        if(IndicatorLevel(indicator,illuminated))RPI_SetGpioHi(gpio);else RPI_SetGpioLo(gpio);
    }
    DataSyncBarrier();
}
bool PlatformIndicatorBegin(const BoardInfo& board) {
    indicator=IndicatorForBoard(board.revision);
    indicatorReady=false;
    if(indicator.backend==LedBackend::VirtualGpio) {
        RPI_GpioVirtInit();
        indicatorReady=RPI_GpioVirtGetAddress()!=0;
    }else if(indicator.backend==LedBackend::Gpio) {
        // Set the output latch before changing direction, avoiding a false off pulse.
        rpi_gpio_pin_t gpio=(rpi_gpio_pin_t)indicator.pin;
        if(IndicatorLevel(indicator,true))RPI_SetGpioHi(gpio);else RPI_SetGpioLo(gpio);
        RPI_SetGpioOutput(gpio);indicatorReady=true;
    }
    SetIndicator(true);
    return indicatorReady;
}
[[noreturn]] void PlatformCompleteAndHalt() {
    // Called only after final f_sync/f_close and filesystem unmount. These
    // flashes mean "result saved / safe to remove power", including saved FAIL.
    // Errors before that point keep the indicator steadily on.
    if(indicatorReady) {
        for(unsigned i=0;i<3;++i){SetIndicator(false);delay_us(200000);SetIndicator(true);delay_us(200000);}
        SetIndicator(false);
        // The Pi 3B virtual GPIO update is asynchronous in firmware.
        delay_us(50000);
    }
    // No reset/watchdog poweroff sequence: it would reboot firmware, access SD
    // again and possibly relight the LED. The board remains electrically powered.
    DataSyncBarrier();_disable_interrupts();
    for(;;)asm volatile("wfi");
}
static volatile u8* pixels;
static u32 pitch,width,height,row;
static bool Value(rpi_mailbox_tag_t tag,u32* a,u32* b=0) {
    rpi_mailbox_property_t* p=RPI_PropertyGet(tag);if(!p||p->byte_length<(b?8:4))return false;
    *a=(u32)p->data.buffer_32[0];if(b)*b=(u32)p->data.buffer_32[1];return true;
}
void ConsoleInit() {
    RPI_PropertyInit();RPI_PropertyAddTag(TAG_SET_PHYSICAL_SIZE,1024,768);
    RPI_PropertyAddTag(TAG_SET_VIRTUAL_SIZE,1024,768);RPI_PropertyAddTag(TAG_SET_DEPTH,32);
    RPI_PropertyAddTag(TAG_SET_PIXEL_ORDER,1);RPI_PropertyAddTag(TAG_ALLOCATE_BUFFER,4096);RPI_PropertyAddTag(TAG_GET_PITCH);
    RPI_PropertyProcess();u32 address=0,size=0,depth=0;
    if(!Value(TAG_ALLOCATE_BUFFER,&address,&size)||!Value(TAG_GET_PITCH,&pitch)||!Value(TAG_SET_PHYSICAL_SIZE,&width,&height)||!Value(TAG_SET_DEPTH,&depth))return;
    if(!address||depth!=32||width>2048||height>2048||pitch<width*4||size<(u64)pitch*height)return;
    pixels=(volatile u8*)(address&0x3fffffffu);
    for(u32 y=0;y<height;++y)for(u32 x=0;x<width;++x)((volatile u32*)(pixels+y*pitch))[x]=0;
}
void ConsoleLine(const char* text) {
    if(!pixels)return;
    if((row+1)*16>height) {
        for(u32 y=0;y<height-16;++y)for(u32 x=0;x<width*4;++x)pixels[y*pitch+x]=pixels[(y+16)*pitch+x];
        --row;
    }
    for(u32 y=row*16;y<(row+1)*16;++y)for(u32 x=0;x<width;++x)((volatile u32*)(pixels+y*pitch))[x]=0;
    u32 column=0;
    while(*text&&column<width/8) {
        u8 c=(u8)*text++;
        for(u32 y=0;y<16;++y){u8 bits=avpriv_vga16_font[(u32)c*16+y];for(u32 x=0;x<8;++x)
            ((volatile u32*)(pixels+(row*16+y)*pitch))[column*8+x]=(bits&(128>>x))?0x00ffffff:0;}
        ++column;
    }
    ++row;DataSyncBarrier();
}
// Boot code references this vector even though the runner never enables IRQs.
extern "C" void InterruptHandler(){for(;;)asm volatile("wfi");}
extern "C" void usDelay(unsigned us){delay_us(us);}
