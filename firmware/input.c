// K-FW11 input: keypad matrix scan (all 5 columns per poll), debounced events.
// stock keycode map verbatim from FUN_00009776 decision tree; debounce emits
// press/release edges plus auto-repeat for the arrow keys.
#include "input.h"
#include "hal.h"

static const int colpins[5]={4,5,6,8,9};
static const unsigned char kc[5][4]={
    {0x11,1,4,7},        // B9 col (tree order idx0)
    {0x0c,2,5,8},        // B8 col (idx1)
    {0x0d,3,6,9},        // B6 col (idx2)
    {0x12,0x0e,0,0x0f},  // B5 col (idx3)
    {0x0b,10,0x10,0xff}  // B4 col (idx4)
};
static const int order[5]={4,3,2,1,0}; // colpins idx -> tree idx (B9=4,B8=3,B6=2,B5=1,B4=0)

// scan all columns; returns first keycode found or 0xff (0xfe = unmapped row)
static int scan_all(void){
    int found=0xff;
    for(int c=0;c<5;c++){
        // park ALL columns high, strobe only this one low
        GPIO_BB(0xb,9)=1; GPIO_BB(0xb,8)=1; GPIO_BB(0xb,6)=1; GPIO_BB(0xb,5)=1; GPIO_BB(0xb,4)=1;
        kdelay(19000);
        GPIO_BB(0xb,colpins[c])=0;
        kdelay(19000);
        u32 in=GPIOW(10);
        int row=-1;
        if(!(in&(1u<<20))) row=0;
        else if(!(in&(1u<<21))) row=1;
        else if(!(in&(1u<<22))) row=2;
        else if(!(in&(1u<<26))) row=3;
        if(row>=0){
            int k=kc[order[c]][row];
            found=(k==0xff)?0xfe:k;
            break;
        }
    }
    // restore stock end state: all cols high, B6 low
    GPIO_BB(0xb,9)=1; GPIO_BB(0xb,8)=1; GPIO_BB(0xb,6)=1; GPIO_BB(0xb,5)=1; GPIO_BB(0xb,4)=1;
    GPIO_BB(0xb,6)=0;
    return found;
}

// ---- ms debounce state machine (full-matrix scan each poll) ----
// raw key must be stable 20ms to become current; release after 40ms gone;
// arrows auto-repeat after 1.5s hold, every 160ms.
static int cur=-1, raw=-1, pressed=0;
static unsigned raw_t=0, seen_t=0, down_t=0, rep_t=0;
#define QN 8
static int q[QN], qh=0, qt=0;
static void push(int ev){ if(((qt-qh)&(QN-1))<QN-1){ q[qt&(QN-1)]=ev; qt++; } }

void input_poll(unsigned now){
    int k=scan_all();
    if(k==0xfe) k=0xff;                    // unmapped row -> no key
    if(k!=raw){ raw=k; raw_t=now; }
    if(raw!=0xff && now-raw_t>=20 && raw!=cur){
        if(cur>=0 && pressed) push(IN_U(cur));
        cur=raw; pressed=0; down_t=now; rep_t=now; seen_t=now;
    }
    if(cur>=0){
        if(k==cur) seen_t=now;
        if(now-seen_t>40){ push(IN_U(cur)); cur=-1; pressed=0; }
        else if(!pressed){ push(IN_P(cur)); pressed=1; }
        else if((cur==0x0c||cur==0x0d) && now-down_t>=1500 && now-rep_t>=160){
            push(IN_R(cur)); rep_t=now;
        }
    }
}

int input_event(void){
    if(qh==qt) return -1;
    int e=q[qh&(QN-1)]; qh++;
    return e;
}

int input_held(void){ return cur; }
