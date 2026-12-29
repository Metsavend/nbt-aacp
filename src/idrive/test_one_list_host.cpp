// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 the NBT Android Auto contributors
//
// Host test of the one-list hook's finder, the code in src/idrive/aa_entry_plugin.cpp. The finder (olResolve,
// olIsStrEntry, olAttempt, olRestore) and the OE helpers it calls are copied here verbatim from the plugin: they
// are pure scans over an OeMap list with no QNX in them, so the same logic runs here over a stand-in oeMaps.
// It checks the four run-time values and the slot write / restore on made-up memory, and -- with NBT_HMI_MAIN3D
// set to the car's HmiMain3D, read-only and never run -- that the finder resolves that real file to the table
// offset 0x830 and the OE mode 0x1d. Skipped without the environment variable.
//   g++ -std=c++11 -w -O1 -o /tmp/ol test_one_list_host.cpp
//   NBT_HMI_MAIN3D=/path/to/HmiMain3D /tmp/ol
#include <signal.h>
#include <setjmp.h>
#include <pthread.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string>
#include <vector>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>

// ---- the plugin's environment, stood in for ----
static std::vector<std::string> g_logs;
static void plog(const char* what, int) { g_logs.push_back(what); }
static long long now_ms() { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return (long long)t.tv_sec*1000+t.tv_nsec/1000000; }

// ===================== copied verbatim from aa_entry_plugin.cpp =====================
// The maps the finder scans (the plugin's own oeMaps reads /proc/self/as; the test below stands in for it).
struct OeMap { unsigned long long start,end; int x,w; };
static int oeMaps(OeMap*,int);   // the test's stand-in for the plugin's /proc/self/as reader, defined below

