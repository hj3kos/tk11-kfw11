// K-FW11 shared transceiver state — owned by main.c services,
// read by apps for drawing/logic. Only the owning app writes its fields.
#ifndef STATE_H
#define STATE_H

extern unsigned long g_fqA, g_fqB;   // VFO-A / VFO-B frequencies (Hz)
extern int g_vfo;                    // 0 = VFO-A active, 1 = VFO-B
extern int g_pend;                   // deferred retune request (vfo app -> svc)
extern int g_tx;                     // TX active (PTT service)
extern int g_sq;                     // squelch open
extern int g_battlv;                 // battery bucket 0..3
extern int g_siglv;                  // signal bars 0..3

#endif
