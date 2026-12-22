// K-FW11 radio_fsk: BK4829 FSK modem service — AirCopy TEXT protocol.
// Hard real-time: radio_fsk_service() MUST be called every main-loop
// iteration (FIFO words arrive every ~13.3ms, 8-deep). Never blocks.
// Apps never touch the BK bus directly for FSK — they listen via
// fsk_listen_start/stop and read completed frames via fsk_frame().
#ifndef RADIO_FSK_H
#define RADIO_FSK_H

// arm the FSK RX modem on chip 1 and start draining every service call
void radio_fsk_listen_start(void);
// disarm modem, restore FM RX on chip 1
void radio_fsk_listen_stop(void);
// nonzero while a listen session is active (transceiver services must
// suspend BK-bus work — retune/PTT/squelch — to protect the FSK FIFO)
int  radio_fsk_listening(void);
// nonzero while a frame is actively being received (display must not flush)
int  radio_fsk_rx_active(void);
// drain state machine — call EVERY loop iteration, first thing
void radio_fsk_service(void);
// last CRC-valid frame: returns sequence number (0 until first frame),
// *words/*n filled with payload (caller compares seq to detect new frames)
unsigned radio_fsk_frame_seq(void);
const unsigned short *radio_fsk_frame(int *n);
// bench diagnostics: [0]=syncs, [1]=packets, [2]=good CRCs, [3]=TX count
void radio_fsk_dbg(unsigned *o);
// blocking TX of a TEXT-K5 payload string (~2s; pauses RX drain — app's choice)
void radio_fsk_send_text(const char *txt);

#endif
