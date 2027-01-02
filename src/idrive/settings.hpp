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
// Written by the SRM guard (aa_guard.c) with the slot it chose and started the hook for ("slot=a"); there while the
// plugin runs through it.
const char* const kSlotSrm="/fs/ram3/nbt-aa-srm";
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
enum Flag { kFlagSplit, kFlagBackOff, kFlagPanelAuto, kFlagLarge, kFlagSw, kFlag30, kFlagFps,
            kFlagRestoreSource, kFlagAltOverlay, kFlagRounded, kFlagBtOn, kFlagTelCp,
            kFlagNavPhone, kFlagResumeOff, kFlagVoiceOff, kFlagMediaPhone, kFlagSessionLogs,
            kFlagResumeBack, kFlagPromptsMute, kFlagNavOff, kFlagSpeed, kFlag500mA, kFlagMini, kFlagCarGps,
            kFlagWebServer, kFlagPushHome, kFlagPanelPage2, kFlagTouchpad, kFlagSshServer, kFlagMenuHome, kFlagTouchCursor, kFlagTouchTwo,
            kFlagHideArrows, kFlagHideDist, kFlagHideBar, kFlagHideLanes, kFlagHideOverspeed, kFlag6waStdHud, kFlagWifiSleepOff, kFlags };
const char* const kFlagFile[kFlags]={"split800","hold-back-off","panel-at-start","decoder.panelsize","decoder.sw",
                                     "decoder.30fps","decoder.showfps",
                                     "restore-source-off","decoder.altoverlay","carplay.rounded","maintain-bt-on",
                                     "tel-to-carplay","nav-to-phone","resume-off",
                                     "voice-off","media-to-phone","session-logs","resume-back",
                                     "prompts-mute","cluster-nav-off","decoder.speedlimit","carplay.500ma",
                                     "mini-screen","car-gps-on","web-server","push-long-home",
                                     "decoder.panelpage2","touchpad","ssh-server","menu-home","touch-cursor","touch-two-fingers",
                                     "hud-hide-arrows","hud-hide-dist","hud-hide-bar","hud-hide-lanes","hud-hide-overspeed","hud-6wa-std","wifi-sleep-off"};
// the files "Reset values" removes besides kFlagFile: settings of older versions that nothing reads any more. Since
// 2026-12-21 (owner: devices are chosen one by one, the cluster's options are automatic) also gate-on ("Connect
// automatically"), wifi.off, wifi-onboard.on, bmw-to-fav8 (now bmw-app), hud-lanes, hud.on, hud-modern-3d,
// hud-top-mode, nav-street-name and decoder.screennav; since 2026-12-22 wifi-aa (the wireless program is chosen by
// the phone that comes); since 2026-12-23 resume-back-off (now resume-back, off by default);
// since 2026-12-26 speedlock-exempt (speedLockHook does it without being asked); since 2026-12-28 decoder.novolume and
// decoder.volpill (one volume popup, no choice); since 2026-12-31 decoder.debuginteraction ("Hide image") and
// favourites-first (used by nobody).
const char* const kOldFlags[]={"anamorph","center800","classic","decoder.hw","start-at-boot.off","nav-off","maintain-bt-off",
                               "call-to-carplay","carplay.480","audio-resample","wifi-onboard.off",
                               "gate-on","wifi.off","wifi-onboard.on","bmw-to-fav8","hud-lanes","hud.on",
                               "nav-street-name","decoder.screennav","wifi-aa","resume-back-off","speedlock-exempt",
                               "decoder.novolume","decoder.volpill","decoder.debuginteraction","favourites-first"};
