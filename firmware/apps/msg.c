// K-FW11 app: AirCopy TEXT messaging — message center.
// Screens: LIST (sent+received history, arrows scroll, MENU=view),
// VIEW (full message + SENT/RECV), EDIT (multi-tap text, MENU=send, EXIT=cancel),
// PICK (canned presets, MENU=send, EXIT=cancel).
// radio_fsk service does the hard-real-time FIFO drain in the main loop.
#include "../apps.h"
#include "../state.h"
#include "../ui.h"
#include "../display.h"
#include "../input.h"
#include "../radio_fsk.h"
#include "../fb.h"
#include "../hal.h"

// ---- message store (ring, chronological) ----
#define MMAX 16
#define MLEN 80
static char mt[MMAX][MLEN+1];
static unsigned char md[MMAX];          // 0=recv 1=sent
static int mwr=0, mnum=0;
static void msg_push(const char*s,int tx){
    int i=mwr;
    int j=0; while(s[j]&&j<MLEN){ mt[i][j]=s[j]; j++; }
    mt[i][j]=0; md[i]=(unsigned char)tx;
    mwr=(mwr+1)%MMAX; if(mnum<MMAX)mnum++;
}
static int msg_idx(int k){ return (mwr-mnum+k+MMAX)%MMAX; }  // k=0 oldest

// ---- canned presets ----
static const char *canned[10]={"PING","OK","YES","NO","ON MY WAY","CALL ME","WHERE ARE YOU?","WAIT","THANKS","HELLO"};

// ---- multi-tap tables (keycode 0-9) ----
static const char *TAP[10]={" ","?!.,:;-","ABC","DEF","GHI","JKL","MNO","PQRS","TUV","WXYZ"};

// ---- app state ----
enum {SC_LIST,SC_VIEW,SC_EDIT,SC_PICK,SC_DEL};
static int scr=SC_LIST, sel=0, wtop=0;
static int psel=0;
static char comp[64]; static int clen=0;
static int pendch=-1, pendkey=-1, pendtaps=0; static unsigned pend_t=0;
static unsigned seen_seq=0, idle_t=0;
static char asc[141];
static unsigned cool_t=0;

static void msg_del(int k){          // remove position k (0=oldest), shift newer down
    int last=mnum-1;
    for(int j=k;j<last;j++){
        int d=msg_idx(j), s=msg_idx(j+1);
        for(int c=0;c<=MLEN;c++) mt[d][c]=mt[s][c];
        md[d]=md[s];
    }
    mnum--; mwr=(mwr-1+MMAX)%MMAX;
    if(sel>=mnum) sel=mnum-1;
    if(sel<0) sel=0;
    if(wtop>=mnum) wtop=mnum>6?mnum-6:0;
}

static void frame_to_ascii(const unsigned short *w,int n){
    int ap=0;
    for(int i=0;i<n&&ap<140;i++){
        unsigned short x=w[i];
        unsigned char lo=(unsigned char)(x&0xff), hi=(unsigned char)(x>>8);
        asc[ap++]=(lo>=0x20&&lo<=0x7e)?lo:'.';
        if(ap<140) asc[ap++]=(hi>=0x20&&hi<=0x7e)?hi:'.';
    }
    asc[ap]=0;
    while(ap>0&&asc[ap-1]=='.') asc[--ap]=0;
}

static void hdr(fbuf fb){
    t35(fb,4,1,"TEXT K5");
    char fqbuf[12]; fmt_freq(g_vfo?g_fqB:g_fqA,fqbuf);
    t35(fb,46,1,fqbuf);
    fb_batt(fb,114,0,g_battlv);
}
static void trunc(char *o,const char*s,int w){  // copy up to w chars
    int i=0; while(s[i]&&i<w){o[i]=s[i];i++;} o[i]=0;
}

