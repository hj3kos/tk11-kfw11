// K-FW11 main: boot, board init, cooperative event loop.
//   radio_fsk_service() — hard real-time FSK drain, FIRST every iteration
//   input_poll()        — one keypad matrix column + debounce -> event queue
//   app dispatch        — current app consumes key events
//   svc_radio()         — PTT/squelch/retune (BK bus; suspended while FSK listens)
//   svc_power()         — backlight + battery poll (always safe)
//   app on_tick/draw    — app housekeeping + render into shared framebuffer
//   display              — flush only when pending and no FSK frame in flight
#include "hal.h"
#include <stdint.h>
#include "fb.h"
#include "display.h"
#include "ui.h"
#include "input.h"
#include "radio.h"
#include "radio_fsk.h"
#include "state.h"
#include "apps.h"

int stock_dpll(unsigned arg);
void stock_boost(void);
extern unsigned g_clk_lock1, g_clk_st2, g_clk_freq;
extern unsigned g_clk_r1c, g_clk_f08, g_clk_f0c, g_clk_f14;
extern unsigned int __data_load, __data_start, __data_end, __bss_start, __bss_end;
static volatile unsigned ramtest_init=0x5a5a;   // .data test: must read 0x5a5a at runtime
static volatile unsigned ramtest_bss;           // .bss test: must read 0

// ---- shared transceiver state (state.h) ----
unsigned long g_fqA=14652000ul, g_fqB=14652000ul;
int g_vfo=0, g_pend=0, g_tx=0, g_sq=0, g_battlv=0, g_siglv=0;

// ---- service-private state ----
static const App *cur;
static int pttn=0, pd=0, pl=-1;
static unsigned adcto=0; static u32 adv=0; static int adcst=0;
static u32 adv0=0;
static int blon=1;
static u32 t_rssi=0, t_bat=0, t_bl=0, t_fl=0;

void app_switch_to(const App *a){
    if(cur && cur->exit) cur->exit();
    cur=a;
    if(cur->enter) cur->enter();
    display_request();
}

// BK-bus services: PTT->TX, deferred retune, squelch/RSSI.
// Entirely suspended while an app holds the FSK modem (bus = keypad pins).
static void svc_radio(void){
    if(radio_fsk_listening()) return;
    // PTT-A/PTT-B via SARADC ch7 (B24 resistor divider) -> TX
    adc_poll(&adv,&adcst,&adcto);
    {
        int p=0;
        if(adv<0x100u) p=2; else if(adv>=0x300u && adv<0x800u) p=1;
        if(p==pl) pd++; else {pl=p;pd=0;}
        pttn=p;
        if(!g_tx && p && pd>=1){
            g_tx=1;
            unsigned long tf=(p==1?g_fqA:g_fqB);
            for(int b=0;b<2;b++) retune(b,tf);
            tx_enter(0); GPIO_BB(0x15,11)=0; g_sq=0; g_siglv=0;
            for(int b=0;b<2;b++){unsigned short r=bk_readf(b,0x47);bk_writefb(b,0x47,r&~0xf00u);}
            display_request();
        }
        if(g_tx && !p && pd>=1){
            g_tx=0; tx_exit(0);
            unsigned long cf=g_vfo?g_fqB:g_fqA;
            for(int b=0;b<2;b++) retune(b,cf);
            display_request();
        }
    }
    // deferred retune when keys free, or live while an arrow is held
    // (BK bus = B4/B5 = column pins; arrows live on B8/B9)
    {
        int hk=input_held();
        if(g_pend && !g_tx && (hk<0 || hk==0x0c || hk==0x0d)){
            unsigned long cf=g_vfo?g_fqB:g_fqA;
            for(int b=0;b<2;b++) retune(b,cf);
            g_pend=0;
        }
    }
    // squelch: poll RSSI every ~200ms real time, unmute/mute AF
    if((int32_t)(ms_now()-t_rssi)>=200){ t_rssi=ms_now();
        unsigned mx=0;
        for(int b=0;b<2;b++){
            unsigned v=bk_readf(b,0x67)&0x1ff;
            if(v>mx)mx=v;
        }
        g_siglv = g_sq? (mx>150?3 : mx>110?2 : 1) : 0;
        if(!g_tx && !g_sq && mx>110){ g_sq=1;
            GPIO_BB(0x15,11)=1;   // PA on
            for(int b=0;b<2;b++){ unsigned short r=bk_readf(b,0x47); bk_writefb(b,0x47,(r&~0xf00u)|0x100u); }
        }else if(!g_tx && g_sq && mx<90){ g_sq=0;
            GPIO_BB(0x15,11)=0;   // PA off = speaker muted
            for(int b=0;b<2;b++){ unsigned short r=bk_readf(b,0x47); bk_writefb(b,0x47,r&~0xf00u); }
        }
    }
}

