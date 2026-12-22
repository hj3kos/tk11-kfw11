// K-FW11 radio_fsk: BK4829 FSK modem service — AirCopy TEXT protocol.
// Hard real-time: radio_fsk_service() MUST run every main-loop iteration
// (FIFO words arrive every ~13.3ms, 8-deep). Never blocks, never draws.
// State machine verbatim from the bench-proven msgmode_run (RX 4/4, TX ok).
#include "radio_fsk.h"
#include "hal.h"
#include "radio.h"

// modem config = UV-5R-Mini textcore.c MODEM_K5 verbatim
static void rx_rearm(void){
    bk_write(0,0x59,0x4068); kdelay(12000);
    bk_write(0,0x59,0x0068); kdelay(12000);
    bk_write(0,0x59,0x3068); kdelay(12000);
}
static void modem_fsk_init(void){
    bk_write(0,0x70,0x00e0);
    bk_write(0,0x72,0x3065);
    bk_write(0,0x58,0x00c1);
    bk_write(0,0x5a,0x85cf);
    bk_write(0,0x5b,0xab45);
    bk_write(0,0x5c,0x5665);
    bk_write(0,0x5d,0x4700);
    bk_write(0,0x5e,0x3204);
    bk_write(0,0x47,0x6042);
    // BK4819_ResetFSK(): irq off, 0x59=0x0068, ~30ms, idle
    bk_write(0,0x3f,0);
    bk_write(0,0x59,0x0068);
    kdelay(7200000);   // was delay(300000)@4MHz — ~300ms settle
    bk_write(0,0x30,0);
    // RX chain on
    bk_write(0,0x02,0);
    bk_write(0,0x37,0x9f1f);
    bk_write(0,0x30,0);
    bk_write(0,0x30,0xbff1);
    // PrepareFSKReceive tail: irq mask + squelch bits, arm FSK RX
    bk_write(0,0x3f,0x300e);
    bk_write(0,0x59,0x4068);
    bk_write(0,0x59,0x0068);
    bk_write(0,0x59,0x3068);
}
static void modem_fsk_off(void){   // back to plain FM RX (UV-5R modem_off)
    bk_write(0,0x59,0x4000);
    bk_write(0,0x58,0);
    bk_write(0,0x70,0);
    bk_write(0,0x3f,0);
}

// ---- listen session state ----
static int listening=0;
static int armed=1, rx_on=0, pkt_done=0, fidx=0;
static unsigned sq_act=0, sq_start=0;   // squelch-lost flag timing (ms)
static u32 t_stall=0;                   // last FIFO activity timestamp (ms)
static unsigned short fifo[48], goodfifo[48];
static int goodn=0;
static unsigned frame_seq=0;
unsigned dbg_sync=0, dbg_pkt=0, dbg_crc=0, dbg_tx=0;   // bench diagnostics
void radio_fsk_dbg(unsigned *o){ if(o){o[0]=dbg_sync;o[1]=dbg_pkt;o[2]=dbg_crc;o[3]=dbg_tx;o[4]=(unsigned)goodn;} }

void radio_fsk_listen_start(void){
    listening=1;
    armed=1; rx_on=0; pkt_done=0; sq_act=0; fidx=0; goodn=0; t_stall=ms_now();
    modem_fsk_init();
}
void radio_fsk_listen_stop(void){
    listening=0;
    rx_on=0;
    modem_fsk_off();
    // restore chip0 FM RX chain (was borrowed for FSK while listening)
    bk_write(0,0x37,0x9f1f);
    bk_write(0,0x30,0);
    bk_write(0,0x30,0xbff1);
}
int radio_fsk_listening(void){ return listening; }
int radio_fsk_rx_active(void){ return listening && (rx_on||pkt_done); }
unsigned radio_fsk_frame_seq(void){ return frame_seq; }
const unsigned short *radio_fsk_frame(int *n){
    if(n) *n=goodn;
    return goodfifo;
}