static int oeInMaps(const OeMap* m,int n,unsigned long a,int needExec){
    for(int i=0;i<n;++i) if(a>=m[i].start&&a<m[i].end&&(!needExec||m[i].x))return 1;
    return 0;
}
static int oeInRodata(const OeMap* m,int n,unsigned long a){
    for(int i=0;i<n;++i) if(a>=m[i].start&&a<m[i].end) return !m[i].w;
    return 0;
}
static const unsigned char* oeFindBytes(const unsigned char* s,const unsigned char* e,const unsigned char* pat,size_t L){
    if(!L||s+L>e)return 0;
    const unsigned char first=pat[0];
    const unsigned char* p=s;
    while(p+L<=e){
        const unsigned char* hit=(const unsigned char*)memchr(p,first,(size_t)(e-L-p+1));
        if(!hit)return 0;
        if(L==1||memcmp(hit+1,pat+1,L-1)==0)return hit;
        p=hit+1;
    }
    return 0;
}
static unsigned long oeFindStr(const OeMap* m,int n,const char* s){
    static const unsigned long long kTail=8ULL*1024*1024;
    const size_t L=strlen(s)+1;
    const unsigned char* pat=(const unsigned char*)s;
    for(int pass=0;pass<2;++pass){
        for(int i=0;i<n;++i){
            if(m[i].w)continue;
            const int mainImg=(m[i].start<0x10000000ULL);
            if((pass==0)!=mainImg)continue;
            const unsigned char* b=(const unsigned char*)(unsigned long)m[i].start;
            const unsigned char* e=(const unsigned char*)(unsigned long)m[i].end;
            if((unsigned long long)(e-b)>kTail){
                const unsigned char* mid=e-kTail;
                const unsigned char* hit=oeFindBytes(mid,e,pat,L);
                if(hit)return (unsigned long)hit;
                const unsigned char* e1=(mid+L<=e)?(mid+L):e;
                hit=oeFindBytes(b,e1,pat,L);
                if(hit)return (unsigned long)hit;
            } else {
                const unsigned char* hit=oeFindBytes(b,e,pat,L);
                if(hit)return (unsigned long)hit;
            }
        }
    }
    return 0;
}
static int oeIsFunc(unsigned long f){
    return f&&*(unsigned char*)f==0x55&&*(unsigned char*)(f+1)==0x89&&*(unsigned char*)(f+2)==0xe5;
}
static unsigned long oeFindPushSite(const OeMap* m,int n,unsigned long imm){
    const unsigned int want=(unsigned int)imm;
    for(int pass=0;pass<2;++pass){
        for(int i=0;i<n;++i){
            if(!m[i].x)continue;
            const int mainImg=(m[i].start<0x10000000ULL);
            if((pass==0)!=mainImg)continue;
            const unsigned char* s=(const unsigned char*)(unsigned long)m[i].start;
            const unsigned char* e=(const unsigned char*)(unsigned long)m[i].end;
            const unsigned char* p=s;
            while(p+5<=e){
                const unsigned char* hit=(const unsigned char*)memchr(p,0x68,(size_t)(e-5-p+1));
                if(!hit)break;
                if(*(const unsigned int*)(hit+1)==want) return (unsigned long)hit;
                p=hit+1;
            }
        }
    }
    return 0;
}
static int oeVtableValid(const OeMap* m,int n,unsigned long vt){
    if(!vt||!oeInRodata(m,n,vt)||!oeInRodata(m,n,vt-8))return 0;
    if(*(int*)(vt-8)!=0)return 0;
    const unsigned long f=*(unsigned int*)vt;
    return oeInMaps(m,n,f,1)&&oeInMaps(m,n,f+2,1)&&oeIsFunc(f);
}
static unsigned long oeFindVtableInRange(const OeMap* m,int n,unsigned long ti,
                                         unsigned long long start,unsigned long long end){
    const unsigned long long a=(start+3ULL)&~3ULL;
    if(a+4ULL>end)return 0;
    const unsigned int* p=(const unsigned int*)(unsigned long)a;
    const unsigned int* e=(const unsigned int*)(unsigned long)(end&~3ULL);
    const unsigned int want=(unsigned int)ti;
    for(;p<e;++p){
        if(*p!=want)continue;
        const unsigned long vt=(unsigned long)p+4;
        if(oeVtableValid(m,n,vt))return vt;
    }
    return 0;
}
static unsigned long oeVtableForTi(const OeMap* m,int n,unsigned long ti,int preferMap){
    static const unsigned long long kTail=8ULL*1024*1024;
    if(preferMap>=0&&!m[preferMap].w){
        const unsigned long long tail=(m[preferMap].end-m[preferMap].start>kTail)?(m[preferMap].end-kTail):m[preferMap].start;
        const unsigned long vt=oeFindVtableInRange(m,n,ti,tail,m[preferMap].end);
        if(vt)return vt;
    }
    for(int pass=0;pass<2;++pass){
        for(int j=0;j<n;++j){
            if(m[j].w)continue;
            const int mainImg=(m[j].start<0x10000000ULL);
            if((pass==0)!=mainImg)continue;
            const unsigned long long tail=(m[j].end-m[j].start>kTail)?(m[j].end-kTail):m[j].start;
            unsigned long vt=oeFindVtableInRange(m,n,ti,tail,m[j].end);
            if(vt)return vt;
            if(tail>m[j].start){
                vt=oeFindVtableInRange(m,n,ti,m[j].start,tail);
                if(vt)return vt;
            }
        }
    }
    return 0;
}
static unsigned long oeVtableByRtti(const OeMap* m,int n,unsigned long nameAddr){
    static const unsigned long long kTail=8ULL*1024*1024;
    const unsigned int want=(unsigned int)nameAddr;
    for(int pass=0;pass<2;++pass){
        for(int i=0;i<n;++i){
            if(m[i].w)continue;
            const int mainImg=(m[i].start<0x10000000ULL);
            if((pass==0)!=mainImg)continue;
            const unsigned long long tail=(m[i].end-m[i].start>kTail)?(m[i].end-kTail):m[i].start;
            for(int half=0;half<2;++half){
                const unsigned long long rs=(half==0)?tail:m[i].start;
                const unsigned long long re=(half==0)?m[i].end:tail;
                if(rs>=re)continue;
                const unsigned int* p=(const unsigned int*)(unsigned long)((rs+3ULL)&~3ULL);
                const unsigned int* e=(const unsigned int*)(unsigned long)(re&~3ULL);
                for(;p<e;++p){
                    if(*p!=want)continue;
                    const unsigned long ti=(unsigned long)p-4;
                    const unsigned long vt=oeVtableForTi(m,n,ti,i);
                    if(vt)return vt;
                }
            }
        }
    }
    return 0;
}
static const char* oeTiName(const OeMap* m,int n,unsigned long ti){
    if(!oeInMaps(m,n,ti,0)||!oeInMaps(m,n,ti+11,0))return 0;
    const unsigned long nm=*(unsigned int*)(ti+4);
    if(!oeInMaps(m,n,nm,0))return 0;
    const char c=*(const char*)nm;
    return (c>='1'&&c<='9')||c=='N'?(const char*)nm:0;
}
static unsigned long oeClassTi(const OeMap* m,int n,unsigned long x){
    if(!oeInMaps(m,n,x,0)||!oeInMaps(m,n,x+3,0))return 0;
    const unsigned long vt=*(volatile unsigned int*)x;
    if(!oeInRodata(m,n,vt)||!oeInRodata(m,n,vt-4))return 0;
    const unsigned long ti=*(unsigned int*)(vt-4);
    return oeTiName(m,n,ti)?ti:0;
}

