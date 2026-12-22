// K-FW11 app: paged menu — VOL SQL CTCSS SCAN BAND MSG.
// Arrows move selection (press + auto-repeat), MENU selects, EXIT backs out.
#include "../apps.h"
#include "../ui.h"
#include "../display.h"

static int msel;   // persists across app switches (MSG -> back keeps position)

static void menu_draw_app(fbuf fb){ menu_draw(fb,msel); }

static void menu_key(int ev){
    int k=ev&0xff, t=ev>>8;
    if(t>1) return;   // ignore release
    if(k==0x0d){ msel=(msel+1)%6; display_request(); }
    else if(k==0x0c){ msel=(msel+5)%6; display_request(); }
    else if(k==0x11){
        if(msel==5) app_switch_to(&app_msg);
        else        app_switch_to(&app_vfo);
    }
    else if(k==0x12){ app_switch_to(&app_vfo); }
}

const App app_menu={0,0,menu_draw_app,menu_key,0};
