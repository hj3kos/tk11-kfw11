// AP8048 clock init — replicated from stock FUN_0003e6f0 (XIP 0x3e6f0).
// Vendor driver.lib clk.o targets a different die (0x0241exxx regs absent
// on AP8048) — this is the correct sequence with bounded polls.
#include "hal.h"

#define LPWEN  (*(volatile u32*)0x40022000u)
#define BB_A   (*(volatile u32*)0x42440484u)   // bitband GPIO write (arg?1:0)
#define BB_B   (*(volatile u32*)0x42440300u)   // bitband GPIO write 1
#define BB_C   (*(volatile u32*)0x423e0280u)   // bitband GPIO write 1

static void lp_en(void){ if(LPWEN!=0xffu) LPWEN=0xffu; }
static void lp_dis(int x){ if(x) LPWEN=0; }

// arg: clock-source/mode select written to [0x4002201c] bits[4:0] (stock uses 0)
int stock_dpll(unsigned arg){
    lp_en();
    *(volatile u32*)0x4002003c = 8;
    *(volatile u32*)0x40020040 = 11;
    *(volatile u32*)0x40020020 &= ~1u;
    BB_A = arg?1u:0u;
    {
        volatile u32 d=*(volatile u32*)0x4002201c;
        d=(d&~0x1fu)|(arg&0x1fu);
        *(volatile u32*)0x4002201c=d;
    }
    { volatile u32 t=0; while(!(*(volatile u32*)0x40022010&8u) && ++t<0x100000u); }
    *(volatile u32*)0x40022018 = 1;
    {
        volatile u32 c=*(volatile u32*)0x40020020;
        c&=~(4u|2u|8u|16u); c|=1u;
        *(volatile u32*)0x40020020=c;
    }
    *(volatile u32*)0x40020038 |= 1u;
    { volatile u32 t=0; while(!*(volatile u32*)0x40020054 && ++t<0x100000u); }
    *(volatile u32*)0x4002002c = 0;
    BB_B = 1;
    BB_C = 1;
    lp_dis(1);
    return 1;
}

// Full stock power-on clock sequence (stock boot @0x8c88). All callees live
// in XIP flash beyond our image and survive: they read/write the real
// AP8048 clock, timer and SysTick registers.
typedef void (*vfn_t)(void);
typedef void (*afn_t)(unsigned);
typedef void (*vfn1_t)(unsigned);
typedef void (*vfn2_t)(unsigned,unsigned);
typedef void (*vfn4_t)(unsigned,unsigned,unsigned,unsigned);

unsigned g_clk_lock1, g_clk_st2, g_clk_freq;
unsigned g_clk_r1c, g_clk_f08, g_clk_f0c, g_clk_f14;

// Boost tail replicated from stock 0x8e06(1): after the DPLL switch, re-clock
// the XIP flash and module dividers — without this the CPU runs fast but every
// instruction fetch is stretched (the 76s-boot symptom). All callees survive
// in flash (VMA>=0x3dxxx) and none call the dead stock delay @0x8200.
// bounded port of stock 0x3e2c8+0x42960: flash controller wait-state reconfig.
// stock polls [0x40005000] bit7 forever — hangs in our context (module clock
// state differs); bounded poll degrades safely.
static void flash_ws(unsigned arg){
    volatile u32 *fc=(volatile u32*)0x40005000u;
    u32 v=*fc; v=(v&~0x7cu)|(arg<<2); *fc=v;   // bfi arg -> bits[6:2]
    v=*fc; v&=~2u; v+=2u; *fc=v;
    volatile u32 t=0; while((*fc>>7)&1u){ if(++t>0x400000u) break; }
}
static void flash_reconfig(void){
    *(volatile u32*)0x420a0114u=0;
    volatile u32 *fc=(volatile u32*)0x40005000u;
    u32 v=*fc; v&=~0x200u; *fc=v; v&=~1u; *fc=v;
    flash_ws(0); flash_ws(1);
    v=*fc; v&=~0x200u; v+=0x200u; *fc=v; v&=~1u; v+=1u; *fc=v;
    *(volatile u32*)0x420a0114u=1;
}

// Port of stock 0x3dd14(0x9600,8,0,1): flash SPI memory-mapped controller
// re-clock for high sysclk. 0x41798() replaced by known 96MHz.
static void flash_spi_reclock(void){
    volatile u32 *fc=(volatile u32*)0x40015000u;
    volatile u32 *dv=(volatile u32*)0x40015004u;
    volatile u32 *sp=(volatile u32*)0x422a0000u;
    u32 p1=0x9600, p2=8, p3=0, p4=1, sys=96000000u;
    *fc = (*fc & ~3u) | ((p2-5u)&3u);
    sp[2]=1; sp[2]=0;                 // param3==0 branch
    sp[4]=p4-1;
    sp[5]=1;
    u32 q=sys/(p1<<3);
    *dv = (*dv & 0xffff0000u) | ((q-1u)&0xffffu);
    u32 frac=((sys - p1*8*(sys/(p1*8)))*8)/(p1<<3) & 7u;
    *dv = (*dv & 0xfff8ffffu) | (frac<<16);
    *(volatile u32*)0xe000e100u=0x10;
    *(volatile u32*)0x422a0284u=0;
    *(volatile u32*)0x422a0684u=0;
    *(volatile u32*)0x422a028cu=0;
    *(volatile u32*)0x422a0280u=1;
    *(volatile u32*)0x422a0680u=1;
}

void stock_boost(void){
    // Stock boot clock sequence (stock @0x8c88): DPLL + flash reconfig.
    // All stock-function calls MUST use Thumb pointers (addr|1) — even
    // addresses fault (blx -> ARM state, nonexistent on Cortex-M3).
    GPIO_BB(3,12)=0; delay(500000);
#define STK1(a) ((void(*)(unsigned))((a)|1u))
#define STK2(a) ((void(*)(unsigned,unsigned))((a)|1u))
#define STK4(a) ((void(*)(unsigned,unsigned,unsigned,unsigned))((a)|1u))
    stock_dpll(0);
    flash_reconfig();
    flash_spi_reclock();               // flash SPI divider (ported 0x3dd14)
    // stock 0x3da2c cases 5,0xb,8 -> flash-ctrl flag writes (ported)
    *(volatile u32*)0x422a0400u=1;
    *(volatile u32*)0x422a0288u=1;
    *(volatile u32*)0x422a0290u=1;
    *(volatile u32*)0x422a0284u=1;
    *(volatile u32*)0x422a028cu=1;
    *(volatile u32*)0x422a0680u=1;
    // GetSysClkFreq inlined (stock 0x3e4d4 helpers hang in our ctx).
    // stock_dpll set flag 0x423e0280=1; freq = 96/80MHz / ([0x4001f000]+1)
    {
        volatile u32 *dv=(volatile u32*)0x4001f000u;
        volatile u32 *dv2=(volatile u32*)0x4001f004u;
        volatile u32 *f28=(volatile u32*)0x423e0280u;
        volatile u32 *f2c=(volatile u32*)0x423e0284u;
        u32 base;
        if(*f28==0) base=48000000u;
        else if(*f2c==0) base=96000000u;
        else base=80000000u;
        g_clk_freq = (*dv2==0) ? base : base/(*dv+1u);
    }
    KDIV = (g_clk_freq>=1000000 && g_clk_freq<=400000000) ? g_clk_freq/4000000 : 24;
    if(KDIV<1)KDIV=1; if(KDIV>64)KDIV=64;
    CKFAST=1;
    GPIO_BB(3,12)=1;
#undef STK4
#undef STK2
#undef STK1
}
