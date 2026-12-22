// K-FW11 radio: BK4829 3-wire bitbang bus, retune, TX sequencing.
#include "radio.h"
#include "hal.h"

static const unsigned short bkinit[][2]={
{0x37,0x9d1f},{0x36,0x22},{0x10,0x318},{0x11,0x33a},{0x12,0x3db},{0x13,0x3df},{0x14,0x210},
{0x49,0x2ab2},{0x7b,0x73dc},{0x7d,0xe920},{0x48,0x33a8},{0x40,0x3516},
{9,0x6f},{9,0x106b},{9,0x2067},{9,0x3062},{9,0x4050},{9,0x5047},{9,0x603a},{9,0x702c},{9,0x8041},
{9,0x9037},{9,0xa025},{9,0xb017},{9,0xc0e4},{9,0xd0cb},{9,0xe0b5},{9,0xf09f},
{0x1c,0x7c0},{0x1d,0xe555},{0x1e,0x4c58},{0x1f,0xc65a},{0x3e,0x94c6},{0x73,0x4691},{0x77,0x88ef},
{0x19,0x1041},{0x28,0xb40},{0x29,0xaa00},{0x2a,0x6600},{0x2c,0x1822},{0x2f,0x9890},{0x53,0x2028},
{0x7e,0x303e},{0x46,0x600a},{0x4a,0x5430},{7,0x61ce},{0x33,0x8006},{0x3f,0}
};
#define BKINIT_N (sizeof(bkinit)/4)