// the one-list hook's own state and functions (copied from the plugin)
static sigjmp_buf g_olJump;
static void olSegvGuard(int) { siglongjmp(g_olJump,1); }
static pthread_mutex_t g_olMu=PTHREAD_MUTEX_INITIALIZER;
static OeMap g_olMaps[1024];
static unsigned long g_olVt=0;
static unsigned long g_olTableOff=0;
static int g_olMode=-1;
static unsigned long g_olCurOff=0;
static unsigned long g_olApp=0;
static unsigned int g_olOld=0;
static bool g_olDone=false;
static bool g_olGiveUp=false;
static int g_olFails=0;
static int g_olResolveFailLogged=0;

static int olIsStrEntry(const OeMap* m,int n,unsigned long w){
    if(w<0x1000||w>=0xc0000000ULL||!oeInMaps(m,n,w,0))return 0;
    const unsigned char* p=(const unsigned char*)w;
    int len=0;
    while(len<40&&oeInMaps(m,n,(unsigned long)(p+len),0)){ if(p[len]==0)break; ++len; }
    if(len==0||len>=40)return 0;
    const unsigned char c=p[0];
    return (c>='A'&&c<='Z')||(c>='a'&&c<='z');
}

static int olResolve(const OeMap* m,int n){
    if(g_olVt&&g_olTableOff&&g_olMode>=0&&g_olCurOff)return 1;
    const long long t0=now_ms();
    char msg[240]; int ok=0;
    unsigned long vt=0,tableOff=0,curOff=0,entry=0; int tableHits=0,modeHits=0,mode=-1;
    struct sigaction sa,old; memset(&sa,0,sizeof sa); sa.sa_handler=olSegvGuard; sigaction(SIGSEGV,&sa,&old);
    if(sigsetjmp(g_olJump,1)==0){
        const unsigned long sCls=oeFindStr(m,n,"24CHmiInstrumentClusterApp");
        if(sCls)vt=oeVtableByRtti(m,n,sCls);
        const unsigned long sIsa=oeFindStr(m,n,"isModeAccessable %d");
        const unsigned long push=sIsa?oeFindPushSite(m,n,sIsa):0;
        if(push&&oeInMaps(m,n,push,1)&&oeInMaps(m,n,push+5+64,1)){
            const unsigned char* p=(const unsigned char*)(push+5);
            const unsigned char* e=(const unsigned char*)(push+5+64);
            for(;p+10<=e;++p)
                if(p[0]==0x8b&&p[1]==0x84&&p[2]==0xb3&&p[7]==0x85&&p[8]==0xc0&&p[9]==0x74){
                    ++tableHits; tableOff=*(const unsigned int*)(p+3);
                }
        }
        const unsigned long sOe=oeFindStr(m,n,"CDMM_OE");
        if(sOe){
            for(int i=0;i<n;++i){
                if(m[i].w)continue;
                const unsigned long long rs=(m[i].start+3ULL)&~3ULL,re=m[i].end&~3ULL;
                if(rs+4>re)continue;
                const unsigned int* p=(const unsigned int*)(unsigned long)rs;
                const unsigned int* q=(const unsigned int*)(unsigned long)re;
                for(;p<q;++p)if((unsigned long)*p==sOe){ ++modeHits; entry=(unsigned long)p; }
            }
            if(modeHits==1&&oeInMaps(m,n,entry-4,0)){
                unsigned long base=entry;
                for(int steps=0;steps<64&&base>=4;++steps){
                    const unsigned long prev=base-4;
                    if(!oeInMaps(m,n,prev,0))break;
                    if(!olIsStrEntry(m,n,*(volatile unsigned int*)prev))break;
                    base=prev;
                }
                if((entry-base)%4==0){ const int idx=(int)((entry-base)/4); if(idx>=0&&idx<64)mode=idx; }
            }
        }
        if(push&&oeInMaps(m,n,push,1)&&oeInMaps(m,n,push+5+256,1)){
            const unsigned char* p=(const unsigned char*)(push+5);
            const unsigned char* e=(const unsigned char*)(push+5+256);
            for(;p+6<=e;++p)if(p[0]==0x8b&&p[1]==0xb3){ curOff=*(const unsigned int*)(p+2); break; }
        }
        ok=(vt&&oeVtableValid(m,n,vt)&&tableHits==1&&tableOff>0x100&&tableOff<0x10000&&(tableOff&3)==0
            &&mode>=0&&curOff>0&&curOff<0x10000);
        if(ok){ g_olVt=vt; g_olTableOff=tableOff; g_olMode=mode; g_olCurOff=curOff; }
        (void)t0;
    } else {
        plog("one-list resolve: fault during resolution",0);
    }
    sigaction(SIGSEGV,&old,NULL);
    return ok;
}