static inline void pkgPath(const char* name,char* out,size_t size) { snprintf(out,size,"%s%s%s",g_top,kPkgDir,name); }
// a flag is its file; two of them say it in the file: decoder.panelsize "full" (the large overlay), decoder.speedlimit
// "both" (the sign in the cluster and the HUD; any content counts as on, as its readers take it)
static inline bool flagSet(Flag f) {
    char path[128];pkgPath(kFlagFile[f],path,sizeof(path));
    if(f==kFlagTouchpad&&flagSet(kFlagTouchCursor))return false;   // one or the other: the cursor wins (nbt_knob)
    if(f!=kFlagLarge)return access(path,F_OK)==0;
    char b[16]={0};const int fd=open(path,O_RDONLY);
    if(fd<0)return false;
    const int n=read(fd,b,sizeof(b)-1);close(fd);
    return n>=4&&!strncmp(b,"full",4);
}
static inline void flagWrite(Flag f,bool on) {
    char path[128];pkgPath(kFlagFile[f],path,sizeof(path));
    if(!on){unlink(path);return;}
    if(f==kFlagTouchpad||f==kFlagTouchCursor){   // the controller's pad: gestures or the cursor, ticking one unticks the other
        char o[128];pkgPath(kFlagFile[f==kFlagTouchpad?kFlagTouchCursor:kFlagTouchpad],o,sizeof(o));unlink(o);
    }
    const int fd=open(path,O_WRONLY|O_CREAT|O_TRUNC,0644);
    if(fd<0)return;
    if(f==kFlagLarge&&write(fd,"full\n",5)!=5){}
    if(f==kFlagSpeed&&write(fd,"both\n",5)!=5){}
    close(fd);
    if(f==kFlagSplit){char a[128];pkgPath("anamorph",a,sizeof(a));unlink(a);}
}
// a checkbox: its action, raBoolModel, flag, and whether ticked means the flag is there (else: absent)
struct Box { unsigned action,model; Flag flag; bool tickedWhenSet; };
const Box kBoxes[]={{721,796,kFlagSw,true},{722,797,kFlag30,true},{723,798,kFlagFps,true},
                    {733,786,kFlagRestoreSource,false},{736,788,kFlagRounded,true},
                    {903,904,kFlagResumeOff,false},{909,910,kFlagTouchpad,true},
                    {3402,3403,kFlagTouchCursor,true},{3409,3410,kFlagTouchTwo,true},
                    {1092,1093,kFlagSessionLogs,true},{1108,1109,kFlagResumeBack,true},
                    {1115,1116,kFlagPromptsMute,true},{1131,1132,kFlagNavOff,false},
                    {2601,2602,kFlag500mA,true},{3001,3002,kFlagCarGps,true},
                    {3301,3302,kFlagWebServer,true},{3304,3305,kFlagSshServer,true},{4404,4405,kFlagSpeed,true},
                    {4407,4408,kFlagAltOverlay,true},
                    {4526,4527,kFlagWifiSleepOff,true}};
const int kBoxCount=sizeof(kBoxes)/sizeof(kBoxes[0]);
// "Controller and steering wheel buttons" (page 50): a list, each row a tick of its own (as a checkbox's), its name and what it
// does; the plugin's keysEvent takes the first three by their place
struct Forward { Flag flag; bool tickedWhenSet; const char* title; const char* about; };
const Forward kForwards[]={{kFlagMediaPhone,true,"MEDIA button","Opens current music app"},
                           {kFlagTelCp,true,"TEL button","Opens the phone's dialer app"},
                           {kFlagNavPhone,true,"NAV button","Opens current navigation app"},
                           {kFlagMenuHome,true,"MENU button","Opens home screen in CarPlay / Android Auto"},
                           {kFlagPushHome,true,"Controller long press","Opens home screen in CarPlay / Android Auto"},
                           {kFlagBackOff,false,"BACK long press","Opens CarPlay / Android Auto from iDrive"},
                           {kFlagVoiceOff,false,"Voice button long press","Opens Siri / Gemini"}};
const int kForwardCount=sizeof(kForwards)/sizeof(kForwards[0]);
const unsigned kForwardList=4170, kForwardListModel=4171, kForwardListAction=4172;
// "HUD elements" (page 81): 2-line checkbox list, each row live (flag absent = ticked/shown, flag present = hidden)
const Forward kHudElements[]={{kFlagHideArrows,false,"Maneuver arrows","Shows turn arrows, roundabouts, and 3D perspective graphics"},
                              {kFlagHideDist,false,"Distance text","Shows remaining distance and unit to the next maneuver"},
                              {kFlagHideBar,false,"Distance bar","Shows the countdown progress bar within 300 m of a turn"},
                              {kFlagHideLanes,false,"Lane guidance","Shows recommended lane arrows at junctions and exits"},
                              {kFlagHideOverspeed,false,"Overspeed warning","Shows warning triangle when speed limit sign turns solid red"}};
