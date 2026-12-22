// Support stubs for vendor driver.lib clock objects (research build only).
// NOT part of the public repo firmware — provides the OS/timing functions
// clk.o expects, implemented bare-metal.
typedef volatile unsigned int u32;

// DPLL/LP register block write-enable key (0x40022000)
int LpWriteEn(void){
    u32*p=(u32*)0x40022000u;
    if(*p==0xffu) return 0;
    *p=0xffu; return 1;
}
void LpWriteDis(int x){ if(x) *(u32*)0x40022000u=0; }

// crude microsecond busy-wait (calibrated ~4-96MHz; only used by paths we don't hit)
void __udelay(unsigned int usec){
    for(;usec;usec--){ volatile u32 n=40; while(n--) __asm__ volatile("nop"); }
}
void DelayMs(unsigned int ms){ for(;ms;ms--) __udelay(1000); }

// SysTick-based timeouts replaced by DWT cycle counter where needed;
// clk.o's ClkPorRcToDpll path does not call these.
unsigned int GetSysTick1MsCnt(void){ return 0; }
int IsTimeOut(void*t){ (void)t; return 1; }
void TimeOutSet(void*t,unsigned int ms){ (void)t;(void)ms; }

void *__aeabi_memcpy(void*d,const void*s,unsigned n){char*dd=d;const char*ss=s;while(n--)*dd++=*ss++;return d;}