// ---- BK4829 3-wire bitbang ----
#define BCLK(v) GPIO_BB(0xb,5)=(v)
#define BDAT(v) GPIO_BB(0xb,4)=(v)
#define BCS0(v) GPIO_BB(1,10)=(v)
static void bkdelay(void){ kdelay(6000); }
static void bk_shift8(unsigned char v){
    BCLK(0);
    for(int i=0;i<8;i++){
        BDAT((v>>7)&1);
        bkdelay();
        BCLK(1);
        bkdelay();
        BCLK(0);
        v=(v&0x7f)<<1;
    }
}
void bk_write(int bank,unsigned char reg,unsigned short val){
    BCLK(0);   // keypad scan leaves BK CLK high -> idle it low BEFORE cs
    if(bank) GPIO_BB(1,11)=0; else BCS0(0);
    bk_shift8(reg);
    bkdelay();
    bk_shift8(val>>8);
    bk_shift8(val&0xff);
    bkdelay();
    if(bank) GPIO_BB(1,11)=1; else BCS0(1);
    bkdelay();
}
unsigned short bk_read(int bank,unsigned char reg){
    unsigned short v=0;
    BCLK(0);   // idle BK CLK low before cs (keypad may leave it high)
    if(bank) GPIO_BB(1,11)=0; else BCS0(0);
    bk_shift8(reg|0x80);
    // pin4 to input
    GPIO_BB(0xd,4)=0;   // OE off
    GPIO_BB(0xc,4)=1;   // IE on
    bkdelay();
    for(int i=0;i<16;i++){
        BCLK(1);
        for(volatile int d=0;d<200;d++);
        v=(v<<1)|((GPIOW(10)>>4)&1);
        BCLK(0);
        bkdelay();
    }
    // pin4 back to output
    GPIO_BB(0xc,4)=0;
    GPIO_BB(0xd,4)=1;
    if(bank) GPIO_BB(1,11)=1; else BCS0(1);
    bkdelay();
    return v;
}
// ---- TX path (sequence from kern bk4829.rs) ----
static volatile unsigned short * const saved_af48=(volatile unsigned short*)0x20000100u;
void tx_enter(int b){
    *saved_af48=bk_readf(b,0x48);
    bk_writefb(b,0x48,0xb000);          // volume 0
    unsigned short g=bk_readf(b,0x33);
    bk_writefb(b,0x33,(g&~0x60u)|0x20u); // PA on, RX sw off
    bk_writefb(b,0x37,0x9d1f);           // POWER_CTRL_TX (2.4V LDO)
    for(int s=1;s<=3;s++){            // PA ramp 3-step
        kdelay(96000);
        bk_writefb(b,0x36,((0x20u*s/3)<<8)|0x88u);
    }
    bk_writefb(b,0x30,0);
    bk_writefb(b,0x30,0xc1fe);           // SYS_POWER_TX
    bk_writefb(b,0x50,0x3b18);           // TX_MUTE unmute (mic path)
}
void tx_exit(int b){
    bk_writefb(b,0x50,0xbb18);           // TX_MUTE mute
    unsigned short g=bk_readf(b,0x33);
    bk_writefb(b,0x33,(g&~0x60u)|0x40u); // RX sw on, PA off
    bk_writefb(b,0x37,0x9f1f);           // POWER_CTRL_RX (2.7V)
    bk_writefb(b,0x30,0);
    bk_writefb(b,0x30,0xbff1);           // SYS_POWER_RX
    bk_writefb(b,0x48,*saved_af48);       // restore AF level
}
// ---- fast BK bus (GPIOW word-writes; ~10x faster than bk_read bitband) ----
static void bk_fdelay(void){ kdelay(144); }  // was delay(6)@4MHz — keep ~1.5us/edge
static void bk_shift8f(unsigned char v){
    u32 base=GPIOW(0xb)&~0x30u;
    unsigned d=0;
    for(int i=0;i<8;i++){
        d=(v>>7)&1; v=(unsigned char)((v<<1)&0xffu);
        GPIOW(0xb)=base|(d<<4);
        bk_fdelay();
        GPIOW(0xb)=base|(d<<4)|(1u<<5);
        bk_fdelay();
    }
    GPIOW(0xb)=base|(d<<4);
}
static void bk_csf(int bank,int v){
    u32 b=GPIOW(1);
    unsigned m=1u<<(bank?11:10);
    if(v) b|=m; else b&=~m;
    GPIOW(1)=b;
}
void bk_writefb(int bank,unsigned char reg,unsigned short val){
    GPIOW(0xb)&=~0x30u;   // idle CLK+DATA low before cs asserts
    bk_fdelay();
    bk_csf(bank,0); bk_fdelay();
    bk_shift8f(reg); bk_fdelay();
    bk_shift8f(val>>8); bk_shift8f(val&0xff); bk_fdelay();
    bk_csf(bank,1); bk_fdelay();
}
unsigned short bk_readf(int bank,unsigned char reg){
    unsigned short v=0;
    GPIOW(0xb)&=~0x30u;   // idle CLK+DATA low before cs asserts
    bk_fdelay();
    bk_csf(bank,0); bk_fdelay();
    bk_shift8f(reg|0x80); bk_fdelay();
    GPIO_BB(0xd,4)=0; GPIO_BB(0xc,4)=1;
    for(int i=0;i<16;i++){
        u32 base=GPIOW(0xb)&~0x30u;
        GPIOW(0xb)=base|(1u<<5);
        kdelay(1920);   // was delay(80)@4MHz
        v=(v<<1)|((GPIOW(10)>>4)&1);
        GPIOW(0xb)=base;
        kdelay(480);    // was delay(20)@4MHz
    }
    GPIO_BB(0xc,4)=0; GPIO_BB(0xd,4)=1;
    bk_csf(bank,1);
    return v;
}
void retune(int b,unsigned long fq){
    // chain OFF first (avoid PLL surge brownout), then freq, then chain ON
    // fast GPIOW bus: ~10x quicker than bitband bk_write — matters because
    // retune blocks the whole UI loop (~28ms -> ~3ms per call)
    bk_writefb(b,0x30,0);
    kdelay(480000);
    bk_writefb(b,0x38,fq&0xffffu);
    bk_writefb(b,0x39,fq>>16);
    kdelay(480000);
    bk_writefb(b,0x30,0xbff1);
}
// full stock chip init + tune sequence (was the boot loop body)
void radio_cfg_init(int b){
    bk_write(b,0,0x8000);
    kdelay(1200000);
    bk_write(b,0,0);
    kdelay(1200000);
    for(unsigned i=0;i<BKINIT_N;i++) bk_write(b,bkinit[i][0],bkinit[i][1]);
    // RF GPIO per chip (stock dump bk4829_regs.json): chip0=0x8006, chip1=0x8002
    // — the shared table writes 0x8006 to both; chip1 needs its own pattern
    // or its RF path never switches to TX (RX tolerant, TX dead)
    bk_write(b,0x33,b?0x8002u:0x8006u);
    // tune 146.520 MHz: lo then hi, then enable chain
    bk_write(b,0x38,14652000u&0xffffu);
    bk_write(b,0x39,14652000u>>16);
    bk_write(b,0x30,0);
    bk_write(b,0x30,0xbff1);
}