static void draw_list(fbuf fb){
    fb_clear(fb); hdr(fb);
    if(mnum==0){ t35(fb,4,20,"(no messages)"); }
    // window: up to 6 lines starting at wtop
    for(int r=0;r<6;r++){
        int k=wtop+r; if(k>=mnum) break;
        int i=msg_idx(k);
        int y=10+r*8;
        char line[34]; int lp=0;
        line[lp++]= (k==sel)?'>':' '; line[lp++]= md[i]?'>':'<';
        line[lp++]=' ';
        trunc(line+lp,mt[i],29);
        t35(fb,4,y,line);
    }
    t35(fb,4,56,"1=NEW 2=QUICK 3=DEL EXIT=BACK");
}
static void draw_view(fbuf fb){
    fb_clear(fb); hdr(fb);
    int i=msg_idx(sel<0?0:sel);
    t35(fb,4,9, md[i]?"SENT":"RECV");
    // wrap text at ~30 chars, up to 5 lines
    const char*s=mt[i]; int len=0; while(s[len])len++;
    for(int ln=0;ln<5;ln++){
        char chunk[32]; int cp=0;
        while(cp<30 && ln*30+cp<len){ chunk[cp]=s[ln*30+cp]; cp++; }
        chunk[cp]=0; if(!cp)break;
        t35(fb,4,18+ln*8,chunk);
    }
    // diag: S=syncs P=pktflags G=crc-ok T=tx N=last goodn words
    unsigned dg[5]; radio_fsk_dbg(dg);
    char dl[30]; int dp=0;
    const char *names="SPGTN";
    for(int i=0;i<5;i++){
        dl[dp++]=names[i]; dl[dp++]='=';
        unsigned v=dg[i]; char tmp[8]; int tp=0;
        if(!v) tmp[tp++]='0';
        while(v){ tmp[tp++]='0'+(v%10); v/=10; }
        while(tp) dl[dp++]=tmp[--tp];
        dl[dp++]=' ';
    }
    dl[dp]=0;
    t35(fb,4,56,dl);
}
static void draw_edit(fbuf fb){
    fb_clear(fb); hdr(fb);
    // committed text + pending char, wrapped ~30/line up to 4 lines
    char buf[72]; int bp=0;
    for(int i=0;i<clen&&bp<60;i++) buf[bp++]=comp[i];
    if(pendch>=0) buf[bp++]=(char)pendch;
    buf[bp]=0;
    for(int ln=0;ln<4;ln++){
        char chunk[32]; int cp=0;
        while(cp<30&&ln*30+cp<bp){chunk[cp]=buf[ln*30+cp];cp++;}
        chunk[cp]=0; if(!cp)break;
        t35(fb,4,10+ln*8,chunk);
    }
    // cursor block after text
    int cx=4+((bp%30))*4, cy=10+(bp/30)*8;
    fb_fill(fb,cx,cy,3,5);
    t35(fb,4,56,"MENU=SEND EXIT=CAN");
    t35(fb,62,48,"#=DEL *=SP");
}
static void draw_pick(fbuf fb){
    fb_clear(fb); hdr(fb);
    t35(fb,4,8,"QUICK MSG:");
    for(int r=0;r<6;r++){
        int k=psel-2+r; if(k<0||k>=10) continue;
        int y=16+r*7;
        char line[24]; int lp=0;
        if(k==psel){ line[lp++]='>';line[lp++]=' '; }
        else { line[lp++]=' ';line[lp++]=' '; }
        trunc(line+lp,canned[k],20);
        t35(fb,4,y,line);
    }
    t35(fb,4,56,"MENU=SEND EXIT=CAN");
}

static void draw_del(fbuf fb){
    fb_clear(fb); hdr(fb);
    int i=msg_idx(sel<0?0:sel);
    t35(fb,4,10,"DELETE THIS MSG?");
    // wrap text at ~30 chars, up to 3 lines
    const char*s=mt[i]; int len=0; while(s[len])len++;
    for(int ln=0;ln<3;ln++){
        char chunk[32]; int cp=0;
        while(cp<30 && ln*30+cp<len){ chunk[cp]=s[ln*30+cp]; cp++; }
        chunk[cp]=0; if(!cp)break;
        t35(fb,4,20+ln*8,chunk);
    }
    t35(fb,4,56,"MENU=YES EXIT=NO");
}

static void draw_app(fbuf fb){
    switch(scr){
        case SC_LIST: draw_list(fb); break;
        case SC_VIEW: draw_view(fb); break;
        case SC_EDIT: draw_edit(fb); break;
        case SC_DEL:  draw_del(fb); break;
        default:      draw_pick(fb); break;
    }
}