static void olAttempt(){
    pthread_mutex_lock(&g_olMu);
    if(g_olDone||g_olGiveUp){ pthread_mutex_unlock(&g_olMu); return; }
    const int n=oeMaps(g_olMaps,1024);
    if(!n){ pthread_mutex_unlock(&g_olMu); return; }
    if(!olResolve(g_olMaps,n)){ g_olGiveUp=++g_olFails>=3; pthread_mutex_unlock(&g_olMu); return; }
    const unsigned long need=(g_olCurOff>g_olTableOff+4UL*(unsigned long)g_olMode?
                              g_olCurOff:g_olTableOff+4UL*(unsigned long)g_olMode)+4;
    const unsigned int wantVt=(unsigned int)g_olVt;
    unsigned long app=0; unsigned int cur=0; int found=0; char msg[240];
    struct sigaction sa,old; memset(&sa,0,sizeof sa); sa.sa_handler=olSegvGuard; sigaction(SIGSEGV,&sa,&old);
    if(sigsetjmp(g_olJump,1)==0){
        for(int i=0;i<n;++i){
            if(!g_olMaps[i].w)continue;
            const unsigned long long rs=(g_olMaps[i].start+3ULL)&~3ULL,re=g_olMaps[i].end&~3ULL;
            if(rs+4>re)continue;
            const unsigned int* p=(const unsigned int*)(unsigned long)rs;
            const unsigned int* q=(const unsigned int*)(unsigned long)re;
            for(;p<q;++p){
                if((unsigned long)*p!=(unsigned long)wantVt)continue;
                const unsigned long cand=(unsigned long)p;
                if(cand+need>g_olMaps[i].end)continue;
                if(*(volatile unsigned int*)(cand+g_olCurOff)>=64)continue;
                const unsigned int c=*(volatile unsigned int*)(cand+g_olTableOff+4UL*(unsigned long)g_olMode);
                if(!c||!oeClassTi(g_olMaps,n,c))continue;   // not filled yet, or only a copy of the address: a stack, our g_olVt
                app=cand; cur=c; ++found;
            }
        }
        if(found>1){
            g_olGiveUp=true;
            snprintf(msg,sizeof msg,"one-list: %d app objects found -- nothing written",found);
            plog(msg,0);
        } else if(app){
            const unsigned long slot=app+g_olTableOff+4UL*(unsigned long)g_olMode;
            *(volatile unsigned int*)slot=0;
            g_olApp=app; g_olOld=cur; g_olDone=true;
            const unsigned int curMode=*(volatile unsigned int*)(app+g_olCurOff);
            snprintf(msg,sizeof msg,"one-list: cleared OE slot app=0x%lx slot=0x%lx (table +0x%lx, mode %d, was 0x%x, cur mode %d, vt=0x%lx)",
                     app,slot,g_olTableOff,g_olMode,cur,curMode,g_olVt);
            plog(msg,0);
        }
    } else {
        g_olGiveUp=++g_olFails>=3;
        plog("one-list: fault while scanning for the app object",0);
    }
    sigaction(SIGSEGV,&old,NULL);
    pthread_mutex_unlock(&g_olMu);
}

