// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// Host test of rules_patch.hpp:
//   g++ -Wall -Wextra -Isrc/idrive src/idrive/test_rules_patch_host.cpp -o /tmp/trp && /tmp/trp [RULES.pbg [EXPECTED.pbg]]
//   /tmp/trp [RULES.pbg [VIEWS.pbvs]]
// A made-up rules file always; with RULES.pbg (a car's hmigen_generationrules.pbg, not in the repository) also that
// one: the result is the file with our rules more; with VIEWS.pbvs (the car's widget
// file) its widgets are the ones looked up, else ours is taken as there.
#include "rules_patch.hpp"
#include <stdio.h>
#include <string>

using namespace rulespatch;
static int g_n=0, g_fail=0;
static void check(const char* what,bool ok) { ++g_n; if(!ok){++g_fail;printf("FAIL %s\n",what);} }

static std::string bytes(const Buf& b) { return std::string((const char*)b.d,b.n); }
static std::string field(unsigned f,const std::string& v) { Buf b;bufInit(b);putBytes(b,f,v.data(),v.size());const std::string s=bytes(b);bufFree(b);return s; }
static std::string num(unsigned f,unsigned long long v) { Buf b;bufInit(b);putNum(b,f,v);const std::string s=bytes(b);bufFree(b);return s; }
// a size entry as the car's file has them: name, box, then column properties (11, 12) when asked
static std::string sizeEntry(const char* name,unsigned w,bool props) {
    std::string s=field(1,name)+num(3,0)+num(4,0)+num(5,w)+num(6,50);
    if(props)s+=field(11,num(1,1654)+field(2,"left-middle"))+field(12,num(1,2513)+num(2,0));
    return s;
}
static std::string rule(const char* tag,const char* hint,const char* widgetName,bool props) {
    const std::string sizes=field(1,"moveable")+field(2,sizeEntry("default",678,props))+field(2,sizeEntry("wide",928,props));
    const std::string widget=field(1,widgetName)+field(5,sizes);
    return field(1,"")+field(3,field(2,"defaultList")+field(5,widget))+field(4,tag)+field(5,"")+field(6,"")+field(7,"")+field(8,hint)+num(9,0);
}
// BMW's rule for <terminalUI>, cut down: the containers before the two of the layer, theirs, the one after
static std::string box(const char* name,unsigned x,unsigned w) { return field(2,field(1,name)+num(3,x)+num(4,0)+num(5,w)+num(6,480)); }
static std::string part(const char* widget,const std::string& boxes,const std::string& after,unsigned long long pic=0) {
    return field(8,num(1,7)+field(5,field(1,widget)+field(5,field(1,"static")+boxes)+after)+field(8,num(2,0))+(pic?field(9,field(1,field(4,field(1,num(4,pic))))):""));
}
static std::string mainPart(unsigned x) { return field(7,field(1,"Main")+field(2,"main")+part("label2d",box("default",x,900),"")); }
static std::string bar(const char* widget) {
    return field(8,num(1,3)+num(2,0))+field(8,field(2,"defaultControlBar")+field(5,field(1,widget)+field(5,field(1,"static")+box("default",68,90))));
}
static std::string page(unsigned layerX,const std::string& layerProps,const unsigned* maskX,const char* layer,unsigned mainX=68,const char* barWidget="toolbarlist2d",const char* type="") {
    std::string mask;
    for(int i=0;i<4;++i)mask+=part("image2d",box("default",maskX[i],320),field(11,num(1,4)+num(2,5)),0x17000000u+61250-i);
    const std::string a=mainPart(mainX)+(barWidget?field(7,field(1,"ToolbarComponents")+bar(barWidget)):"");
    return field(1,field(1,"")+field(2,field(1,"state")+a+field(7,field(1,layer)+field(2,"layerProjection")+part("layerrectangle2d",box("default",layerX,1280)+box("narrow",layerX,800),layerProps))
        +field(7,field(1,"Mask")+field(2,"maskOverlay")+mask)+field(7,field(1,"controller")))+field(4,"terminalUI")+field(5,"")+field(6,type)+field(8,"")+num(9,0));
}
// the rule iDrive takes for a page of this type (HmiMain3D, all versions since 2013): one with the app's applicationType before
// one without, of equal ones the first; the page's modelType is not looked at. true: it is ours
static bool pageIsOurs(const std::string& rules,const char* type) {
    const unsigned char *p=(const unsigned char*)rules.data(),*end=p+rules.size();
    Field f,best=Field();int score=99;bool ok=true;
    while(p<end&&next(p,end,f)){
        Entry e=Entry();entryOf(f.data,f.len,0,e);
        const int n=is(e.type,6,type)?8:10;
        if(ruleFor("terminalUI",f.data,f.len,"",&ok)&&n<score){best=f;score=n;}
    }
    return best.data&&hasSeeThrough(best.data,best.len,2072);
}
// a menu entry's rule as the car's file has them
static std::string entry(const char* type,unsigned app,unsigned list,unsigned before,unsigned page) {
    return field(1,field(1,field(1,num(1,page)+num(2,page+1)+num(3,app)+num(7,list)+num(8,112)+num(9,before)+num(10,0)))+field(4,"pluginApp")+field(5,"")+field(6,type)+field(7,"")+field(8,"")+num(9,0));
}
static std::string file(const std::string& rules) { return field(1,rules); }
static bool readFile(const char* path,std::string& out) {
    FILE* f=fopen(path,"rb");
    if(!f)return false;
    char b[4096];size_t n;
    out.clear();
    while((n=fread(b,1,sizeof(b),f))>0)out.append(b,n);
    fclose(f);
    return true;
}
static const std::string kBoth=field(1,"column7listrowdyn2d")+field(1,kChoiceWidget);
static unsigned g_made;
static unsigned g_unblocked=2072;   // layerUnblocked() of the widget file
static Result run(const std::string& in,std::string& out,const std::string& views=kBoth) {
    Buf b;bufInit(b);
    const Result r=patch((const unsigned char*)in.data(),in.size(),(const unsigned char*)views.data(),views.size(),g_unblocked,b,&g_made);
    out=bytes(b);bufFree(b);
    return r;
}