const int kHudElemCount=sizeof(kHudElements)/sizeof(kHudElements[0]);
const unsigned kHudElemList=4510, kHudElemListModel=4511, kHudElemListAction=4512;
// rows greyed out while another flag is there (set) or not (!set): "Show speed limit" while the directions are off, Dead
// reckoning without the car's GPS, touchpad sensitivity & two fingers without cursor, "Music in navigation" while muted
struct Greyed { unsigned checkbox; Flag flag; bool set; };
const Greyed kGreyed[]={{4403,kFlagNavOff,true},{3100,kFlagCarGps,false},{3404,kFlagTouchCursor,false},{3408,kFlagTouchCursor,false},{4410,kFlagPromptsMute,true}};
const int kGreyedCount=sizeof(kGreyed)/sizeof(kGreyed[0]);
// The rows with a value (owner 2026-12-21): a row shows its name and, in a box at the right, what is chosen ("Layout
// [Full screen]"); its push opens a page with a list of the options, each a row of two lines (its name, and under it
// what it does) with a check mark at the chosen one, as iDrive's Settings >
// Time/date > Time zone. A pick writes the package file (none for the default); the page stays until the driver's
// BACK (owner 2026-12-23; stays: no longer read). Ids from base (NbtAndroidAuto.xml): the row's list base, its raListModel base + 1, its raAction
// base + 2, the action event that opens the page base + 3 (its combined action's raAction base + 5); the page's list
// base + 7, its raListModel base + 8, its raAction base + 9 (its value: the row). name and shown: the row's two
// texts (the box has room for about 15 letters: emulator 2026-12-22, see rules_patch.hpp); titles and about: an option's two lines (a line of about has room for
// about 58 letters). All English, as free text.
struct Choice { const char* file; const char* name; int n, def; unsigned base, page; bool stays;
                const char* const* values; const char* const* shown; const char* const* titles; const char* const* about; };
const char* const kOpenValues[]={"never","startup","always"};      // nbt_knob (openMode)
const char* const kOpenShown[]={"Never","Only at startup","Always"};
const char* const kOpenAbout[]={"Session is never brought to front after starting",
                                "Bring session to front only at iDrive startup",
                                "Brings session to front as it starts at all times"};
const char* const kGainValues[]={"-24","-21","-18","-15","-12","-9","-6","-3","0","3","6","9","12","15","18","21","24"}; // dB
const char* const kSideValues[]={"auto","left","right"};           // native_service (drive_side)
const char* const kSideShown[]={"Automatic","Left-hand","Right-hand"};
const char* const kSideTitles[]={"Automatic","Left-hand drive","Right-hand drive"};
const char* const kSideAbout[]={"Adjusts image based on steering wheel positioning","Driver sits on the left",
                                "Driver sits on the right"};
const char* const kSchemeValues[]={"auto","day","night"};          // patch 57: night mode
const char* const kSchemeShown[]={"Automatic","Always Light","Always Dark"};
const char* const kSchemeAbout[]={"Suggests dark mode when the headlights are on","Suggests light mode at all times",
                                  "Suggests dark mode at all times"};
const char* const kAudioSourceValues[]={"f3","f6"};                // native_service (audio_source_f6)
const char* const kAudioSourceShown[]={"Automatic","Legacy"};
const char* const kAudioSourceAbout[]={"Override Online Entertainment (F3)","Override Rear-seat Entertainment (F6)"};
const char* const kLayoutValues[]={"full","split","mini"};         // native_service, nbt_carplay, nbt_decoder
const char* const kLayoutShown[]={"Full screen","Split screen","MINI"};
const char* const kLayoutAbout[]={"1280x480, session's image covers entire display",
                                  "800x480, iDrive split screen fits on the right",
                                  "Session's image leaves the rounded edges free"};
