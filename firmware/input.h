// K-FW11 input: keypad matrix scan, one column per call, debounced events.
// NOTE: columns B4/B5 are shared with the BK4829 bitbang bus — retune the
// radio only when keys are free (see main.c service policy).
#ifndef INPUT_H
#define INPUT_H

// event encoding: low byte = keycode, bits 8-9 = type
#define IN_P(k) ((k)|0x000)   // press edge (once per press, after 20ms stable)
#define IN_R(k) ((k)|0x100)   // auto-repeat tick (arrows only: 1.5s hold, then 160ms)
#define IN_U(k) ((k)|0x200)   // release (key gone for 40ms)

// advance the full-matrix scan + ms debounce; call every loop iter, `now` = ms_now()
void input_poll(unsigned now);
// pop next event, or -1 when empty
int  input_event(void);
// currently held keycode, or -1 (for activity detect / backlight)
int  input_held(void);

#endif