// always-safe services: backlight inactivity + battery poll
static void svc_power(void){
    // backlight: off after ~32s idle (key held / PTT / squelch-open = activity)
    {
        int blact = (input_held()>=0) || g_tx || pttn || g_sq;
        if(blact){
            t_bl=ms_now();
            if(!blon){ blon=1; GPIO_BB(1,12)=1; }
        } else if(blon && (int32_t)(ms_now()-t_bl)>=32000){
            blon=0; GPIO_BB(1,12)=0;
        }
    }
    // battery poll: sync ADC ch0 every ~1s when async engine idle.
    // NEVER while FSK listens: adc_read_sync can stall ~280ms on a hung
    // conversion -> RX FIFO (8 words ~106ms) overflows -> lost frame words
    if((int32_t)(ms_now()-t_bat)>=1000 && adcst==0 && !radio_fsk_listening()){
        t_bat=ms_now(); adv0=adc_read_sync(0);
    }
    {
        // battery buckets from LDOIN (rough, uncalibrated)
        int lv = adv0>0xc00?3 : adv0>0x900?2 : adv0>0x600?1 : 0;
        if(lv!=g_battlv){ g_battlv=lv; display_request(); }
    }
}

// ---- Cortex-M3 vector table @0x8200 (.isr_vector) ----
// The stock bootloader jumps straight to boot_entry leaving VTOR=0x8000 on the
// STOCK table (its handlers are gone). systick_init() repoints VTOR here so
// SysTick — and any future IRQ — lands on our handlers. Emitted in asm because
// function addresses are not integer constant expressions for a C initializer.
void isr_hang(void);
__asm__(
    ".section .isr_vector,\"a\"\n"
    ".word 0x2000F000\n"          // [0]  initial SP (unused: BL sets SP)
    ".word boot_entry+1\n"        // [1]  reset
    ".word isr_hang+1\n"          // [2]  NMI
    ".word isr_hang+1\n"          // [3]  HardFault
    ".word isr_hang+1\n"          // [4]  MemManage
    ".word isr_hang+1\n"          // [5]  BusFault
    ".word isr_hang+1\n"          // [6]  UsageFault
    ".word 0\n.word 0\n.word 0\n.word 0\n"   // [7..10] reserved
    ".word isr_hang+1\n"          // [11] SVC
    ".word isr_hang+1\n"          // [12] DebugMon
    ".word 0\n"                   // [13] reserved
    ".word isr_hang+1\n"          // [14] PendSV
    ".word SysTick_Handler+1\n"   // [15] SysTick -> g_ms++
    ".rept 48\n.word 0\n.endr\n"  // [16..63] IRQs (NVIC has none enabled)
    ".previous\n");

void isr_hang(void){ for(;;){} }

void boot_entry(void){
    __asm__ volatile("cpsid i");
    // startup: copy .data LMA(flash)->VMA(SRAM), zero .bss — runs before any static use
    {
        unsigned int *d=(unsigned int*)&__data_start, *s=(unsigned int*)&__data_load, *de=(unsigned int*)&__data_end;
        while(d<de) *d++=*s++;
        unsigned int *b=(unsigned int*)&__bss_start, *be=(unsigned int*)&__bss_end;
        while(b<be) *b++=0;
    }
    KDIV=1; CKFAST=0;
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
    for(int b=0;b<2;b++) radio_cfg_init(b);
    // AF gain max; AF output starts MUTED (squelch closed at boot)
    for(int b=0;b<2;b++){
        unsigned short r48=bk_readf(b,0x48);
        r48=(r48&~0xfu)|0xfu;
        r48|=0x3f0u;
        bk_writefb(b,0x48,r48);
        unsigned short r47=bk_readf(b,0x47);
        r47=r47&~0xf00u;           // bits11:8=0 => mute
        bk_writefb(b,0x47,r47);
    }
    fbuf fb;
    stock_boost();
    systick_init();   // 1ms timebase @ g_clk_freq (96MHz after boost)
    __asm__ volatile("cpsie i");   // boot_entry masked IRQs at entry; SysTick needs them
    adv0=adc_read_sync(0);   // prime battery reading before loop
    // runtime re-init of critical state (belt & suspenders vs .data copy)
    g_fqA=g_fqB=14652000ul; g_vfo=0; g_pend=0; g_tx=0; g_sq=0;
    cur=&app_vfo; if(cur->enter) cur->enter();
    display_request();
    for(;;){
        if(radio_fsk_listening()){
            for(int i=0;i<3;i++) radio_fsk_service();  // burst drain: FIFO never overflows
        } else radio_fsk_service();
        input_poll(ms_now());             // full matrix scan + ms debounce
        int ev;
        while((ev=input_event())>=0){ if(cur->on_key) cur->on_key(ev); }
        svc_radio();                      // PTT/squelch/retune (BK-gated)
        svc_power();                      // backlight + battery
        if(cur->on_tick) cur->on_tick();
        // display policy: redraw+flush only when pending, no FSK frame in
        // flight, and a min gap elapsed — the flush is diff-based now so it
        // is cheap, but the gap still coalesces bursts of key events
        if(display_pending() && !radio_fsk_rx_active() && (int32_t)(ms_now()-t_fl)>=30){
            if(cur->draw) cur->draw(fb);
            display_flush(fb);
            t_fl=ms_now();
        }
        ramtest_bss += (ramtest_init==0x5a5a)?0:1;   // .data+.bss writability test
        kdelay(28800);   // loop pacing ~1.2ms/iter at any clock (was delay(1200)@4MHz)
    }
}
