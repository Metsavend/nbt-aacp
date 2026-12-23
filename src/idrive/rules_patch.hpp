// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// rules_patch.hpp - three more rules for iDrive's plugin pages, made at run time out of the car's own rules file.
// iDrive picks a plugin component's widget by the rules in /opt/hmi/data/ro/app/hmigenengine/hmigen_generationrules.pbg
// (protobuf: one message, field 1, of rules, field 1 each; a rule: 3 = the component with its widget (5: 1 name,
// 5 sizes, then widget properties: 10 a text, 11 an int, 16 a float), 4 = the XML tag, 8 = the model's modelType).
// Ours, for a <list> whose raListModel has that modelType:
//   "Language": a name and at the right its value in a box, as Settings > Time/date draws "Time zone". There it is the
//     widget lista1_language2d, whose columns are fixed (the box 398 right of the name, made for Settings' 678 wide
//     pages: on a plugin's 928 wide page it stood in the middle; nothing moves it). So the row is made of the plain
//     list's widget (column7listrowdyn2d), whose columns are properties: 1 the name, 2 .. 4 the box, as the three
//     pictures that widget draws it from (left, middle, right), 5 the value, which starts to the right of the box and
//     is moved back over it (Column5Offset). The car's plain list rule with the sizes' own properties left out (the
//     widths among them: -1, which the list then sets itself) and these added: Column1 / 5TextCuttingStyle 853 / 901 =
//     noCut, Column1Width .. Column5Width 857, 870, 884, 895, 905, Column3TextureWrapU 881 = default (the middle
//     picture as wide as its column), Column5Offset 898, LineHeightMin / Max 2111 / 2107 = 50 (the pictures' height).
//     On the page the box is 816 .. 1106, the value from 826 with room for about 265.
//   "Tick": a row with a tick at its left as iDrive's checkbox rows have it (column 1 a picture of iDrive's own
//     checkbox, column 2 the text). The car's plain list rule (no modelType) with two widget properties added:
//     LeftMarginWidth 2088 = 2 (the row starts where a checkbox row does) and Column1Y 861 = 0.70 (the picture at the
//     text's height).
//   "Choice": a row of two lines with a picture at its left, as Time/date > Time zone's rows (there listb2type2d,
//     whose check mark is the row's own state, which a plugin's list cannot set; listc2type2d is the same row with
//     the picture out of the list: column 1 the mark, 2 the name, 3 what it does). The "HeaderAndDetail" rule with
//     the widget's name changed, the sizes' column properties left out and the Time zone list's properties added
//     (TopTextCuttingStyle 3347 = noCut, BottomTextAlignment 521 = left-top), with BottomFontSize 481 = 32 as there
//     (about 58 letters in a line).
// And one change in the car's own rule for <terminalUI>, our page's type (seeThroughPage). It has BMW's see-through layer
//   for a video source (container "Layer"): a texture over the whole page whose alpha replaces the page's, 0 in it, so a
//   window behind iDrive's shows there and iDrive draws its popups over it. The state's property 49
//   (TERMINALUI_VIDEMODEVISIBLE) switches it. BMW's video service also "unblocks" it (LayerUnblocked 2072, else it is
//   black): on from the start here. The container "Mask" has two pictures over the page's sides ("press MENU to exit"):
//   moved out of the display, they would lie over the phone's picture.
//   BMW's own page of this type is its MirrorLink plugin's (TerminalUIApp): it loses the two pictures as well.
// The three go right after the HeaderAndDetail rule, every other byte of the file as it was. Emulator 2026-12-21 / 22: the
// rows drew that way; without the rules the same lists draw as plain columns.
// No STL (the plugin is built without exceptions). Pure, host-tested (test_rules_patch_host.cpp).
#ifndef NBT_RULES_PATCH_HPP
#define NBT_RULES_PATCH_HPP

#include <stdlib.h>
#include <string.h>

