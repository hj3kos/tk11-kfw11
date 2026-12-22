// K-FW11 screens: draw complete frames into the framebuffer.
// Apps own *when* to draw; ui owns *how* each screen looks.
#ifndef UI_H
#define UI_H

#include "fb.h"

// VFO screen: status bar, separator, VFO-A, blank, VFO-B
void ui_draw(fbuf fb,int vfo,unsigned long fqA,unsigned long fqB,
             int battlv,int siglv,int tx);
// Menu screen: paged items, one per page; left/right flips, EXIT returns
void menu_draw(fbuf fb,int sel);
// MSG screen: "TEXT K5" header + active freq + battery, received ASCII
// (5x21-char lines), bottom debug line (kcode + FSK counters), EXIT hint
void msg_draw(fbuf fb,unsigned long fq,int battlv,const char *asc,
              int kcode,const char *dbg);

#endif