static void pend_commit(void){
    if(pendch>=0 && clen<60){ comp[clen++]=(char)pendch; comp[clen]=0; }
    pendch=-1; pendkey=-1; pendtaps=0;
}
static void do_send(const char *body){
    if((int)(ms_now()-cool_t)<500 || !body[0]) return;
    char buf[80]; int bp=0;
    const char *pre="TK11:";
    while(*pre) buf[bp++]=*pre++;
    while(*body&&bp<78) buf[bp++]=*body++;
    buf[bp]=0;
    cool_t=ms_now();
    radio_fsk_send_text(buf);
    msg_push(buf,1);
    scr=SC_LIST; sel=mnum-1; wtop=mnum>6?mnum-6:0;
    display_request();
}

static void msg_key(int ev){
    int k=ev&0xff, t=ev>>8;
    if(t==1){          // auto-repeat on arrows
        if(scr==SC_LIST&&mnum){ sel=(sel+(k==0x0d?1:mnum-1))%mnum;
            if(sel<wtop)wtop=sel; if(sel>=wtop+6)wtop=sel-5; display_request(); }
        else if(scr==SC_PICK){ psel=(psel+(k==0x0d?1:9))%10;
            if(psel<2)psel=10; display_request(); }
        return;
    }
    if(t!=0) return;   // ignore releases
    switch(scr){
    case SC_LIST:
        if(k==0x0d||k==0x0c){ if(mnum){ sel=(sel+(k==0x0d?1:mnum-1))%mnum;
            if(sel<wtop)wtop=sel; if(sel>=wtop+6)wtop=sel-5; display_request(); } }
        else if(k==0x11){ if(mnum){scr=SC_VIEW;display_request();} }
        else if(k==1){ scr=SC_EDIT; clen=0;comp[0]=0;pendch=-1;pendkey=-1;display_request(); }
        else if(k==2){ scr=SC_PICK; psel=0;display_request(); }
        else if(k==3){ if(mnum){ scr=SC_DEL; display_request(); } }
        else if(k==0x12){ app_switch_to(&app_menu); }
        break;
    case SC_VIEW:
        if(k==0x11||k==0x12){ scr=SC_LIST; display_request(); }
        break;
    case SC_DEL:
        if(k==0x11){ if(mnum){ msg_del(sel); } scr=SC_LIST; display_request(); }
        else if(k!=0x12){ scr=SC_LIST; display_request(); }   // any other key = cancel
        break;
    case SC_EDIT:
        if(k==0x11){ pend_commit(); do_send(comp); break; }
        if(k==0x12){ scr=SC_LIST; display_request(); break; }
        if(k==0x0f){ // '#': delete
            if(pendch>=0) pendch=-1;
            else if(clen>0) clen--;
            comp[clen]=0; display_request(); break;
        }
        if(k==0x0e){ // '*': space
            pend_commit(); if(clen<60){comp[clen++]=' ';comp[clen]=0;} display_request(); break;
        }
        if(k>=0&&k<=9){
            const char *set=TAP[k]; int sl=0; while(set[sl])sl++;
            if(pendch>=0 && k==pendkey){
                pendtaps=(pendtaps+1)%sl; pendch=set[pendtaps];
            } else {
                pend_commit();
                pendkey=k; pendtaps=0; pendch=set[0];
            }
            pend_t=ms_now(); display_request();
        }
        break;
    case SC_PICK:
        if(k==0x11){ do_send(canned[psel]); break; }
        if(k==0x12){ scr=SC_LIST; display_request(); break; }
        if(k==0x0d||k==0x0c){ psel=(psel+(k==0x0d?1:9))%10; display_request(); }
        break;
    }
}

static void msg_tick(void){
    unsigned s=radio_fsk_frame_seq();
    if(s!=seen_seq){
        seen_seq=s;
        int n=0; frame_to_ascii(radio_fsk_frame(&n),n);
        if(n>0){ msg_push(asc,0); display_request(); }
    }
    if(scr==SC_EDIT && pendch>=0 && (int)(ms_now()-pend_t)>1000){ pend_commit(); display_request(); }
    if((int)(ms_now()-idle_t)>1000){ idle_t=ms_now(); display_request(); }   // keepalive refresh
}

static void msg_enter(void){
    radio_fsk_listen_start();
    seen_seq=radio_fsk_frame_seq();
    scr=SC_LIST; sel=mnum?mnum-1:0; wtop=mnum>6?mnum-6:0;
    cool_t=0; idle_t=ms_now(); pend_t=ms_now();
    display_request();
}
static void msg_exit(void){
    radio_fsk_listen_stop();
}

const App app_msg={msg_enter,msg_exit,draw_app,msg_key,msg_tick};