const char* const kBtValues[]={"auto","always"};                   // boot.sh (maintain-bt-on)
const char* const kBtShown[]={"Automatic","Always"};
const char* const kBtAbout[]={"Maintains connection only for Android Auto","Maintains connection for CarPlay and Android Auto"};
const char* const kOverlayValues[]={"trip","vehicle","all","none"}; // nbt_decoder's box, as nbt_knob's overlaySet()
const char* const kOverlayShown[]={"Trip","Vehicle","All","None"};
const char* const kOverlayTitles[]={"Trip computer","Vehicle information","All of the above","None"};
const char* const kOverlayAbout[]={"Shows start time, duration, distance, average consumption and average speed",
                                   "Shows range, fuel level, consumption, temperatures and battery voltage",
                                   "Shows all data above in a larger box","Do not overlay any information over the stream"};
const char* const kBmwValues[]={"back","menu","fav8","none"};      // nbt_knob: the car's icon in CarPlay / Android Auto
const char* const kBmwShown[]={"Send BACK","Send MENU","Shortcut 8","Do nothing"};
const char* const kBmwTitles[]={"Send BACK","Send MENU","Trigger shortcut 8","Do nothing"};
const char* const kBmwAbout[]={"Go back to the previous screen in iDrive","Opens iDrive's main menu",
                               "Press button 8 on the user programmable row",
                               "The session will remain on screen"};
const char* const kHudStyleValues[]={"regular","modern","street","hollow","bold","custom"};
const char* const kHudStyleShown[]={"Classic BMW","Modern 3D","Street 3D","Sport Hollow","Minimal Bold","Custom Pack"};
const char* const kHudStyleAbout[]={"Factory BMW 6WA / 6WB cluster and HUD graphics",
                                    "3D perspective white/amber arrows with bevel and lane bar",
                                    "3D street perspective road with floating direction chevron",
                                    "Sport hollow outlined 3D arrows for high visibility",
                                    "Minimal bold clean 3D arrows without extra clutter",
                                    "User-uploaded HUD Theme Pack (hud-theme.json via WebUI)"};
const char* const kHudTopValues[]={"street","eta-dist","eta-time","off","time-dist","time-dist-fuel"};
const char* const kHudTopShown[]={"Street name","ETA + dist","ETA + time","Off","Time + dist","Time+dist+fuel"};
const char* const kHudTopTitles[]={"Street name","ETA + distance","ETA + time remaining","Off","Time + distance","Time + dist + fuel range"};
const char* const kHudTopAbout[]={"Shows the current or next street name on the top line",
                                  "Shows arrival time and remaining distance to destination",
                                  "Shows arrival time and remaining travel time",
                                  "Leaves the top line blank",
                                  "Shows remaining travel time and remaining distance",
                                  "Shows remaining time, distance, and fuel range margin"};
const char* const kHudModeValues[]={"auto","f15-colour","f15-std","6wa-scale","6wb-hud"};
const char* const kHudModeShown[]={"Automatic","6WA Colour HUD","6WA Std HUD","6WA HUD Scale","6WB + HUD"};
const char* const kHudModeTitles[]={"Automatic","6WA Colour HUD (F10 / F11 / F15)","6WA Standard HUD (F15 CN)",
                                    "6WA HUD Scale (F30 / F34 / F25)","6WB Digital Cluster + HUD"};
const char* const kHudModeAbout[]={"Detects 6WA colour HUD and 6WB HUD automatically",
                                   "Forces full-colour windscreen HUD layout (0x04/0x05 + 0x0C)",
                                   "Uses 0x02/0x03/0x04 texts, 0x05/0x06 arrows, and 0x16 bar",
                                   "Scales 6WA arrows onto monochrome/colour HUD (0x05/0x06)",
                                   "Forces 6WB digital cluster and HUD mirror (82/02)"};
const char* const kHudTargetValues[]={"both","auto","hud"};
const char* const kHudTargetShown[]={"Cluster + HUD","HUD only (Auto)","HUD only"};
const char* const kHudTargetTitles[]={"Cluster and HUD","HUD only (fallback to cluster)","HUD only (cluster always free)"};
const char* const kHudTargetAbout[]={"Shows navigation in both 6WB instrument cluster and HUD",
                                     "Shows navigation only in HUD when active; cluster when HUD is off",
                                     "Shows navigation exclusively in the 6WB Head-Up Display"};
