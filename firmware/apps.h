// K-FW11 app model: uniform screen+key+tick interface.
// The main loop owns the event pump; apps own their state and rendering.
// draw() renders into the shared framebuffer — never touches the LCD.
// on_key() receives input.h events: IN_P(k) press, IN_R(k) repeat, IN_U(k) release.
// on_tick() runs every loop iteration (cheap housekeeping).
// Switch apps with app_switch_to() — implemented in main.c.
#ifndef APPS_H
#define APPS_H

#include "fb.h"

typedef struct App {
    void (*enter)(void);
    void (*exit)(void);
    void (*draw)(fbuf);
    void (*on_key)(int ev);
    void (*on_tick)(void);
} App;

extern const App app_vfo;
extern const App app_menu;
extern const App app_msg;

void app_switch_to(const App *a);

#endif
