// K-FW11 app: menu — single real item (MSG). MENU opens it, EXIT backs out.
#include "../apps.h"
#include "../ui.h"
#include "../display.h"

static void menu_draw_app(fbuf fb){ menu_draw(fb,0); }

static void menu_key(int ev){
    int k=ev&0xff, t=ev>>8;
    if(t>1) return;   // ignore release
    if(k==0x11) app_switch_to(&app_msg);
    else if(k==0x12) app_switch_to(&app_vfo);
}

const App app_menu={0,0,menu_draw_app,menu_key,0};
