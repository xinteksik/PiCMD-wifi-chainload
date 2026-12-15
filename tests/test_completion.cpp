// Completion contract: never invite SD removal before persistence/unmount.
#include "completion.h"
#include "indicator.h"
#include <stdio.h>
#include <stdlib.h>
#include <string>
static unsigned checks;
#define CHECK(x) do{++checks;if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static std::string calls;
static bool saveOk,unmountOk,saved,unmounted,ready,halted;
static bool Save(){calls+='S';saved=saveOk;return saved;}
static bool Unmount(){calls+='U';CHECK(saved);unmounted=unmountOk;return unmounted;}
static void Ready(){calls+='R';CHECK(saved&&unmounted);ready=true;}
static void Halt(){calls+='H';CHECK(saved&&unmounted&&ready);halted=true;}
static void Reset(bool save,bool unmount){calls.clear();saveOk=save;unmountOk=unmount;saved=unmounted=ready=halted=false;}
int main() {
    CompletionOps ops={Save,Unmount,Ready,Halt};
    Reset(true,true);CHECK(CompleteRun(ops)==CompletionResult::Completed);CHECK(calls=="SURH");CHECK(halted);
    Reset(false,true);CHECK(CompleteRun(ops)==CompletionResult::SaveFailed);CHECK(calls=="S");CHECK(!unmounted&&!ready&&!halted);
    Reset(true,false);CHECK(CompleteRun(ops)==CompletionResult::UnmountFailed);CHECK(calls=="SU");CHECK(!ready&&!halted);
    for(unsigned missing=0;missing<4;++missing) {
        Reset(true,true);CompletionOps invalid=ops;
        if(missing==0)invalid.saveSummary=0;
        if(missing==1)invalid.unmount=0;
        if(missing==2)invalid.announceReady=0;
        if(missing==3)invalid.halt=0;
        CHECK(CompleteRun(invalid)==CompletionResult::InvalidOperations);CHECK(calls.empty());
    }
    LedProfile zero=IndicatorForBoard(0x02902120);
    CHECK(zero.backend==LedBackend::Gpio&&zero.pin==29&&zero.activeLow);
    CHECK(!IndicatorLevel(zero,true)&&IndicatorLevel(zero,false));
    for(u32 revision:{0x029020e0u,0x00a020d3u}) {
        LedProfile plus=IndicatorForBoard(revision);
        CHECK(plus.backend==LedBackend::Gpio&&plus.pin==29&&!plus.activeLow);
        CHECK(IndicatorLevel(plus,true)&&!IndicatorLevel(plus,false));
    }
    LedProfile pi3b=IndicatorForBoard(0x00a02082);
    CHECK(pi3b.backend==LedBackend::VirtualGpio&&pi3b.pin==0&&!pi3b.activeLow);
    CHECK(IndicatorLevel(pi3b,true)&&!IndicatorLevel(pi3b,false));
    CHECK(IndicatorForBoard(0x00a03111).backend==LedBackend::None); // Pi 4: no accidental GPIO writes
    CHECK(IndicatorForBoard(0).backend==LedBackend::None);
    CHECK(IndicatorForBoard(0x009000c1).backend==LedBackend::None); // Zero W deferred
    printf("PASS: %u completion-order and LED-mapping checks\n",checks);
}