static void olRestore(){
    pthread_mutex_lock(&g_olMu);
    int restored=0;
    if(g_olDone){
        const int n=oeMaps(g_olMaps,1024);
        struct sigaction sa,old; memset(&sa,0,sizeof sa); sa.sa_handler=olSegvGuard; sigaction(SIGSEGV,&sa,&old);
        if(sigsetjmp(g_olJump,1)==0){
            const unsigned long slot=g_olApp+g_olTableOff+4UL*(unsigned long)g_olMode;
            if(n&&oeInMaps(g_olMaps,n,g_olApp,0)&&oeInMaps(g_olMaps,n,slot,0)&&*(volatile unsigned int*)slot==0){
                *(volatile unsigned int*)slot=g_olOld; restored=1;
            }
        } else {
            plog("one-list: fault while restoring on destroy()",0);
        }
        sigaction(SIGSEGV,&old,NULL);
        plog(restored?"one-list: old slot pointer restored on destroy()"
                     :"one-list: slot not restored on destroy() (changed or app object gone)",0);
    }
    g_olDone=false; g_olApp=0; g_olGiveUp=false; g_olFails=0; g_olResolveFailLogged=0;
    pthread_mutex_unlock(&g_olMu);
}
// ===================== end of the copied code =====================

// the test's oeMaps: hands the maps the test set to the hook
static OeMap g_testMaps[64];
static int g_testN=0;
static int oeMaps(OeMap* out,int omax){
    int c=g_testN<omax?g_testN:omax;
    for(int i=0;i<c;++i) out[i]=g_testMaps[i];
    return g_testN;
}
static void olReset(){
    g_olVt=0; g_olTableOff=0; g_olMode=-1; g_olCurOff=0;
    g_olApp=0; g_olOld=0; g_olDone=false; g_olGiveUp=false; g_olFails=0; g_olResolveFailLogged=0;
    g_logs.clear();
}

// ---- checks ----
static int g_checks=0,g_fails=0;
static const char* g_case="";
static void check(const char* what,bool ok){
    ++g_checks;
    if(!ok){ ++g_fails; fprintf(stderr,"FAIL %s: %s\n",g_case,what); }
}
static bool logged(const char* sub){
    for(size_t i=0;i<g_logs.size();++i) if(g_logs[i].find(sub)!=std::string::npos)return true;
    return false;
}