const Choice kChoices[]={{"open-on-connect","Bring session to front",3,1,4000,46,false,kOpenValues,kOpenShown,kOpenShown,kOpenAbout},
                         {"drive-side","Driver side",3,0,4020,48,false,kSideValues,kSideShown,kSideTitles,kSideAbout},
                         {"color-scheme","Suggested Appearance",3,0,4040,49,false,kSchemeValues,kSchemeShown,kSchemeShown,kSchemeAbout},
                         {"audio-source","Playback method",2,0,4060,57,false,kAudioSourceValues,kAudioSourceShown,kAudioSourceShown,kAudioSourceAbout},
                         {"mini-screen","Layout",3,0,4100,69,false,kLayoutValues,kLayoutShown,kLayoutShown,kLayoutAbout},
                         {"maintain-bt-on","Keep phone connected",2,0,4120,72,false,kBtValues,kBtShown,kBtShown,kBtAbout},
                         {"panel-at-start","Overlay",4,3,4140,74,false,kOverlayValues,kOverlayShown,kOverlayTitles,kOverlayAbout},
                         {"bmw-app","BMW app should",4,0,4160,76,false,kBmwValues,kBmwShown,kBmwTitles,kBmwAbout},
                         {"hud-modern-3d","HUD arrow style",6,0,4180,79,false,kHudStyleValues,kHudStyleShown,kHudStyleShown,kHudStyleAbout},
                         {"hud-top-mode","HUD top line",6,0,4200,80,false,kHudTopValues,kHudTopShown,kHudTopTitles,kHudTopAbout},
                         {"cluster-f15-hud","HUD hardware mode",5,0,4220,82,false,kHudModeValues,kHudModeShown,kHudModeTitles,kHudModeAbout},
                         {"hud-target","6WB HUD output",3,0,4240,85,false,kHudTargetValues,kHudTargetShown,kHudTargetTitles,kHudTargetAbout}};
