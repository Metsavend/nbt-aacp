// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// Host test of rules_patch.hpp:
//   g++ -Wall -Wextra -Isrc/idrive src/idrive/test_rules_patch_host.cpp -o /tmp/trp && /tmp/trp [RULES.pbg [EXPECTED.pbg]]
// A made-up rules file always; with RULES.pbg (a car's hmigen_generationrules.pbg, not in the repository) also that
// one: the result is the file with three rules more and our page's rule changed, and EXPECTED.pbg's bytes when given.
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
// BMW's rule for <terminalUI>, cut down: the container before the two of interest, theirs, the one after
static std::string box(const char* name,unsigned x,unsigned w) { return field(2,field(1,name)+num(3,x)+num(4,0)+num(5,w)+num(6,480)); }
static std::string part(const char* widget,const std::string& boxes,const std::string& after) {
    return field(8,num(1,7)+field(5,field(1,widget)+field(5,field(1,"static")+boxes)+after)+field(8,num(2,0)));
}
static std::string page(unsigned layerX,const std::string& layerProps,const unsigned* maskX,const char* layer) {
    std::string mask;
    for(int i=0;i<4;++i)mask+=part("image2d",box("default",maskX[i],320),field(11,num(1,4)+num(2,5)));
    const std::string a=field(7,field(1,"Main")+field(2,"main")+part("label2d",box("default",68,900),""));
    return field(1,field(1,"")+field(2,field(1,"state")+a+field(7,field(1,layer)+field(2,"layerProjection")+part("layerrectangle2d",box("default",layerX,1280)+box("narrow",layerX,800),layerProps))
        +field(7,field(1,"Mask")+field(2,"maskOverlay")+mask)+field(7,field(1,"controller")))+field(4,"terminalUI")+field(5,"")+field(8,"")+num(9,0));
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
static Result run(const std::string& in,std::string& out) {
    Buf b;bufInit(b);
    const Result r=patch((const unsigned char*)in.data(),in.size(),b);
    out=bytes(b);bufFree(b);
    return r;
}

int main(int argc,char** argv) {
    const std::string plain=field(1,rule("list","","column7listrowdyn2d",true));
    const std::string base=field(1,rule("list","HeaderAndDetail","lista1_2_cur_2coltype2d",true));
    const std::string button=field(1,rule("button","HeaderAndDetail","imagetextbutton_detail2d",true));
    // our page's type: BMW's layer 68 from the left, its side pictures on the display
    const unsigned maskAt[4]={0,0,796,960}, maskOff[4]={1280,1280,1280,1280};
    const std::string bmwPage=page(68,"",maskAt,"Layer");
    const std::string ourPage=page(0,field(11,num(1,2072)+num(2,1)),maskOff,"Layer");
    const std::string in=file(plain+button+base+bmwPage+plain);
    std::string out,again;
    check("a rules file with the base rule: patched",run(in,out)==kPatched);
    // ours: the plain list rule, its sizes without their properties, then the boxed row's
    const std::string sizes=field(1,"moveable")+field(2,sizeEntry("default",678,false))+field(2,sizeEntry("wide",928,false));
    const int numbers[][2]={{857,612},{870,54},{884,186},{895,50},{905,10},{898,-278},{2111,50},{2107,50}};
    std::string boxed=field(10,num(1,853)+field(2,"noCut"))+field(10,num(1,901)+field(2,"noCut"))+field(10,num(1,881)+field(2,"default"));
    for(int i=0;i<8;++i)boxed+=field(11,num(1,numbers[i][0])+num(2,(unsigned long long)(long long)numbers[i][1]));
    const std::string ours=field(1,"")+field(3,field(2,"defaultList")+field(5,field(1,"column7listrowdyn2d")+field(5,sizes)+boxed))
                           +field(4,"list")+field(5,"")+field(6,"")+field(7,"")+field(8,"Language")+num(9,0);
    // the tick's: the plain list rule, its widget with LeftMarginWidth 2088 = 2 and Column1Y 861 = 0.70 after it
    const std::string plainSizes=field(1,"moveable")+field(2,sizeEntry("default",678,true))+field(2,sizeEntry("wide",928,true));
    const std::string props("\x5a\x05\x08\xa8\x10\x10\x02\x82\x01\x08\x08\xdd\x06\x15\x33\x33\x33\x3f",18);
    const std::string tick=field(1,"")+field(3,field(2,"defaultList")+field(5,field(1,"column7listrowdyn2d")+field(5,plainSizes)+props))
                           +field(4,"list")+field(5,"")+field(6,"")+field(7,"")+field(8,"Tick")+num(9,0);
    // the options': the base rule with the two line widget's name, no column properties, the Time zone list's
    const std::string choiceProps=field(10,num(1,3347)+field(2,"noCut"))+field(10,num(1,521)+field(2,"left-top"))+field(11,num(1,481)+num(2,32));
    const std::string choice=field(1,"")+field(3,field(2,"defaultList")+field(5,field(1,kChoiceWidget)+field(5,sizes)+choiceProps))
                             +field(4,"list")+field(5,"")+field(6,"")+field(7,"")+field(8,"Choice")+num(9,0);
    const std::string three=plain+button+base+field(1,ours)+field(1,tick)+field(1,choice);
    check("three rules after the base rule, our page's with the layer at 0 and unblocked, the side pictures off, the rest byte for byte",out==file(three+ourPage+plain));
    check("the page's rule is known: ours",hasSeeThrough((const unsigned char*)out.data(),out.size()));
    check("the page's rule is known: BMW's",!hasSeeThrough((const unsigned char*)in.data(),in.size()));
    check("patched again (read back through the link): already there",run(out,again)==kAlready);
    {   // a page rule that is not as expected, or none: as it was, the lists' three rules all the same
        std::string o;
        const std::string other=page(68,"",maskAt,"Layer2");
        check("no container of that name: the page's rule as it was",run(file(plain+button+base+other),o)==kPatched&&o==file(three+other)&&!hasSeeThrough((const unsigned char*)o.data(),o.size()));
        check("no such page rule: the lists' three rules alone",run(file(plain+button+base),o)==kPatched&&o==file(three));
    }
    check("no base rule: not understood",run(file(plain+button),out)==kNotUnderstood);
    check("no plain list rule: not understood",run(file(button+base),out)==kNotUnderstood);
    check("only one of ours there: not understood",run(file(plain+base+field(1,ours)),out)==kNotUnderstood);
    check("only two of ours there (the rules of the version before): not understood",run(file(plain+base+field(1,ours)+field(1,tick)),out)==kNotUnderstood);
    check("empty: not understood",run("",out)==kNotUnderstood);
    check("cut short: not understood",run(in.substr(0,in.size()-3),out)==kNotUnderstood);
    check("something after the rules: not understood",run(in+num(2,1),out)==kNotUnderstood);
    check("not a protobuf: not understood",run(std::string("\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff",12),out)==kNotUnderstood);
    {   // a base rule whose widget has no name
        const std::string odd=field(1,"")+field(3,field(2,"defaultList")+field(5,field(5,sizes)))+field(4,"list")+field(8,"HeaderAndDetail");
        check("a base rule without a widget name: not understood",run(file(plain+field(1,odd)),out)==kNotUnderstood);
    }
    if(argc>1){
        std::string real,expected;
        if(!readFile(argv[1],real)){printf("cannot read %s\n",argv[1]);return 2;}
        check("the car's file: patched",run(real,out)==kPatched);
        check("the car's file: our page is see-through",hasSeeThrough((const unsigned char*)out.data(),out.size())&&!hasSeeThrough((const unsigned char*)real.data(),real.size()));
        // rule by rule: ours come after the base rule, one of the car's is changed (our page's), the others are its bytes
        const unsigned char *a=(const unsigned char*)real.data(),*b=(const unsigned char*)out.data();
        Field ta,tb,ra,rb;
        if(next(a,a+real.size(),ta)&&next(b,b+out.size(),tb)){
            int added=0,changed=0;bool pageOnly=true,ok=true;
            const unsigned char *pa=ta.data,*pb=tb.data;
            while(ok&&pb<tb.data+tb.len){
                ok=next(pb,tb.data+tb.len,rb);
                if(listRule(rb.data,rb.len,kBoxedHint,&ok)||listRule(rb.data,rb.len,kTickHint,&ok)||listRule(rb.data,rb.len,kChoiceHint,&ok)){++added;continue;}
                ok=ok&&pa<ta.data+ta.len&&next(pa,ta.data+ta.len,ra);
                if(ok&&(ra.rawLen!=rb.rawLen||memcmp(ra.raw,rb.raw,ra.rawLen))){++changed;pageOnly=pageOnly&&ruleFor("terminalUI",rb.data,rb.len,"",&ok);}
            }
            check("the car's file: three rules more, only our page's changed",ok&&pa==ta.data+ta.len&&added==3&&changed==1&&pageOnly);
        }else check("the car's file: one message",false);
        check("the car's file: patched again is already there",run(out,again)==kAlready);
        if(argc>2){
            if(!readFile(argv[2],expected)){printf("cannot read %s\n",argv[2]);return 2;}
            check("the car's file: the bytes of the rules seen to work (emulator 2026-12-22)",out==expected);
        }
    }
    printf("%d checks, %d failed\n",g_n,g_fail);
    return g_fail!=0;
}
