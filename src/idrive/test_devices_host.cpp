// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// Host test of devices.hpp:
//   g++ -Wall -Wextra -Isrc/idrive src/idrive/test_devices_host.cpp -o /tmp/tdev && /tmp/tdev
#include "devices.hpp"
#include <string>

static int g_n=0, g_fail=0;
static void check(const char* what,bool ok) { ++g_n; if(!ok){++g_fail;printf("FAIL %s\n",what);} }
static void put(const std::string& path,const char* text) { FILE* f=fopen(path.c_str(),"wb");if(f){fputs(text,f);fclose(f);} }
static bool has(const std::string& path) { return access(path.c_str(),F_OK)==0; }

int main() {
    using namespace devices;
    char base[]="/tmp/nbt-devices-XXXXXX";
    const std::string at=mkdtemp(base), pkg=at+"/var/opt/hmi/data/rw/NbtAndroidAutoRT", ram=at+"/fs/ram3";
    if(system(("mkdir -p "+pkg+"/usb "+ram).c_str())!=0)return 2;
    settings::g_top=at.c_str();
    Usb u[kMaxUsb];Bt b[kMaxBt];char label[128];

    check("ids",goodId("0123456789ab")&&goodId("R58M-12_x.y")&&!goodId("")&&!goodId(".x")&&!goodId("a/b")&&!goodId("a b")&&
                !goodId("0123.on")&&!goodId("0123.tmp")&&!goodId(std::string(65,'a').c_str())&&goodId(std::string(64,'a').c_str()));
    check("addresses",goodAddr("0123456789ab")&&!goodAddr("0123456789AB")&&!goodAddr("0123456789a")&&!goodAddr("01:23:45:67:8"));
    check("no devices",usbList(u,kMaxUsb)==0);
    put(pkg+"/usb/00008101000A1B2C3D4E5F60","Phone A\niphone\n");
    put(pkg+"/usb/R58M123","Model B\nandroid\n");
    put(pkg+"/usb/v05acp12a8","\n\n");
    put(pkg+"/usb/R58M123.on","");
    put(pkg+"/usb/x.tmp","half\n");
    put(pkg+"/usb/bad name","x\n");
    int n=usbList(u,kMaxUsb);
    check("the devices, by id, without the .on and .tmp files",n==3&&!strcmp(u[0].id,"00008101000A1B2C3D4E5F60")&&!strcmp(u[1].id,"R58M123")&&!strcmp(u[2].id,"v05acp12a8"));
    check("name, kind and tick",n==3&&!strcmp(u[0].name,"Phone A")&&!strcmp(u[0].kind,"iphone")&&!u[0].on&&u[1].on&&!strcmp(u[1].kind,"android")&&!u[2].name[0]&&!u[2].kind[0]);
    usbLabel(u[0],label,sizeof(label));
    check("a long serial: its last 8",n==3&&!strcmp(label,"Phone A (3D4E5F60)"));
    usbLabel(u[1],label,sizeof(label));
    check("a short serial whole",n==3&&!strcmp(label,"Model B (R58M123)"));
    usbLabel(u[2],label,sizeof(label));
    check("no name, no kind",n==3&&!strcmp(label,"USB device (v05acp12a8)"));
    put(pkg+"/usb/A1","\niphone\n");put(pkg+"/usb/A2","\nandroid\n");
    put(pkg+"/usb/A3","A name of more than twenty-four characters \xC3\xA4\n\n");
    n=usbList(u,kMaxUsb);
    usbLabel(u[1],label,sizeof(label));const bool iphone=!strcmp(label,"iPhone (A1)");
    usbLabel(u[2],label,sizeof(label));
    check("no name: by its kind",n==6&&iphone&&!strcmp(label,"Android phone (A2)"));
    usbLabel(u[3],label,sizeof(label));
    check("a long name cut, the serial kept",!strcmp(label,"A name of more than twen (A3)"));
    unlink((pkg+"/usb/A1").c_str());unlink((pkg+"/usb/A2").c_str());unlink((pkg+"/usb/A3").c_str());

    usbSet("00008101000A1B2C3D4E5F60",true);usbSet("R58M123",false);usbSet("../x",true);
    check("ticks are the .on files",has(pkg+"/usb/00008101000A1B2C3D4E5F60.on")&&!has(pkg+"/usb/R58M123.on")&&!has(pkg+"/x.on"));
    usbMark("R58M123",true);
    n=usbList(u,kMaxUsb);
    check("a forget mark, in RAM",n==3&&u[1].forget&&!u[0].forget&&has(ram+"/nbt-aa-usb-forget.R58M123"));
    usbMarksClear();
    check("marks cleared",!has(ram+"/nbt-aa-usb-forget.R58M123")&&usbList(u,kMaxUsb)==3);
    usbMark("00008101000A1B2C3D4E5F60",true);
    check("forget: the marked device, its tick and its mark go",usbForgetMarked()==1&&!has(pkg+"/usb/00008101000A1B2C3D4E5F60")&&
          !has(pkg+"/usb/00008101000A1B2C3D4E5F60.on")&&!has(ram+"/nbt-aa-usb-forget.00008101000A1B2C3D4E5F60")&&usbList(u,kMaxUsb)==2);

    check("no phone list",btList(b,kMaxBt)==0);
    put(pkg+"/bt-list","0123456789ab\t0003\tPhone A\nbad line\n0123456789ac\t0013\t\n0123456789AD\t0003\tUpper\n0123456789ae\t0003\tPhone A\n");
    n=btList(b,kMaxBt);
    check("the list on flash",n==3&&!strcmp(b[0].addr,"0123456789ab")&&b[0].support==3&&!strcmp(b[0].name,"Phone A")&&b[1].support==0x13&&!b[1].name[0]);
    btLabel(b,n,0,label,sizeof(label));const bool twice=!strcmp(label,"Phone A (89:ab)");
    btLabel(b,n,1,label,sizeof(label));
    check("labels: a name twice gets the address's end, no name is the address",twice&&!strcmp(label,"01:23:45:67:89:ac"));
    put(ram+"/nbt-aa-bt-list","0123456789ab\t0003\tPhone C\n");
    n=btList(b,kMaxBt);
    btLabel(b,n,0,label,sizeof(label));
    check("the list in RAM comes first",n==1&&!strcmp(label,"Phone C"));
    btSet("0123456789ab",true);btSet("0123456789zz",true);
    n=btList(b,kMaxBt);
    check("a phone's tick",n==1&&b[0].on&&has(pkg+"/bt/0123456789ab.on")&&!has(pkg+"/bt/0123456789zz.on"));
    btSet("0123456789ab",false);
    check("and off",!has(pkg+"/bt/0123456789ab.on"));

    usbSet("R58M123",true);btSet("0123456789ab",true);usbMark("R58M123",true);
    untickAll();
    check("reset: no tick, no mark, the learned devices stay",!has(pkg+"/usb/R58M123.on")&&!has(pkg+"/bt")&&!has(ram+"/nbt-aa-usb-forget.R58M123")&&has(pkg+"/usb/R58M123"));

    // issue 249, BugTan: a phone's Chinese name was "??" in Settings > Connections > Wireless
    static const unsigned short want[]={'Z',0xFC,' ',0x4E00,0x52A0,' ',0x20AC,' ',' ','!',0};
    unsigned short w[32];
    check("UTF-16 for iDrive's lists",!memcmp(utf16("Z\xC3\xBC \xE4\xB8\x80\xE5\x8A\xA0 \xE2\x82\xAC \xF0\x9F\x98\x80!",w,32),want,sizeof(want)));
    check("UTF-16: cut to the buffer",utf16("abcdef",w,4)[3]==0&&w[2]=='c');
    char cut[8];
    cleanLine("abcdef\xC3\xA4xyz",12,cut,sizeof(cut));
    check("a cut does not split a character",!strcmp(cut,"abcdef"));

    settings::g_top="";
    if(system(("rm -rf "+at).c_str())!=0){}
    printf("%d checks, %d failed\n",g_n,g_fail);
    return g_fail!=0;
}