const int kChoiceCount=sizeof(kChoices)/sizeof(kChoices[0]);
static inline unsigned choiceList(const Choice& c) { return c.base+7; }
static inline unsigned choiceListModel(const Choice& c) { return c.base+8; }
static inline unsigned choiceListAction(const Choice& c) { return c.base+9; }
// These are not one file with the value (choiceGet / choiceSet keep each consistent):
//   "Playback method" (kAudioSourceChoice): the main audio source the phone's sound plays as, F3 (iDrive's Online
//     Entertainment 1, input_multich_0, the default: Automatic) or F6 (Online Entertainment 2, input_stereo_1, as
//     until 2026-12-06: Legacy), for a car without sound on F3. native_service reads audio-source once at its start
//     (so: after a reboot). With F6 this plugin still takes over Multimedia's Online Entertainment row.
//   "Layout" (kLayoutChoice): Full screen (no file), Split screen (split800: the 800x480 picture at the left, iDrive's
//     own on the right) or MINI (mini-screen: 1200x480 in the middle), as boot.sh, nbt_carplay, native_service and
//     nbt_decoder read them; MINI wins when both are there. From the next connection (native_service's
//     layout_session).
//   "Keep telephone connected over Bluetooth" (kBtChoice): Always is maintain-bt-on, Automatic none (the CarPlay-only
//     call mode; an Android Auto session keeps the telephone anyway); boot.sh at the next boot.
//   "Overlay" (kOverlayChoice): nbt_decoder's trip / vehicle box, with the files nbt_knob's overlaySet() keeps for the
//     cluster's overlay menu: None = no panel-at-start; All = decoder.panelsize "full"; Vehicle = decoder.panelpage2
//     (the small box on its second page); Trip = neither. The session that runs follows at once
//     (/fs/ram3/nbt-aa-panel-off, nbt-aa-panel-page2).
const int kAudioSourceChoice=3, kLayoutChoice=4, kBtChoice=5, kOverlayChoice=6, kHudModeChoice=10;   // indexes in kChoices
// "Audio gain" (Sound, user 2026-12-08): a gauge (component 930).
// Its raGaugeModel 933 holds the level in dB (-24 .. +24, increment 3, as the XML says); its changeAction 1111 fires
// on every rotary step so the plugin writes kGainLive in RAM (polled every 50 ms by cp_audio / aa_media_out) and
// updates text model 932 ("Audio gain: +3 dB", texts 175 .. 191) in real time; raAction 931 commits audio-gain on
// flash (none for 0 dB) and removes kGainLive. As a Choice for choiceGet / choiceSet, without actions or option models.
const Choice kGain={"audio-gain","Audio gain",17,8,0,0,false,kGainValues,0,0,0};
const unsigned kGainAction=931, kGainChangeAction=1111, kGainModel=933, kGainTextModel=932, kGainText=175;
const int kGainMin=-24, kGainStep=3;
const char* const kGainLive="/fs/ram3/nbt-aa-gain";
// "Navigation gain" (Sound): separate relative gain for navigation/guidance prompts (-24 .. +24 dB, live via RAM)
const Choice kNavGain={"nav-gain","Navigation gain",17,8,0,0,false,kGainValues,0,0,0};
const unsigned kNavGainAction=4521, kNavGainChangeAction=4524, kNavGainModel=4523, kNavGainTextModel=4522, kNavGainText=370;
const char* const kNavGainLive="/fs/ram3/nbt-aa-nav-gain";
// "Music volume during navigation" (Sound): a gauge (component 4410) as Audio gain's: the music's level while a
// prompt is mixed over it, in percent (nav-volume in the package, none for 25; read once a second by cp_audio /
// aa_media_out). Text model 4414 ("Music in navigation: 25%", texts 320 .. 340). No live file: only the text follows the
// turning. Greyed out while "Mute audio when announcing navigation" is ticked (no mixing then).
const char* const kDuckValues[]={"0","5","10","15","20","25","30","35","40","45","50","55","60","65","70","75","80","85","90","95","100"};
const Choice kDuck={"nav-volume","Music volume during navigation",21,5,0,0,false,kDuckValues,0,0,0};
const unsigned kDuckGauge=4410, kDuckAction=4411, kDuckChangeAction=4412, kDuckModel=4413, kDuckTextModel=4414, kDuckText=320;
const int kDuckMin=0, kDuckStep=5;
// "Android Auto DPI" (Display, user 2026-12-08; named so it is clear what it does): a gauge (component 1104) as
// Audio gain's, for Android Auto's DPI (the size of the phone's interface). Android Auto only (user 2026-12-08):
// CarPlay takes no DPI, only the screen's physical size, and ChairPlay found on iOS 18.6 that 100 or 400 mm wide draw
// the same picture. raGaugeModel 1107: 100 .. 200 DPI, increment 10; raAction 1105; text model 1106 ("Android Auto DPI: 150", texts 164 .. 174). The package file
// interface-dpi, none for the DPI boot.sh starts native_service with (/fs/ram3/nbt-aa-dpi-boot: 150, 140 in the classic
// picture mode, or mode.dpi / vid.dpi by hand), which is the gauge's default (kDpiBoot); native_service gives it to every
// Android Auto session (NBT_VID_DPI). The phone takes a DPI only when it connects, so a change during an Android Auto
// session asks native_service to connect it again (kReconnectFile, user 2026-12-08: right away): ByeBye, a USB reset of
// the phone, a new session with the new DPI (a few seconds without picture and sound).
const char* const kDpiValues[]={"100","110","120","130","140","150","160","170","180","190","200"};
const Choice kDpi={"interface-dpi","Android Auto DPI",11,5,0,0,false,kDpiValues,0,0,0};   // def: dpiChoice()
const unsigned kDpiAction=1105, kDpiModel=1107, kDpiTextModel=1106, kDpiText=164;
const int kDpiMin=100, kDpiStep=10;
const char* const kDpiBoot="/fs/ram3/nbt-aa-dpi-boot";
const char* const kReconnectFile="/fs/ram3/nbt-aa-reconnect";   // native_service: end the session, connect again
// "Touchpad sensitivity" (Interaction, user 2026-12-30): a gauge (component 3404) as the DPI's, only with "Touchpad moves a
// cursor". raGaugeModel 3407: 0 .. 100 %, increment 10; raAction 3405; text model 3406 (texts 310 .. 320). The package file
// touch-sensitivity, none for 50; nbt_knob reads it each time the picture is shown (PadCursor::speedOf)
const char* const kPadValues[]={"0","10","20","30","40","50","60","70","80","90","100"};
const Choice kPad={"touch-sensitivity","Touchpad sensitivity",11,5,0,0,false,kPadValues,0,0,0};
const unsigned kPadAction=3405, kPadModel=3407, kPadTextModel=3406, kPadText=350;
const int kPadMin=0, kPadStep=10;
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
    if(&c==&kChoices[kLayoutChoice])return flagSet(kFlagMini)?2:flagSet(kFlagSplit)?1:0;
    if(&c==&kChoices[kBtChoice])return flagSet(kFlagBtOn)?1:0;
    if(&c==&kChoices[kOverlayChoice])return !flagSet(kFlagPanelAuto)?3:flagSet(kFlagLarge)?2:flagSet(kFlagPanelPage2)?1:0;
    if(&c==&kChoices[kHudModeChoice]){
        char p[128];
        pkgPath("cluster-f15-hud",p,sizeof(p));if(access(p,F_OK)==0)return 1;
        pkgPath("hud-6wa-std",p,sizeof(p));if(access(p,F_OK)==0)return 2;
        pkgPath("hud-6wa-05",p,sizeof(p));if(access(p,F_OK)==0)return 3;
        pkgPath("hud.on",p,sizeof(p));if(access(p,F_OK)==0)return 4;
        return 0;
    }
    char b[16]={0};const int fd=open(path,O_RDONLY);
    if(fd<0)return c.def;
    if(read(fd,b,sizeof(b)-1)<0)b[0]=0;
    close(fd);
    for(int i=0;i<c.n;++i){const size_t l=strlen(c.values[i]);if(!strncmp(b,c.values[i],l)&&(b[l]=='\n'||b[l]==0||b[l]=='\r'))return i;}
    return c.def;
}
static inline void choiceSet(const Choice& c,int i) {
    char path[128];pkgPath(c.file,path,sizeof(path));
    if(&c==&kChoices[kLayoutChoice]){   // (flagWrite drops the old anamorph file with split800)
        flagWrite(kFlagSplit,i==1);
        flagWrite(kFlagMini,i==2);
        return;
    }
    if(&c==&kChoices[kBtChoice]){flagWrite(kFlagBtOn,i==1);return;}
    if(&c==&kChoices[kOverlayChoice]){
        if(i==3){ramFile("/fs/ram3/nbt-aa-panel-off",true);flagWrite(kFlagPanelAuto,false);return;}
        if(i==2)flagWrite(kFlagLarge,true);
        else{
            flagWrite(kFlagLarge,false);
            ramFile("/fs/ram3/nbt-aa-panel-page2",i==1);
            flagWrite(kFlagPanelPage2,i==1);
        }
        flagWrite(kFlagPanelAuto,true);
        ramFile("/fs/ram3/nbt-aa-panel-off",false);
        return;
    }
    if(&c==&kChoices[kHudModeChoice]){
        char p[128];
        pkgPath("cluster-f15-hud",p,sizeof(p));unlink(p);
        pkgPath("hud-6wa-std",p,sizeof(p));unlink(p);
        pkgPath("hud-6wa-05",p,sizeof(p));unlink(p);
        pkgPath("hud.on",p,sizeof(p));unlink(p);
        if(i==1){pkgPath("cluster-f15-hud",p,sizeof(p));int fd=open(p,O_WRONLY|O_CREAT|O_TRUNC,0644);if(fd>=0)close(fd);}
        else if(i==2){pkgPath("hud-6wa-std",p,sizeof(p));int fd=open(p,O_WRONLY|O_CREAT|O_TRUNC,0644);if(fd>=0)close(fd);}
        else if(i==3){pkgPath("hud-6wa-05",p,sizeof(p));int fd=open(p,O_WRONLY|O_CREAT|O_TRUNC,0644);if(fd>=0){if(write(fd,"0.63,60,51\n",11)!=11){}close(fd);}}
        else if(i==4){pkgPath("hud.on",p,sizeof(p));int fd=open(p,O_WRONLY|O_CREAT|O_TRUNC,0644);if(fd>=0){if(write(fd,"0101 02 0\n",10)!=10){}close(fd);}}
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
static inline void writeNavGainLive(int i) {
    char live[160],tmp[168];snprintf(live,sizeof(live),"%s%s",g_top,kNavGainLive);snprintf(tmp,sizeof(tmp),"%s.tmp",live);
    const int fd=open(tmp,O_WRONLY|O_CREAT|O_TRUNC,0644);
    if(fd<0)return;
    char b[16];const int n=snprintf(b,sizeof(b),"%s\n",kNavGain.values[i]);
    if(write(fd,b,(size_t)n)!=n){}
    close(fd);
    rename(tmp,live);
}
const unsigned kAboutSlotModel[2]={1041,1043}, kAboutButton=1044, kAboutButtonModel=1046, kSlotAskModel=1051;
const unsigned kLogModel[4]={1098,1099,1100,1101};   // Logging's grey lines
const long long kLogLimit=20LL*1024*1024;   // native_service's log_limit: 10 MB each for logs and logs.prev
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
// the device lists of Connections (devices.hpp): their components, raListModels and raActions (a push carries the row);
// "Manage USB devices": its OK; "Manage Bluetooth devices": the button's action and the focus events that open
// iDrive's own Bluetooth page, used in turn (iDrive refuses a focus event from its 11th use on)
const unsigned kUsbList=4420, kUsbListModel=4421, kUsbListAction=4422;
const unsigned kForgetList=4425, kForgetListModel=4426, kForgetListAction=4427, kForgetOk=4429;
const unsigned kBtList=4430, kBtListModel=4431, kBtListAction=4432;
// the line under a device list that has no rows, and its text model (the web page shows it by that)
const unsigned kUsbEmpty=5010, kForgetEmpty=5011, kBtEmpty=5012, kUsbEmptyModel=6072, kForgetEmptyModel=6073, kBtEmptyModel=6074;
const char* const kNoEntries="(no entries)";
const unsigned kManageBtAction=4434, kManageBtEvent=4440, kManageBtEvents=10;
// --- what a control does, for both
static inline bool boxTicked(int i) { return flagSet(kBoxes[i].flag)==kBoxes[i].tickedWhenSet; }
static inline void boxSet(int i,bool ticked) { flagWrite(kBoxes[i].flag,ticked==kBoxes[i].tickedWhenSet); }
static inline bool forwardTicked(int i) { return flagSet(kForwards[i].flag)==kForwards[i].tickedWhenSet; }
static inline bool forwardPush(int row) { if(row<0||row>=kForwardCount)return false;flagWrite(kForwards[row].flag,!flagSet(kForwards[row].flag));return true; }
static inline bool hudElemTicked(int i) { return flagSet(kHudElements[i].flag)==kHudElements[i].tickedWhenSet; }
static inline bool hudElemPush(int row) { if(row<0||row>=kHudElemCount)return false;flagWrite(kHudElements[row].flag,!flagSet(kHudElements[row].flag));return true; }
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
    pkgPath("hud-6wa-05",path,sizeof(path));unlink(path);
    pkgPath("hud-6wa-std",path,sizeof(path));unlink(path);
    pkgPath("cluster-f15-hud",path,sizeof(path));unlink(path);
    pkgPath("hud-target",path,sizeof(path));unlink(path);
    pkgPath(kGain.file,path,sizeof(path));unlink(path);
    ramFile(kGainLive,false);
    pkgPath(kNavGain.file,path,sizeof(path));unlink(path);
    ramFile(kNavGainLive,false);
    pkgPath(kPad.file,path,sizeof(path));unlink(path);
    pkgPath(kDuck.file,path,sizeof(path));unlink(path);
    const Choice dpi=dpiChoice();
    const int before=choiceGet(dpi);
    pkgPath(kDpi.file,path,sizeof(path));unlink(path);
    return before!=dpi.def;
}
// About's line of slot 'a' / 'b'; running: the slot in use or 0. "(in use, srm)": loaded through the SRM part
// (user 2026-12-22)
static inline void slotLine(char s,char running,char* line,size_t size) {
    char v[64];slotVersion(s,v,sizeof(v));
    bool srm=false;
    if(s==running){const int fd=openRam(kSlotSrm);if(fd>=0){srm=true;close(fd);}}
    if(!slotHas(s,kSlotMain))snprintf(line,size,"Slot %c: empty",s-'a'+'A');
    else snprintf(line,size,"Slot %c: %s%s",s-'a'+'A',v[0]?v:"no version file",s==running?srm?" (in use, srm)":" (in use)":slotHas(s,kSlotMark)?" (broken)":"");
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
