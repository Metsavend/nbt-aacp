// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// Host test of rules_patch.hpp:
//   g++ -Wall -Wextra -Isrc/idrive src/idrive/test_rules_patch_host.cpp -o /tmp/trp && /tmp/trp [RULES.pbg [EXPECTED.pbg]]
// A made-up rules file always; with RULES.pbg (a car's hmigen_generationrules.pbg, not in the repository) also that
// one: the result is the file with three rules more, every other byte as it was, and EXPECTED.pbg's bytes when given.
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
    const std::string in=file(plain+button+base+plain);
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
    check("the file plus our three rules after the base rule, the rest byte for byte",out==file(plain+button+base+field(1,ours)+field(1,tick)+field(1,choice)+plain));
    check("patched again (read back through the link): already there",run(out,again)==kAlready);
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
        // only the outer length changes and one rule comes in: the file's bytes before and after it are the car's
        const unsigned char* p=(const unsigned char*)real.data();
        Field top;
        const bool parsed=next(p,p+real.size(),top);
        check("the car's file: one message",parsed&&top.field==1&&top.wire==2);
        if(parsed&&out.size()>real.size()){
            const std::string body((const char*)top.data,top.len);
            const size_t added=out.size()-real.size();   // our rule; the outer length kept its size (checked below)
            const size_t headLen=real.size()-top.len, at=out.find(kBoxedHint);
            size_t same=0;
            while(same<body.size()&&out[headLen+same]==body[same])++same;
            check("the car's file: its rules before ours and after it unchanged",at!=std::string::npos&&same<at&&at<headLen+same+added&&
                  out.compare(headLen+same+added,std::string::npos,body,same,std::string::npos)==0);
            check("the car's file: three rules of fewer than 2000 bytes added",added>0&&added<2000);
        }else check("the car's file: grew",false);
        check("the car's file: patched again is already there",run(out,again)==kAlready);
        if(argc>2){
            if(!readFile(argv[2],expected)){printf("cannot read %s\n",argv[2]);return 2;}
            check("the car's file: the bytes of the rules seen to work (emulator 2026-12-22)",out==expected);
        }
    }
    printf("%d checks, %d failed\n",g_n,g_fail);
    return g_fail!=0;
}
