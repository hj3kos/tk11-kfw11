// K-FW11 radio: BK4829 3-wire bitbang bus, retune, TX sequencing.
// OWNER of the RF chip: apps request radio actions here, never touch
// the bus directly. Shares pins B4/B5 with the keypad — retune only when
// no key is held (policy lives in the caller, see main.c).
#ifndef RADIO_H
#define RADIO_H

// slow bitband bus (used at init/boot and non-critical paths)
void bk_write(int bank,unsigned char reg,unsigned short val);
unsigned short bk_read(int bank,unsigned char reg);
// fast GPIOW-word bus (~10x faster; used by the FSK RX drain — hard real-time)
void bk_writefb(int bank,unsigned char reg,unsigned short val);
unsigned short bk_readf(int bank,unsigned char reg);

void retune(int b,unsigned long fq);       // chain off -> freq -> chain on
void tx_enter(int b);                      // PA ramp + SYS_POWER_TX + unmute
void tx_exit(int b);                       // reverse, restores AF level
void radio_cfg_init(int b);                // full stock init table + default tune

#endif