int main(int argc,char** argv) {
    const std::string plain=field(1,rule("list","","column7listrowdyn2d",true));
    const std::string base=field(1,rule("list","HeaderAndDetail","lista1_2_cur_2coltype2d",true));
    const std::string button=field(1,rule("button","HeaderAndDetail","imagetextbutton_detail2d",true));
    const std::string list=field(1,field(1,"")+field(2,field(1,"state")+mainPart(150)+field(7,field(1,"controller")))+field(4,"hmiState")+field(8,""));   // iDrive's list pages
    // our page's type: BMW's layer 68 from the left, its side pictures on the display, a bar for buttons
    const unsigned maskAt[4]={0,0,796,960}, maskOff[4]={1280,1280,1280,1280};
    const std::string bmwPage=page(68,"",maskAt,"Layer");
    const std::string layerOn=field(11,num(1,2072)+num(2,1));
    const std::string ourPage=bmwPage+page(0,layerOn,maskOff,"Layer",150,"label2d",kEntryType);   // BMW's own stays
    const std::string in=file(plain+button+base+bmwPage+list+plain);
    std::string out,again;
    check("a rules file with the base rule: patched, both",run(in,out)==kPatched&&g_made==6);
    // ours: the base rule under the other widget's name, its sizes without their properties, nothing added
    const std::string choice=field(1,rule("list","Choice",kChoiceWidget,false));
    check("one rule after the base rule; after BMW's page rule ours: the layer at 0 and unblocked, the side pictures off, the lists' main part, no bar; the rest byte for byte",out==file(plain+button+base+choice+ourPage+list+plain));
    check("our page gets ours, also with BMW's rules read before it (another plug-in came first)",
        pageIsOurs(ourPage,"CarSharing")&&pageIsOurs(bmwPage+ourPage,"CarSharing"));
    check("another app's page of this type gets BMW's",!pageIsOurs(ourPage,"TerminalUI"));
    check("the page's rule is known: ours",hasSeeThrough((const unsigned char*)out.data(),out.size(),g_unblocked));
    check("the page's rule is known: BMW's",!hasSeeThrough((const unsigned char*)in.data(),in.size(),g_unblocked));
    check("patched again (read back through the link): already there, the same two",run(out,again)==kAlready&&g_made==6);
    check("read back without the widget file: the same",run(out,again,"")==kAlready&&g_made==6);
    {   // a widget the car does not have: no rule for it
        std::string o;
        const std::string none=field(1,"column7listrowdyn2d"), choiceOnly=none+field(1,kChoiceWidget);
        check("neither: the page alone",run(in,o,none)==kPatched&&g_made==4&&o==file(plain+button+base+ourPage+list+plain));
        check("the page alone, read back: already there",run(o,again,none)==kAlready&&g_made==4);
        check("neither and no page rule: nothing to do",run(file(plain+button+base),o,none)==kNothing&&g_made==0);
        check("the widget file not read: as neither",run(file(plain+button+base),o,"")==kNothing);
        check("a longer name that ends in ours is not ours",!hasWidget((const unsigned char*)field(1,std::string("x")+kChoiceWidget).data(),3+strlen(kChoiceWidget),kChoiceWidget));
        check("ours is found",hasWidget((const unsigned char*)choiceOnly.data(),choiceOnly.size(),kChoiceWidget)&&!hasWidget((const unsigned char*)none.data(),none.size(),kChoiceWidget));
    }
    {   // a page rule that is not as expected, or none: as it was, the lists' rules all the same
        std::string o;
        const std::string other=page(68,"",maskAt,"Layer2");
        check("no container of that name: the page's rule as it was",run(file(plain+button+base+other),o)==kPatched&&g_made==2&&o==file(plain+button+base+choice+other)&&!hasSeeThrough((const unsigned char*)o.data(),o.size(),g_unblocked));
        const std::string noBar=page(68,"",maskAt,"Layer",68,0);
        check("no toolbar in it: the page's rule as it was",run(file(plain+button+base+noBar),o)==kPatched&&g_made==2&&o==file(plain+button+base+choice+noBar));
        check("no list page's rule: the main part as it was",run(file(plain+button+base+bmwPage),o)==kPatched&&g_made==6
            &&o==file(plain+button+base+choice+bmwPage+page(0,layerOn,maskOff,"Layer",68,"label2d",kEntryType)));
        check("no such page rule: the lists' rules alone",run(file(plain+button+base),o)==kPatched&&o==file(plain+button+base+choice));
    }
    {   // our menu entry: 2012 software has no rule for our type, and Multimedia's entries go before row 8 there
        std::string o;
        const std::string any=entry("",0,1145,0,22004),settings=entry("Settings",9,1145,0,22004),old=entry("Multimedia",1,617,8,27014),later=entry("Multimedia",1,617,100,27014);
        const std::string own=entry(kEntryType,9,617,8,27014),bmws=entry(kEntryType,16,4887,0,22004),lists=base+plain,ours=base+choice+plain;
        check("2012: Multimedia's rule once more, ours, with Settings' application",run(file(any+settings+old+lists),o)==kPatched&&g_made==10&&o==file(any+settings+old+own+ours));
        check("2012, read back: already there",run(o,again)==kAlready&&g_made==10);
        check("Multimedia before Settings: the same",run(file(any+old+settings+lists),o)==kPatched&&o==file(any+old+own+settings+ours));
        check("2013: its own row, no rule",run(file(any+settings+later+lists),o)==kPatched&&g_made==2&&o==file(any+settings+later+ours));
        check("2014: BMW has a rule for the type, no other",run(file(any+settings+later+bmws+lists),o)==kPatched&&g_made==2&&o==file(any+settings+later+bmws+ours));
        check("no Settings rule: none",run(file(any+old+lists),o)==kPatched&&g_made==2&&o==file(any+old+ours));
    }
    check("no base rule: not understood",run(file(plain+button),out)==kNotUnderstood);
    check("no plain list rule: patched all the same",run(file(button+base),out)==kPatched);
    check("empty: not understood",run("",out)==kNotUnderstood);
    check("cut short: not understood",run(in.substr(0,in.size()-3),out)==kNotUnderstood);
    check("something after the rules: not understood",run(in+num(2,1),out)==kNotUnderstood);
    check("not a protobuf: not understood",run(std::string("\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff",12),out)==kNotUnderstood);
    {   // a base rule whose widget has no name
        const std::string sizes=field(1,"moveable")+field(2,sizeEntry("default",678,false));
        const std::string odd=field(1,"")+field(3,field(2,"defaultList")+field(5,field(5,sizes)))+field(4,"list")+field(8,"HeaderAndDetail");
        check("a base rule without a widget name: not understood",run(file(plain+field(1,odd)),out)==kNotUnderstood);
    }
    {   // the tick pictures of a widget, by its name; the properties in any order, other values between them
        struct W { static std::string pic(unsigned id,unsigned long long v) { return field(2,num(1,id)+num(11,v)); } };
        const unsigned long long t=0x17000000ull;
        const std::string seven=W::pic(705,t|11)+W::pic(702,t|10)+field(2,num(1,300)+num(18,99))+W::pic(710,t|16)+W::pic(706,t|12)
            +W::pic(707,t|13)+W::pic(708,t|14)+W::pic(709,t|15);
        const std::string six=W::pic(702,t|10)+W::pic(705,t|11)+W::pic(706,t|12)+W::pic(707,t|13)+W::pic(708,t|14)+W::pic(709,t|15);
        const std::string names=field(1,"other2d")+field(1,"tick2d")+field(1,"short2d")+field(1,"odd2d")+field(1,"same2d");
        const std::string widgets=field(2,field(3,"x"))+field(2,field(3,"x")+field(2,seven))+field(2,field(2,six))
            +field(2,field(2,six+W::pic(711,0x2b000000ull|5)))+field(2,field(2,six+W::pic(704,t|11)));
        const std::string v=names+widgets;
        const unsigned char* d=(const unsigned char*)v.data();
        unsigned on=1,off=2;
        check("tick pictures: the second and third by property",tickPictures(d,v.size(),"tick2d",&on,&off)&&on==11&&off==12);
        on=1;off=2;
        check("tick pictures: no such widget",!tickPictures(d,v.size(),"none2d",&on,&off)&&on==1&&off==2);
        check("tick pictures: a widget without pictures",!tickPictures(d,v.size(),"other2d",&on,&off)&&on==1&&off==2);
        check("tick pictures: six of them",!tickPictures(d,v.size(),"short2d",&on,&off)&&on==1&&off==2);
        check("tick pictures: a picture of another kind",!tickPictures(d,v.size(),"odd2d",&on,&off)&&on==1&&off==2);
        check("tick pictures: on and off the same",!tickPictures(d,v.size(),"same2d",&on,&off)&&on==1&&off==2);
        check("tick pictures: no file",!tickPictures(0,0,"tick2d",&on,&off));
        check("tick pictures: cut short",!tickPictures(d,v.size()-3,"same2d",&on,&off));
    }
    {   // the ticked row: the plain list's rule with two properties, their numbers by their place in the widget
        struct W { static std::string val(unsigned id,unsigned kind) { return field(2,num(1,id)+(kind==7?std::string("\x3d\0\0\0\x3f",5):num(kind,0))); }
                   static std::string plainWidget(int count,unsigned yKind) {
                       std::string s;
                       for(int i=count-1;i>=0;--i)s+=val(1000+2*i,i==13?7:i==14?yKind:6);
                       return s; } };
        const std::string names=field(1,kChoiceWidget)+field(1,kPlainWidget);
        const std::string good=names+field(2,field(3,"x"))+field(2,field(2,W::plainWidget(83,7)));
        const std::string fewer=names+field(2,field(3,"x"))+field(2,field(2,W::plainWidget(82,7)));
        const std::string kind=names+field(2,field(3,"x"))+field(2,field(2,W::plainWidget(83,6)));
        Tick t;t.margin=t.y=0;
        check("tick: the 15th and the 77th value",tickProps((const unsigned char*)good.data(),good.size(),&t)&&t.y==1028&&t.margin==1152);
        check("tick: a value fewer",!tickProps((const unsigned char*)fewer.data(),fewer.size(),&t));
        check("tick: not a float there",!tickProps((const unsigned char*)kind.data(),kind.size(),&t));
        check("tick: no file",!tickProps(0,0,&t));
        std::string o;
        // the plain rule's widget as it is, then margin 2 and y 0.70
        const std::string sizes=field(1,"moveable")+field(2,sizeEntry("default",678,true))+field(2,sizeEntry("wide",928,true));
        const std::string widget=field(1,kPlainWidget)+field(5,sizes)+field(11,num(1,1152)+num(2,2))+field(16,num(1,1028)+std::string("\x15\x33\x33\x33\x3f",5));
        const std::string ticked=field(1,field(1,"")+field(3,field(2,"defaultList")+field(5,widget))+field(4,"list")+field(5,"")+field(6,"")+field(7,"")+field(8,"Tick")+num(9,0));
        check("the widget file with the plain list's values: the ticked row too",run(in,o,good)==kPatched&&g_made==7&&o==file(plain+button+base+ticked+choice+ourPage+list+plain));
        check("the ticked row, read back: already there",run(o,again,"")==kAlready&&g_made==7);
        check("fewer values: no ticked row",run(in,o,fewer)==kPatched&&g_made==6);
        const std::string otherPlain=field(1,rule("list","","someotherlist2d",true));
        check("the plain rule is another widget: no ticked row",run(file(otherPlain+button+base+bmwPage),o,good)==kPatched&&g_made==6);
    }
    {   // the layer widget's LayerUnblocked, by its place among the widget's values
        struct W { static std::string val(unsigned id) { return field(2,num(1,id)+num(2,0)+num(6,0)); }
                   static std::string layer(unsigned base,bool gap,int more) {
                       std::string s=val(9)+val(20)+val(30)+val(base-300);
                       for(unsigned i=0;i<11;++i)if(i!=4||!gap)s+=val(base+i);
                       s+=val(base+400)+val(base+700);
                       for(int i=0;i<more;++i)s+=val(base+800+i);
                       return s; } };
        const std::string names=field(1,"other2d")+field(1,kLayerWidget);
        const std::string good=names+field(2,field(3,"x"))+field(2,field(2,W::layer(2029,true,0)));
        const std::string full=names+field(2,field(3,"x"))+field(2,field(2,W::layer(2029,false,0)));
        const std::string more=names+field(2,field(3,"x"))+field(2,field(2,W::layer(2029,true,1)));
        check("layer: the last of the Layer values",layerUnblocked((const unsigned char*)good.data(),good.size())==2039);
        check("layer: another value among them",layerUnblocked((const unsigned char*)full.data(),full.size())==0);
        check("layer: one value more",layerUnblocked((const unsigned char*)more.data(),more.size())==0);
        check("layer: no such widget",layerUnblocked((const unsigned char*)names.data(),names.size())==0);
        check("layer: no file",layerUnblocked(0,0)==0);
        std::string o;
        g_unblocked=0;
        check("no layer property: the list rule, our page as it was",run(in,o)==kPatched&&g_made==2);
        g_unblocked=2072;
    }
    if(argc>1){
        std::string real,views=kBoth;
        if(!readFile(argv[1],real)){printf("cannot read %s\n",argv[1]);return 2;}
        if(argc>2&&!readFile(argv[2],views)){printf("cannot read %s\n",argv[2]);return 2;}
        if(argc>2){
            g_unblocked=layerUnblocked((const unsigned char*)views.data(),views.size());
            check("the car's widgets: the layer's unblocked property",g_unblocked!=0);
            printf("LayerUnblocked %u\n",g_unblocked);
        }
        const unsigned all=argc>2?7u:6u;   // the ticked row needs the widget file
        check("the car's file: patched, all of ours",run(real,out,views)==kPatched&&(g_made&7u)==all);
        const int entries=g_made&kMadeEntry?1:0;
        printf("our entry in Multimedia: %s\n",entries?"yes (2012)":"no");
        check("the car's file: our page is see-through",hasSeeThrough((const unsigned char*)out.data(),out.size(),g_unblocked)&&!hasSeeThrough((const unsigned char*)real.data(),real.size(),g_unblocked));
        // rule by rule: ours come after the base rule and after the page's, the others are the car's bytes
        const unsigned char *a=(const unsigned char*)real.data(),*b=(const unsigned char*)out.data();
        Field ta,tb,ra,rb;
        if(next(a,a+real.size(),ta)&&next(b,b+out.size(),tb)){
            int added=0;bool ok=true;
            const unsigned char *pa=ta.data,*pb=tb.data;
            while(ok&&pb<tb.data+tb.len){
                ok=next(pb,tb.data+tb.len,rb);
                if(listRule(rb.data,rb.len,kChoiceHint,&ok)||listRule(rb.data,rb.len,kTickHint,&ok)){++added;continue;}
                Entry e=Entry();entryOf(rb.data,rb.len,0,e);
                if(ruleFor("terminalUI",rb.data,rb.len,"",&ok)&&is(e.type,6,kEntryType)){++added;continue;}
                if(entries&&e.plugin&&is(e.type,6,kEntryType)){++added;continue;}
                ok=ok&&pa<ta.data+ta.len&&next(pa,ta.data+ta.len,ra)&&ra.rawLen==rb.rawLen&&!memcmp(ra.raw,rb.raw,ra.rawLen);
            }
            check("the car's file: our rules more, all of the car's as they were",ok&&pa==ta.data+ta.len&&added==(argc>2?3:2)+entries);
        }else check("the car's file: one message",false);
        check("the car's file: patched again is already there",run(out,again)==kAlready);
        if(argc>2){
            unsigned on=0,off=0,markOn=0,markOff=0;
            const unsigned char* d=(const unsigned char*)views.data();
            check("the car's widgets: the checkbox pictures",tickPictures(d,views.size(),"checkablebutton2d",&on,&off));
            check("the car's widgets: the check mark pictures",tickPictures(d,views.size(),"selectionlist2d",&markOn,&markOff));
            printf("checkbox %u / %u, check mark %u / %u\n",on,off,markOn,markOff);
        }
    }
    printf("%d checks, %d failed\n",g_n,g_fail);
    return g_fail!=0;
}
