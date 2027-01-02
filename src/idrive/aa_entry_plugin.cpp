// libNbtAndroidAutoMain.so - the "CarPlay / Android Auto" app (HMI plugin; its place in iDrive: the XML's
// applicationType). Since 2026-12-06 (user) it is in a slot, NbtAndroidAutoRT/slot-a or slot-b, and loaded by the
// loader libNbtAndroidAuto.so that iDrive loads (aa_loader.c: which slot, the "unproven" mark, the stick).
//
// The picture is not drawn by this page: nbt_decoder shows the car's video window in front of the HMI. This plugin
//   - the main page is the hold state 13 (user 2026-12-04: the entry and start at boot open it directly; the menu page
//     10 and the status page 14 are gone, see "the pages" below), iDrive's TerminalUI page type, the picture flag cleared
//     (/fs/ram3/nbt-aa-hidden removed): in full screen the picture while a session runs, else a normal page (holdView) with
//     the connection status (from /fs/ram3/nbt-aa-state, written by native_service at least every 2 s) and what OPTION and a
//     long BACK do. Its focus creates /fs/ram3/nbt-aa-request.
//   - OPTION there: iDrive's option panel with Settings (40) and its pages behind it (see "the pages" below)
//   - brings Android Auto / CarPlay to the front: iDrive is moved to the inert hold state 13, where controller turns /
//     pushes / tilts do nothing in iDrive (nbt_knob forwards them to the phone). Same idea as the NBT-AAD reference
//     rhmiapp state 13 and iDrive's own ST_CarPlay state.
//   - 13 in full screen (2026-11-28): iDrive gives it the controller, so tilts and BACK stay on it (no more re-holds
//     after BACK / tilts, no more nbt_knob guards)
//   - MENU / MEDIA / NAV / COM / MAP / OPTION leave the page the iDrive way: the picture hides, the session keeps running
//     in the background; the entry brings it back at once.
//   - "Reboot" (System; page 33 asks, Yes leads to the inert page 34, No back to 42): reboots the head unit with nbt_reset
//     (UDS 11 01 to the head unit's own diagnostic server).
//   - "Logging" (Developer Options, page 56, user 2026-12-07): persistent logging on / off and, in grey, what it has kept (below).
// Hold states 13..20 are nested (see "hold states" below). Loop guard: at most 10 hold events per minute.
// ABI as in experiments/png-pipeline/dynamic_image_plugin.cpp (vehicle-tested PluginApp ctor, addHandler(state,1,...) focus events, post()).
// Checked in this car's libraries: PluginApp::triggerEvent(unsigned), updateModel(unsigned, TextID const&),
// TextID(unsigned) = ID(id, 0x28) (libCoreFramework.A.so); focusEvent/parentId are known to this HmiMain3D.
#include "nbt_image_abi.hpp"
#include "pdc_state.hpp"
#include "call_cover.hpp"
#include "vehicle_feed.hpp"
#include "dr_page.hpp"
#include "oe_probe.hpp"
#include "oe_audio_probe.hpp"
#include "lum_probe.hpp"
#include "coding_row.hpp"
#include "../carplay/nbt_keygen.h"
#include "../wifi/vin7.h"
#include "settings.hpp"
#include "devices.hpp"
#include "rules_patch.hpp"
#include <fcntl.h>
#include <errno.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/mman.h>
#include <sys/procfs.h>
#include <sys/pathmgr.h>
#include <dirent.h>
#include <spawn.h>
#include <signal.h>
#include <setjmp.h>
#include <pthread.h>
#include <new>
extern char** environ;
namespace bmw {
class IDispatcher; class Bundle; class IPluginApp;
// Parcel (libCoreFramework): 0x14 bytes {data, size, capacity, allocator, position} (Parcel() @0xbd46). Parcel(bool), Parcel(int)
// are only used for setProperty below; those parcels are created once and kept (no exported destructor).
class Parcel { public: Parcel(bool); Parcel(int); bool readBool(bool&) const;
               // a gauge's action ("Audio gain"): its bytes (_ZNK3bmw6Parcel4sizeEv, _ZNK3bmw6Parcel10getRawDataEv;
               // a Parcel holds its values big-endian, without tags: readInt32 @0xc02e)
               unsigned size() const; const unsigned char* getRawData() const;
               private: uint32_t storage_[5]; };
template<class R,class A1,class A2,class A3,class A4> struct Delegate {
    void* object;
    R (*stub)(void*,A1);
};
typedef Delegate<bool,const Parcel&,void,void,void> ActionDelegate;
typedef Delegate<bool,const BasicString<unsigned short>&,void,void,void> CdsDelegate;
class TextID {
public:
    explicit TextID(unsigned id);   // _ZN3bmw6TextIDC1Ej -> ID(id, 0x28): {u32 id, u32 type}, trivially destructible
private:
    uint32_t storage_[4];           // 8 bytes used, extra room is harmless
};
struct ImageID { uint32_t id, type; };   // type 0x57: one of iDrive's own pictures (PreinstImageID)
class PluginApp {
public:
    PluginApp(IDispatcher&,BasicString<char>,const Bundle&,const Bundle&);
    ~PluginApp();
    void post(Runnable*,unsigned);
    void triggerEvent(unsigned);
    void updateModel(unsigned,const TextID&);
    void updateModel(unsigned,const ImageID&);   // imageIdModel
    void updateModel(unsigned,int);   // _ZN3bmw9PluginApp11updateModelEji (in this car's libAppFramework.A.so)
    void addHandler(unsigned,unsigned,const ActionDelegate&);
    // _ZN3bmw9PluginApp10addHandlerEjRKNS_8DelegateIbRKNS_6ParcelEvvvEE: an raAction's handler (the command map that
    // PluginApp::invokeCommand(action id, parcel) calls, libAppFramework.A.so 2026-11-27)
    void addHandler(unsigned,const ActionDelegate&);
    void updateModel(unsigned,bool);  // raBoolModel (checkbox)
    // _ZN3bmw9PluginApp11updateModelEjPKc (this car's libAppFramework.A.so): an raDataModel's text, as BMW's own pages
    // fill labels such as "BT Name:" (About, 2026-12-06)
    void updateModel(unsigned,const char*);
    // this car's libAppFramework.A.so (2026-11-17): start() = state 0/4 -> 1 + PluginAppHandler::start() (the queue of
    // post()ed runnables is served from then on); the HMI calls it only when the page is first opened.
    bool start();
    // _ZN3bmw9PluginApp4stopEv: deactivates if active, finalizes, stops PluginAppHandler, waits for its semaphore, and
    // unregisters from the dispatcher (~PluginApp only calls deactivate() in state 2 and skips stop()).
    void stop();
    void cdsAddPropertyChangedEventHandler(BasicString<char>&,unsigned,const CdsDelegate&);
    void cdsRemovePropertyChangedEventHandler(BasicString<char>&);
    // _ZN3bmw9PluginApp11setPropertyEjjRKNS_6ParcelE: component, RHMI property id (1 enabled, 2 selectable, 3 visible,
    // as in BimmerGestalt's RHMIProperty), value
    void setProperty(unsigned,unsigned,const Parcel&);
    // _ZN3bmw9PluginApp11updateModelEjRKNS_13DataTableBaseE: an raListModel's table (emulator 2026-12-21)
    void updateModel(unsigned,const class DataTableBase&);
private:
    uint32_t opaque_[1024];
};
// A list's table (libCoreFramework; emulator 2026-12-21): DataTableBase {Map* columns, unsigned n}, one Map per column
// (0x18 bytes each), keyed by the row, so at(row, col) = columns[col][row]. A cell is a Variant: one pointer to a box
// with the vtable {~D1, ~D0, type() const, clone() const}; type() says what it holds: 0x22 a BasicString<char>
// (Latin-1), 0x25 a BasicString<unsigned short> (UTF-16; both read by the same code, HmiMain3D B13322A 0x8d728b0 and
// H14163B 0x8e494c0), 0x57 a PreinstImageID {id, 0x57}: one of iDrive's own pictures. The HMI clones the cells; ours are not
// freed (no ~Map is exported, and whether updateModel() is done with the table when it returns is not known), so a
// table is only sent when what it shows changed.
class Variant {
public:
    struct Box { virtual ~Box() {} virtual int type() const=0; virtual Box* clone() const=0; };
    Box* obj;
};
template<class K,class V> class Map {
public:
    Map():table_(0),hashSize_(17),count_(0),free_(0),blocks_(0),blockSize_(10) {}
    V& operator[](const K&);   // _ZN3bmw3MapIjNS_7VariantEEixERKj
private:
    void* table_; unsigned hashSize_,count_; void* free_; void* blocks_; unsigned blockSize_;
};
class DataTableBase {
public:
    DataTableBase(Map<unsigned,Variant>*,unsigned);
private:
    unsigned char s_[16];
};
}
namespace {
using namespace settings;   // the menu's settings: shared with the web server
const char* const kRequest="/fs/ram3/nbt-aa-request";
const char* const kHidden="/fs/ram3/nbt-aa-hidden";
const char* const kBehind="/fs/ram3/nbt-aa-behind";   // see behind()
const char* const kPage="/fs/ram3/nbt-aa-page";       // our page is on the screen, also under a popup (nbt_knob, resumeBackIfNeeded)
const char* const kHmiDown="/fs/ram3/nbt-aa-hmi-down";
const char* const kState="/fs/ram3/nbt-aa-state";
const char* const kLeave="/fs/ram3/nbt-aa-leave";
// BACK (car 2026-11-17): iDrive's BACK goes back in iDrive's history, also from the deepest hold level (log: "hold focus
// 0, level 7" -> "page left", never level 6), so it left Android Auto while the phone went back as well. nbt_knob writes
// this flag on the driver's BACK while the picture is on screen; when the page is left within 2 s of it, the Checker
// brings Android Auto back with one hold event (hold(): 1 per s, 10 per minute).
// TerminalUI (2026-11-28): the hold state 13 is a <terminalUI> state (iDrive's CTerminalUIState, the stock
// TerminalUIApp's page type). Its property 13 is TERMINALUI_FULLSCREEN (HmiMain3D CTerminalUIState::setProperty,
// 0x896338e in this build: property id - 11 indexes its jump table; 13 with a bool true -> changeToFullscreeenView,
// false -> changeToNormalView). Set on every focus of state 13. Its raAction (726) is what the state sends for the
// controller events it takes (onViewEvent / mapKeyCodeToA4AParam): only counted and logged for now.
const unsigned kTuiFullscreenProperty=13, kTuiAction=726;
// Bringing the page up (user 2026-12-06: action events only, as OrpheeGT does): hold() sends actionEvent 785, which
// performs combinedAction 727 = raAction 728 (logged) + hmiAction 729 to the hold state 13, as if the driver had chosen
// the entry. HmiMain3D's CActionEvent::perform refuses only a plain hmiAction, and has no use counter. Until 2026-12-06
// this was only the first request after an HMI start (car 2026-11-28: with the TerminalUI hold state in the app, iDrive
// ignored every focus event of ours until one of our pages had been opened); after that the plugin sent focus events
// from a pool of 500 (200..699), because CFocusEvent::perform refuses each focus event from its 11th use on (car
// 2026-11-18) and iDrive often ignored every second one.
const unsigned kEvOpenApp=785, kOpenAppAction=728;
// In full screen the state also keeps MENU and BACK from iDrive (car 2026-11-28; OPTION, COM, MEDIA, NAV, MAP still
// reach it). On MENU and a long BACK (a short one goes to the phone), nbt_knob writes kTuiKey; KeyWatch (every 100 ms
// while the hold state has the focus) then sets the property back to false (changeToNormalView: iDrive gets its keys
// again) and answers with kRekey, on which nbt_knob sends that key to iDrive once more.
const char* const kTuiKey="/fs/ram3/nbt-aa-tuikey";
const char* const kRekey="/fs/ram3/nbt-aa-rekey";
const char* const kBackHeld="/fs/ram3/nbt-aa-back-held";   // nbt_knob: the long BACK that opened our page is still down
const unsigned kHoldState=13, kFocus=1, kVisible=11;
// The page (rules_patch.hpp, phonePage) is one of iDrive's own pages: its title, then the status line (label 41, model 761), an empty
// line, and in grey what OPTION and a long BACK do (848, 987).
const unsigned kHoldStatusModel=761;
// The session's stage (user 2026-12-07): while native_service's state is a session being set up (connecting, starting,
// running) and /fs/ram3/nbt-aa-step names a stage (not "ready"), label 1084 shows it in place of label 41, on two lines
// (1084, 1085; words wrapped at kStepWidth characters, English only). Otherwise label 41
// shows the status as before and 1085 stays empty. native_service, nbt_carplay and oneplus_native write the file
// (docs/FORK-CHANGES.md); "ready" when the first picture arrived. kStepWidth: emulator 2026-12-07, a line of 34
// characters lost its start (iDrive shows the end of a label too long for it), 31 did not; 30 leaves room for wide
// letters.
const unsigned kStatusLabel=41, kStepLabel=1084, kStepModel1=1086, kStepModel2=1087, kStepWidth=30;
// TERMINALUI_VIDEMODEVISIBLE: the page's layer for a video behind iDrive's window (rules_patch.hpp). The plugin
// interface's own number, 49 in HmiMain3D B13322A, G14024I and H14163B alike (the case of its log text, 2026-12-23).
const unsigned kTuiSeeThrough=49;
const char* const kStepFile="/fs/ram3/nbt-aa-step";
// --- the pages (user 2026-12-04; the menu page 10 of 2026-11-27 and the status page 14 are gone; no menu entry since
//   2026-12-06, applicationType CarSharing, application 16: ConnectedDrive left alone): a long BACK and "Bring session to front" open the hold
//   state 13 (above). OPTION there: iDrive's option panel -> Settings, page 40. The menu (owner 2026-12-21; the
//   texts are the owner's): one page per topic, the rows as NbtAndroidAuto.xml lists them, what each writes in
//   settings.hpp (kBoxes, kChoices) and devices.hpp:
//     Connections (65): USB (70: the learned USB devices, a tick each = use it over USB; "Limit supplied power for
//       connected device", carplay.500ma; Manage USB devices, 73: the marked ones are forgotten with OK), Wireless (71:
//       the car's paired phones, a tick each = wireless allowed; Manage Bluetooth devices opens iDrive's own Bluetooth
//       page), Bring session to front (46, open-on-connect), Keep phone connected (72,
//       maintain-bt-on, from the next boot)
//     Display (66): Layout (69), Driver side (48), Suggested Appearance (49), Overlay (74: what nbt_decoder's box shows) and
//       its side, rounded corners, Android Auto DPI (a gauge, kDpi)
//     Sound (67): Listen to CarPlay / Android Auto (828 / 791, its text by the phone: ticked while the main source is
//       ours, nbt_knob's nbt-aa-source vs nbt-aa-auxsource; a push asks nbt_knob, nbt-aa-listen, for that source and
//       play; greyed out without a session), Audio gain (a gauge, kGain),
//       Navigation gain (a gauge, kNavGain), Mute audio when announcing navigation (prompts-mute), Music in navigation
//       (a gauge, kDuck), the resume and restore rows, Playback method (57, after a reboot)
//     Interaction (68): Controller and steering wheel buttons (50, kForwards: MEDIA, TEL, NAV, MENU, the long presses:
//       nbt_knob; see redirectJump), Use controller touchpad (touchpad: nbt_knob), Touchpad moves a cursor
//       (touch-cursor, touch-sensitivity, touch-two-fingers), BMW app should (76, bmw-app)
//     Navigation (58): Show directions in cluster / HUD (no cluster-nav-off), Show speed limit (decoder.speedlimit),
//       the car's GPS (car-gps-on, see CdsSubscribe; after a reboot), Dead reckoning (61, see kDrState)
//     System (42): Developer Options (77: Logging, 56; the web server, web-server: web-server.sh of the slot starts
//       nbt_remote or ends it; software decoding and 30 FPS, after a reboot; the frame rate), Reset (44: every setting to its
//       default, no device used),
//       Reboot (33 / 34), About (52: the slots, Reboot and use slot B / A, 53)
//   A row with a value is a list of one row, drawn as two plain columns (no rule of ours); its push opens
//   the selection page (choiceRowAction), a list of the options (choiceTable, choiceListAction). The device lists are lists with a tick as their first column (deviceTable).
// Checkboxes are raActions (PluginApp::addHandler(action, delegate)): the plugin flips the flag file and sets the
// raBoolModel. Flags are read live by their users (native_service before every connection, nbt_knob on every BACK,
// nbt_decoder every second); those marked * (in the text) only apply after a reboot.
// The slot this plugin was loaded from (user 2026-12-06): the loader writes it to /fs/ram3/nbt-aa-slot-info
// ("running=a", aa_loader.c). boot.sh, nbt_reset and the other programs of this version are in that slot's folder; the
// settings stay in kPkgDir, shared by both slots. Not loaded from a slot (no such line): kPkgDir, as before.
const char* const kSlotInfo="/fs/ram3/nbt-aa-slot-info";
// kSlotSrm (settings.hpp): when it is there the slot checks were already done in the SRM part, so the loader's
// slot-info is not needed.
// Start-up after CarPlay / Android Auto was on screen at switch-off (local, user 2026-12-17, F31 NBT_B13185A): iDrive
// reopens its last screen at start; ours does not exist yet then, so iDrive fell back to our application's menu
// (Settings, Brightness focused). With the radio on screen at switch-off: no problem. This package file says our page
// had the focus when the HMI went down: created on its focus, removed 3 s after a lost focus (LastScreenClear: not if
// the focus came back, and not within 15 s of a key / display change, i.e. switching off). At the next start the plugin
// sends MENU (iDrive's main menu, the default page) once (StartMenu), unless our page has the focus by then.
const char* const kLastOnAa="/var/opt/hmi/data/rw/NbtAndroidAutoRT/last-screen-aa";
const unsigned kStartMenuDelayMs=10000;   // after create (car: create at ~12 s of uptime, CDS at +3 s)
const char* const kSlotProven="proven";
char g_slot=0;
char g_slotDir[128];
bool g_viaSrm=false;
void slotFind() {
    g_slot=0;
    g_viaSrm=false;
    char b[64]={0};
    int fd=open(kSlotSrm,O_RDONLY);
    if(fd>=0){
        if(read(fd,b,sizeof(b)-1)<0)b[0]=0;
        close(fd);
        const char* s=strstr(b,"slot=");
        if(s&&(s[5]=='a'||s[5]=='b')){g_slot=s[5];g_viaSrm=true;}
    }
    if(!g_slot){
        b[0]=0;
        fd=open(kSlotInfo,O_RDONLY);
        if(fd>=0){if(read(fd,b,sizeof(b)-1)<0)b[0]=0;close(fd);}
        const char* r=strstr(b,"running=");
        if(r&&(r[8]=='a'||r[8]=='b'))g_slot=r[8];
    }
    if(g_slot)snprintf(g_slotDir,sizeof(g_slotDir),"%sslot-%c/",kPkgDir,g_slot);
    else snprintf(g_slotDir,sizeof(g_slotDir),"%s",kPkgDir);
}
void slotPath(const char* name,char* out,size_t size) { snprintf(out,size,"%s%s",g_slotDir,name); }
const unsigned kSettingsState=40, kSystemState=42, kResetState=44;
const unsigned kUsbState=83, kUsbModel1=3920, kUsbModel2=3921, kUsbButton=3930, kUsbYes=3936, kUsbNo=3938;
// the other menu pages with rows the plugin keeps up to date; menuMask bit kPageBit << i (see menuMask)
const unsigned kPageBit=1024;
const struct { unsigned state; const char* name; } kPages[]={{65,"connections focus"},{66,"display focus"},{67,"sound focus"},
    {68,"interaction focus"},{58,"navigation focus"},{77,"developer options focus"},{70,"usb devices focus"},
    {73,"manage usb devices focus"},{71,"wireless devices focus"},{50,"buttons focus"},{81,"hud elements focus"}};
const int kPageCount=sizeof(kPages)/sizeof(kPages[0]);
const unsigned kUsbPageBit=kPageBit<<6, kForgetPageBit=kPageBit<<7, kBtPageBit=kPageBit<<8, kForwardPageBit=kPageBit<<9, kHudElemPageBit=kPageBit<<10;
// The ticks of the lists: iDrive's own checkbox pictures (PreinstImageID), and the check mark of a selection page's
// chosen option with its empty picture. rulesLink() reads them from the car's widget file by the widgets' names
// (rulespatch::tickPictures: checkablebutton2d, selectionlist2d); no number of ours (owner 2026-12-23). 0: none.
unsigned g_tickOn=0, g_tickOff=0;
unsigned g_markOn=0, g_markOff=0;
bool g_seeThrough=false;  // rulesLink(): our page has its own rule, kTuiSeeThrough shows a window behind iDrive's
const unsigned kListenButton=828, kPropEnabled=1, kPropVisible=3, kPropX=20, kPropY=21;
// OPTION in Android Auto / CarPlay (user 2026-11-28): the hold state's optionComponents (XML), iDrive's own option
// panel, titled by model 759, with only Settings (829 -> page 40). Car 2026-11-28: a focus event to page 40 on OPTION
// was ignored, iDrive's OPTION took the focus.
void plog(const char* what,int a);   // below, as the next
bool runSlotProgram(const char* name,const char* args,const char* log,const char* rc);
// "Enable web server": what runs is made to fit the flag, in a process of its own
void webServerSync() { if(!runSlotProgram("web-server.sh","","/dev/null","/dev/null"))plog("web server: its script could not be started",0); }
// About (Settings > About, user 2026-12-06): its focus, its raDataModels (each slot's version), the button for the
// slot not in use (its text model, greyed out when that slot is empty), page 53's question and its No
const unsigned kAboutState=52, kSlotAskState=53;
const unsigned kSlotNo=1055;
const unsigned kUninstallState=45, kUninstallNo=4474;
// --- "Logging" (Developer Options, page 56, user 2026-12-07) --------------------------------------------------------------------
// [ ] Enable persistent logging * (session-logs in the package, off by default; boot.sh reads it at the next start of
// the service: the session programs' logs go to the package's logs folder instead of RAM, native_service keeps that
// folder and logs.prev under 20 MB, see installer/payload/slot/boot.sh). Under it, in grey and only while logging is on
// or was on at this start (/fs/ram3/nbt-aa-logging, boot.sh): whether it runs ("since the last start", "starts after a
// reboot", "stops after a reboot"), the sessions logged (CarPlay's and Android Auto's session logs in logs and
// logs.prev), the space the two folders take of the 20 MB, and the free and whole size of the storage they are on.
// Free text, English only. Read at each focus of the page and after each tick, nothing in the background.
const unsigned kLogState=56, kLogLine[4]={1094,1095,1096,1097};

// Navigation > Dead reckoning (page 61, user 2026-12-15): what CarPlay's location learned of the car's wheels and yaw rate,
// or how far the learning is (dr_page.hpp), read every 500 ms while the page has the focus; "Reset dead reckoning
// learning" (page 62 asks): the kept file goes, and a running nbt_carplay forgets it too (kDrReset; without one the
// request waits for the next session, where it changes nothing more). "Reset values" leaves it alone: it is measured, not
// a setting.
const unsigned kDrState=61, kDrLine=3110, kDrModel=3120, kDrButton=3130, kDrYes=3136, kDrNo=3138;
const char* const kDrRam="/fs/ram3/nbt-aa-dr";
const char* const kDrReset="/fs/ram3/nbt-aa-dr-reset";
const char* const kDrKept="carplay/wheel-scale";           // in the package
const char* const kDrLive="/fs/ram3/nbt-aa-location-status";   // nbt_carplay, every 10 s while it runs
enum { kTxtUseSlotA=150, kTxtUseSlotB=151, kTxtAskSlotA=152, kTxtAskSlotB=153 };   // make_aa_entry_resources.py
char g_aboutSlot=0;     // the slot About's button offers: set at About's focus
char g_pendingSlot=0;   // "Reboot and use slot B / A": set by page 53's focus, cleared by page 33's (plain Reboot)
bool g_pendingUninstall=false;   // "Uninstall": set by page 45's focus, consumed by page 34's reboot focus
// text ids in NbtAndroidAuto_ALL_Texts.zip (make_aa_entry_resources.py)
enum { kTxtConnectUsb=2, kTxtNoPhone=3, kTxtStarting=4, kTxtRunning=5, kTxtReplug=6, kTxtUnsupported=7,
       kTxtServiceDown=8, kTxtSeveral=9, kTxt169=11, kTxtWide=12, kTxt169On=16, kTxtWideOn=17,
       kTxtReboot=46,
       kTxtTitleAny=1, kTxtTitleCarPlay=57, kTxtTitleAndroid=58,
       kTxtListenAny=59, kTxtListenCarPlay=60, kTxtListenAndroid=61,
       kTxtUsbNotEnabled=305,
       // the page title (model 759) with six leading spaces, only with Display > Layout: MINI: the MINI theme's arc
       // crosses the plain title there (issue #14; BMW themes keep the flush-left title 1 / 57 / 58)
       kTxtPageTitleAny=400, kTxtPageTitleCarPlay=401, kTxtPageTitleAndroid=402 };
// By the phone that is connected (user 2026-11-28): the page titles (model 759, TargetPoll; with Layout: MINI the
// padded ids 400..402 so the arc does not cross them) and the "Listen to ..."
// checkbox (model 757, showModels). Not the entry button (model 3, stays "CarPlay / Android Auto"): with the entry
// button's model changed at run time, iDrive ignored every focus event of ours after a boot until the app had been
// entered by hand (car 2026-11-28: start at boot, long BACK).
const unsigned kTitleModel=759, kListenTextModel=757;
void touch(const char* path) { int fd=open(path,O_WRONLY|O_CREAT|O_TRUNC,0644); if(fd>=0)close(fd); }
// --- automatic start of the Android Auto service (boot.sh of the persistent package), like the NBT-AAD reference:
// QNX spawn() into a new process group, no zombie, stdin/out/err /dev/null. Rate-limited to one start per 30 s.
long g_lastLaunch=0;
long mono_s() { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return (long)t.tv_sec; }
void launchService() {
    long t=mono_s();
    if(g_lastLaunch&&t-g_lastLaunch<30)return;
    g_lastLaunch=t;
    char boot[160];slotPath("boot.sh",boot,sizeof(boot));   // the slot's own (2026-12-06)
    if(access(boot,R_OK)!=0)return;
    int nul=open("/dev/null",O_RDWR);
    if(nul<0)return;
    int fdmap[3]={nul,nul,nul};
    struct inheritance inh;
    memset(&inh,0,sizeof(inh));
    inh.flags=SPAWN_SETGROUP|SPAWN_SETSIGDEF|SPAWN_SETSIGMASK|SPAWN_NOZOMBIE;
    inh.pgroup=SPAWN_NEWPGROUP;
    sigfillset(&inh.sigdefault);
    sigemptyset(&inh.sigmask);
    char* argv[]={(char*)"/bin/sh",boot,0};
    char* envp[]={(char*)"PATH=/bin:/usr/bin:/sbin:/usr/sbin:/opt/sys/bin",0};
    spawn("/bin/sh",3,fdmap,&inh,argv,envp);
    close(nul);
}
void plog(const char* what,int a);
// started once from create(): factory-time posts did not run on this HMI (2026-11-06), so a detached thread waits
// no delay (user 2026-11-12): boot.sh is started as soon as the HMI has created the plugin
void* autostartThread(void*) { launchService(); return 0; }
// The slot's "unproven" mark (aa_loader.c, user 2026-12-06): this start ran 2 minutes, so the slot is good; a start that
// does not get so far (iDrive or the head unit went down) leaves it, and the loader starts the other slot next time.
// Once per version (user 2026-12-11): the file "proven" goes into the slot with it, and the loader no longer sets the
// mark, so a later start cut short (woken by a door, asleep again within 2 minutes: car 2026-12-10) does not take the
// slot away; the installer removes "proven" with a new version. A slot proven before: nothing to do here.
// A mark newer than this start is the installer's, writing into this very slot (--slot): it stays, the installer
// removes it when the slot is complete, and the slot is not proven.
// The stability notice (user 2026-12-11): during those 2 minutes nbt_decoder shows "Checking new version for stability
// (m:ss)..." in red over iDrive and over the phone's picture, then "Successfully validated..." in green for 10 s
// (src/android_auto/decoder/nbt_decoder.c, "the stability notice"). kNoticeFile tells it which and until when, in
// CLOCK_MONOTONIC seconds (the same clock in every process): "checking <end>" or "validated <end>". No file: nothing
// to show. In RAM, so a reboot ends it.
const char* const kNoticeFile="/fs/ram3/nbt-aa-notice";
time_t g_startTime=0;
volatile sig_atomic_t g_stopping=0;
void noticeSet(const char* what,long end) {
    if(!what){unlink(kNoticeFile);return;}
    char text[48],tmp[64];
    const int n=snprintf(text,sizeof(text),"%s %ld\n",what,end);
    snprintf(tmp,sizeof(tmp),"%s.tmp",kNoticeFile);
    const int fd=open(tmp,O_WRONLY|O_CREAT|O_TRUNC,0644);
    if(fd<0)return;
    const bool ok=n>0&&write(fd,text,(size_t)n)==n;
    close(fd);
    if(ok)rename(tmp,kNoticeFile); else unlink(tmp);
}
// until the monotonic second end (looked at every 250 ms); false when destroy() came first
bool provenWait(long end) {
    while(mono_s()<end){
        if(g_stopping)return false;
        usleep(250000);
    }
    return !g_stopping;
}
// started by create() only for a slot not proven yet (g_slotProven): a proven one runs nothing of this
bool g_slotProven=false;
void* provenThread(void*) {
    const long end=mono_s()+120;
    noticeSet("checking",end);
    plog("slot not proven yet: checking for 2 minutes, the notice on screen",0);
    if(!provenWait(end)){noticeSet(0,0);return 0;}
    char mark[160];slotPath(kSlotMark,mark,sizeof(mark));
    struct stat st;
    if(stat(mark,&st)==0&&st.st_mtime>g_startTime+5){
        plog("slot ran 2 minutes, its mark is newer (an install): kept",0);
        noticeSet(0,0);
        return 0;
    }
    const int removed=unlink(mark)==0?1:0;
    char proven[160];slotPath(kSlotProven,proven,sizeof(proven));touch(proven);
    plog("slot ran 2 minutes: proven, its mark removed",removed);
    const long shown=mono_s()+10;
    noticeSet("validated",shown);
    provenWait(shown);
    noticeSet(0,0);
    return 0;
}
long now_s() { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return (long)t.tv_sec; }
bool decoderMode() { return access("/fs/ram3/nbt-aa-native/decoder.mode",F_OK)==0; }   // the picture is nbt_decoder's
long long now_ms() { struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return (long long)t.tv_sec*1000+t.tv_nsec/1000000; }
// small diagnostic log (car 2026-11-07: after a while MENU no longer left Android Auto); native_service keeps it short (log_limit)
void plog(const char* what,int a=0) {
    const char* const path="/fs/ram3/nbt-aa-plugin.log";
    int fd=open(path,O_WRONLY|O_CREAT|O_APPEND,0644);
    if(fd<0)return;
    struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t);
    /* snprintf returns the untruncated length: clamp to buffer size and keep the trailing newline */
    char line[256]; int n=snprintf(line,sizeof(line),"%ld.%03ld %s %d\n",(long)t.tv_sec,t.tv_nsec/1000000,what,a);
    if(n>=(int)sizeof(line)){n=(int)sizeof(line)-1;line[n-1]='\n';}
    if(n>0)write(fd,line,(size_t)n);
    close(fd);
    // the last-screen lines also go to persistent storage (local 2026-12-17: iDrive saves its last screen after the
    // head unit stops answering, so the RAM log of that moment is gone at the next start); bounded to 32 KB
    static const char* const kKeep[]={"lum","switch-off","destroy","start:","hold focus","last screen","app start",
                                      "CDS driving.keyPosition","show request dropped","show request held","show request (session"};
    for(unsigned k=0;k<sizeof kKeep/sizeof kKeep[0];++k){
        if(strncmp(what,kKeep[k],strlen(kKeep[k]))!=0)continue;
        const char* const keep="/var/opt/hmi/data/rw/NbtAndroidAutoRT/lum.log";
        struct stat st;
        int kf=O_WRONLY|O_CREAT|O_APPEND;
        if(stat(keep,&st)==0&&st.st_size>32768)kf=O_WRONLY|O_CREAT|O_TRUNC;
        const int kfd=open(keep,kf,0644);
        if(kfd>=0){if(n>0&&write(kfd,line,(size_t)n)<0){}fsync(kfd);close(kfd);}
        break;
    }
}
// the status text for native_service's state file
static unsigned statusText(const char* buf, bool* running) {
    const bool phone=strstr(buf,"phone=1")!=0;
    if(strstr(buf,"state=running")){*running=true;return kTxtRunning;}
    if(strstr(buf,"state=connecting")||strstr(buf,"state=starting_decoder")||strstr(buf,"state=draining")) return kTxtStarting;
    if(strstr(buf,"state=replug_required")) return kTxtReplug;
    if(strstr(buf,"state=unsupported_device")) return kTxtUnsupported;
    if(strstr(buf,"state=several_devices")) return kTxtSeveral;
    if(strstr(buf,"state=usb_not_enabled")) return kTxtUsbNotEnabled;
    if(strstr(buf,"state=waiting_for_hmi")) return phone?kTxtStarting:kTxtNoPhone;   // request just written
    if(strstr(buf,"state=waiting_for_phone")) return kTxtNoPhone;
    return kTxtConnectUsb;
}
// reads native_service's public status; returns the text to show, *running = Android Auto session active
int g_phoneKind=0;   // native_service's kind=: 0 unknown, 1 Android, 2 CarPlay
bool g_wifiNotEnabled=false;
unsigned readStatus(bool* running) {
    *running=false;
    g_phoneKind=0;
    g_wifiNotEnabled=false;
    struct stat st;
    if(stat(kState,&st)!=0||time(0)-st.st_mtime>8) return kTxtServiceDown;   // rewritten every 2 s while alive
    char buf[160]; int fd=open(kState,O_RDONLY); if(fd<0) return kTxtServiceDown;
    ssize_t n=read(fd,buf,sizeof(buf)-1); close(fd); if(n<=0) return kTxtServiceDown; buf[n]=0;
    g_wifiNotEnabled=strstr(buf,"state=wifi_not_enabled")!=0;
    const unsigned text=g_wifiNotEnabled?kTxtNoPhone:statusText(buf,running);
    g_phoneKind=strstr(buf,"kind=carplay")?2:strstr(buf,"kind=android")?1:0;
    // 2026-11-24: a setting change started nbt_decoder again, its picture comes back only after a reboot ("Restart
    // system" below on the same page)
    return strstr(buf,"reboot=1")?kTxtReboot:text;
}
class Entry;
// --- hold states (car 2026-11-07, second design) ---------------------------------------------------------------------
// Problem: every tilt LEFT acted as BACK and every tilt RIGHT opened the split screen; each was undone with a focus event
// (triggerEvent 52). After a few dozen of them the HMI stopped honouring the event (picture gone until a reboot).
// Now: kHoldCount nested inert states (13 .. 13+N-1, each the parent of the next, focus event 52 targets the deepest).
// 2026-11-17: one hold state only. 2026-11-28: a TerminalUI page in full screen keeps the controller and BACK from
// iDrive itself; the re-holds after BACK, tilt left / right and side panels are gone. Hold events now only for show
// requests (a long BACK, start at boot, calls, NAV); since 2026-12-06 actionEvent 785, not focus events.
const unsigned kHoldCount=1;
// Decides, shortly after a hold state lost focus, what happened:
//   another hold state has the focus (BACK climbed a level)         -> nothing
//   a hard key was pressed (flag from nbt_knob)                      -> hide
//   a hold state is still visible (side panel / popup)              -> one re-hold (rate-limited), else wait
//   else (MENU, MEDIA, ... left the page)                           -> hide
class Checker : public bmw::Runnable {
public:
    Entry* e; bool pending;
    Checker():e(0),pending(false) {}
    void run();
};
// Safety net: 2.5 s after a re-hold attempt a hold state must have the focus; otherwise the picture is hidden, so turns
// and presses never drive an invisible iDrive page underneath.
class Verifier : public bmw::Runnable {
public:
    Entry* e; bool pending;
    Verifier():e(0),pending(false) {}
    void run();
};
// 1 s after redirectJump's BACK: our page back, or the action event
class RedirectCheck : public bmw::Runnable {
public:
    Entry* e; bool pending;
    RedirectCheck():e(0),pending(false) {}
    void go(unsigned delay);
    void run();
};
struct HoldSlot { Entry* e; unsigned idx; };
class KeyWatch : public bmw::Runnable {
public:
    Entry* e; bool pending;
    KeyWatch():e(0),pending(false) {}
    void start();
    void run();
};
// Back to the page before after a question page: to 40 after "Reset" (Yes or No), to 42 after "Reboot" (No), to 52
// after "Reboot and use slot A / B" (No). The
// BACK key, as the driver would press it (nbt_knob sends it: /fs/ram3/nbt-aa-hmi-key 02). Focus events to the page
// before were not taken from the question page (car 2026-12-01: ten in a row, none took). 1.2 s later it is logged
// whether that page has the focus (menuMask).
class BackTo : public bmw::Runnable {
public:
    bmw::PluginApp* app; Entry* e; unsigned bit; const char* name; bool checking;
    BackTo(unsigned b,const char* n):app(0),e(0),bit(b),name(n),checking(false) {}
    void go(unsigned delay) { if(app){checking=false;app->post(this,delay);} }
    void run();
};
// kLastOnAa removed 3 s after our page lost the focus (see kLastOnAa). One pending post at a time: a later lost
// focus only moves the deadline.
class LastScreenClear : public bmw::Runnable {
public:
    bmw::PluginApp* app; long long dueMs; bool pending;
    LastScreenClear():app(0),dueMs(0),pending(false) {}
    void lost(long long nowMs);
    void run();
};
static LastScreenClear g_lastScreenClear;
// MENU once at start when kLastOnAa was there (see kLastOnAa); 5 s later, a key nbt_knob has not taken yet is dropped
// (a late MENU would pull the driver out of whatever they opened meanwhile).
class StartMenu : public bmw::Runnable {
public:
    bmw::PluginApp* app; bool sent;
    StartMenu():app(0),sent(false) {}
    void run();
};
static StartMenu g_startMenu;
// Show request (2026-11-17, to replace favourite 8): a program creates /fs/ram3/nbt-aa-show; the poll below removes it
// and, while Android Auto runs, sends actionEvent 785 (through hold(): rate limit and loop guard apply; focus events
// until 2026-12-06) to bring the picture to the front from wherever iDrive is (car 2026-11-17, with a focus event: also
// while another application is in front, at once). The poll starts 5 s after the plugin is
// created (so it also serves "Start at boot", before the page was ever opened) and again from the focus handlers.
// The file may name why: "call" (nbt_carplay's ring), "back" (nbt_knob: a long BACK, "Hold BACK button to open ...",
// user 2026-12-06). "back" opens the page also without a session: it then shows its status (connect a phone); every
// other request (start at boot, calls, NAV, the parking return) is still ignored without a session.
const char* const kShowRequest="/fs/ram3/nbt-aa-show";
const char* const kRedirect="/fs/ram3/nbt-aa-redirect";   // nbt_knob: a redirected key, "<key> front|hidden" (redirectJump)
// Early start (2026-11-17): car log of 2026-11-17 - nothing post()ed ran before the page was first opened (the HMI calls
// PluginApp::start() only then), so the show request did nothing at boot. create() now calls start() itself (a later
// start() from the HMI finds state 1 and just returns true; init()/onInit still come from the HMI as before).
// Car data: CDS properties driving.gear and sensors.PDCStatus (names from NBT-AAD's EVO app), subscribed 3 s after
// create; every change goes to the plugin log and to /fs/ram3/nbt-aa-gear / nbt-aa-pdc. Car 2026-11-17: both exist on
// this NBT; '{"PDCStatus":1}' = parking assistant on screen, 2 = off; gear read '{"gear":15}' in P.
// Back after parking (user 2026-11-17: after the parking assistant iDrive returned to its last screen, not to Android
// Auto): when PDCStatus becomes 1 while the picture is on screen (no nbt-aa-hidden yet: the PDC value comes ~150 ms
// before the page loses focus), its end (2) creates the show request, so Android Auto comes back.
void cdsText(const bmw::BasicString<unsigned short>& v,char* out,size_t size) {
    const unsigned short* p=*reinterpret_cast<const unsigned short* const*>(&v);   // data_ = the UTF-16 text itself
    size_t n=0;
    while(p&&p[n]&&n<size-1){out[n]=p[n]<0x80?(char)p[n]:'?';++n;}
    out[n]=0;
}
void cdsLog(const char* name,const char* file,const bmw::BasicString<unsigned short>& v) {
    char text[160];cdsText(v,text,sizeof(text));
    char line[200];snprintf(line,sizeof(line),"CDS %s = '%s'",name,text);
    plog(line,0);
    int fd=open(file,O_WRONLY|O_CREAT|O_TRUNC,0644);
    if(fd>=0){size_t l=strlen(text);text[l]='\n';write(fd,text,l+1);close(fd);}
}
volatile int g_gear=-1;   // the last driving.gear number (pdc_state.hpp), -1 not known yet
// for CarPlay's location, only with car-gps-on (g_gpsOn, CdsSubscribe): vehicle_feed.hpp
bool g_gpsOn=false;
vfeed::Feed g_vehicle;
void vehicleFile(){
    char b[800];const size_t n=vfeed::text(g_vehicle,b,sizeof(b));
    const int fd=open("/fs/ram3/nbt-aa-vehicle.new",O_WRONLY|O_CREAT|O_TRUNC,0644);
    if(fd>=0){write(fd,b,n);close(fd);rename("/fs/ram3/nbt-aa-vehicle.new","/fs/ram3/nbt-aa-vehicle");}
}
bool onGear(void*,const bmw::BasicString<unsigned short>& v){
    cdsLog("driving.gear","/fs/ram3/nbt-aa-gear",v);
    char text[160];cdsText(v,text,sizeof(text));
    const int g=carNumber(text);
    if(g>=0)g_gear=g;
    if(g_gpsOn){vfeed::gear(g_vehicle,g,now_ms());vehicleFile();}
    return true;
}
// Night mode (user 2026-11-17: Waze stayed white at night): the core advertises the NIGHT_MODE sensor but nothing fed it,
// so the phone always got day. NBT-AAD's vehicle.dayNightChangeOver answers '{"error":400}' on this NBT: HmiMain3D's CDS
// table has no day/night property (car 2026-11-17). controls.headlights ('{"headlights":%d}') is used instead and goes
// to /fs/ram3/nbt-aa-headlights: headlights on = night (for the phones: nightPoll).
// CDS vehicle.VIN: its last 7 characters for nbt_wifi's access point, named "BMW " and the last 5 of them (vin7.h); the VIN itself is neither kept
// nor logged
bool onVin(void*,const bmw::BasicString<unsigned short>& v){
    static char last[8]="";
    char text[160],vin7[8];cdsText(v,text,sizeof(text));
    if(!vin7_from(text,vin7)){plog("vehicle.VIN: no VIN in the value, its length",(int)strlen(text));return true;}
    if(!strcmp(vin7,last))return true;
    const int fd=open(VIN7_FILE ".tmp",O_WRONLY|O_CREAT|O_TRUNC,0600);
    if(fd<0)return true;
    const bool ok=write(fd,vin7,7)==7;
    close(fd);
    if(ok&&rename(VIN7_FILE ".tmp",VIN7_FILE)==0){strcpy(last,vin7);plog("vehicle.VIN: its last 7 characters given to nbt_wifi",0);}
    return true;
}
// the drive mode (Comfort / Sport / Eco Pro): nbt_cluster draws everything again when it changes, as the KOMBI keeps the
// colour each part had when it was drawn (owner 2026-12-21: orange and white mixed in Sport); not known to come on every NBT
long long g_modeMs=-100000;   // its last change (drivePopup)
bool onDriveMode(void*,const bmw::BasicString<unsigned short>& v){g_modeMs=now_ms();cdsLog("driving.mode","/fs/ram3/nbt-aa-drivemode",v);return true;}
// Parking assistant over Android Auto (car 2026-11-19, decoder mode):
// - on: the Checker sometimes saw the hold page still visible under it and took the focus back, so the picture covered
//   the parking assistant. Now the picture is hidden at once and nothing is held while it is on.
// - "was Android Auto on screen": iDrive took the focus from our page ~0.9 s BEFORE PDCStatus became 1, so the hidden flag
//   alone said no. Our page losing the focus with the picture shown less than 3 s before counts too.
// - off with its button: iDrive returns to the application it saved when the parking screen opened (HmiMain3D,
//   docs/PARKING-RETURN.md). As applicationType "Multimedia" that was application 1, whose return is the screen of the
//   current audio source; ours (f6) has none, so iDrive stayed on its inactive parking screen, took no focus event of
//   ours, and only a controller key got it off (until 2026-12-04: MENU from nbt_knob, then the hold; until 2026-11-28
//   NAV). Since 2026-12-04 the plugin is applicationType "OnlineServices" (application 7, the ConnectedDrive menu, car
//   2026-12-04: the parking screen saves 7 and iDrive comes back into our app by itself). It opened our page 10 then
//   (the entry's page) and the plugin held from there; since 2026-12-04 (later) the entry's page is the hold state 13
//   itself, so iDrive's return is the picture (holdFocus). Already back on the hold page (its focus before the parking
//   assistant's off): the picture again. Since 2026-12-06 applicationType "CarSharing" (application 16; no menu entry,
//   ConnectedDrive left alone): whether iDrive returns into application 16 the same way is to be tried in the car.
bool g_pdcFromAa=false;       // the parking assistant came up over the Android Auto picture
volatile bool g_pdcBack=false; // the parking assistant went off over Android Auto (TargetPoll: see above)
long long g_pdcReturnUntil=0;  // after the parking assistant's off: iDrive's return expected until then (logged)
bool g_pdcActive=false;       // parking assistant on: never hold, picture hidden
volatile bool g_noCamera=false; // the car is coded without a camera (codingLocked)
bool g_pdcOnly=false;         // nothing but our page was meant to come after the display (parkReturnWithoutFocus)
// The display coming on (user 2026-12-03): with the car unlocked, the NBT starts with its display off; CarPlay /
// Android Auto connects and is shown, and when the driver presses START, the display comes on, the picture shows for a
// second, then iDrive puts its own pages in front. CDS driving.keyPosition (the key / terminal state) and hmi.display
// (the display's state) are watched: their values are not known yet, so every value goes to the plugin log
// ("CDS driving.keyPosition = ...") and ANY change of either opens a 12 s window (g_powerChangeMs). In it, if our page
// lost the focus while the picture was the last thing the driver had (shown or focused after their last iDrive key),
// the show request brings it back, at most 3 times, 2 s apart (TargetPoll::run). Not car-tested.
long long g_powerChangeMs=0,g_lastWantMs=0,g_powerShowMs=0;
int g_powerShows=0;
long long g_lastPowerChangeMs=-100000;   // the last change of either, never reset (LastScreenClear)
// Switch-off with CarPlay / Android Auto on screen (local, user 2026-12-17): when driving.keyPosition goes to
// running 0 and accessory 0 (the engine and the radio off: the driver leaves, iDrive's display goes dark) while our page
// has the focus, nbt_knob presses MENU, so iDrive's last screen is its main menu and the next start shows no jump. Not
// with the engine off and the radio still on (accessory 1): CarPlay may still be in use. kLastOnAa stays as the backup
// (StartMenu). The window above brings no show request for 20 s after this MENU (g_switchOffMenuMs).
// Car 2026-12-17 (F31 NBT_B13185A): iDrive takes the focus off our page ~0.1 s BEFORE accessory 0 arrives, and the
// window above then sent show requests (twice) and put CarPlay back in front over the dark display, so iDrive saved
// it as its last screen. Now: "in front" = focused or lost within the last 3 s, and while the key is off (g_keyOff)
// the window sends no show request.
long long g_switchOffMenuMs=-100000;
long long g_keyOffMs=-100000;
long long g_lumLeftMs=-100000;   // last time any plugin page (hold or settings menu) lost focus
static bool g_lumActive=false;   // true once CHmiHomeApplication primary + sub-interface LUM save hooks are installed
bool g_keyOff=false;   // driving.keyPosition: running 0 and accessory 0
// Car 2026-12-17 (2nd test): engine off (running 0, accessory 1) made iDrive leave our page by itself at once, and the
// window sent a show request 55 ms later, putting CarPlay back. The window is for the display coming ON (starting),
// so it sends show requests only while the engine runs (running 1).
bool g_keyRunning=false;
void switchOffMenu();   // after Entry (needs entry.holdFocused())
void powerValue(const char* name,const char* file,const bmw::BasicString<unsigned short>& v,char* last,size_t size) {
    char text[160];cdsText(v,text,sizeof(text));
    const bool first=!last[0];
    const bool changed=!first&&strcmp(text,last)!=0;
    snprintf(last,size,"%s",text[0]?text:"(empty)");
    cdsLog(name,file,v);
    if(changed){g_powerChangeMs=g_lastPowerChangeMs=now_ms();g_powerShows=0;plog("display / key state changed: the picture is kept in front for 12 s",0);}
}
bool onKeyPosition(void*,const bmw::BasicString<unsigned short>& v){
    static char last[160]="";powerValue("driving.keyPosition","/fs/ram3/nbt-aa-keyposition",v,last,sizeof(last));
    static bool wasOff=false;
    const bool off=strstr(last,"\"running\":0")&&strstr(last,"\"accessory\":0");
    g_keyOff=off;
    g_keyRunning=strstr(last,"\"running\":1")!=0;
    if(off&&!wasOff){g_keyOffMs=now_ms();switchOffMenu();}
    wasOff=off;
    return true;}
// The phones' day / night: the headlights', but "off" has to stand for 2 s with the ignition on. The ignition takes the
// lights with it, 0.1 s before or after its own keyPosition, and at night the phone turned white with the driver still in
// the car (JayJay3071/nbt-android-auto#262, car 2026-12-18); at the next start they came on up to 1.2 s after it. nbt_cluster
// reads the lights themselves: it draws everything again when they change.
int g_lights=-1,g_night=-1;   // the car's last value, the phones'
long long g_lightsMs=0;
void nightPoll(){
    const long long now=now_ms();
    if(g_lights==g_night||(g_night>0&&!g_lights&&(!g_keyRunning||now-g_lightsMs<2000||now-g_lastPowerChangeMs<2000)))return;
    if(FILE* f=fopen("/fs/ram3/nbt-aa-night","w")){fprintf(f,"{\"headlights\":%d}\n",g_lights);fclose(f);g_night=g_lights;}
}
bool onHeadlights(void*,const bmw::BasicString<unsigned short>& v){
    cdsLog("controls.headlights","/fs/ram3/nbt-aa-headlights",v);
    char text[160];cdsText(v,text,sizeof(text));
    if(strstr(text,"\"headlights\":")){g_lights=carNumber(text);g_lightsMs=now_ms();nightPoll();}
    return true;
}
// the parking lights, for nbt_cluster alone: the cluster turns orange with them, while controls.headlights stays 0 on some
// cars (zikson's F10, PR 153). '{"lights":{"brights":0,"parking":1,...}}' also comes with the high beam and the fog lights:
// written only when "parking" changes. The phones' day / night stays the headlights'
bool onLights(void*,const bmw::BasicString<unsigned short>& v){
    static int last=-1;
    char text[160];cdsText(v,text,sizeof(text));
    const char* p=strstr(text,"\"parking\":");
    if(!p)return true;
    const int on=atoi(p+10)!=0;
    if(on==last)return true;
    last=on;
    plog("CDS controls.lights: the parking lights",on);
    if(FILE* f=fopen("/fs/ram3/nbt-aa-parkinglights","w")){fprintf(f,"{\"parking\":%d}\n",on);fclose(f);}
    return true;
}
bool onHmiDisplay(void*,const bmw::BasicString<unsigned short>& v){
    static char last[160]="";powerValue("hmi.display","/fs/ram3/nbt-aa-hmidisplay",v,last,sizeof(last));return true;}
long long g_pdcOffMs=-100000; // when it last went off over Android Auto
long long g_aaLeftMs=-100000; // our page last lost the focus with the picture shown
long long g_driverLeftMs=-100000; // the driver last left it with a key of iDrive's (Checker)
long long g_pdcOnMs=0;        // when it last came on
long g_pdcOpenAt=0;           // the last opening of a camera display, wall clock as a file's time (menuLeftCamera)
int g_oeMacroSavedHold=0;     // where the parking display's close goes (pdc_state.hpp, parkCloseToOurs)
bool g_sideOnly=false;        // the camera display that is open is the side view or night vision (buttonEndsCamera)
volatile int g_appOver=0;     // a camera display: 1 opened, 2 our page is in front after it (setActiveApp)
long long g_appMs=0;          // when it opened, 0 once it has closed
const char* const kPdcFile="/fs/ram3/nbt-aa-pdc";   // CDS sensors.PDCStatus as text; nbt_decoder reads it every 20 ms
const char* const kKeysHeld="/fs/ram3/nbt-aa-keys-held";    // for nbt_knob: iDrive does not get a forwarded key (keysEvent)
const char* const kTelIdrive="/fs/ram3/nbt-aa-tel-idrive";  // nbt_knob: a telephone is connected in iDrive, TEL is iDrive's
static long long g_keyHeldMs=0;                           // when keysEvent last kept one from iDrive: no jump of its own then
// the parking assistant on (CDS PDCStatus 1, or iDrive opening its display, which can come first: pdc_state.hpp)
void pdcOn(const char* why){
    if(!g_pdcActive){
        g_pdcFromAa=access(kHidden,F_OK)!=0||now_ms()-g_aaLeftMs<3000||now_ms()-g_pdcOffMs<3000;
        g_pdcOnMs=now_ms();
        plog(why,g_pdcFromAa?1:0);
    }
    g_pdcActive=true;
    g_pdcOpenAt=(long)time(0);
    g_sideOnly=false;
    touch(kHidden);
}
// the value nbt_decoder sees, ahead of the car's (1 = on: the picture goes at once; 2 = off)
void pdcFile(int st){
    const int fd=open(kPdcFile,O_WRONLY|O_CREAT|O_TRUNC,0644);
    if(fd<0)return;
    char t[32];const int n=snprintf(t,sizeof t,"{\"PDCStatus\":%d}\n",st);
    write(fd,t,(size_t)n);close(fd);
}
// iDrive opens its front side cameras, over whatever page: nbt_decoder hands its video stream back (side_camera there), or
// their pictures go grey. Between two sessions it waits for a writer in open(): one that comes and goes wakes it
bool g_sideFile=false;
void sideOpening(){
    g_sideFile=true;
    pdcFile(100);   // PDC_SIDE (nbt_sn_readback.h)
    const int fd=open("/fs/ram3/nbt-aa-native/annexb.fifo",O_WRONLY|O_NONBLOCK);
    if(fd>=0)close(fd);
}
// still "on" although our page is in front (pdcOverOnOurFocus / pdcOverInFront): over
void pdcTakenOff(const char* why="parking assistant: our page has the focus, taken as off (the car sent no off), gear"){
    g_pdcActive=false;g_pdcFromAa=false;g_pdcBack=false;g_pdcReturnUntil=0;
    pdcFile(2);
    plog(why,g_gear);
}
// MENU on a camera display (pdc_state.hpp, menuLeftCamera): over, and its close does not bring our page
void cameraMenuPoll(bool focused){
    if(!g_pdcActive||focused)return;
    struct stat st;
    char key[8]={0};
    const int fd=open(kLeave,O_RDONLY);
    if(fd<0)return;
    const bool ok=fstat(fd,&st)==0&&read(fd,key,sizeof(key)-1)>0;
    close(fd);
    if(!ok||!menuLeftCamera(g_pdcActive,focused,key,(long)st.st_mtime,g_pdcOpenAt))return;
    g_oeMacroSavedHold=0;
    pdcTakenOff("camera display left with MENU: taken as over, gear");
}
bool onPdc(void*,const bmw::BasicString<unsigned short>& v){
    cdsLog("sensors.PDCStatus",kPdcFile,v);
    char text[160];cdsText(v,text,sizeof(text));
    const int st=carNumber(text);
    if(st==1)pdcOn("parking assistant on, Android Auto was on screen");
    else if(st==2){
        g_pdcActive=false;
        if(g_pdcFromAa){
            g_pdcFromAa=false;
            g_pdcOffMs=now_ms();
            g_pdcOnly=g_noCamera&&access(kLeave,F_OK)!=0&&g_lastWantMs>g_driverLeftMs;
            unlink(kLeave);
            g_pdcBack=true;                                   // TargetPoll: iDrive's own return, then CarPlay
            plog("parking assistant off: back to Android Auto",0);
        }
    }
    return true;
}
// iDrive's call screens (user 2026-11-20: during calls iDrive takes the screen from Android Auto; NAV brought it back).
// A call that starts (its connection in the 100E table: isCallConnection in nbt_knob.cpp; nbt_knob: /fs/ram3/nbt-aa-call while it is up) with Android
// Auto on screen, or left less than 3 s before (the call screen can come first), is "over Android Auto" until 6 s after
// it ends. Meanwhile our page losing the focus for 2.5 s without an iDrive key is one of iDrive's call screens (car
// 2026-11-20: one when the call is made, another ~8 s after the other party answered, which the Checker's hold did not
// get back). iDrive ignored our focus events while its call screen was up (whether it takes actionEvent 785 then is
// not known yet), but a hard key gets it off. NAV brought
// iDrive's navigation up first (user 2026-11-30: not wanted), so as after the parking assistant (2026-12-01): nbt_knob
// sends MENU (/fs/ram3/nbt-aa-hmi-key 01: iDrive's home screen), the show request follows 900 ms later; at most every
// 3 s. An iDrive key (the driver chose iDrive) ends it until the driver comes back to CarPlay / Android Auto (menu entry,
// long BACK: then it holds again, also for a call that began in iDrive); our own MENU does not count (nbt_knob).
// communication.currentCallInfo (CDS) did not change during a call: only that it changed is logged, never the caller's
// name and number it holds (testers post the plugin log; discussion 60).
const char* const kCall="/fs/ram3/nbt-aa-call";
// how long our page must have been off screen before the MENU (car 2026-12-01: after 1 s the first MENU came while
// iDrive was still bringing its call screen up, ~0.8 s after the call connection; iDrive put the call screen back over
// its menu and only the retry 3 s later worked; 2.5 s car-tested)
const long long kCallMenuAfterMs=2500;
// The phone button during a call only over CarPlay (2026-12-01; nbt_knob: /fs/ram3/nbt-aa-phone-back): iDrive, without a
// phone of its own, opens its Bluetooth connections page (user 2026-11-30). 1.2 s later, if our page has lost the
// focus: MENU, then the show request, as for the call screens.
const char* const kPhoneBack="/fs/ram3/nbt-aa-phone-back";
long long g_phoneBackAtMs=0;
// TEL on the controller ("TEL to CarPlay when BT off") in the CarPlay-only call mode: nbt_carplay asks the iPhone for
// its Phone app, and iDrive jumps to its Telephone menu (the key cannot be blocked). PHONE without a call there (the
// cluster's phone list, nbt_knob 2026-12-03): "5" with CarPlay in front, iDrive's jump taken off the same way. CarPlay hidden ("3" from nbt_knob): CarPlay to the front after the jump (MENU, then the show
// request, as for "1"). CarPlay in front ("5"): BACK as soon as our page loses the focus (iDrive's history goes
// straight back to CarPlay); not back 1.5 s later: MENU and the show request. Given up 3.5 s after the press.
long long g_phoneJumpFromMs=0,g_phoneJumpVerifyAtMs=0;
bool g_phoneJumpDone=false;
// the last PHONE / TEL press with CarPlay in front ("5"): a call starting within 3 s of it started in CarPlay, even
// while iDrive's jump has the screen (car 2026-12-03: a call dialled with PHONE from the cluster's list started during
// the jump, was taken as started in iDrive, and BACK went "back to iDrive" after it)
long long g_phoneCpPressMs=-100000;
// The screen around the iPhone's calls in the CarPlay-only call mode: ONE state per call (user 2026-12-03: the hooks
// before, each added for one case, clashed with each other and with iDrive's own reactions; the result depended on
// timing). ring: the ring took the driver off iDrive's page (the show request "call"). Only that page is gone back to: decided by
// our page's focus at the start, a call under the rear camera or a popup over CarPlay ended in iDrive (F10, 2026-12-30).
//   During the call the call screen is CarPlay's (nbt_carplay brings it to the front at the ring). When our page loses
//   the focus without an iDrive key of the driver's: BACK if a PHONE press caused it (iDrive's jump to its Telephone
//   menu / Bluetooth page; BACK keeps iDrive's history as it was), the show request otherwise. An iDrive key of the
//   driver's (g_driverLeftMs, the leave flag): their choice, nothing more for this call except taking a PHONE jump off
//   again (BACK 1.2 s after the press, CarPlay not in front).
//   After the call (no /fs/ram3/nbt-aa-phonecall for 1 s): CarPlay in front without the ring: it stays (iDrive takes the screen
//   when our 090 ends: the show request, for 4 s). After the ring: back to that screen, iDrive's own return left
//   alone; 1.2 s after the end, if a PHONE press hung up (its jump page is on top), BACK; then, if CarPlay is still in
//   front, BACK once more. The driver chose a screen: nothing.
// Every step logged ("call screen: ..."). BACK from our page: the hold state's full screen keeps BACK from iDrive, so
// the normal view first, the key 300 ms later. No 4 s focus grab of the show request during a call (its Checker would
// take the focus back on its own and put the jump page into iDrive's history). CAR-INPUT(phone-key-jump). Not
// car-tested.
const char* const kPhoneCallFlag="/fs/ram3/nbt-aa-phonecall";
struct CallScreen {
    bool on, ring, driver, cpShown;
    long long startMs, endMs, phoneMs, lostMs, actMs, noCallMs;
    int endStep;
};
CallScreen g_cs={false,false,false,false,0,0,0,0,0,0,0};
long long g_backKeyAtMs=0,g_ownBackMs=-100000;
// MEDIA from our page passes it once more on the way to iDrive's list (oeHookRequestBestState): that focus isn't the driver
// coming back, so the picture stays hidden. Skipped = such a focus came; the Checker makes up for it if our page stays.
volatile long long g_passMs=-100000;
volatile bool g_passSkipped=false;
bool telModeOff() {   // /fs/ram3/nbt-cp-bt-mode "off" (boot.sh): the CarPlay-only call mode this boot
    char b[8]={0};
    const int fd=open("/fs/ram3/nbt-cp-bt-mode",O_RDONLY);
    if(fd<0)return false;
    const int n=read(fd,b,sizeof(b)-1);
    close(fd);
    return n>=3&&!strncmp(b,"off",3);
}
long long g_callStartMs=0,g_callEndMs=0,g_callShowMs=-100000,g_callShowAtMs=0,g_lostSinceMs=0;
bool g_callUp=false,g_callOverAa=false;
// Android Auto's picture kept in front of iDrive's call screens until our page is back (call_cover.hpp). g_covering: it is
long long g_callTryMs=0;   // the loss of focus the early show request was sent for
long long g_callInfoMs=0;  // communication.currentCallInfo changed
bool g_covering=false;
CallCover callState(bool running,bool focused) {
    CallCover c;
    c.running=running;c.android=g_phoneKind==1;c.camera=g_pdcActive;c.focused=focused;
    c.leaveKey=access(kLeave,F_OK)==0;c.callNow=access(kCall,F_OK)==0;
    c.callUp=g_callUp;c.overAa=g_callOverAa;c.infoMs=g_callInfoMs;
    c.now=now_ms();c.lostMs=g_lostSinceMs;c.driverLeftMs=g_driverLeftMs;
    return c;
}
bool callCover(bool running,bool focused) { return callCovers(callState(running,focused)); }
bool onCallInfo(void*,const bmw::BasicString<unsigned short>&){
    g_callInfoMs=now_ms();
    plog("CDS communication.currentCallInfo changed",0);
    if(g_lostSinceMs&&access(kHidden,F_OK)==0){   // iDrive's call screen came just before: the picture back at once
        bool running=false;
        readStatus(&running);
        if(callCover(running,false)){
            unlink(kBehind);   // while hidden: not in front before it is taken from behind
            unlink(kHidden);
            plog("call: iDrive's call info changed as our page lost the focus, Android Auto's picture over it, ms after",(int)(g_callInfoMs-g_lostSinceMs));
        }
    }
    return true;
}
// Trip computer box (user 2026-11-23: a box over Android Auto instead of iDrive's split screen; nbt_decoder draws it).
// CDS properties as BMW's apps read them (names from BimmerGestalt's IDriveConnectKit, all in this HmiMain3D's CDS
// table). Car 2026-11-23: driving.averageConsumption {"averageConsumption":{"averageConsumption1":6.7,
// "averageConsumption2":7.4,"unit":1}} (2 = the trip computer's), driving.averageSpeed (the same with averageSpeed1/2),
// sensors.fuel {"fuel":{"range":833,"reserve":0,"tanklevel":52}}, sensors.temperatureExterior {"temperatureExterior":
// 11.5}, engine.temperature {"temperature":{"engine":80,"oil":73}}, engine.consumption {"consumption":0}.
// All latest values go to /fs/ram3/nbt-aa-trip, one line "name json" each, rewritten on every change (RAM); only the
// first value of each property goes to the plugin log. Trip start, duration and distance are not in CDS: nbt_knob
// reads them from the cluster (/fs/ram3/nbt-aa-tripkombi).
// Car 2026-11-23: engine.consumption is a counter (rises at idle, wraps at 65536), not a rate: nbt_decoder turns it
// into L/h, and with driving.speedActual into L/100 km.
const char* const kTripNames[]={"driving.averageConsumption","driving.averageSpeed","sensors.fuel",
    "sensors.temperatureExterior","engine.temperature","engine.consumption","driving.speedActual",
    "sensors.battery","vehicle.time"};
const int kTrips=sizeof(kTripNames)/sizeof(kTripNames[0]);
char g_trip[kTrips][160];
bool g_tripLogged[kTrips];
// the number after "key": in a CDS value
bool cdsNum(const char* t,const char* key,double* v){
    char k[32];const int n=snprintf(k,sizeof(k),"\"%s\":",key);
    const char* p=strstr(t,k);
    char* e;
    if(!p)return false;
    *v=strtod(p+n,&e);
    return e!=p+n;
}
// one write in place, whole for its readers, as the speed changes all the time while driving: a new file and a rename each
// time also gave /fs/ram3 a new time stamp, and nbt_knob reads the directory again at each (flagsNew). Never shorter than
// before (empty lines), so nothing old stays behind the text
void tripFile(char* b,size_t n){
    static const int fd=open("/fs/ram3/nbt-aa-trip",O_WRONLY|O_CREAT|O_TRUNC,0644);
    static size_t longest;
    while(n<longest)b[n++]='\n';
    longest=n;
    pwrite(fd,b,n,0);
}
template<int I> bool onTrip(void*,const bmw::BasicString<unsigned short>& v){
    cdsText(v,g_trip[I],sizeof(g_trip[I]));
    if(!g_tripLogged[I]){
        g_tripLogged[I]=true;
        char line[220];snprintf(line,sizeof(line),"CDS %s = '%s' (first value)",kTripNames[I],g_trip[I]);
        plog(line,0);
    }
    char buf[kTrips*200];size_t n=0;
    for(int i=0;i<kTrips;++i)
        if(g_trip[i][0])n+=snprintf(buf+n,sizeof(buf)-n,"%s %s\n",kTripNames[i],g_trip[i]);
    tripFile(buf,n);
    if(I==6&&g_gpsOn){   // driving.speedActual
        double s;
        if(cdsNum(g_trip[6],"speedActual",&s)&&vfeed::speed(g_vehicle,s,now_ms()))vehicleFile();
    }
    return true;
}
bool (*const kTripFns[kTrips])(void*,const bmw::BasicString<unsigned short>&)={&onTrip<0>,&onTrip<1>,&onTrip<2>,
    &onTrip<3>,&onTrip<4>,&onTrip<5>,&onTrip<6>,&onTrip<7>,&onTrip<8>};
// The car's GPS (Navigation's "Offer CarPlay / Android Auto data from vehicle's GPS", car-gps-on; Rainer Tok's, discussion
// 56, 2026-12-14): only with the flag at the subscription (3 s after create; boot.sh decides NBT_CAR_GPS=1 at the same
// boot), CDS navigation.GPSPosition and navigation.GPSExtendedInfo, with driving.speedActual from the trip computer,
// become one line in /fs/ram3/nbt-aa-gps at each change (gpsLine), which the Android Auto session gives the phone as the
// car's location (aa_video_capture.cpp) and nbt_carplay the iPhone (cp_loc_feed.c; it also gets the speeds, the gear and
// when the line was written: nbt-aa-vehicle, vehicle_feed.hpp). Never logged. His findings, not checked here: the position comes in degrees or,
// on some NBT software, in WGS84 32-bit units (degrees x 2^32 / 360); the heading counts counter-clockwise (90 = west).
const char* const kGpsNames[]={"navigation.GPSPosition","navigation.GPSExtendedInfo"};
char g_gps[2][160];
long gpsRound(double x){return (long)(x<0?x-0.5:x+0.5);}
// "latE7 lonE7 speed(mm/s, -1 unknown) bearingE6 hasBearing altitude(cm) hasAltitude", false without a position (none,
// out of range or 0 / 0)
bool gpsLine(const char* pos,const char* ext,const char* speed,char* out,size_t size){
    double la=0,lo=0,s=0,h=0,a=0;
    if(!cdsNum(pos,"latitude",&la)||!cdsNum(pos,"longitude",&lo))return false;
    if(la>360||la<-360)la*=360/4294967296.0;
    if(lo>360||lo<-360)lo*=360/4294967296.0;
    if(!(la>=-90&&la<=90&&lo>=-180&&lo<=180)||(la>-0.001&&la<0.001&&lo>-0.001&&lo<0.001))return false;
    const bool hs=cdsNum(speed,"speedActual",&s)&&s>=0&&s<=400,hh=cdsNum(ext,"heading",&h)&&h>=0&&h<=360,
               ha=cdsNum(ext,"altitude",&a)&&a>-500&&a<9000;
    snprintf(out,size,"%ld %ld %ld %ld %d %ld %d\n",gpsRound(la*1e7),gpsRound(lo*1e7),hs?gpsRound(s/0.0036):-1L,
             hh&&h>0?gpsRound((360-h)*1e6):0L,hh?1:0,ha?gpsRound(a*100):0L,ha?1:0);
    return true;
}
template<int I> bool onGps(void*,const bmw::BasicString<unsigned short>& v){
    cdsText(v,g_gps[I],sizeof(g_gps[I]));
    char line[96];
    const int fd=gpsLine(g_gps[0],g_gps[1],g_trip[6]/*driving.speedActual*/,line,sizeof(line))?open("/fs/ram3/nbt-aa-gps.new",O_WRONLY|O_CREAT|O_TRUNC,0644):-1;
    if(fd>=0){write(fd,line,strlen(line));close(fd);rename("/fs/ram3/nbt-aa-gps.new","/fs/ram3/nbt-aa-gps");   // whole, as onTrip
        vfeed::gps(g_vehicle,now_ms());vehicleFile();}
    return true;
}
bool (*const kGpsFns[2])(void*,const bmw::BasicString<unsigned short>&)={&onGps<0>,&onGps<1>};
// once, 30 s after the subscription: which of the car data the location uses answered (names only, never a position)
class CdsGpsReport : public bmw::Runnable {
public:
    void run() {
        if(g_stopping)return;
        char t[240];
        snprintf(t,sizeof(t),"car GPS: navigation.GPSPosition %s, navigation.GPSExtendedInfo %s, driving.speedActual %s, driving.gear %s",
                 g_gps[0][0]?"available":"NOT available",g_gps[1][0]?"available":"NOT available",
                 g_trip[6][0]?"available":"NOT available",g_gear>=0?"available":"NOT available");
        plog(t,0);
    }
};
CdsGpsReport g_gpsReport;
class CdsSubscribe : public bmw::Runnable {
public:
    bmw::PluginApp* app;
    bool registered;
    CdsSubscribe():app(0),registered(false) {}
    void run() {
        if(!app||g_stopping)return;
        bmw::BasicString<char> g("driving.gear"),p("sensors.PDCStatus"),d("controls.headlights"),c("communication.currentCallInfo");
        bmw::BasicString<char> kp("driving.keyPosition"),hd("hmi.display");
        bmw::CdsDelegate dg={app,&onGear},dp={app,&onPdc},dd={app,&onHeadlights},dc={app,&onCallInfo};
        bmw::CdsDelegate dk={app,&onKeyPosition},dh={app,&onHmiDisplay};
        bmw::BasicString<char> vn("vehicle.VIN");
        bmw::CdsDelegate dv={app,&onVin};
        bmw::BasicString<char> dm("driving.mode");
        bmw::CdsDelegate ddm={app,&onDriveMode};
        bmw::BasicString<char> li("controls.lights");
        bmw::CdsDelegate dli={app,&onLights};
        g_gpsOn=flagSet(kFlagCarGps);   // before the handlers: the first values may come at once
        app->cdsAddPropertyChangedEventHandler(g,0,dg);
        app->cdsAddPropertyChangedEventHandler(p,0,dp);
        app->cdsAddPropertyChangedEventHandler(d,0,dd);
        app->cdsAddPropertyChangedEventHandler(c,0,dc);
        app->cdsAddPropertyChangedEventHandler(kp,0,dk);
        app->cdsAddPropertyChangedEventHandler(hd,0,dh);
        app->cdsAddPropertyChangedEventHandler(vn,0,dv);
        app->cdsAddPropertyChangedEventHandler(dm,0,ddm);
        app->cdsAddPropertyChangedEventHandler(li,0,dli);
        for(int i=0;i<kTrips;++i){
            bmw::BasicString<char> t(kTripNames[i]);
            bmw::CdsDelegate dt={app,kTripFns[i]};
            app->cdsAddPropertyChangedEventHandler(t,0,dt);
        }
        for(int i=0;g_gpsOn&&i<2;++i){
            bmw::BasicString<char> t(kGpsNames[i]);
            bmw::CdsDelegate dt={app,kGpsFns[i]};
            app->cdsAddPropertyChangedEventHandler(t,0,dt);
        }
        registered=true;
        if(g_gpsOn)app->post(&g_gpsReport,30000);
        plog("CDS handlers for driving.gear, sensors.PDCStatus, controls.headlights, communication.currentCallInfo, driving.keyPosition, hmi.display, vehicle.VIN and the trip computer registered",0);
        if(g_gpsOn)plog("CDS handlers for the car's GPS registered (car-gps-on)",0);
    }
    void unsubscribe() {
        if(!app||!registered)return;
        registered=false;
        bmw::BasicString<char> g("driving.gear"),p("sensors.PDCStatus"),d("controls.headlights"),c("communication.currentCallInfo");
        bmw::BasicString<char> kp("driving.keyPosition"),hd("hmi.display");
        app->cdsRemovePropertyChangedEventHandler(g);
        app->cdsRemovePropertyChangedEventHandler(p);
        app->cdsRemovePropertyChangedEventHandler(d);
        app->cdsRemovePropertyChangedEventHandler(c);
        app->cdsRemovePropertyChangedEventHandler(kp);
        app->cdsRemovePropertyChangedEventHandler(hd);
        bmw::BasicString<char> vn("vehicle.VIN");app->cdsRemovePropertyChangedEventHandler(vn);
        bmw::BasicString<char> li("controls.lights");app->cdsRemovePropertyChangedEventHandler(li);
        for(int i=0;i<kTrips;++i){
            bmw::BasicString<char> t(kTripNames[i]);
            app->cdsRemovePropertyChangedEventHandler(t);
        }
        for(int i=0;g_gpsOn&&i<2;++i){bmw::BasicString<char> t(kGpsNames[i]);app->cdsRemovePropertyChangedEventHandler(t);}
    }
};
CdsSubscribe g_cds;
// HMI thread, every 250 ms once started: titles and texts by the phone, show requests
class TargetPoll : public bmw::Runnable {
public:
    bmw::PluginApp* app; Entry* e; bool active;
    TargetPoll():app(0),e(0),active(false) {}
    void start() { if(!active&&app){active=true;app->post(this,0);} }
    void run();
};
struct BoxSlot { Entry* e; int i; };
struct RowSlot { Entry* e; int c; };    // a row with a value (kChoices[c])
struct PageSlot { Entry* e; int i; };   // kPages[i]
// a list's cells (bmw::Variant): a text, one of iDrive's own pictures
struct TextCell : bmw::Variant::Box {
    bmw::BasicString<unsigned short> v;
    explicit TextCell(const unsigned short* s):v(s) {}
    int type() const { return 0x25; }
    Box* clone() const { return new TextCell(*(const unsigned short* const*)&v); }   // BMW exports no copy constructor of v
};
TextCell* textCell(const char* utf8) { unsigned short w[160];return new TextCell(devices::utf16(utf8,w,160)); }
struct PictureCell : bmw::Variant::Box {
    unsigned id, kind;
    explicit PictureCell(unsigned i):id(i),kind(0x57) {}
    int type() const { return 0x57; }
    Box* clone() const { return new PictureCell(id); }
};
// the page each row with a value is on, as its menuMask bit: Connections, Display, Sound, Interaction, Navigation
const unsigned kRowPage[kChoiceCount]={kPageBit,kPageBit<<1,kPageBit<<1,kPageBit<<2,kPageBit<<1,kPageBit,kPageBit<<1,kPageBit<<3,kPageBit<<4,kPageBit<<4,kPageBit<<4,kPageBit<<4};
class Entry : public bmw::Runnable {
public:
    BoxSlot boxSlots[kBoxCount];
    RowSlot rowSlots[kChoiceCount];
    PageSlot pageSlots[kPageCount];
    int shownChoice[kChoiceCount];
    int shownForwards, shownHudElems;          // page 50 / 81 ticks (-1: not sent yet)
    int shownRow[kChoiceCount];                // the value each row's list shows (-1: not sent yet)
    unsigned shownUsb, shownForget, shownBt;   // the device lists as last sent: a sum over their rows (0: not yet)
    unsigned manageBtUses;                     // "Manage Bluetooth devices": its focus events used so far
    int shownGain;   // the Audio gain gauge's step as last set (-1: not yet)
    int shownNavGain; // the Navigation gain gauge's step as last set (-1: not yet)
    int shownDuck;   // the "Music volume during navigation" gauge's step as last set (-1: not yet)
    int shownDpi;    // the Android Auto DPI gauge's step as last set (-1: not yet)
    int shownPad;    // the Touchpad sensitivity gauge's, likewise
    int shownGreyed[kGreyedCount];
    bmw::PluginApp* app;
    bool stopping, polling, running;
    int linesOff;            // holdLines: 1 the picture is up, 2 arriving
    int arriving;            // the page has just come: how many looks of KeyWatch without kBackHeld until it is a normal page
    long long behindOffMs;   // behind() ends then
    bool behindArrival;      // behind() since our page came on the screen from another one, not since a popup over it
    unsigned focusMask, visibleMask, menuMask;   // menuMask: our menu pages with the focus (2 settings, 4 system, 8 reset, 16 about, 64 logging,
                                                 // 512 dead reckoning, kPageBit << i: kPages[i])
    unsigned shownText, shownListenText, shownTitle; int shownBox[kBoxCount], shownListen, shownListenEnabled;
    char shownDr[drpage::kLines][drpage::kWidth]; int shownDrReset;   // page 61's lines as last set (-1: not yet)
    char shownStep[160]; int shownStepping;   // page 13's session stage (showStep): -1 not shown yet
    long window; unsigned holds; long lastSideHold, lastAutoHold; long long lastSideHoldMs, lastHoldMs, lastFocusMs, lastBoxMs;
    Checker checker;
    Verifier verifier;
    RedirectCheck redirectCheck;
    BackTo backAdvanced, backAbout, backDr, backUsb;   // to the page before (after Reset / Reboot: No, a selection, "Manage USB devices": OK), 52 (after a slot's No), 83 (USB update)
    TargetPoll target;
    KeyWatch keyWatch;
    HoldSlot slots[kHoldCount];
    Entry():app(0),stopping(false),polling(false),running(false),linesOff(0),arriving(0),behindOffMs(0),behindArrival(false),focusMask(0),visibleMask(0),menuMask(0),
            shownText(0),shownListenText(0),shownTitle(0),shownListen(-1),shownListenEnabled(-1),shownStepping(-1),window(0),holds(0),lastSideHold(0),lastAutoHold(0),lastSideHoldMs(-100000),lastHoldMs(-100000),lastFocusMs(0),lastBoxMs(-100000),
            backAdvanced(~0u,"back to the page before (BACK), a menu page has the focus"),backAbout(16,"back to the about page (BACK), there"),backDr(512,"back to the dead reckoning page (BACK), there"),backUsb(16384,"back to the usb update page (BACK), there"),showUntilMs(0),showRetryAtMs(0),showAnyway(false) {
        checker.e=this; verifier.e=this; redirectCheck.e=this; target.e=this; keyWatch.e=this; backAdvanced.e=this; backAbout.e=this; backDr.e=this; backUsb.e=this; shownDrReset=-1;
        shownStep[0]=0;
        for(unsigned i=0;i<kHoldCount;++i){slots[i].e=this;slots[i].idx=i;}
        for(int i=0;i<kBoxCount;++i){shownBox[i]=-1;boxSlots[i].e=this;boxSlots[i].i=i;}
        for(int c=0;c<kChoiceCount;++c){shownChoice[c]=shownRow[c]=-1;rowSlots[c].e=this;rowSlots[c].c=c;}
        for(int i=0;i<kPageCount;++i){pageSlots[i].e=this;pageSlots[i].i=i;}
        shownForwards=shownHudElems=-1;
        shownUsb=shownForget=shownBt=0;manageBtUses=0;
        shownGain=-1;shownNavGain=-1;shownDuck=-1;shownDpi=-1;shownPad=-1;
        for(int i=0;i<kGreyedCount;++i)shownGreyed[i]=-1;
    }
    bool holdFocused() const { return focusMask!=0; }
    bool holdVisible() const { return visibleMask!=0; }
    void check(unsigned delay) { if(!checker.pending&&!stopping&&app){checker.pending=true;app->post(&checker,delay);} }
    // 5 s (car 2026-11-08: with the focus in the split screen iDrive gave it back only after ~4.4 s; 2.5 s hid the picture
    // in between)
    void verify() { if(!verifier.pending&&!stopping&&app){verifier.pending=true;app->post(&verifier,5000);} }
    // counted=false: a show request and its one follow-up (NAV key, parking assistant, AUX): one per driver action, so
    // they do not use up the loop guard (car 2026-11-18: a few NAV presses -> "refused by loop guard" for a minute)
    void hold(const char* why,bool counted=true) {
        // review 2026-11-09: on every entry with Android Auto running the checker (+30 ms) and the status poll (+50 ms)
        // each sent the event, 50 ms apart and in the middle of iDrive's page transition; in the log of 2026-11-09 the
        // first ignored event was exactly such a pair. One event per second at most.
        if(g_pdcActive){plog("hold skipped: parking assistant on");touch(kHidden);return;}
        const long long tm=now_ms();
        if(tm-lastHoldMs<1000){plog("hold skipped (one was just sent)");return;}
        lastHoldMs=tm;lastAutoHold=now_s();
        long t=now_s();
        if(t-window>=60){window=t;holds=0;}
        if(counted&&++holds>10){plog("hold refused by loop guard (10/min)");touch(kHidden);return;}
        plog(why,(int)holds);
        plog("  action event",(int)kEvOpenApp);
        plog("  ms since the last focus change",(int)(tm-lastFocusMs>100000?100000:tm-lastFocusMs));
        app->triggerEvent(kEvOpenApp);
        verify();
    }
    // "Listen to audio": the main source is Android Auto's / CarPlay's (nbt_knob's files)
    static bool onAaSource() {
        char a[16]={0},b[16]={0};
        int fd=open("/fs/ram3/nbt-aa-source",O_RDONLY);if(fd<0)return false;
        read(fd,a,sizeof(a)-1);close(fd);
        fd=open("/fs/ram3/nbt-aa-auxsource",O_RDONLY);
        if(fd>=0){read(fd,b,sizeof(b)-1);close(fd);}else strcpy(b,"00bb");
        return strtoul(a,0,16)==strtoul(b,0,16)&&strncmp(a,"none",4)!=0;
    }
    // the menu pages' models: each only when it changed
    void showModels(bool force) {
        if(force){
            shownListenText=0;shownListen=shownListenEnabled=-1;
            for(int i=0;i<kBoxCount;++i)shownBox[i]=-1;
            for(int i=0;i<kGreyedCount;++i)shownGreyed[i]=-1;
            for(int c=0;c<kChoiceCount;++c)if(menuMask&kRowPage[c])shownChoice[c]=shownRow[c]=-1;   // a row's list and its options: on the row's page only (no table is freed)
            shownGain=shownNavGain=shownDuck=shownDpi=shownPad=-1;
            if(menuMask&kForwardPageBit)shownForwards=-1;
            if(menuMask&kHudElemPageBit)shownHudElems=-1;
        }
        const unsigned lt=g_phoneKind==2?kTxtListenCarPlay:g_phoneKind==1?kTxtListenAndroid:kTxtListenAny;
        if(lt!=shownListenText){bmw::TextID tl(lt);app->updateModel(kListenTextModel,tl);shownListenText=lt;}
        for(int c=0;c<kChoiceCount;++c){
            const Choice& ch=kChoices[c];
            const int v=choiceGet(ch);
            if(v!=shownRow[c]){rowTable(ch.name,ch.shown[v],ch.base+1);shownRow[c]=v;}
            if(v==shownChoice[c])continue;
            choiceTable(ch,v);
            shownChoice[c]=v;
        }
        forwardRows();
        hudElemRows();
        {   // "Audio gain": the gauge's value in dB and its text
            const int v=choiceGet(kGain);
            if(v!=shownGain){
                app->updateModel(kGainModel,kGainMin+v*kGainStep);
                bmw::TextID tg(kGainText+v);app->updateModel(kGainTextModel,tg);
                shownGain=v;
            }
        }
        {   // "Navigation gain": the gauge's value in dB and its text
            const int v=choiceGet(kNavGain);
            if(v!=shownNavGain){
                app->updateModel(kNavGainModel,kGainMin+v*kGainStep);
                bmw::TextID tg(kNavGainText+v);app->updateModel(kNavGainTextModel,tg);
                shownNavGain=v;
            }
        }
        {   // "Music volume during navigation": the gauge's value in percent and its text
            const int v=choiceGet(kDuck);
            if(v!=shownDuck){
                app->updateModel(kDuckModel,kDuckMin+v*kDuckStep);
                bmw::TextID tn(kDuckText+v);app->updateModel(kDuckTextModel,tn);
                shownDuck=v;
            }
        }
        {   // "Android Auto DPI": the gauge's value and its text
            const int v=choiceGet(dpiChoice());
            if(v!=shownDpi){
                app->updateModel(kDpiModel,kDpiMin+v*kDpiStep);
                bmw::TextID td(kDpiText+v);app->updateModel(kDpiTextModel,td);
                shownDpi=v;
            }
        }
        {   // "Touchpad sensitivity": likewise
            const int v=choiceGet(kPad);
            if(v!=shownPad){
                app->updateModel(kPadModel,kPadMin+v*kPadStep);
                bmw::TextID tp(kPadText+v);app->updateModel(kPadTextModel,tp);
                shownPad=v;
            }
        }
        for(int i=0;i<kGreyedCount;++i){
            const int en=greyed(kGreyed[i].checkbox)?0:1;
            if(en!=shownGreyed[i]){
                static bmw::Parcel* yes=new bmw::Parcel(true);
                static bmw::Parcel* no=new bmw::Parcel(false);
                app->setProperty(kGreyed[i].checkbox,kPropEnabled,en?*yes:*no);
                shownGreyed[i]=en;
            }
        }
        for(int i=0;i<kBoxCount;++i){
            const int v=boxTicked(i)?1:0;
            if(v!=shownBox[i]){app->updateModel(kBoxes[i].model,v!=0);shownBox[i]=v;}
        }
        const int listen=running&&onAaSource()?1:0;
        if(listen!=shownListen){app->updateModel(kListenModel,listen!=0);shownListen=listen;}
        const int en=running?1:0;
        if(en!=shownListenEnabled){
            static bmw::Parcel* yes=new bmw::Parcel(true);
            static bmw::Parcel* no=new bmw::Parcel(false);
            app->setProperty(kListenButton,kPropEnabled,en?*yes:*no);
            shownListenEnabled=en;
        }
        if(menuMask&512)drModels(force);
        if(menuMask&kUsbPageBit)usbRows(false,force);
        if(menuMask&kForgetPageBit)usbRows(true,force);
        if(menuMask&kBtPageBit)btRows(force);
    }
    // a row with a value: its list of one row, the name and what is chosen, as two plain columns
    void rowTable(const char* name,const char* value,unsigned model) {
        bmw::Map<unsigned,bmw::Variant>* m=new bmw::Map<unsigned,bmw::Variant>[2];
        const unsigned row=0;
        m[0][row].obj=textCell(name);
        m[1][row].obj=textCell(value);
        bmw::DataTableBase t(m,2);
        app->updateModel(model,t);
    }
    // the buttons' page: per row its tick, its name and what it does
    void forwardRows() {
        int now=0;
        for(int r=0;r<kForwardCount;++r)if(forwardTicked(r))now|=1<<r;
        if(now==shownForwards)return;
        shownForwards=now;
        bmw::Map<unsigned,bmw::Variant>* m=new bmw::Map<unsigned,bmw::Variant>[3];
        for(unsigned r=0;r<(unsigned)kForwardCount;++r){
            m[0][r].obj=new PictureCell(now>>r&1?g_tickOn:g_tickOff);
            m[1][r].obj=textCell(kForwards[r].title);
            m[2][r].obj=textCell(kForwards[r].about);
        }
        bmw::DataTableBase t(m,3);
        app->updateModel(kForwardListModel,t);
    }
    // "HUD elements" (page 81): 2-line checkbox list, each row live
    void hudElemRows() {
        int now=0;
        for(int r=0;r<kHudElemCount;++r)if(hudElemTicked(r))now|=1<<r;
        if(now==shownHudElems)return;
        shownHudElems=now;
        bmw::Map<unsigned,bmw::Variant>* m=new bmw::Map<unsigned,bmw::Variant>[3];
        for(unsigned r=0;r<(unsigned)kHudElemCount;++r){
            m[0][r].obj=new PictureCell(now>>r&1?g_tickOn:g_tickOff);
            m[1][r].obj=textCell(kHudElements[r].title);
            m[2][r].obj=textCell(kHudElements[r].about);
        }
        bmw::DataTableBase t(m,3);
        app->updateModel(kHudElemListModel,t);
    }
    // a selection page's list: per option the check mark (at the chosen one), its name and what it does (a row of two
    // lines with our rule "Choice")
    void choiceTable(const Choice& ch,int v) {
        bmw::Map<unsigned,bmw::Variant>* m=new bmw::Map<unsigned,bmw::Variant>[3];
        for(unsigned r=0;r<(unsigned)ch.n;++r){
            m[0][r].obj=new PictureCell((int)r==v?g_markOn:g_markOff);
            m[1][r].obj=textCell(ch.titles[r]);
            m[2][r].obj=textCell(ch.about[r]);
        }
        bmw::DataTableBase t(m,3);
        app->updateModel(choiceListModel(ch),t);
    }
    // a device list: per row the tick (iDrive's checkbox picture) and the device
    // the grey "(no entries)" line of a device list: on the screen only while the list has no rows, and then in the
    // list's place (car 2026-12-24: the empty list kept a row's height free above the line)
    void emptyLine(unsigned list,unsigned label,bool show) {
        static bmw::Parcel* yes=new bmw::Parcel(true);
        static bmw::Parcel* no=new bmw::Parcel(false);
        app->setProperty(list,kPropVisible,show?*no:*yes);
        app->setProperty(label,kPropVisible,show?*yes:*no);
    }
    void tickTable(unsigned model,const bool* on,const char text[][160],int n) {
        bmw::Map<unsigned,bmw::Variant>* m=new bmw::Map<unsigned,bmw::Variant>[2];
        for(unsigned r=0;r<(unsigned)n;++r){
            m[0][r].obj=new PictureCell(on[r]?g_tickOn:g_tickOff);
            m[1][r].obj=textCell(text[r]);
        }
        bmw::DataTableBase t(m,2);
        app->updateModel(model,t);
    }
    static unsigned rowSum(unsigned h,const char* text,bool on) {
        for(;*text;++text)h=(h^(unsigned char)*text)*16777619u;
        return (h^(on?1u:2u))*16777619u;
    }
    // Connections > USB (the devices in use) and its "Manage USB devices" (forget: the marked ones): sent when it changed
    void usbRows(bool forget,bool force) {
        devices::Usb u[devices::kMaxUsb];
        static char text[devices::kMaxUsb][160];
        bool on[devices::kMaxUsb];
        const int n=devices::usbList(u,devices::kMaxUsb);
        unsigned h=2166136261u+(unsigned)n;
        for(int i=0;i<n;++i){
            devices::usbLabel(u[i],text[i],sizeof(text[i]));
            on[i]=forget?u[i].forget:u[i].on;
            h=rowSum(h,text[i],on[i]);
        }
        unsigned& shown=forget?shownForget:shownUsb;
        if(!force&&h==shown)return;
        tickTable(forget?kForgetListModel:kUsbListModel,on,text,n);
        emptyLine(forget?kForgetList:kUsbList,forget?kForgetEmpty:kUsbEmpty,n==0);
        shown=h;
        plog(forget?"manage usb devices: rows":"usb devices: rows",n);
    }
    // Connections > Wireless: the car's paired phones
    void btRows(bool force) {
        devices::Bt b[devices::kMaxBt];
        static char text[devices::kMaxBt][160];
        bool on[devices::kMaxBt];
        const int n=devices::btList(b,devices::kMaxBt);
        unsigned h=2166136261u+(unsigned)n;
        for(int i=0;i<n;++i){
            devices::btLabel(b,n,i,text[i],sizeof(text[i]));
            on[i]=b[i].on;
            h=rowSum(h,text[i],on[i]);
        }
        if(!force&&h==shownBt)return;
        tickTable(kBtListModel,on,text,n);
        emptyLine(kBtList,kBtEmpty,n==0);
        shownBt=h;
        plog("wireless devices: rows",n);
    }
    // a small text file whole, "" without one
    static void smallText(const char* path,char* out,size_t size) {
        const int fd=open(path,O_RDONLY);
        const ssize_t n=fd>=0?read(fd,out,size-1):-1;
        if(fd>=0)close(fd);
        out[n>0?n:0]=0;
    }
    // Dead reckoning: its lines, each only when it changed (see kDrState)
    void drModels(bool force) {
        char ram[1200],kept[300],path[128],line[drpage::kLines][drpage::kWidth];
        struct stat st;
        const bool live=stat(kDrLive,&st)==0&&time(0)-st.st_mtime<=30;
        smallText(kDrRam,ram,sizeof(ram));
        pkgPath(kDrKept,path,sizeof(path));
        smallText(path,kept,sizeof(kept));
        const double keptAt=stat(path,&st)==0?(double)st.st_mtime:0;
        const int reset=drpage::lines(ram,kept,keptAt,live,line)?1:0;
        static bmw::Parcel* yes=new bmw::Parcel(true);
        static bmw::Parcel* no=new bmw::Parcel(false);
        force=force||shownDrReset<0;
        for(int i=0;i<drpage::kLines;++i){
            if(!force&&!strcmp(line[i],shownDr[i]))continue;
            app->updateModel(kDrModel+i,line[i]);
            if(force||!line[i][0]!=!shownDr[i][0])app->setProperty(kDrLine+i,kPropVisible,line[i][0]?*yes:*no);
            strcpy(shownDr[i],line[i]);
            if(line[i][0])plog(line[i],live?1:0);
        }
        if(force||reset!=shownDrReset)app->setProperty(kDrButton,kPropEnabled,reset?*yes:*no);
        shownDrReset=reset;
    }
    // the hold state's view at its focus: full screen under the phone's picture, one of iDrive's normal pages without it. Full
    // screen keeps MENU / BACK from iDrive (KeyWatch), a normal page doesn't. Without our rule it is BMW's page for a video
    // source, where the left side covers the text: always full screen, as until 2026-12-28. Full screen too as it arrives: iDrive
    // makes a page the active one only for full screen (all its text stays grey without), and goes back on the release of the BACK
    // that opened it, whoever had the press. Full screen cuts the lines off on the left, so they are off as long.
    bool fullScreen() const { return linesOff||!g_seeThrough; }
    void holdView(const char* why) {
        static bmw::Parcel* on=new bmw::Parcel(true);
        static bmw::Parcel* off=new bmw::Parcel(false);
        // off twice: its CTerminalUIState shows the status bar of the change before (no clock after one)
        if(fullScreen())app->setProperty(kHoldState,kTuiFullscreenProperty,*on);
        else for(int i=0;i<2;++i)app->setProperty(kHoldState,kTuiFullscreenProperty,*off);
        plog(why,running?1:0);
    }
    static bool pictureUp() {   // the session's first picture has come: its stage is "ready"
        char b[8]={0};
        const int fd=open(kStepFile,O_RDONLY);
        if(fd<0)return false;
        const int n=read(fd,b,sizeof(b)-1);close(fd);
        return n>=5&&!strncmp(b,"ready",5);
    }
    // the hold page's lines, off while a session shows its picture (pdc_state.hpp, holdLinesOff) or as it arrives, and with the
    // focus its view, so that no line is seen in full screen. true: they changed
    bool holdLines(bool session) {
        const int off=holdLinesOff(session,lastFocusMs!=0,session&&pictureUp())?1:arriving?2:0;
        if(!app||stopping||off==linesOff)return false;
        linesOff=off;
        if(!off&&holdFocused())holdView("hold state: a normal page, session");
        static bmw::Parcel* yes=new bmw::Parcel(true);
        static bmw::Parcel* no=new bmw::Parcel(false);
        static const unsigned lines[]={kStatusLabel,kStepLabel,1085,848,987};
        for(unsigned i=0;i<sizeof(lines)/sizeof(lines[0]);++i)
            app->setProperty(lines[i],kPropVisible,linesOff||lines[i]==(shownStepping==1?kStatusLabel:kStepLabel)?*no:*yes);
        if(g_seeThrough)app->setProperty(kHoldState,kTuiSeeThrough,linesOff==1&&decoderMode()?*yes:*no);
        plog(linesOff?"hold page: its lines off (1 the picture is up, 2 it arrives)":"hold page: its lines back",linesOff);
        if(off&&holdFocused())holdView("hold state: full screen, session");
        return true;
    }
    // the page comes on the screen, its focus with it or up to 0.5 s later: its lines before the first frame. Without the focus
    // after that many looks it is the page on the right of another one (the controller pushed to the left): its lines back
    bool arrive(int looks=1) {
        arriving=!g_seeThrough?0:access(kBackHeld,F_OK)==0?looks+1:looks;
        return holdLines(running);
    }
    // Our page on the screen without the focus: iDrive's popup over it (drive mode, Check Control), or iDrive changing
    // pages. As BMW has it with its own video, which is always behind iDrive's window: nbt_decoder puts the picture
    // behind it for that time, seen through the page (kTuiSeeThrough), and iDrive draws its popup or its next page over it
    // (car 2026-12-22, before: the picture off for the 8 s of a Comfort / Sport popup, an empty page under it).
    void behind(bool on) {
        behindOffMs=0;
        if(on&&g_seeThrough&&linesOff==1&&decoderMode()){touch(kBehind);touch(kHidden);return;}   // kHidden: the controller is iDrive's now
        behindArrival=false;
        if(access(kBehind,F_OK)==0){
            if(!holdFocused())touch(kHidden);   // first: not in front for a moment
            unlink(kBehind);
        }
    }
    // HMI thread, every 500 ms while one of our pages has the focus: status text, the settings' models. Those only while
    // a menu page has the focus (its focus refreshes them all, menuFocusBit): none is on the hold state, and with the
    // picture on screen they cost about 30 file look-ups every 500 ms on this thread (emulator 2026-12-12)
    void run() {
        if(stopping||!app){polling=false;return;}
        if(!holdFocused()&&!menuMask){polling=false;return;}
        unsigned text=readStatus(&running);
        if(text!=shownText){
            bmw::TextID th(text);app->updateModel(kHoldStatusModel,th);
            shownText=text;
        }
        showStep(text);
        if(menuMask)showModels(false);
        app->post(this,500);
    }
    void startPolling(unsigned delay) { if(!polling&&!stopping){polling=true;app->post(this,delay);} }
    // page 13's session stage (kStepFile) on two lines in place of the status line, or the status line and an empty one
    void showStep(unsigned text) {
        char step[160],line1[96],line2[96];
        step[0]=0;
        if(text==kTxtUsbNotEnabled){
            snprintf(step,sizeof(step),"Phone on USB: press OPTION > Settings > Connections > Wired");
        }else if(g_wifiNotEnabled){
            snprintf(step,sizeof(step),"Wi-Fi stick ready: press OPTION > Settings > Connections > Wireless");
        }else if(text==kTxtRunning||text==kTxtStarting){
            int fd=open(kStepFile,O_RDONLY);
            if(fd>=0){
                ssize_t n=read(fd,step,sizeof(step)-1);close(fd);
                step[n>0?n:0]=0;
                for(char* c=step;*c;++c)if(*c=='\n'||*c=='\r'){*c=0;break;}
                if(!strcmp(step,"ready"))step[0]=0;
            }
        }
        if(!strcmp(step,shownStep)&&shownStepping==(step[0]!=0))return;
        snprintf(shownStep,sizeof(shownStep),"%s",step);
        static bmw::Parcel* yes=new bmw::Parcel(true);
        static bmw::Parcel* no=new bmw::Parcel(false);
        if(!step[0]){
            if(shownStepping!=0){app->setProperty(kStepLabel,kPropVisible,*no);app->setProperty(kStatusLabel,kPropVisible,linesOff?*no:*yes);}
            app->updateModel(kStepModel2,"");
            shownStepping=0;
            return;
        }
        // the words up to kStepWidth characters on the first line, the rest (cut at kStepWidth) on the second
        size_t len=strlen(step),cut=len;
        if(len>kStepWidth){
            cut=kStepWidth;
            while(cut>0&&step[cut]!=' ')--cut;
            if(cut==0)cut=kStepWidth;
        }
        snprintf(line1,sizeof(line1),"%.*s",(int)cut,step);
        const char* rest=step+cut;
        while(*rest==' ')++rest;
        snprintf(line2,sizeof(line2),"%.*s",(int)kStepWidth,rest);
        app->updateModel(kStepModel1,line1);
        app->updateModel(kStepModel2,line2);
        if(shownStepping!=1){app->setProperty(kStatusLabel,kPropVisible,*no);app->setProperty(kStepLabel,kPropVisible,linesOff?*no:*yes);}
        shownStepping=1;
        plog(step,0);
    }
    // the menu pages: models up to date while one is on screen
    static bool menuFocusBit(Entry* e,const bmw::Parcel& p,unsigned bit,const char* what) {
        bool focused=false;p.readBool(focused);
        if(focused)e->menuMask|=bit; else e->menuMask&=~bit;
        if(!focused&&!e->menuMask&&!e->holdFocused())g_lumLeftMs=now_ms();
        e->lastFocusMs=now_ms();
        e->target.start();
        plog(what,focused);
        if(focused&&bit==kForgetPageBit)devices::usbMarksClear();   // "Manage USB devices" opens with nothing marked
        if(focused&&!e->stopping){
            e->showModels(true);
            e->startPolling(50);
        }
        return true;
    }
    static bool settingsFocus(void* self,const bmw::Parcel& p) { return menuFocusBit(static_cast<Entry*>(self),p,2,"settings focus"); }
    static bool systemFocus(void* self,const bmw::Parcel& p) { return menuFocusBit(static_cast<Entry*>(self),p,4,"system focus"); }
    static bool resetFocus(void* self,const bmw::Parcel& p) { return menuFocusBit(static_cast<Entry*>(self),p,8,"reset page focus"); }
    static bool pageFocus(void* self,const bmw::Parcel& p) {
        PageSlot* slot=static_cast<PageSlot*>(self);
        return menuFocusBit(slot->e,p,kPageBit<<slot->i,kPages[slot->i].name);
    }
    // About: its texts at each focus (the slots only change with an install or a reboot)
    static bool aboutFocus(void* self,const bmw::Parcel& p) {
        Entry* e=static_cast<Entry*>(self);
        menuFocusBit(e,p,16,"about focus");
        if((e->menuMask&16)&&!e->stopping&&e->app)e->aboutModels();
        return true;
    }
    // "Slot A: <version> (in use)", "Slot B: <version>" / "Slot B: empty" / "Slot B: <version> (broken)" (a mark on the
    // slot not in use: its last start did not run 2 minutes; user 2026-12-07: the version first, the state at the
    // end); English only (free text, not from the text database).
    // The button and page 53's question for the slot not in use (the selected one when not loaded from a slot).
    void aboutModels() {
        char line[96];
        for(int i=0;i<2;++i){
            slotLine((char)('a'+i),g_slot,line,sizeof(line));
            app->updateModel(kAboutSlotModel[i],line);
        }
        g_aboutSlot=slotOther(g_slot);
        bmw::TextID tb(g_aboutSlot=='a'?kTxtUseSlotA:kTxtUseSlotB);app->updateModel(kAboutButtonModel,tb);
        bmw::TextID tq(g_aboutSlot=='a'?kTxtAskSlotA:kTxtAskSlotB);app->updateModel(kSlotAskModel,tq);
        static bmw::Parcel* yes=new bmw::Parcel(true);
        static bmw::Parcel* no=new bmw::Parcel(false);
        app->setProperty(kAboutButton,kPropEnabled,slotHas(g_aboutSlot,kSlotMain)?*yes:*no);
        plog("about: shown, the button offers slot",g_aboutSlot);
    }
    // Logging: its grey lines at each focus (see kLogState)
    static bool loggingFocus(void* self,const bmw::Parcel& p) {
        Entry* e=static_cast<Entry*>(self);
        menuFocusBit(e,p,64,"logging focus");
        if((e->menuMask&64)&&!e->stopping&&e->app)e->loggingModels();
        return true;
    }
    void loggingModels() {
        char line[4][96];
        const bool shown=loggingLines(line);
        static bmw::Parcel* yes=new bmw::Parcel(true);
        static bmw::Parcel* no=new bmw::Parcel(false);
        for(int i=0;i<4;++i){
            app->updateModel(kLogModel[i],line[i]);
            app->setProperty(kLogLine[i],kPropVisible,shown?*yes:*no);
        }
        plog(line[0],shown?1:0);
        plog(line[1],0);
        plog(line[2],0);
        plog(line[3],0);
    }
    static bool drFocus(void* self,const bmw::Parcel& p) { return menuFocusBit(static_cast<Entry*>(self),p,512,"dead reckoning focus"); }
    // page 62: Yes = what was learned goes, in a running session too; both back to page 61
    static bool drYes(void* self,const bmw::Parcel&) {
        Entry* e=static_cast<Entry*>(self);
        char path[128];
        touch(kDrReset);   // first: a running nbt_carplay then writes nothing of it again
        pkgPath(kDrKept,path,sizeof(path));unlink(path);
        unlink(kDrRam);
        plog("dead reckoning: what was learned is reset",0);
        e->backDr.go(300);
        return true;
    }
    static bool drNo(void* self,const bmw::Parcel&) {
        Entry* e=static_cast<Entry*>(self);
        plog("dead reckoning reset: no",0);
        e->backDr.go(300);
        return true;
    }
    // a checkbox (raAction): flip its flag, tick it as the flag now says (one press per 300 ms)
    static bool boxAction(void* self,const bmw::Parcel&) {
        BoxSlot* slot=static_cast<BoxSlot*>(self);
        Entry* e=slot->e;
        const Box& b=kBoxes[slot->i];
        const long long tm=now_ms();
        if(tm-e->lastBoxMs<300){plog("checkbox ignored: pressed just before",(int)b.action);return true;}
        e->lastBoxMs=tm;
        boxSet(slot->i,!boxTicked(slot->i));
        plog("checkbox, action",(int)b.action);
        plog("  ticked now",boxTicked(slot->i)?1:0);
        e->showModels(false);
        if(b.flag==kFlagSessionLogs&&e->app)e->loggingModels();   // the Logging page's grey lines follow the tick
        if(b.flag==kFlagWebServer||b.flag==kFlagSshServer)webServerSync();
        return true;
    }
    // a row of a selection page's list: that option (see kChoices). The page stays: BACK is the driver's (owner
    // 2026-12-23; before, back to the row's page by itself)
    static bool choiceListAction(void* self,const bmw::Parcel& p) {
        RowSlot* slot=static_cast<RowSlot*>(self);
        Entry* e=slot->e;
        const Choice& ch=kChoices[slot->c];
        const long long tm=now_ms();
        int row;
        if(tm-e->lastBoxMs<300){plog("selection ignored: pressed just before",(int)settings::choiceListAction(ch));return true;}
        e->lastBoxMs=tm;
        if(!listRow(p,ch.name,&row)||row<0||row>=ch.n)return true;
        choiceSet(ch,row);
        e->showModels(false);
        return true;
    }
    // a row with a value pushed: its selection page, by its action event (a combined action, as kEvOpenApp's: iDrive
    // performs no plain hmiAction from an event)
    static bool choiceRowAction(void* self,const bmw::Parcel&) {
        RowSlot* slot=static_cast<RowSlot*>(self);
        Entry* e=slot->e;
        const Choice& ch=kChoices[slot->c];
        const long long tm=now_ms();
        if(tm-e->lastBoxMs<300){plog("row ignored: pushed just before",(int)ch.base);return true;}
        e->lastBoxMs=tm;
        plog(ch.name,(int)ch.page);
        e->app->triggerEvent(ch.base+3);
        return true;
    }
    static bool forwardListAction(void* self,const bmw::Parcel& p) {   // a row of the buttons' page: its tick
        Entry* e=static_cast<Entry*>(self);
        const long long tm=now_ms();
        int row;
        if(tm-e->lastBoxMs<300){plog("tick ignored: pressed just before",(int)kForwardListAction);return true;}
        e->lastBoxMs=tm;
        if(!listRow(p,"buttons: row pushed",&row)||!forwardPush(row))return true;
        plog("  ticked now",forwardTicked(row)?1:0);
        e->showModels(false);
        return true;
    }
    static bool clearCacheAction(void* self,const bmw::Parcel&) {
        Entry* e=static_cast<Entry*>(self);
        const long long tm=now_ms();
        if(tm-e->lastBoxMs<500)return true;
        e->lastBoxMs=tm;
        const int rc=system("rm -rf /var/opt/hmi/data/rw/RHMI-Cache/*");
        sync();
        plog("rhmi cache cleared, rc",rc);
        if(e->app)e->app->updateModel(4542,"Menu cache cleared - reboot NBT");
        return true;
    }
    static bool hudElemListAction(void* self,const bmw::Parcel& p) {
        Entry* e=static_cast<Entry*>(self);
        const long long tm=now_ms();
        int row;
        if(tm-e->lastBoxMs<300){plog("tick ignored: pressed just before",(int)kHudElemListAction);return true;}
        e->lastBoxMs=tm;
        if(!listRow(p,"hud elements: row pushed",&row)||!hudElemPush(row))return true;
        plog("  ticked now",hudElemTicked(row)?1:0);
        e->showModels(false);
        return true;
    }
    static bool choiceRowOpened(void* self,const bmw::Parcel&) {   // that event's combined action ran
        plog("selection page opened for",(int)static_cast<RowSlot*>(self)->c);
        return true;
    }
    // a list's push: its parcel is the action's id (uint16) and the row (uint32), big-endian
    static bool listRow(const bmw::Parcel& p,const char* what,int* row) {
        const unsigned n=p.size();
        const unsigned char* d=p.getRawData();
        if(!d||n<4){plog("list push without a row, parcel bytes",(int)n);return false;}
        const unsigned char* v=d+n-4;
        *row=(int)((unsigned)v[0]<<24|(unsigned)v[1]<<16|(unsigned)v[2]<<8|(unsigned)v[3]);
        plog(what,*row);
        return true;
    }
    // Connections > USB: the device of that row is used over USB, or not any more
    static bool usbListAction(void* self,const bmw::Parcel& p) {
        Entry* e=static_cast<Entry*>(self);
        int row;
        if(listRow(p,"usb devices: row pushed",&row)&&!devices::usbRowPush(row,false))plog("usb devices: no such row",row);
        e->usbRows(false,false);
        return true;
    }
    // Manage USB devices: that row marked, or not any more; OK forgets the marked ones and goes back
    static bool forgetListAction(void* self,const bmw::Parcel& p) {
        Entry* e=static_cast<Entry*>(self);
        int row;
        if(listRow(p,"manage usb devices: row pushed",&row)&&!devices::usbRowPush(row,true))plog("manage usb devices: no such row",row);
        e->usbRows(true,false);
        return true;
    }
    static bool forgetOk(void* self,const bmw::Parcel&) {
        Entry* e=static_cast<Entry*>(self);
        plog("manage usb devices: forgotten",devices::usbForgetMarked());
        e->backAdvanced.go(300);
        return true;
    }
    // Connections > Wireless: wireless is allowed for the phone of that row, or not any more
    static bool btListAction(void* self,const bmw::Parcel& p) {
        Entry* e=static_cast<Entry*>(self);
        int row;
        if(listRow(p,"wireless devices: row pushed",&row)&&!devices::btRowPush(row))plog("wireless devices: no such row",row);
        e->btRows(false);
        return true;
    }
    // "Manage Bluetooth devices": iDrive's own Bluetooth page (native state 3274 in this HmiMain3D, see the XML), by a
    // focus event; iDrive takes each focus event ten times (CFocusEvent::perform), so kManageBtEvents of them in turn
    static bool manageBtAction(void* self,const bmw::Parcel&) {
        Entry* e=static_cast<Entry*>(self);
        if(e->manageBtUses>=kManageBtEvents*10){plog("manage bluetooth devices: every focus event is used up until iDrive starts again",(int)e->manageBtUses);return true;}
        const unsigned ev=kManageBtEvent+e->manageBtUses++%kManageBtEvents;
        plog("manage bluetooth devices: iDrive's Bluetooth page, focus event",(int)ev);
        e->app->triggerEvent(ev);
        return true;
    }
    // The gauges (Audio gain, kGain; Android Auto DPI, kDpi). iDrive's gauge (emulator 2026-12-08): a press starts the
    // change (its bar turns into steps), the controller moves the value, a second press ends it and only then sends the
    // raAction (BACK ends it too: the action with the value, then the page goes back). The action's parcel: the action's
    // id (uint16) and the gauge's value (int32, in the gauge's unit), big-endian as bmw::Parcel writes them, e.g.
    // "03 a3 00 00 00 09" (action 931, +9 dB): the value is its last 4 bytes.
    static bool gaugeValue(const bmw::Parcel& p,const char* what,int* value) {
        const unsigned n=p.size();
        const unsigned char* d=p.getRawData();
        if(!d||n<4){plog("gauge without a value, parcel bytes",(int)n);return false;}
        const unsigned char* v=d+n-4;
        *value=(int)((unsigned)v[0]<<24|(unsigned)v[1]<<16|(unsigned)v[2]<<8|(unsigned)v[3]);
        plog(what,*value);
        return true;
    }
    static bool gainChangeAction(void* self,const bmw::Parcel& p) {
        Entry* e=static_cast<Entry*>(self);
        int db;
        if(!gaugeValue(p,"audio gain change, dB",&db))return true;
        const int i=gaugeStep(db,kGainMin,kGainStep,kGain.n);
        writeGainLive(i);
        // CAbstractGauge::onModelChanged refreshes both the gauge bar (raGaugeModel) and label (textModel) whenever
        // either model changes; update raGaugeModel first so updating textModel does not snap the bar back to 0.
        e->app->updateModel(kGainModel,kGainMin+i*kGainStep);
        bmw::TextID tg(kGainText+i);e->app->updateModel(kGainTextModel,tg);
        return true;
    }
    static bool gainAction(void* self,const bmw::Parcel& p) {
        Entry* e=static_cast<Entry*>(self);
        int db;
        if(!gaugeValue(p,"audio gain gauge, dB",&db))return true;
        choiceSet(kGain,gaugeStep(db,kGainMin,kGainStep,kGain.n));
        unlink(kGainLive);
        e->shownGain=-1;   // the gauge's value and text again: the snapped step
        e->showModels(false);
        return true;
    }
    static bool navGainChangeAction(void* self,const bmw::Parcel& p) {
        Entry* e=static_cast<Entry*>(self);
        int db;
        if(!gaugeValue(p,"navigation gain change, dB",&db))return true;
        const int i=gaugeStep(db,kGainMin,kGainStep,kNavGain.n);
        writeNavGainLive(i);
        e->app->updateModel(kNavGainModel,kGainMin+i*kGainStep);
        bmw::TextID tg(kNavGainText+i);e->app->updateModel(kNavGainTextModel,tg);
        return true;
    }
    static bool navGainAction(void* self,const bmw::Parcel& p) {
        Entry* e=static_cast<Entry*>(self);
        int db;
        if(!gaugeValue(p,"navigation gain gauge, dB",&db))return true;
        choiceSet(kNavGain,gaugeStep(db,kGainMin,kGainStep,kNavGain.n));
        unlink(kNavGainLive);
        e->shownNavGain=-1;
        e->showModels(false);
        return true;
    }
    // the "Music volume during navigation" gauge (see kDuck): the text while it turns, the file when it is left
    static bool duckChangeAction(void* self,const bmw::Parcel& p) {
        Entry* e=static_cast<Entry*>(self);
        int pct;
        if(!gaugeValue(p,"navigation music volume change, %",&pct))return true;
        const int i=gaugeStep(pct,kDuckMin,kDuckStep,kDuck.n);
        e->app->updateModel(kDuckModel,kDuckMin+i*kDuckStep);
        bmw::TextID tn(kDuckText+i);e->app->updateModel(kDuckTextModel,tn);
        return true;
    }
    static bool duckAction(void* self,const bmw::Parcel& p) {
        Entry* e=static_cast<Entry*>(self);
        int pct;
        if(!gaugeValue(p,"navigation music volume gauge, %",&pct))return true;
        choiceSet(kDuck,gaugeStep(pct,kDuckMin,kDuckStep,kDuck.n));
        e->shownDuck=-1;
        e->showModels(false);
        return true;
    }
    // the Android Auto DPI gauge (see kDpi), as Audio gain's; a new DPI during an Android Auto session: the phone again
    static bool dpiAction(void* self,const bmw::Parcel& p) {
        Entry* e=static_cast<Entry*>(self);
        int dpi;
        if(!gaugeValue(p,"Android Auto DPI gauge",&dpi))return true;
        const Choice c=dpiChoice();
        const int before=choiceGet(c), i=gaugeStep(dpi,kDpiMin,kDpiStep,c.n);
        choiceSet(c,i);
        e->shownDpi=-1;
        e->showModels(false);
        if(i!=before)e->reconnectForDpi(kDpiMin+i*kDpiStep);
        return true;
    }
    // the Touchpad sensitivity gauge (see kPad), as those; without the cursor it is greyed out and stays as it was
    static bool padAction(void* self,const bmw::Parcel& p) {
        Entry* e=static_cast<Entry*>(self);
        int percent;
        if(!gaugeValue(p,"touchpad sensitivity gauge, %",&percent))return true;
        if(!greyed(3404))choiceSet(kPad,gaugeStep(percent,kPadMin,kPadStep,kPad.n));
        e->shownPad=-1;
        e->showModels(false);
        return true;
    }
    // Android Auto's DPI changed (the gauge, Reset): during an Android Auto session native_service connects the phone
    // again, which takes the DPI then (see kDpi); otherwise the next session takes it
    void reconnectForDpi(int dpi) {
        readStatus(&running);
        if(running&&g_phoneKind==1){
            touch(kReconnectFile);
            plog("Android Auto DPI changed during an Android Auto session: reconnect requested",dpi);
        }else plog("Android Auto DPI changed: for the next Android Auto session",dpi);
    }
    // "Listen to audio": nbt_knob switches the source and starts the music
    static bool listenAction(void* self,const bmw::Parcel&) {
        Entry* e=static_cast<Entry*>(self);
        readStatus(&e->running);
        plog("listen to audio, session running",e->running?1:0);
        if(e->running)touch("/fs/ram3/nbt-aa-listen");
        e->showModels(true);
        if(e->running&&!e->shownListen)e->app->updateModel(kListenModel,true);   // ticked at once, nbt_knob follows
        return true;
    }
    // the TerminalUI hold state's action: the controller events iDrive gives the state (see kTuiAction)
    static bool openAppAction(void* self,const bmw::Parcel&) {   // combinedAction 727 ran (kEvOpenApp)
        (void)self;
        plog("app opened by the action event (combined action ran)",0);
        return true;
    }
    static bool tuiAction(void* self,const bmw::Parcel&) {
        static int count=0;
        (void)self;
        if(++count<=50||count%100==0)plog("TerminalUI action, count",count);
        return true;
    }
    // "Reset values": Yes = every setting to its default, no device used any more; both back to page 42 (System)
    static bool resetYes(void* self,const bmw::Parcel&) {
        Entry* e=static_cast<Entry*>(self);
        devices::untickAll();
        const bool web=flagSet(kFlagWebServer)||flagSet(kFlagSshServer), dpi=resetAll();
        if(web)webServerSync();
        plog("settings reset to their defaults",0);
        if(dpi)e->reconnectForDpi(kDpiMin+dpiChoice().def*kDpiStep);
        e->showModels(true);
        e->backAdvanced.go(300);
        return true;
    }
    static bool resetNo(void* self,const bmw::Parcel&) {
        Entry* e=static_cast<Entry*>(self);
        plog("settings reset: no",0);
        e->backAdvanced.go(300);
        return true;
    }
    // "Reboot": No = back to page 42 (Yes is the XML's hmiAction to page 34)
    static bool rebootNo(void* self,const bmw::Parcel&) {
        Entry* e=static_cast<Entry*>(self);
        plog("reboot: no",0);
        e->backAdvanced.go(300);
        return true;
    }
    // "Reboot and use slot B / A" (page 53): No = back to About
    static bool slotNo(void* self,const bmw::Parcel&) {
        Entry* e=static_cast<Entry*>(self);
        plog("reboot and use a slot: no",g_pendingSlot);
        g_pendingSlot=0;
        e->backAbout.go(300);
        return true;
    }
    // "Uninstall" (page 45): No = back to System (program 42)
    static bool uninstallNo(void* self,const bmw::Parcel&) {
        Entry* e=static_cast<Entry*>(self);
        plog("uninstall: no",0);
        g_pendingUninstall=false;
        e->backAdvanced.go(300);
        return true;
    }
    long long showUntilMs;   // a show request was handled: until then, a lost focus is taken back once (Checker)
    // A show request's event is checked ~1.1 s later (TargetPoll) and, not taken, sent once more instead of hiding after
    // the Verifier's 5 s; the retry itself gets no retry (car 2026-11-18: retrying the retry sent an event every 1.26 s).
    // Made for the focus events, of which iDrive ignored every second one (car 2026-11-18); kept with the action event
    // as insurance (user 2026-12-06): the log shows whether it is ever needed.
    long long showRetryAtMs;
    bool showAnyway;                       // that request was a long BACK without a session (its retry too)
    void showHold(const char* why,bool retry=true) {
        const long long before=lastHoldMs;
        hold(why,false);
        if(retry&&lastHoldMs!=before)showRetryAtMs=lastHoldMs+1100;   // only when an event actually went out
    }
    static bool holdFocus(void* self,const bmw::Parcel& p) {
        HoldSlot* s=static_cast<HoldSlot*>(self); Entry* e=s->e;
        bool focused=false;p.readBool(focused);
        if(focused)e->focusMask|=1u<<s->idx; else e->focusMask&=~(1u<<s->idx);
        e->lastFocusMs=now_ms();
        plog(focused?"hold focus 1, level":"hold focus 0, level",(int)s->idx);
        e->target.start();
        if(focused&&now_ms()-g_passMs<400){
            g_passSkipped=true;
            plog("hold state: focus on the way to iDrive's list, nothing shown",0);
            e->check(600);
            return true;
        }
        if(focused){
            if(g_covering){g_covering=false;plog("call: our page back under the picture, ms after it lost the focus",(int)(now_ms()-g_lostSinceMs));}
            g_lostSinceMs=0;
            if(pdcOverOnOurFocus(g_appOver!=0,now_ms()-g_appMs))g_appOver=2;
            // back on CarPlay / Android Auto during a call (user 2026-12-01: the driver's own way back, the menu entry or a
            // long BACK, after an iDrive key had ended it for this call, or a call that began in iDrive): iDrive's call
            // screens are sent back again from now on, as for a call that began over CarPlay / Android Auto
            if(g_callUp&&!g_callOverAa){
                g_callStartMs=now_ms();g_callOverAa=true;
                plog("call: CarPlay / Android Auto on screen again: iDrive's call screens are sent back again",0);
            }
            // the parking assistant still "on" although iDrive shows our page (car 2026-12-13: R, N, P and no off
            // came; the picture and the keys stayed blocked until the engine went off; 2026-12-18: BACK in R): over
            if(pdcOverOnOurFocus(g_pdcActive,now_ms()-g_pdcOnMs))pdcTakenOff();
            if(g_sideFile&&!g_pdcActive){g_sideFile=false;pdcFile(2);}   // the side cameras are over
            if(!g_lumActive&&access(kLastOnAa,F_OK)!=0)touch(kLastOnAa);   // fallback when LUM hook is not active
            // switched off (car 2026-12-17): ~10 s after the MENU iDrive put our page back in front by itself (twice,
            // 183.5 s and 194.4 s; no request of ours), so it stayed its last screen. Fallback when LUM hook is inactive.
            {
                static long long lastMs=0;
                const long long t=now_ms();
                if(!g_lumActive&&g_keyOff&&t-g_switchOffMenuMs<120000&&t-lastMs>=1500){
                    lastMs=t;
                    const int kfd=open("/fs/ram3/nbt-aa-hmi-key",O_WRONLY|O_CREAT|O_TRUNC,0644);
                    if(kfd>=0){if(write(kfd,"01\n",3)!=3){}close(kfd);}
                    plog("switch-off: iDrive put our page back in front while the key is off -> MENU again (ms after the switch-off)",(int)(t-g_switchOffMenuMs));
                    return true;
                }
            }
            // the picture first: the rest of this took up to 0.23 s, the empty page on the screen (car 2026-12-22)
            if(!g_pdcActive)unlink(kHidden);
            // iDrive's popup moves out over the picture first; coming from another page (a long BACK, the menu entry) the
            // picture is in front at once (owner 2026-12-23: that second of iDrive's animation at every long BACK)
            if(access(kBehind,F_OK)==0){if(e->behindArrival)e->behind(false);else e->behindOffMs=now_ms()+1000;}
            touch(kRequest);   // the phone for us now
            if(readStatus(&e->running)==kTxtServiceDown)launchService();   // service not running: start it now
            if(!e->arrive())e->holdView("hold state: focus, session");
            e->startPolling(50);
            unlink(kTuiKey);   // a key from before this focus does not count
            e->keyWatch.start();
        }
        else {
            if(!e->holdFocused()){
                if(!g_lostSinceMs)g_lostSinceMs=now_ms();
                if(!e->menuMask)g_lumLeftMs=now_ms();
                g_lastScreenClear.lost(now_ms());   // kLastOnAa off in 3 s, unless switching off
            }
            if(access(kHidden,F_OK)!=0)g_aaLeftMs=now_ms();   // lost the focus with the picture on screen
            if(redirectJump(e))return true;   // iDrive's jump after a redirected key: BACK at once (see kRedirect)
            // not where the picture comes straight back over iDrive's page: a show request, a call's screens, PHONE's jump (also
            // when nbt_knob's word of the press, kPhoneBack, is there but not read yet: 2 of 8 presses in mecombat's log, 268)
            if(now_ms()>=e->showUntilMs&&!g_callUp&&!g_cs.on&&!g_phoneJumpFromMs&&access(kPhoneBack,F_OK)!=0&&!callCover(e->running,e->holdFocused()))e->behind(e->holdVisible());
            e->check(150);             // decide after the HMI has finished its transition (see Checker)
        }
        return true;
    }
    // "Redirect these buttons to CarPlay / Android Auto" (nbt_knob, 2026-12-06): a redirected MEDIA / TEL / NAV made
    // iDrive jump to its own screen. Our page losing the focus within 3 s of the key (kRedirect's age) is that jump:
    // BACK at once (nbt_knob sends it within 20 ms; iDrive's history goes straight back to our page and keeps no trace of
    // its own screen), checked 1 s later (RedirectCheck: the action event if our page is still not back).
    static bool redirectJump(Entry* e) {
        struct stat st;
        if(g_pdcActive||stat(kRedirect,&st)!=0)return false;
        const long age=(long)time(0)-(long)st.st_mtime;
        if(age<0||age>3){unlink(kRedirect);return false;}
        unlink(kRedirect);
        const int fd=open("/fs/ram3/nbt-aa-hmi-key",O_WRONLY|O_CREAT|O_TRUNC,0644);
        if(fd>=0){if(write(fd,"02\n",3)!=3){}close(fd);}
        g_ownBackMs=now_ms();
        e->showUntilMs=0;
        e->redirectCheck.go(1000);
        plog("redirect: iDrive jumped to its own screen -> BACK at once",0);
        return true;
    }
    static bool holdVisibility(void* self,const bmw::Parcel& p) {
        HoldSlot* s=static_cast<HoldSlot*>(self); Entry* e=s->e;
        bool visible=false;p.readBool(visible);
        if(visible)e->visibleMask|=1u<<s->idx; else e->visibleMask&=~(1u<<s->idx);
        if(e->holdVisible())touch(kPage);else unlink(kPage);
        // car 2026-12-17: at R, how long iDrive keeps this page on the screen before its camera (the flash)
        plog(visible?"hold visible 1, level":"hold visible 0, level",(int)s->idx);
        if(e->holdFocused())return true;
        if(visible){readStatus(&e->running);e->arrive(6);e->keyWatch.start();}
        const bool was=access(kBehind,F_OK)==0;
        // Our own BACK brings the page back (iDrive's jump at PHONE or a redirected key taken off): the picture is still in front
        // (nbt_decoder hides it after 400 ms only) and stays there. Behind iDrive's window until the focus came, 1-6 ms later, it
        // was a black flash at each press (mecombat's F33, discussion 268)
        const bool ownBack=visible&&!g_pdcActive&&now_ms()-g_ownBackMs<1500;
        if(!ownBack&&!callCover(e->running,false))e->behind(visible);
        if(visible&&!was&&access(kBehind,F_OK)==0)e->behindArrival=true;
        return true;
    }
};
// Decoder mode at boot (car 2026-11-20): shown before about 34-40 s of uptime, nbt_decoder's window stalls for good
// (docs/DECODER.md, Boot). Only nbt_knob's "start at boot" waited; NAV at 33.5 s brought the picture up at 34.6 s and
// iDrive's own screen stayed. Every show request now waits until decoder.showdelay (default 40) s of uptime: the request
// file stays and is taken by the first poll after that.
bool showTooEarly() {
    if(access("/fs/ram3/nbt-aa-native/decoder.mode",F_OK)!=0)return false;
    static long minUp=-1;
    if(minUp<0){
        minUp=40;
        if(FILE* d=fopen("/var/opt/hmi/data/rw/NbtAndroidAutoRT/decoder.showdelay","r")){
            long v;
            if(fscanf(d,"%ld",&v)==1&&v>=0&&v<=300)minUp=v;
            fclose(d);
        }
    }
    if(now_s()>=minUp)return false;
    static bool told=false;
    if(!told){told=true;plog("show request held until this many s of uptime (decoder mode)",(int)minUp);}
    return true;
}
// see CallScreen
void csBack(Entry* e,long long now,const char* why) {
    if(e->holdFocused()){
        static bmw::Parcel* off=new bmw::Parcel(false);
        e->app->setProperty(kHoldState,kTuiFullscreenProperty,*off);   // full screen keeps BACK from iDrive
        g_backKeyAtMs=now+300;
    } else g_backKeyAtMs=now;
    e->showUntilMs=0;
    g_cs.actMs=now;
    plog(why,0);
}
void callScreenStep(Entry* e,long long now,bool running) {
    const bool call=access(kPhoneCallFlag,F_OK)==0;
    const bool focused=e->holdFocused();
    if(call&&!g_cs.on){
        if(!running||!telModeOff())return;
        g_cs=CallScreen();
        const bool cpPress=!focused&&now-g_phoneCpPressMs<3000;   // iDrive's PHONE jump over CarPlay, see g_phoneCpPressMs
        g_cs.on=true;g_cs.cpShown=focused||cpPress;g_cs.startMs=now;
        if(cpPress)plog("call screen: iDrive has the screen, but PHONE was pressed over CarPlay just before",0);
        unlink(kLeave);   // an iDrive key from before the call is not a choice made during it
        plog(focused?"call screen: call started in CarPlay (CarPlay stays after it)":
                     "call screen: call started, CarPlay not in front",0);
    }
    if(!g_cs.on)return;
    if(!g_cs.driver&&(g_driverLeftMs>g_cs.startMs||(!focused&&access(kLeave,F_OK)==0))){
        g_cs.driver=true;
        plog("call screen: the driver chose another screen: left as it is (PHONE jumps still taken off)",0);
    }
    if(focused&&!g_cs.driver)g_cs.cpShown=true;
    if(g_backKeyAtMs)return;   // a BACK of ours on its way: judge after it
    // PHONE's jump over CarPlay comes off at once, as without a call (g_phoneJumpFromMs), also when the press hung up: it waited
    // until the call was over for 1 s, and iDrive's page was there for 0.9 s (mecombat's F33, discussion 268)
    if(g_cs.phoneMs&&now-g_cs.phoneMs<2500&&!g_cs.driver&&g_cs.cpShown&&(call||!g_cs.ring)&&running&&!focused&&!g_pdcActive){
        g_cs.phoneMs=0;
        csBack(e,now,"call screen: PHONE jump over CarPlay: BACK to CarPlay");
        return;
    }
    if(call){
        g_cs.noCallMs=0;
        if(g_cs.driver||!g_cs.cpShown){   // CarPlay not the call's screen: only a PHONE jump taken off again
            if(g_cs.phoneMs&&now-g_cs.phoneMs>=1200){
                g_cs.phoneMs=0;
                if(running&&!focused&&!g_pdcActive)csBack(e,now,"call screen: PHONE jump taken off (BACK)");
            }
            return;
        }
        if(running&&!focused&&!g_pdcActive){
            if(!g_cs.lostMs)g_cs.lostMs=now;
            if(now-g_cs.lostMs>=300&&now-g_cs.actMs>=1500){g_cs.actMs=now;touch(kShowRequest);plog("call screen: iDrive took the screen during the call: CarPlay back",0);}
        } else g_cs.lostMs=0;
        return;
    }
    // the call is over
    if(!g_cs.noCallMs){g_cs.noCallMs=now;return;}
    if(now-g_cs.noCallMs<1000)return;
    if(!g_cs.endMs){
        g_cs.endMs=now;g_cs.endStep=0;g_cs.lostMs=0;
        plog(g_cs.driver?"call screen: call over, the driver's screen left as it is":
             g_cs.ring?"call screen: call over, back to the screen in iDrive":
             g_cs.cpShown?"call screen: call over, CarPlay stays":"call screen: call over, iDrive stays",0);
    }
    const long long age=now-g_cs.endMs;
    if(g_cs.driver){
        if(g_cs.phoneMs&&now-g_cs.phoneMs>=1200){
            g_cs.phoneMs=0;
            if(running&&!focused&&!g_pdcActive)csBack(e,now,"call screen: PHONE jump taken off (BACK)");
        }
        if(age>=3000)g_cs.on=false;
        return;
    }
    if(g_cs.cpShown&&!g_cs.ring){   // CarPlay stays: iDrive's return when our 090 ended undone
        if(running&&!focused&&!g_pdcActive&&now-g_cs.actMs>=1500){g_cs.actMs=now;touch(kShowRequest);plog("call screen: iDrive took the screen at the call's end: CarPlay back",0);}
        if(age>=4000){g_cs.on=false;plog(focused?"call screen: done, CarPlay in front":"call screen: done",0);}
        return;
    }
    // the ring took the driver off iDrive's page: back to it
    if(g_cs.endStep==0&&age>=1200){
        g_cs.endStep=1;
        if(g_cs.phoneMs&&g_cs.phoneMs>g_cs.startMs&&now-g_cs.phoneMs<5000&&running&&!focused&&!g_pdcActive){
            g_cs.phoneMs=0;
            csBack(e,now,"call screen: hung up with PHONE: its jump page taken off (BACK)");
            return;
        }
    }
    if(g_cs.endStep==1&&now-g_cs.actMs>=1200){
        g_cs.endStep=2;
        if(running&&focused&&!g_pdcActive)csBack(e,now,"call screen: CarPlay still in front: BACK to the screen in iDrive");
        else plog("call screen: iDrive is back on its screen",0);
    }
    if(g_cs.endStep==2&&now-g_cs.actMs>=1500)g_cs.on=false;
}

static void oeDeferredTick();
static void oeSyncRowLabel(int kind);
static void oeProcessLeaveBack(Entry* e);
static void keysPoll(bool running);
static void backToOurs(bool on);

void TargetPoll::run() {
    if(!app||!e||e->stopping){active=false;return;}
    oeDeferredTick();   // deferred OE hold-state registration & text-id row label once integration finishes
    oeProcessLeaveBack(e);
    nightPoll();
    bool running=false;
    readStatus(&running);
    keysPoll(running);
    e->holdLines(running);
    if(e->behindOffMs&&now_ms()>=e->behindOffMs)e->behind(false);   // the driver's own way out (Checker), or our page has the focus again
    oeSyncRowLabel(g_phoneKind);
    {
        const bool mini=flagSet(kFlagMini);   // Display > Layout: MINI (issue #14): only there are the titles padded
        const unsigned title=mini?
            (g_phoneKind==2?kTxtPageTitleCarPlay:g_phoneKind==1?kTxtPageTitleAndroid:kTxtPageTitleAny):
            (g_phoneKind==2?kTxtTitleCarPlay:g_phoneKind==1?kTxtTitleAndroid:kTxtTitleAny);
        if(title!=e->shownTitle){
            if(!e->shownTitle&&!g_seeThrough){   // BMW's page: the lines to the right of its left side, each in its row (with an
                                                 // x of ours iDrive doesn't put them under each other any more)
                static const int lines[][2]={{kStatusLabel,0},{kStepLabel,0},{1085,1},{848,2},{987,3}};
                for(unsigned i=0;i<sizeof(lines)/sizeof(lines[0]);++i){
                    app->setProperty(lines[i][0],kPropX,*new bmw::Parcel(300));
                    app->setProperty(lines[i][0],kPropY,*new bmw::Parcel(50*lines[i][1]));
                }
            }
            bmw::TextID tt(title);app->updateModel(kTitleModel,tt);e->shownTitle=title;
        }
    }
    {   // after the parking assistant (see g_pdcFromAa): iDrive comes back into our app by itself, on the hold state
        const long long now=now_ms();
        if(pdcOverInFront(g_appOver!=0,e->holdFocused(),now-g_appMs))g_appOver=2;
        if(g_appOver!=1)backToOurs(false);
        if(running&&pdcOverInFront(g_pdcActive,e->holdFocused(),now-g_pdcOnMs)){   // our page in front
            pdcTakenOff();
            if(unlink(kHidden)==0)plog("parking assistant over: picture shown",0);
        }
        if(g_pdcBack){
            g_pdcBack=false;
            // already back on the hold page (its focus came before the parking assistant's off; with the focus after it,
            // holdFocus shows the picture): the picture again
            if(running&&e->holdFocused()){if(unlink(kHidden)==0)plog("parking assistant off: iDrive is back on our page by itself, picture shown",0);}
            else if(running){
                g_pdcReturnUntil=now+6000;
                plog("parking assistant off: waiting for iDrive to bring our page back",0);
            }
        }
        if(g_pdcReturnUntil&&(e->holdFocused()||now>g_pdcReturnUntil)){
            plog(e->holdFocused()?"parking assistant off: iDrive brought our page back":
                 "parking assistant off: iDrive did not bring our page back within 6 s",0);
            g_pdcReturnUntil=0;
        }
        if(g_pdcReturnUntil&&parkReturnWithoutFocus(e->holdVisible(),e->holdFocused(),now-(g_pdcReturnUntil-6000),g_pdcOnly)){
            g_pdcReturnUntil=0;
            touch(kShowRequest);
            plog("parking assistant off: iDrive left our page without the focus -> show request, visible",e->holdVisible()?1:0);
        }
    }
    {   // iDrive's call screens (see kCall)
        const long long now=now_ms();
        const bool up=access(kCall,F_OK)==0;
        if(up!=g_callUp){
            g_callUp=up;
            plog(up?"call: connection up":"call: connection gone",0);
            if(up){
                g_callStartMs=now;
                g_callOverAa=running&&(access(kHidden,F_OK)!=0||now-g_aaLeftMs<3000);
                if(g_callOverAa)plog("call over Android Auto: iDrive's call screens are sent back until 6 s after it",0);
                if(access(kHidden,F_OK)==0&&callCover(running,e->holdFocused())){   // its screen or popup came first
                    e->behind(false);
                    if(unlink(kHidden)==0)plog("call: iDrive's call screen came first, Android Auto's picture over it again",0);
                }
            }
            else g_callEndMs=now;
        }
        if(running&&!e->holdFocused()){if(!g_lostSinceMs)g_lostSinceMs=now;}
        else g_lostSinceMs=0;
        if(g_covering&&access(kLeave,F_OK)==0){g_driverLeftMs=now;e->check(10);}   // the driver's own key: no change of focus brings the Checker
        {   // the picture over iDrive's call screen (call_cover.hpp)
            const bool cover=access(kHidden,F_OK)!=0&&callCover(running,e->holdFocused());
            if(cover!=g_covering){
                g_covering=cover;
                if(!cover&&!e->holdFocused())touch(kHidden);   // too long, or iDrive's by the driver's choice
                plog(cover?"call: Android Auto's picture stays over iDrive's call screen":"call: the picture no longer covers iDrive (no call, too long or the driver's key)",0);
            }
            if(cover&&callKnown(callState(running,false))&&g_callTryMs!=g_lostSinceMs&&now-g_lostSinceMs>=kCallTryMs){
                g_callTryMs=g_lostSinceMs;
                touch(kShowRequest);
                plog("call: our page asked for under the picture (show request)",0);
            }
        }
        {
            char pb[8]={0};
            const int pfd=open(kPhoneBack,O_RDONLY);
            if(pfd>=0){read(pfd,pb,sizeof(pb)-1);close(pfd);}
            if(unlink(kPhoneBack)==0&&running){
                if(pb[0]=='6'){   // PHONE during the iPhone's call: see CallScreen
                    g_cs.phoneMs=now;e->showUntilMs=0;
                    plog("call screen: PHONE pressed (iDrive jumps to its Telephone menu / Bluetooth page)",0);
                }
                else if(pb[0]=='5'){g_phoneJumpFromMs=now;g_phoneCpPressMs=now;g_phoneJumpDone=false;plog("TEL / phone button, CarPlay in front: BACK after iDrive's jump",0);}
                else if(pb[0]=='3'){g_phoneBackAtMs=now+1200;plog("TEL / phone button: CarPlay's Phone app, CarPlay to the front in 1.2 s",0);}
                else{g_phoneBackAtMs=now+1200;plog("phone button, call only over CarPlay: back to CarPlay in 1.2 s",0);}
            }
        }
        if(g_phoneJumpFromMs){
            const long long age=now-g_phoneJumpFromMs;
            if(!g_phoneJumpDone&&age<=2000&&running&&!e->holdFocused()&&!g_pdcActive){
                g_phoneJumpDone=true;
                touch(kHidden);
                unlink(kLeave);
                if(now<e->showUntilMs)plog("phone button: our page lost the focus, a show request is still active (it takes the focus back), ms",(int)age);
                else{
                    g_backKeyAtMs=now;   // our page has no focus: no normal view needed
                    plog("phone button: our page lost the focus (iDrive's jump), ms after the press -> BACK to CarPlay",(int)age);
                }
                g_phoneJumpVerifyAtMs=now+1500;
            }else if(age>=3500){
                g_phoneJumpFromMs=0;
                if(e->holdFocused())plog(g_phoneJumpDone?"phone button: CarPlay back":"phone button: no jump seen, CarPlay stayed",0);
                else plog("phone button: CarPlay not back 3.5 s after the press: given up",0);
            }
        }
        if(g_phoneBackAtMs&&now>=g_phoneBackAtMs){
            g_phoneBackAtMs=0;
            if(running&&!e->holdFocused()&&!g_pdcActive){
                touch(kHidden);
                unlink(kLeave);
                touch(kShowRequest);   // no MENU first any more (2026-12-04, OnlineServices: see the parking assistant)
                plog("phone button: iDrive's page over CarPlay -> show request",0);
            }
            else plog("phone button: our page still focused, nothing to do",0);
        }
        if(g_phoneJumpVerifyAtMs&&now>=g_phoneJumpVerifyAtMs){
            g_phoneJumpVerifyAtMs=0;
            if(e->holdFocused())plog("phone button: CarPlay back after BACK",0);
            else if(running&&!g_pdcActive){   // BACK did not land on CarPlay: the show request (no MENU first since 2026-12-04)
                touch(kShowRequest);
                plog("phone button: CarPlay not back after BACK -> show request",0);
            }
        }
        callScreenStep(e,now,running);
        if(g_backKeyAtMs&&now>=g_backKeyAtMs){
            g_backKeyAtMs=0;
            int fd=open("/fs/ram3/nbt-aa-hmi-key",O_WRONLY|O_CREAT|O_TRUNC,0644);
            if(fd>=0){write(fd,"02\n",3);close(fd);}
            g_ownBackMs=now;
            plog("BACK to iDrive (nbt_knob sends it)",0);
        }
        if(g_callShowAtMs&&now>=g_callShowAtMs){g_callShowAtMs=0;touch(kShowRequest);plog("call screen: show request after the MENU",0);}
        if(g_callOverAa){
            if(g_driverLeftMs>g_callStartMs){g_callOverAa=false;g_callShowAtMs=0;plog("call screen: the driver chose iDrive",0);}
            else if(!g_callUp&&now-g_callEndMs>6000){g_callOverAa=false;plog("call screens: over",0);}
            else if(running&&!g_pdcActive&&g_lostSinceMs&&now-g_lostSinceMs>=kCallMenuAfterMs&&now-g_callShowMs>=3000){
                g_callShowMs=now;
                if(!g_covering)touch(kHidden);   // the call screen is on screen
                unlink(kLeave);
                int fd=open("/fs/ram3/nbt-aa-hmi-key",O_WRONLY|O_CREAT|O_TRUNC,0644);
                if(fd>=0){write(fd,"01\n",3);close(fd);}
                g_callShowAtMs=now+900;
                plog("call screen over Android Auto -> MENU to iDrive",0);
            }
        }
    }
    // the display / key state changed (see g_powerChangeMs): iDrive's pages over the picture the driver had
    {
    const long long now=now_ms();
    if(running&&e->holdFocused())g_lastWantMs=now;
    if(g_powerChangeMs){
        if(now-g_powerChangeMs>12000){
            g_powerChangeMs=0;
            plog(g_powerShows?"display / key state: window over, the picture brought back this many times":"display / key state: window over, nothing to do",g_powerShows);
        }else if(running&&!e->holdFocused()&&!g_pdcActive&&!g_cs.on&&g_lastWantMs>0&&g_lastWantMs>g_driverLeftMs&&
                 now-g_switchOffMenuMs>20000&&!g_keyOff&&g_keyRunning&&
                 access(kLeave,F_OK)!=0&&g_powerShows<3&&now-g_powerShowMs>=2000&&access(kShowRequest,F_OK)!=0){
            ++g_powerShows;g_powerShowMs=now;
            touch(kShowRequest);
            plog("display / key state: iDrive's page over the picture the driver had -> show request",(int)(now-g_powerChangeMs));
        }
    }
    }
    char showWhy[8]={0};
    if(access(kShowRequest,F_OK)==0&&!showTooEarly()){
        const int sfd=open(kShowRequest,O_RDONLY);
        if(sfd>=0){if(read(sfd,showWhy,sizeof(showWhy)-1)<0)showWhy[0]=0;close(sfd);}
    }
    // "Bring session to front" (open-on-connect; nbt_knob writes "session", local user 2026-12-17: no status pages, CarPlay comes to the front
    // when it is ready): while the session's stage (kStepFile) is not "ready" (the first picture), the request waits,
    // at most 15 s; the driver stays where they are meanwhile.
    // the car switched off (running 0, accessory 0): a show request, but the driver's own long BACK, waits until the key
    // is on again (local 2026-12-18: dropped until then, so "Bring session to front" for a phone that connected after
    // unlocking, before START, never brought CarPlay to the front)
    bool holdForKey=false;
    {
        static bool told=false;
        if(g_keyOff&&strncmp(showWhy,"back",4)!=0&&access(kShowRequest,F_OK)==0){
            holdForKey=true;
            if(!told){told=true;plog("show request held: the car is switched off, until the key is on",0);}
        } else told=false;
    }
    bool waitPicture=false;
    {
        static long long sessionShowSinceMs=0;
        if(!holdForKey&&!strncmp(showWhy,"session",7)&&access(kShowRequest,F_OK)==0&&!e->holdFocused()){
            char step[48]={0};
            const int fd=open(kStepFile,O_RDONLY);
            if(fd>=0){const int n=read(fd,step,sizeof(step)-1);step[n>0?n:0]=0;close(fd);}
            const bool notReady=step[0]&&strncmp(step,"ready",5)!=0;
            const long long t=now_ms();
            if(!sessionShowSinceMs){sessionShowSinceMs=t;if(notReady)plog("show request (session start): waiting for the first picture",0);}
            if(notReady&&t-sessionShowSinceMs<15000)waitPicture=true;
            else{
                plog(notReady?"show request (session start): no picture after 15 s, shown anyway":"show request (session start): picture ready after ms",
                     (int)(t-sessionShowSinceMs));
                sessionShowSinceMs=0;
            }
        }else sessionShowSinceMs=0;
    }
    cameraMenuPoll(e->holdFocused());   // before a button's request, which takes kLeave away
    if(!holdForKey&&!waitPicture&&access(kShowRequest,F_OK)==0&&!showTooEarly()&&unlink(kShowRequest)==0){
        if(!strncmp(showWhy,"call",4)){
            if(!e->holdFocused()&&!e->holdVisible()&&!g_pdcActive)g_cs.ring=true;   // not under a popup or a camera: CarPlay may be behind it
            plog("call screen: the ring brings CarPlay to the front, off iDrive's page",g_cs.ring?1:0);
        }
        // NAV (car 2026-11-18): iDrive opens its navigation ~1.3 s after the key, after the show request has already
        // brought Android Auto back, and so took the screen again; with Android Auto already on screen (NAV pressed in
        // Android Auto) it always did. For 4 s the Checker takes the focus back once more. Not during an iPhone call
        // in the CarPlay-only call mode: the call screen's state does that (CallScreen).
        if(running)e->showUntilMs=g_cs.on||!strncmp(showWhy,"redirect",8)?0:now_ms()+4000;   // redirect: see redirectJump
        unlink(kLeave);                    // an iDrive key from before this request (written also while hidden)
        const bool backAsk=!strncmp(showWhy,"back",4);   // the driver's own way in
        if(buttonEndsCamera(g_pdcActive,g_sideOnly,showWhy))pdcTakenOff("side view or night vision: a button asks for our page, taken as over, gear");
        if(!running&&!backAsk)plog("show request ignored: Android Auto not running",0);
        else if(e->holdFocused()){
            if(!g_pdcActive&&unlink(kHidden)==0)plog("show request: page still focused, picture shown again",0);
            else plog("show request: already on screen",0);
        }
        else{
            e->showAnyway=!running;
            e->showHold(running?"show request":"show request from the driver (long BACK), no session: the status page");
        }
    }

    if(e->showRetryAtMs&&now_ms()>=e->showRetryAtMs){
        e->showRetryAtMs=0;
        const bool anyway=e->showAnyway;
        e->showAnyway=false;
        // the driver left Android Auto with an iDrive key in between (car 2026-11-18: RADIO right after NAV was pulled
        // back): no retry, no follow-up
        if(access(kLeave,F_OK)==0){e->showUntilMs=0;plog("show request retry dropped: Android Auto left",0);}
        else if((running||anyway)&&!e->holdFocused())
            e->showHold("show request not taken -> action event once more",false);
    }
    app->post(this,250);   // 250 ms: show requests (NAV key, parking assistant) take effect quickly
}
void KeyWatch::start() { if(!pending&&e&&e->app&&!e->stopping){pending=true;e->app->post(this,100);} }
static char leaveKey() {   // the first letter of the key in kLeave; 0: none, or MENU and BACK, which nbt_knob sends again
    char key=0;
    const int fd=open(kLeave,O_RDONLY);
    if(fd>=0){if(read(fd,&key,1)<1)key=0;close(fd);}
    return key;
}
static void stillInFront(Entry* e) {   // our page stayed after the key: shown as at any focus
    unlink(kLeave);if(!g_pdcActive)unlink(kHidden);      // both from the press (nbt_knob)
    e->behind(false);
    touch(kRequest);
    readStatus(&e->running);
    e->holdLines(e->running);
    e->holdView("our page is still in front after a key, shown again");
    e->startPolling(50);
    e->keyWatch.start();
}
void KeyWatch::run() {
    pending=false;
    if(!e||e->stopping||!e->app||(!e->holdFocused()&&!e->arriving))return;
    oeProcessLeaveBack(e);
    // iDrive has no page for NAV and TEL with the ignition off: ours stayed in front with its picture hidden, a blank page
    // (TomasTomce, discussion 600). Its navigation takes 1.3 s to come; OPTION's panel stands over our page
    static int stayed=0;
    const char key=e->holdFocused()&&!g_pdcActive&&access(kHidden,F_OK)==0?leaveKey():0;
    stayed=key&&key!='O'?stayed+1:0;
    if(stayed==30)stillInFront(e);
    if(e->holdFocused()&&unlink(kTuiKey)==0&&e->fullScreen()){   // a normal page: iDrive had the key itself
        static bmw::Parcel* off=new bmw::Parcel(false);
        e->app->setProperty(kHoldState,kTuiFullscreenProperty,*off);
        touch(kRekey);
        plog("TerminalUI: MENU or a long BACK, normal view, nbt_knob sends the key again",0);
    }
    if(e->arriving&&access(kBackHeld,F_OK)!=0&&--e->arriving==0)e->holdLines(e->running);
    start();
}

void Checker::run() {
    pending=false;
    if(e&&!e->stopping&&e->app&&g_passSkipped&&e->holdFocused()){
        if(now_ms()-g_passMs<600){e->check(600);return;}     // still on the way
        g_passSkipped=false;
        stillInFront(e);
        return;
    }
    g_passSkipped=false;
    if(!e||e->stopping||!e->app||e->holdFocused())return;    // BACK only climbed one hold level: nothing to do
    readStatus(&e->running);
    const char key=leaveKey();
    if(unlink(kLeave)==0){
        plog("check: leave key");
        g_driverLeftMs=now_ms();touch(kHidden);
        if(key!='O')e->behindOffMs=now_ms()+1000;   // iDrive's page is drawn by then; OPTION's panel stands over ours
        e->showUntilMs=0;e->showRetryAtMs=0;
        return;
    }
    if(e->running&&now_ms()<e->showUntilMs){
        const long long wait=1000-(now_ms()-e->lastHoldMs);       // hold() sends at most one event per second
        if(wait>0){e->check((unsigned)wait+50);plog("check: focus taken after a show request, hold in ms",(int)wait);return;}
        e->showUntilMs=0;
        e->showHold("check: focus taken after a show request (NAV: iDrive navigation) -> hold");
        return;
    }
    if(callCover(e->running,false)){   // iDrive's call screen: the picture stays over it (TargetPoll brings our page back)
        g_covering=true;
        plog("check: iDrive's call screen, Android Auto's picture stays");
        return;
    }
    plog("check: page left");
    touch(kHidden);                                        // the page was left: hide the picture
}
void RedirectCheck::go(unsigned delay) { if(!pending&&e&&e->app&&!e->stopping){pending=true;e->app->post(this,delay);} }
void RedirectCheck::run() {
    pending=false;
    if(!e||e->stopping||!e->app)return;
    if(e->holdFocused()){plog("redirect: our page back after BACK",0);return;}
    if(access(kLeave,F_OK)==0){plog("redirect: the driver chose iDrive meanwhile",0);return;}
    e->showHold("redirect: our page not back 1 s after BACK -> action event",false);
}
void Verifier::run() {
    pending=false;
    if(!e||e->stopping||!e->app||e->holdFocused())return;
    bool running=false;
    readStatus(&running);
    if(callCover(running,false)){plog("verify: our page not back yet, the picture stays over iDrive's call screen");return;}
    plog("verify: no hold state focused -> hide");
    touch(kHidden);
}
void BackTo::run() {
    if(!app)return;
    if(checking){
        checking=false;
        plog(name,e&&(e->menuMask&bit)?1:0);
        return;
    }
    int fd=open("/fs/ram3/nbt-aa-hmi-key",O_WRONLY|O_CREAT|O_TRUNC,0644);
    if(fd>=0){if(write(fd,"02\n",3)!=3){}close(fd);}
    checking=true;
    app->post(this,1200);
}

// --- "Restart system" (moved from the NbtReboot plugin, 2026-11-12) ---------------------------------------------------
// Page 33 asks ("Reboot head unit now?", grey as page 44's question), Yes leads to the inert page 34, No back to page 42. When page 34 gets the focus,
// nbt_reset from the package sends UDS 11 01 (hardReset) to the head unit's own diagnostic server (127.0.0.1:6801,
// src/idrive/reboot/hsfz.h; through the car's gateway until 2026-12-07), the same request as Tool32's
// STEUERGERAETE_RESET (car 2026-11-12, through the gateway: accepted, the head unit rebooted). No HMI process is touched.
// Guards (the HMI may restore the last page after a reboot, which must never restart the head unit again):
//   - nothing within the first 30 s after boot (kept here: a mistake would be a reboot loop)
//   - only when page 33 got the focus less than 2 minutes before (the driver opened it and pushed the button)
//   - at most one start per 30 s (lifted again when the attempt failed)
// Page 34 says why nothing happens: a guard's reason, or nbt_reset's result. nbt_reset runs through /bin/sh, which
// writes its exit code to /fs/ram3/nbt-reboot.rc; a Runnable on the HMI thread polls that file every 500 ms for 20 s.
// nbt_reset's output: /fs/ram3/nbt-reboot.log.
const unsigned kSysAskState=33, kSysGoState=34, kSysModel=85;
enum { kTxtSysRestarting=24, kTxtSysTooEarly=25, kTxtSysRunning=26, kTxtSysOpenAgain=27, kTxtSysNoGateway=28,
       kTxtSysRefused=29, kTxtSysNoAnswer=30, kTxtSysUninstallFailed=302 };
const char* const kSysRc="/fs/ram3/nbt-reboot.rc";
const char* const kSysLog="/fs/ram3/nbt-reboot.log";
const long kSysBootGuard=30, kSysAskWindow=120, kSysRepeatGuard=30;
long g_sysAsk=-100000, g_sysLastRun=-100000;
bmw::PluginApp* g_sysApp=0;
void sysShow(unsigned text) { if(g_sysApp){bmw::TextID tx(text);g_sysApp->updateModel(kSysModel,tx);} }

// a program of the slot through /bin/sh, its exit code into rc; stdout and stderr appended to log. The HMI's own
// environment: its LD_LIBRARY_PATH finds libsocket.so.3 (car 2026-11-12: with PATH only, the loader failed with
// "Could not load library libsocket.so.3")
bool runSlotProgram(const char* name,const char* args,const char* log,const char* rc) {
    int out=open(log,O_WRONLY|O_CREAT|O_APPEND,0644);
    int nul=open("/dev/null",O_RDWR);
    if(nul<0){if(out>=0)close(out);return false;}
    int fdmap[3]={nul,out>=0?out:nul,out>=0?out:nul};
    struct inheritance inh;
    memset(&inh,0,sizeof(inh));
    inh.flags=SPAWN_SETGROUP|SPAWN_SETSIGDEF|SPAWN_SETSIGMASK|SPAWN_NOZOMBIE;
    inh.pgroup=SPAWN_NEWPGROUP;
    sigfillset(&inh.sigdefault);
    sigemptyset(&inh.sigmask);
    char tool[160];slotPath(name,tool,sizeof(tool));   // the slot's own (2026-12-06)
    char cmd[320];
    snprintf(cmd,sizeof(cmd),"%s %s; echo $? > %s",tool,args,rc);
    char* argv[]={(char*)"/bin/sh",(char*)"-c",cmd,0};
    bool ok=spawn("/bin/sh",3,fdmap,&inh,argv,environ)>=0;
    close(nul);
    if(out>=0)close(out);
    return ok;
}
// CarPlay's pairing keys (src/carplay/nbt_keygen.c): a missing one is made in the background, 11 s for both on the car.
// nbt_carplay waits for it when an iPhone comes sooner
void keysStart() {
    char dir[160],tool[160];pkgPath("carplay",dir,sizeof(dir));slotPath("nbt_keygen",tool,sizeof(tool));
    if((keygen_have(dir,KEYGEN_ROOT)&&keygen_have(dir,KEYGEN_HOST))||access(tool,X_OK)!=0)return;
    plog("pairing keys missing: nbt_keygen started",runSlotProgram("nbt_keygen","","/fs/ram3/nbt-keygen.log","/dev/null")?1:0);
}
bool sysRunReset() { return runSlotProgram("nbt_reset","",kSysLog,kSysRc); }
// Queue an uninstall for the boot service (src/srm/aa_service.h); written before nbt_reset, so the next start
// removes the plugin, SRM support and this request before the plugin is loaded.
bool queueUninstallRequest() {
    const char* const dir="/var/opt/hmi/data/rw/NbtAndroidAutoUpdate";
    const char* const path="/var/opt/hmi/data/rw/NbtAndroidAutoUpdate/request";
    char tmp[160];
    (void)mkdir("/var/opt/hmi/data/rw",0755);
    (void)mkdir(dir,0755);
    snprintf(tmp,sizeof(tmp),"%s.tmp",path);
    const int fd=open(tmp,O_WRONLY|O_CREAT|O_TRUNC,0644);
    if(fd<0)return false;
    const bool written=write(fd,"uninstall\n",10)==10;
    const bool synced=written&&fsync(fd)==0;
    close(fd);
    if(synced&&rename(tmp,path)==0)return true;
    unlink(tmp);
    return false;
}

// HMI thread: waits for nbt_reset's exit code and shows the result on page 34
class SysPoll : public bmw::Runnable {
public:
    long started; bool active;
    SysPoll():started(0),active(false) {}
    void start() { started=mono_s(); if(!active&&g_sysApp){active=true;g_sysApp->post(this,500);} }
    void run() {
        active=false;
        if(!g_sysApp)return;
        int fd=open(kSysRc,O_RDONLY);
        if(fd<0){
            if(mono_s()-started<20){active=true;g_sysApp->post(this,500);return;}
            plog("system restart: no result from nbt_reset within 20 s",0);
            sysShow(kTxtSysNoAnswer);g_sysLastRun=-100000;
            return;
        }
        char buf[8]; ssize_t n=read(fd,buf,sizeof(buf)-1); close(fd);
        int rc=n>0&&buf[0]>='0'&&buf[0]<='9'?buf[0]-'0':-1;
        if(rc==0){plog("system restart: reset accepted",0);return;}     // the head unit restarts: "Rebooting ..." stays
        plog("system restart failed, nbt_reset exit",rc);
        sysShow(rc==2?kTxtSysRefused:rc==3?kTxtSysNoAnswer:kTxtSysNoGateway);
        g_sysLastRun=-100000;                                          // failed: a new attempt is allowed at once
    }
};
SysPoll g_sysPoll;

// Update from USB (pages 83, 84): runs nbt_usb_update --check on focus and --install on Yes, polling
// /fs/ram3/nbt-usb-update.status every 500 ms for live progress and calling nbt_reset when install succeeds.
const char* const kUsbStatus="/fs/ram3/nbt-usb-update.status";
const char* const kUsbRc="/fs/ram3/nbt-usb-update.rc";
const char* const kUsbLog="/fs/ram3/nbt-usb-update.log";

class UsbPoll : public bmw::Runnable {
public:
    bool active, installing;
    long started;
    char shown1[128], shown2[128];
    UsbPoll():active(false),installing(false),started(0) { shown1[0]=0; shown2[0]=0; }
    void setBtn(bool en) {
        if(!g_sysApp)return;
        static bmw::Parcel* yes=new bmw::Parcel(true);
        static bmw::Parcel* no=new bmw::Parcel(false);
        g_sysApp->setProperty(kUsbButton,kPropEnabled,en?*yes:*no);
    }
    void showLines(const char* l1,const char* l2) {
        if(!g_sysApp)return;
        if(strcmp(shown1,l1)!=0){snprintf(shown1,sizeof(shown1),"%s",l1);g_sysApp->updateModel(kUsbModel1,shown1);}
        if(strcmp(shown2,l2)!=0){snprintf(shown2,sizeof(shown2),"%s",l2);g_sysApp->updateModel(kUsbModel2,shown2);}
    }
    void readStatus() {
        FILE* f=fopen(kUsbStatus,"r");
        if(!f)return;
        char b1[128]="", b2[128]="";
        if(fgets(b1,sizeof(b1),f)){size_t n=strlen(b1);while(n&&(b1[n-1]=='\n'||b1[n-1]=='\r'))b1[--n]=0;}
        if(fgets(b2,sizeof(b2),f)){size_t n=strlen(b2);while(n&&(b2[n-1]=='\n'||b2[n-1]=='\r'))b2[--n]=0;}
        fclose(f);
        showLines(b1,b2);
    }
    void start(bool isInstall) {
        installing=isInstall; started=mono_s();
        unlink(kUsbRc);
        setBtn(false);
        showLines(isInstall?"Installing update from USB...":"Checking USB stick...",isInstall?"Verifying SHA-256...":"");
        if(!runSlotProgram("nbt_usb_update",isInstall?"--install":"--check",kUsbLog,kUsbRc)){
            installing=false;
            showLines("USB update unavailable","nbt_usb_update not found in slot");
            return;
        }
        if(!active&&g_sysApp){active=true;g_sysApp->post(this,400);}
    }
    void run() {
        active=false;
        if(!g_sysApp)return;
        readStatus();
        int fd=open(kUsbRc,O_RDONLY);
        if(fd<0){
            if(mono_s()-started<(installing?180:15)){active=true;g_sysApp->post(this,500);return;}
            installing=false;
            showLines("USB update timed out","Try again");
            return;
        }
        char buf[8]; ssize_t n=read(fd,buf,sizeof(buf)-1); close(fd);
        int rc=(n>0&&buf[0]>='0'&&buf[0]<='9')?(buf[0]-'0'):-1;
        readStatus();
        if(!installing){
            setBtn(rc==0);
            plog("usb-update check rc",rc);
            return;
        }
        installing=false;
        plog("usb-update install rc",rc);
        if(rc==0){
            unlink(kSysRc);
            if(!sysRunReset())showLines("Update installed!","Reboot head unit manually to apply");
        }
    }
};
UsbPoll g_usbPoll;

bool usbFocus(void* self,const bmw::Parcel& p) {
    bool focused=false; p.readBool(focused);
    Entry* e=static_cast<Entry*>(self);
    if(focused){
        e->menuMask|=16384;
        if(!g_usbPoll.installing)g_usbPoll.start(false);
    }else{
        e->menuMask&=~16384;
    }
    return true;
}
bool usbYes(void* self,const bmw::Parcel&) {
    Entry* e=static_cast<Entry*>(self);
    e->backUsb.go(300);
    if(!g_usbPoll.installing)g_usbPoll.start(true);
    return true;
}
bool usbNo(void* self,const bmw::Parcel&) {
    Entry* e=static_cast<Entry*>(self);
    e->backUsb.go(300);
    return true;
}

int g_sysHandlerObject=0;   // a null delegate object makes the HMI skip the handler (car 2026-11-12)
bool sysAskFocus(void*,const bmw::Parcel& p) {
    bool focused=false;p.readBool(focused);
    if(focused){g_sysAsk=mono_s();g_pendingSlot=0;g_pendingUninstall=false;plog("system restart page focus",1);}
    return true;
}
bool slotAskFocus(void*,const bmw::Parcel& p) {
    bool focused=false;p.readBool(focused);
    if(focused){g_sysAsk=mono_s();g_pendingSlot=g_aboutSlot;g_pendingUninstall=false;plog("reboot and use a slot: page focus, slot",g_aboutSlot);}
    return true;
}
bool uninstallAskFocus(void*,const bmw::Parcel& p) {
    bool focused=false;p.readBool(focused);
    if(focused){g_sysAsk=mono_s();g_pendingSlot=0;g_pendingUninstall=true;plog("uninstall page focus",1);}
    return true;
}
bool sysGoFocus(void*,const bmw::Parcel& p) {
    bool focused=false;p.readBool(focused);
    if(!focused)return true;
    const long t=mono_s();
    if(t<kSysBootGuard){plog("system restart ignored: less than 30 s after boot",0);sysShow(kTxtSysTooEarly);return true;}
    if(t-g_sysAsk>kSysAskWindow){plog("system restart ignored: page 33 not opened just before",0);sysShow(kTxtSysOpenAgain);return true;}
    if(t-g_sysLastRun<kSysRepeatGuard){plog("system restart ignored: already started",0);sysShow(kTxtSysRunning);return true;}
    g_sysLastRun=t;
    if(g_pendingUninstall){
        g_pendingUninstall=false;
        if(!queueUninstallRequest()){
            plog("uninstall: could not queue the request",0);
            sysShow(kTxtSysUninstallFailed);
            g_sysLastRun=-100000;
            return true;
        }
        plog("uninstall queued for the next start",0);
    }
    if(g_pendingSlot){   // "Reboot and use slot B / A": from this reboot on (2026-12-06)
        slotChoose(g_pendingSlot);
        plog("reboot: slot chosen, its mark cleared",g_pendingSlot);
        g_pendingSlot=0;
    }
    plog("system restart requested, running nbt_reset",0);
    sysShow(kTxtSysRestarting);
    unlink(kSysRc);
    if(!sysRunReset()){plog("system restart: could not start nbt_reset",0);sysShow(kTxtSysNoGateway);g_sysLastRun=-100000;return true;}
    g_sysPoll.start();
    return true;
}

Entry entry;
bool created=false;
static pthread_mutex_t g_createMu=PTHREAD_MUTEX_INITIALIZER;
static volatile int g_creating=0;
static volatile int g_srmAttaching=0;

// --- Online Entertainment (OE) service takeover -----------------------------------------------------------------------
// Takes over BMW's Online Entertainment row in Multimedia (command id 4; audio sources f3 / OE_1 and f6 / OE_2) so it
// becomes "CarPlay / Android Auto" (translated via text id kTxtTitleAny = 1), opens our hold state (remote id 13, global
// HmiId resolved dynamically from CRemoteApplicationIds), keeps native command id 4 so updateSelectionMark ticks it when
// f3 or f6 is active, and handles MEDIA / PDC return via our replaced CMultimediaOEService::requestBestState and
// CHmiApplicationManager::activateMacroApplication. When Audio source = F6 is selected, also registers OE_2 (F6) with
// CHmiBestStateService via CBestStateProviderAbstract::registerForAudioSource (slot 9). Works identically whether OE is
// provisioned or not. No BMW binary is modified on disk; only vtable pointers in writable heap objects are swapped to
// replacement vtables in our .data section. All addresses and offsets are resolved at runtime by name strings and
// Itanium C++ ABI RTTI (no hardcoded build addresses).
static sigjmp_buf g_oeJump;
static void oeSegvGuard(int) { siglongjmp(g_oeJump,1); }
static pthread_mutex_t g_oeMu=PTHREAD_MUTEX_INITIALIZER;

struct OeMap { unsigned long long start,end; int x,w; };
// One procfs list for the three scans (they all run under g_oeMu), not a static 96 KB in each: 192 KB less of
// HmiMain3D's RAM for good. Not mapped per call: the scans read every mapping in the list, and one freed after the
// list was taken would fault. got is the process's whole count, which can be more than the list holds: only the
// entries filled are read.
static int oeMaps(OeMap* out,int omax){
    static procfs_mapinfo info[2048];
    int as=open("/proc/self/as",O_RDONLY); if(as<0)return 0;
    int total=0; if(devctl(as,DCMD_PROC_MAPINFO,NULL,0,&total)!=EOK||total<=0){close(as);return 0;}
    if(total>2048)total=2048; int got=0;
    if(devctl(as,DCMD_PROC_MAPINFO,info,total*sizeof(info[0]),&got)!=EOK){close(as);return 0;}
    close(as);
    if(got>total)got=total;
    int n=0;
    for(int i=0;i<got&&n<omax;++i){
        if(info[i].vaddr>=0xc0000000ULL)continue;
        if(!(info[i].flags&PROT_READ))continue;
        out[n].start=info[i].vaddr; out[n].end=info[i].vaddr+info[i].size;
        out[n].x=(info[i].flags&PROT_EXEC)?1:0; out[n].w=(info[i].flags&PROT_WRITE)?1:0; ++n;
    }
    return n;
}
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
    // Scan HmiMain3D's own image (< 0x10000000) first, checking the tail (.rodata) of large segments before .text;
    // fall back to remaining non-writable maps if not found.
    for(int pass=0;pass<2;++pass){
        for(int i=0;i<n;++i){
            if(m[i].w)continue;   // name/assert/RTTI strings live in read-only image segments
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
// find the first `68 <imm>` (push imm32) in executable maps; returns the push instruction address or 0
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
// find `68 <imm>` (push imm32) in executable maps; walk back to the nearest 55 89 e5; returns the function entry or 0
static unsigned long oeFuncByPushRef(const OeMap* m,int n,unsigned long imm){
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
                if(*(const unsigned int*)(hit+1)==want){
                    for(int b=0;b<0x600&&hit-b>=s;++b)
                        if(hit[-b]==0x55&&hit[-b+1]==0x89&&hit[-b+2]==0xe5) return (unsigned long)(hit-b);
                }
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
// RTTI: mangled name string -> type_info (+4 == nameAddr) -> primary vtable (-4 == typeInfo, -8 == 0)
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
// Walk Itanium C++ ABI __si_class_type_info / __vmi_class_type_info base tree for base class `want`.
static long oeBaseOffset(const OeMap* m,int n,unsigned long ti,const char* want,long off,int depth,
                         long parentEnd,long* end){
    const char* nm=oeTiName(m,n,ti);
    if(!nm||depth>8)return -1;
    if(strcmp(nm,want)==0){ if(end)*end=parentEnd; return off; }
    const unsigned flags=*(unsigned int*)(ti+8),cnt=*(unsigned int*)(ti+12);
    if(flags<16&&cnt>0&&cnt<16&&oeInMaps(m,n,ti+16+8*cnt-1,0)){
        int ok=1;
        for(unsigned k=0;k<cnt&&ok;++k) if(!oeTiName(m,n,*(unsigned int*)(ti+16+8*k)))ok=0;
        if(ok){
            for(unsigned k=0;k<cnt;++k){
                const long of=*(long*)(ti+20+8*k);
                if(of&1)continue;   // virtual base
                long kEnd=parentEnd;
                for(unsigned j=k+1;j<cnt;++j){ const long oj=*(long*)(ti+20+8*j); if(!(oj&1)){kEnd=off+(oj>>8);break;} }
                const long r=oeBaseOffset(m,n,*(unsigned int*)(ti+16+8*k),want,off+(of>>8),depth+1,kEnd,end);
                if(r>=0)return r;
            }
            return -1;
        }
    }
    const unsigned long b=*(unsigned int*)(ti+8);
    return oeTiName(m,n,b)?oeBaseOffset(m,n,b,want,off,depth+1,parentEnd,end):-1;
}
// Extract the first %d pushed before a unique OTF trace format string "[CMultimediaActivitySelection::%s] ...(%d..."
static int oeCmdIdByTrace(const OeMap* m,int n,const char* fmt,int* sites){
    *sites=0;
    const unsigned long s=oeFindStr(m,n,fmt); if(!s)return -1;
    const unsigned int want=(unsigned int)s;
    int id=-1;
    for(int pass=0;pass<2&&*sites==0;++pass){
        for(int i=0;i<n;++i){
            if(!m[i].x)continue;
            const int mainImg=(m[i].start<0x10000000ULL);
            if((pass==0)!=mainImg)continue;
            const unsigned char* b=(const unsigned char*)(unsigned long)m[i].start;
            const unsigned char* e=(const unsigned char*)(unsigned long)m[i].end;
            const unsigned char* p=b+10;
            while(p+5<=e){
                const unsigned char* hit=(const unsigned char*)memchr(p,0x68,(size_t)(e-5-p+1));
                if(!hit)break;
                if(*(const unsigned int*)(hit+1)==want){
                    ++*sites; id=-1;
                    if(hit[-5]==0x68){
                        if(hit[-7]==0x6a)id=(signed char)hit[-6];
                        else if(hit[-10]==0x68)id=(int)(hit[-9]|(hit[-8]<<8)|(hit[-7]<<16)|((unsigned)hit[-6]<<24));
                    }
                }
                p=hit+1;
            }
        }
    }
    return *sites==1?id:-1;
}
// Fallback for older HmiMain3D (e.g. NBT_B13185A) whose OE provisioning traces omit "-> addMainTableState(%d, ...)":
// decode the command id from the `push imm8; lea eax,[ebx+selBase]; push eax; call ...` sequence right after the trace.
static int oeCmdIdByShortTrace(const OeMap* m,int n,const char* fmt,unsigned long add,long selBase,bool wantAdd){
    if(!add||selBase<0)return -1;
    const unsigned long s=oeFindStr(m,n,fmt); if(!s)return -1;
    const unsigned long site=oeFindPushSite(m,n,s); if(!site)return -1;
    static const size_t kScan=110;
    if(!oeInMaps(m,n,site,1)||!oeInMaps(m,n,site+5+kScan-1,1))return -1;
    return oeDecodeShortTraceCmdId((const unsigned char*)(site+5),kScan,site+5,add,selBase,wantAdd);
}
static unsigned long oeFindCode(const OeMap* m,int n,const unsigned char* pat,size_t L){
    for(int i=0;i<n;++i){
        if(!m[i].x||m[i].start>=0x10000000ULL)continue;
        const unsigned char* hit=oeFindBytes((const unsigned char*)(unsigned long)m[i].start,
                                             (const unsigned char*)(unsigned long)m[i].end,pat,L);
        if(hit)return (unsigned long)hit;
    }
    return 0;
}
// Resolve the Multimedia source list's StateId (0x269) two independent ways and use it only when both agree:
//  (1) CMultimediaActivitySelection's getters right after its `getName()` returning "CMultimediaActivitySelection";
//  (2) CMultimediaMainController::getEntryState's comparison against lastState right after its trace.
// Note: in .rodata the plain "CMultimediaActivitySelection\0" string can sit directly after a pointer (not a NUL byte),
// so we test every read-only occurrence against `oeFindCode(getName)` rather than requiring hit[-1] == 0.
static int oeResolveSelectionStateId(const OeMap* m,int n){
    int viaGetters=-1,viaEntry=-1;
    static const char kSelName[]="CMultimediaActivitySelection";
    for(int i=0;i<n&&viaGetters<0;++i){
        if(m[i].w||m[i].start>=0x10000000ULL)continue;
        const unsigned char* p=(const unsigned char*)(unsigned long)m[i].start;
        const unsigned char* const e=(const unsigned char*)(unsigned long)m[i].end;
        while(p<e&&viaGetters<0){
            const unsigned char* hit=oeFindBytes(p,e,(const unsigned char*)kSelName,sizeof kSelName);
            if(!hit)break;
            const unsigned long name=(unsigned long)hit;
            const unsigned char getName[10]={0x55,0x89,0xe5,0xb8,(unsigned char)name,(unsigned char)(name>>8),
                                             (unsigned char)(name>>16),(unsigned char)(name>>24),0x5d,0xc3};
            const unsigned long f=oeFindCode(m,n,getName,sizeof getName);
            if(f&&oeInMaps(m,n,f+10+57,1))
                viaGetters=oeDecodeSelGettersStateId((const unsigned char*)(f+10),58);
            p=hit+1;
        }
    }
    const unsigned long tr=oeFindStr(m,n,"[CMultimediaMainController::%s] last state is [StateId] %d");
    const unsigned long site=tr?oeFindPushSite(m,n,tr):0;
    if(site&&oeInMaps(m,n,site+5+70,1))
        viaEntry=oeDecodeEntryStateId((const unsigned char*)(site+5),71,viaGetters);
    char msg[160];
    snprintf(msg,sizeof msg,"oe resolve: Multimedia list [StateId] via getters 0x%x, via getEntryState 0x%x",viaGetters,viaEntry);
    plog(msg,0);
    return (viaGetters>0&&viaGetters==viaEntry)?viaGetters:-1;
}
static unsigned long oeClassTi(const OeMap* m,int n,unsigned long x){
    if(!oeInMaps(m,n,x,0)||!oeInMaps(m,n,x+3,0))return 0;
    const unsigned long vt=*(volatile unsigned int*)x;
    if(!oeInRodata(m,n,vt)||!oeInRodata(m,n,vt-4))return 0;
    const unsigned long ti=*(unsigned int*)(vt-4);
    return oeTiName(m,n,ti)?ti:0;
}
// Decode an x86 GCC non-virtual this-adjustment thunk (`addl $imm, 4(%esp)` + jmp/fallthrough) to its target function.
static unsigned long oeThunkTarget(const OeMap* m,int n,unsigned long thk){
    if(!oeInMaps(m,n,thk,1)||!oeInMaps(m,n,thk+15,1))return 0;
    const unsigned char* p=(const unsigned char*)thk;
    if(p[0]==0x81&&p[1]==0x44&&p[2]==0x24&&p[3]==0x04) p+=8;      // addl $imm32, 4(%esp)
    else if(p[0]==0x83&&p[1]==0x44&&p[2]==0x24&&p[3]==0x04) p+=5; // addl $imm8, 4(%esp)
    else return 0;
    if(p[0]==0xeb) p+=2+(signed char)p[1];                        // jmp rel8
    else if(p[0]==0xe9) p+=5+*(const int*)(p+1);                  // jmp rel32
    else while(p[0]==0x90) ++p;                                   // nop padding before fallthrough
    const unsigned long tgt=(unsigned long)p;
    return (oeInMaps(m,n,tgt,1)&&oeInMaps(m,n,tgt+2,1)&&oeIsFunc(tgt))?tgt:0;
}
// Copy a vtable plus its 2-dword Itanium header (offset_to_top, type_info*) into `dst`; returns slot count.
static int oeCopyVtable(const OeMap* m,int n,unsigned long origVt,unsigned long* dst,int maxSlots){
    if(!oeInRodata(m,n,origVt-8)||!oeInRodata(m,n,origVt))return 0;
    dst[0]=*(unsigned int*)(origVt-8);
    dst[1]=*(unsigned int*)(origVt-4);
    int cnt=0;
    for(;cnt<maxSlots;++cnt){
        if(!oeInRodata(m,n,origVt+4*(unsigned long)cnt+3))break;
        const unsigned long f=*(unsigned int*)(origVt+4*(unsigned long)cnt);
        if(!oeInMaps(m,n,f,1))break;
        dst[2+cnt]=f;
    }
    return cnt;
}
static int oeFindSlot(const unsigned long* vtSlots,int cnt,unsigned long target,int fallback){
    if(target){
        for(int i=0;i<cnt;++i) if(vtSlots[i]==target)return i;
    }
    return (fallback>=0&&fallback<cnt)?fallback:-1;
}

// Resolved build-independent symbols, RTTI offsets, live heap objects, and replacement vtables
static unsigned long g_oeSelVt=0,g_oeSelTi=0;
static unsigned long g_oeSvcVt=0,g_oeSvcTi=0;
static unsigned long g_oeDescVt=0,g_oeDescTi=0;
static unsigned long g_oeAppMgrVt=0;
static unsigned long g_oeAdd=0,g_oeRowVis=0,g_oeRowVisCmd=0,g_oeSetVal=0;
static long g_oeSelBase=-1,g_oeSelEnd=-1,g_oeSelProvOff=-1,g_oeSelConnOff=-1,g_oeSelCtxOff=-1;
static long g_oeSvcBspOff=-1,g_oeSvcProvOff=-1,g_oeSvcCtxOff=-1;
static long g_oeRemIdsOff=152,g_oeStateMapOff=128;
static int g_oeMacroApps[3]={10,11,12};
static int g_oeCmdId=-1;
static int g_oeSelStateId=-1;   // Multimedia source list's StateId (oeResolveSelectionStateId), -1: unknown -> BACK

static unsigned long g_oeSelObj=0,g_oeSvcObj=0,g_oeModelQ=0,g_oeAppMgrObj=0;
static unsigned long g_oeHoldHmiId=0;       // global HmiId for our hold state 13 (e.g., 70001)
static unsigned long g_oeTitleHandles[3]={0,0,0}; // SHmiResourceHandle for Any(1), Android(58), Apple CarPlay(57)
static bool g_oeHooked=false;
static bool g_oeAppMgrHooked=false;
static bool g_oeRegistered=false;
static int g_oeAppliedTitleKind=-1;         // -1 = not yet applied; 0 = Any, 1 = Android Auto, 2 = Apple CarPlay
static bool g_oeGiveUp=false;
static int g_oeRetries=0;
static long long g_oeNextTryMs=0;
static volatile int g_oeLeaveBack=0;
static long long g_oeLeaveBackAtMs=0;
static long long g_oeSrcChangeMs=0;   // last onAudioSourceConnected/Disconnected on tHMI_Main (guards oeHookRequestBestState)
static int g_oeAudioCmdSlot=-1;
static unsigned long g_oeGetAudioCmdFn=0;
static unsigned long g_oeGetAudioDevFn=0,g_oeGetActiveSrcFn=0,g_oeIsMmSrcFn=0;
static int g_oeAudioF6=-1;                  // -1 = unchecked, 0 = F3, 1 = F6 (decided once per HMI start)
static bool g_oeF6Registered=false;         // true once OE_2 (F6) was registered with CHmiBestStateService

// Replacement vtables in writable .data (each starts with [0]=offset_to_top, [1]=type_info*, [2..]=slots)
static unsigned long g_oeSvcVtNew[2+64];
static unsigned long g_oeSvcBspVtNew[2+32];
static unsigned long g_oeSvcProvVtNew[2+16];
static unsigned long g_oeSelVtNew[2+128];
static unsigned long g_oeSelProvVtNew[2+16];
static unsigned long g_oeSelConnVtNew[2+8];
static unsigned long g_oeAppMgrVtNew[2+16];
static unsigned long g_oeSvcVtOrig=0,g_oeSvcBspVtOrig=0,g_oeSvcProvVtOrig=0;
static unsigned long g_oeSelVtOrig=0,g_oeSelProvVtOrig=0,g_oeSelConnVtOrig=0,g_oeAppMgrVtOrig=0;
static unsigned long g_oeOrigGetBestState=0;
static unsigned long g_oeOrigGetBestStateImpl=0;
static unsigned long g_oeOrigOnConn0=0,g_oeOrigOnConn1=0;
static unsigned long g_oeOrigGetActiveApp=0;
static unsigned long g_oeOrigActivateMacroApp=0;

static int oeIsTableModel(const OeMap* m,int n,unsigned long x){
    if(!oeClassTi(m,n,x))return 0;
    for(unsigned long a=*(volatile unsigned int*)x;oeInRodata(m,n,a)&&oeInRodata(m,n,a+3);a+=4){
        const unsigned long f=*(unsigned int*)a;
        if(f==g_oeRowVis)return 1;
        if(!oeInMaps(m,n,f,1))return 0;
    }
    return 0;
}
static unsigned long oeModelIn(const OeMap* m,int n,unsigned long x,int words,long* at){
    unsigned long model=0; int hits=0;
    for(int i=0;i<words;++i){
        if(!oeInMaps(m,n,x+4*(unsigned long)i,0)||!oeInMaps(m,n,x+4*(unsigned long)i+3,0))break;
        const unsigned long y=*(volatile unsigned int*)(x+4*(unsigned long)i);
        if(y&&y!=model&&oeIsTableModel(m,n,y)){ model=y; *at=4*i; ++hits; }
    }
    return hits==1?model:0;
}

static int oeResolve(){
    if(g_oeSelVt&&g_oeSvcVt&&g_oeDescVt&&g_oeAdd&&g_oeRowVis&&g_oeRowVisCmd&&g_oeSetVal&&
       g_oeSelBase>=0&&g_oeSelProvOff>=0&&g_oeSvcBspOff>=0&&g_oeSvcProvOff>=0&&g_oeSvcCtxOff>=0&&g_oeCmdId>=0)
        return 1;
    const long long t0=now_ms();
    static OeMap maps[1024];
    const int n=oeMaps(maps,1024); if(!n)return 0;
    char msg[240]; int ok=0;
    struct sigaction sa,old; memset(&sa,0,sizeof sa); sa.sa_handler=oeSegvGuard; sigaction(SIGSEGV,&sa,&old);
    if(sigsetjmp(g_oeJump,1)==0){
        const unsigned long sAdd=oeFindStr(maps,n,"addMainTableState");
        const unsigned long sRow=oeFindStr(maps,n,"setRowVisible");
        const unsigned long sCmd=oeFindStr(maps,n,"setRowVisibleForCommandID");
        const unsigned long sSetVal=oeFindStr(maps,n,"Cached Model but row not in cache: %u");
        const unsigned long sSel=oeFindStr(maps,n,"28CMultimediaActivitySelection");
        const unsigned long sSvc=oeFindStr(maps,n,"20CMultimediaOEService");
        // CHmiDescription exists on all NBT builds (including older ones like B13322A without CAbstractEntryButton)
        const unsigned long sDesc=oeFindStr(maps,n,"15CHmiDescription");
        const unsigned long sAppMgr=oeFindStr(maps,n,"22CHmiApplicationManager");

        const unsigned long add=sAdd?oeFuncByPushRef(maps,n,sAdd):0;
        const unsigned long rowVis=sRow?oeFuncByPushRef(maps,n,sRow):0;
        const unsigned long rowVisCmd=sCmd?oeFuncByPushRef(maps,n,sCmd):0;
        const unsigned long setVal=sSetVal?oeFuncByPushRef(maps,n,sSetVal):0;
        const unsigned long selVt=sSel?oeVtableByRtti(maps,n,sSel):0;
        const unsigned long svcVt=sSvc?oeVtableByRtti(maps,n,sSvc):0;
        const unsigned long descVt=sDesc?oeVtableByRtti(maps,n,sDesc):0;
        const unsigned long appMgrVt=sAppMgr?oeVtableByRtti(maps,n,sAppMgr):0;
        const unsigned long selTi=selVt?*(unsigned int*)(selVt-4):0;
        const unsigned long svcTi=svcVt?*(unsigned int*)(svcVt-4):0;
        const unsigned long descTi=descVt?*(unsigned int*)(descVt-4):0;

        long remIdsOff=152,stateMapOff=128;
        const unsigned long sAddId=oeFindStr(maps,n,"!\"CRemoteHmiIds::addId\"");
        const unsigned long addIdPush=sAddId?oeFindPushSite(maps,n,sAddId):0;
        if(addIdPush&&oeInMaps(maps,n,addIdPush-64,1)&&oeInMaps(maps,n,addIdPush,1)){
            long rOff=-1,mOff=-1;
            if(oeDecodeRemIdsOffsets((const unsigned char*)(addIdPush-64),64,&rOff,&mOff)){
                remIdsOff=rOff; stateMapOff=mOff;
            }
        }

        long selEnd=-1;
        const long selBase=selTi?oeBaseOffset(maps,n,selTi,"25CHmiSelectionActivityBase",0,0,-1,&selEnd):-1;
        const long selProv=selTi?oeBaseOffset(maps,n,selTi,"43IDevOnlineEntertainmentProvisioningListener",0,0,-1,NULL):-1;
        const long selConn=selTi?oeBaseOffset(maps,n,selTi,"28IDevConnectionMasterListener",0,0,-1,NULL):-1;
        const long selCtx=selTi?oeBaseOffset(maps,n,selTi,"18CHmiContextWrapper",0,0,-1,NULL):-1;
        long svcBsp=svcTi?oeBaseOffset(maps,n,svcTi,"26CBestStateProviderAbstract",0,0,-1,NULL):-1;
        if(svcBsp<0&&svcTi) svcBsp=oeBaseOffset(maps,n,svcTi,"18IBestStateProvider",0,0,-1,NULL);
        const long svcProv=svcTi?oeBaseOffset(maps,n,svcTi,"43IDevOnlineEntertainmentProvisioningListener",0,0,-1,NULL):-1;
        const long svcCtx=svcTi?oeBaseOffset(maps,n,svcTi,"18CHmiContextWrapper",0,0,-1,NULL):-1;

        int addSites=0,rmSites=0;
        const int idAdd=oeCmdIdByTrace(maps,n,"[CMultimediaActivitySelection::%s] OE provisioned -> "
                                       "addMainTableState(%d, [StateId] %d) and setRowVisible(%d)",&addSites);
        const int idRm=oeCmdIdByTrace(maps,n,"[CMultimediaActivitySelection::%s] OE NOT provisioned -> "
                                      "removeMainTableState(%d) and setRowVisible(%d)",&rmSites);
        int cmdId=(idAdd>=0&&idAdd==idRm)?idAdd:-1;
        if(cmdId<0&&addSites==0&&rmSites==0){
            // no long traces at all (older HmiMain3D such as B13185A): read the id from the calls after the short ones
            const int sAddId=oeCmdIdByShortTrace(maps,n,"[CMultimediaActivitySelection::%s] OE provisioned",add,selBase,true);
            const int sRmId=oeCmdIdByShortTrace(maps,n,"[CMultimediaActivitySelection::%s] OE NOT provisioned",add,selBase,false);
            if(sAddId>=0&&sAddId==sRmId)cmdId=sAddId;
            snprintf(msg,sizeof msg,"oe resolve: short OE traces: add id %d, remove id %d -> cmd %d",sAddId,sRmId,cmdId);
            plog(msg,0);
        }

        // Resolve CMultimediaActivitySelection::getCommandIdForCurrentAudioSource() vtable slot (slot 66, +0x108)
        // from CHmiActivityEntertainmentSelection::updateSelectionMark's first `call *disp32(%eax)` (ff 90 <disp32>).
        int audioCmdSlot=-1;
        const unsigned long sUpdSel=oeFindStr(maps,n,"[CHmiActivityEntertainmentSelection::%s] %s: "
                                              "Command id from audio is %d, last opened main state [StateId] %d");
        const unsigned long updSel=sUpdSel?oeFuncByPushRef(maps,n,sUpdSel):0;
        if(oeIsFunc(updSel)&&oeInMaps(maps,n,updSel+63,1)){
            const unsigned char* p=(const unsigned char*)updSel;
            for(int k=0;k<56;++k){
                if(p[k]==0xff&&p[k+1]==0x90){
                    const unsigned int disp=*(const unsigned int*)(p+k+2);
                    if((disp&3)==0&&disp>=0x80&&disp<0x200){ audioCmdSlot=(int)(disp>>2); break; }
                }
            }
        }

        if(oeIsFunc(add)&&oeIsFunc(rowVis)&&oeIsFunc(rowVisCmd)&&oeIsFunc(setVal)&&
           selVt&&svcVt&&descVt&&oeInRodata(maps,n,descVt+123)&&selBase>=0&&selEnd>selBase&&selProv>=0&&
           svcBsp>=0&&svcProv>=0&&svcCtx>=0&&cmdId>=0){
            g_oeSelVt=selVt; g_oeSelTi=selTi;
            g_oeSvcVt=svcVt; g_oeSvcTi=svcTi;
            g_oeDescVt=descVt; g_oeDescTi=descTi;
            g_oeAppMgrVt=appMgrVt;
            g_oeAdd=add; g_oeRowVis=rowVis; g_oeRowVisCmd=rowVisCmd; g_oeSetVal=setVal;
            g_oeSelBase=selBase; g_oeSelEnd=selEnd; g_oeSelProvOff=selProv;
            g_oeSelConnOff=selConn; g_oeSelCtxOff=selCtx;
            g_oeSvcBspOff=svcBsp; g_oeSvcProvOff=svcProv; g_oeSvcCtxOff=svcCtx;
            g_oeRemIdsOff=remIdsOff; g_oeStateMapOff=stateMapOff;
            g_oeCmdId=cmdId;
            g_oeAudioCmdSlot=audioCmdSlot;
            g_oeSelStateId=oeResolveSelectionStateId(maps,n);
            ok=1;
        }
        snprintf(msg,sizeof msg,"oe resolve: selVt=0x%lx svcVt=0x%lx descVt=0x%lx appMgrVt=0x%lx add=0x%lx setVal=0x%lx cmd=%d audioSlot=%d -> %s (%lld ms)",
                 selVt,svcVt,descVt,appMgrVt,add,setVal,cmdId,audioCmdSlot,ok?"OK":"FAIL",now_ms()-t0);
        plog(msg,0);
        if(!ok)g_oeGiveUp=true;   // it reads the program's own file: looking again (2-4 s of CPU each, 20 times) finds the same
        snprintf(msg,sizeof msg,"oe offsets: selBase=+0x%lx..+0x%lx selProv=+0x%lx selConn=+0x%lx selCtx=+0x%lx svcBsp=+0x%lx svcProv=+0x%lx svcCtx=+0x%lx remIds=+0x%lx map=+0x%lx",
                 selBase,selEnd,selProv,selConn,selCtx,svcBsp,svcProv,svcCtx,remIdsOff,stateMapOff);
        plog(msg,0);
    } else {
        plog("oe resolve: fault during resolution",0);
    }
    sigaction(SIGSEGV,&old,NULL);
    return ok;
}

// SHmiResourceHandle returned by value from IHmiResourceProvider::getTextHandle (i386 SysV ABI: hidden sret + ret $4)
struct OeResHandle { uint32_t raw; };

// Walk THmiMap<uint32_t, uint32_t> binary search tree (CRemoteApplicationIds + 128) for key -> value.
static unsigned long oeBstLookup(const OeMap* m,int n,unsigned long root,unsigned long key){
    unsigned long cur=root;
    for(int steps=0;cur&&steps<128;++steps){
        if(!oeInMaps(m,n,cur,0)||!oeInMaps(m,n,cur+19,0))return 0;
        const unsigned long k=*(volatile unsigned int*)(cur+12);
        if(k==key) return *(volatile unsigned int*)(cur+16);
        cur=*(volatile unsigned int*)(cur+(key<k?0:4));
    }
    return 0;
}

// Read ASCII subset of a UTF-16 CHmiString (len at +20, cap at +24, inline/ptr buffer at +4) into `out`.
static int oeReadHmiString(const OeMap* m,int n,unsigned long sObj,char* out,size_t cap){
    if(!cap)return 0;
    out[0]=0;
    if(!oeInMaps(m,n,sObj,0)||!oeInMaps(m,n,sObj+27,0))return 0;
    const unsigned long len=*(volatile unsigned int*)(sObj+20);
    const unsigned long scap=*(volatile unsigned int*)(sObj+24);
    if(len==0||len>256)return 0;
    const unsigned long buf=(scap>7)?*(volatile unsigned int*)(sObj+4):(sObj+4);
    if(!oeInMaps(m,n,buf,0)||!oeInMaps(m,n,buf+2*len-1,0))return 0;
    size_t j=0;
    for(unsigned long i=0;i<len&&j+1<cap;++i){
        const unsigned short ch=*(volatile unsigned short*)(buf+2*i);
        out[j++]=(ch>=32&&ch<127)?(char)ch:'?';
    }
    out[j]=0;
    return (int)j;
}

// Resolve our plugin's hold page global HmiId (remote id kHoldState = 13) and SHmiResourceHandles for our title texts
// (Any / Android Auto / Apple CarPlay) by locating our integrated CHmiDescription on the heap.
static void oeResolvePluginIdsLocked(){
    if(g_oeHoldHmiId&&g_oeTitleHandles[0])return;
    if(!g_oeDescVt)return;
    static OeMap maps[1024];
    const int nmaps=oeMaps(maps,1024); if(!nmaps)return;
    struct sigaction sa,old; memset(&sa,0,sizeof sa); sa.sa_handler=oeSegvGuard; sigaction(SIGSEGV,&sa,&old);
    if(sigsetjmp(g_oeJump,1)==0){
        const unsigned int descVt=(unsigned int)g_oeDescVt;
        for(int m=0;m<nmaps&&!(g_oeHoldHmiId&&g_oeTitleHandles[0]);++m){
            if(!maps[m].w||maps[m].end-maps[m].start<0x80)continue;
            const unsigned int* cur=(const unsigned int*)(unsigned long)maps[m].start;
            const unsigned int* end=(const unsigned int*)(unsigned long)((maps[m].end-0x80+4)&~3ULL);
            for(;cur<end&&!(g_oeHoldHmiId&&g_oeTitleHandles[0]);++cur){
                if(*cur!=descVt)continue;
                const unsigned long p=(unsigned long)cur;
                // Secondary vtable at +4 must share CHmiDescription's type_info with offset-to-top == -4
                const unsigned long v2=*(volatile unsigned int*)(p+4);
                if(!oeInRodata(maps,nmaps,v2)||!oeInRodata(maps,nmaps,v2-8))continue;
                if(*(unsigned int*)(v2-4)!=g_oeDescTi||*(int*)(v2-8)!=-4)continue;
                if(!oeInMaps(maps,nmaps,p+0x15b,0))continue;

                const unsigned long app=(unsigned long)p;
                // app->vt[30] (+120): getRemoteApplication()
                const unsigned long appDesc=((unsigned long(*)(unsigned long))(*(unsigned int*)(g_oeDescVt+120)))(app);
                if(!appDesc||!oeInMaps(maps,nmaps,appDesc,0)||
                   !oeInMaps(maps,nmaps,appDesc+(unsigned long)g_oeRemIdsOff+3,0))continue;
                const unsigned long appDescVt=*(volatile unsigned int*)appDesc;
                if(!oeInRodata(maps,nmaps,appDescVt)||!oeInRodata(maps,nmaps,appDescVt+15))continue;
                const unsigned long nameStr=((unsigned long(*)(unsigned long))(*(unsigned int*)(appDescVt+12)))(appDesc);
                char appName[64];
                if(!oeReadHmiString(maps,nmaps,nameStr,appName,sizeof appName))continue;
                if(!strstr(appName,"NbtAndroidAuto"))continue;

                // CRemoteApplicationIds is at *(appDesc + g_oeRemIdsOff) (+152 newer NBT, +136 B13322A);
                // its +g_oeStateMapOff (+128) BST maps remoteId -> global HmiId
                const unsigned long remIds=*(volatile unsigned int*)(appDesc+(unsigned long)g_oeRemIdsOff);
                if(remIds&&oeInMaps(maps,nmaps,remIds+(unsigned long)g_oeStateMapOff+3,0)&&!g_oeHoldHmiId){
                    const unsigned long root=*(volatile unsigned int*)(remIds+(unsigned long)g_oeStateMapOff);
                    const unsigned long hmiId=oeBstLookup(maps,nmaps,root,kHoldState);
                    if(hmiId){
                        g_oeHoldHmiId=hmiId;
                        char msg[160];
                        snprintf(msg,sizeof msg,"oe plugin: app='%s' hold state %u -> HmiId %lu",appName,kHoldState,hmiId);
                        plog(msg,0);
                    }
                }
                // app->vt[24] (+96): getResourceProvider(); prov->vt[7] (+28): getTextHandle(textId, 1)
                if(!g_oeTitleHandles[0]){
                    const unsigned long prov=((unsigned long(*)(unsigned long))(*(unsigned int*)(g_oeDescVt+96)))(app);
                    if(prov&&oeInMaps(maps,nmaps,prov,0)){
                        const unsigned long provVt=*(volatile unsigned int*)prov;
                        if(oeInRodata(maps,nmaps,provVt)&&oeInRodata(maps,nmaps,provVt+31)){
                            typedef OeResHandle (*GetTextHandleFn)(unsigned long,unsigned,int);
                            const GetTextHandleFn fn=*(const GetTextHandleFn*)(provVt+28);
                            static const unsigned kTitleIds[3]={kTxtTitleAny,kTxtTitleAndroid,kTxtTitleCarPlay};
                            for(int k=0;k<3;++k){
                                const OeResHandle h=fn(prov,kTitleIds[k],1);
                                if(((h.raw>>24)&0xff)==0x20) g_oeTitleHandles[k]=h.raw;
                            }
                            if(g_oeTitleHandles[0]){
                                char msg[192];
                                snprintf(msg,sizeof msg,"oe plugin: title handles any=0x%08lx android=0x%08lx carplay=0x%08lx",
                                         g_oeTitleHandles[0],g_oeTitleHandles[1],g_oeTitleHandles[2]);
                                plog(msg,0);
                            }
                        }
                    }
                }
            }
        }
    } else {
        plog("oe plugin: fault while resolving plugin ids",0);
    }
    sigaction(SIGSEGV,&old,NULL);
}

// Change the OE row's title cell in Multimedia's table model Q using CHmiGfxVariant + setValue to point at our
// plugin's SHmiResourceHandle for Any ("CarPlay / Android Auto"), Android Auto, or Apple CarPlay.
static void oeApplyRowLabelLocked(int kind){
    const int k=(kind==1||kind==2)?kind:0;
    const volatile int applied=g_oeTitleHandles[k]?k:0;
    const unsigned long want=g_oeTitleHandles[applied];
    if(applied==g_oeAppliedTitleKind||!g_oeModelQ||!g_oeSetVal||!want||g_oeCmdId<0)return;
    struct sigaction sa,old; memset(&sa,0,sizeof sa); sa.sa_handler=oeSegvGuard; sigaction(SIGSEGV,&sa,&old);
    if(sigsetjmp(g_oeJump,1)==0){
        const unsigned long qVt=*(volatile unsigned int*)g_oeModelQ;
        // Q->vt[8] (+32) = getIndexForCommandID(Q, cmdId); Q->vt[17] (+68) = getColCount(Q); Q->vt[3] (+12) = getValue
        const int idx=((int(*)(unsigned long,int))(*(unsigned int*)(qVt+32)))(g_oeModelQ,g_oeCmdId);
        if(idx>=0){
            const unsigned cols=((unsigned(*)(unsigned long))(*(unsigned int*)(qVt+68)))(g_oeModelQ);
            for(unsigned c=0;c<cols&&c<16;++c){
                unsigned long* cellPtr=((unsigned long*(*)(unsigned long,int,unsigned))(*(unsigned int*)(qVt+12)))(g_oeModelQ,idx,c);
                if(!cellPtr||!*cellPtr)continue;
                unsigned long* var=(unsigned long*)(*cellPtr);
                unsigned long* ft=(unsigned long*)var[0];
                if(!ft||!ft[4])continue;
                const char* tname=*(const char**)(ft[4]+4);
                if(!tname||strcmp(tname,"18SHmiResourceHandle")!=0)continue;
                const unsigned long curHandle=var[1];
                if(((curHandle>>24)&0xff)!=0x20)continue;   // 0x20 = eTypeString (skip image/icon columns)
                unsigned long newVar[3]={ (unsigned long)ft, want, 0 };
                ((void(*)(unsigned long,unsigned,unsigned,unsigned long*,int,int))g_oeSetVal)(g_oeModelQ,(unsigned)idx,c,newVar,1,0);
                g_oeAppliedTitleKind=applied;
                char msg[160];
                snprintf(msg,sizeof msg,"oe label: row %d col %u kind=%d handle 0x%08lx -> 0x%08lx (setValue=0x%lx)",
                         idx,c,applied,curHandle,want,g_oeSetVal);
                plog(msg,0);
                break;
            }
        }
    } else {
        plog("oe label: fault during setValue",0);
    }
    sigaction(SIGSEGV,&old,NULL);
}

static unsigned long g_oePageOf=0;        // the state manager's function for the page of a StateId

// The page on the left of ours (its parent) is iDrive's main menu, as for the Multimedia list, which is asked for it. iDrive had
// put ours under the main menu that only car-sharing cars have (our applicationType): an empty page in every other car (owner's
// F10, 2026-12-28). Not the list itself: OPTION shows the entries of every page on the left too (PR 464, discussion 444).
static void oeSetParentLocked(){
    // the state manager's page of a StateId: the same code in the HmiMain3D of 2013 and 2014, at another slot (54, 56)
    static const unsigned char kPageOf[17]={0x55,0x89,0xe5,0x56,0x53,0x8b,0x5d,0x0c,0x8b,0x45,0x08,0x8b,0x88,0xb4,0x01,0,0};
    if(g_oeSelStateId<=0)return;
    struct sigaction sa,old; memset(&sa,0,sizeof sa); sa.sa_handler=oeSegvGuard; sigaction(SIGSEGV,&sa,&old);
    if(sigsetjmp(g_oeJump,1)==0){
        const unsigned long ctx=g_oeSvcObj+(unsigned long)g_oeSvcCtxOff;
        const unsigned long sm=((unsigned long(*)(unsigned long,int))(*(unsigned int*)(*(unsigned int*)ctx+16)))(ctx,10);
        const unsigned int* const smVt=(const unsigned int*)*(unsigned int*)sm;
        int slot=54;
        while(slot<=56&&memcmp((const void*)smVt[slot],kPageOf,sizeof kPageOf)!=0)++slot;
        unsigned long (*const pageOf)(unsigned long,unsigned long)=(unsigned long(*)(unsigned long,unsigned long))(slot<=56?smVt[slot]:0);
        const unsigned long page=pageOf?pageOf(sm,g_oeHoldHmiId):0, list=pageOf?pageOf(sm,g_oeSelStateId):0;
        const unsigned int* const vt=page?(const unsigned int*)*(unsigned int*)page:NULL;
        // vt[12]: a page's parent, below 0 without one
        const int menu=list?((int(*)(unsigned long,unsigned long))(*(const unsigned int**)list)[12])(list,g_oeSelStateId):0;
        const bool ours=menu>0&&vt&&strcmp((const char*)*(unsigned int*)(vt[-1]+4),"13CRhmiActivity")==0;
        if(ours){
            // vt[45]: its list of {next, -, StateId, parent}; vt[46]: the parent when none of a longer list is open
            for(unsigned int* p=*((unsigned int**(*)(unsigned long))vt[45])(page);p;p=(unsigned int*)p[0])
                if(p[2]==g_oeHoldHmiId)p[3]=(unsigned int)menu;
            ((void(*)(unsigned long,unsigned long,int))vt[46])(page,g_oeHoldHmiId,menu);
            // vt[27] reads it: the application a page belongs to, whose icon is over it. The list's: under the main menu
            // iDrive kept the icon of the page before ours (owner's F10, 2026-12-30: the settings' gear)
            *(unsigned int*)(page+0x68)=*(const unsigned int*)(list+0x68);
            g_oePageOf=(unsigned long)pageOf;
        }
        plog(ours?"oe register: on the left of our page the main menu [StateId]":"oe register: our page or the main menu not found",menu);
    } else {
        plog("oe register: fault while setting the page on the left of ours",0);
    }
    sigaction(SIGSEGV,&old,NULL);
}

// Deferred registration + row label update (runs once integration has assigned our hold state's global HmiId).
static void oeEnsureDeferredLocked(){
    if(!g_oeHooked)return;
    oeResolvePluginIdsLocked();
    if(!g_oeRegistered&&g_oeHoldHmiId&&g_oeSelObj&&g_oeAdd&&g_oeCmdId>=0){
        ((void(*)(unsigned long,int,unsigned long,int))g_oeAdd)(g_oeSelObj+(unsigned long)g_oeSelBase,g_oeCmdId,g_oeHoldHmiId,0);
        if(g_oeModelQ&&g_oeRowVisCmd)
            ((void(*)(unsigned long,int,int))g_oeRowVisCmd)(g_oeModelQ,g_oeCmdId,1);
        g_oeRegistered=true;
        char msg[160];
        snprintf(msg,sizeof msg,"oe register: addMainTableState(cmd=%d, HmiId=%lu) + row visible",g_oeCmdId,g_oeHoldHmiId);
        plog(msg,0);
        oeSetParentLocked();
    }
    const int kind=(g_phoneKind==1||g_phoneKind==2)?g_phoneKind:0;
    const int useKind=g_oeTitleHandles[kind]?kind:0;
    if(g_oeAppliedTitleKind!=useKind&&g_oeTitleHandles[useKind])
        oeApplyRowLabelLocked(useKind);
}

static void oeProcessLeaveBack(Entry* e){
    if(!g_oeLeaveBack||!e||e->stopping||!e->app)return;
    g_oeLeaveBack=0;
    if(e->holdFocused()){
        static bmw::Parcel* off=new bmw::Parcel(false);
        e->app->setProperty(kHoldState,kTuiFullscreenProperty,*off);   // full screen keeps BACK from iDrive
        g_backKeyAtMs=now_ms()+300;
    } else {
        g_backKeyAtMs=now_ms();
    }
    e->showUntilMs=0;
    plog("oe hook: MEDIA while on hold page -> normal view + BACK to iDrive",0);
}

// Sync Multimedia's table model Q checkmark on HmiMain3D's own tHMI_Main thread whenever CDevConnectionMaster
// notifies CMultimediaActivitySelection (IDevConnectionMasterListener::onAudioSourceConnected / Disconnected).
// - HmiMain3D's own updateSelectionMark() skips Q->setRowSelected() whenever Multimedia's lastMainState is a media
//   source (e.g. Music collection), relying on mainStateChanged() which never sees our app 16 (CarSharing) hold page.
// - Running on tHMI_Main on actual audio-source changes has zero polling lag, never races with mainStateChanged() when
//   clicking Music collection before MOST leaves F3, ticks CarPlay/AA (cmdId 4) only while F3 is active, and always
//   re-ticks Music collection / CD/DVD / External devices when audio switches back to them (so BACK shows them ticked).
static void oeHookOnConnSync(void* selfSel,const char* why){
    g_oeSrcChangeMs=now_ms();
    if(!selfSel||!g_oeModelQ||g_oeCmdId<0||!g_oeGetAudioCmdFn)return;
    const int audioCmd=((int(*)(void*))g_oeGetAudioCmdFn)(selfSel);
    bool isMM=false;
    if(g_oeSelCtxOff>=0&&g_oeGetAudioDevFn&&g_oeGetActiveSrcFn&&g_oeIsMmSrcFn){
        void* const dev=((void*(*)(unsigned long))g_oeGetAudioDevFn)((unsigned long)selfSel+(unsigned long)g_oeSelCtxOff);
        if(dev){
            const int src=((int(*)(void*,int))g_oeGetActiveSrcFn)(dev,0);
            isMM=(((unsigned char(*)(void*,int))g_oeIsMmSrcFn)(dev,src)!=0);
        }
    } else {
        isMM=(audioCmd==g_oeCmdId)?Entry::onAaSource():(audioCmd>0);
    }
    const unsigned long qVt=*(volatile unsigned int*)g_oeModelQ;
    typedef void (*SetSelFn)(unsigned long,int,bool);
    const SetSelFn setSel=*(const SetSelFn*)(qVt+0x54);
    if(isMM&&audioCmd>0){
        const int targetIdx=((int(*)(unsigned long,int))(*(unsigned int*)(qVt+0x20)))(g_oeModelQ,audioCmd);
        if(targetIdx>=0){
            const int rows=((int(*)(unsigned long))(*(unsigned int*)(qVt+0x40)))(g_oeModelQ);
            for(int r=0;r<rows&&r<64;++r){
                const int cmd=((int(*)(unsigned long,int))(*(unsigned int*)(qVt+0x1c)))(g_oeModelQ,r);
                if(cmd==100||cmd==101)continue;   // skip Sound / Tone (matches updateSelectionMark)
                setSel(g_oeModelQ,r,r==targetIdx);
            }
        }
    } else if(audioCmd==g_oeCmdId){
        const int oeIdx=((int(*)(unsigned long,int))(*(unsigned int*)(qVt+0x20)))(g_oeModelQ,g_oeCmdId);
        if(oeIdx>=0) setSel(g_oeModelQ,oeIdx,false);
    }
    char msg[128];
    snprintf(msg,sizeof msg,"oe checkmark (%s): isMM=%d audioCmd=%d",why,isMM?1:0,audioCmd);
    plog(msg,0);
}
static void oeHookOnConn0(void* selfSel){
    if(g_oeOrigOnConn0) ((void(*)(void*))g_oeOrigOnConn0)(selfSel);
    oeHookOnConnSync(selfSel,"conn");
}
static void oeHookOnConn0Thunk(void* selfConn){
    oeHookOnConn0((char*)selfConn-g_oeSelConnOff);
}
static void oeHookOnConn1(void* selfSel){
    if(g_oeOrigOnConn1) ((void(*)(void*))g_oeOrigOnConn1)(selfSel);
    oeHookOnConnSync(selfSel,"disc");
}
static void oeHookOnConn1Thunk(void* selfConn){
    oeHookOnConn1((char*)selfConn-g_oeSelConnOff);
}

// --- Replacement virtual methods for CMultimediaOEService, CMultimediaActivitySelection & CHmiApplicationManager ------
// Hook CHmiApplicationManager::activateMacroApplication(int macroApp, bool open) (slot 6) so that if our hold page
// (CarPlay / Android Auto) was on screen when PDC / SideView / NightVision opened, closing it always returns directly
// to our hold page regardless of which audio source is active. All other screens keep stock BMW behavior.
// Note: on close (open == false), CMacroKeysController already verifies PDC is active (curApp == 10 or state 0x8cab)
// before calling activateMacroApplication, and curApp is not always 10 when state 0x8cab is active, so we do NOT gate
// close on inMacro.
static bool g_pdcManual=false;
static long long g_pdcManualMs=0;
static const char* const kPdcToggle="/fs/ram3/nbt-aa-pdc-toggle";

// The side view and night vision over our page (issue 230). iDrive closes one at its button's or the speed's "off" only
// while it is the active application, and makes a page's application the active one only when the page before it is in the
// same container. Ours is in one of its own, so the display stayed. Its application is set here as it opens, and the one
// from before when it closes. After a BACK out of it: at iDrive's next question for the active application, for that
// comes on iDrive's own thread and our focus does not. The same when iDrive opens our page itself after a camera display
// over its menu: the side view stayed the active application, and the car's second "side view off" closed it again with
// the rear camera open by then, our page in front of it for 6 s (harryberlin's F11, 230).
static lumprobe::PageInfo g_page;
static unsigned long g_pageEvent=0;       // the home application's function for event -5, 0: not found
static unsigned long g_lumObj=0;          // iDrive's home application
static int g_appBefore=0;                 // iDrive's own "none" (HmiMain3D 0x98c135c)
static pthread_t g_appThread;

static void setActiveApp(int app){
    char* const sm=((char*(*)(unsigned long))(unsigned long)g_page.manager)(g_lumObj+12);
    const int field=lumprobe::typeField(*(const unsigned char**)(*(unsigned long*)sm+g_page.type));
    plog(field<0?"oe hook: the state manager's type() not known, active application left":"oe hook: active application set",app);
    if(field<0)return;
    *(int*)(sm+field)=app;
    ((void(*)(unsigned long,int))g_pageEvent)(g_lumObj,-5);
}
// BACK out of a camera display over our page. Under the same page on the left (the main menu) iDrive goes back only to a page with at
// least the display's priority (HmiMain3D 0x8983f30; 101, the rear camera 104 with the US rule), and ours has none, so BACK did nothing
// (wolffire201, discussion 495). With iDrive's own function for it, and only while the display is open: its popups are sorted by it too
static volatile unsigned long g_oeBackPage=0;   // our page while it has the priority
static void backToOurs(bool on){                // on iDrive's thread; off on the poll's too
    unsigned long page=g_oeBackPage;
    g_oeBackPage=0;
    if(on&&g_oePageOf){
        const unsigned long ctx=g_oeSvcObj+(unsigned long)g_oeSvcCtxOff;
        const unsigned long sm=((unsigned long(*)(unsigned long,int))(*(unsigned int*)(*(unsigned int*)ctx+16)))(ctx,10);
        g_oeBackPage=page=((unsigned long(*)(unsigned long,unsigned long))g_oePageOf)(sm,g_oeHoldHmiId);
    }
    if(page)((void(*)(unsigned long,unsigned long,int))(*(unsigned int*)(*(unsigned int*)page+62*4)))(page,g_oeHoldHmiId,on?104:0);
}
static int oeHookGetActiveApp(void* self){
    int (*const get)(void*)=(int(*)(void*))g_oeOrigGetActiveApp;
    if(g_appOver==2&&pthread_equal(pthread_self(),g_appThread)){
        g_appOver=0;
        if(oeIsMacroApp(get(self),g_oeMacroApps))setActiveApp(g_appBefore);
    }
    const int app=get(self);
    // MODE on the steering wheel goes from the radio page (2) to the multimedia page (1) and back, and with neither open it
    // only changes the sound. Under our page the active application is still the one from before, so MODE left CarPlay /
    // Android Auto (tofandao-stack, 313): neither is open for those two questions. Visible: iDrive's popup has the focus then
    if((app==1||app==2)&&(entry.holdFocused()||entry.holdVisible())&&
       lumprobe::asksForAudioPage((const unsigned char*)__builtin_return_address(0))){
        plog("oe hook: MODE or a new source over our page, iDrive stays on it; its own page was",app);
        return 0;
    }
    return app;
}

static void oeHookActivateMacroApplication(void* self,int macroApp,bool open){
    const int curApp=g_oeOrigGetActiveApp?oeHookGetActiveApp(self):-1;
    const bool inMacro=oeIsMacroApp(curApp,g_oeMacroApps);
    const bool isPark=(macroApp==g_oeMacroApps[0]);
    const bool fromWeb=(isPark&&unlink(kPdcToggle)==0);
    if(fromWeb){
        if(inMacro){
            g_pdcManual=false;
            open=false;
        }else{
            g_pdcManual=true;
            g_pdcManualMs=now_ms();
            open=true;
        }
    }else if(isPark){
        if(open){
            g_pdcManual=false;
        }else if(g_pdcManual){
            if(inMacro||now_ms()-g_pdcManualMs<1000){
                plog("oe hook: suppressing C22 close while web PDC is open",curApp);
                return;
            }
            g_pdcManual=false;
        }
    }
    if(open){
        if(parkOpenCounts(inMacro,entry.holdFocused())){
            if(preserveParkReturn(g_pdcActive,g_oeMacroSavedHold!=0))
                plog("oe hook: a camera display is open already, its way back kept",macroApp);
            else
                g_oeMacroSavedHold=entry.holdFocused()?1:0;
            char msg[160];
            snprintf(msg,sizeof msg,"oe hook: activateMacroApplication(app=%d, open=1) curApp=%d holdFocused=%d web=%d",
                     macroApp,curApp,entry.holdFocused()?1:0,fromWeb?1:0);
            plog(msg,0);
        }
        // the park display can open before CDS says R (car 2026-12-13: 0.37 s): the picture goes now, not with the gear,
        // so the camera's picture never starts under ours (pdc_state.hpp, docs/DECODER.md "Reverse and the head unit
        // reset"); PDCStatus 1 from the car follows and changes nothing more. The side view and night vision over our
        // page count the same (pdc_state.hpp); no PDCStatus ends those: the close below or our page's focus does
        const bool rearUnder=rearUnderNext(isPark,g_pdcActive,g_sideOnly,g_oeMacroSavedHold!=0,inMacro,entry.holdFocused());
        if(cameraDisplayOpening(macroApp,open,g_oeMacroApps,g_oeMacroSavedHold!=0)){
            const bool sideOnly=!isPark&&(!g_pdcActive||g_sideOnly);
            if(!g_pdcActive)pdcFile(1);
            pdcOn("parking assistant: iDrive opens its display, picture hidden at once, Android Auto was on screen");
            g_sideOnly=sideOnly;
        }
        if(macroApp==g_oeMacroApps[1])sideOpening();   // after pdcOn: our page has to count as hidden
        const bool overOurs=!isPark&&g_oeMacroSavedHold&&g_pageEvent&&g_lumObj;
        if(!inMacro)g_appBefore=curApp;
        if(g_pageEvent&&g_lumObj){g_appThread=pthread_self();g_appMs=now_ms();g_appOver=1;}
        if(rearUnder&&g_pageEvent&&g_lumObj)setActiveApp(g_oeMacroApps[0]);
        backToOurs(false);   // an opening display closes only the pages below its priority: ours has to be one, or iDrive gets no key
        if(g_oeOrigActivateMacroApp)
            ((void(*)(void*,int,bool))g_oeOrigActivateMacroApp)(self,macroApp,open);
        if(overOurs)setActiveApp(macroApp);
        if(g_appOver==1&&g_oeMacroSavedHold==kParkOurs)backToOurs(true);
        return;
    }
    const bool returnToHold=(g_oeMacroSavedHold!=0);
    g_oeMacroSavedHold=0;
    g_appMs=0;
    {
        char msg[160];
        snprintf(msg,sizeof msg,"oe hook: activateMacroApplication(app=%d, open=0) curApp=%d savedHold=%d web=%d",
                 macroApp,curApp,returnToHold?1:0,fromWeb?1:0);
        plog(msg,0);
    }
    if(returnToHold||fromWeb){
        g_pdcActive=false;
        g_pdcFromAa=false;
        g_pdcBack=false;
        g_pdcReturnUntil=0;
        pdcFile(2);
    }
    if(returnToHold){
        pthread_mutex_lock(&g_oeMu);
        oeEnsureDeferredLocked();
        const unsigned long holdId=g_oeHoldHmiId;
        const unsigned long svcObj=g_oeSvcObj;
        const long ctxOff=g_oeSvcCtxOff;
        pthread_mutex_unlock(&g_oeMu);
        if(holdId&&svcObj&&ctxOff>=0){
            const unsigned long ctx=svcObj+(unsigned long)ctxOff;
            const unsigned long ctxVt=*(unsigned int*)ctx;
            void* const sm=((void*(*)(unsigned long,int))(*(unsigned int*)(ctxVt+16)))(ctx,10);
            if(sm){
                const unsigned long smVt=*(unsigned int*)sm;
                ((void(*)(void*,unsigned long))(*(unsigned int*)(smVt+52)))(sm,holdId);
                if(g_appOver){g_appOver=0;if(inMacro)setActiveApp(g_appBefore);}
                plog("oe hook: PDC close -> switched directly to hold HmiId",(int)holdId);
                return;
            }
        }
    }
    if(g_oeOrigActivateMacroApp)
        ((void(*)(void*,int,bool))g_oeOrigActivateMacroApp)(self,macroApp,open);
}
// a forwarded button over the rear camera (on iDrive's thread): our page, the way the camera's own close brings it. iDrive never
// saw the press and the show request leaves the rear camera alone, so nobody acted on it (wolffire201, discussion 495)
static void rearCameraToOurs(){
    if(!g_pdcActive||g_sideOnly||!g_oeAppMgrObj)return;
    g_pdcManual=false;
    g_oeMacroSavedHold=kParkOurs;
    oeHookActivateMacroApplication((void*)g_oeAppMgrObj,g_oeMacroApps[0],false);
    g_oeMacroSavedHold=kParkAsked;   // the car's own close can still come: our page stays, unless the driver left it by then
}

static void oeHookRequestBestState(void* self,unsigned /*userParam*/,int requestFocus,int forceStateChange){
    // Pressing MEDIA while already on our hold page (CarPlay / AA) invokes requestBestState(..., force=1) because
    // HmiMain3D sees f3 as the active audio source. Re-opening holdId would leave us on the TerminalUI screen while
    // nbt_knob has hidden the picture; instead exit fullscreen and send BACK in iDrive to return to Multimedia.
    // Ignore non-MEDIA row clicks (force=0, which HmiMain3D can fire twice ~5 ms apart), focus transitions that just
    // happened (<600 ms, e.g. PDC return), and MEDIA presses redirected to the phone (fresh kRedirect).
    if(entry.holdFocused()){
        const long long now=now_ms();
        if(!forceStateChange||now-entry.lastFocusMs<600){
            plog("oe hook: requestBestState while hold focused (non-MEDIA/recent), ignored",forceStateChange?1:0);
            return;
        }
        // Switching audio from Radio/HDD to F3 while already on CarPlay / AA makes HmiMain3D invoke
        // requestBestState(..., force=1) ~4 ms after onAudioSourceConnected(F3); do not mistake that for a MEDIA press.
        if(now-g_oeSrcChangeMs<1500){
            plog("oe hook: requestBestState while hold focused (audio source just changed), ignored",(int)(now-g_oeSrcChangeMs));
            return;
        }
        struct stat st;
        const bool redirected=(stat(kRedirect,&st)==0&&time(0)-st.st_mtime<=3);
        if(redirected){
            plog("oe hook: requestBestState while hold focused (redirected MEDIA), ignored",0);
            return;
        }
        if(now-g_oeLeaveBackAtMs>=1000){
            g_oeLeaveBackAtMs=now;
            // Open the Multimedia source list directly when its StateId is known (works on older builds where
            // Multimedia/MEDIA jump straight into our hold page, and when MEDIA was pressed from another menu).
            const int selState=g_oeSelStateId;
            const long ctxOff=g_oeSvcCtxOff;
            if(selState>0&&self&&ctxOff>=0){
                const unsigned long ctx=(unsigned long)self+(unsigned long)ctxOff;
                const unsigned long ctxVt=*(unsigned int*)ctx;
                void* const sm=((void*(*)(unsigned long,int))(*(unsigned int*)(ctxVt+16)))(ctx,10);
                if(sm){
                    const unsigned long smVt=*(unsigned int*)sm;
                    // Forced alone (vt[13]) leaves our page's edge and round icon over the list and its heading grey, at the
                    // first MEDIA after a start (the owner's photo, 12/27/2026; the same in the emulator). Our page has to
                    // stand on the list to leave cleanly: the list, the list again with focus (vt[11]), our page, the list.
                    void (*const force)(void*,unsigned long)=(void(*)(void*,unsigned long))(*(unsigned int*)(smVt+52));
                    force(sm,(unsigned long)selState);
                    if(g_oeHoldHmiId){
                        ((void(*)(void*,unsigned long,int))(*(unsigned int*)(smVt+44)))(sm,(unsigned long)selState,1);
                        g_passMs=now_ms();
                        force(sm,g_oeHoldHmiId);
                        force(sm,(unsigned long)selState);
                    }
                    entry.showUntilMs=0;
                    g_driverLeftMs=now;
                    plog("oe hook: MEDIA while hold focused -> Multimedia list [StateId]",selState);
                    return;
                }
            }
            g_oeLeaveBack=1;
            plog("oe hook: MEDIA while hold focused -> BACK to Multimedia",1);
        }
        return;
    }

    pthread_mutex_lock(&g_oeMu);
    oeEnsureDeferredLocked();
    const unsigned long holdId=g_oeHoldHmiId;
    const unsigned long selObj=g_oeSelObj;
    const unsigned long addFn=g_oeAdd;
    const long selBase=g_oeSelBase;
    const long ctxOff=g_oeSvcCtxOff;
    const int cmdId=g_oeCmdId;
    pthread_mutex_unlock(&g_oeMu);

    char msg[160];
    snprintf(msg,sizeof msg,"oe hook: requestBestState(focus=%d, force=%d) -> HmiId %lu",
             requestFocus?1:0,forceStateChange?1:0,holdId);
    plog(msg,0);
    if(!holdId)return;
    if(selObj&&addFn&&selBase>=0&&cmdId>=0)
        ((void(*)(unsigned long,int,unsigned long,int))addFn)(selObj+(unsigned long)selBase,cmdId,holdId,0);
    // Navigate via IHmiStateManager, identical to CEntertainmentOEServiceAbstract::requestBestState:
    //   sm = (self + ctxOff)->vt[4](10);
    //   force ? sm->vt[13](holdId) : sm->vt[11](holdId, requestFocus);
    if(self&&ctxOff>=0){
        const unsigned long ctx=(unsigned long)self+(unsigned long)ctxOff;
        const unsigned long ctxVt=*(unsigned int*)ctx;
        void* const sm=((void*(*)(unsigned long,int))(*(unsigned int*)(ctxVt+16)))(ctx,10);
        if(sm){
            const unsigned long smVt=*(unsigned int*)sm;
            if(forceStateChange)
                ((void(*)(void*,unsigned long))(*(unsigned int*)(smVt+52)))(sm,holdId);
            else{   // iDrive's wish, not the driver's: never over a camera display
                const bool covered=g_oeBackPage!=0;
                backToOurs(false);
                ((void(*)(void*,unsigned long,int))(*(unsigned int*)(smVt+44)))(sm,holdId,requestFocus?1:0);
                if(covered)backToOurs(true);
            }
        }
    }
}
static void oeHookRequestBestStateBsp(void* selfBsp,unsigned userParam,int requestFocus,int forceStateChange){
    oeHookRequestBestState((char*)selfBsp-g_oeSvcBspOff,userParam,requestFocus,forceStateChange);
}
static unsigned long oeHookGetBestState(void* selfBsp,unsigned userParam,int ignoreZone,int trace){
    pthread_mutex_lock(&g_oeMu);
    oeEnsureDeferredLocked();
    const unsigned long holdId=g_oeHoldHmiId;
    pthread_mutex_unlock(&g_oeMu);
    if(holdId)return holdId;
    if(g_oeOrigGetBestState)
        return ((unsigned long(*)(void*,unsigned,int,int))g_oeOrigGetBestState)(selfBsp,userParam,ignoreZone,trace);
    return 0;
}
static unsigned long oeHookGetBestStateImpl(void* self,unsigned userParam){
    pthread_mutex_lock(&g_oeMu);
    oeEnsureDeferredLocked();
    const unsigned long holdId=g_oeHoldHmiId;
    pthread_mutex_unlock(&g_oeMu);
    if(holdId)return holdId;
    if(g_oeOrigGetBestStateImpl)
        return ((unsigned long(*)(void*,unsigned))g_oeOrigGetBestStateImpl)(self,userParam);
    return 0;
}
static unsigned long oeHookGetBestStateImplBsp(void* selfBsp,unsigned userParam){
    return oeHookGetBestStateImpl((char*)selfBsp-g_oeSvcBspOff,userParam);
}
static void oeHookSvcProvChanged(void*){
    plog("oe hook: CMultimediaOEService::onProvisioningChanged suppressed",0);
}
static void oeHookSvcProvChangedThunk(void* selfProv){
    oeHookSvcProvChanged((char*)selfProv-g_oeSvcProvOff);
}
static void oeHookSelProvChanged(void*){
    pthread_mutex_lock(&g_oeMu);
    oeEnsureDeferredLocked();
    const unsigned long holdId=g_oeHoldHmiId;
    const unsigned long selObj=g_oeSelObj;
    const unsigned long modelQ=g_oeModelQ;
    const unsigned long addFn=g_oeAdd;
    const unsigned long visCmd=g_oeRowVisCmd;
    const long selBase=g_oeSelBase;
    const int cmdId=g_oeCmdId;
    pthread_mutex_unlock(&g_oeMu);

    plog("oe hook: CMultimediaActivitySelection::onProvisioningChanged -> provisioned branch",0);
    if(selObj&&addFn&&selBase>=0&&cmdId>=0&&holdId)
        ((void(*)(unsigned long,int,unsigned long,int))addFn)(selObj+(unsigned long)selBase,cmdId,holdId,0);
    if(modelQ&&visCmd&&cmdId>=0)
        ((void(*)(unsigned long,int,int))visCmd)(modelQ,cmdId,1);
}
static void oeHookSelProvChangedThunk(void* selfProv){
    oeHookSelProvChanged((char*)selfProv-g_oeSelProvOff);
}

// Hook live CHmiApplicationManager singleton (Meyers singleton in .bss, initialized via `movl $vt, addr` = c7 05 addr vt)
// so activateMacroApplication returns to our hold page after PDC when CarPlay / Android Auto was on screen.
// Safe to call under g_oeMu + SIGSEGV guard.
static void oeHookAppMgrLocked(const OeMap* maps,int nmaps){
    if(g_oeAppMgrHooked||!g_oeAppMgrVt)return;
    const unsigned int wantVt=(unsigned int)g_oeAppMgrVt;
    unsigned long mgrObj=0; int hits=0;
    for(int pass=0;pass<2&&hits==0;++pass){
        for(int m=0;m<nmaps;++m){
            if(!maps[m].x)continue;
            const int mainImg=(maps[m].start<0x10000000ULL);
            if((pass==0)!=mainImg)continue;
            const unsigned char* s=(const unsigned char*)(unsigned long)maps[m].start;
            const unsigned char* e=(const unsigned char*)(unsigned long)maps[m].end;
            const unsigned char* p=s;
            while(p+10<=e){
                const unsigned char* hit=(const unsigned char*)memchr(p,0xc7,(size_t)(e-10-p+1));
                if(!hit)break;
                if(hit[1]==0x05&&*(const unsigned int*)(hit+6)==wantVt){
                    const unsigned long addr=*(const unsigned int*)(hit+2);
                    if(addr!=mgrObj){ mgrObj=addr; ++hits; }
                }
                p=hit+1;
            }
        }
    }
    char msg[160];
    if(hits!=1||!mgrObj){
        snprintf(msg,sizeof msg,"oe appMgr: %d singleton site(s) for vt=0x%lx",hits,g_oeAppMgrVt);
        plog(msg,0);
        return;
    }
    int writable=0;
    for(int m=0;m<nmaps;++m){
        if(maps[m].w&&mgrObj>=maps[m].start&&mgrObj+0x20<=maps[m].end){ writable=1; break; }
    }
    if(!writable||*(volatile unsigned int*)mgrObj!=(unsigned int)g_oeAppMgrVt){
        snprintf(msg,sizeof msg,"oe appMgr: singleton 0x%lx not ready (w=%d cur=0x%x)",
                 mgrObj,writable,writable?*(volatile unsigned int*)mgrObj:0u);
        plog(msg,0);
        return;
    }
    const int nMgr=oeCopyVtable(maps,nmaps,g_oeAppMgrVt,g_oeAppMgrVtNew,16);
    if(nMgr<7){
        snprintf(msg,sizeof msg,"oe appMgr: unexpected vtable size %d",nMgr);
        plog(msg,0);
        return;
    }
    g_oeOrigGetActiveApp=g_oeAppMgrVtNew[2+3];
    g_oeOrigActivateMacroApp=g_oeAppMgrVtNew[2+6];
    if(oeInMaps(maps,nmaps,g_oeOrigActivateMacroApp,1)&&oeInMaps(maps,nmaps,g_oeOrigActivateMacroApp+143,1))
        oeDecodeMacroAppIds((const unsigned char*)g_oeOrigActivateMacroApp,144,g_oeMacroApps);
    g_oeAppMgrVtNew[2+3]=(unsigned long)&oeHookGetActiveApp;
    g_oeAppMgrVtNew[2+6]=(unsigned long)&oeHookActivateMacroApplication;
    g_oeAppMgrObj=mgrObj;
    g_oeAppMgrVtOrig=g_oeAppMgrVt;
    *(volatile unsigned int*)mgrObj=(unsigned int)(unsigned long)&g_oeAppMgrVtNew[2];
    g_oeAppMgrHooked=true;
    snprintf(msg,sizeof msg,"oe appMgr: hooked obj=0x%lx (slots=%d, getActive=0x%lx, activateMacro=0x%lx, macroApps=%d,%d,%d)",
             mgrObj,nMgr,g_oeOrigGetActiveApp,g_oeOrigActivateMacroApp,g_oeMacroApps[0],g_oeMacroApps[1],g_oeMacroApps[2]);
    plog(msg,0);
}

// --- iDrive's last screen (LUM, "last user mode"; lum_probe.hpp) -------------------------------------------------------
// Uncoded CarSharing (appType 16) is rewritten by CHmiIntegrator::integrateHmiDescription to Settings (AT 9). When any
// of our pages is on screen at switch-off, CHmiHomeApplication::backupSettingsToKey (LUM_SAVE, "[LUM] Key=%u, AP=%d , AT=%d")
// therefore persists Settings (AT 9) to key profile 0x1a4, and the next boot restores Settings > Control display before
// our plugin loads.
//
// Rather than overriding getAppPos() (whose vtable slot and arity changed between 003_005 and 003_012/003_013) or
// hardcoding Home's EAppType (16 on 003_005, 14 on 003_012/003_013), we decode LUM_SAVE's own built-in
// "[LUM] application %d not storable, storing home instead" branch (lumprobe::decodeSaveFn):
//   - When our plugin should not be persisted, we temporarily swap ONLY vt[g_lumAppSlot] (getActiveApp) to return a
//     stub CHmiApplication whose vt[g_lumAppTypeSlot] (getAppType) returns g_lumNonStorableAt (12 on 003_005, 10 on
//     003_012/003_013). HmiMain3D then takes its own not-storable branch and writes AP=0, AT=<build's native Home>.
//   - Both the primary vtable and the key-profile listener sub-interface (+0x54, slot 1 thunk) are hooked and restored
//     cleanly in oeRestoreVtables() on destroy().
static unsigned long g_lumVtNew[2+64];     // our copy (save slot -> lumHookSave)
static unsigned long g_lumVtForce[2+64];   // during a forced save: ONLY app slot answers our non-storable stub
static unsigned long g_lumOrigSave=0,g_lumVtOrig=0;
static int g_lumSaveSlot=-1,g_lumAppSlot=-1,g_lumAppTypeSlot=-1,g_lumNonStorableAt=-1,g_lumHomeAt=-1;
static bool g_lumDone=false;               // stop retrying LumStart (hooked or permanently gave up)
static int lumFakeNonStorableAt(void*){ return g_lumNonStorableAt; }
static int lumFakeZero(void*){ return 0; }
// 64 slots, all answering 0 except g_lumAppTypeSlot (slot 10: getAppType -> g_lumNonStorableAt).
// Covers getAppType (slot 10) and isSubMenu (slot 30, called before the trace line on 003_012/003_013).
static unsigned long g_lumFakeAppVt[64];
static unsigned long g_lumFakeApp[4];
static void* lumFakeAppGet(void*){ return g_lumFakeApp; }
static void lumHookSave(void* self,int a,unsigned key);
// The save is also reached through another interface of the object (car 2026-12-18: the primary slot was never
// called in hours of driving and several switch-offs; +0x54, slot 1, a thunk "add [esp+4],-0x54; jmp save"):
// those vtables are copied and their slot pointed at lumHookSub*, which undo the offset.
static unsigned long g_lumSubVtNew[2][2+16];
static unsigned long g_lumSubVtOrig[2]={0,0};
static long g_lumSubOff[2]={0,0};
static int g_lumSubCount=0;
static void lumHookSub0(void* sub,int a,unsigned key){ lumHookSave((char*)sub-g_lumSubOff[0],a,key); }
static void lumHookSub1(void* sub,int a,unsigned key){ lumHookSave((char*)sub-g_lumSubOff[1],a,key); }
// a this-adjusting thunk to fn: "83 44 24 04 imm8" (or "81 44 24 04 imm32") then "eb rel8" / "e9 rel32"; returns
// the adjustment (negative) or 0
static long lumThunkTo(const OeMap* m,int n,unsigned long f,unsigned long fn){
    if(!oeInMaps(m,n,f,1)||!oeInMaps(m,n,f+14,1))return 0;
    const unsigned char* c=(const unsigned char*)f;
    long adj=0;int at=0;
    if(c[0]==0x83&&c[1]==0x44&&c[2]==0x24&&c[3]==0x04){adj=(signed char)c[4];at=5;}
    else if(c[0]==0x81&&c[1]==0x44&&c[2]==0x24&&c[3]==0x04){adj=*(const int*)(c+4);at=8;}
    else return 0;
    unsigned long tgt=0;
    if(c[at]==0xeb)tgt=f+at+2+(long)(signed char)c[at+1];
    else if(c[at]==0xe9)tgt=f+at+5+(long)*(const int*)(c+at+1);
    return (tgt==fn&&adj<0)?adj:0;
}
static void lumHookSave(void* self,int a,unsigned key){
    int at=-1;
    {
        void* app=((void*(*)(void*))g_lumVtNew[2+g_lumAppSlot])(self);
        if(app)at=((int(*)(void*))(*(unsigned int**)app)[g_lumAppTypeSlot])(app)&0xffff;
    }
    const long long t=now_ms();
    lumprobe::SaveContext ctx;
    ctx.holdFocused=entry.holdFocused();
    ctx.menuFocused=entry.menuMask!=0;
    ctx.nowMs=t;
    ctx.leftMs=g_lumLeftMs;
    ctx.keyOff=g_keyOff;
    ctx.keyOffMs=g_keyOffMs;
    ctx.activeAt=at;
    ctx.settingsAt=9;
    const bool ours=lumprobe::shouldForceHome(ctx);
    const char* why=ctx.holdFocused?"in front":ctx.menuFocused?"menu in front":ours?"left just before":"not in front";
    char msg[180];
    snprintf(msg,sizeof msg,"lum save: key %u, AT %d, our page %s -> %s",key,at,why,
             ours?"home stored instead (not-storable path)":"stored as iDrive has it");
    plog(msg,0);
    // LUM_SAVE is running under our hook, so any stale fallback kLastOnAa marker is no longer needed.
    unlink(kLastOnAa);
    if(!ours){
        unlink("/var/opt/hmi/data/rw/NbtAndroidAutoRT/lum-home");
        ((void(*)(void*,int,unsigned))g_lumOrigSave)(self,a,key);
        return;
    }
    touch("/var/opt/hmi/data/rw/NbtAndroidAutoRT/lum-home");
    volatile unsigned int* vp=(volatile unsigned int*)self;
    *vp=(unsigned int)(unsigned long)&g_lumVtForce[2];
    ((void(*)(void*,int,unsigned))g_lumOrigSave)(self,a,key);
    *vp=(unsigned int)(unsigned long)&g_lumVtNew[2];
}
// --- forwarded keys (owner 2026-12-23: iDrive's own page flashed for 0.26 .. 1.85 s) -----------------------------------
// While MEDIA, TEL or NAV is ticked (kForwards), keysEvent stands in iDrive's event dispatcher where
// CHmiHomeApplication::controllerEvent was: a key that is forwarded now ends here, everything else goes on to it.
// iDrive then opens no page of its own (kKeysHeld). If one opens all the same, without a tick or on software where
// lumprobe does not know the code: redirectJump, as before.
static lumprobe::KeysInfo g_keys;
static int g_keysSlot=-1;            // enable(bool) in g_lumVtNew
static unsigned long g_keysEnable=0,g_keysApp=0;
static void* g_keysUnit=0;           // the dispatcher of iDrive's own thread (ours have none)
static bool g_keysOurs=false,g_keysRunning=false;
static pthread_mutex_t g_keysMu=PTHREAD_MUTEX_INITIALIZER;
// aligned: the dispatcher takes an odd address for a virtual function's number
static void keysEvent(void* self,const unsigned char* event) __attribute__((aligned(16)));
static void keysEvent(void* self,const unsigned char* event){
    static unsigned held=0;          // its release and its long press end here too
    const unsigned key=*(const unsigned*)(event+0x10);
    if(event[0x14]&&!event[0x1c]){
        const int row=key==4?0:key==6?1:key==7?2:-1;   // iDrive's MEDIA, TEL, NAV; the rows of kForwards
        held=row>=0&&g_keysRunning&&forwardTicked(row)&&(row!=1||access(kTelIdrive,F_OK)!=0)?key:0;
        if(held){g_keyHeldMs=now_ms();plog("forwarded key kept from iDrive: row",row);rearCameraToOurs();}
    }
    if(key!=held)((void(*)(void*,const unsigned char*))(unsigned long)g_keys.handler)(self,event);
}
// under g_keysMu. The dispatcher locks its list and calls from a copy of it; ours in before BMW's goes, so that the
// event type never has no handler
static void keysSwap(bool ours){
    if(!g_keysUnit||ours==g_keysOurs||!*((const unsigned char*)g_lumObj+g_keys.flag))return;
    const unsigned long bmwFn=g_keys.handler,ourFn=(unsigned long)&keysEvent;
    typedef void (*Change)(void*,unsigned long,unsigned long,int,unsigned,unsigned);
    const unsigned type=*(const unsigned short*)(unsigned long)g_keys.type;
    ((Change)(*(unsigned int**)g_keysUnit)[9])(g_keysUnit,g_lumObj,ours?ourFn:bmwFn,0,type,0xffff);
    ((Change)(*(unsigned int**)g_keysUnit)[10])(g_keysUnit,g_lumObj,ours?bmwFn:ourFn,0,type,0xffff);
    g_keysOurs=ours;
    if(ours)touch(kKeysHeld);else unlink(kKeysHeld);
    plog(ours?"forwarded keys: iDrive no longer gets them":"forwarded keys: all back to iDrive",0);
}
static void keysEnableHook(void* self,int on){   // iDrive adds or removes its own handler: that one, then
    pthread_mutex_lock(&g_keysMu);
    keysSwap(false);
    g_keysUnit=((void*(*)())(unsigned long)g_keys.unit)();
    ((void(*)(void*,int))g_keysEnable)(self,on);
    pthread_mutex_unlock(&g_keysMu);
}
// iDrive's thread too, at every page change: it may have added its handler before we came
static void* keysAppHook(void* self){
    if(!g_keysUnit)g_keysUnit=((void*(*)())(unsigned long)g_keys.unit)();
    return ((void*(*)(void*))g_keysApp)(self);
}
static void keysPoll(bool running){   // every 250 ms; the ticks every 2 s
    static long long next=0;
    g_keysRunning=running;
    if(g_keysSlot<0||now_ms()<next)return;
    next=now_ms()+2000;
    pthread_mutex_lock(&g_keysMu);
    keysSwap(forwardTicked(0)||forwardTicked(1)||forwardTicked(2));
    pthread_mutex_unlock(&g_keysMu);
}
// g_lumVtNew: n slots, before it goes into the object
static void keysFind(const OeMap* maps,int nmaps,int n){
    for(int s=0;s<n;++s){
        const unsigned long f=g_lumVtNew[2+s];
        if(!oeInMaps(maps,nmaps,f+lumprobe::kKeysCode-1,1)||!lumprobe::decodeKeys((const unsigned char*)f,(unsigned int)f,&g_keys))continue;
        if(!oeInMaps(maps,nmaps,g_keys.handler,1)||!oeInMaps(maps,nmaps,g_keys.handler+lumprobe::kHandlerCode-1,1)||
           !oeInMaps(maps,nmaps,g_keys.unit,1)||!oeInMaps(maps,nmaps,g_keys.type,0)||
           !lumprobe::keysHandler((const unsigned char*)(unsigned long)g_keys.handler))break;
        g_keysSlot=s;
        g_keysEnable=f;
        g_lumVtNew[2+s]=(unsigned long)&keysEnableHook;
        g_keysApp=g_lumVtNew[2+g_lumAppSlot];
        g_lumVtNew[2+g_lumAppSlot]=(unsigned long)&keysAppHook;
        break;
    }
    plog(g_keysSlot<0?"forwarded keys: not this software, undone with BACK":"forwarded keys: iDrive's handler found, slot",g_keysSlot);
}
static void pageFind(const OeMap* maps,int nmaps,int n){
    for(int s=0;s<n&&!g_pageEvent;++s){
        const unsigned long f=g_lumVtNew[2+s];
        if(oeInMaps(maps,nmaps,f+lumprobe::kPageCode-1,1)&&lumprobe::decodePage((const unsigned char*)f,(unsigned int)f,&g_page)&&
           oeInMaps(maps,nmaps,g_page.manager,1))g_pageEvent=f;
    }
    plog(g_pageEvent?"active application: iDrive's function found":"active application: not this software, side view and night vision stay as they are",0);
}

// under g_oeMu and the SIGSEGV guard
static void lumHookLocked(const OeMap* maps,int nmaps){
    if(g_lumDone)return;
    char msg[240];
    const unsigned long sKey=oeFindStr(maps,nmaps,"[LUM] Key=%u, AP=%d , AT=%d");
    const unsigned long sHome=oeFindStr(maps,nmaps,"[LUM] application %d not storable, storing home instead");
    if(!sKey||!sHome){snprintf(msg,sizeof msg,"lum: strings %lx %lx, not this software",sKey,sHome);plog(msg,0);g_lumDone=true;return;}
    const unsigned long siteKey=oeFindPushSite(maps,nmaps,sKey);
    unsigned long fn=0;
    if(siteKey)for(unsigned long p=siteKey;p+128>siteKey&&p>3;--p){ if(oeIsFunc(p)){fn=p;break;} }
    unsigned long siteHome=0;
    if(fn&&oeInMaps(maps,nmaps,fn+400,1))
        for(unsigned long p=siteKey;p<fn+360;++p) if(*(unsigned char*)p==0x68&&*(unsigned int*)(p+1)==(unsigned int)sHome){siteHome=p;break;}
    // typeinfo: its name "19CHmiHomeApplication" (car 2026-12-17: right after other data, not after a NUL; not the tail
    // of a longer name such as P19...: the byte before is no letter / digit / '_'), and a read-only word pointing at that
    // name, the typeinfo starting 4 bytes before the word
    unsigned long ti=0,vt=0;
    {
        static const char kName[]="19CHmiHomeApplication";
        for(int i=0;i<nmaps&&!ti;++i){
            if(maps[i].w||maps[i].start>=0x10000000ULL)continue;
            const unsigned char* b=(const unsigned char*)(unsigned long)maps[i].start;
            const unsigned char* e=(const unsigned char*)(unsigned long)maps[i].end;
            for(const unsigned char* p=b+1;p<e&&!ti;){
                const unsigned char* hit=oeFindBytes(p,e,(const unsigned char*)kName,sizeof kName);
                if(!hit)break;
                p=hit+1;
                const unsigned char c=hit[-1];
                if((c>='0'&&c<='9')||(c>='A'&&c<='Z')||(c>='a'&&c<='z')||c=='_')continue;
                for(int j=0;j<nmaps&&!ti;++j){
                    if(maps[j].w||maps[j].start>=0x10000000ULL)continue;
                    for(unsigned long q=(unsigned long)maps[j].start+4;q+4<=(unsigned long)maps[j].end;q+=4)
                        if(*(unsigned int*)q==(unsigned int)(unsigned long)hit){ti=q-4;break;}
                }
            }
        }
    }
    // the primary vtable: offset-to-top 0, then the typeinfo, then the slots, one of them the save
    for(int i=0;i<nmaps&&ti&&!vt;++i){
        if(maps[i].w||maps[i].start>=0x10000000ULL)continue;
        for(unsigned long p=(unsigned long)maps[i].start;p+16<=(unsigned long)maps[i].end&&!vt;p+=4){
            if(*(unsigned int*)p!=0||*(unsigned int*)(p+4)!=(unsigned int)ti)continue;
            for(int s=0;s<64&&oeInRodata(maps,nmaps,p+8+4*s+3);++s)
                if(*(unsigned int*)(p+8+4*s)==(unsigned int)fn){vt=p+8;g_lumSaveSlot=s;break;}
        }
    }
    if(!fn||!siteHome||!vt){snprintf(msg,sizeof msg,"lum: save fn 0x%lx (home push 0x%lx), typeinfo 0x%lx, vtable 0x%lx: not found",fn,siteHome,ti,vt);plog(msg,0);g_lumDone=true;return;}
    lumprobe::SaveInfo info;
    bool decoded=lumprobe::decodeSaveFn((const unsigned char*)fn,400,(size_t)(siteKey-fn),(size_t)(siteHome-fn),&info);
    if(decoded&&info.tableVa!=0){
        const size_t tlen=(size_t)info.tableMaxOff+1;
        if(!oeInRodata(maps,nmaps,info.tableVa)||!oeInRodata(maps,nmaps,info.tableVa+(unsigned long)tlen-1)||
           !lumprobe::resolveNonStorableFromTable(&info,(const unsigned char*)(unsigned long)info.tableVa,tlen))
            decoded=false;
    }
    if(!decoded){
        snprintf(msg,sizeof msg,"lum: could not decode save fn 0x%lx (key +%lu, home +%lu)",fn,(unsigned long)(siteKey-fn),(unsigned long)(siteHome-fn));
        plog(msg,0);
        g_lumDone=true;
        return;
    }
    g_lumAppSlot=info.appSlot;
    g_lumAppTypeSlot=info.appTypeSlot;
    g_lumNonStorableAt=info.nonStorableAt;
    g_lumHomeAt=info.homeAt;
    // the live object: primary vtable pointer, then a secondary one whose header says -4 / the same typeinfo
    unsigned long obj=0;int hits=0;
    for(int m=0;m<nmaps;++m){
        if(!maps[m].w)continue;
        const unsigned int* cur=(const unsigned int*)(unsigned long)maps[m].start;
        const unsigned int* end=(const unsigned int*)(unsigned long)((maps[m].end-8)&~3ULL);
        for(;cur<end;++cur){
            if(*cur!=(unsigned int)vt)continue;
            const unsigned long v2=cur[1];
            if(oeInRodata(maps,nmaps,v2-8)&&*(int*)(v2-8)==-4&&*(unsigned int*)(v2-4)==(unsigned int)ti){obj=(unsigned long)cur;++hits;}
        }
    }
    const int n=oeCopyVtable(maps,nmaps,vt,g_lumVtNew,64);
    if(hits!=1||n<=g_lumSaveSlot||g_lumAppSlot<0||n<=g_lumAppSlot||g_lumAppTypeSlot<0||g_lumAppTypeSlot>=64){
        snprintf(msg,sizeof msg,"lum: object hits %d, slots %d (save %d, app %d, typeSlot %d): not hooked yet",
                 hits,n,g_lumSaveSlot,g_lumAppSlot,g_lumAppTypeSlot);
        plog(msg,0);
        if(hits>1||n<=g_lumSaveSlot||g_lumAppSlot<0||n<=g_lumAppSlot)g_lumDone=true;   // ambiguous: leave iDrive alone
        return;
    }
    keysFind(maps,nmaps,n);
    pageFind(maps,nmaps,n);
    memcpy(g_lumVtForce,g_lumVtNew,sizeof g_lumVtNew);
    for(int i=0;i<64;++i)g_lumFakeAppVt[i]=(unsigned long)&lumFakeZero;
    g_lumFakeAppVt[g_lumAppTypeSlot]=(unsigned long)&lumFakeNonStorableAt;
    g_lumFakeApp[0]=(unsigned long)g_lumFakeAppVt;
    g_lumVtForce[2+g_lumAppSlot]=(unsigned long)&lumFakeAppGet;
    g_lumOrigSave=g_lumVtNew[2+g_lumSaveSlot];
    g_lumVtNew[2+g_lumSaveSlot]=(unsigned long)&lumHookSave;
    g_lumVtForce[2+g_lumSaveSlot]=g_lumOrigSave;
    g_lumObj=obj;
    g_lumVtOrig=vt;
    *(volatile unsigned int*)obj=(unsigned int)(unsigned long)&g_lumVtNew[2];
    // the other interfaces of the class (offset-to-top < 0, the same typeinfo) whose slot is a thunk to the save
    g_lumSubCount=0;
    for(int i=0;i<nmaps&&g_lumSubCount<2;++i){
        if(maps[i].w||maps[i].start>=0x10000000ULL)continue;
        for(unsigned long p=(unsigned long)maps[i].start;p+16<=(unsigned long)maps[i].end&&g_lumSubCount<2;p+=4){
            const int top=*(int*)p;
            if(top>=0||top<-0x1000||*(unsigned int*)(p+4)!=(unsigned int)ti)continue;
            const unsigned long sv=p+8;
            const unsigned long subObj=obj+(unsigned long)(-top);
            if(*(volatile unsigned int*)subObj!=(unsigned int)sv)continue;   // not this object's interface there
            for(int s=0;s<16&&oeInRodata(maps,nmaps,sv+4*s+3);++s){
                const unsigned long f=*(unsigned int*)(sv+4*s);
                if(lumThunkTo(maps,nmaps,f,fn)!=top)continue;
                const int k=g_lumSubCount;
                const int cnt=oeCopyVtable(maps,nmaps,sv,g_lumSubVtNew[k],16);
                if(cnt<=s)break;
                g_lumSubOff[k]=-top;
                g_lumSubVtOrig[k]=sv;
                g_lumSubVtNew[k][2+s]=k==0?(unsigned long)&lumHookSub0:(unsigned long)&lumHookSub1;
                *(volatile unsigned int*)subObj=(unsigned int)(unsigned long)&g_lumSubVtNew[k][2];
                ++g_lumSubCount;
                snprintf(msg,sizeof msg,"lum: hooked the save in the interface at +0x%x (vtable 0x%lx, slot %d of %d)",-top,sv,s,cnt);
                plog(msg,0);
                break;
            }
        }
    }
    g_lumDone=true;
    g_lumActive=(g_lumSubCount>0);
    if(g_lumActive)unlink(kLastOnAa);   // LUM hook covers switch-off cleanly; clear any early-boot fallback marker
    snprintf(msg,sizeof msg,"lum: hooked CHmiHomeApplication 0x%lx (vtable 0x%lx, %d slots; save %d = 0x%lx, app %d, typeSlot %d, nonStorable %d, home %d, subs %d)",
             obj,vt,n,g_lumSaveSlot,g_lumOrigSave,g_lumAppSlot,g_lumAppTypeSlot,g_lumNonStorableAt,g_lumHomeAt,g_lumSubCount);
    plog(msg,0);
}
// is the car coded so (BMW's name of a parameter's value)? 1 yes, 0 no, -1 not known
static int oeCoded(const OeMap* m,int n,const char* value){
    const unsigned int name=(unsigned int)oeFindStr(m,n,value);
    for(int i=0;name&&i<n;++i){
        if(!m[i].w||m[i].start>=0x10000000ULL)continue;
        for(unsigned long p=(unsigned long)m[i].start;p+sizeof(CodingRow)<=(unsigned long)m[i].end;p+=4){
            const CodingRow& r=*(const CodingRow*)p;
            if(r.name!=name||!r.data||!oeInMaps(m,n,r.data,0)||!oeInMaps(m,n,r.data+r.len-1,0))continue;
            const int c=codingRow(r,(const unsigned char*)(unsigned long)r.data);
            if(c>=0)return c;
        }
    }
    return -1;
}
// A car coded without a camera and without a parking display shows nothing in reverse: nbt_decoder then leaves the
// picture on (discussion 266, a MINI F56: black for 1 s at every R). Not known: as in a car that has them.
// And which cluster iDrive's navigation draws for (KOMBI_AUFLOESUNG, it does not ask the cluster): nbt_cluster follows it.
static void codingLocked(const OeMap* m,int n){
    static bool known=false;   // the search for iDrive's home application is repeated until it is there
    if(known)return;
    const int cam=oeCoded(m,n,"va_CAMERA_SYSTEM_none"),rv=oeCoded(m,n,"va_MACRO_RV_C_nicht_aktiv"),pdc=oeCoded(m,n,"va_MACRO_PDC_nicht_aktiv"),
              k6wa=oeCoded(m,n,"va_KOMBI_AUFLOESUNG_nicht_aktiv");
    known=cam>=0&&rv>=0&&pdc>=0&&k6wa>=0;
    char msg[120];
    snprintf(msg,sizeof msg,"coding: no camera %d, no rear view %d, no parking display %d, 6WA navigation %d",cam,rv,pdc,k6wa);
    plog(msg,0);
    g_noCamera=cam==1&&rv==1;
    if(g_noCamera&&pdc==1)touch("/fs/ram3/nbt-aa-no-reverse-view");
    if(k6wa==1)touch("/fs/ram3/nbt-aa-kombi-6wa");
}
static void lumTryHook(){
    pthread_mutex_lock(&g_oeMu);
    if(g_lumDone){pthread_mutex_unlock(&g_oeMu);return;}
    static OeMap maps[1024];
    const int nmaps=oeMaps(maps,1024);
    if(nmaps){
        struct sigaction sa,old; memset(&sa,0,sizeof sa); sa.sa_handler=oeSegvGuard; sigaction(SIGSEGV,&sa,&old);
        if(sigsetjmp(g_oeJump,1)==0){ lumHookLocked(maps,nmaps); codingLocked(maps,nmaps); }
        else { plog("lum: memory fault while looking, left alone",0); g_lumDone=true; }
        sigaction(SIGSEGV,&old,0);
    }
    pthread_mutex_unlock(&g_oeMu);
}

// Find live CMultimediaActivitySelection & CMultimediaOEService on the heap, swap their vtable pointers to our .data
// vtables, and show the OE row immediately. Safe to retry until both objects exist.
static void oeTakeoverAttempt(){
    pthread_mutex_lock(&g_oeMu);
    if(g_oeHooked&&(!g_oeAppMgrVt||g_oeAppMgrHooked)){ pthread_mutex_unlock(&g_oeMu); return; }
    const long long t0=now_ms();
    if(!oeResolve()){ pthread_mutex_unlock(&g_oeMu); return; }
    static OeMap maps[1024];
    const int nmaps=oeMaps(maps,1024);
    if(!nmaps){ pthread_mutex_unlock(&g_oeMu); return; }
    char msg[240];
    struct sigaction sa,old; memset(&sa,0,sizeof sa); sa.sa_handler=oeSegvGuard; sigaction(SIGSEGV,&sa,&old);
    if(sigsetjmp(g_oeJump,1)==0){
        if(!g_oeAppMgrHooked&&g_oeAppMgrVt) oeHookAppMgrLocked(maps,nmaps);
        unsigned long selObj=0,svcObj=0;
        const unsigned long selNeed=(unsigned long)(g_oeSelProvOff+4>g_oeSelEnd?g_oeSelProvOff+4:g_oeSelEnd);
        const unsigned long svcNeed=(unsigned long)(g_oeSvcProvOff+4>g_oeSvcBspOff+4?g_oeSvcProvOff+4:g_oeSvcBspOff+4);
        const unsigned int selVt=(unsigned int)g_oeSelVt;
        const unsigned int svcVt=(unsigned int)g_oeSvcVt;
        for(int m=0;m<nmaps&&!g_oeHooked&&(!selObj||!svcObj);++m){
            if(!maps[m].w)continue;
            const unsigned int* cur=(const unsigned int*)(unsigned long)maps[m].start;
            const unsigned int* end=(const unsigned int*)(unsigned long)(maps[m].end&~3ULL);
            for(;cur<end&&(!selObj||!svcObj);++cur){
                const unsigned int w=*cur;
                if(w!=selVt&&w!=svcVt)continue;
                const unsigned long long p=(unsigned long long)(unsigned long)cur;
                if(!selObj&&w==selVt&&p+selNeed<=maps[m].end){
                    const unsigned long vBase=*(volatile unsigned int*)(p+(unsigned long)g_oeSelBase);
                    const unsigned long vProv=*(volatile unsigned int*)(p+(unsigned long)g_oeSelProvOff);
                    if(oeInRodata(maps,nmaps,vBase)&&oeInRodata(maps,nmaps,vBase-8)&&
                       *(unsigned int*)(vBase-4)==g_oeSelTi&&*(int*)(vBase-8)==-(int)g_oeSelBase&&
                       oeInRodata(maps,nmaps,vProv)&&oeInRodata(maps,nmaps,vProv-8)&&
                       *(unsigned int*)(vProv-4)==g_oeSelTi&&*(int*)(vProv-8)==-(int)g_oeSelProvOff){
                        selObj=(unsigned long)p;
                    }
                } else if(!svcObj&&w==svcVt&&p+svcNeed<=maps[m].end){
                    const unsigned long vBsp=*(volatile unsigned int*)(p+(unsigned long)g_oeSvcBspOff);
                    const unsigned long vProv=*(volatile unsigned int*)(p+(unsigned long)g_oeSvcProvOff);
                    if(oeInRodata(maps,nmaps,vBsp)&&oeInRodata(maps,nmaps,vBsp-8)&&
                       *(unsigned int*)(vBsp-4)==g_oeSvcTi&&*(int*)(vBsp-8)==-(int)g_oeSvcBspOff&&
                       oeInRodata(maps,nmaps,vProv)&&oeInRodata(maps,nmaps,vProv-8)&&
                       *(unsigned int*)(vProv-4)==g_oeSvcTi&&*(int*)(vProv-8)==-(int)g_oeSvcProvOff){
                        svcObj=(unsigned long)p;
                    }
                }
            }
        }
        if(!g_oeHooked){
            snprintf(msg,sizeof msg,"oe takeover: selObj=0x%lx svcObj=0x%lx",selObj,svcObj);
            plog(msg,0);
        }
        if(!g_oeHooked&&selObj&&svcObj){
            // Locate Multimedia list widget P and its CHmiDefaultTableModel Q inside CHmiSelectionActivityBase
            static const int kWindow=64;
            unsigned long Q=0; long pAt=-1,qAt=-1; int pHits=0;
            for(long o=g_oeSelBase;o<g_oeSelEnd;o+=4){
                const unsigned long x=*(volatile unsigned int*)(selObj+(unsigned long)o);
                const unsigned long xti=oeClassTi(maps,nmaps,x);
                if(!xti||oeBaseOffset(maps,nmaps,xti,"12CHmiUIObject",0,0,-1,NULL)<0)continue;
                long at=-1;
                const unsigned long y=oeModelIn(maps,nmaps,x,kWindow,&at);
                if(!y)continue;
                ++pHits; Q=y; pAt=o; qAt=at;
            }
            snprintf(msg,sizeof msg,"oe takeover: list P=+0x%lx (%d hit(s)) model Q=0x%lx (P+0x%lx)",pAt,pHits,Q,qAt);
            plog(msg,0);
            if(pHits==1&&Q){
                const unsigned long svcBspOrig=*(volatile unsigned int*)(svcObj+(unsigned long)g_oeSvcBspOff);
                const unsigned long svcProvOrig=*(volatile unsigned int*)(svcObj+(unsigned long)g_oeSvcProvOff);
                const unsigned long selProvOrig=*(volatile unsigned int*)(selObj+(unsigned long)g_oeSelProvOff);
                const unsigned long selConnOrig=(g_oeSelConnOff>=0)?*(volatile unsigned int*)(selObj+(unsigned long)g_oeSelConnOff):0;

                const int nSvc=oeCopyVtable(maps,nmaps,g_oeSvcVt,g_oeSvcVtNew,64);
                const int nSvcBsp=oeCopyVtable(maps,nmaps,svcBspOrig,g_oeSvcBspVtNew,32);
                const int nSvcProv=oeCopyVtable(maps,nmaps,svcProvOrig,g_oeSvcProvVtNew,16);
                const int nSel=oeCopyVtable(maps,nmaps,g_oeSelVt,g_oeSelVtNew,128);
                const int nSelProv=oeCopyVtable(maps,nmaps,selProvOrig,g_oeSelProvVtNew,16);
                const int nSelConn=selConnOrig?oeCopyVtable(maps,nmaps,selConnOrig,g_oeSelConnVtNew,8):0;

                // Match primary slots from secondary thunks (fallback to verified ABI slots 3, 24, 19, 78)
                const int sReq=oeFindSlot(&g_oeSvcVtNew[2],nSvc,oeThunkTarget(maps,nmaps,g_oeSvcBspVtNew[2+3]),3);
                const int sBest=oeFindSlot(&g_oeSvcVtNew[2],nSvc,oeThunkTarget(maps,nmaps,g_oeSvcBspVtNew[2+8]),24);
                const int sSvcProv=oeFindSlot(&g_oeSvcVtNew[2],nSvc,oeThunkTarget(maps,nmaps,g_oeSvcProvVtNew[2+0]),19);
                const int sSelProv=oeFindSlot(&g_oeSelVtNew[2],nSel,oeThunkTarget(maps,nmaps,g_oeSelProvVtNew[2+0]),78);
                const int sSelConn0=(nSelConn>=2)?oeFindSlot(&g_oeSelVtNew[2],nSel,oeThunkTarget(maps,nmaps,g_oeSelConnVtNew[2+0]),-1):-1;
                const int sSelConn1=(nSelConn>=2)?oeFindSlot(&g_oeSelVtNew[2],nSel,oeThunkTarget(maps,nmaps,g_oeSelConnVtNew[2+1]),-1):-1;

                if(nSvc>sBest&&nSvcBsp>8&&nSvcProv>=1&&nSel>sSelProv&&nSelProv>=1&&
                   sReq>=0&&sBest>=0&&sSvcProv>=0&&sSelProv>=0){
                    g_oeOrigGetBestState=g_oeSvcBspVtNew[2+0];
                    g_oeOrigGetBestStateImpl=g_oeSvcVtNew[2+sBest];
                    const int sAudioCmd=(g_oeAudioCmdSlot>=0&&g_oeAudioCmdSlot<nSel)?g_oeAudioCmdSlot:(nSel>66?66:-1);
                    const unsigned long audioFn=(sAudioCmd>=0)?g_oeSelVtNew[2+sAudioCmd]:0;
                    g_oeGetAudioCmdFn=(audioFn&&oeIsFunc(audioFn))?audioFn:0;
                    // Extract first 3 direct calls from getCommandIdForCurrentAudioSource:
                    //   getAudioDev(selObj + selCtxOff), getActiveAudioSource(dev, 0), isMultimediaAudioSource(dev, src)
                    if(g_oeGetAudioCmdFn&&oeInMaps(maps,nmaps,g_oeGetAudioCmdFn+63,1)){
                        unsigned long f[3]={0,0,0}; int fi=0;
                        const unsigned char* cp=(const unsigned char*)g_oeGetAudioCmdFn;
                        for(int k=0;k<58&&fi<3;){
                            if(cp[k]==0xe8){
                                const unsigned long tgt=(unsigned long)(cp+k+5)+(unsigned long)(*(const int*)(cp+k+1));
                                if(oeInMaps(maps,nmaps,tgt,1)&&oeInMaps(maps,nmaps,tgt+2,1)&&oeIsFunc(tgt)){
                                    f[fi++]=tgt; k+=5; continue;
                                }
                            }
                            ++k;
                        }
                        if(fi==3){ g_oeGetAudioDevFn=f[0]; g_oeGetActiveSrcFn=f[1]; g_oeIsMmSrcFn=f[2]; }
                    }

                    // Patch replacement vtables in our .data section
                    g_oeSvcVtNew[2+sReq]=(unsigned long)&oeHookRequestBestState;
                    g_oeSvcVtNew[2+sBest]=(unsigned long)&oeHookGetBestStateImpl;
                    g_oeSvcVtNew[2+sSvcProv]=(unsigned long)&oeHookSvcProvChanged;

                    g_oeSvcBspVtNew[2+0]=(unsigned long)&oeHookGetBestState;
                    g_oeSvcBspVtNew[2+3]=(unsigned long)&oeHookRequestBestStateBsp;
                    g_oeSvcBspVtNew[2+8]=(unsigned long)&oeHookGetBestStateImplBsp;

                    g_oeSvcProvVtNew[2+0]=(unsigned long)&oeHookSvcProvChangedThunk;

                    g_oeSelVtNew[2+sSelProv]=(unsigned long)&oeHookSelProvChanged;
                    g_oeSelProvVtNew[2+0]=(unsigned long)&oeHookSelProvChangedThunk;
                    if(nSelConn>=2&&sSelConn0>=0&&sSelConn1>=0){
                        g_oeOrigOnConn0=g_oeSelVtNew[2+sSelConn0];
                        g_oeOrigOnConn1=g_oeSelVtNew[2+sSelConn1];
                        g_oeSelVtNew[2+sSelConn0]=(unsigned long)&oeHookOnConn0;
                        g_oeSelVtNew[2+sSelConn1]=(unsigned long)&oeHookOnConn1;
                        g_oeSelConnVtNew[2+0]=(unsigned long)&oeHookOnConn0Thunk;
                        g_oeSelConnVtNew[2+1]=(unsigned long)&oeHookOnConn1Thunk;
                        g_oeSelConnVtOrig=selConnOrig;
                    }

                    g_oeSelObj=selObj;
                    g_oeSvcObj=svcObj;
                    g_oeModelQ=Q;
                    g_oeSvcVtOrig=g_oeSvcVt;
                    g_oeSvcBspVtOrig=svcBspOrig;
                    g_oeSvcProvVtOrig=svcProvOrig;
                    g_oeSelVtOrig=g_oeSelVt;
                    g_oeSelProvVtOrig=selProvOrig;

                    // Swap vtable pointers on the live heap objects
                    *(volatile unsigned int*)svcObj=(unsigned int)(unsigned long)&g_oeSvcVtNew[2];
                    *(volatile unsigned int*)(svcObj+(unsigned long)g_oeSvcBspOff)=(unsigned int)(unsigned long)&g_oeSvcBspVtNew[2];
                    *(volatile unsigned int*)(svcObj+(unsigned long)g_oeSvcProvOff)=(unsigned int)(unsigned long)&g_oeSvcProvVtNew[2];
                    *(volatile unsigned int*)selObj=(unsigned int)(unsigned long)&g_oeSelVtNew[2];
                    *(volatile unsigned int*)(selObj+(unsigned long)g_oeSelProvOff)=(unsigned int)(unsigned long)&g_oeSelProvVtNew[2];
                    if(g_oeSelConnVtOrig)
                        *(volatile unsigned int*)(selObj+(unsigned long)g_oeSelConnOff)=(unsigned int)(unsigned long)&g_oeSelConnVtNew[2];
                    g_oeHooked=true;

                    // Show the OE row immediately (command id 4 stays intact for native audio-source tick)
                    ((void(*)(unsigned long,int,int))g_oeRowVisCmd)(Q,g_oeCmdId,1);
                    snprintf(msg,sizeof msg,"oe takeover: vtables swapped (svc=%d bsp=%d prov=%d sel=%d selProv=%d conn=%d slots=%d,%d,%d,%d connSlots=%d,%d audioFn=0x%lx), row visible (%lld ms)",
                             nSvc,nSvcBsp,nSvcProv,nSel,nSelProv,nSelConn,sReq,sBest,sSvcProv,sSelProv,sSelConn0,sSelConn1,g_oeGetAudioCmdFn,now_ms()-t0);
                    plog(msg,0);

                    // When Audio source = F6 (Online Entertainment 2 / OE_2) is active, also register OE_2 with
                    // CHmiBestStateService via CBestStateProviderAbstract::registerForAudioSource (slot 9). On the front
                    // head unit (display zone 1) HmiMain3D only registers OE_1 (F3) at startup (OE_2 is normally RSE
                    // left), even though isMultimediaAudioSource / isOnlineEntertainmentAudioSource already accept OE_2.
                    if(g_oeAudioF6==1&&!g_oeF6Registered){
                        unsigned long isOeFn=0;
                        int oe1=-1,oeCnt=0;
                        const unsigned long regFn=(nSvcBsp>16)?g_oeSvcBspVtNew[2+9]:0;
                        if(g_oeGetAudioCmdFn&&oeInMaps(maps,nmaps,g_oeGetAudioCmdFn+255,1))
                            isOeFn=oeDecodeIsOeAudioSrcFn((const unsigned char*)g_oeGetAudioCmdFn,256,g_oeGetAudioCmdFn,g_oeCmdId);
                        if(isOeFn&&oeInMaps(maps,nmaps,isOeFn,1)&&oeInMaps(maps,nmaps,isOeFn+39,1))
                            oeDecodeOeAudioSourceBase((const unsigned char*)isOeFn,40,&oe1,&oeCnt);
                        if(oe1>0&&oeCnt>=2&&regFn&&oeInMaps(maps,nmaps,regFn,1)&&oeInMaps(maps,nmaps,regFn+39,1)&&
                           oeIsBspRegisterAudioSrcFn((const unsigned char*)regFn,40)){
                            const int oe2=oe1+1;
                            const unsigned char ok=((unsigned char(*)(unsigned long,int))regFn)(svcObj+(unsigned long)g_oeSvcBspOff,oe2);
                            g_oeF6Registered=true;
                            snprintf(msg,sizeof msg,"oe takeover: registered F6 (EAudioSource %d, OE_1=%d cnt=%d, isOe=0x%lx, regFn=0x%lx) with CHmiBestStateService (ok=%d)",
                                     oe2,oe1,oeCnt,isOeFn,regFn,ok?1:0);
                            plog(msg,0);
                        } else {
                            snprintf(msg,sizeof msg,"oe takeover: F6 BestState registration skipped (isOe=0x%lx oe1=%d cnt=%d nSvcBsp=%d regFn=0x%lx)",
                                     isOeFn,oe1,oeCnt,nSvcBsp,regFn);
                            plog(msg,0);
                        }
                    }
                } else {
                    snprintf(msg,sizeof msg,"oe takeover: unexpected vtable sizes (%d,%d,%d,%d,%d) slots (%d,%d,%d,%d)",
                             nSvc,nSvcBsp,nSvcProv,nSel,nSelProv,sReq,sBest,sSvcProv,sSelProv);
                    plog(msg,0);
                }
            }
        }
    } else {
        plog("oe takeover: fault while scanning/swapping",0);
    }
    sigaction(SIGSEGV,&old,NULL);
    pthread_mutex_unlock(&g_oeMu);
}

// --- BMW's speed lock (Australia, Hong Kong, Taiwan) -------------------------------------------------------------------
// While iDrive takes an app in it asks CSpecialAppsHelper::getPreventSpeedLock whether to leave it out of the lock, and BMW's
// answer is yes for its own SecurityMenu only; every other app goes black there while driving. Ours gets a yes as well. The
// question comes once, so this is in place before our PluginApp exists; the helper is made earlier, by CHmiGenMain.
static unsigned long g_lockVtNew[2+32],g_lockObj=0,g_lockVtOrig=0,g_lockOrig=0;
static bool lockHook(unsigned long self,unsigned long app){
    static const char kOurs[]="NbtAndroidAuto";
    const unsigned long s=app?((unsigned long(*)(unsigned long))(unsigned long)(*(unsigned int*)(*(unsigned int*)app+12)))(app):0;
    if(s&&*(unsigned int*)(s+20)==sizeof kOurs-1){   // a CHmiString (oeReadHmiString), its text elsewhere from 8 characters on
        const unsigned short* t=(const unsigned short*)(unsigned long)*(unsigned int*)(s+4);
        size_t i=0;
        while(i<sizeof kOurs-1&&t[i]==kOurs[i])++i;
        if(i==sizeof kOurs-1)return true;
    }
    return ((bool(*)(unsigned long,unsigned long))g_lockOrig)(self,app);
}
// iDrive reads its rules file once, when it builds the first page of any app. With another plug-in before ours that was the
// car's own file, without our page's rule (rulesLink). BMW's CRuleMaster reads again when the byte at 20 is 0 and keeps what it
// has. On 2012 software it reads as it is made and has no such byte: not found, left alone.
static void rulesAgain(const OeMap* maps,int n){
    static const unsigned char kGet[]={0x55,0x89,0xe5,0x53,0x83,0xec,0x04,0x83,0x3d};   // the function that makes it on first use
    for(int m=0;m<n;++m){
        const unsigned char* p=(const unsigned char*)(unsigned long)maps[m].start,*e=(const unsigned char*)(unsigned long)maps[m].end;
        if(!maps[m].x||maps[m].start>=0x10000000ULL)continue;
        for(;(p=oeFindBytes(p,e-24,kGet,sizeof kGet))!=0;++p){
            if(p[13]||p[14]!=0x75||memcmp(p+16,"\x83\xec\x0c\x6a\x18\xe8",6))continue;
            const unsigned long at=*(const unsigned int*)(p+9),obj=oeInMaps(maps,n,at,0)?*(unsigned int*)at:0;
            const unsigned long vt=oeInMaps(maps,n,obj,0)?*(unsigned int*)obj:0,ti=oeInRodata(maps,n,vt-4)?*(unsigned int*)(vt-4):0;
            const unsigned long name=oeInRodata(maps,n,ti)?*(unsigned int*)(ti+4):0;
            if(!oeInRodata(maps,n,name)||strcmp((const char*)name,"11CRuleMaster"))continue;
            volatile unsigned char* const read=(volatile unsigned char*)(obj+20);
            for(int i=0;i<50&&!*read;++i)usleep(20000);   // reading right now: until it is through
            *read=0;
            plog("rules: another app came first, iDrive reads them again",0);
            return;
        }
    }
}
static bool speedLockTry(){   // false: a memory fault
    const long long t0=now_ms();
    OeMap* maps=(OeMap*)malloc(1024*sizeof *maps);
    if(!maps)return true;
    volatile bool done=false;
    pthread_mutex_lock(&g_oeMu);
    const int n=oeMaps(maps,1024);
    struct sigaction sa,old; memset(&sa,0,sizeof sa); sa.sa_handler=oeSegvGuard; sigaction(SIGSEGV,&sa,&old);
    if(sigsetjmp(g_oeJump,1)==0){
        const unsigned long name=oeFindStr(maps,n,"18CSpecialAppsHelper"),vt=name?oeVtableByRtti(maps,n,name):0;
        const int cnt=vt?oeCopyVtable(maps,n,vt,g_lockVtNew,32):0;
        int slot=-1;
        for(int i=0;i<cnt&&slot<0;++i)   // the function gives its own name to BMW's assert, 22 bytes from its start; not further:
            for(int k=0;k<24&&slot<0;++k){   // that could be the next function's
                const unsigned char* c=(const unsigned char*)g_lockVtNew[2+i]+k;
                const unsigned long str=*(unsigned int*)(c+1);
                if(*c==0x68&&oeInRodata(maps,n,str)&&!strcmp((const char*)str,"getPreventSpeedLock"))slot=i;
            }
        for(int m=0;m<n&&slot>=0&&!g_lockObj;++m){
            if(!maps[m].w||maps[m].start<vt)continue;   // the heap is above the program, the threads' stacks below it
            for(unsigned long p=(unsigned long)maps[m].start;p+8<=maps[m].end;p+=4)
                if(*(volatile unsigned int*)p==vt&&oeInMaps(maps,n,*(volatile unsigned int*)(p+4),0)){g_lockObj=p;break;}
        }
        if(g_lockObj){
            g_lockVtOrig=vt;
            g_lockOrig=g_lockVtNew[2+slot];
            g_lockVtNew[2+slot]=(unsigned long)&lockHook;
            *(volatile unsigned int*)g_lockObj=(unsigned int)(unsigned long)&g_lockVtNew[2];
        }
        rulesAgain(maps,n);
        char msg[160];
        snprintf(msg,sizeof msg,"speed lock: vtable 0x%lx, slot %d, object 0x%lx -> %s (%lld ms)",vt,slot,g_lockObj,
                 g_lockObj?"our app is let through":"left alone",now_ms()-t0);
        plog(msg,0);
        done=true;
    } else plog("speed lock: memory fault while looking",0);
    sigaction(SIGSEGV,&old,0);
    pthread_mutex_unlock(&g_oeMu);
    free(maps);
    return done;
}
// iDrive may give heap back while we look (seen in a car's log, in the display settings' search): up to three times
static void speedLockHook(){ for(int i=0;i<3&&!speedLockTry();++i){} }

static void oeRestoreVtables(){
    pthread_mutex_lock(&g_oeMu);
    if(g_oeHooked||g_oeAppMgrHooked||g_lumObj||g_lockObj){
        struct sigaction sa,old; memset(&sa,0,sizeof sa); sa.sa_handler=oeSegvGuard; sigaction(SIGSEGV,&sa,&old);
        if(sigsetjmp(g_oeJump,1)==0){
            if(g_oeSvcObj&&g_oeSvcVtOrig&&*(volatile unsigned int*)g_oeSvcObj==(unsigned int)(unsigned long)&g_oeSvcVtNew[2])
                *(volatile unsigned int*)g_oeSvcObj=(unsigned int)g_oeSvcVtOrig;
            if(g_oeSvcObj&&g_oeSvcBspOff>=0&&g_oeSvcBspVtOrig&&
               *(volatile unsigned int*)(g_oeSvcObj+(unsigned long)g_oeSvcBspOff)==(unsigned int)(unsigned long)&g_oeSvcBspVtNew[2])
                *(volatile unsigned int*)(g_oeSvcObj+(unsigned long)g_oeSvcBspOff)=(unsigned int)g_oeSvcBspVtOrig;
            if(g_oeSvcObj&&g_oeSvcProvOff>=0&&g_oeSvcProvVtOrig&&
               *(volatile unsigned int*)(g_oeSvcObj+(unsigned long)g_oeSvcProvOff)==(unsigned int)(unsigned long)&g_oeSvcProvVtNew[2])
                *(volatile unsigned int*)(g_oeSvcObj+(unsigned long)g_oeSvcProvOff)=(unsigned int)g_oeSvcProvVtOrig;
            if(g_oeSelObj&&g_oeSelVtOrig&&*(volatile unsigned int*)g_oeSelObj==(unsigned int)(unsigned long)&g_oeSelVtNew[2])
                *(volatile unsigned int*)g_oeSelObj=(unsigned int)g_oeSelVtOrig;
            if(g_oeSelObj&&g_oeSelProvOff>=0&&g_oeSelProvVtOrig&&
               *(volatile unsigned int*)(g_oeSelObj+(unsigned long)g_oeSelProvOff)==(unsigned int)(unsigned long)&g_oeSelProvVtNew[2])
                *(volatile unsigned int*)(g_oeSelObj+(unsigned long)g_oeSelProvOff)=(unsigned int)g_oeSelProvVtOrig;
            if(g_oeSelObj&&g_oeSelConnOff>=0&&g_oeSelConnVtOrig&&
               *(volatile unsigned int*)(g_oeSelObj+(unsigned long)g_oeSelConnOff)==(unsigned int)(unsigned long)&g_oeSelConnVtNew[2])
                *(volatile unsigned int*)(g_oeSelObj+(unsigned long)g_oeSelConnOff)=(unsigned int)g_oeSelConnVtOrig;
            if(g_oeAppMgrObj&&g_oeAppMgrVtOrig&&*(volatile unsigned int*)g_oeAppMgrObj==(unsigned int)(unsigned long)&g_oeAppMgrVtNew[2])
                *(volatile unsigned int*)g_oeAppMgrObj=(unsigned int)g_oeAppMgrVtOrig;
            if(g_lumObj&&g_lumVtOrig&&*(volatile unsigned int*)g_lumObj==(unsigned int)(unsigned long)&g_lumVtNew[2])
                *(volatile unsigned int*)g_lumObj=(unsigned int)g_lumVtOrig;
            if(g_lockObj&&*(volatile unsigned int*)g_lockObj==(unsigned int)(unsigned long)&g_lockVtNew[2])
                *(volatile unsigned int*)g_lockObj=(unsigned int)g_lockVtOrig;
            for(int k=0;k<g_lumSubCount;++k){
                const unsigned long subObj=g_lumObj+(unsigned long)g_lumSubOff[k];
                if(g_lumObj&&g_lumSubVtOrig[k]&&*(volatile unsigned int*)subObj==(unsigned int)(unsigned long)&g_lumSubVtNew[k][2])
                    *(volatile unsigned int*)subObj=(unsigned int)g_lumSubVtOrig[k];
            }
            plog("oe takeover / lum: original vtables restored on destroy()",0);
        } else {
            plog("oe takeover / lum: fault while restoring vtables on destroy()",0);
        }
        sigaction(SIGSEGV,&old,NULL);
        g_oeHooked=false;
        g_oeAppMgrHooked=false;
        g_lockObj=0;
        g_lumObj=0;
        g_lumVtOrig=0;
        g_lumSubCount=0;
        g_lumActive=false;
        g_lumDone=false;
    }
    pthread_mutex_unlock(&g_oeMu);
}

static void oeSyncRowLabel(int kind){
    const int k=(kind==1||kind==2)?kind:0;
    const int want=g_oeTitleHandles[k]?k:0;
    if(!g_oeHooked||g_oeAppliedTitleKind<0||want==g_oeAppliedTitleKind||!g_oeTitleHandles[want])return;
    pthread_mutex_lock(&g_oeMu);
    oeApplyRowLabelLocked(want);
    pthread_mutex_unlock(&g_oeMu);
}

// --- One list: keep HmiMain3D from opening its own cluster list while our audio source is playing --------------------
// CHmiInstrumentClusterApp keeps a table of per-mode list controllers (app + tableOff, 4 bytes per audio mode). When the
// driver switches audio mode, openCurrentState() reads that mode's table slot; if the slot is 0 it returns before
// showMenu(), so no BMW menu or list is opened and no 4 s close timer starts. With CarPlay (or Android Auto) as the
// audio source, BMW's Online Entertainment list and ours would both be on screen. This hook zeroes the slot for the OE
// mode so only our list (driven by nbt_knob) shows. The old slot pointer is kept and written back in destroy().
// Everything is resolved at run time by name strings, Itanium RTTI and code patterns -- no build address or offset is
// hard-coded for one version:
//   class   RTTI name "24CHmiInstrumentClusterApp" -> its primary vtable
//   table   the code right after `push "isModeAccessable %d"` holds `8b 84 b3 <disp32> 85 c0 74`
//           (MOV EAX,[EBX+ESI*4+disp32]; TEST EAX,EAX; JZ): disp32 is the table offset, and it must occur once
//   mode    the index of "CDMM_OE" in the mode-name table (an array of string pointers in .rodata)
//   field   the current-mode field: the first `8b b3 <disp32>` after that push (openCurrentState's MOV ESI,[EBX+d])
// The app object is found in writable memory by its vtable word, a sane mode and an object in its OE slot. While the slot
// is still 0 (HmiMain3D has not filled the table yet) the hook tries again later. Once filled it writes 0. Any value
// missing, found twice or out of range: one log line and nothing written. On by itself, no switch file.
static sigjmp_buf g_olJump;
static void olSegvGuard(int) { siglongjmp(g_olJump,1); }
static pthread_mutex_t g_olMu=PTHREAD_MUTEX_INITIALIZER;
static OeMap g_olMaps[1024];
static unsigned long g_olVt=0;        // CHmiInstrumentClusterApp primary vtable (RTTI)
static unsigned long g_olTableOff=0;  // controller table offset: slot = app + g_olTableOff + 4*mode
static int g_olMode=-1;               // OE mode number (index of CDMM_OE in the name table)
static unsigned long g_olCurOff=0;    // current-mode field offset in the app object
static unsigned long g_olApp=0;       // the live app object
static unsigned int g_olOld=0;        // the slot value before the write, for destroy()
static bool g_olDone=false;           // written
static bool g_olGiveUp=false;         // stop trying (unresolvable or ambiguous)
static int g_olFails=0;               // tries that resolved nothing or ended in a fault: three, then no more
static int g_olResolveFailLogged=0;

// A word that points at a short NUL-terminated printable string (a mode-name table entry)
static int olIsStrEntry(const OeMap* m,int n,unsigned long w){
    if(w<0x1000||w>=0xc0000000ULL||!oeInMaps(m,n,w,0))return 0;
    const unsigned char* p=(const unsigned char*)w;
    int len=0;
    while(len<40&&oeInMaps(m,n,(unsigned long)(p+len),0)){ if(p[len]==0)break; ++len; }
    if(len==0||len>=40)return 0;
    const unsigned char c=p[0];
    return (c>='A'&&c<='Z')||(c>='a'&&c<='z');
}

// Resolve the four run-time values; cached once found. Returns 1 when all are present and sane.
static int olResolve(const OeMap* m,int n){
    if(g_olVt&&g_olTableOff&&g_olMode>=0&&g_olCurOff)return 1;
    const long long t0=now_ms();
    char msg[240]; int ok=0;
    unsigned long vt=0,tableOff=0,curOff=0,entry=0; int tableHits=0,modeHits=0,mode=-1;
    struct sigaction sa,old; memset(&sa,0,sizeof sa); sa.sa_handler=olSegvGuard; sigaction(SIGSEGV,&sa,&old);
    if(sigsetjmp(g_olJump,1)==0){
        const unsigned long sCls=oeFindStr(m,n,"24CHmiInstrumentClusterApp");
        if(sCls)vt=oeVtableByRtti(m,n,sCls);
        // table offset: the one `8b 84 b3 <disp32> 85 c0 74` after the push of "isModeAccessable %d"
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
        // mode number: the index of the single "CDMM_OE" entry in the mode-name table
        const unsigned long sOe=oeFindStr(m,n,"CDMM_OE");
        if(sOe){
            for(int i=0;i<n;++i){
                if(m[i].w)continue;                    // the name table is read-only image data; this image keeps .rodata in an exec segment, so exec is not skipped
                const unsigned long long rs=(m[i].start+3ULL)&~3ULL,re=m[i].end&~3ULL;
                if(rs+4>re)continue;
                const unsigned int* p=(const unsigned int*)(unsigned long)rs;
                const unsigned int* q=(const unsigned int*)(unsigned long)re;
                for(;p<q;++p)if((unsigned long)*p==sOe){ ++modeHits; entry=(unsigned long)p; }
            }
            if(modeHits==1&&oeInMaps(m,n,entry-4,0)){
                unsigned long base=entry;              // walk back to the table's first entry
                for(int steps=0;steps<64&&base>=4;++steps){
                    const unsigned long prev=base-4;
                    if(!oeInMaps(m,n,prev,0))break;
                    if(!olIsStrEntry(m,n,*(volatile unsigned int*)prev))break;
                    base=prev;
                }
                if((entry-base)%4==0){ const int idx=(int)((entry-base)/4); if(idx>=0&&idx<64)mode=idx; }
            }
        }
        // current-mode field: the first `8b b3 <disp32>` after the push (openCurrentState reads it there)
        if(push&&oeInMaps(m,n,push,1)&&oeInMaps(m,n,push+5+256,1)){
            const unsigned char* p=(const unsigned char*)(push+5);
            const unsigned char* e=(const unsigned char*)(push+5+256);
            for(;p+6<=e;++p)if(p[0]==0x8b&&p[1]==0xb3){ curOff=*(const unsigned int*)(p+2); break; }
        }
        ok=(vt&&oeVtableValid(m,n,vt)&&tableHits==1&&tableOff>0x100&&tableOff<0x10000&&(tableOff&3)==0
            &&mode>=0&&curOff>0&&curOff<0x10000);
        if(ok){ g_olVt=vt; g_olTableOff=tableOff; g_olMode=mode; g_olCurOff=curOff; }
        if(ok||!g_olResolveFailLogged){
            g_olResolveFailLogged=ok?0:1;
            if(ok)snprintf(msg,sizeof msg,"one-list resolve: class vt=0x%lx table=0x%lx mode=%d curField=0x%lx -> OK (%lld ms)",
                            vt,tableOff,mode,curOff,now_ms()-t0);
            else snprintf(msg,sizeof msg,"one-list resolve: FAIL (vt=0x%lx table=0x%lx tableHits=%d mode=%d nameHits=%d curField=0x%lx) -- nothing written",
                          vt,tableOff,tableHits,mode,modeHits,curOff);
            plog(msg,0);
        }
    } else {
        plog("one-list resolve: fault during resolution",0);
    }
    sigaction(SIGSEGV,&old,NULL);
    return ok;
}

// Find the app object, wait for the OE slot to be filled, then clear it. Called from OlStart until done or given up.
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
                if(*(volatile unsigned int*)(cand+g_olCurOff)>=64)continue;   // current-mode field must be sane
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
        // app==0: no object, or its table is not filled yet: try again later (nothing logged per retry)
    } else {
        g_olGiveUp=++g_olFails>=3;   // iDrive can give memory back during the scan (speedLockHook)
        plog("one-list: fault while scanning for the app object",0);
    }
    sigaction(SIGSEGV,&old,NULL);
    pthread_mutex_unlock(&g_olMu);
}

// Run the one-list hook off the plugin-load thread, retrying every 2 s until the slot is cleared or the tries run out.
class OlStart : public bmw::Runnable {
public:
    bmw::PluginApp* app; int tries;
    OlStart():app(0),tries(0) {}
    void run() {
        if(entry.stopping||!app)return;
        olAttempt();
        if(g_olDone||g_olGiveUp)return;
        if(++tries>=60){ plog("one-list: giving up after 60 tries (slot never filled)",0); return; }
        app->post(this,2000);
    }
};
static OlStart g_olStart;

// Put the old slot pointer back when the plugin is unloaded, so BMW's own list returns.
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

static void oeDeferredTick(){
    static const int kOeMaxRetries=20;
    static const long long kOeRetryMs=2000;
    // Audio source F6 (Sound's "Playback method": Legacy, kAudioSourceChoice): decided once per HMI start, as native_service decides the source
    // once per start. With F6 we still take over Multimedia's Online Entertainment row (OE_2 / F6 is already classified
    // as an OE multimedia source by HmiMain3D) and additionally register OE_2 with CHmiBestStateService.
    if(g_oeAudioF6<0){
        g_oeAudioF6=choiceGet(kChoices[kAudioSourceChoice])==1?1:0;
        if(g_oeAudioF6) plog("oe takeover: audio source F6 (OE_2), will register with CHmiBestStateService",0);
    }
    if((g_oeHooked&&g_oeRegistered&&g_oeAppliedTitleKind>=0&&(!g_oeAppMgrVt||g_oeAppMgrHooked))||g_oeGiveUp)return;
    const long long now=now_ms();
    if(g_oeNextTryMs&&now<g_oeNextTryMs)return;
    g_oeNextTryMs=now+kOeRetryMs;
    if(++g_oeRetries>kOeMaxRetries){
        g_oeGiveUp=true;
        char msg[160];
        snprintf(msg,sizeof msg,"oe deferred: retry cap (%d) reached (hooked=%d appMgr=%d reg=%d ren=%d), stopping poll",
                 kOeMaxRetries,g_oeHooked?1:0,g_oeAppMgrHooked?1:0,g_oeRegistered?1:0,g_oeAppliedTitleKind>=0?1:0);
        plog(msg,0);
        return;
    }
    if(!g_oeHooked||(g_oeAppMgrVt&&!g_oeAppMgrHooked)) oeTakeoverAttempt();
    if(!g_oeHooked)return;
    pthread_mutex_lock(&g_oeMu);
    oeEnsureDeferredLocked();
    pthread_mutex_unlock(&g_oeMu);
}

// Run the first OE takeover attempt asynchronously on PluginApp's thread so create() returns immediately and never
// stalls HmiMain3D startup or boot.sh launch.
class OeStart : public bmw::Runnable {
public:
    void run() { if(!entry.stopping) oeDeferredTick(); }
};
static OeStart g_oeStart;
// the LUM hook (see lumHookLocked): tried every 5 s until done (the home application's object exists early)
class LumStart : public bmw::Runnable {
public:
    bmw::PluginApp* app; int tries;
    LumStart():app(0),tries(0) {}
    void run() {
        if(entry.stopping||!app)return;
        lumTryHook();
        if(!g_lumDone&&++tries<24)app->post(this,5000);
    }
};
static LumStart g_lumStart;

void LastScreenClear::lost(long long nowMs) {
    if(!app)return;
    dueMs=nowMs+3000;
    if(!pending){pending=true;app->post(this,3000);}
}
void LastScreenClear::run() {
    pending=false;
    if(entry.stopping||!app)return;
    const long long t=now_ms();
    if(t<dueMs){pending=true;app->post(this,(unsigned)(dueMs-t));return;}
    if(entry.holdFocused())return;                        // back on our page: stays
    if(access(kLastOnAa,F_OK)!=0)return;
    if(t-g_lastPowerChangeMs<15000){                      // the key / display changed meanwhile: switching off
        plog("last screen: our page lost the focus while the key / display changed, kept (MENU at the next start)",0);
        return;
    }
    unlink(kLastOnAa);
}
void switchOffMenu() {
    const long long now=now_ms();
    g_switchOffMenuMs=now;   // no show request from the display / key window now
    if(g_lumActive){plog("switch-off (key position: engine and radio off): LUM hook active, no fake MENU needed",0);return;}
    const long long leftAgo=now-g_aaLeftMs;
    if(entry.stopping||(!entry.holdFocused()&&leftAgo>3000)){plog("switch-off (key position: engine and radio off), our page not in front, nothing to do",0);return;}
    if(!entry.holdFocused())plog("switch-off: our page lost the focus just before (ms), counted as in front",(int)leftAgo);
    const int fd=open("/fs/ram3/nbt-aa-hmi-key",O_WRONLY|O_CREAT|O_TRUNC,0644);
    if(fd>=0){if(write(fd,"01\n",3)!=3){}close(fd);}
    plog("switch-off (key position: engine and radio off) with our page in front -> MENU (iDrive's main menu)",fd>=0?1:0);
}
void StartMenu::run() {
    if(entry.stopping||!app)return;
    if(sent){
        if(access("/fs/ram3/nbt-aa-hmi-key",F_OK)==0){
            unlink("/fs/ram3/nbt-aa-hmi-key");
            plog("start: nbt_knob did not take the MENU key within 5 s, dropped",0);
        }
        return;
    }
    if(entry.holdFocused()){plog("start: our page has the focus already, no MENU",0);return;}
    const int fd=open("/fs/ram3/nbt-aa-hmi-key",O_WRONLY|O_CREAT|O_TRUNC,0644);
    if(fd>=0){if(write(fd,"01\n",3)!=3){}close(fd);}
    sent=true;
    plog("start: CarPlay / Android Auto was on screen at switch-off -> MENU (iDrive's main menu)",fd>=0?1:0);
    app->post(this,5000);
}

// Our rules for the menu's lists (rules_patch.hpp: an option's two lines) and the see-through
// layer of our page: the car's rules file with them is written to RAM and linked over the car's path (pathmgr_symlink,
// as ln -sP; it lasts until the head unit restarts), before iDrive reads the rules: it does so after create() (emulator
// 2026-12-21; the car 2026-12-22). Only when the file is as expected and what was written reads back the same;
// otherwise no link, and the lists draw with iDrive's plain list rule (columns, no box). A second create() in one start
// reads ours through the link: nothing to do.
const char* const kRulesFile="/opt/hmi/data/ro/app/hmigenengine/hmigen_generationrules.pbg";
const char* const kViewsFile="/opt/hmi/data/ro/common/view/views.pbvs";   // the car's widgets by name
const char* const kRulesOurs="/fs/ram3/nbt-aa-rules.pbg";
unsigned char* wholeFile(const char* path,size_t* size) {
    struct stat st;
    const int fd=open(path,O_RDONLY);
    if(fd<0)return 0;
    unsigned char* d=0;
    if(fstat(fd,&st)==0&&st.st_size>0&&st.st_size<(8<<20)&&(d=(unsigned char*)malloc((size_t)st.st_size))!=0){
        size_t got=0;ssize_t n;
        while(got<(size_t)st.st_size&&(n=read(fd,d+got,(size_t)st.st_size-got))>0)got+=(size_t)n;
        if(got!=(size_t)st.st_size){free(d);d=0;}
        else *size=got;
    }
    close(fd);
    return d;
}
void rulesLink() {
    size_t n=0,back=0,vn=0;
    unsigned made=0,again_made=0;
    unsigned char* views=wholeFile(kViewsFile,&vn);
    if(!views)plog("rules: the car's widget file cannot be read, no list rule of ours; errno",errno);
    // 1 the checkbox, 2 the check mark: read from the car
    const int ticks=(rulespatch::tickPictures(views,vn,"checkablebutton2d",&g_tickOn,&g_tickOff)?1:0)
        |(rulespatch::tickPictures(views,vn,"selectionlist2d",&g_markOn,&g_markOff)?2:0);
    plog("rules: the lists' tick pictures read from the car's widget file, which",ticks);
    plog("rules: the checkbox picture",(int)g_tickOn);
    plog("rules: the check mark picture",(int)g_markOn);
    const unsigned unblocked=rulespatch::layerUnblocked(views,vn);
    plog("rules: the layer's unblocked property in the car's widget file (0: not found, our page not see-through)",(int)unblocked);
    unsigned char* in=wholeFile(kRulesFile,&n);
    if(!in){free(views);plog("rules: the car's file cannot be read, the lists stay plain; errno",errno);return;}
    rulespatch::Buf out;rulespatch::bufInit(out);
    const rulespatch::Result r=rulespatch::patch(in,n,views,vn,unblocked,out,&made);
    free(in);free(views);
    // made: 1 the ticked row's rule, 2 the two-line row's, 4 our page see-through, 8 our entry in Multimedia (2012 software)
    if(r==rulespatch::kAlready){g_seeThrough=(made&rulespatch::kMadeSeeThrough)!=0;plog("rules: ours are there (linked before in this start), which",(int)made);}
    else if(r==rulespatch::kNothing)plog("rules: this car has none of the widgets, the lists stay plain; bytes",(int)n);
    else if(r!=rulespatch::kPatched)plog("rules: the car's file is not as expected, the lists stay plain; bytes",(int)n);
    else{
        const int fd=open(kRulesOurs,O_WRONLY|O_CREAT|O_TRUNC,0644);
        const bool written=fd>=0&&write(fd,out.d,out.n)==(ssize_t)out.n;
        if(fd>=0)close(fd);
        unsigned char* again=written?wholeFile(kRulesOurs,&back):0;
        rulespatch::Buf none;rulespatch::bufInit(none);
        const bool same=again&&back==out.n&&!memcmp(again,out.d,back)&&rulespatch::patch(again,back,0,0,unblocked,none,&again_made)==rulespatch::kAlready&&again_made==made;
        rulespatch::bufFree(none);
        free(again);
        if(!same){unlink(kRulesOurs);plog("rules: ours could not be written to RAM, the lists stay plain; errno",errno);}
        else if(pathmgr_symlink(kRulesOurs,kRulesFile)!=0)plog("rules: no link over the car's file, the lists stay plain; errno",errno);
        else{g_seeThrough=(made&rulespatch::kMadeSeeThrough)!=0;plog("rules: the car's file with ours linked over it, which",(int)made);}
    }
    rulespatch::bufFree(out);
}

static bmw::IPluginApp* createImpl(bmw::IDispatcher& d,const char* name,const bmw::Bundle& p,const bmw::Bundle& c,bool fromSrm) {
    pthread_mutex_lock(&g_createMu);
    if(created||g_creating||(!fromSrm&&g_srmAttaching)){
        pthread_mutex_unlock(&g_createMu);
        return 0;
    }
    g_creating=1;
    if(fromSrm)g_srmAttaching=0;
    pthread_mutex_unlock(&g_createMu);
    rulesLink();   // first: before iDrive reads its rules
    g_stopping=0;
    g_startTime=time(0);
    unlink(kHmiDown);
    slotFind();
    keysStart();   // before the 20 s below: on a new installation most of the work is done in them
    bool serviceStarted=false;
    g_slotProven=g_slot&&slotHas(g_slot,kSlotProven);   // looked at once; a proven slot: no check, no notice
    // First boot of an unproven version: hold plugin load for 20 s (keeping BMW's splash screen up) while boot.sh
    // and native_service start in the background, so MARKER HMIReady has already fired when iDrive appears and the
    // stability notice comes up right away instead of ~25 s later. Proven versions never wait here.
    if(g_slot&&!g_slotProven){
        noticeSet("checking",mono_s()+140);
        pthread_attr_t at; pthread_t th;
        pthread_attr_init(&at); pthread_attr_setdetachstate(&at,PTHREAD_CREATE_DETACHED);
        if(pthread_create(&th,&at,autostartThread,0)==0)serviceStarted=true;
        pthread_attr_destroy(&at);
        plog("unproven slot: holding splash 20 s for notice startup",20);
        sleep(20);
    }
    speedLockHook();
    bmw::PluginApp* app=new bmw::PluginApp(d,bmw::BasicString<char>(name),p,c);
    entry.app=app;entry.stopping=false;entry.polling=false;entry.checker.e=&entry;entry.checker.pending=false;entry.verifier.e=&entry;entry.verifier.pending=false;
    entry.focusMask=entry.visibleMask=0;
    entry.backAdvanced.app=app;entry.backAbout.app=app;entry.backDr.app=app;
    entry.target.app=app;entry.target.e=&entry;entry.target.active=false;
    bmw::ActionDelegate onSettings={&entry,&Entry::settingsFocus};
    bmw::ActionDelegate onSystem={&entry,&Entry::systemFocus};
    bmw::ActionDelegate onReset={&entry,&Entry::resetFocus};
    app->addHandler(kSettingsState,kFocus,onSettings);
    app->addHandler(kSystemState,kFocus,onSystem);
    for(int i=0;i<kPageCount;++i){
        bmw::ActionDelegate onPage={&entry.pageSlots[i],&Entry::pageFocus};
        app->addHandler(kPages[i].state,kFocus,onPage);
    }
    app->addHandler(kResetState,kFocus,onReset);
    for(int i=0;i<kBoxCount;++i){
        bmw::ActionDelegate onBox={&entry.boxSlots[i],&Entry::boxAction};
        app->addHandler(kBoxes[i].action,onBox);
    }
    bmw::ActionDelegate onListen={&entry,&Entry::listenAction};
    bmw::ActionDelegate onYes={&entry,&Entry::resetYes};
    bmw::ActionDelegate onNo={&entry,&Entry::resetNo};
    app->addHandler(kListenAction,onListen);
    bmw::ActionDelegate onOpenApp={&entry,&Entry::openAppAction};
    app->addHandler(kOpenAppAction,onOpenApp);
    bmw::ActionDelegate onTui={&entry,&Entry::tuiAction};
    app->addHandler(kTuiAction,onTui);
    app->addHandler(kResetYes,onYes);
    app->addHandler(kResetNo,onNo);
    {
        for(int c=0;c<kChoiceCount;++c){   // the rows with a value: their push, their event's action, their page's list
            bmw::ActionDelegate onRow={&entry.rowSlots[c],&Entry::choiceRowAction};
            bmw::ActionDelegate onOpened={&entry.rowSlots[c],&Entry::choiceRowOpened};
            bmw::ActionDelegate onChoice={&entry.rowSlots[c],&Entry::choiceListAction};
            app->addHandler(kChoices[c].base+2,onRow);
            app->addHandler(kChoices[c].base+5,onOpened);
            app->addHandler(settings::choiceListAction(kChoices[c]),onChoice);
        }
    }
    bmw::ActionDelegate onForward={&entry,&Entry::forwardListAction},onHudElem={&entry,&Entry::hudElemListAction};
    app->addHandler(kForwardListAction,onForward);
    app->addHandler(kHudElemListAction,onHudElem);
    bmw::ActionDelegate onUsbList={&entry,&Entry::usbListAction},onForgetList={&entry,&Entry::forgetListAction},
                        onForgetOk={&entry,&Entry::forgetOk},onBtList={&entry,&Entry::btListAction},onManageBt={&entry,&Entry::manageBtAction};
    app->addHandler(kUsbListAction,onUsbList);
    app->addHandler(kForgetListAction,onForgetList);
    app->addHandler(kForgetOk,onForgetOk);
    app->addHandler(kBtListAction,onBtList);
    app->addHandler(kManageBtAction,onManageBt);
    bmw::ActionDelegate onClearCache={&entry,&Entry::clearCacheAction};
    app->addHandler(4541,onClearCache);
    app->updateModel(4542,"Clear iDrive menu cache *");
    bmw::ActionDelegate onRebootNo={&entry,&Entry::rebootNo};
    app->addHandler(kRebootNo,onRebootNo);
    bmw::ActionDelegate onGain={&entry,&Entry::gainAction};
    app->addHandler(kGainAction,onGain);
    bmw::ActionDelegate onGainChange={&entry,&Entry::gainChangeAction};
    app->addHandler(kGainChangeAction,onGainChange);
    bmw::ActionDelegate onNavGain={&entry,&Entry::navGainAction};
    app->addHandler(kNavGainAction,onNavGain);
    bmw::ActionDelegate onNavGainChange={&entry,&Entry::navGainChangeAction};
    app->addHandler(kNavGainChangeAction,onNavGainChange);
    bmw::ActionDelegate onDuck={&entry,&Entry::duckAction};
    app->addHandler(kDuckAction,onDuck);
    bmw::ActionDelegate onDuckChange={&entry,&Entry::duckChangeAction};
    app->addHandler(kDuckChangeAction,onDuckChange);
    bmw::ActionDelegate onDpi={&entry,&Entry::dpiAction};
    app->addHandler(kDpiAction,onDpi);
    bmw::ActionDelegate onPad={&entry,&Entry::padAction};
    app->addHandler(kPadAction,onPad);
    bmw::ActionDelegate onAbout={&entry,&Entry::aboutFocus};
    app->addHandler(kAboutState,kFocus,onAbout);
    bmw::ActionDelegate onSlotNo={&entry,&Entry::slotNo};
    app->addHandler(kSlotNo,onSlotNo);
    bmw::ActionDelegate onUninstallNo={&entry,&Entry::uninstallNo};
    app->addHandler(kUninstallNo,onUninstallNo);
    bmw::ActionDelegate onLogging={&entry,&Entry::loggingFocus};
    app->addHandler(kLogState,kFocus,onLogging);
    bmw::ActionDelegate onDr={&entry,&Entry::drFocus},onDrYes={&entry,&Entry::drYes},onDrNo={&entry,&Entry::drNo};
    app->addHandler(kDrState,kFocus,onDr);
    app->addHandler(kDrYes,onDrYes);
    app->addHandler(kDrNo,onDrNo);
    for(unsigned i=0;i<kHoldCount;++i){
        bmw::ActionDelegate onHold={&entry.slots[i],&Entry::holdFocus};
        bmw::ActionDelegate onHoldVisible={&entry.slots[i],&Entry::holdVisibility};
        app->addHandler(kHoldState+i,kFocus,onHold);
        app->addHandler(kHoldState+i,kVisible,onHoldVisible);  // type 11 = VISIBLE, as BMW's ActiveSeating registers it
    }
    g_sysApp=app;
    bmw::ActionDelegate onSysAsk={&g_sysHandlerObject,&sysAskFocus};
    bmw::ActionDelegate onSysGo={&g_sysHandlerObject,&sysGoFocus};
    app->addHandler(kSysAskState,kFocus,onSysAsk);
    app->addHandler(kSysGoState,kFocus,onSysGo);
    bmw::ActionDelegate onSlotAsk={&g_sysHandlerObject,&slotAskFocus};
    app->addHandler(kSlotAskState,kFocus,onSlotAsk);
    bmw::ActionDelegate onUsbFocus={&entry,&usbFocus};
    bmw::ActionDelegate onUsbYes={&entry,&usbYes};
    bmw::ActionDelegate onUsbNo={&entry,&usbNo};
    app->addHandler(kUsbState,kFocus,onUsbFocus);
    app->addHandler(kUsbYes,onUsbYes);
    app->addHandler(kUsbNo,onUsbNo);
    bmw::ActionDelegate onUninstallAsk={&g_sysHandlerObject,&uninstallAskFocus};
    app->addHandler(kUninstallState,kFocus,onUninstallAsk);
    created=true;
    touch(kHidden);   // nothing is shown before the page is opened
    unlink(kBehind);
    unlink(kPage);
    unlink(kShowRequest);                       // a request left from before this HMI start
    unlink(kKeysHeld);
    plog("app start at create",app->start()?1:0);
    g_lastScreenClear.app=app;
    if(access("/var/opt/hmi/data/rw/NbtAndroidAutoRT/lum-home",F_OK)==0){   // iDrive stored home at switch-off (lumHookSave)
        unlink("/var/opt/hmi/data/rw/NbtAndroidAutoRT/lum-home");
        unlink(kLastOnAa);
        plog("start: iDrive stored home at switch-off (LUM), no start-up MENU",0);
    }
    else if(access(kLastOnAa,F_OK)==0){   // our page was on screen at switch-off (see kLastOnAa)
        unlink(kLastOnAa);
        g_startMenu.app=app;g_startMenu.sent=false;
        app->post(&g_startMenu,kStartMenuDelayMs);
        plog("start: CarPlay / Android Auto was on screen at switch-off, MENU in ms",(int)kStartMenuDelayMs);
    }
    app->post(&g_oeStart,200);   // run OE takeover off the plugin-load thread so HmiMain3D & boot.sh start without delay
    g_olStart.app=app;g_olStart.tries=0;app->post(&g_olStart,200);   // one-list hook: clear the OE cluster-list slot off the load thread
    g_lumStart.app=app;g_lumStart.tries=0;app->post(&g_lumStart,1500);
    entry.target.active=true;app->post(&entry.target,5000);   // show requests (Start at boot) before the page is opened
    g_cds.registered=false;g_cds.app=app;app->post(&g_cds,3000);
    {
        pthread_attr_t at; pthread_t th;
        pthread_attr_init(&at); pthread_attr_setdetachstate(&at,PTHREAD_CREATE_DETACHED);
        if(!serviceStarted)pthread_create(&th,&at,autostartThread,0);
        plog(g_viaSrm?"loaded from slot via SRM (slot checks skipped)":"loaded from slot",g_slot);
        if(g_slot&&!g_slotProven)pthread_create(&th,&at,provenThread,0);
        else if(g_slot)plog("slot proven before, no mark",0);
        pthread_attr_destroy(&at);
    }
    return reinterpret_cast<bmw::IPluginApp*>(app);
}
bmw::IPluginApp* create(bmw::IDispatcher& d,const char* name,const bmw::Bundle& p,const bmw::Bundle& c) {
    return createImpl(d,name,p,c,false);
}
void destroy(bmw::IPluginApp* p) {
    if(!created)return;
    plog("destroy()",0);
    g_stopping=1;
    entry.stopping=true;
    oeRestoreVtables();
    olRestore();
    touch(kHidden);
    touch(kHmiDown);
    g_cds.unsubscribe();
    g_cds.app=0;
    entry.checker.e=0;entry.verifier.e=0;entry.redirectCheck.e=0;entry.keyWatch.e=0;
    entry.backAdvanced.app=0;entry.backAbout.app=0;entry.backDr.app=0;entry.target.active=false;entry.target.app=0;g_sysApp=0;
    bmw::PluginApp* app=reinterpret_cast<bmw::PluginApp*>(p);
    // BMW's PluginApp::~PluginApp() only calls deactivate() in state 2 (active) and skips stop(); call stop()
    // explicitly so PluginAppHandler drains and dispatcher->unregister() always runs (no-op if already stopped).
    app->stop();
    delete app;
    entry.app=0;
    pthread_mutex_lock(&g_createMu);
    created=false;
    g_creating=0;
    g_srmAttaching=0;
    pthread_mutex_unlock(&g_createMu);
}
}
struct PluginAppInfo {
    uint16_t major,minor;const char* name;const char* vendor;
    bmw::IPluginApp*(*create)(bmw::IDispatcher&,const char*,const bmw::Bundle&,const bmw::Bundle&);
    void(*destroy)(bmw::IPluginApp*);
};
typedef char InfoSize[(sizeof(PluginAppInfo)==20)?1:-1];
extern "C" { PluginAppInfo pluginAppInfo={1,0,"NbtAndroidAuto","NBT-Project",create,destroy}; }
#include "srm_direct.hpp"
