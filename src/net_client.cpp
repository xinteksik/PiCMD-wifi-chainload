// SPDX-License-Identifier: GPL-3.0-or-later
// Bounded IPv4/DHCP/ARP/SNTP client. No emulator or platform headers.
#include "ntpclient.h"
#include <string.h>

namespace {
u16 Get16(const u8* p){return (u16)((p[0]<<8)|p[1]);}
u32 Get32(const u8* p){return ((u32)p[0]<<24)|((u32)p[1]<<16)|((u32)p[2]<<8)|p[3];}
void Put16(u8* p,u16 v){p[0]=(u8)(v>>8);p[1]=(u8)v;}
void Put32(u8* p,u32 v){p[0]=(u8)(v>>24);p[1]=(u8)(v>>16);p[2]=(u8)(v>>8);p[3]=(u8)v;}
u32 Sum(const u8* p,u32 n,u32 sum=0){while(n>1){sum+=Get16(p);p+=2;n-=2;}if(n)sum+=(u32)*p<<8;return sum;}
u16 Finish(u32 s){while(s>>16)s=(s&65535)+(s>>16);return (u16)~s;}
bool Nonzero(const u8* p,u32 n){while(n--)if(*p++)return true;return false;}
bool UnicastIP(const u8* ip){return ip[0]!=0&&ip[0]!=127&&ip[0]<224&&Get32(ip)!=0xffffffffu;}
struct Udp { const u8* ip; const u8* data;u32 size;u16 source,destination; };
bool DecodeUdp(const u8* frame,u32 length,Udp& out) {
    if(length<42||Get16(frame+12)!=0x0800)return false;
    const u8* ip=frame+14;u32 ihl=(ip[0]&15u)*4;
    if((ip[0]>>4)!=4||ihl<20||ihl+8>length-14||ip[9]!=17)return false;
    u32 total=Get16(ip+2);
    if(total<ihl+8||total>length-14||(Get16(ip+6)&0x3fff)||Finish(Sum(ip,ihl))!=0)return false;
    const u8* udp=ip+ihl;u32 n=Get16(udp+4);
    if(n<8||n!=total-ihl)return false;
    if(Get16(udp+6)) {
        u8 pseudo[4]={0,17,(u8)(n>>8),(u8)n};
        if(Finish(Sum(udp,n,Sum(pseudo,4,Sum(ip+12,8))))!=0)return false;
    }
    out.ip=ip;out.data=udp+8;out.size=n-8;out.source=Get16(udp);out.destination=Get16(udp+2);return true;
}
class Client {
    const NetFrameIO& io;NetClockFn now;NetEventFn event;const u8* mac;u32 timeout;
    NtpResult& result;u8 rx[2048];
    bool Expired(u32 deadline){return (s32)(now()-deadline)>=0;}
    u32 Deadline(){return now()+timeout*1000;}
    void Stage(const char* s){if(event)event(s,"begin");}
    bool Fail(const char* s){result.error=s;if(event)event("FAIL",s);return false;}
    bool Receive(u32& n){n=0;if(!io.receive(rx,sizeof(rx),&n))return false;if(n>sizeof(rx)){++result.rejectedPackets;return false;}++result.rxPackets;return true;}
    bool Send(const u8* frame,u32 n){++result.txPackets;return io.send(frame,n);}
    bool SendUdp(const u8* destMac,const u8* srcIP,const u8* destIP,u16 srcPort,u16 destPort,const u8* data,u32 size) {
        u8 frame[512]={};u32 n=42+size;if(n>sizeof(frame))return false;
        memcpy(frame,destMac,6);memcpy(frame+6,mac,6);Put16(frame+12,0x0800);
        u8* ip=frame+14;ip[0]=0x45;Put16(ip+2,(u16)(28+size));Put16(ip+4,(u16)now());ip[8]=64;ip[9]=17;
        memcpy(ip+12,srcIP,4);memcpy(ip+16,destIP,4);Put16(ip+10,Finish(Sum(ip,20)));
        u8* udp=ip+20;Put16(udp,srcPort);Put16(udp+2,destPort);Put16(udp+4,(u16)(size+8));memcpy(udp+8,data,size);
        u8 pseudo[4]={0,17,(u8)((size+8)>>8),(u8)(size+8)};
        u16 check=Finish(Sum(udp,size+8,Sum(pseudo,4,Sum(ip+12,8))));Put16(udp+6,check?check:0xffff);
        return Send(frame,n<60?60:n);
    }
    bool Dhcp(u8 type,u32 xid,const u8* requested,const u8* server) {
        Stage(type==1?"DHCP_OFFER":"DHCP_ACK");
        u8 payload[300]={};payload[0]=1;payload[1]=1;payload[2]=6;Put32(payload+4,xid);Put16(payload+10,0x8000);
        memcpy(payload+28,mac,6);Put32(payload+236,0x63825363);u32 p=240;
        payload[p++]=53;payload[p++]=1;payload[p++]=type;
        if(type==3){payload[p++]=50;payload[p++]=4;memcpy(payload+p,requested,4);p+=4;payload[p++]=54;payload[p++]=4;memcpy(payload+p,server,4);p+=4;}
        payload[p++]=55;payload[p++]=3;payload[p++]=1;payload[p++]=3;payload[p++]=51;payload[p++]=255;
        const u8 broadcast[6]={255,255,255,255,255,255},zero[4]={};
        u32 deadline=Deadline(),next=now();
        while(!Expired(deadline)) {
            if(Expired(next)){if(!SendUdp(broadcast,zero,broadcast,68,67,payload,p))return Fail("DHCP_TX_FAILED");next=now()+1000000;}
            u32 n;Udp udp;if(!Receive(n))continue;
            if(!DecodeUdp(rx,n,udp)||udp.source!=67||udp.destination!=68||udp.size<240){++result.rejectedPackets;continue;}
            const u8* b=udp.data;
            if(b[0]!=2||b[1]!=1||b[2]!=6||Get32(b+4)!=xid||memcmp(b+28,mac,6)||Get32(b+236)!=0x63825363)continue;
            u8 msg=0,mask[4]={},router[4]={},sid[4]={};bool malformed=false;
            for(u32 i=240;i<udp.size;) {
                u8 opt=b[i++];if(opt==255)break;if(!opt)continue;
                if(i==udp.size){malformed=true;break;}u32 len=b[i++];if(len>udp.size-i){malformed=true;break;}
                if(opt==53&&len==1)msg=b[i];
                else if(opt==1&&len==4)memcpy(mask,b+i,4);
                else if(opt==3&&len>=4)memcpy(router,b+i,4);
                else if(opt==54&&len==4)memcpy(sid,b+i,4);
                i+=len;
            }
            if(malformed){++result.rejectedPackets;continue;}
            if(type==3&&msg==6&&!memcmp(sid,server,4))return Fail("DHCP_NAK");
            if(msg!=(type==1?2:5)||!UnicastIP(b+16)||!UnicastIP(sid))continue;
            if(type==3&&(memcmp(sid,server,4)||memcmp(b+16,requested,4)))continue;
            memcpy(result.ip,b+16,4);memcpy(result.dhcpServer,sid,4);
            if(Nonzero(mask,4))memcpy(result.mask,mask,4);
            if(Nonzero(router,4))memcpy(result.gateway,router,4);
            return true;
        }
        return Fail(type==1?"DHCP_OFFER_TIMEOUT":"DHCP_ACK_TIMEOUT");
    }
    bool Arp(const u8* target,u8* destMac) {
        Stage("ARP");u8 request[60]={};memset(request,255,6);memcpy(request+6,mac,6);Put16(request+12,0x0806);
        u8* a=request+14;Put16(a,1);Put16(a+2,0x0800);a[4]=6;a[5]=4;Put16(a+6,1);
        memcpy(a+8,mac,6);memcpy(a+14,result.ip,4);memcpy(a+24,target,4);
        u32 deadline=Deadline(),next=now();
        while(!Expired(deadline)) {
            if(Expired(next)){if(!Send(request,60))return Fail("ARP_TX_FAILED");next=now()+1000000;}
            u32 n;if(!Receive(n)||n<42||Get16(rx+12)!=0x0806)continue;
            a=rx+14;
            if(Get16(a)!=1||Get16(a+2)!=0x0800||a[4]!=6||a[5]!=4||Get16(a+6)!=2)continue;
            if(memcmp(a+14,target,4)||memcmp(a+24,result.ip,4)||memcmp(a+18,mac,6)||memcmp(a+8,rx+6,6)||(a[8]&1)||!Nonzero(a+8,6))continue;
            memcpy(destMac,a+8,6);return true;
        }
        return Fail("ARP_TIMEOUT");
    }
    bool Ntp(const u8* server,const u8* destMac) {
        Stage("NTP");u8 request[48]={};request[0]=0x23;
        u16 port=(u16)(49152+(now()&0x3fff));u32 deadline=Deadline(),next=now(),sent=0,attempt=0;
        while(!Expired(deadline)) {
            if(Expired(next)) {
                sent=now();++attempt;
                // Opaque per-request token; echoed verbatim as the originate timestamp.
                Put32(request+40,sent^Get32(mac+2)^0xa5c39e71u);Put32(request+44,attempt^0x7f4a19bdu);
                if(!SendUdp(destMac,result.ip,server,port,123,request,48))return Fail("NTP_TX_FAILED");
                // Public NTP endpoints must not be flooded; at most one retry per 2 s.
                next=now()+2000000;
            }
            u32 n;Udp udp;if(!Receive(n))continue;
            if(!DecodeUdp(rx,n,udp)||udp.source!=123||udp.destination!=port||memcmp(udp.ip+12,server,4)||memcmp(udp.ip+16,result.ip,4)||udp.size<48){++result.rejectedPackets;continue;}
            const u8* ntp=udp.data;u8 version=(ntp[0]>>3)&7;
            if((ntp[0]&7)!=4||(version!=3&&version!=4)||memcmp(ntp+24,request+40,8)){++result.rejectedPackets;continue;}
            if(ntp[1]==0)return Fail("NTP_KISS_OF_DEATH");
            if((ntp[0]>>6)==3||ntp[1]>15||!Nonzero(ntp+32,8)||!Nonzero(ntp+40,8)){++result.rejectedPackets;continue;}
            u32 sec=Get32(ntp+40);
            // Select the era in the documented 2020..2099 test range (2036 rollover).
            u64 extended=sec;if(sec<2208988800u)extended+=(1ull<<32);
            u64 unixTime=extended-2208988800ull;
            if(unixTime<1577836800ull||unixTime>=4102444800ull){++result.rejectedPackets;continue;}
            result.unixSeconds=unixTime;result.fraction=Get32(ntp+44);result.stratum=ntp[1];result.leap=ntp[0]>>6;
            result.sampleUs=now();result.rttUs=result.sampleUs-sent;return true;
        }
        return Fail("NTP_TIMEOUT");
    }
public:
    Client(const NetFrameIO& i,NetClockFn c,NetEventFn e,const u8* m,u32 t,NtpResult& r):io(i),now(c),event(e),mac(m),timeout(t),result(r){}
    bool Run(const char* serverText) {
        u8 server[4];if(!ParseIPv4(serverText,server)||!UnicastIP(server))return Fail("INVALID_NTP_SERVER");
        u32 xid=now()^Get32(mac+2)^0xc5a9971bu;
        if(!Dhcp(1,xid,0,0))return false;
        u8 offered[4],sid[4];memcpy(offered,result.ip,4);memcpy(sid,result.dhcpServer,4);
        if(!Dhcp(3,xid,offered,sid))return false;
        u32 mask=Get32(result.mask),inverse=~mask;
        if(!mask||(inverse&(inverse+1)))return Fail("DHCP_INVALID_OR_MISSING_MASK");
        bool same=(Get32(server)&mask)==(Get32(result.ip)&mask);
        if(!same&&!UnicastIP(result.gateway))return Fail("DHCP_NO_GATEWAY");
        u8 destMac[6];if(!Arp(same?server:result.gateway,destMac))return false;
        return Ntp(server,destMac);
    }
};
}
bool ParseIPv4(const char* text,u8 out[4]) {
    if(!text)return false;
    for(unsigned i=0;i<4;++i) {
        unsigned value=0,digits=0;while(*text>='0'&&*text<='9'){value=value*10+(*text++-'0');if(++digits>3||value>255)return false;}
        if(!digits)return false;
        out[i]=(u8)value;
        if(i==3)return *text==0;
        if(*text++!='.')return false;
    }return false;
}
bool NtpFetch(const NetFrameIO& io,NetClockFn now,NetEventFn event,const u8 mac[6],const char* server,u32 timeout,NtpResult& result) {
    memset(&result,0,sizeof(result));result.error="";
    if(!io.send||!io.receive||!now||!mac||!timeout||timeout>60000){result.error="INVALID_ARGUMENT";return false;}
    Client client(io,now,event,mac,timeout,result);return client.Run(server);
}