// ---- a made-up HmiMain3D: rodata (RTTI, names, the mode table), exec (the push and the two code patterns)
// and a writable heap with the app object and its controller. All addresses are 32-bit, as the x86 code patterns
// (push imm32, disp32) and the pointers need. ----
static const unsigned long kBase=0x08000000UL;   // the made-up image lives here
static const unsigned long kTableOff=0x200,kCurOff=0x100,kMode=2;
struct MadeUp {
    unsigned char* img; OeMap ro,ex,heap;
    unsigned long NA,ISA,OE,CTLNAME,TI_app,VT_app,TI_ctl,VT_ctl,FUNC_APP,FUNC_CTL,APP,CTL,slot;
};
static void put32(unsigned long addr,unsigned v){ *(volatile unsigned int*)addr=v; }
static MadeUp buildMadeUp(){
    MadeUp u;
    u.img=(unsigned char*)mmap((void*)kBase,0x10000,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED,-1,0);
    if(u.img==MAP_FAILED){ fprintf(stderr,"made-up image: mmap failed\n"); exit(2); }
    memset(u.img,0,0x10000);
    // three maps over the one image: rodata [kBase,kBase+0x400), exec [kBase+0x400,kBase+0x500), heap rest
    u.ro.start=kBase;        u.ro.end=kBase+0x400;   u.ro.x=0; u.ro.w=0;
    u.ex.start=kBase+0x400;  u.ex.end=kBase+0x600;   u.ex.x=1; u.ex.w=0;
    u.heap.start=kBase+0x1000; u.heap.end=kBase+0x10000; u.heap.x=0; u.heap.w=1;
    g_testMaps[0]=u.ro; g_testMaps[1]=u.ex; g_testMaps[2]=u.heap; g_testN=3;
    unsigned char* B=u.img;
    // rodata strings and RTTI
    u.NA=kBase+0x000;  memcpy(B+0x000,"24CHmiInstrumentClusterApp",26);
    u.ISA=kBase+0x020; memcpy(B+0x020,"isModeAccessable %d",19);
    u.OE=kBase+0x040;  memcpy(B+0x040,"CDMM_OE",7);
    u.CTLNAME=kBase+0x050; memcpy(B+0x050,"25CICStdAudioListController",27);
    put32(kBase+0x080,kBase+0x0a0); memcpy(B+0x0a0,"AAAA",4);   // name-table entry 0
    put32(kBase+0x084,kBase+0x0a8); memcpy(B+0x0a8,"BBBB",4);   // entry 1
    // entry 2 is CDMM_OE (below)
    put32(kBase+0x08c,kBase+0x0b0); memcpy(B+0x0b0,"CCCC",4);   // entry 3
    put32(kBase+0x090,kBase+0x0b8); memcpy(B+0x0b8,"DDDD",4);   // entry 4
    put32(kBase+0x1fc,0x73);                                      // the word before the table: not a string
    put32(kBase+0x200,kBase+0x0a0);                               // name table entry 0
    put32(kBase+0x204,kBase+0x0a8);                               // entry 1
    put32(kBase+0x208,u.OE);                                      // entry 2 == CDMM_OE
    put32(kBase+0x20c,kBase+0x0b0);                               // entry 3
    put32(kBase+0x210,kBase+0x0b8);                               // entry 4
    put32(kBase+0x214,kBase+0x0c0); memcpy(B+0x0c0,"EEEE",4);     // entry 5 (past the mode, still a string)
    // the class typeinfo and vtable
    u.TI_app=kBase+0x100; put32(u.TI_app+4,u.NA);
    u.VT_app=kBase+0x120; put32(u.VT_app-8,0); put32(u.VT_app-4,u.TI_app);
    // the controller typeinfo and vtable
    u.TI_ctl=kBase+0x140; put32(u.TI_ctl+4,u.CTLNAME);
    u.VT_ctl=kBase+0x160; put32(u.VT_ctl-8,0); put32(u.VT_ctl-4,u.TI_ctl);
    // exec: two valid-looking functions, the push and the two code patterns
    unsigned char* EX=B+0x400;
    u.FUNC_APP=kBase+0x400; EX[0]=0x55; EX[1]=0x89; EX[2]=0xe5; EX[3]=0x90; EX[4]=0x90;
    u.FUNC_CTL=kBase+0x410; EX[0x10]=0x55; EX[0x11]=0x89; EX[0x12]=0xe5; EX[0x13]=0x90;
    put32(u.VT_app+0,u.FUNC_APP);   // the class vtable's first slot
    put32(u.VT_ctl+0,u.FUNC_CTL);   // the controller vtable's first slot
    unsigned char* P=EX+0x20;       // the push of "isModeAccessable %d"
    P[0]=0x68; put32((unsigned long)(P+1),u.ISA);
    unsigned char* T=P+14;          // the table load: MOV EAX,[EBX+ESI*4+0x200]; TEST EAX,EAX; JZ
    T[0]=0x8b; T[1]=0x84; T[2]=0xb3; put32((unsigned long)(T+3),kTableOff); T[7]=0x85; T[8]=0xc0; T[9]=0x74;
    unsigned char* C=P+40;          // the first `8b b3` after the push: MOV ESI,[EBX+0x100]
    C[0]=0x8b; C[1]=0xb3; put32((unsigned long)(C+2),kCurOff);
    // heap: the app object and its controller
    u.APP=kBase+0x2000;
    put32(u.APP+0,u.VT_app);                 // the app object's vtable word
    put32(u.APP+kCurOff,0);                  // the current mode: sane (< 64)
    u.CTL=kBase+0x3000;
    put32(u.CTL+0,u.VT_ctl);                 // the controller's vtable word
    u.slot=u.APP+kTableOff+4*kMode;
    put32(u.slot,u.CTL);                     // the OE slot: filled with the controller
    return u;
}

