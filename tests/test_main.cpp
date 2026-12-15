// Host regression tests: complete simulated DHCP -> ARP -> NTP exchange.
#include "config.h"
#include "ntpclient.h"
#include "firmware.h"
#include "json.h"
#include "radio_profile.h"
#include "sha1.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <deque>
#include <vector>
#include <string>
#include <algorithm>

static unsigned checks;
#define CHECK(x) do { ++checks; if(!(x)){fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);} } while(0)
using Bytes=std::vector<u8>;
static void P16(u8* p,u16 n){p[0]=(u8)(n>>8);p[1]=(u8)n;}
static void P32(u8* p,u32 n){p[0]=(u8)(n>>24);p[1]=(u8)(n>>16);p[2]=(u8)(n>>8);p[3]=(u8)n;}
static u16 G16(const u8* p){return (p[0]<<8)|p[1];}
static u32 Checksum(const u8* p,size_t size){u32 n=0;while(size>1){n+=G16(p);p+=2;size-=2;}if(size)n+=(u32)*p<<8;while(n>>16)n=(n&65535)+(n>>16);return (u16)~n;}
static const u8 ourMac[]={2,3,4,5,6,7},routerMac[]={2,8,9,10,11,12},ourIP[]={192,168,1,100},routerIP[]={192,168,1,1},ntpIP[]={162,159,200,1};
enum Fault { NONE, SILENCE, BAD_DHCP, DHCP_NAK, DUPLICATE_OFFER, WRONG_ACK, BAD_ARP, UNSYNC, STRATUM_ZERO, BAD_TOKEN, BAD_NTP_LENGTH, BAD_CHECKSUM, BAD_IP_LENGTH, BAD_FRAGMENT, BAD_VERSION, BAD_TIME, ZERO_TIME, LARGE_OFFER, NTP_ERA1, BAD_DESTINATION, NO_GATEWAY, BAD_MASK, LARGE_IHL, BAD_UDP_CHECKSUM, WITH_UDP_CHECKSUM, LOST_FIRST_NTP };
static Fault fault;
static std::deque<Bytes> inbox;
static u32 tick;
static std::vector<std::string> stages;
static unsigned sends;
static unsigned ntpSends;
static u32 Clock(){u32 t=tick;tick+=1000;return t;}
static void Event(const char* stage,const char*){stages.push_back(stage);}
static void Rechecksum(Bytes& frame){frame[24]=frame[25]=0;P16(frame.data()+24,(u16)Checksum(frame.data()+14,(frame[14]&15)*4));}
static Bytes Udp(const Bytes& data,u16 source,u16 destination,const u8* src,const u8* dst) {
    Bytes frame(42+data.size(),0);memcpy(frame.data(),ourMac,6);memcpy(frame.data()+6,routerMac,6);P16(frame.data()+12,0x0800);
    u8* ip=frame.data()+14;ip[0]=0x45;P16(ip+2,(u16)(28+data.size()));ip[8]=64;ip[9]=17;memcpy(ip+12,src,4);memcpy(ip+16,dst,4);
    P16(ip+20,source);P16(ip+22,destination);P16(ip+24,(u16)(8+data.size()));memcpy(ip+28,data.data(),data.size());Rechecksum(frame);return frame;
}
static Bytes DhcpReply(const u8* request,u8 kind) {
    Bytes data(fault==LARGE_OFFER?1000:270,0);data[0]=2;data[1]=1;data[2]=6;
    memcpy(data.data()+4,request+4,4);memcpy(data.data()+16,ourIP,4);memcpy(data.data()+28,ourMac,6);P32(data.data()+236,0x63825363);
    unsigned n=240;data[n++]=53;data[n++]=1;data[n++]=kind;
    data[n++]=54;data[n++]=4;memcpy(data.data()+n,routerIP,4);n+=4;
    data[n++]=1;data[n++]=4;P32(data.data()+n,fault==BAD_MASK?0xff00ff00:0xffffff00);n+=4;
    if(fault!=NO_GATEWAY){data[n++]=3;data[n++]=4;memcpy(data.data()+n,routerIP,4);n+=4;}
    data[n++]=255;
    if(fault==BAD_DHCP){data.resize(242);data[240]=53;data[241]=8;}
    if(fault==WRONG_ACK&&kind==5)data[16]++;
    return Udp(data,67,68,routerIP,ourIP);
}
static bool Send(const u8* frame,u32 size) {
    ++sends;if(fault==SILENCE)return true;
    CHECK(size>=42);
    if(G16(frame+12)==0x0806) {
        Bytes reply(60,0);memcpy(reply.data(),ourMac,6);memcpy(reply.data()+6,routerMac,6);P16(reply.data()+12,0x0806);
        u8* a=reply.data()+14;P16(a,1);P16(a+2,0x0800);a[4]=6;a[5]=4;P16(a+6,2);
        memcpy(a+8,routerMac,6);memcpy(a+14,routerIP,4);memcpy(a+18,ourMac,6);memcpy(a+24,ourIP,4);
        if(fault==BAD_ARP)a[24]++;
        inbox.push_back(reply);return true;
    }
    CHECK(G16(frame+12)==0x0800);
    CHECK(Checksum(frame+14,20)==0);
    const u8* udp=frame+34;u16 destination=G16(udp+2);
    Bytes txPseudo(frame+26,frame+34);txPseudo.push_back(0);txPseudo.push_back(17);txPseudo.push_back(udp[4]);txPseudo.push_back(udp[5]);
    txPseudo.insert(txPseudo.end(),udp,udp+G16(udp+4));CHECK(Checksum(txPseudo.data(),txPseudo.size())==0);
    if(destination==67) {
        const u8* req=udp+8;u8 requestType=req[242];
        if(requestType==3&&fault==DUPLICATE_OFFER)inbox.push_back(DhcpReply(req,2));
        inbox.push_back(DhcpReply(req,requestType==1?2:fault==DHCP_NAK?6:5));return true;
    }
    CHECK(destination==123);
    if(fault==LOST_FIRST_NTP&&++ntpSends==1)return true;
    const u8* req=udp+8;Bytes data(48,0);data[0]=0x24;data[1]=2;
    memcpy(data.data()+24,req+40,8);
    u64 utc=fault==NTP_ERA1?2208988800ull:1797336000ull;
    P32(data.data()+32,(u32)(utc+2208988800ull));P32(data.data()+40,(u32)(utc+2208988800ull));P32(data.data()+44,0x80000000u);
    if(fault==UNSYNC)data[0]|=0xc0;
    if(fault==STRATUM_ZERO)data[1]=0;
    if(fault==BAD_TOKEN)data[24]^=1;
    if(fault==BAD_VERSION)data[0]=0x14;
    if(fault==BAD_TIME)P32(data.data()+40,2208988800u);
    if(fault==ZERO_TIME)memset(data.data()+40,0,8);
    if(fault==BAD_NTP_LENGTH)data.resize(47);
    Bytes reply=Udp(data,123,G16(udp),frame+30,ourIP);
    if(fault==BAD_CHECKSUM)reply[24]^=1;
    if(fault==BAD_IP_LENGTH){P16(reply.data()+16,65535);Rechecksum(reply);}
    if(fault==BAD_FRAGMENT){P16(reply.data()+20,0x2000);Rechecksum(reply);}
    if(fault==BAD_DESTINATION){reply[30]++;Rechecksum(reply);}
    if(fault==BAD_UDP_CHECKSUM)P16(reply.data()+40,0x1234);
    if(fault==WITH_UDP_CHECKSUM){
        Bytes pseudo(reply.begin()+26,reply.begin()+34);pseudo.push_back(0);pseudo.push_back(17);pseudo.push_back(reply[38]);pseudo.push_back(reply[39]);
        pseudo.insert(pseudo.end(),reply.begin()+34,reply.end());P16(reply.data()+40,(u16)Checksum(pseudo.data(),pseudo.size()));
    }
    if(fault==LARGE_IHL){reply.insert(reply.begin()+34,4,0);reply[14]=0x46;P16(reply.data()+16,(u16)(reply.size()-14));Rechecksum(reply);}
    inbox.push_back(reply);return true;
}
static bool Receive(u8* out,u32 capacity,u32* length) {
    if(inbox.empty())return false;
    Bytes b=inbox.front();inbox.pop_front();CHECK(b.size()<=capacity);memcpy(out,b.data(),b.size());*length=(u32)b.size();return true;
}
static NtpResult Run(Fault f,bool expect,const char* error="",u32 initialTick=0,const char* server="162.159.200.1",u32 timeout=100) {
    fault=f;tick=initialTick;inbox.clear();stages.clear();sends=0;ntpSends=0;NtpResult result;
    NetFrameIO io={Send,Receive};bool ok=NtpFetch(io,Clock,Event,ourMac,server,timeout,result);
    CHECK(ok==expect);if(!expect)CHECK(!strcmp(result.error,error));
    if(expect){CHECK(!memcmp(result.ip,ourIP,4));CHECK(result.stratum==2);CHECK(result.fraction==0x80000000u);CHECK(std::find(stages.begin(),stages.end(),"NTP")!=stages.end());}
    return result;
}
static void NetworkTests() {
    CHECK(Run(NONE,true).unixSeconds==1797336000ull);
    CHECK(Run(NTP_ERA1,true).unixSeconds==2208988800ull);
    Run(NONE,true,"",0,"192.168.1.1");
    Run(LOST_FIRST_NTP,true,"",0,"162.159.200.1",5000);CHECK(ntpSends==2);
    Run(NONE,true,"",0xffff0000u); // deadlines survive microsecond timer wrap
    Run(LARGE_OFFER,true);Run(DUPLICATE_OFFER,true);Run(LARGE_IHL,true);Run(WITH_UDP_CHECKSUM,true);
    Run(SILENCE,false,"DHCP_OFFER_TIMEOUT");Run(BAD_DHCP,false,"DHCP_OFFER_TIMEOUT");
    Run(DHCP_NAK,false,"DHCP_NAK");Run(WRONG_ACK,false,"DHCP_ACK_TIMEOUT");Run(BAD_ARP,false,"ARP_TIMEOUT");
    Run(NO_GATEWAY,false,"DHCP_NO_GATEWAY");Run(BAD_MASK,false,"DHCP_INVALID_OR_MISSING_MASK");
    Run(STRATUM_ZERO,false,"NTP_KISS_OF_DEATH");
    for(Fault f:{UNSYNC,BAD_TOKEN,BAD_NTP_LENGTH,BAD_CHECKSUM,BAD_IP_LENGTH,BAD_FRAGMENT,BAD_VERSION,BAD_TIME,ZERO_TIME,BAD_DESTINATION,BAD_UDP_CHECKSUM})Run(f,false,"NTP_TIMEOUT");
    NtpResult r;NetFrameIO io={Send,Receive};CHECK(!NtpFetch(io,Clock,Event,ourMac,"pool.ntp.org",100,r));CHECK(!strcmp(r.error,"INVALID_NTP_SERVER"));
    CHECK(!NtpFetch(io,Clock,Event,ourMac,"1.2.3.4",0,r));
}
static void ConfigTests() {
    Config c;char error[160];
    const char* text="WiFiSSID = \"Home Network\"\r\nWiFiPassword = \"a b#c//d=e\\f\"\nWiFiCountry = CZ\n";
    CHECK(ParseConfig(text,c,error,sizeof(error)));CHECK(!strcmp(c.ssid,"Home Network"));CHECK(!strcmp(c.password,"a b#c//d=e\\f"));
    CHECK(c.utcOffset==60&&c.dstOffset==60&&!strcmp(c.dstRule,"EU"));
    CHECK(ParseConfig("WiFiSSID = Home Network\nWiFiPassword = password with spaces",c,error,sizeof(error)));CHECK(!strcmp(c.ssid,"Home Network"));
    CHECK(!ParseConfig("WiFiSSID=SSID\nWiFiPassword=Password",c,error,sizeof(error)));
    CHECK(!ParseConfig("WiFiSSID=\"unclosed",c,error,sizeof(error)));CHECK(!strstr(error,"unclosed"));
    CHECK(!ParseConfig("WiFiEnabled=2",c,error,sizeof(error)));
    CHECK(!ParseConfig("UTCOffsetMinutes=999999999999999999999",c,error,sizeof(error)));
    CHECK(!ParseConfig("WiFiCountry=cz",c,error,sizeof(error)));
    CHECK(!ParseConfig("NTPServer=pool.ntp.org",c,error,sizeof(error)));
    CHECK(!ParseConfig("WiFiPasword=supersecret",c,error,sizeof(error)));CHECK(!strstr(error,"supersecret"));
    CHECK(ParseConfig("WiFiEnabled=0",c,error,sizeof(error)));
    CHECK(ParseConfig("\xef\xbb\xbfWiFiEnabled=0",c,error,sizeof(error)));
    CHECK(ParseConfig("NTPServer=",c,error,sizeof(error)));
    std::string longest="WiFiSSID="+std::string(32,'S')+"\nWiFiPassword="+std::string(63,'p');CHECK(ParseConfig(longest.c_str(),c,error,sizeof(error)));
    longest+='p';CHECK(!ParseConfig(longest.c_str(),c,error,sizeof(error)));
    u8 ip[4];CHECK(ParseIPv4("255.255.255.255",ip));
    for(const char* s:{"","1.2.3","1.2.3.256","1.2.3.4x","1.2.3.4.5","0000.1.1.1","-1.1.1.1"})CHECK(!ParseIPv4(s,ip));
}
static void CalendarTests() {
    NtpDateTime d=NtpLocalTime(1711846799ull,60,"EU",60); // 2024-03-31 00:59:59 UTC
    CHECK(d.hours==1&&d.minutes==59&&d.seconds==59);
    d=NtpLocalTime(1711846800ull,60,"EU",60);CHECK(d.hours==3&&d.minutes==0);
    d=NtpLocalTime(1729990799ull,60,"EU",60);CHECK(d.hours==2&&d.minutes==59);
    d=NtpLocalTime(1729990800ull,60,"EU",60);CHECK(d.hours==2&&d.minutes==0);
    d=NtpCalendar(1709164800ull);CHECK(d.year==2024&&d.month==2&&d.day==29);
    d=NtpLocalTime(1711846800ull,60,"OFF",60);CHECK(d.hours==2);
    d=NtpCalendar(-1);CHECK(d.year==1969&&d.month==12&&d.day==31&&d.seconds==59);
    // US spring transition and AU summer/winter.
    d=NtpLocalTime(1710054000ull,-300,"US",60);CHECK(d.hours==3);
    d=NtpLocalTime(1704067200ull,600,"AU",60);CHECK(d.hours==11);
    d=NtpLocalTime(1719792000ull,600,"AU",60);CHECK(d.hours==10);
}
static void FirmwareAndJsonTests() {
    CHECK(Crc32((const u8*)"123456789",9)==0xcbf43926u);CHECK(Wpa2PskSelfTest());
    u8 b[64]={};const char* text="# comment\r\n a=1 \n b=2\n";memcpy(b,text,strlen(text));u32 n=PackWifiNvram(b,(u32)strlen(text),sizeof(b));
    CHECK(n==16);CHECK(!memcmp(b,"a=1\0b=2\0",8));CHECK(b[12]==3&&b[14]==0xfc);
    u8 tiny[8]={};memcpy(tiny,"abcd",4);CHECK(!PackWifiNvram(tiny,4,7));CHECK(tiny[7]==0);
    char out[128];Json j(out,sizeof(out));j.String("quote\" slash\\ line\n");CHECK(j.Ok());CHECK(!strcmp(out,"\"quote\\\" slash\\\\ line\\u000a\""));
    Json utf8(out,sizeof(out));utf8.String("\xc4\x8c" "esk\xc3\xa1");CHECK(!strcmp(out,"\"\xc4\x8c" "esk\xc3\xa1\""));
    Json invalid(out,sizeof(out));invalid.String("\xff");CHECK(!strcmp(out,"\"\\u00ff\""));
    Json partial(out,sizeof(out));partial.String("\xe2");CHECK(partial.Ok());
    char small[3];Json limited(small,sizeof(small));limited.String("abc");CHECK(!limited.Ok());
}
static void RadioProfileTests() {
    const u32 pi3b=0x00a02082,pi3a=0x029020e0,zero2=0x02902120;
    const RadioProfile* b=RadioMatch(pi3b,43430,1);
    const RadioProfile* s=RadioMatch(zero2,43430,1);
    const RadioProfile* p=RadioMatch(zero2,43430,2);
    CHECK(b&&s&&p);CHECK(!strcmp(b->firmwareBase,"brcmfmac43430-sdio"));
    CHECK(!strcmp(s->firmwareBase,"brcmfmac43436s-sdio")&&!s->externalClm);
    CHECK(!strcmp(p->firmwareBase,"brcmfmac43436-sdio")&&p->externalClm);
    CHECK(b!=s);CHECK(!RadioMatch(pi3b,43430,2));
    CHECK(!RadioMatch(zero2,43430,0));CHECK(!RadioMatch(zero2,43430,3));
    CHECK(!RadioMatch(zero2,0x4345,6));CHECK(!RadioMatch(zero2,43439,1));
    CHECK(RadioMatch(pi3a,0x4345,6));CHECK(!RadioMatch(pi3a,43430,1));
    CHECK(RadioCandidate(zero2,0)==s);CHECK(RadioCandidate(zero2,1)==p);CHECK(!RadioCandidate(zero2,2));
    CHECK(!RadioCandidate(pi3b,1));CHECK(!RadioCandidate(0x009000c1,0)); // Zero W deferred
    CHECK(!RadioCandidate(0x00002120,0));CHECK(!RadioCandidate(0x00a03111,0)); // old revision format / Pi 4
}
int main(){ConfigTests();CalendarTests();FirmwareAndJsonTests();RadioProfileTests();NetworkTests();printf("PASS: %u checks, including full DHCP/ARP/NTP simulations\n",checks);}
