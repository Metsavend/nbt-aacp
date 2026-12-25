// SPDX-License-Identifier: GPL-3.0-only
// Host test for coding_row.hpp with the rows of 3D1407's table (block 0x3001):
//   g++ -Wall -Wextra -Isrc/idrive src/idrive/test_coding_row_host.cpp -o t && ./t
#include <stdio.h>
#include "coding_row.hpp"

static int fails;
static void check(const char* what,int got,int want){
    if(got!=want)++fails;
    printf("%s %s: %d\n",got==want?"ok  ":"FAIL",what,got);
}

int main(){
    unsigned char b[80]={0};
    //                    param  block  first last off mask val  id  name data len
    CodingRow none  ={0,1,0x3001,61,61,0,0x0f,0,0,1995,1,1,80,0};
    CodingRow noPdc ={0,1,0x3001, 3, 3,0,0x08,0,0,1663,1,1,80,0};
    CodingRow pdc   ={0,1,0x3001, 3, 3,0,0x08,1,0,1662,1,1,80,0};
    CodingRow eight ={0,1,0x3001,61,61,0,0x0f,8,0,2003,1,1,80,0};
    check("a row is BMW's 36 bytes",(int)sizeof(CodingRow),36);
    b[61]=0xf0;b[3]=0xf7;   // only the row's own bits count
    check("no camera coded",codingRow(none,b),1);
    check("no parking display coded",codingRow(noPdc,b),1);
    b[61]=0x08;b[3]=0x08;
    check("a camera without PDC",codingRow(none,b),0);
    check("... is that value",codingRow(eight,b),1);
    check("a parking display",codingRow(noPdc,b),0);
    check("... is on",codingRow(pdc,b),1);
    check("coding not read",codingRow(none,0),-1);
    none.len=61;
    check("a block too short for it",codingRow(none,b),-1);
    unsigned char zeros[1000]={0};
    none.len=1000;
    check("no coding from the car, iDrive's zeros",codingRow(none,zeros),-1);
    CodingRow stack ={0x9b3ffc8,0x7f3d2a0,0x1f0c,0,0,0,0x80,0x2c,0x0804,0x7f3d2e8,1,0x7f3d2c0,0x54,0x0805};
    check("the name's address on a stack",codingRow(stack,b),-1);
    return fails!=0;
}