// ---- load the car's real HmiMain3D (read-only) into memory at its own addresses ----
static int loadElf(const char* path){
    int fd=open(path,O_RDONLY); if(fd<0)return 0;
    unsigned char ehdr[52];
    if(read(fd,ehdr,52)!=52){close(fd);return 0;}
    if(memcmp(ehdr,"\x7f" "ELF",4)!=0||ehdr[4]!=1){close(fd);return 0;}   // ELF32
    uint32_t phoff=*(uint32_t*)(ehdr+28); uint16_t phes=*(uint16_t*)(ehdr+42),phnum=*(uint16_t*)(ehdr+44);
    g_testN=0;
    for(int i=0;i<phnum&&g_testN<64;++i){
        unsigned char ph[32];
        if(pread(fd,ph,32,phoff+(uint32_t)i*phes)!=32)continue;
        uint32_t type=*(uint32_t*)(ph+0),off=*(uint32_t*)(ph+4),vaddr=*(uint32_t*)(ph+8);
        uint32_t filesz=*(uint32_t*)(ph+16),memsz=*(uint32_t*)(ph+20),flags=*(uint32_t*)(ph+24);
        if(type!=1||vaddr>=0xc0000000UL)continue;                 // PT_LOAD, user addresses
        uint64_t base=vaddr&~0xfffUL, span=((vaddr-base)+memsz+0xfffUL)&~0xfffUL;
        if(mmap((void*)(uintptr_t)base,span,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED,-1,0)==MAP_FAILED)
            continue;
        if(filesz&&pread(fd,(void*)(uintptr_t)vaddr,filesz,off)!=filesz)continue;
        g_testMaps[g_testN].start=base; g_testMaps[g_testN].end=base+span;
        g_testMaps[g_testN].x=(flags&1)?1:0; g_testMaps[g_testN].w=(flags&2)?1:0; ++g_testN;
    }
    close(fd);
    return g_testN;
}