namespace rulespatch {

const char* const kBoxedHint="Language";            // the raListModels' modelType in NbtAndroidAuto.xml
const char* const kBaseHint="HeaderAndDetail";
const char* const kTickHint="Tick";
const unsigned kTickMargin=2088, kTickMarginValue=2, kTickY=861;
const unsigned char kTickYValue[4]={0x33,0x33,0x33,0x3f};   // 0.70f, little-endian
const char* const kChoiceHint="Choice";
const char* const kChoiceWidget="listc2type2d";
const unsigned kChoiceTopCut=3347, kChoiceBottomAlign=521, kChoiceBottomFont=481, kChoiceBottomFontValue=32;
const unsigned kLayerUnblocked=2072;
const int kDisplayWidth=1280, kPageBoxes=6;         // the boxes of "Layer" (2) and "Mask" (4)
const unsigned kBoxedCut[2]={853,901};              // Column1TextCuttingStyle, Column5TextCuttingStyle
const unsigned kBoxedWrap=881;                      // Column3TextureWrapU
const struct { unsigned id; int value; } kBoxedNumbers[]={{857,612},{870,54},{884,186},{895,50},{905,10},   // Column1Width ..
                                                          {898,-278},{2111,50},{2107,50}};   // Column5Offset, LineHeightMin / Max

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
inline void propText(Buf& out,unsigned id,const char* value) {
    Buf prop;bufInit(prop);
    putNum(prop,1,id);putBytes(prop,2,value,strlen(value));
    putBytes(out,10,prop.d,prop.n);
    if(prop.bad)out.bad=true;
    bufFree(prop);
}
enum Kind { kBoxed, kTick, kChoice };
// the widget with the sizes' properties left out, and its name changed where one is given; *names: how many it had
inline bool bare(const unsigned char* p,size_t n,Buf& out,const char* name,int* names) {
    const unsigned char* end=p+n;Field f;
    *names=0;
    while(p<end){
        if(!next(p,end,f))return false;
        if(f.field==1&&f.wire==2){++*names;if(name)putBytes(out,1,name,strlen(name));else put(out,f.raw,f.rawLen);}
        else if(f.field==5&&f.wire==2){
            Buf s;bufInit(s);
            const bool ok=sizes(f.data,f.len,s);
            putBytes(out,5,s.d,s.n);
            const bool bad=s.bad;bufFree(s);
            if(!ok||bad)return false;
        }else put(out,f.raw,f.rawLen);
    }
    return true;
}
inline bool boxedWidget(const unsigned char* p,size_t n,Buf& out) {
    int names;
    if(!bare(p,n,out,0,&names))return false;
    for(int i=0;i<2;++i)propText(out,kBoxedCut[i],"noCut");
    propText(out,kBoxedWrap,"default");
    for(size_t i=0;i<sizeof(kBoxedNumbers)/sizeof(kBoxedNumbers[0]);++i)
        propNum(out,kBoxedNumbers[i].id,(unsigned long long)(long long)kBoxedNumbers[i].value);
    return names==1&&!out.bad;
}
inline bool choiceWidget(const unsigned char* p,size_t n,Buf& out) {
    int names;
    if(!bare(p,n,out,kChoiceWidget,&names))return false;
    propText(out,kChoiceTopCut,"noCut");
    propText(out,kChoiceBottomAlign,"left-top");
    propNum(out,kChoiceBottomFont,kChoiceBottomFontValue);
    return names==1&&!out.bad;
}
// the plain list's widget as it is, then the two properties of a ticked row
inline bool tickWidget(const unsigned char* p,size_t n,Buf& out) {
    const unsigned char* end=p+n;Field f;int names=0;
    while(p<end){
        if(!next(p,end,f))return false;
        if(f.field==1&&f.wire==2)++names;
    }
    put(out,end-n,n);
    Buf prop;bufInit(prop);
    putNum(prop,1,kTickMargin);putNum(prop,2,kTickMarginValue);
    putBytes(out,11,prop.d,prop.n);
    prop.n=0;
    putNum(prop,1,kTickY);putVarint(prop,2u<<3|5);put(prop,kTickYValue,4);
    putBytes(out,16,prop.d,prop.n);
    const bool bad=prop.bad;bufFree(prop);
    return names==1&&!bad;
}
inline bool component(const unsigned char* p,size_t n,Buf& out,Kind kind) {
    const unsigned char* end=p+n;Field f;int widgets=0;
    while(p<end){
        if(!next(p,end,f))return false;
        if(f.field!=5||f.wire!=2){put(out,f.raw,f.rawLen);continue;}
        Buf w;bufInit(w);
        const bool ok=kind==kBoxed?boxedWidget(f.data,f.len,w):kind==kTick?tickWidget(f.data,f.len,w):choiceWidget(f.data,f.len,w);
        putBytes(out,5,w.d,w.n);
        const bool bad=w.bad;bufFree(w);
        if(!ok||bad)return false;
        ++widgets;
    }
    return widgets==1;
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
// the <terminalUI> rule: "Layer" from the left edge (BMW leaves its toolbar free) and unblocked, "Mask" to the right of
// the display. level: how deep in state 2, container 7, component 8, widget 5, sizes 5, box 2; x: where the boxes go
inline bool seeThroughPage(const unsigned char* p,size_t n,Buf& out,int level,int x,int* boxes) {
    static const unsigned kPath[]={2,7,8,5,5,2};
    const unsigned char* end=p+n;Field f;
    while(p<end){
        if(!next(p,end,f))return false;
        if(level==6&&f.field==3){putNum(out,3,x);++*boxes;continue;}
        bool in=level<6&&f.field==kPath[level]&&f.wire==2;
        if(in&&level==1){
            Field name;const unsigned char* q=f.data;
            if(!next(q,f.data+f.len,name))return false;
            const bool layer=is(name,1,"Layer");
            in=layer||is(name,1,"Mask");x=layer?0:kDisplayWidth;
        }
        if(!in){put(out,f.raw,f.rawLen);continue;}
        Buf b;bufInit(b);
        const bool ok=seeThroughPage(f.data,f.len,b,level+1,x,boxes);
        if(level==3&&x==0)propNum(b,kLayerUnblocked,1);
        putBytes(out,f.field,b.d,b.n);
        const bool bad=b.bad;bufFree(b);
        if(!ok||bad)return false;
    }
    return true;
}
// a rules file with that change (BMW's has the property nowhere)
inline bool hasSeeThrough(const unsigned char* p,size_t n) {
    Buf b;bufInit(b);propNum(b,kLayerUnblocked,1);
    bool found=false;
    for(size_t i=0;!found&&!b.bad&&i+b.n<=n;++i)found=!memcmp(p+i,b.d,b.n);
    bufFree(b);
    return found;
}

// one of ours out of the car's rule: its component's widget changed, hint as its modelType; as an entry of the rules
inline bool derive(const Field& from,const char* hint,Kind kind,Buf& entry) {
    Buf ours;bufInit(ours);
    const unsigned char* r=from.data;const unsigned char* const re=r+from.len;
    Field f;int components=0,hints=0;bool ok=true;
    while(ok&&r<re){
        if(!next(r,re,f)){ok=false;break;}
        if(f.field==3&&f.wire==2){
            Buf c;bufInit(c);
            ok=component(f.data,f.len,c,kind)&&!c.bad;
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

enum Result { kPatched, kAlready, kNotUnderstood };
// in: the rules file. kPatched: out = the file with our three rules after the HeaderAndDetail one and the <terminalUI>
// rule changed (as it was where it is not as expected: hasSeeThrough). kAlready: it has them (ours, read back through the
// link). kNotUnderstood: not the file this was written for, out is not to be used.
inline Result patch(const unsigned char* in,size_t n,Buf& out) {
    const unsigned char* p=in;const unsigned char* const end=in+n;
    Field top;
    if(!n||!next(p,end,top)||top.field!=1||top.wire!=2||p!=end)return kNotUnderstood;
    const unsigned char* q=top.data;const unsigned char* const qe=q+top.len;
    Field rule=Field(),base,plain,page=Field();bool haveBase=false,havePlain=false,havePage=false,boxed=false,ticked=false,choice=false,understood=true;
    while(q<qe){
        if(!next(q,qe,rule)||rule.field!=1||rule.wire!=2)return kNotUnderstood;
        if(listRule(rule.data,rule.len,kBoxedHint,&understood))boxed=true;
        if(listRule(rule.data,rule.len,kTickHint,&understood))ticked=true;
        if(listRule(rule.data,rule.len,kChoiceHint,&understood))choice=true;
        if(!haveBase&&listRule(rule.data,rule.len,kBaseHint,&understood)){base=rule;haveBase=true;}
        if(!havePlain&&listRule(rule.data,rule.len,"",&understood)){plain=rule;havePlain=true;}
        if(!havePage&&ruleFor("terminalUI",rule.data,rule.len,"",&understood)){page=rule;havePage=true;}
        if(!understood)return kNotUnderstood;
    }
    if(boxed&&ticked&&choice)return kAlready;
    if(boxed||ticked||choice||!haveBase||!havePlain)return kNotUnderstood;
    Buf ours,rules;bufInit(ours);bufInit(rules);
    int boxes=0;
    const bool see=havePage&&seeThroughPage(page.data,page.len,ours,0,0,&boxes)&&boxes==kPageBoxes&&!ours.bad;
    bool ok=true;
    for(q=top.data;q<qe;){
        next(q,qe,rule);
        if(see&&rule.raw==page.raw)putBytes(rules,1,ours.d,ours.n);
        else put(rules,rule.raw,rule.rawLen);
        if(rule.raw==base.raw)ok=derive(plain,kBoxedHint,kBoxed,rules)&&derive(plain,kTickHint,kTick,rules)&&derive(base,kChoiceHint,kChoice,rules);
    }
    putBytes(out,1,rules.d,rules.n);
    ok=ok&&!rules.bad&&!out.bad;
    bufFree(ours);bufFree(rules);
    return ok?kPatched:kNotUnderstood;
}

}   // namespace rulespatch
#endif
