// K-FW11 — custom TK11 firmware: dual VFO, TX (PTT-A/B via SARADC), squelch, safe one-hot keypad scan
typedef volatile unsigned int u32;
#define SPIM_TXD   (*(u32*)0x40011004u)
#define SPIM_SPCR  (*(u32*)0x4001101cu)
#define GPIO_BB(w,p) (*(u32*)(0x42000000u + (0x2000u + (w)*4u)*32u + (p)*4u))
#define GPIOW(w) (*(u32*)(0x40002000u + (w)*4u))
#define CFG2SEL    (*(u32*)0x400020b4u)
#define CFG2SEL_B0 (*(u32*)0x42041680u)
#define A0(v) GPIO_BB(0xb,2)=(v)
#define CS(v) GPIO_BB(0xb,3)=(v)
#include "font5x7.h"
#include "font3x5.h"
#include "bkcfg.h"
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

static void delay(volatile u32 n){while(n--)__asm__ volatile("nop");}
#define CKFAST (*(volatile int*)0x20000204)   // 1 = DPLL 96MHz active
// timing-critical delay: arg calibrated for 96MHz; /24 when on POR RC 4MHz
static void kdelay(volatile u32 n){ delay(CKFAST?n:(n+23)/24); }
static void spi_raw(unsigned char b){ SPIM_TXD=b; delay(300); }
static void lcd_cmd(unsigned char c){ A0(0); spi_raw(c); }
static void lcd_data(unsigned char d){ A0(1); spi_raw(d); }
static void lcd_hw_init(void){
    *(u32*)0x4001f008u |= 0xfffu;
    *(u32*)0x4001f00cu |= 0x1fu;
    *(u32*)0x4001f010u |= 0x3f7d7u;
    *(u32*)0x422203a8u = 0;
    SPIM_SPCR = SPIM_SPCR & ~0xc0u;
    *(u32*)0x42220390u = 1;
    *(u32*)0x42220394u = 1;
    SPIM_SPCR = (SPIM_SPCR & ~0xfu) | 3u;
    *(u32*)0x422203a8u = 1;
    CFG2SEL_B0 = 1;
    CFG2SEL = (CFG2SEL & ~(3u<<1)) | (1u<<1);
    GPIOW(3)|=0x1c00u;
    GPIOW(13)|=0x37cu;
    GPIOW(13)&=~((1u<<20)|(1u<<21)|(1u<<22)|(1u<<24)|(1u<<26));  // rows as inputs
    // ==== FUN_0000949c verbatim: column-pin config (masks 0x4000036c/0x4000037c) ====
    GPIOW(0x10)|=0x4000036cu;
    GPIOW(0x11)&=~0x4000037cu;
    GPIOW(0xd)|=0x4000037cu;
    GPIOW(0xc)&=~0x4000037cu;
    GPIOW(0xe)|=0x10u;
    *(u32*)0x42041740u=0;          // FUN_00041c68(0xff)
    // stock row-pin config verbatim (FUN_0000949c): pull/up-ctrl words
    GPIOW(0xc)|=0x4f00000u;
    GPIOW(0x10)&=~0x4f00000u;
    GPIOW(0x11)&=~0x4f00000u;
    GPIOW(0xd)&=~0x4f00000u;
    GPIOW(0xe)|=0x4700000u;
    GPIOW(0x1a)|=0x7800u;
    GPIOW(0x1b)&=~0x7800u;
    GPIOW(0x17)|=0x7800u;
    GPIOW(0x16)&=~0x7800u;
    GPIO_BB(0x15,14)=0; GPIO_BB(0x15,12)=0;
    CS(0);
    delay(100000);
    const unsigned char seq[]={0xe2,0xa2,0xc0,0xa1,0xa6,0xa4,0x24,0x81,0x1f,0x2b};
    for(unsigned i=0;i<sizeof seq;i++) lcd_cmd(seq[i]);
    delay(100000);
    lcd_cmd(0x2e); delay(100000);
    lcd_cmd(0x2f); delay(100000);
    lcd_cmd(0x40);
    lcd_cmd(0xaf);
    for(int page=0;page<8;page++){
        lcd_cmd(0xB0|page); lcd_cmd(0x10); lcd_cmd(0x00);
        for(int col=0;col<128;col++) lcd_data(0);
    }
    CS(1);
}
// ---- framebuffer UI: 128x64 column-major (bit r of byte = row r, bit0=top) ----
typedef unsigned char fbuf[1024];
static void fb_px(fbuf fb,int x,int y){
    if((unsigned)x<128u&&(unsigned)y<64u) fb[(x<<3)+(y>>3)]|=(unsigned char)(1u<<(y&7));
}
static void fb_char(fbuf fb,int x,int y,int c,const unsigned char*g,int w,int h){
    if(c<0x20||c>0x7e)c='?';
    const unsigned char*gl=g+(c-0x20)*w;
    for(int cx=0;cx<w;cx++){ unsigned char b=gl[cx];
        for(int r=0;r<h;r++) if(b&(1u<<r)) fb_px(fb,x+cx,y+r);
    }
}
static void fb_text(fbuf fb,int x,int y,const char*s,const unsigned char*g,int w,int h){
    for(;*s;s++){ fb_char(fb,x,y,*s,g,w,h); x+=w+1; }
}
static void t57(fbuf fb,int x,int y,const char*s){ fb_text(fb,x,y,s,(const unsigned char*)f57,5,7); }
static void t35(fbuf fb,int x,int y,const char*s){ fb_text(fb,x,y,s,(const unsigned char*)f35,3,5); }
static void fb_rect(fbuf fb,int x,int y,int w,int h){   // outline only
    for(int i=0;i<w;i++){ fb_px(fb,x+i,y); fb_px(fb,x+i,y+h-1); }
    for(int i=0;i<h;i++){ fb_px(fb,x,y+i); fb_px(fb,x+w-1,y+i); }
}
static void fb_fill(fbuf fb,int x,int y,int w,int h){
    for(int j=0;j<h;j++) for(int i=0;i<w;i++) fb_px(fb,x+i,y+j);
}
static void fb_arrow(fbuf fb,int x,int y){   // right-pointing triangle, active-VFO marker
    static const char a[7][6]={"#....","##...","###..","####.","###..","##...","#...."};
    for(int r=0;r<7;r++) for(int c=0;c<5;c++) if(a[r][c]=='#') fb_px(fb,x+c,y+r);
}
static void fb_batt(fbuf fb,int x,int y,int lv){  // 12x6 body + tip, lv 0-3
    fb_rect(fb,x,y,11,6);
    fb_fill(fb,x+11,y+2,2,2);                    // terminal
    int fw=(lv==3)?8:(lv==2)?5:(lv==1)?3:1;      // interior fill width
    fb_fill(fb,x+1,y+1,fw,4);
    if(lv==0){ fb_px(fb,x+5,y+2);fb_px(fb,x+5,y+3); }  // low-batt mark
}
static void fb_tone(fbuf fb,int x,int y){   // small bell icon 5x5
    static const char t[5][6]={"..#..",".###.","#.#.#","#...#",".###."};
    for(int r=0;r<5;r++) for(int c=0;c<5;c++) if(t[r][c]=='#') fb_px(fb,x+c,y+r);
}
static void fmt_freq(unsigned long f,char*out){   // fq unit = 10Hz -> "146.5225"
    unsigned m=f/100000ul, r=(f/10ul)%10000ul;
    int i=0;
    if(m>=100){ out[i++]='0'+(m/100)%10; }
    if(m>=10 || m>=100){ out[i++]='0'+(m/10)%10; }
    out[i++]='0'+m%10;
    out[i++]='.';
    out[i++]='0'+(r/1000)%10; out[i++]='0'+(r/100)%10; out[i++]='0'+(r/10)%10; out[i++]='0'+r%10;
    while(i<8) out[i++]=' ';
    out[i]=0;
}
// full-screen render: status bar, separator, VFO-A, blank, VFO-B (2px bottom margin)
static void ui_draw(fbuf fb,int vfo,unsigned long fqA,unsigned long fqB,
                    int battlv,int siglv,int tx){
    (void)siglv;   // reserved: signal bars in status bar later
    for(int i=0;i<1024;i++) fb[i]=0;
    // ---- status bar (rows 0-6); row 7 left blank as separator ----
    t57(fb,4,0,"DW");
    const char*pc = battlv==3?"100%":battlv==2?"66%":battlv==1?"33%":"0%";
    t57(fb,86,0,pc);
    fb_batt(fb,112,0,battlv);
    // ---- VFO blocks: 22px each ----
    for(int v=0;v<2;v++){
        int y0=v?40:8;
        int act=(v==0)==(vfo==0);
        // upper: arrow (active only) + VFO label
        if(act) fb_arrow(fb,4,y0);
        t57(fb,12,y0,"VFO");
        // middle: frequency (channel number goes here later)
        char fq[12]; fmt_freq(v?fqB:fqA,fq);
        t57(fb,4,y0+8,fq);
        // lower: mode + tone icon + power + W/N  (f35, 5px)
        t35(fb,4,y0+16,"FM");
        fb_tone(fb,14,y0+16);
        t35(fb,22,y0+16,"L");
        t35(fb,28,y0+16,"W");
        if((v==0)==(vfo==0) && tx) t35(fb,114,y0+16,"TX");
    }
}
// menu placeholder: paged items — one per screen, big icon + label below,
// left/right arrows flip pages, EXIT returns to VFO
static const char* const mitems[5]={"VOL","SQL","CTCSS","SCAN","BAND"};
static void t57c(fbuf fb,int cx,int y,const char*s){   // centered f57 text
    int w=0; for(const char*p=s;*p;p++) w+=6;
    t57(fb,cx-w/2,y,s);
}
static void fb_icon2(fbuf fb,int x,int y){   // 14x12 ring scaled 2x -> 28x24
    static const char g[12][15]={
        "....######....",
        "..##......##..",
        ".##...##...##.",
        ".##..####..##.",
        ".##..####..##.",
        ".##...##...##.",
        ".##...##...##.",
        "..##......##..",
        "....######....",
        "..............",
        "..............",
        ".............."};
    for(int r=0;r<12;r++) for(int c=0;c<14;c++)
        if(g[r][c]=='#') fb_fill(fb,x+c*2,y+r*2,2,2);
}
static void menu_draw(fbuf fb,int sel){
    for(int i=0;i<1024;i++) fb[i]=0;
    fb_icon2(fb,50,12);
    t57c(fb,64,44,mitems[sel]);
    // page indicator "n/5" + dots
    char pg[8]; int n=sel+1;
    pg[0]='0'+(n/10)%10; pg[1]='0'+n%10; pg[2]='/'; pg[3]='5'; pg[4]=0;
    t35(fb,118,2,pg);
    for(int i=0;i<5;i++) fb_fill(fb,44+i*8,58,i==sel?3:2,2);
    t35(fb,4,2,"EXIT=BACK");
}
static void fb_flush(const fbuf fb){
    CS(0);
    for(int p=0;p<8;p++){
        lcd_cmd(0xB0|p); lcd_cmd(0x10); lcd_cmd(0x00);
        for(int x=0;x<128;x++) lcd_data(fb[(x<<3)+p]);
    }
    CS(1);
}
static void hex8(u32 v,char*out){
    const char*h="0123456789ABCDEF";
    for(int i=0;i<8;i++) out[i]=h[(v>>(28-i*4))&0xf];
    out[8]=0;
}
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
static void bk_write(int bank,unsigned char reg,unsigned short val){
    if(bank) GPIO_BB(1,11)=0; else BCS0(0);
    bk_shift8(reg);
    bkdelay();
    bk_shift8(val>>8);
    bk_shift8(val&0xff);
    bkdelay();
    if(bank) GPIO_BB(1,11)=1; else BCS0(1);
    bkdelay();
}
static unsigned short bk_read(int bank,unsigned char reg){
    unsigned short v=0;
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
// scan one full matrix cycle; returns row bitmask hit + col, via pointers
static const int rowbits[5]={20,21,22,24,26};
static int scan(int*rowout,int*colout){
    int found=0;
    for(int ci=0;ci<6;ci++){
        int pin=4+ci;
        GPIOW(11) |= 0x3f0u;            // all strobes high
        GPIOW(11) &= ~(1u<<pin);        // one low
        kdelay(36000);
        u32 in=GPIOW(10);
        for(int ri=0;ri<5;ri++){
            if(!(in&(1u<<rowbits[ri]))){ *rowout=ri; *colout=ci; found=1; }
        }
    }
    GPIOW(11) &= ~0x3f0u;               // idle: all low (consistent w/ passive detect)
    return found;
}
static void retune(int b,unsigned long fq){
    // chain OFF first (avoid PLL surge brownout), then freq, then chain ON
    bk_write(b,0x30,0);
    kdelay(480000);
    bk_write(b,0x38,fq&0xffffu);
    bk_write(b,0x39,fq>>16);
    kdelay(480000);
    bk_write(b,0x30,0xbff1);
}
// ---- TX path (sequence from kern bk4829.rs) ----
static volatile unsigned short * const saved_af48=(volatile unsigned short*)0x20000100u;
static void tx_enter(int b){
    *saved_af48=bk_read(b,0x48);
    bk_write(b,0x48,0xb000);          // volume 0
    unsigned short g=bk_read(b,0x33);
    bk_write(b,0x33,(g&~0x60u)|0x20u); // PA on, RX sw off
    bk_write(b,0x37,0x9d1f);           // POWER_CTRL_TX (2.4V LDO)
    for(int s=1;s<=3;s++){            // PA ramp 3-step
        kdelay(96000);
        bk_write(b,0x36,((0x20u*s/3)<<8)|0x88u);
    }
    bk_write(b,0x30,0);
    bk_write(b,0x30,0xc1fe);           // SYS_POWER_TX
    bk_write(b,0x50,0x3b18);           // TX_MUTE unmute (mic path)
}
static void tx_exit(int b){
    bk_write(b,0x50,0xbb18);           // TX_MUTE mute
    unsigned short g=bk_read(b,0x33);
    bk_write(b,0x33,(g&~0x60u)|0x40u); // RX sw on, PA off
    bk_write(b,0x37,0x9f1f);           // POWER_CTRL_RX (2.7V)
    bk_write(b,0x30,0);
    bk_write(b,0x30,0xbff1);           // SYS_POWER_RX
    bk_write(b,0x48,*saved_af48);       // restore AF level
}
// verbatim port of stock FUN_00009776 keypad scan
// columns: word11 pins 9,8,6,5,4 (pin7 NOT used); rows: word10 bits 20,21,22,26 (active low)
static const int colpins[5]={4,5,6,8,9};
// scan ONLY current column; returns keycode or 0xff
static int stock_scan(int curcol){
    int k=0xff;
    // park ALL columns high first (idle), then strobe only curcol low
    GPIO_BB(0xb,9)=1; GPIO_BB(0xb,8)=1; GPIO_BB(0xb,6)=1; GPIO_BB(0xb,5)=1; GPIO_BB(0xb,4)=1;
    kdelay(19000);   // ~200us matrix settle
    GPIO_BB(0xb,colpins[curcol])=0;
    kdelay(19000);
    u32 in=GPIOW(10);
    // map (column, rowbit) -> keycode using stock decision-tree codes
    // rows: bit20->row0, bit21->row1, bit22->row2, bit26->row3
    int row=-1;
    if(!(in&(1u<<20))) row=0;
    else if(!(in&(1u<<21))) row=1;
    else if(!(in&(1u<<22))) row=2;
    else if(!(in&(1u<<26))) row=3;
    if(row>=0){
        // stock keycodes by column order in original tree: B9,B8,B6,B5,B4
        // col index in colpins: 0=B4,1=B5,2=B6,3=B8,4=B9
        // original tree column order: [B9,B8,B6,B5,B4] -> keycode base tables
        static const unsigned char kc[5][4]={
            {0x11,1,4,7},   // B9 col (tree order idx0)
            {0x0c,2,5,8},   // B8 col (idx1)
            {0x0d,3,6,9},   // B6 col (idx2)
            {0x12,0x0e,0,0x0f}, // B5 col (idx3)
            {0x0b,10,0x10,0xff} // B4 col (idx4)
        };
        // find this column's tree index
        int ci=-1;
        int order[5]={4,3,2,1,0}; // colpins idx -> tree idx (B9=4,B8=3,B6=2,B5=1,B4=0)
        ci=order[curcol];
        k=kc[ci][row];
        if(k==0xff) k=0xfe;
    }
    GPIO_BB(0xb,colpins[curcol])=1;
    GPIO_BB(0xb,6)=0;   // stock leaves pin6 low
    return k;
}
// ---- SARADC: ctrl @0x40021000, ext @0x42420000 (SDK adc.o) ----
// async SARADC ch7: trigger once, poll done flag on later iters (non-blocking)
#define ADC_A ((volatile u32*)0x40021000u)
#define ADC_B ((volatile u32*)0x42420000u)
static void adc_poll(u32*adv,int*st,unsigned*to){
    if(*st==0){
        ADC_A[0]=(ADC_A[0]&~0x7fu)|1u;
        ADC_B[7]=1;
        ADC_B[32]=1; ADC_B[33]=0;
        ADC_A[1]=(ADC_A[1]&~0xf8u)|(7u<<3);
        ADC_B[66]=1;
        ADC_A[2]=(ADC_A[2]&~3u)|1u;
        ADC_B[67]=1;
        *st=1; *to=0;
    } else {
        if(ADC_B[108] || ++*to>4000){
            if(ADC_B[108]) *adv=ADC_A[3]&0xfffu;
            ADC_B[128]=1; ADC_B[32]=0;
            *st=0;
        }
    }
}
// blocking single conversion, any channel (use sparingly — stalls ~ms)
static u32 adc_read_sync(int ch){
    ADC_A[0]=(ADC_A[0]&~0x7fu)|1u;
    ADC_B[7]=1; ADC_B[32]=1; ADC_B[33]=0;
    ADC_A[1]=(ADC_A[1]&~0xf8u)|((u32)(ch&0xf)<<3);
    kdelay(192000);
    ADC_B[66]=1;
    ADC_A[2]=(ADC_A[2]&~3u)|1u;
    ADC_B[67]=1;
    { volatile u32 t=0; while(ADC_B[108]==0 && ++t<0x4000000u); }
    u32 v=ADC_A[3]&0xfffu;
    ADC_B[128]=1; ADC_B[32]=0;
    return v;
}
// vendor SDK clock driver (driver.lib clk.o) — weak so the public build
// links without it and simply stays at the POR clock
extern int ClkPorRcToDpll(unsigned char ClkSrc) __attribute__((weak));
void boot_entry(void){
    __asm__ volatile("cpsid i");
    CKFAST = ClkPorRcToDpll ? ClkPorRcToDpll(0) : 0;   // POR RC ~4MHz -> DPLL ~96MHz
    GPIO_BB(3,12)=1;
    GPIO_BB(1,12)=1;
    // replicate stock-live gpio output bits (torch-off candidates)
    GPIOW(23)|=0x7800u;
    GPIOW(26)|=0x7800u;
    // audio PA off initially (squelch closed)
    GPIO_BB(0x15,11)=0;   // audio PA off until squelch opens
    lcd_hw_init();
    // complete stock GPIO function-select config (FUN_0000949c parts we missed)
    GPIOW(0x10)|=0x4000036cu;
    GPIOW(0x11)&=~0x4000037cu;
    GPIOW(0xd)|=0x4000037cu;
    GPIOW(0xc)&=~0x4000037cu;
    GPIOW(6)|=0x1c00u;
    GPIOW(7)&=~0x1c00u;
    GPIOW(2)&=~0x1c00u;
    GPIOW(0xe)|=0x10u;
    GPIOW(0x1b)&=~0x7800u;
    GPIOW(0x16)&=~0x7800u;
    GPIOW(0x15)&=~0x5000u;
    GPIOW(13)|=0x30u;
    GPIOW(3)|=0xc00u;
    GPIO_BB(1,10)=1;
    GPIO_BB(1,11)=1;
    // B24 -> analog mode for ADC PTT keys (PU=0,PD=1 = AIN)
    GPIOW(0x10)&=~0x1000000u; GPIOW(0x11)|=0x1000000u;
    // full stock chip init + tune sequence on both chips
    for(int b=0;b<2;b++){
        bk_write(b,0,0x8000);
        kdelay(1200000);
        bk_write(b,0,0);
        kdelay(1200000);
        for(unsigned i=0;i<BKINIT_N;i++) bk_write(b,bkinit[i][0],bkinit[i][1]);
        // tune 146.520 MHz: lo then hi, then enable chain
        bk_write(b,0x38,14652000u&0xffffu);
        bk_write(b,0x39,14652000u>>16);
        bk_write(b,0x30,0);
        bk_write(b,0x30,0xbff1);
    }
    // AF gain max; AF output starts MUTED (squelch closed at boot)
    for(int b=0;b<2;b++){
        unsigned short r48=bk_read(b,0x48);
        r48=(r48&~0xfu)|0xfu;
        r48|=0x3f0u;
        bk_write(b,0x48,r48);
        unsigned short r47=bk_read(b,0x47);
        r47=r47&~0xf00u;           // bits11:8=0 => mute
        bk_write(b,0x47,r47);
    }
    // freq drawn in loop
    int divn=0;
    unsigned long fshown=0;
    int lastk=-1;
    unsigned pcount=0;
    int held=0; unsigned hc=0;
    int pend=0;   // deferred retune: apply BK writes only when no key held
    // divn already declared
    const char*h="0123456789ABCDEF";
    // keycode -> action: 0x0c=left,0x0d=right,0x12=exit; digits 0-9; 0x0e=*,0x0f=#,0x0b=V/M,0x0a=A/B,0x10=band,0x11=menu
    int curcol=0;
    unsigned long fqA=14652000ul, fqB=14652000ul;
    int vfo=0;   // 0=A(top) 1=B(bottom)
    unsigned char fb[1024];
    int stable=0, rep=0, miss=0, hold=0, sq=0, tx=0, pttn=0, pd=0, pl=-1;
    unsigned adcto=0; u32 adv=0; int adcst=0;
    unsigned rxcnt=0;
    unsigned long fqshownA=0,fqshownB=0; int vshown=-1, txshown=-1, battshown=-1, sigshown=-1;
    int menu=0, msel=0, menushown=-1, mselshown=-1;
    unsigned batpoll=0; u32 adv0=0; int battlv=0, siglv=0;
    unsigned blcnt=0; int blon=1;   // backlight inactivity timeout
    adv0=adc_read_sync(0);   // prime battery reading before loop
    ui_draw(fb,vfo,fqA,fqB,battlv,siglv,tx); fb_flush(fb);
    fqshownA=fqA; fqshownB=fqB; vshown=vfo; txshown=tx; battshown=battlv; sigshown=siglv;
    for(;;){
        int k=stock_scan(curcol);
        curcol=(curcol+1)%5;
        unsigned long *pfq=vfo?&fqB:&fqA;
        // debounce: key visible only on its column (1/5 scans); empty frames keep state
        if(k==0xff||k==0xfe){
            // release = >8 CONSECUTIVE empty frames (~2 col cycles; hold max gap is 4)
            if(lastk>=0 && ++miss>8){ lastk=-1; stable=0; rep=0; hold=0; }
        } else if(k==lastk){
            miss=0; stable++;
            if(stable==1){
                if(menu){
                    if(k==0x0d) msel=(msel+1)%5;
                    else if(k==0x0c) msel=(msel+4)%5;
                    else if(k==0x12||k==0x11) menu=0;
                } else {
                    if(k==0x0c){ if((*pfq)>3000000ul){(*pfq)-=250;pend=1;} }
                    else if(k==0x0d){ if((*pfq)<130000000ul){(*pfq)+=250;pend=1;} }
                    else if(k==0x0a){ vfo^=1; pend=1; }              // A/B switch VFO
                    else if(k==0x12){ fqA=fqB=14652000ul; pend=1; } // EXIT resets both
                    else if(k==0x11){ menu=1; msel=0; }              // MENU key enters menu
                }
            }
            // auto-repeat: after ~1.5s hold (96MHz: iter ~0.8ms), 4-step burst per iter
            if(k==0x0c||k==0x0d){
                if(hold>1800 && ++rep>0){ rep=0;
                    if(menu){ msel = (k==0x0d)?(msel+1)%5:(msel+4)%5; }
                    else {
                        for(int s=0;s<4;s++){   // 4 freq steps per iter while repeating
                            if(k==0x0c&&(*pfq)>3000000ul){(*pfq)-=250;pend=1;}
                            else if(k==0x0d&&(*pfq)<130000000ul){(*pfq)+=250;pend=1;}
                            else break;
                        }
                    }
                }
            }
        } else { lastk=k; stable=0; rep=0; miss=0; hold=0; }
        // hold = loop iterations while a key is held
        if(lastk>=0) hold++; else hold=0;
        // PTT-A/PTT-B via SARADC ch7 (B24 resistor divider) -> TX on chip0
        // poll ADC every 8th iter (~30-50ms) to keep loop fast
        adc_poll(&adv,&adcst,&adcto);
        {
            int p=0;
            if(adv<0x100u) p=2; else if(adv>=0x300u && adv<0x800u) p=1;
            if(p==pl) pd++; else {pl=p;pd=0;}
            if(p==pttn) pttn=p; else { pttn=p; }
            // PTT-A -> TX on VFO-A freq, PTT-B -> TX on VFO-B freq
            if(!tx && p && pd>=1){
                tx=1;
                unsigned long tf=(p==1?fqA:fqB);
                for(int b=0;b<2;b++) retune(b,tf);
                tx_enter(0); GPIO_BB(0x15,11)=0; sq=0;
                for(int b=0;b<2;b++){unsigned short r=bk_read(b,0x47);bk_write(b,0x47,r&~0xf00u);}
            }
            if(tx && !p && pd>=1){
                tx=0; tx_exit(0);
                unsigned long cf=vfo?fqB:fqA;
                for(int b=0;b<2;b++) retune(b,cf);
            }
        }
        // deferred retune when no key held (BK bus = B4/B5 = column pins!)
        // retune when keys free, or live while an arrow is held (BK bus=B4/B5, arrows=B8/B9)
        if(pend && !tx && (miss>8 || lastk==0x0c || lastk==0x0d)){
            unsigned long cf=vfo?fqB:fqA;
            for(int b=0;b<2;b++) retune(b,cf);
            pend=0;
        }
        // backlight: off after ~32s idle (key held / PTT / squelch-open = activity)
        {
            int blact = (lastk>=0) || tx || pttn || sq;
            if(blact){
                blcnt=0;
                if(!blon){ blon=1; GPIO_BB(1,12)=1; }
            } else if(blon && ++blcnt>2000u){
                blon=0; GPIO_BB(1,12)=0; blcnt=0;
            }
        }
        // unified UI refresh: redraw when screen or any visible state changes
        if(menu!=menushown || msel!=mselshown ||
           (!menu && (fqA!=fqshownA || fqB!=fqshownB || vfo!=vshown || tx!=txshown ||
                      battlv!=battshown || siglv!=sigshown))){
            if(menu) menu_draw(fb,msel);
            else     ui_draw(fb,vfo,fqA,fqB,battlv,siglv,tx);
            fb_flush(fb);
            fqshownA=fqA; fqshownB=fqB; vshown=vfo; txshown=tx;
            battshown=battlv; sigshown=siglv;
            menushown=menu; mselshown=msel;
        }
        // battery poll: sync ADC ch0 every ~512 iters when async engine idle
        if((++batpoll&0x1ff)==0 && adcst==0) adv0=adc_read_sync(0);
        {
            // battery buckets from LDOIN (rough, uncalibrated)
            battlv = adv0>0xc00?3 : adv0>0x900?2 : adv0>0x600?1 : 0;
        }
        // squelch: poll RSSI every ~16 iters, unmute/mute AF
        if((++rxcnt&0xf)==0){
            unsigned mx=0;
            for(int b=0;b<2;b++){
                unsigned v=bk_read(b,0x67)&0x1ff;
                if(v>mx)mx=v;
            }
            // signal bars: 0=none,1=weak,2=mid,3=strong (only meaningful when sq open)
            siglv = sq? (mx>150?3 : mx>110?2 : 1) : 0;
            if(!tx && !sq && mx>110){ sq=1;
                GPIO_BB(0x15,11)=1;   // PA on
                for(int b=0;b<2;b++){ unsigned short r=bk_read(b,0x47); bk_write(b,0x47,(r&~0xf00u)|0x100u); }
            }else if(!tx && sq && mx<90){ sq=0;
                GPIO_BB(0x15,11)=0;   // PA off = speaker muted
                for(int b=0;b<2;b++){ unsigned short r=bk_read(b,0x47); bk_write(b,0x47,r&~0xf00u); }
            }
        }
        delay(1200);
    }
}