int main(){
    // ---- made-up memory ----
    {
        MadeUp u=buildMadeUp();
        olReset();
        g_case="made-up: found";
        check("the finder resolves all four values",olResolve(g_testMaps,g_testN)==1);
        check("... the class vtable",g_olVt==u.VT_app);
        check("... the table offset",g_olTableOff==kTableOff);
        check("... the mode number",g_olMode==kMode);
        check("... the current-mode field",g_olCurOff==kCurOff);
        olReset(); g_testN=3; g_testMaps[0]=u.ro; g_testMaps[1]=u.ex; g_testMaps[2]=u.heap;
        // rebuild the image state for a fresh attempt (olReset cleared the hook state, the image is still there)
        put32(u.slot,u.CTL);
        g_case="made-up: write";
        olAttempt();
        check("the slot is cleared",*(volatile unsigned int*)u.slot==0);
        check("... and logged as done",g_olDone&&logged("cleared OE slot"));
        const unsigned int old=u.CTL;
        olRestore();
        check("destroy() puts the old pointer back",*(volatile unsigned int*)u.slot==old);
    }
    {   // not filled yet: the slot is 0, the hook writes nothing and waits
        MadeUp u=buildMadeUp();
        olReset();
        put32(u.slot,0);
        g_case="made-up: not filled yet";
        olAttempt();
        check("nothing written while the slot is 0",*(volatile unsigned int*)u.slot==0&&!g_olDone);
    }
    {   // the vtable's address is in other places too (a stack, the plugin's own g_olVt), before the app object: passed over
        static const unsigned kSlot[2]={0,0x12345};
        for(int i=0;i<2;++i){
            MadeUp u=buildMadeUp();
            olReset();
            put32(kBase+0x1100,u.VT_app);
            put32(kBase+0x1100+kTableOff+4*kMode,kSlot[i]);
            g_case=i?"made-up: a copy of the address, rubbish behind it":"made-up: a copy of the address, zeros behind it";
            olAttempt();
            check("the real object's slot is cleared",*(volatile unsigned int*)u.slot==0&&g_olDone);
        }
    }
    {   // two objects that both pass: which one is the app's is not known
        MadeUp u=buildMadeUp();
        olReset();
        put32(kBase+0x4000,u.VT_app);
        put32(kBase+0x4000+kTableOff+4*kMode,u.CTL);
        g_case="made-up: two app objects";
        olAttempt();
        check("nothing is written",*(volatile unsigned int*)u.slot==u.CTL&&!g_olDone&&g_olGiveUp);
    }
    {   // iDrive gives a block back during the scan: the next try finds the object; three times: no more
        MadeUp u=buildMadeUp();
        olReset();
        g_testMaps[3]=g_testMaps[2];
        g_testMaps[2].start=kBase+0x100000; g_testMaps[2].end=kBase+0x101000; g_testN=4;   // not mapped
        g_case="made-up: a block given back";
        olAttempt();
        check("a fault does not end it",!g_olDone&&!g_olGiveUp);
        g_testMaps[2]=g_testMaps[3]; g_testN=3;
        olAttempt();
        check("the next try clears the slot",*(volatile unsigned int*)u.slot==0&&g_olDone);
    }
    {   // our source already current: the current mode is the OE mode; the hook still clears the slot
        MadeUp u=buildMadeUp();
        olReset();
        put32(u.APP+kCurOff,kMode);
        g_case="made-up: source already current";
        olAttempt();
        check("the slot is cleared though the mode is already OE",*(volatile unsigned int*)u.slot==0&&g_olDone);
    }
    {   // a missing string: CDMM_OE is gone, the finder resolves nothing and writes nothing
        MadeUp u=buildMadeUp();
        olReset();
        memset((unsigned char*)u.OE,0,8);
        put32(u.slot,u.CTL);
        g_case="made-up: missing string";
        check("the finder fails without CDMM_OE",olResolve(g_testMaps,g_testN)==0);
        olReset(); g_testN=3; g_testMaps[0]=u.ro; g_testMaps[1]=u.ex; g_testMaps[2]=u.heap;
        olAttempt();
        check("nothing is written",*(volatile unsigned int*)u.slot==u.CTL&&!g_olDone);
        olAttempt(); olAttempt();
        check("not searched for again and again",g_olGiveUp);
    }
    {   // found twice: a second reference to CDMM_OE, the finder will not guess
        MadeUp u=buildMadeUp();
        olReset();
        put32(kBase+0x300,u.OE);   // a stray word equal to the CDMM_OE address, in rodata
        g_case="made-up: found twice";
        check("the finder fails when the name entry is found twice",olResolve(g_testMaps,g_testN)==0);
    }
    // ---- the car's real file ----
    {
        const char* path=getenv("NBT_HMI_MAIN3D");
        if(!path||!*path){
            fprintf(stderr,"real file: NBT_HMI_MAIN3D not set, skipped\n");
        } else {
            olReset();
            g_case="real file";
            const int n=loadElf(path);
            check("the ELF loaded",n>0);
            if(n>0){
                check("the finder resolves the car's HmiMain3D",olResolve(g_testMaps,g_testN)==1);
                check("... the table offset is 0x830",g_olTableOff==0x830);
                check("... the OE mode is 0x1d",g_olMode==0x1d);
                fprintf(stderr,"real file: table=0x%lx mode=0x%x curField=0x%lx vt=0x%lx\n",
                        g_olTableOff,g_olMode,g_olCurOff,g_olVt);
            }
        }
    }
    fprintf(stderr,"%s: %d checks, %d failed\n",g_fails?"FAILED":"all passed",g_checks,g_fails);
    return g_fails!=0;
}