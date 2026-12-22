// settings.hpp - the settings of the menu (NbtAndroidAuto.xml): which file each control writes. One list for both that show the
// menu, the plugin in iDrive (aa_entry_plugin.cpp) and the Settings page of the web server (src/remote/menu.hpp), so a control
// added to the XML and here is in both. Host-tested with the web server (src/remote/test_remote_host.cpp).
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
#ifndef NBT_SETTINGS_HPP
#define NBT_SETTINGS_HPP

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

namespace settings {

static const char* g_top="";   // before every path; only the tests set it
static inline int openRam(const char* path) { char p[200];snprintf(p,sizeof(p),"%s%s",g_top,path);return open(p,O_RDONLY); }
static inline void ramFile(const char* path,bool there) {
    char p[200];snprintf(p,sizeof(p),"%s%s",g_top,path);
    if(!there){unlink(p);return;}
    const int fd=open(p,O_WRONLY|O_CREAT|O_TRUNC,0644);if(fd>=0)close(fd);
}
const char* const kPkgDir="/var/opt/hmi/data/rw/NbtAndroidAutoRT/";
const char* const kSlotMain="libNbtAndroidAutoMain.so";
const char* const kSlotMark="unproven";
static inline bool slotHas(char slot,const char* name) {
    char p[160];snprintf(p,sizeof(p),"%s%sslot-%c/%s",g_top,kPkgDir,slot,name);
    return access(p,F_OK)==0;
}
// the slot file: the one the loader starts ("a" / "b", a when missing or unreadable, as aa_loader.c reads it)
static inline char slotSelected() {
    char p[160];snprintf(p,sizeof(p),"%s%sslot",g_top,kPkgDir);
    char b[16]={0};
    const int fd=open(p,O_RDONLY);
    if(fd<0)return 'a';
    const int n=read(fd,b,sizeof(b)-1);close(fd);
    for(int i=0;i<n;++i){if(b[i]=='b'||b[i]=='B')return 'b';if(b[i]=='a'||b[i]=='A')return 'a';}
    return 'a';
}
// "Reboot and use slot A / B": the slot file (replaced in one step) and that slot's mark cleared (another try)
static inline void slotChoose(char slot) {
    char p[160],t[168];
    snprintf(p,sizeof(p),"%s%sslot",g_top,kPkgDir);snprintf(t,sizeof(t),"%s.tmp",p);
    const int fd=open(t,O_WRONLY|O_CREAT|O_TRUNC,0644);
    if(fd>=0){
        const char b[2]={slot,'\n'};
        const bool ok=write(fd,b,2)==2;
        close(fd);
        if(ok)rename(t,p); else unlink(t);
    }
    snprintf(p,sizeof(p),"%s%sslot-%c/%s",g_top,kPkgDir,slot,kSlotMark);
    unlink(p);
}
// the slot's version file (the installer: the package version, e.g. "2026.12.07.17-b345a1ff+CLEAN"), its first line
static inline void slotVersion(char slot,char* out,size_t size) {
    out[0]=0;
    char p[160];snprintf(p,sizeof(p),"%s%sslot-%c/version",g_top,kPkgDir,slot);
    const int fd=open(p,O_RDONLY);
    if(fd<0)return;
    const int n=read(fd,out,size-1);close(fd);
    out[n>0?n:0]=0;
    for(char* c=out;*c;++c)if(*c=='\n'||*c=='\r'){*c=0;break;}
}
enum Flag { kFlagGate, kFlagSplit, kFlagBackOff, kFlagPanelAuto, kFlagLarge, kFlagSw, kFlag30, kFlagFps, kFlagNoVolume,
            kFlagDebug, kFlagRestoreSource, kFlagAltOverlay, kFlagRounded, kFlagBtOn, kFlagTelCp, kFlagFavFirst,
            kFlagNavPhone, kFlagBmwFav8, kFlagResumeOff, kFlagVoiceOff, kFlagMediaPhone, kFlagSessionLogs,
            kFlagResumeBackOff, kFlagPromptsMute, kFlagNavOff, kFlagWaze, kFlagF15Hud, kFlagHudLanes, kFlagStreetName,
            kFlag500mA, kFlagMini, kFlagHud6wb, kFlagCarGps, kFlagWifiOff, kFlagOnboardOn, kFlagWifiAa,
            kFlagWebServer, kFlagOwnArrows, kFlagHud6wa, kFlagHud6wa05, kFlagHud6waStd, kFlagGuidanceActive, kFlagBtShim,
            kFlagHideArrows, kFlagHideDist, kFlagHideBar, kFlagHideLanes, kFlagWifiSleepOff, kFlags };
const char* const kFlagFile[kFlags]={"gate-on","split800","hold-back-off","panel-at-start","decoder.panelsize","decoder.sw",
                                     "decoder.30fps","decoder.showfps","decoder.novolume","decoder.debuginteraction",
                                     "restore-source-off","decoder.altoverlay","carplay.rounded","maintain-bt-on",
                                     "tel-to-carplay","favourites-first","nav-to-phone","bmw-to-fav8","resume-off",
                                     "voice-off","media-to-phone","session-logs","resume-back-off",
                                     "prompts-mute","cluster-nav-off","decoder.screennav","cluster-f15-hud",
                                     "hud-lanes","nav-street-name","carplay.500ma",
                                     "mini-screen","hud.on","car-gps-on","wifi.off","wifi-onboard.on","wifi-aa",
                                     "web-server","nav-own-arrows","hud-6wa","hud-6wa-05","hud-6wa-std","guidance-active",
                                     "bt-shim.on","hud-hide-arrows","hud-hide-dist","hud-hide-bar","hud-hide-lanes",
                                     "wifi-sleep-off"};
// the files "Reset values" removes besides kFlagFile (older settings; maintain-bt-off: Maintain Bluetooth until
// 2026-12-03, when it was on by default; call-to-carplay: "CALL to CarPlay when BT off" until 2026-12-03;
// decoder.panelpage2: the overlay's "Vehicle" page kept by the cluster's overlay menu, nbt_knob;
// carplay.480: legacy 480p option before in-place hardware decoder reconfiguration made 480p CarPlay the default;
// wifi-onboard.off: the own Wi-Fi module's switch on 2026-12-17, while it was on by default)
const char* const kOldFlags[]={"anamorph","center800","classic","decoder.hw","start-at-boot.off","nav-off","maintain-bt-off",
                               "call-to-carplay","decoder.panelpage2","carplay.480","audio-resample","wifi-onboard.off"};
static inline void pkgPath(const char* name,char* out,size_t size) { snprintf(out,size,"%s%s%s",g_top,kPkgDir,name); }
static inline bool flagSet(Flag f) {
    char path[128];pkgPath(kFlagFile[f],path,sizeof(path));
    if(f!=kFlagLarge)return access(path,F_OK)==0;
    char b[16]={0};const int fd=open(path,O_RDONLY);   // decoder.panelsize: "full" = large
    if(fd<0)return false;
    const int n=read(fd,b,sizeof(b)-1);close(fd);
    return n>=4&&!strncmp(b,"full",4);
}
static inline void flagWrite(Flag f,bool on) {
    char path[128];pkgPath(kFlagFile[f],path,sizeof(path));
    if(!on){
        unlink(path);
        if(f==kFlagOnboardOn){char a[128];pkgPath("wifi.ap",a,sizeof(a));unlink(a);}   // a wired iPhone is not offered it any more
        return;
    }
    const int fd=open(path,O_WRONLY|O_CREAT|O_TRUNC,0644);
    if(fd<0)return;
    if(f==kFlagLarge)write(fd,"full\n",5);
    close(fd);
    if(f==kFlagSplit||f==kFlagWifiOff){char a[128];pkgPath(f==kFlagSplit?"anamorph":"wifi.ap",a,sizeof(a));unlink(a);}
}
// a checkbox: its action, raBoolModel, flag, and whether ticked means the flag is there (else: absent)
struct Box { unsigned action,model; Flag flag; bool tickedWhenSet; };
const Box kBoxes[]={{702,790,kFlagGate,false},{711,792,kFlagSplit,false},{712,793,kFlagBackOff,false},
                    {713,794,kFlagPanelAuto,true},{714,795,kFlagLarge,true},{721,796,kFlagSw,true},
                    {722,797,kFlag30,true},{723,798,kFlagFps,true},
                    {725,789,kFlagDebug,true},{733,786,kFlagRestoreSource,false},
                    {736,788,kFlagRounded,true},{737,780,kFlagBtOn,true},{738,781,kFlagTelCp,true},
                    {739,782,kFlagFavFirst,true},{740,783,kFlagNavPhone,true},{741,784,kFlagBmwFav8,true},
                    {903,904,kFlagResumeOff,false},{906,907,kFlagVoiceOff,false},{996,997,kFlagMediaPhone,true},
                    {1092,1093,kFlagSessionLogs,true},{1108,1109,kFlagResumeBackOff,false},
                    {1115,1116,kFlagPromptsMute,true},{1131,1132,kFlagNavOff,false},{1134,1135,kFlagWaze,true},
                    {2004,2005,kFlagHudLanes,true},
                    {2007,2008,kFlagStreetName,true},
                    {2601,2602,kFlag500mA,true},{2701,2702,kFlagMini,true},
                    {3001,3002,kFlagCarGps,true},
                    {3201,3202,kFlagWifiOff,false},{3204,3205,kFlagOnboardOn,true},{3207,3208,kFlagWifiAa,true},
                    {3210,3211,kFlagBtShim,true},{3213,3214,kFlagWifiSleepOff,true},
                    {3301,3302,kFlagWebServer,true},
                    {3846,3847,kFlagGuidanceActive,true},
                    {3895,3903,kFlagHideArrows,false},{3896,3904,kFlagHideDist,false},
                    {3897,3905,kFlagHideBar,false},{3898,3906,kFlagHideLanes,false}};
const int kBoxCount=sizeof(kBoxes)/sizeof(kBoxes[0]);
// checkboxes greyed out while another flag is there (set) or not (!set): "Steering wheel button shows Favourites first"
// while Bluetooth is kept (the CarPlay-only call mode only), the Waze arrows and the arrows' options while the cluster /
// HUD arrows are off, the speed limit row also while the Waze arrows are (Waze's only, owner 2026-12-15), the two
// wireless options while wireless is off
struct Greyed { unsigned checkbox; Flag flag; bool set; };
const Greyed kGreyed[]={{845,kFlagBtOn,true},{1133,kFlagNavOff,true},{2003,kFlagNavOff,true},
                        {2006,kFlagNavOff,true},{2009,kFlagNavOff,true},{2009,kFlagWaze,false},
                        {3100,kFlagCarGps,false},{3203,kFlagWifiOff,true},{3206,kFlagWifiOff,true},
                        {3209,kFlagWifiOff,true},{3209,kFlagWifiAa,false},{3212,kFlagWifiOff,true},
                        {3400,kFlagNavOff,true},{3403,kFlagNavOff,true},
                        {3840,kFlagNavOff,true},{3845,kFlagNavOff,true},{3886,kFlagNavOff,true}};
const int kGreyedCount=sizeof(kGreyed)/sizeof(kGreyed[0]);
// rows of one cluster only (owner 2026-12-21: no 6WB rows on a 6WA and no 6WA rows on a 6WB), hidden by what nbt_cluster
// found (kClusterFile: "6wa" or "6wb" once it knows; none before or without it, and then every row is shown): the 6WA's
// lane row, 3D HUD arrow style, HUD top line and 6WA route guidance active helper
struct OneCluster { unsigned row; bool sixWa; };
const OneCluster kOneCluster[]={{2003,true},{3400,true},{3403,true},{3845,true}};
const int kOneClusterCount=sizeof(kOneCluster)/sizeof(kOneCluster[0]);
const char* const kClusterFile="/fs/ram3/nbt-aa-cluster";
static inline bool hidden(unsigned row) {
    char b[8]={0};const int fd=openRam(kClusterFile);
    if(fd<0)return false;
    const int n=read(fd,b,sizeof(b)-1);close(fd);
    const int kind=n>=3&&!strncmp(b,"6wa",3)?1:n>=3&&!strncmp(b,"6wb",3)?2:0;
    for(int j=0;kind&&j<kOneClusterCount;++j)if(kOneCluster[j].row==row)return kOneCluster[j].sixWa!=(kind==1);
    return false;
}
// The selection pages (user 2026-12-06): a row in Advanced, its text by the choice ("Driver side: Automatic"), opens a
// page of radiobuttons (iDrive's one-of-many look: a checkmark, no box; the checkbox class underneath, so the plugin
// keeps exactly one ticked and ticks the chosen one again if a click unticked it). A pick writes the package file (none
// for the default), sets the row's text and goes back to Advanced (BACK, as after Reset). Option i: action
// firstAction+i, its raBoolModel firstModel+i, the row's text firstText+i.
struct Choice { const char* file; const char* name; int n, def; unsigned firstAction, firstModel, rowModel, firstText;
                const char* const* values; };
const char* const kOpenValues[]={"never","startup","always"};                       // nbt_knob (openMode)
const char* const kGainValues[]={"-24","-21","-18","-15","-12","-9","-6","-3","0","3","6","9","12","15","18","21","24"}; // dB
const char* const kSideValues[]={"auto","left","right"};                            // native_service (drive_side)
// patch 57: night mode; aa_video_capture.cpp car_night, cp_airplay.c night_wanted and hud_modern_3d.hpp selectTheme take
// "day" / "night" and any other word as Automatic (the headlights); "auto-parking" also has the plugin fold the parking
// lights in (kSchemeChoice)
const char* const kSchemeValues[]={"auto","auto-parking","day","night"};
const char* const kOverlayValues[]={"right","left"};                                // nbt_decoder: the trip box
const char* const kAudioSourceValues[]={"f3","f6"};                                 // native_service (audio_source_f6)
const char* const kSpeedValues[]={"off","both","cluster","hud"};                    // nbt_cluster: where the speed sign shows
const char* const kHudTopValues[]={"street","eta-dist","eta-time","time-dist","time-dist-fuel","off"}; // nbt_cluster: HUD top line
const char* const kHudLayoutValues[]={"regular","modern","street","hollow","bold"}; // nbt_cluster: HUD arrow style
const char* const kVolumeValues[]={"bmw","compact","off"};                          // nbt_decoder: the volume popup
const char* const kHudHwValues[]={"auto","f15","6wa","6wa05","6wb","6wastd"};         // nbt_cluster: mutually exclusive HUD hw mode
const Choice kChoices[]={{"open-on-connect","Open when connected",3,1,917,920,912,81,kOpenValues},
                         {"drive-side","Driver side",3,0,968,971,963,93,kSideValues},
                         {"color-scheme","Color scheme",4,0,2034,2038,976,217,kSchemeValues},
                         {"decoder.altoverlay","Trip / Vehicle overlay",2,0,1018,1020,1013,140,kOverlayValues},
                         {"audio-source","Audio source",2,0,1126,1128,1120,192,kAudioSourceValues},
                         {"decoder.speedlimit","Phone map speed limit",4,0,2022,2026,2011,198,kSpeedValues},
                         {"hud-top-mode","HUD top line",6,0,3820,3826,3405,233,kHudTopValues},
                         {"decoder.volpill","Volume display",3,0,3505,3508,3502,212,kVolumeValues},
                         {"hud-modern-3d","HUD arrow style",5,0,3810,3815,3402,239,kHudLayoutValues},
                         {"hud-hw-mode","HUD hardware mode",6,0,3870,3880,3842,245,kHudHwValues}};
const int kChoiceCount=sizeof(kChoices)/sizeof(kChoices[0]);
const int kChoiceSlots=3+3+4+2+2+4+6+3+5+6;
// "Volume display" (2026-12-19, in place of the checkbox "Show volume changes in CarPlay / Android Auto", action 724):
// BMW (the stock popup, no file), Compact (decoder.volpill: PR 148's top pill) or Off (decoder.novolume), page 64.
// Two files, not one with the value: nbt_decoder reads each (every second), and an install that had the checkbox
// unticked (decoder.novolume) shows Off. choiceGet / choiceSet keep exactly one of them (or none).
const int kVolumeChoice=7;      // its index in kChoices
const int kSpeedChoice=5;       // its index in kChoices
const int kHudLayoutChoice=8;   // its index in kChoices
const int kHudHwChoice=9;       // its index in kChoices
// "Color scheme" (Display, page 49): Automatic (Low Beam) (no file), Automatic (Parking Light) *, Day, Night. Its
// second option (auto-parking) is Automatic with the parking lights counted as the headlights (aa_entry_plugin.cpp
// CdsSubscribe, night_lights.hpp); four options since 2026-12-19, so new ids (actions 2034.., models 2038.., texts 217..)
const int kSchemeChoice=2, kSchemeParking=1;   // its index in kChoices, the parking option's index
// "Audio source" (Advanced, 2026-12-13; page 57): F3 (iDrive's Online Entertainment 1, input_multich_0, the default)
// or F6 (Online Entertainment 2, input_stereo_1, as until 2026-12-06), so a car without sound on F3 can try F6.
// native_service reads the package file audio-source once at its start (so: * after a reboot). With F6 this plugin
// still takes over Multimedia's Online Entertainment row and registers OE_2 (F6) with CHmiBestStateService so PDC
// return, MEDIA, and the Multimedia checkmark behave identically to F3.
const int kAudioSourceChoice=4;   // its index in kChoices
// "Audio gain" (Advanced, user 2026-12-08): a gauge (component 930) in place of the row and its selection page 47.
// Its raGaugeModel 933 holds the level in dB (-24 .. +24, increment 3, as the XML says); its changeAction 1111 fires
// on every rotary step so the plugin writes kGainLive in RAM (polled every 50 ms by cp_audio / aa_media_out) and
// updates text model 932 ("Audio gain: +3 dB", texts 175 .. 191) in real time; raAction 931 commits audio-gain on
// flash (none for 0 dB) and removes kGainLive. As a Choice for choiceGet / choiceSet, without actions or option models.
const Choice kGain={"audio-gain","Audio gain",17,8,0,0,932,175,kGainValues};
const unsigned kGainAction=931, kGainChangeAction=1111, kGainModel=933;
const int kGainMin=-24, kGainStep=3;
const char* const kGainLive="/fs/ram3/nbt-aa-gain";
// "Android Auto DPI" (Advanced, user 2026-12-08; named so it is clear what it does): a gauge (component 1104) as
// Audio gain's, for Android Auto's DPI (the size of the phone's interface). Android Auto only (user 2026-12-08):
// CarPlay takes no DPI, only the screen's physical size, and ChairPlay found on iOS 18.6 that 100 or 400 mm wide draw
// the same picture. raGaugeModel 1107: 100 .. 200 DPI, increment 10; raAction 1105; text model 1106 ("Android Auto DPI: 150", texts 164 .. 174). The package file
// interface-dpi, none for the DPI boot.sh starts native_service with (/fs/ram3/nbt-aa-dpi-boot: 150, 140 in the classic
// picture mode, or mode.dpi / vid.dpi by hand), which is the gauge's default (kDpiBoot); native_service gives it to every
// Android Auto session (NBT_VID_DPI). The phone takes a DPI only when it connects, so a change during an Android Auto
// session asks native_service to connect it again (kReconnectFile, user 2026-12-08: right away): ByeBye, a USB reset of
// the phone, a new session with the new DPI (a few seconds without picture and sound).
const char* const kDpiValues[]={"100","110","120","130","140","150","160","170","180","190","200"};
const Choice kDpi={"interface-dpi","Android Auto DPI",11,5,0,0,1106,164,kDpiValues};   // def: dpiChoice()
const unsigned kDpiAction=1105, kDpiModel=1107;
const int kDpiMin=100, kDpiStep=10;
const char* const kDpiBoot="/fs/ram3/nbt-aa-dpi-boot";
const char* const kReconnectFile="/fs/ram3/nbt-aa-reconnect";   // native_service: end the session, connect again
// a gauge's value to its step: clamped to the gauge, then the nearest step
static inline int gaugeStep(int v,int min,int step,int n) {
    const int max=min+(n-1)*step;
    if(v<min)v=min;
    if(v>max)v=max;
    return (v-min+step/2)/step;
}
// kDpi with its default: boot.sh's DPI (its nearest step), 150 when unknown (the service not started yet)
static inline Choice dpiChoice() {
    Choice c=kDpi;
    char b[16]={0};const int fd=openRam(kDpiBoot);
    if(fd>=0){
        const int n=read(fd,b,sizeof(b)-1);close(fd);
        const int dpi=n>0?atoi(b):0;
        if(dpi>0)c.def=gaugeStep(dpi,kDpiMin,kDpiStep,c.n);
    }
    return c;
}
static inline int choiceGet(const Choice& c) {
    char path[128];pkgPath(c.file,path,sizeof(path));
    if(&c==&kChoices[kVolumeChoice])return flagSet(kFlagNoVolume)?2:access(path,F_OK)==0?1:0;
    if(&c==&kChoices[kHudHwChoice])return flagSet(kFlagF15Hud)?1:flagSet(kFlagHud6wa)?2:flagSet(kFlagHud6wa05)?3:flagSet(kFlagHud6wb)?4:flagSet(kFlagHud6waStd)?5:0;
    char b[16]={0};const int fd=open(path,O_RDONLY);
    if(fd<0)return c.def;
    read(fd,b,sizeof(b)-1);close(fd);
    for(int i=0;i<c.n;++i){const size_t l=strlen(c.values[i]);if(!strncmp(b,c.values[i],l)&&(b[l]=='\n'||b[l]==0||b[l]=='\r'))return i;}
    return &c==&kChoices[kSpeedChoice]?1:(&c==&kChoices[kHudLayoutChoice]?1:c.def);   // empty file: speed=both, hud-modern-3d=modern
}
static inline void choiceSet(const Choice& c,int i) {
    char path[128];pkgPath(c.file,path,sizeof(path));
    if(&c==&kChoices[kVolumeChoice]){   // Off: decoder.novolume alone; Compact: decoder.volpill alone; BMW: neither
        flagWrite(kFlagNoVolume,i==2);
        if(i!=1){unlink(path);return;}
    }
    if(&c==&kChoices[kHudHwChoice]){    // mutually exclusive HUD hardware modes
        flagWrite(kFlagF15Hud,i==1);
        flagWrite(kFlagHud6wa,i==2);
        flagWrite(kFlagHud6wa05,i==3);
        flagWrite(kFlagHud6wb,i==4);
        flagWrite(kFlagHud6waStd,i==5);
        return;
    }
    if(i==c.def){unlink(path);return;}
    const int fd=open(path,O_WRONLY|O_CREAT|O_TRUNC,0644);
    if(fd<0)return;
    char b[16];const int n=snprintf(b,sizeof(b),"%s\n",c.values[i]);
    if(write(fd,b,(size_t)n)!=n){}
    close(fd);
}
static inline void writeGainLive(int i) {
    char live[160],tmp[168];snprintf(live,sizeof(live),"%s%s",g_top,kGainLive);snprintf(tmp,sizeof(tmp),"%s.tmp",live);
    const int fd=open(tmp,O_WRONLY|O_CREAT|O_TRUNC,0644);
    if(fd<0)return;
    char b[16];const int n=snprintf(b,sizeof(b),"%s\n",kGain.values[i]);
    if(write(fd,b,(size_t)n)!=n){}
    close(fd);
    rename(tmp,live);
}
const unsigned kAboutSlotModel[2]={1041,1043}, kAboutButton=1044, kAboutButtonModel=1046, kSlotAskModel=1051;
const unsigned kLogModel[4]={1098,1099,1100,1101};   // Logging's grey lines
const long long kLogLimit=20LL*1024*1024;   // native_service's LOG_LIMIT
// the session logs and the bytes of one logs folder (missing: nothing)
static inline void logCount(const char* dir,int* sessions,long long* bytes) {
    DIR* d=opendir(dir);
    if(!d)return;
    struct dirent* e;
    while((e=readdir(d))!=0){
        char path[400];snprintf(path,sizeof(path),"%s/%s",dir,e->d_name);
        struct stat st;
        if(stat(path,&st)!=0||!S_ISREG(st.st_mode))continue;
        *bytes+=st.st_size;
        const char* n=e->d_name;   // carplay-<session>.log, capture-<session>.log (not the -last copies)
        const char* rest=!strncmp(n,"carplay-",8)?n+8:!strncmp(n,"capture-",8)?n+8:0;
        if(rest&&*rest>='0'&&*rest<='9')++*sessions;
    }
    closedir(d);
}
const char* const kLogActive="/fs/ram3/nbt-aa-logging";
const unsigned kListenAction=703, kListenModel=791, kResetYes=731, kResetNo=732, kRebootNo=734;
// --- what a control does, for both
static inline bool boxTicked(int i) { return flagSet(kBoxes[i].flag)==kBoxes[i].tickedWhenSet; }
static inline void boxSet(int i,bool ticked) {
    const Box& b=kBoxes[i];
    flagWrite(b.flag,ticked==b.tickedWhenSet);
    if(b.flag==kFlagPanelAuto){   // "Show info overlay": the start of every session and the one running now
        if(ticked)ramFile("/fs/ram3/nbt-aa-panel-page2",false);
        ramFile("/fs/ram3/nbt-aa-panel-off",!ticked);
    }
}
static inline bool greyed(unsigned checkbox) {   // when any of its rows says so
    for(int j=0;j<kGreyedCount;++j)if(kGreyed[j].checkbox==checkbox&&flagSet(kGreyed[j].flag)==kGreyed[j].set)return true;
    return false;
}
// "Reset values"; true: Android Auto's DPI is another one now (the web server's flag is the caller's matter, before and after)
static inline bool resetAll() {
    char path[128];
    for(int i=0;i<kFlags;++i){pkgPath(kFlagFile[i],path,sizeof(path));unlink(path);}
    for(size_t i=0;i<sizeof(kOldFlags)/sizeof(kOldFlags[0]);++i){pkgPath(kOldFlags[i],path,sizeof(path));unlink(path);}
    for(int c=0;c<kChoiceCount;++c){pkgPath(kChoices[c].file,path,sizeof(path));unlink(path);}
    pkgPath(kGain.file,path,sizeof(path));unlink(path);
    ramFile(kGainLive,false);
    const Choice dpi=dpiChoice();
    const int before=choiceGet(dpi);
    pkgPath(kDpi.file,path,sizeof(path));unlink(path);
    return before!=dpi.def;
}
// About's line of slot 'a' / 'b'; running: the slot in use or 0
static inline void slotLine(char s,char running,char* line,size_t size) {
    char v[64];slotVersion(s,v,sizeof(v));
    if(!slotHas(s,kSlotMain))snprintf(line,size,"Slot %c: empty",s-'a'+'A');
    else snprintf(line,size,"Slot %c: %s%s",s-'a'+'A',v[0]?v:"no version file",s==running?" (in use)":slotHas(s,kSlotMark)?" (broken)":"");
}
static inline char slotOther(char running) { return running=='a'?'b':running=='b'?'a':slotSelected(); }   // About's button offers it
// Logging's grey lines; false: they are hidden
static inline bool loggingLines(char line[4][96]) {
    char dir[128];snprintf(dir,sizeof(dir),"%s%s",g_top,kLogActive);
    const bool on=flagSet(kFlagSessionLogs), active=access(dir,F_OK)==0;
    int sessions=0; long long bytes=0;
    pkgPath("logs",dir,sizeof(dir));
    logCount(dir,&sessions,&bytes);
    pkgPath("logs.prev",dir,sizeof(dir));
    logCount(dir,&sessions,&bytes);
    snprintf(line[0],96,"%s",on&&active?"Logging since the last start":on?"Logging starts after a reboot":"Logging stops after a reboot");
    snprintf(line[1],96,"Sessions logged: %d",sessions);
    snprintf(line[2],96,"Space used: %.1f MB of %lld MB",bytes/1048576.0,kLogLimit/1048576);
    struct statvfs fs;
    pkgPath("",dir,sizeof(dir));
    if(statvfs(dir,&fs)==0){
        const double unit=fs.f_frsize?(double)fs.f_frsize:(double)fs.f_bsize;
        snprintf(line[3],96,"Storage: %.0f MB free of %.0f MB",fs.f_bavail*unit/1048576.0,fs.f_blocks*unit/1048576.0);
    } else snprintf(line[3],96,"Storage: size not known");
    return on||active;
}

}   // namespace settings
#endif
