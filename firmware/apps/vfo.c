// K-FW11 app: VFO home screen — freq tuning, VFO-A/B, MENU entry.
// Writes only g_* state fields it owns (fqA/fqB/vfo/pend); services in
// main.c perform the actual BK retune/TX/squelch.
#include "../apps.h"
#include "../state.h"
#include "../ui.h"
#include "../display.h"
#include "../input.h"

static void vfo_draw(fbuf fb){
    ui_draw(fb,g_vfo,g_fqA,g_fqB,g_battlv,g_siglv,g_tx);
}

static void vfo_key(int ev){
    int k=ev&0xff, t=ev>>8;
    unsigned long *pfq=g_vfo?&g_fqB:&g_fqA;
    if(t==0){   // press edge
        if(k==0x0c){ if((*pfq)>3000000ul){ (*pfq)-=250; g_pend=1; display_request(); } }
        else if(k==0x0d){ if((*pfq)<130000000ul){ (*pfq)+=250; g_pend=1; display_request(); } }
        else if(k==0x0a){ g_vfo^=1; g_pend=1; display_request(); }
        else if(k==0x12){ g_fqA=g_fqB=14652000ul; g_pend=1; display_request(); }
        else if(k==0x11){ app_switch_to(&app_menu); }
    } else if(t==1){   // auto-repeat: one 2.5kHz step per event (160ms cadence)
        if(k==0x0c&&(*pfq)>3000000ul){ (*pfq)-=250; g_pend=1; display_request(); }
        else if(k==0x0d&&(*pfq)<130000000ul){ (*pfq)+=250; g_pend=1; display_request(); }
    }
}

const App app_vfo={0,0,vfo_draw,vfo_key,0};
