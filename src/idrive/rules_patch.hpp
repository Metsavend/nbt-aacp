// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// rules_patch.hpp - one more rule for iDrive's plugin pages, made at run time out of the car's own rules file.
// iDrive picks a plugin component's widget by the rules in /opt/hmi/data/ro/app/hmigenengine/hmigen_generationrules.pbg
// (protobuf: one message, field 1, of rules, field 1 each; a rule: 3 = the component with its widget (5: 1 name,
// 5 sizes, then widget properties: 10 a text, 11 an int, 16 a float), 4 = the XML tag, 6 = the applicationType, 8 = the
// model's modelType). The rule with the most of these right is taken, of equal ones the first.
// Ours, for a <list> whose raListModel has that modelType, is the car's "HeaderAndDetail" rule with the widget's
// name changed and the sizes' column properties (a size's fields other than 1, 3 .. 6) left out:
//   "Choice": listc2type2d, a row of two lines with a picture at its left (column 1 the mark, 2 the name, 3 what it
//     does), as Time/date > Time zone's rows.
// No widget property of ours: their numbers differ from one software to the next (car G14024I 2026-12-23: the list
// widget's 16 lower than on H14163B, others by other amounts; the rows built on them were unreadable there), and
// their names are in no file of the car. So a row with its value (modelType "Language") is the car's plain list
// (BMW's own boxed row, lista1_language2d, cuts the name and the value: owner 2026-12-23).
//   "Tick": a device list's row, the car's plain list with its picture column where iDrive's checkbox rows have
//     theirs: two properties, their numbers read from the car's widget file (tickProps), not ours.
// A widget is named only when the car has it: its name in the car's widget file (hasWidget). Otherwise that rule is
// left out, and the list draws with the car's plain list rule.
// And one for <terminalUI>, our main page's type, with our applicationType (kEntryType; iDrive asks for this type without a
// modelType): the car's own rule for it with four changes (phonePage):
//   - BMW's see-through layer for a video source (container "Layer") from the left edge on and unblocked: a texture over the
//     whole page whose alpha replaces the page's, 0 in it, so a window behind iDrive's shows there and iDrive draws its popups
//     over it. The state's property 49 (TERMINALUI_VIDEMODEVISIBLE) switches it. BMW's video service "unblocks" it
//     (LayerUnblocked, else it is black): on from the start here; its number is this software's own, read from the car's
//     widget file (layerUnblocked; G14024I has it 33 lower than H14163B going by the two rules files, 2026-12-23).
//   - The blue pictures of the page's sides ("press MENU to exit", container "Mask"), drawn over the layer whatever the slot
//     (emulator 2026-12-25): moved out of the display.
//   - The title and the lines where iDrive's list pages have them: container "Main" of the car's rule for <hmiState>.
//   - An empty label in place of the toolbar's bar, which has no buttons on our page and drew a dark tile (emulator 2026-12-28).
//     iDrive wants the container (it asserts without it), and without anything in it leaves the page where the main menu's
//     panel ends.
//   BMW's own page of this type (its MirrorLink plugin's, TerminalUIApp) keeps the car's rule.
// And one for our menu entry on 2012 software (entryOf): there is no Online Entertainment row in Multimedia to take over there and no
//   rule for our applicationType, so the entry went to the end of Settings. The car's Multimedia rule once more, with Settings'
//   application (3) in it: iDrive's way back after parking stays as it was. The row goes where 1 and 2 say (Settings 22004, 22005,
//   Multimedia 27014, 27015): with only the list (7) changed it stayed in Settings (NBT_D12505I, discussion 479; NBT_A12201I, issue
//   348, where this rule then put it into Multimedia).
// The lists' go right after the HeaderAndDetail rule, the page's after the car's, every byte of the file as it was. Without the rules the same lists
// draw as plain columns.
// No STL (the plugin is built without exceptions). Pure, host-tested (test_rules_patch_host.cpp).
#ifndef NBT_RULES_PATCH_HPP
#define NBT_RULES_PATCH_HPP

#include <stdlib.h>
#include <string.h>

