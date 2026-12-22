#!/usr/bin/env python3
"""Pack kfw11.bin into a flashable update image.

Same pipeline as research/hello/build_pack.py, adapted for the multi-file
firmware/: overlay kfw11.bin at plaintext 0x200 (= XIP 0x8200), patch the
reset vector to boot_entry|1, encrypt_delta vs stock, pack_outer.

External inputs (all overridable via env):
  TK11_RESEARCH_DIR  dir with tk11_encrypt2.py / tk11_firmware_tool.py,
                     the ARM toolchain and the stock firmware images
                     (default: ../research next to this repo checkout)
  TK11_STOCK_PT      decrypted stock image   (default: tk11_v5.00.19.full_decrypt.bin)
  TK11_STOCK_ENG     stock update container  (default: tk11_v5.00.19_eng.bin)
"""
import sys,struct,subprocess,os

HERE=os.path.dirname(os.path.abspath(__file__))
RESEARCH=os.environ.get('TK11_RESEARCH_DIR',os.path.normpath(os.path.join(HERE,'..','..','research')))
sys.path.insert(0,RESEARCH)
from tk11_encrypt2 import encrypt_delta
from tk11_firmware_tool import pack_outer

FW=HERE
NM=os.environ.get('TK11_NM',os.path.join(RESEARCH,'armgcc','bin','arm-none-eabi-nm'))
if not os.path.exists(NM): NM='arm-none-eabi-nm'
PT=os.path.join(RESEARCH,os.environ.get('TK11_STOCK_PT','tk11_v5.00.19.full_decrypt.bin'))
ENG=os.path.join(RESEARCH,os.environ.get('TK11_STOCK_ENG','tk11_v5.00.19_eng.bin'))

def pack():
    out=subprocess.check_output([NM,os.path.join(FW,'kfw11.elf')],text=True)
    vma=None
    for l in out.splitlines():
        if ' boot_entry' in l: vma=int(l.split()[0],16)
    assert vma is not None,'no boot_entry sym'
    entry=vma|1
    hb=open(os.path.join(FW,'kfw11.bin'),'rb').read()
    pt=open(PT,'rb').read()
    cand=bytearray(pt)
    cand[0x200:0x200+len(hb)]=hb
    struct.pack_into('<I',cand,4,entry)
    enc=encrypt_delta(bytes(cand))
    outb=os.path.join(FW,'kfw11_packed.bin')
    pack_outer(ENG,enc,outb)
    print('packed',outb,'entry',hex(entry),'binsize',len(hb))
    return outb

if __name__=='__main__':
    pack()
