// K-FW11 framebuffer: 128x64 column-major, bit r of byte = row r (bit0=top)
// Pure drawing into RAM — never touches the LCD. display.c owns the flush.
#ifndef FB_H
#define FB_H

typedef unsigned char fbuf[1024];

void fb_clear(fbuf fb);
void fb_px(fbuf fb,int x,int y);
void fb_char(fbuf fb,int x,int y,int c,const unsigned char*g,int w,int h);
void fb_text(fbuf fb,int x,int y,const char*s,const unsigned char*g,int w,int h);
void t57(fbuf fb,int x,int y,const char*s);   // 5x7 font
void t35(fbuf fb,int x,int y,const char*s);   // 3x5 font
void fb_rect(fbuf fb,int x,int y,int w,int h);   // outline only
void fb_fill(fbuf fb,int x,int y,int w,int h);
void fb_arrow(fbuf fb,int x,int y);   // right-pointing triangle, active-VFO marker
void fb_batt(fbuf fb,int x,int y,int lv);  // 12x6 body + tip, lv 0-3
void fb_tone(fbuf fb,int x,int y);   // small bell icon 5x5
void fmt_freq(unsigned long f,char*out);   // fq unit = 10Hz -> "146.5225"

#endif