namespace rulespatch {

const char* const kBaseHint="HeaderAndDetail";
const char* const kChoiceHint="Choice";              // the raListModels' modelType in NbtAndroidAuto.xml
const char* const kChoiceWidget="listc2type2d";
const char* const kTickHint="Tick";
const char* const kPlainWidget="column7listrowdyn2d";
struct Tick { unsigned margin, y; };   // tickProps()
const char* const kEntryType="CarSharing";           // our applicationType in NbtAndroidAuto.xml
const int kDisplayWidth=1280, kPageBoxes=7;         // changed on the page: the boxes of "Layer" (2) and "Mask" (4), the bar

struct Buf { unsigned char* d; size_t n, cap; bool bad; };
inline void bufInit(Buf& b) { b.d=0;b.n=b.cap=0;b.bad=false; }
inline void bufFree(Buf& b) { free(b.d);bufInit(b); }
inline void put(Buf& b,const void* p,size_t n) {
    if(b.bad)return;
    if(b.n+n>b.cap){
        size_t c=b.cap?b.cap*2:256;
        while(c<b.n+n)c*=2;
        unsigned char* d=(unsigned char*)realloc(b.d,c);
        if(!d){b.bad=true;return;}
        b.d=d;b.cap=c;
    }
    if(n)memcpy(b.d+b.n,p,n);
    b.n+=n;
}
inline void putVarint(Buf& b,unsigned long long v) {
    unsigned char t[10];int n=0;
    do{const unsigned char c=(unsigned char)(v&0x7f);v>>=7;t[n++]=(unsigned char)(c|(v?0x80:0));}while(v);
    put(b,t,(size_t)n);
}
inline void putBytes(Buf& b,unsigned field,const void* p,size_t n) { putVarint(b,(unsigned long long)field<<3|2);putVarint(b,n);put(b,p,n); }
inline void putNum(Buf& b,unsigned field,unsigned long long v) { putVarint(b,(unsigned long long)field<<3);putVarint(b,v); }

// one field of a message: raw = its bytes with the key; data / len of a length-delimited one
struct Field { unsigned field, wire; const unsigned char* data; size_t len; const unsigned char* raw; size_t rawLen; };
inline bool varint(const unsigned char*& p,const unsigned char* end,unsigned long long& v) {
    v=0;
    for(int s=0;s<64&&p<end;s+=7){const unsigned char c=*p++;v|=(unsigned long long)(c&0x7f)<<s;if(c<0x80)return true;}
    return false;
}
inline bool next(const unsigned char*& p,const unsigned char* end,Field& f) {
    unsigned long long k,n;
    f.raw=p;f.data=0;f.len=0;
    if(!varint(p,end,k))return false;
    f.field=(unsigned)(k>>3);f.wire=(unsigned)(k&7);
    if(!f.field)return false;
    if(f.wire==0){if(!varint(p,end,n))return false;}
    else if(f.wire==2){if(!varint(p,end,n)||n>(unsigned long long)(end-p))return false;f.data=p;f.len=(size_t)n;p+=n;}
    else if(f.wire==5){if(end-p<4)return false;p+=4;}
    else if(f.wire==1){if(end-p<8)return false;p+=8;}
    else return false;
    f.rawLen=(size_t)(p-f.raw);
    return true;
}
inline bool is(const Field& f,unsigned field,const char* text) { return f.field==field&&f.wire==2&&f.len==strlen(text)&&!memcmp(f.data,text,f.len); }

// a size of the widget: only its name and box (1, 3 .. 6)
inline bool size(const unsigned char* p,size_t n,Buf& out) {
    const unsigned char* end=p+n;Field f;
    while(p<end){
        if(!next(p,end,f))return false;
        if(f.field==1||(f.field>=3&&f.field<=6))put(out,f.raw,f.rawLen);
    }
    return true;
}
inline bool sizes(const unsigned char* p,size_t n,Buf& out) {
    const unsigned char* end=p+n;Field f;
    while(p<end){
        if(!next(p,end,f))return false;
        if(f.field!=2||f.wire!=2){put(out,f.raw,f.rawLen);continue;}
        Buf s;bufInit(s);
        const bool ok=size(f.data,f.len,s);
        putBytes(out,2,s.d,s.n);
        const bool bad=s.bad;bufFree(s);
        if(!ok||bad)return false;
    }
    return true;
}
inline void propNum(Buf& out,unsigned id,unsigned long long value) {
    Buf prop;bufInit(prop);
    putNum(prop,1,id);putNum(prop,2,value);
    putBytes(out,11,prop.d,prop.n);
    if(prop.bad)out.bad=true;
    bufFree(prop);
}
// the widget under another name, the sizes' properties left out; false: it had not one name
inline bool renamed(const unsigned char* p,size_t n,Buf& out,const char* name) {
    const unsigned char* end=p+n;Field f;int names=0;
    while(p<end){
        if(!next(p,end,f))return false;
        if(f.field==1&&f.wire==2){++names;putBytes(out,1,name,strlen(name));}
        else if(f.field==5&&f.wire==2){
            Buf s;bufInit(s);
            const bool ok=sizes(f.data,f.len,s);
            putBytes(out,5,s.d,s.n);
            const bool bad=s.bad;bufFree(s);
            if(!ok||bad)return false;
        }else put(out,f.raw,f.rawLen);
    }
    return names==1&&!out.bad;
}
// the plain list's widget as it is, then the two properties of a ticked row: the picture 2 from the left edge (16),
// and at 0.70 of the row's height (0.5), where iDrive's own checkbox rows have theirs (car 2026-12-22)
inline bool tickWidget(const unsigned char* p,size_t n,Buf& out,const Tick& t) {
    static const unsigned char kY[4]={0x33,0x33,0x33,0x3f};   // 0.70f, little-endian
    const unsigned char* end=p+n;Field f;int names=0;
    while(p<end){
        if(!next(p,end,f))return false;
        if(f.field==1&&f.wire==2){if(!is(f,1,kPlainWidget))return false;++names;}
    }
    put(out,end-n,n);
    propNum(out,t.margin,2);
    Buf prop;bufInit(prop);
    putNum(prop,1,t.y);putVarint(prop,2u<<3|5);put(prop,kY,4);
    putBytes(out,16,prop.d,prop.n);
    const bool bad=prop.bad;bufFree(prop);
    return names==1&&!bad&&!out.bad;
}
// tick: the widget as tickWidget has it, else under that name
inline bool component(const unsigned char* p,size_t n,Buf& out,const char* name,const Tick* tick) {
    const unsigned char* end=p+n;Field f;int widgets=0;
    while(p<end){
        if(!next(p,end,f))return false;
        if(f.field!=5||f.wire!=2){put(out,f.raw,f.rawLen);continue;}
        Buf w;bufInit(w);
        const bool ok=tick?tickWidget(f.data,f.len,w,*tick):renamed(f.data,f.len,w,name);
        putBytes(out,5,w.d,w.n);
        const bool bad=w.bad;bufFree(w);
        if(!ok||bad)return false;
        ++widgets;
    }
    return widgets==1;
}
// the car has a widget of that name: the car's widget file (/opt/hmi/data/ro/common/view/views.pbvs) has each name as
// a protobuf text, field 1
inline bool hasWidget(const unsigned char* views,size_t n,const char* name) {
    const size_t k=strlen(name);
    if(!views||k>127)return false;
    for(size_t i=0;i+k+2<=n;++i)
        if(views[i]==0x0a&&views[i+1]==k&&!memcmp(views+i+2,name,k))return true;
    return false;
}
// A widget's values in the car's widget file, by the widget's name: no number of ours. The file is the names
// (field 1), then the widgets (field 2) in the same order; a widget's values are its field 2's fields 2: the property
// (1) and its value, of a picture field 11 = 0x17 << 24 | the picture. Sorted by the property; BMW numbers its
// properties by their names (PropertyNames), so their order is the same on every software. -1: not as expected.
struct Prop { unsigned long long id, pic; bool hasPic; unsigned kind; };   // kind: the value's field (6 a number, 7 a float, 11 a picture, ..)
inline int widgetProps(const unsigned char* views,size_t n,const char* name,Prop* out,int max) {
    if(!views)return -1;
    const unsigned char *p=views,*end=views+n;
    Field f,g,h,v;
    int at=0,mine=-1,seen=0;
    while(p<end){
        if(!next(p,end,f))return -1;
        if(f.field==1){if(mine<0&&is(f,1,name))mine=at;++at;continue;}
        if(f.field!=2||f.wire!=2||seen++!=mine)continue;
        int count=0;
        const unsigned char *q=f.data,*qe=q+f.len;
        while(q<qe){
            if(!next(q,qe,g))return -1;
            if(g.field!=2||g.wire!=2)continue;
            const unsigned char *r=g.data,*re=r+g.len;
            while(r<re){
                if(!next(r,re,h))return -1;
                if(h.field!=2||h.wire!=2)continue;
                Prop pr;pr.id=0;pr.pic=0;pr.hasPic=false;pr.kind=0;
                bool hasId=false;
                const unsigned char *t=h.data,*te=t+h.len;
                while(t<te){
                    const unsigned char* was=t;
                    if(!next(t,te,v))return -1;
                    if(v.field>2&&!pr.kind)pr.kind=v.field;
                    if(v.wire!=0)continue;
                    unsigned long long key,x;
                    if(!varint(was,te,key)||!varint(was,te,x))return -1;
                    if(v.field==1){pr.id=x;hasId=true;}
                    else if(v.field==11){pr.pic=x;pr.hasPic=true;}
                }
                if(!hasId)continue;
                if(count==max)return -1;
                int i=count++;
                for(;i>0&&out[i-1].id>pr.id;--i)out[i]=out[i-1];
                out[i]=pr;
            }
        }
        return count;
    }
    return -1;
}
// The pictures of a widget's ticks: iDrive's checkable widgets have seven pictures, by name CheckIcon, then
// ActiveSelected, ActiveUnselected, Disabled.., Inactive.. (emulator 2026-12-23: checkablebutton2d 62743 / 62740,
// selectionlist2d 58527 / 62332). Anything else: false, on and off as they were.
inline bool tickPictures(const unsigned char* views,size_t n,const char* name,unsigned* on,unsigned* off) {
    Prop all[160];unsigned long long pics[7];
    const int count=widgetProps(views,n,name,all,160);
    int k=0;
    for(int i=0;i<count;++i)if(all[i].hasPic){
        if(k==7||all[i].pic>>24!=0x17)return false;
        pics[k++]=all[i].pic;
    }
    if(k!=7||pics[1]==pics[2])return false;
    *on=(unsigned)(pics[1]&0xffffff);*off=(unsigned)(pics[2]&0xffffff);
    return true;
}
// The two properties of a ticked row (a device list: column 1 iDrive's checkbox picture), of this car's software: the
// plain list's widget (column7listrowdyn2d) has 83 values, by name Column1Width, Column1X, Column1Y the 13th to 15th
// (a number, two floats) and LeftMarginWidth the 77th (a number) (emulator 2026-12-24: 861 and 2088). false: not so.
inline bool tickProps(const unsigned char* views,size_t n,Tick* t) {
    Prop all[84];
    if(widgetProps(views,n,kPlainWidget,all,84)!=83)return false;
    if(all[12].kind!=6||all[13].kind!=7||all[14].kind!=7||all[76].kind!=6||all[76].id>0xffffffffull)return false;
    t->y=(unsigned)all[14].id;t->margin=(unsigned)all[76].id;
    return true;
}
// The property LayerUnblocked of this car's software: BMW's layer widget (layerrectangle2d, the one of the
// <terminalUI> rule's "Layer") has sixteen values, by name four, then LayerAlpha .. LayerSourceWidth and LayerUnblocked
// (ten of the eleven Layer names in a row: no LayerOffset), then two (emulator 2026-12-23: 2062 .. 2072). 0: not so.
const char* const kLayerWidget="layerrectangle2d";
inline unsigned layerUnblocked(const unsigned char* views,size_t n) {
    Prop all[17];
    if(widgetProps(views,n,kLayerWidget,all,17)!=16)return 0;
    if(all[13].id-all[4].id!=10||all[13].id!=all[12].id+1||all[13].hasPic||all[13].id>0xffffffffull)return 0;
    return (unsigned)all[13].id;
}
// a rule's tag and modelType are these
inline bool ruleFor(const char* tag,const unsigned char* p,size_t n,const char* hint,bool* understood) {
    const unsigned char* end=p+n;Field f;bool tagged=false,hinted=false;
    while(p<end){
        if(!next(p,end,f)){*understood=false;return false;}
        if(is(f,4,tag))tagged=true;
        if(is(f,8,hint))hinted=true;
    }
    return tagged&&hinted;
}
inline bool listRule(const unsigned char* p,size_t n,const char* hint,bool* understood) { return ruleFor("list",p,n,hint,understood); }
// the container "Main" of a rule: state 2, container 7
inline bool mainOf(const unsigned char* p,size_t n,int level,Field* main) {
    static const unsigned kPath[]={2,7};
    const unsigned char* end=p+n;Field f,name;
    while(p<end){
        if(!next(p,end,f))return false;
        if(f.field!=kPath[level]||f.wire!=2)continue;
        const unsigned char* q=f.data;
        if(level==1&&next(q,f.data+f.len,name)&&is(name,1,"Main")){*main=f;return true;}
        if(level==0&&mainOf(f.data,f.len,1,main))return true;
    }
    return false;
}
// the toolbar's container with a label without a text as its bar; level: component 8, widget 5
inline bool emptyBar(const unsigned char* p,size_t n,Buf& out,int level,int* boxes) {
    const unsigned char* end=p+n;Field f,name;
    while(p<end){
        if(!next(p,end,f))return false;
        const unsigned char* q=f.data;
        if(level==2&&f.field==1){putBytes(out,1,"label2d",7);++*boxes;continue;}
        if(level==2||f.wire!=2||f.field!=(level?5u:8u)||
           (level==0&&!(next(q,f.data+f.len,name)&&is(name,2,"defaultControlBar")))){put(out,f.raw,f.rawLen);continue;}
        Buf b;bufInit(b);
        const bool ok=emptyBar(f.data,f.len,b,level+1,boxes);
        putBytes(out,f.field,b.d,b.n);
        const bool bad=b.bad;bufFree(b);
        if(!ok||bad)return false;
    }
    return true;
}
// our page's rule out of the car's <terminalUI> rule (at the top of this file). level: how deep in state 2, container 7,
// component 8, widget 5, sizes 5, box 2; x: where the boxes go
inline bool phonePage(const unsigned char* p,size_t n,Buf& out,int level,int x,int* boxes,unsigned unblocked,const Field* main) {
    static const unsigned kPath[]={2,7,8,5,5,2};
    const unsigned char* end=p+n;Field f;
    while(p<end){
        if(!next(p,end,f))return false;
        if(level==0&&f.field==6&&f.wire==2){putBytes(out,6,kEntryType,strlen(kEntryType));continue;}
        if(level==6&&f.field==3){putNum(out,3,x);++*boxes;continue;}
        bool in=level<6&&f.field==kPath[level]&&f.wire==2;
        if(in&&level==1){
            Field name;const unsigned char* q=f.data;
            if(!next(q,f.data+f.len,name))return false;
            if(main->data&&is(name,1,"Main")){put(out,main->raw,main->rawLen);continue;}
            if(is(name,1,"ToolbarComponents")){
                Buf bar;bufInit(bar);
                const bool one=emptyBar(f.data,f.len,bar,0,boxes);
                putBytes(out,7,bar.d,bar.n);
                const bool bad=bar.bad;bufFree(bar);
                if(!one||bad)return false;
                continue;
            }
            const bool layer=is(name,1,"Layer");
            in=layer||is(name,1,"Mask");x=layer?0:kDisplayWidth;
        }
        if(!in){put(out,f.raw,f.rawLen);continue;}
        Buf b;bufInit(b);
        const bool ok=phonePage(f.data,f.len,b,level+1,x,boxes,unblocked,main);
        if(level==3&&x==0)propNum(b,unblocked,1);
        putBytes(out,f.field,b.d,b.n);
        const bool bad=b.bad;bufFree(b);
        if(!ok||bad)return false;
    }
    return true;
}
// a rules file with ours (BMW's has the property nowhere)
inline bool hasSeeThrough(const unsigned char* p,size_t n,unsigned unblocked) {
    if(!unblocked)return false;
    Buf b;bufInit(b);propNum(b,unblocked,1);
    bool found=false;
    for(size_t i=0;!found&&!b.bad&&i+b.n<=n;++i)found=!memcmp(p+i,b.d,b.n);
    bufFree(b);
    return found;
}

// one of ours out of the car's rule: its component's widget under that name, hint as its modelType; as an entry of
// the rules
inline bool derive(const Field& from,const char* hint,const char* name,Buf& entry,const Tick* tick=0) {
    Buf ours;bufInit(ours);
    const unsigned char* r=from.data;const unsigned char* const re=r+from.len;
    Field f;int components=0,hints=0;bool ok=true;
    while(ok&&r<re){
        if(!next(r,re,f)){ok=false;break;}
        if(f.field==3&&f.wire==2){
            Buf c;bufInit(c);
            ok=component(f.data,f.len,c,name,tick)&&!c.bad;
            putBytes(ours,3,c.d,c.n);
            bufFree(c);
            ++components;
        }else if(f.field==8&&f.wire==2){putBytes(ours,8,hint,strlen(hint));++hints;}
        else put(ours,f.raw,f.rawLen);
    }
    ok=ok&&components==1&&hints==1&&!ours.bad;
    if(ok)putBytes(entry,1,ours.d,ours.n);
    bufFree(ours);
    return ok&&!entry.bad;
}

// a <pluginApp> rule, which puts a plug-in's entry in a menu: 6 = the applicationType, 1 { 1 { 3 = the application, 7 = the list, 9 = the row it goes before } }
struct Entry { bool plugin; Field type; unsigned long long app, list, before; };
inline void entryOf(const unsigned char* p,size_t n,int level,Entry& e) {
    const unsigned char* end=p+n;Field f;
    while(p<end&&next(p,end,f)){
        if(level==0&&is(f,4,"pluginApp"))e.plugin=true;
        if(level==0&&f.field==6)e.type=f;
        if(level<2&&f.field==1&&f.wire==2)entryOf(f.data,f.len,level+1,e);
        if(level==2&&f.wire==0&&(f.field==3||f.field==7||f.field==9)){const unsigned char* v=f.raw+1;varint(v,p,f.field==3?e.app:f.field==7?e.list:e.before);}
    }
}
inline void entryIn(const unsigned char* p,size_t n,int level,unsigned long long app,Buf& out) {
    const unsigned char* end=p+n;Field f;
    while(p<end&&next(p,end,f)){
        if(level<2&&f.field==1&&f.wire==2){
            Buf b;bufInit(b);
            entryIn(f.data,f.len,level+1,app,b);
            putBytes(out,1,b.d,b.n);
            if(b.bad)out.bad=true;
            bufFree(b);
        }else if(level==0&&f.field==6)putBytes(out,6,kEntryType,strlen(kEntryType));
        else if(level==2&&f.field==3)putNum(out,3,app);
        else put(out,f.raw,f.rawLen);
    }
}

enum Result { kPatched, kAlready, kNothing, kNotUnderstood };
enum { kMadeTick=1, kMadeChoice=2, kMadeSeeThrough=4, kMadeEntry=8 };   // *made
// in: the rules file; views: the car's widget file (0: not read, no rule of ours then). kPatched: out = the file with
// ours after the HeaderAndDetail rule (each when the car has its widget) and the <terminalUI> rule changed (when it is
// as expected). kAlready: it has ours (read back through the link). kNothing: none of it can be done on this car, the
// file stays. kNotUnderstood: not the file this was written for. out is to be used after kPatched only.
// unblocked: layerUnblocked() of the car's widget file; 0: our page stays as it is
inline Result patch(const unsigned char* in,size_t n,const unsigned char* views,size_t viewsLen,unsigned unblocked,Buf& out,unsigned* made) {
    const unsigned char* p=in;const unsigned char* const end=in+n;
    Field top;
    *made=0;
    if(!n||!next(p,end,top)||top.field!=1||top.wire!=2||p!=end)return kNotUnderstood;
    const unsigned char* q=top.data;const unsigned char* const qe=q+top.len;
    Field main=Field(),rule=Field(),base=Field(),plain=Field(),page=Field(),multimedia=Field();unsigned long long list=0,app=0,mine=0;bool haveBase=false,havePlain=false,havePage=false,understood=true;
    while(q<qe){
        if(!next(q,qe,rule)||rule.field!=1||rule.wire!=2)return kNotUnderstood;
        if(listRule(rule.data,rule.len,kChoiceHint,&understood))*made|=kMadeChoice;
        if(listRule(rule.data,rule.len,kTickHint,&understood))*made|=kMadeTick;
        if(!havePlain&&listRule(rule.data,rule.len,"",&understood)){plain=rule;havePlain=true;}
        if(!haveBase&&listRule(rule.data,rule.len,kBaseHint,&understood)){base=rule;haveBase=true;}
        if(!havePage&&ruleFor("terminalUI",rule.data,rule.len,"",&understood)){page=rule;havePage=true;}
        if(!main.data&&ruleFor("hmiState",rule.data,rule.len,"",&understood))mainOf(rule.data,rule.len,0,&main);
        if(!understood)return kNotUnderstood;
        Entry e=Entry();entryOf(rule.data,rule.len,0,e);
        if(!e.plugin)continue;
        if(is(e.type,6,"Multimedia")&&e.before==8){multimedia=rule;list=e.list;}   // 2013 and later: 100, their row
        if(is(e.type,6,"Settings"))app=e.app;
        if(is(e.type,6,kEntryType))mine=e.list;
    }
    if(hasSeeThrough(in,n,unblocked))*made|=kMadeSeeThrough;
    if(list&&mine==list)*made|=kMadeEntry;
    if(*made)return kAlready;
    if(!haveBase)return kNotUnderstood;
    Buf ours,rules;bufInit(ours);bufInit(rules);
    int boxes=0;
    const bool choice=hasWidget(views,viewsLen,kChoiceWidget);
    Tick t;Buf ticked;bufInit(ticked);
    // the ticked row only when the car's plain list is that widget and has its values as expected
    const bool tick=havePlain&&tickProps(views,viewsLen,&t)&&derive(plain,kTickHint,0,ticked,&t);
    const bool see=unblocked&&havePage&&phonePage(page.data,page.len,ours,0,0,&boxes,unblocked,&main)&&boxes==kPageBoxes&&!ours.bad;
    const bool entry=list&&app&&!mine;
    bool ok=true;
    for(q=top.data;q<qe;){
        next(q,qe,rule);
        put(rules,rule.raw,rule.rawLen);
        if(see&&rule.raw==page.raw)putBytes(rules,1,ours.d,ours.n);
        if(entry&&rule.raw==multimedia.raw){
            Buf b;bufInit(b);
            entryIn(rule.data,rule.len,0,app,b);
            putBytes(rules,1,b.d,b.n);
            ok=ok&&!b.bad;
            bufFree(b);
        }
        if(rule.raw==base.raw){
            if(tick)put(rules,ticked.d,ticked.n);
            ok=ok&&(!choice||derive(base,kChoiceHint,kChoiceWidget,rules));
        }
    }
    putBytes(out,1,rules.d,rules.n);
    ok=ok&&!rules.bad&&!out.bad;
    bufFree(ours);bufFree(rules);bufFree(ticked);
    if(!ok)return kNotUnderstood;
    *made=(tick?kMadeTick:0)|(choice?kMadeChoice:0)|(see?kMadeSeeThrough:0)|(entry?kMadeEntry:0);
    return *made?kPatched:kNothing;
}

}   // namespace rulespatch
#endif
