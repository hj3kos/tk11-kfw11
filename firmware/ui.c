// K-FW11 screens: draw complete frames into the framebuffer.
#include "ui.h"

static void t57c(fbuf fb,int cx,int y,const char*s){   // centered f57 text
    int w=0; for(const char*p=s;*p;p++) w+=6;
    t57(fb,cx-w/2,y,s);
}
static void fb_icon_env(fbuf fb,int x,int y){   // 28x16 envelope: rect + flap diagonals
    fb_rect(fb,x,y,27,15);
    for(int i=0;i<13;i++){
        fb_px(fb,x+1+i,y+1+i);      // left corner -> bottom center
        fb_px(fb,x+26-i,y+1+i);     // right corner -> bottom center
    }
}

// menu: single real item — MSG with envelope icon
void menu_draw(fbuf fb,int sel){
    (void)sel;
    fb_clear(fb);
    fb_icon_env(fb,50,14);
    t57c(fb,64,44,"MSG");
    t35(fb,4,56,"MENU=OPEN EXIT=BACK");
}

// full-screen render: status bar, separator, VFO-A, blank, VFO-B (2px bottom margin)
void ui_draw(fbuf fb,int vfo,unsigned long fqA,unsigned long fqB,
             int battlv,int siglv,int tx){
    (void)siglv;   // reserved: signal bars in status bar later
    fb_clear(fb);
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

// MSG screen: TEXT K5 header + freq + battery; received text as 5x21 lines
void msg_draw(fbuf fb,unsigned long fq,int battlv,const char *asc,
              int kcode,const char *dbg){
    fb_clear(fb);
    t35(fb,2,1,"TEXT K5");
    char fqbuf[12]; fmt_freq(fq,fqbuf);
    t35(fb,44,1,fqbuf);
    fb_batt(fb,114,0,battlv);
    int ap=0; while(asc[ap]) ap++;
    for(int ln=0;ln<5;ln++){
        char chunk[24]; int cp=0, src=ln*21;
        while(cp<21&&src+cp<ap){ chunk[cp]=asc[src+cp]; cp++; }
        chunk[cp]=0;
        if(cp) t57(fb,2,11+ln*9,chunk);
    }
    {
        char kb[16]; int kp=0;
        kb[kp++]='K';kb[kp++]='=';
        if(kcode<0){ kb[kp++]='-'; }
        else { kb[kp++]='0'+(kcode/10)%10; kb[kp++]='0'+kcode%10; }
        kb[kp]=0;
        t35(fb,60,56,kb);
    }
    if(dbg&&dbg[0]) t35(fb,60,48,dbg);
    t35(fb,2,56,"EXIT=BACK");
}
