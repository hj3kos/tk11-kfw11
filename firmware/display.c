// K-FW11 display: sole owner of the LCD flush path.
// Shadow framebuffer + run-length diff: for each LCD page only the column
// ranges that actually changed are sent (column-addressable ST7565). A typical
// text update touches a fraction of the 128 columns, so a flush costs a few
// hundred bytes instead of the full 1024 — the main reason the UI feels instant.
#include "display.h"
#include "hal.h"

static int pend;
static unsigned char shadow[1024];   // same layout as fbuf: byte (x<<3)+p
static int shadow_ok=0;

#define MAX_RUNS 10

// collect changed-column runs in page p; returns count, or -1 if > MAX_RUNS
// (caller then sends the whole page — cheaper than many tiny runs)
static int page_runs(const fbuf fb,int p,int *ra,int *rb){
    int n=0, x=0;
    while(x<128){
        if(fb[(x<<3)+p]==shadow[(x<<3)+p]){ x++; continue; }
        int a=x;
        while(x<128 && fb[(x<<3)+p]!=shadow[(x<<3)+p]) x++;
        if(n>=MAX_RUNS) return -1;
        ra[n]=a; rb[n]=x-1; n++;
    }
    return n;
}
static void page_store(const fbuf fb,int p){
    for(int x=0;x<128;x++) shadow[(x<<3)+p]=fb[(x<<3)+p];
}
static void run_store(const fbuf fb,int p,int a,int b){
    for(int x=a;x<=b;x++) shadow[(x<<3)+p]=fb[(x<<3)+p];
}

void display_flush(const fbuf fb){
    static int ra[MAX_RUNS], rb[MAX_RUNS];
    LCD_CS(0);
    for(int p=0;p<8;p++){
        if(shadow_ok){
            int n=page_runs(fb,p,ra,rb);
            if(n==0) continue;                  // page identical -> skip entirely
            if(n>0){
                for(int r=0;r<n;r++){
                    lcd_cmd(0xB0|p);
                    lcd_cmd(0x10|((ra[r]>>4)&0x0f));
                    lcd_cmd(0x00|(ra[r]&0x0f));
                    LCD_A0(1);
                    for(int x=ra[r];x<=rb[r];x++) lcd_data(fb[(x<<3)+p]);
                    run_store(fb,p,ra[r],rb[r]);
                }
                continue;
            }
            // n<0: too many runs -> fall through, send whole page
        }
        lcd_cmd(0xB0|p); lcd_cmd(0x10); lcd_cmd(0x00);
        for(int x=0;x<128;x++) lcd_data(fb[(x<<3)+p]);
        page_store(fb,p);
    }
    LCD_CS(1);
    shadow_ok=1;
    pend=0;
}
void display_request(void){ pend=1; }
int  display_pending(void){ return pend; }
