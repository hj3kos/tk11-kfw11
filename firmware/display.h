// K-FW11 display: sole owner of the LCD flush path.
// Apps draw into the framebuffer (fb.h/ui.h) and call display_request();
// the main loop flushes via display_service policy — never during an
// active FSK frame (FIFO ring-wrap) and never from inside an app.
#ifndef DISPLAY_H
#define DISPLAY_H

#include "fb.h"

// push a framebuffer to the panel (~80-100ms; expensive — callers throttle)
void display_flush(const fbuf fb);
// mark the screen dirty; the loop redraws+flushes on its next service pass
void display_request(void);
// nonzero while a redraw is pending
int  display_pending(void);

#endif
