// K-FW11 framebuffer: 128x64 column-major (bit r of byte = row r, bit0=top)
#include "fb.h"
#include "font5x7.h"
#include "font3x5.h"

void fb_clear(fbuf fb){ for(int i=0;i<1024;i++) fb[i]=0; }

void fb_px(fbuf fb,int x,int y){
    if((unsigned)x<128u&&(unsigned)y<64u) fb[(x<<3)+(y>>3)]|=(unsigned char)(1u<<(y&7));
}
void fb_char(fbuf fb,int x,int y,int c,const unsigned char*g,int w,int h){
    if(c<0x20||c>0x7e)c='?';
    const unsigned char*gl=g+(c-0x20)*w;
    for(int cx=0;cx<w;cx++){ unsigned char b=gl[cx];
        for(int r=0;r<h;r++) if(b&(1u<<r)) fb_px(fb,x+cx,y+r);
    }
}
void fb_text(fbuf fb,int x,int y,const char*s,const unsigned char*g,int w,int h){
    for(;*s;s++){ fb_char(fb,x,y,*s,g,w,h); x+=w+1; }
}
void t57(fbuf fb,int x,int y,const char*s){ fb_text(fb,x,y,s,(const unsigned char*)f57,5,7); }
// font3x5 has no real lowercase glyphs (all a-z share one placeholder) —
// fold a-z to A-Z so text renders as capitals (UI is all-caps anyway)
static void fb_text_u(fbuf fb,int x,int y,const char*s,const unsigned char*g,int w,int h){
    for(;*s;s++){ int c=(unsigned char)*s; if(c>='a'&&c<='z')c-='a'-'A'; fb_char(fb,x,y,c,g,w,h); x+=w+1; }
}
void t35(fbuf fb,int x,int y,const char*s){ fb_text_u(fb,x,y,s,(const unsigned char*)f35,3,5); }
void fb_rect(fbuf fb,int x,int y,int w,int h){   // outline only
    for(int i=0;i<w;i++){ fb_px(fb,x+i,y); fb_px(fb,x+i,y+h-1); }
    for(int i=0;i<h;i++){ fb_px(fb,x,y+i); fb_px(fb,x+w-1,y+i); }
}
void fb_fill(fbuf fb,int x,int y,int w,int h){
    for(int j=0;j<h;j++) for(int i=0;i<w;i++) fb_px(fb,x+i,y+j);
}
void fb_arrow(fbuf fb,int x,int y){   // right-pointing triangle, active-VFO marker
    static const char a[7][6]={"#....","##...","###..","####.","###..","##...","#...."};
    for(int r=0;r<7;r++) for(int c=0;c<5;c++) if(a[r][c]=='#') fb_px(fb,x+c,y+r);
}
void fb_batt(fbuf fb,int x,int y,int lv){  // 12x6 body + tip, lv 0-3
    fb_rect(fb,x,y,11,6);
    fb_fill(fb,x+11,y+2,2,2);                    // terminal
    int fw=(lv==3)?8:(lv==2)?5:(lv==1)?3:1;      // interior fill width
    fb_fill(fb,x+1,y+1,fw,4);
    if(lv==0){ fb_px(fb,x+5,y+2);fb_px(fb,x+5,y+3); }  // low-batt mark
}
void fb_tone(fbuf fb,int x,int y){   // small bell icon 5x5
    static const char t[5][6]={"..#..",".###.","#.#.#","#...#",".###."};
    for(int r=0;r<5;r++) for(int c=0;c<5;c++) if(t[r][c]=='#') fb_px(fb,x+c,y+r);
}
void fmt_freq(unsigned long f,char*out){   // fq unit = 10Hz -> "146.5225"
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