// the drain — state machine, ms timeouts
void radio_fsk_service(void){
    if(!listening) return;
    unsigned short f=bk_readf(0,0x02);
    if((f&0x2) && !rx_on){ dbg_sync++; fidx=0; pkt_done=0; rx_on=1; t_stall=ms_now(); }
    // squelch-open rearm must NOT run mid-frame: rx_rearm clears the modem
    // RX FIFO and would drop every word still in flight
    if(!armed && !rx_on && (f&0x0004)){ sq_act=0; rx_rearm(); armed=1; }
    if(f&0x0008){ if(!sq_act){ sq_act=1; sq_start=ms_now(); } }
    else sq_act=0;
    if(armed && !rx_on && sq_act && (int)(ms_now()-sq_start)>2000){
        bk_write(0,0x59,0x0068); armed=0; rx_on=0; pkt_done=0; t_stall=ms_now();
    }
    // pkt-done flag: rx_on drops IMMEDIATELY so a following packet's sync
    // (0x2) resets fidx cleanly. pkt_done keeps a tail-drain window open for
    // words still in flight; if the next sync lands first it wins and the
    // partial frame is discarded (CRC would fail anyway).
    if((f&0x2000) && rx_on){ dbg_pkt++; pkt_done=1; rx_on=0; t_stall=ms_now(); }
    if(f) bk_write(0,0x02,f);
    int drained=0;
    if(rx_on||pkt_done){
        // bench-proven drain (msgrx.c): poll REG_0B<2> = unread words in RX
        // FIFO, pop 0x5F per word, <=8 per service pass
        while(drained<8 && fidx<36 && (bk_readf(0,0x0b)&4)){
            fifo[fidx]=bk_readf(0,0x5f);
            fidx++;
            drained++; t_stall=ms_now();
        }
    }
    // packet = 36 words (72B payload); finalize on full count or 200ms quiet
    // (wide window: a mid-packet air gap must not truncate the tail)
    if(pkt_done &&
       (fidx>=36 || (!(bk_readf(0,0x0b)&4) && (int)(ms_now()-t_stall)>200))){
        if(bk_readf(0,0x0b)&0x10){
            dbg_crc++;
            goodn=fidx;
            for(int i=0;i<goodn;i++) goodfifo[i]=fifo[i];
            frame_seq++;
        }
        rx_rearm();
        pkt_done=0;
    }
    // frame words arrive every ~13.3ms; 2s of silence = dead frame -> rearm
    if(rx_on && (int)(ms_now()-t_stall)>2000){ rx_on=0; pkt_done=0; rx_rearm(); }
}

// send one AirCopy K5 packet: 72-byte payload "NAME:MSG" zero-padded
// blocking (~2s) — pauses RX drain; called only from app key handlers
void radio_fsk_send_text(const char *txt){
    dbg_tx++;
    unsigned char pay[72];
    for(int i=0;i<72;i++) pay[i]=0;
    for(int i=0;i<txt[i]&&i<71;i++) pay[i]=(unsigned char)txt[i];
    tx_enter(0);
    bk_write(0,0x70,0x00e0);
    bk_write(0,0x72,0x3065);
    bk_write(0,0x58,0x00c1);
    bk_write(0,0x5a,0x85cf);
    bk_write(0,0x5b,0xab45);
    bk_write(0,0x5c,0x5665);
    bk_write(0,0x5d,0x4700);
    bk_write(0,0x5e,0x3204);
    kdelay(2880000);                 // ~30ms
    bk_write(0,0x59,0x8068);
    bk_write(0,0x59,0x0068);
    bk_write(0,0x02,0);
    bk_write(0,0x3f,0x8000);
    kdelay(1920000);                 // ~20ms
    for(int i=0;i<36;i++)
        bk_write(0,0x5f,(unsigned short)(pay[2*i]|(pay[2*i+1]<<8)));
    bk_write(0,0x59,0x2868);         // TX on
    // tx_wait (UV-5R textcore.c): REG_02 bit15 only latches via IRQ —
    // poll REG_0C bit0, then write 0 to REG_02 (latches vector), read back
    int t=0; int done=0;
    while(t++<150){
        if(bk_readf(0,0x0c)&1){
            bk_write(0,0x02,0);
            if(bk_readf(0,0x02)&0x8000){ done=1; break; }
        }
        kdelay(960000);              // ~10ms
    }
    (void)done;
    kdelay(4800000);                 // ~50ms flush tail bits
    bk_write(0,0x59,0x0068);
    bk_write(0,0x02,0);
    kdelay(1920000);
    bk_write(0,0x3f,0x300e);
    tx_exit(0);
    rx_rearm();
}
