// K-FW11 HAL: register map, GPIO, SPI/LCD transport, delays, SARADC
// Lowest layer: nothing here knows about VFOs, menus or apps.
#ifndef HAL_H
#define HAL_H

typedef volatile unsigned int u32;

#define GPIO_BB(w,p) (*(u32*)(0x42000000u + (0x2000u + (w)*4u)*32u + (p)*4u))
#define GPIOW(w) (*(u32*)(0x40002000u + (w)*4u))
#define CFG2SEL    (*(u32*)0x400020b4u)
#define CFG2SEL_B0 (*(u32*)0x42041680u)
#define CKFAST (*(volatile int*)0x20000204)   // 1 = DPLL 96MHz active
#define KDIV   (*(volatile unsigned*)0x20000208)  // cpu_hz/4MHz: 1@4M 12@48M 24@96M

// LCD pins (shared with nothing else; bus B pins 2/3)
#define LCD_A0(v) GPIO_BB(0xb,2)=(v)
#define LCD_CS(v) GPIO_BB(0xb,3)=(v)

void delay(volatile u32 n);
// timing-critical delay: arg calibrated for 96MHz; /24 when on POR RC 4MHz
void kdelay(volatile u32 n);

// BUART debug TX (0x40015000, bootloader leaves it @38400 8N1)
void dbg_putc(char c);
void dbg_puts(const char*s);
void dbg_hex(u32 v);
void uart_baud_fix(void);

// DWT cycle counter -> wall-clock timers (immune to CPU/loop speed)
extern unsigned g_clk_freq;
void dwt_init(void);
u32  cpu_cycles(void);
int  time_due(u32*then,u32 delta_cyc);
#define MS2CYC(ms) ((unsigned)((ms)*(g_clk_freq/1000u)))   // g_clk_freq is MHz-round

// SysTick 1ms timebase (vector table @0x8200, VTOR set in systick_init)
void systick_init(void);
unsigned long ms_now(void);
void sw_puts(const char*s);

void lcd_hw_init(void);
void lcd_cmd(unsigned char c);
void lcd_data(unsigned char d);

// SARADC: ctrl @0x40021000, ext @0x42420000 (SDK adc.o)
// async channel poll: call every iter, completes a few ms later
void adc_poll(u32*adv,int*st,unsigned*to);
// blocking single conversion, any channel (use sparingly — stalls ~ms)
u32 adc_read_sync(int ch);

#endif
