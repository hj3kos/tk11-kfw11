// K-FW11 HAL: register map, GPIO, SPI/LCD transport, delays, SARADC
#include "hal.h"

#define SPIM_TXD   (*(u32*)0x40011004u)
#define SPIM_SPCR  (*(u32*)0x4001101cu)

void delay(volatile u32 n){while(n--)__asm__ volatile("nop");}
void kdelay(volatile u32 n){ delay((n*KDIV+12)/24); }  // n = 96MHz-cycle units, any cpu_hz

// BUART debug TX (0x40015000): fix baud divisor for 96MHz sysclk -> 38400
void uart_baud_fix(void){ *(volatile u32*)0x40015004u = 0x00040137u; }
// BUART TX: byte -> +0x30, pace ~300us/byte for 38400 baud
static void uart_putc(char c){ *(volatile u32*)0x40015030u=(u32)(unsigned char)c; kdelay(28800); }
void dbg_putc(char c){ if(c=='\n') uart_putc('\r'); uart_putc(c); }
void dbg_puts(const char*s){ while(*s) dbg_putc(*s++); }
void dbg_hex(u32 v){ char b[9]; for(int i=7;i>=0;i--){int d=(v>>(i*4))&0xf;b[7-i]=d<10?'0'+d:'A'+d-10;} b[8]=0; dbg_puts(b); }

// software UART TX @38400 on candidate BUART-TX pins (bankA16,A25 ; bankB9,B28)
static const unsigned char swpins[4]={16,25,9,28};   // pin numbers; bank via index
static void swbit(int bank,int pin,int v){ GPIO_BB(bank?0xb:1,pin)=v; }
static void swdelay(void){ kdelay(620); }  // ~26us bit cell @38400
void sw_putc(char c){
    for(int i=0;i<10;i++){ int bit = i==0?0 : i==9?1 : ((c>>(i-1))&1);
        for(int p=0;p<4;p++){ int bank=(p>=2); swbit(bank,swpins[p],bit); }
        swdelay(); }
}
void sw_puts(const char*s){ while(*s) sw_putc(*s++); }

void dwt_init(void){ *(volatile u32*)0xE000EDFCu|=0x01000000u; *(volatile u32*)0xE0001000u|=1u; }
u32 cpu_cycles(void){ return *(volatile u32*)0xE0001004u; }
int time_due(u32*then,u32 delta){ u32 n=cpu_cycles(); if((int)(n-*then)>=(int)delta){*then=n;return 1;} return 0; }

// ---- SysTick 1ms timebase ----
// Own vector table lives at 0x8200 (.isr_vector); VTOR is set here because the
// stock bootloader jumps straight to boot_entry leaving VTOR=0x8000 (stock
// vectors whose handlers no longer exist).
volatile unsigned long g_ms;
void SysTick_Handler(void){ g_ms++; }
void systick_init(void){
    unsigned f=g_clk_freq?g_clk_freq:96000000u;
    *(volatile u32*)0xE000ED08u = 0x8200u;              // VTOR -> our vectors
    *(volatile u32*)0xE000E010u = 0u;                   // CTRL: disable first
    *(volatile u32*)0xE000E014u = (f/1000u)-1u;         // LOAD: 1ms tick
    *(volatile u32*)0xE000E018u = 0u;                   // VAL
    *(volatile u32*)0xE000E010u = 0x7u;                 // CTRL: ENABLE|CLKSOURCE|TICKINT
}
unsigned long ms_now(void){ return g_ms; }

// ~12.5us/byte — the SDK polls a status flag we can't use (its config block at
// 0x0220f000 is uninitialised in our bare-metal context -> bus fault). Fixed
// delay stays; SPI runs ~3MHz so a byte needs only ~3us — 4x margin kept.
static void spi_raw(unsigned char b){ SPIM_TXD=b; kdelay(1200); }
void lcd_cmd(unsigned char c){ LCD_A0(0); spi_raw(c); }
void lcd_data(unsigned char d){ LCD_A0(1); spi_raw(d); }

void lcd_hw_init(void){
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
    LCD_CS(0);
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
    LCD_CS(1);
}

// ---- SARADC: ctrl @0x40021000, ext @0x42420000 (SDK adc.o) ----
// async SARADC ch7: trigger once, poll done flag on later iters (non-blocking)
#define ADC_A ((volatile u32*)0x40021000u)
#define ADC_B ((volatile u32*)0x42420000u)
void adc_poll(u32*adv,int*st,unsigned*to){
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
u32 adc_read_sync(int ch){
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
