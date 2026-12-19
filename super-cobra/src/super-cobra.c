/*
 * SUPER COBRA MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, +mc1000), a
 * partir de descricoes publicas da mecanica classica do Super
 * Cobra (Konami, versao PC-6001), continuacao do Scramble:
 * helicoptero com rolagem horizontal sobre terreno e cavernas
 * mais apertadas, tiro e bombas, combustivel que drena e
 * tanques para reabastecer ao destrui-los, foguetes que
 * decolam, torres antiaereas que atiram, helicopteros inimigos,
 * TESOURO para coletar e base no fim do trecho, vidas e voltas
 * mais rapidas. Nenhuma ROM, codigo, arte ou som original foi
 * copiado; desenhos, terreno e sons sao originais.
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 * Sequencia 03 do conjunto "Jogos PC 6001 - MC 1000".
 *
 * Motor dos portes anteriores (Freeway/H.E.R.O./Pitfall/Scramble):
 * modo de jogo (-subtype=gaming, TLOAD), pagina 0x0100
 * reinicializada, placar espelhado, IRQ propria de 368 Hz so
 * contando ticks (IRQ da ROM nao encadeada), matriz direta pelo
 * AY-3-8910 reescrevendo o reg7 a cada varredura, modo de
 * entrada escolhido por quem comeca (Q e o "baixo" do joystick).
 *
 * Video CG6 128x192, 4 cores, VRAM 0x8000, porta 0x80=0x98,
 * CSS=0 (verde/amarelo/azul/vermelho): azul=ceu, verde=terreno,
 * vermelho=tanques/foguetes/torres/perigo, amarelo=helicoptero,
 * tesouro, base e HUD. Justificativa do CSS=0: e o unico conjunto
 * CG6 com azul para o ceu e vermelho para o perigo ao mesmo
 * tempo; o CSS=1 (branco/ciano/magenta/laranja) perderia o ceu
 * azul e o contraste tanque x terreno. Rolagem incremental: a
 * cada coluna nova (4 px) as linhas da VRAM sao deslocadas 1
 * byte a esquerda e so a coluna da direita e desenhada;
 * entidades sao apagadas repintando o fundo sob elas. Nada de
 * apagar a tela toda.
 */
#include <stdint.h>
#include <string.h>
#include <arch/z80.h>

#define MOVE_RIGHT 1
#define MOVE_LEFT  2
#define MOVE_DOWN  4
#define MOVE_UP    8
#define MOVE_FIRE  16
#define COL_GREEN 0
#define COL_YELLOW 1
#define COL_BLUE 2
#define COL_RED 3
#define HUD_H 14
#define WORLD_COLS 260
#define MAX_OBJ 32

static void plot(int x, int y, unsigned char c);
static void rect_fast(int x, int y, int w, int h, unsigned char c);

/* plot/rect/rect_fast em assembly, reaproveitados do Freeway v2 */
#asm
_plot:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; cor
    and 3
    ld (plot_c),a
    ld l,(ix+6)         ; y
    ld h,(ix+7)
    ld (plot_y),hl
    ld l,(ix+8)         ; x
    ld h,(ix+9)
    ld (plot_x),hl
    pop ix
plot_core:
    ld hl,(plot_x)
    ld a,h
    or a
    ret nz
    ld a,l
    cp 128
    ret nc
    ld hl,(plot_y)
    ld a,h
    or a
    ret nz
    ld a,l
    cp 192
    ret nc
    ; p = $8000 + y*32 + x/4
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(plot_x)
    srl a
    srl a
    ld e,a
    ld d,0
    add hl,de
    ; shift = 6 - (x&3)*2 ; mascara = 3<<shift ; padrao = cor<<shift
    ld a,(plot_x)
    and 3
    add a,a
    ld b,a
    ld a,6
    sub b
    ld b,a
    ld a,3
    ld c,a
    ld a,(plot_c)
    inc b
plot_shift:
    dec b
    jr z,plot_done
    sla c
    sla a
    jr plot_shift
plot_done:
    ld b,a              ; padrao
    ld a,c
    cpl
    and (hl)
    or b
    ld (hl),a
    ret
plot_x: dw 0
plot_y: dw 0
plot_c: db 0

rect_set_pat:
    and 3
    ld b,a
    rlca
    rlca
    or b
    rlca
    rlca
    or b
    rlca
    rlca
    or b
    ld (rect_pat),a
    ret

; span_small: retangulo pequeno com y/h ja validos; recorta so x.
; Entrada: span_x (dw, com sinal), span_y/w/h (db), rect_pat.
span_small:
    ld hl,(span_x)
    bit 7,h
    jr z,span_xok
    ld a,(span_w)
    ld e,a
    ld d,0
    add hl,de
    bit 7,h
    ret nz
    ld a,h
    or l
    ret z
    ld a,l
    ld (span_w),a
    ld hl,0
    ld (span_x),hl
span_xok:
    ld a,(span_x)
    cp 128
    ret nc
    ld b,a
    ld a,(span_w)
    or a
    ret z
    add a,b
    cp 129
    jr c,span_wok
    ld a,128
    sub b
    ld (span_w),a
span_wok:
    ld a,(span_x)
    ld b,a
    ld a,(span_w)
    add a,b
    dec a
    ld (span_x2),a
    ld a,b
    srl a
    srl a
    ld (span_bx),a
    ld a,(span_x2)
    srl a
    srl a
    ld c,a
    ld a,(span_bx)
    ld b,a
    ld a,c
    sub b
    ld (span_n),a
    ld a,(span_x)
    and 3
    ld e,a
    ld d,0
    ld hl,span_m1tab
    add hl,de
    ld a,(hl)
    ld (rect_m1v),a
    ld a,(span_x2)
    and 3
    ld e,a
    ld d,0
    ld hl,span_m2tab
    add hl,de
    ld a,(hl)
    ld (rect_m2v),a
    ld a,(rect_m1v)
    ld b,a
    cpl
    ld (rect_nm1),a
    ld a,(rect_pat)
    and b
    ld (rect_pat1),a
    ld a,(rect_m2v)
    ld b,a
    cpl
    ld (rect_nm2),a
    ld a,(rect_pat)
    and b
    ld (rect_pat2),a
    ld a,(rect_m1v)
    ld b,a
    ld a,(rect_m2v)
    and b
    ld b,a
    cpl
    ld (rect_nm),a
    ld a,(rect_pat)
    and b
    ld (rect_patm),a
    ld a,(span_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(span_bx)
    ld e,a
    ld d,0
    add hl,de
    ld a,(span_h)
    ld (span_rows),a
span_row:
    push hl
    ld a,(span_n)
    or a
    jr z,span_single
    ld a,(rect_nm1)
    and (hl)
    ld b,a
    ld a,(rect_pat1)
    or b
    ld (hl),a
    inc hl
    ld a,(span_n)
    dec a
    jr z,span_last
    ld b,a
    ld a,(rect_pat)
span_mid:
    ld (hl),a
    inc hl
    djnz span_mid
span_last:
    ld a,(rect_nm2)
    and (hl)
    ld b,a
    ld a,(rect_pat2)
    or b
    ld (hl),a
    jr span_next
span_single:
    ld a,(rect_nm)
    and (hl)
    ld b,a
    ld a,(rect_patm)
    or b
    ld (hl),a
span_next:
    pop hl
    ld de,32
    add hl,de
    ld a,(span_rows)
    dec a
    ld (span_rows),a
    jr nz,span_row
    ret
rect_pat: db 0
rect_pat1: db 0
rect_pat2: db 0
rect_patm: db 0
rect_m1v: db 0
rect_m2v: db 0
rect_nm1: db 0
rect_nm2: db 0
rect_nm: db 0
span_m1tab: db $FF,$3F,$0F,$03
span_m2tab: db $C0,$F0,$FC,$FF
span_x: dw 0
span_y: db 0
span_w: db 0
span_h: db 0
span_bx: db 0
span_x2: db 0
span_n: db 0
span_rows: db 0

_rect_fast:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)
    call rect_set_pat
    ld a,(ix+6)
    ld (span_h),a
    ld a,(ix+8)
    ld (span_w),a
    ld a,(ix+10)
    ld (span_y),a
    ld l,(ix+12)
    ld h,(ix+13)
    ld (span_x),hl
    pop ix
    jp span_small
#endasm

struct glyph { char ch; unsigned char rows[5]; };
static const struct glyph font[] = {
 {' ',{0,0,0,0,0}},
 {'0',{7,5,5,5,7}},{'1',{2,6,2,2,7}},{'2',{7,1,7,4,7}},
 {'3',{7,1,3,1,7}},{'4',{5,5,7,1,1}},{'5',{7,4,7,1,7}},
 {'6',{7,4,7,5,7}},{'7',{7,1,2,2,2}},{'8',{7,5,7,5,7}},
 {'9',{7,5,7,1,7}},
 {'A',{2,5,7,5,5}},{'B',{6,5,6,5,6}},{'C',{3,4,4,4,3}},
 {'D',{6,5,5,5,6}},{'E',{7,4,6,4,7}},{'F',{7,4,6,4,4}},
 {'G',{3,4,5,5,3}},{'H',{5,5,7,5,5}},{'I',{7,2,2,2,7}},
 {'J',{1,1,1,5,2}},{'K',{5,5,6,5,5}},{'L',{4,4,4,4,7}},
 {'M',{5,7,7,5,5}},{'N',{5,7,7,7,5}},{'O',{2,5,5,5,2}},
 {'P',{6,5,6,4,4}},{'Q',{2,5,5,6,3}},{'R',{6,5,6,5,5}},
 {'S',{3,4,2,1,6}},{'T',{7,2,2,2,2}},{'U',{5,5,5,5,7}},
 {'V',{5,5,5,5,2}},{'W',{5,5,7,7,5}},{'X',{5,5,2,5,5}},
 {'Y',{5,5,2,2,2}},{'Z',{7,1,2,4,7}},
 {'-',{0,0,7,0,0}},{'!',{2,2,2,0,2}},{':',{0,2,0,2,0}},
 {0,{0,0,0,0,0}}
};
static void draw_text(int x,int y,const char *s,unsigned char c,int scale){
 int r,col; const struct glyph *g;
 for(;*s;s++){ g=font; while(g->ch && g->ch!=*s) g++;
  for(r=0;r<5;r++) for(col=0;col<3;col++)
   if(g->rows[r] & (4>>col)){
    if(scale==1) plot(x+col,y+r,c);
    else rect_fast(x+col*scale,y+r*scale,scale,scale,c);
   }
  x+=4*scale; }
}
static int text_w(const char *s,int scale){ return (int)strlen(s)*4*scale-scale; }
static void draw_text_c(int y,const char *s,unsigned char c,int scale){
 draw_text((128-text_w(s,scale))/2,y,s,c,scale); }
static void draw_num(int x,int y,unsigned int v,int d,unsigned char c){
 char buf[6]; int i;
 for(i=d-1;i>=0;i--){ buf[i]=(char)('0'+v%10); v/=10; }
 buf[d]=0; draw_text(x,y,buf,c,1); }
#define AY_MIXER 0x5C
/* ---------------- entrada: matriz direta pelo AY ----------------
 * Y1 (0xFD): A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
 *            1/joy-dir=10 9/fogo=20
 * Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
 * Y4 (0xEF): espaco=08 */
static unsigned char scan_line(unsigned char latch)
{
    z80_outp(0x20, 7);
    z80_outp(0x60, AY_MIXER);
    z80_outp(0x20, 14);
    z80_outp(0x60, latch);
    z80_outp(0x20, 15);
    return (unsigned char)~z80_inp(0x40);
}

int control_joystick_mode;
static int input_fire_joy;
static int input_fire_key;

static int read_input(void)
{
    int input = 0;
    unsigned char y1 = scan_line(0xFD);
    if (y1 & 0x02) input |= MOVE_UP;      /* joystick sobe ou I */
    if (y1 & 0x04)                        /* Q = desce do joystick */
        input |= control_joystick_mode ? MOVE_DOWN : MOVE_UP;
    if (y1 & 0x01) input |= MOVE_DOWN;    /* A */
    if (y1 & 0x08) input |= MOVE_LEFT;    /* joystick esq ou Y */
    if (y1 & 0x10) input |= MOVE_RIGHT;   /* joystick dir ou 1 */
    input_fire_joy = (y1 & 0x20) != 0;    /* fogo ou 9 */
    if (input_fire_joy) input |= MOVE_FIRE;
    {
        static const unsigned char keys[4][3] = {
            {0x7F, 0x02, MOVE_LEFT},   /* O */
            {0xFE, 0x04, MOVE_RIGHT},  /* P */
            {0xDF, 0x02, MOVE_FIRE},   /* M */
            {0xEF, 0x08, MOVE_FIRE}    /* espaco */
        };
        int i;
        input_fire_key = 0;
        for (i = 0; i < 4; i++)
            if (scan_line(keys[i][0]) & keys[i][1]) {
                input |= keys[i][2];
                if (keys[i][2] == MOVE_FIRE)
                    input_fire_key = 1;
            }
    }
    if (input_fire_key) input |= MOVE_FIRE;
    return input;
}

/* IRQ propria de 368 Hz, sem encadear a da ROM */
volatile unsigned int ticks;
static unsigned int next_frame;

extern void tick_isr(void);
#asm
_tick_isr:
    push    hl
    ld      hl, (_ticks)
    inc     hl
    ld      (_ticks), hl
    pop     hl
    ei
    reti
#endasm

static void frame_wait(void)
{
    unsigned int guard = 0;
    next_frame += 12;                   /* ~30 fps */
    if ((int)(ticks - next_frame) > 12)
        next_frame = ticks;
    while ((int)(ticks - next_frame) < 0) {
        if (++guard > 20000U) {
            next_frame = ticks;
            break;
        }
    }
}


/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Ruido no canal C: respingo/queda.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
#define AY_MIXER 0x5C

static int sfx_frames;
static int sfx_kind; /*1 pulo 2 tesouro 3 tombo 4 morte 5 tronco 6 respingo 7 vitoria*/

static void ay_write(unsigned char reg, unsigned char val)
{
    z80_outp(0x20, reg);
    z80_outp(0x60, val);
}

static void ay_tone(int chan, int period, int vol)
{
    ay_write((unsigned char)(chan * 2), (unsigned char)(period & 0xFF));
    ay_write((unsigned char)(chan * 2 + 1),
             (unsigned char)((period >> 8) & 0x0F));
    ay_write((unsigned char)(8 + chan), (unsigned char)vol);
}

static void ay_noise(int period, int vol)
{
    ay_write(6, (unsigned char)(period & 0x1F));
    ay_write(10, (unsigned char)vol);
}


/* ---------------- som ---------------- */
static int sfx_frames, sfx_kind; /*1 tiro 2 bomba 3 explosao 4 tanque 5 base*/
static void ay_init(void){ ay_write(7,AY_MIXER); ay_tone(0,0,0);
 ay_tone(1,0,0); ay_tone(2,0,0); ay_noise(16,0); sfx_frames=0; }
static void sound_off(void){ ay_tone(0,0,0); ay_noise(16,0); sfx_frames=0; }
static void sfx_start(int k){ sfx_kind=k;
 sfx_frames=(k==1)?6:(k==2)?14:(k==3)?30:(k==4)?24:50; }
static void sfx_tick(int dt){
 if(sfx_frames<=0) return;
 sfx_frames-=dt;
 if(sfx_frames<=0){ ay_tone(0,0,0); ay_noise(16,0); }
 else if(sfx_kind==1) ay_tone(0,80+sfx_frames*30,9);
 else if(sfx_kind==2) ay_tone(0,500-sfx_frames*20,8);
 else if(sfx_kind==3){ ay_noise(6,13); ay_tone(0,300,8); }
 else if(sfx_kind==4) ay_tone(0,255-((24-sfx_frames)/6)*40,11);
 else ay_tone(0,191-((50-sfx_frames)/10)*24,12);
}

/* ---------------- estado exposto (smoke) ---------------- */
int ship_x, ship_y;
unsigned int score;
int lives, fuel, lap, scroll_col, shots_fired, bombs_dropped;
int kills, deaths, base_hits, treasure_hits, game_state; /*0 titulo 1 jogo 2 fim*/
static unsigned int hi_score;
static int scroll_acc, frame_no, invuln, fire_cd, ufo_timer;
static int extra_given;
static int objects_dirty;

/* objetos: 1 tanque 2 foguete 3 base 4 tesouro 5 torre; col do mundo */
static unsigned char obj_type[MAX_OBJ];
static int obj_col[MAX_OBJ];
static unsigned char obj_alive[MAX_OBJ];
static int obj_n;
/* foguetes, helis inimigos e tiros de torre (coords de tela) */
#define MAX_FLY 6
static int fly_kind[MAX_FLY]; /*0 livre 1 foguete 2 heli inimigo 3 tiro de torre*/
static int fly_x[MAX_FLY], fly_y[MAX_FLY], fly_t[MAX_FLY];
/* tiro e bomba */
static int shot_on, shot_x, shot_y;
static int bomb_on, bomb_x, bomb_y, bomb_vy;

/* ---------------- terreno (colunas de 4 px) ---------------- */
static const signed char hill_tab[16] =
 {0,-8,-16,-24,-30,-24,-16,-8,0,8,14,8,0,-10,-18,-10};
static int ground_raw(int c){
 int base;
 if(c<0) c=0;
 if(c>=WORLD_COLS) c=WORLD_COLS-1;
 if(c<40)       base=156+hill_tab[c&15];
 else if(c<80)  base=148+hill_tab[(c+5)&15];
 else if(c<125) base=164+hill_tab[(c>>1)&15]/2;      /* caverna apertada */
 else if(c<165){ base=172; if((c%6)==2) base=136;    /* cidade alta */
                 if((c%6)==3) base=136; }
 else if(c<215) base=162+hill_tab[(c>>1)&15]/2;      /* caverna 2, mais apertada */
 else           base=170;                            /* tesouro e base */
 if(base>180) base=180;
 if(base<104) base=104;
 return base;
}
static int ceil_raw(int c){
 if(c>=80 && c<125)  return 70+hill_tab[(c>>1)&15]/2;
 if(c>=165 && c<215) return 76+hill_tab[((c>>1)+3)&15]/2;
 return -1;
}
static int ground_top(int c);
static int ceil_bot(int c);
static void draw_column(int sx_col, int wcol){
 int x=sx_col*4, g=ground_top(wcol), ce=ceil_bot(wcol);
 rect_fast(x,HUD_H,4,192-HUD_H,COL_BLUE);
 if(ce>=0) rect_fast(x,HUD_H,4,ce-HUD_H+1,COL_GREEN);
 rect_fast(x,g,4,192-g,COL_GREEN);
 rect_fast(x,g,4,2,COL_YELLOW);
 if(ce>=0) rect_fast(x,ce-1,4,2,COL_YELLOW);
}
static unsigned char ground_arr[WORLD_COLS];
static unsigned char ceil_arr[WORLD_COLS]; /* 255 = sem teto */
static int ground_top(int c){
 if(c<0) c=0; if(c>=WORLD_COLS) c=WORLD_COLS-1;
 return ground_arr[c];
}
static int ceil_bot(int c){
 if(c<0||c>=WORLD_COLS) return -1;
 return ceil_arr[c]==255?-1:ceil_arr[c];
}
static void build_terrain(void){
 int c;
 for(c=0;c<WORLD_COLS;c++){
  int ce=ceil_raw(c);
  ground_arr[c]=(unsigned char)ground_raw(c);
  ceil_arr[c]=(unsigned char)(ce<0?255:ce);
 }
}
/* repinta fundo sob um retangulo (apagar entidade) */
static void repaint_bg(int x,int y,int w,int h){
 int c, x0, g, ce, top, bot;
 if(y<HUD_H){ h-=HUD_H-y; y=HUD_H; }
 if(h<=0||w<=0) return;
 { int sky=1;
   for(c=x/4;c<=(x+w-1)/4;c++){
    if(c<0||c>31) continue;
    if(y+h>ground_top(scroll_col+c)) sky=0;
    if(ceil_bot(scroll_col+c)>=0 && y<=ceil_bot(scroll_col+c)) sky=0;
   }
   if(sky){ rect_fast(x,y,w,h,COL_BLUE); return; }
 }
 for(c=x/4;c<=(x+w-1)/4;c++){
  if(c<0||c>31) continue;
  x0=c*4; g=ground_top(scroll_col+c); ce=ceil_bot(scroll_col+c);
  top=y; bot=y+h-1; if(bot>191) bot=191;
  rect_fast(x0,top,4,bot-top+1,COL_BLUE);
  if(ce>=0 && top<=ce)
   rect_fast(x0,top,4,(ce<bot?ce:bot)-top+1,COL_GREEN);
  if(bot>=g)
   rect_fast(x0,(g>top?g:top),4,bot-(g>top?g:top)+1,COL_GREEN);
  if(g>=top && g<=bot) rect_fast(x0,g,4,2,COL_YELLOW);
  if(ce>=0 && ce-1>=top && ce<=bot) rect_fast(x0,ce-1,4,2,COL_YELLOW);
 }
}

/* ---------------- sprites originais (strings) ---------------- */
static void draw_spr(int x,int y,const char *const *rows,int h){
 int r,c,c0; const char *row; char ch;
 for(r=0;r<h;r++){ row=rows[r]; c=0;
  while(row[c]){
   ch=row[c];
   if(ch=='.'){ c++; continue; }
   c0=c; while(row[c]==ch) c++;
   rect_fast(x+c0,y+r,c-c0,1,
     ch=='Y'?COL_YELLOW:ch=='R'?COL_RED:ch=='G'?COL_GREEN:COL_BLUE);
  } }
}
static const char *const spr_ship[] = {   /* helicoptero, rotor A */
 "YYYYYYYYYYYYYY",
 "......YY......",
 "....YYYYYY....",
 "..YYYYYYYYYYR.",
 ".RRYYYYYYYYYY.",
 "..YYYYYYYY....",
 "....Y....Y...." };
static const char *const spr_ship_b[] = { /* helicoptero, rotor B */
 "...YYYYYYYY...",
 "......YY......",
 "....YYYYYY....",
 "..YYYYYYYYYYR.",
 ".RRYYYYYYYYYY.",
 "..YYYYYYYY....",
 "....Y....Y...." };
static const char *const spr_rocket[] = {
 "..R..",".RRR.",".RYR.",".RRR.",".RRR.",".RRR.",
 "RRRRR","R...R","Y...Y" };
static const char *const spr_ufo[] = {  /* helicoptero inimigo */
 "RRRRRRRRRRRR.",
 ".....RR......",
 "..RRRRRRRRR..",
 ".RRRRRRRRRRR.",
 "..RRR..RR...." };
static const char *const spr_treasure[] = { /* bau do tesouro */
 ".YYYYYYYYYY.",
 "YRRYYYYYYRRY",
 "YYYYYRRYYYYY",
 "YRRYYYYYYRRY",
 ".YYYYYYYYYY." };
static const char *const spr_turret[] = {   /* torre antiaerea */
 "....RR......",
 "...RRR......",
 "..RRRRRR....",
 ".RRYYYYRR...",
 "RRYYYYYYRR..",
 "RRRRRRRRRR.." };
static const char *const spr_tank[] = {
 ".RRRRRR.",
 "RYYYYYYR",
 "RYR..RYR",
 "RYYYYYYR",
 ".RRRRRR." };
static const char *const spr_base[] = {
 "......YY......",
 ".....YYYY.....",
 "....YRRRRY....",
 "...YRRRRRRY...",
 "..YYRRRRRRYY..",
 ".YYYYYYYYYYYY.",
 "YYYYYYYYYYYYYY" };

static void draw_objects_from(int min_sx){
 int i, sx;
 for(i=0;i<obj_n;i++){
  if(!obj_alive[i]) continue;
  sx=(obj_col[i]-scroll_col)*4;
  if(sx<min_sx||sx>127) continue;
  if(obj_type[i]==1)
   draw_spr(sx,ground_top(obj_col[i])-5,spr_tank,5);
  else if(obj_type[i]==2)
   draw_spr(sx,ground_top(obj_col[i])-9,spr_rocket,9);
  else if(obj_type[i]==4)
   draw_spr(sx,ground_top(obj_col[i])-5,spr_treasure,5);
  else if(obj_type[i]==5)
   draw_spr(sx,ground_top(obj_col[i])-6,spr_turret,6);
  else
   draw_spr(sx,ground_top(obj_col[i])-7,spr_base,7);
 }
}
static void erase_objects(void){
 int i, sx;
 for(i=0;i<obj_n;i++){
  if(!obj_alive[i]) continue;
  sx=(obj_col[i]-scroll_col)*4;
  if(sx<-16||sx>127) continue;
  repaint_bg(sx,ground_top(obj_col[i])-10,16,10);
 }
}
static void draw_flyers(void){
 int i;
 for(i=0;i<MAX_FLY;i++){
  if(fly_kind[i]==1) draw_spr(fly_x[i],fly_y[i],spr_rocket,9);
  else if(fly_kind[i]==2) draw_spr(fly_x[i],fly_y[i],spr_ufo,5);
  else if(fly_kind[i]==3) rect_fast(fly_x[i],fly_y[i],3,2,COL_RED);
 }
}
static void erase_flyers(void){
 int i;
 for(i=0;i<MAX_FLY;i++)
  if(fly_kind[i]) repaint_bg(fly_x[i],fly_y[i],13,10);
}
static void draw_ship(void){
 if(invuln>0 && (frame_no&4)) return;
 /* rotor alterna a cada 4 quadros */
 if(frame_no&4) draw_spr(ship_x,ship_y,spr_ship_b,7);
 else draw_spr(ship_x,ship_y,spr_ship,7);
}
static void draw_shots(void){
 if(shot_on) rect_fast(shot_x,shot_y,4,1,COL_YELLOW);
 if(bomb_on) rect_fast(bomb_x,bomb_y,2,2,COL_RED);
}
static void erase_shots(void){
 if(shot_on) repaint_bg(shot_x,shot_y,4,1);
 if(bomb_on) repaint_bg(bomb_x,bomb_y,2,2);
}
static void erase_all_entities(void){
 erase_shots(); erase_flyers(); erase_objects();
 repaint_bg(ship_x,ship_y,14,7);
}
static void draw_all_entities(void){
 draw_objects_from(-16); draw_flyers(); draw_shots(); draw_ship();
}

extern void shift_playfield(void);
#asm
_shift_playfield:
    ld hl,$8000+14*32+1
    ld de,$8000+14*32
    ld b,178
shift_row:
    push bc
    push hl
    push de
    ld bc,31
    ldir
    pop de
    pop hl
    ld bc,32
    add hl,bc
    ex de,hl
    add hl,bc
    ex de,hl
    pop bc
    djnz shift_row
    ret
#endasm
/* desloca playfield 1 byte (4 px) a esquerda, desenha coluna nova */
static void scroll_one_column(void){
 /* objetos do solo deslocam junto com a VRAM: nao apagar */
 erase_shots(); erase_flyers();
 repaint_bg(ship_x,ship_y,14,7);
 shift_playfield();
 scroll_col++;
 { int i; for(i=0;i<MAX_FLY;i++) if(fly_kind[i]) fly_x[i]-=4;
   if(shot_on) shot_x-=4;
   if(bomb_on) bomb_x-=4; }
 draw_column(31,scroll_col+31);
 draw_objects_from(108);   /* so o que entra pela direita */
 draw_flyers(); draw_shots(); draw_ship();
}

/* ---------------- HUD ---------------- */
static int hud_score,hud_lives,hud_fuel,hud_lap;
static void mirror_score(void){
 volatile unsigned char *sa=(volatile unsigned char *)0x0123;
 volatile unsigned char *sb=(volatile unsigned char *)0x0124;
 *sa=(unsigned char)(score/10>255?255:score/10);
 *sb=(unsigned char)(hi_score/10>255?255:hi_score/10);
}
static void draw_hud(int force){
 if(force){
  rect_fast(0,0,128,HUD_H,COL_BLUE);
  draw_text(2,2,"PTS",COL_YELLOW,1);
  draw_text(52,2,"FUEL",COL_YELLOW,1);
  draw_text(104,2,"V",COL_YELLOW,1);
  hud_score=hud_lives=hud_fuel=hud_lap=-1;
 }
 if((int)score!=hud_score){ hud_score=(int)score;
  rect_fast(16,2,20,5,COL_BLUE); draw_num(16,2,score,5,COL_YELLOW);
  mirror_score(); }
 if(lives!=hud_lives){ hud_lives=lives;
  rect_fast(110,2,16,5,COL_BLUE); draw_num(110,2,(unsigned)lives,1,COL_RED); }
 if(lap!=hud_lap){ hud_lap=lap;
  rect_fast(116,8,12,5,COL_BLUE); draw_text(116,8,"L",COL_YELLOW,1);
  draw_num(120,8,(unsigned)lap,1,COL_YELLOW); }
 if(fuel!=hud_fuel){ hud_fuel=fuel;
  rect_fast(70,2,32,5,COL_BLUE);
  rect_fast(70,2,32,5,COL_RED);
  if(fuel>0) rect_fast(70,2,fuel*32/100,5,
                       fuel>25?COL_GREEN:COL_YELLOW); }
}

static void add_score(int p){
 score=(unsigned int)((int)score+p);
 if(score>60000U) score=60000U;
 if(!extra_given && score>=10000U){ extra_given=1; lives++; }
}

/* ---------------- mundo / volta ---------------- */
static void setup_lap(void){
 int i, c;
 obj_n=0;
 /* tanques a cada ~24 colunas */
 for(c=18;c<WORLD_COLS-16 && obj_n<MAX_OBJ;c+=24){
  obj_type[obj_n]=1; obj_col[obj_n]=c; obj_alive[obj_n]=1; obj_n++;
 }
 /* foguetes no solo */
 for(c=30;c<WORLD_COLS-20 && obj_n<MAX_OBJ;c+=19){
  if(ceil_bot(c)>=0) continue;
  obj_type[obj_n]=2; obj_col[obj_n]=c+3; obj_alive[obj_n]=1; obj_n++;
 }
 /* torres antiaereas fora das cavernas */
 for(c=48;c<WORLD_COLS-34 && obj_n<MAX_OBJ-2;c+=36){
  if(ceil_bot(c)>=0) continue;
  obj_type[obj_n]=5; obj_col[obj_n]=c; obj_alive[obj_n]=1; obj_n++;
 }
 obj_type[obj_n]=4; obj_col[obj_n]=WORLD_COLS-24;  /* tesouro */
 obj_alive[obj_n]=1; obj_n++;
 obj_type[obj_n]=3; obj_col[obj_n]=WORLD_COLS-12;  /* base */
 obj_alive[obj_n]=1; obj_n++;
 for(i=0;i<MAX_FLY;i++) fly_kind[i]=0;
 shot_on=0; bomb_on=0;
}
static void draw_scene(void){
 int c;
 for(c=0;c<32;c++) draw_column(c,scroll_col+c);
 draw_objects_from(-16); draw_flyers(); draw_shots(); draw_ship();
 draw_hud(1);
}
static void respawn(void){
 ship_x=16; ship_y=70; invuln=60;
 shot_on=0; bomb_on=0;
 if(fuel<40) fuel=40;
}
static void die(void){
 deaths++; lives--; sfx_start(3);
 erase_all_entities();
 draw_spr(ship_x-2,ship_y-2,spr_ufo,5);
 { int i; for(i=0;i<20;i++){ frame_wait(); sfx_tick(1); } }
 if(lives>0){
  if(scroll_col>8) scroll_col-=8; else scroll_col=0;
  respawn(); draw_scene();
 }
}

/* colisao ponto com objeto do solo; devolve indice ou -1 */
static int hit_ground_obj(int px,int py){
 int i, sx, gy;
 for(i=0;i<obj_n;i++){
  if(!obj_alive[i]) continue;
  sx=(obj_col[i]-scroll_col)*4;
  gy=ground_top(obj_col[i]);
  if(px>=sx && px<sx+14 && py>=gy-10 && py<gy) return i;
 }
 return -1;
}
static void destroy_obj(int i){
 obj_alive[i]=0; kills++;
 repaint_bg((obj_col[i]-scroll_col)*4,
            ground_top(obj_col[i])-10,16,10);
 if(obj_type[i]==1){ add_score(150); fuel+=30; if(fuel>100) fuel=100;
  sfx_start(4); }
 else if(obj_type[i]==2){ add_score(50); sfx_start(3); }
 else if(obj_type[i]==4){ add_score(1000); treasure_hits++;
  sfx_start(5); }
 else if(obj_type[i]==5){ add_score(100); sfx_start(3); }
 else { add_score(800); base_hits++; sfx_start(5); }
}

static int overlap(int ax,int ay,int aw,int ah,
                   int bx,int by,int bw,int bh){
 if(ax+aw<=bx) return 0;
 if(bx+bw<=ax) return 0;
 if(ay+ah<=by) return 0;
 if(by+bh<=ay) return 0;
 return 1;
}

/* ---------------- jogo ---------------- */
static void play_game(void){
 unsigned int last=ticks;
 int prev=0, fuel_acc=0;
 score=0; lives=3; fuel=100; lap=1; scroll_col=0;
 shots_fired=0; bombs_dropped=0; kills=0; deaths=0; base_hits=0;
 treasure_hits=0;
 extra_given=0; invuln=60; fire_cd=0; ufo_timer=200; scroll_acc=0;
 game_state=1;
 build_terrain(); setup_lap(); respawn(); fuel=100; draw_scene();
 while(lives>0){
  unsigned int now=ticks;
  int dt=(int)((now-last)/12U);
  int input, i, speed;
  if(dt<1) dt=1;
  if(dt>3) dt=3;
  last=now;
  frame_no++;
  input=read_input();
  /* apagar entidades nas posicoes antigas */
  erase_shots(); erase_flyers();
  repaint_bg(ship_x,ship_y,14,7);
  /* nave */
  if(input&MOVE_UP) ship_y-=2*dt;
  if(input&MOVE_DOWN) ship_y+=2*dt;
  if(input&MOVE_LEFT) ship_x-=1*dt;
  if(input&MOVE_RIGHT) ship_x+=1*dt;
  if(ship_x<4) ship_x=4;
  if(ship_x>72) ship_x=72;
  if(ship_y<HUD_H+2) ship_y=HUD_H+2;
  if(ship_y>180) ship_y=180;
  if(invuln>0) invuln-=dt;
  if(fire_cd>0) fire_cd-=dt;
  /* fogo: tiro + bomba */
  if((input&MOVE_FIRE) && !(prev&MOVE_FIRE) && fire_cd<=0){
   if(!shot_on){ shot_on=1; shot_x=ship_x+14; shot_y=ship_y+4;
    shots_fired++; }
   if(!bomb_on){ bomb_on=1; bomb_x=ship_x+10; bomb_y=ship_y+7;
    bomb_vy=1; bombs_dropped++; }
   fire_cd=10; sfx_start(1);
  }
  prev=input;
  /* rolagem: base por volta, direita acelera, esquerda freia */
  speed=5+lap;
  if(input&MOVE_RIGHT) speed+=3;
  if(input&MOVE_LEFT) speed-=2;
  if(speed<1) speed=1;
  scroll_acc+=speed*dt;
  while(scroll_acc>=12){ scroll_acc-=12; scroll_one_column(); }
  /* fim do trecho: nova volta mais rapida */
  if(scroll_col>=WORLD_COLS-32){
   lap++; scroll_col=0; setup_lap();
   fuel+=30; if(fuel>100) fuel=100;
   draw_scene();
  }
  /* combustivel drena */
  fuel_acc+=dt;
  if(fuel_acc>=11){ fuel_acc=0; if(fuel>0) fuel--; }
  if(fuel<=0){ die(); if(lives<=0) break; continue; }
  /* tiro */
  if(shot_on){
   shot_x+=6*dt;
   i=hit_ground_obj(shot_x+3,shot_y);
   if(i>=0){ destroy_obj(i); shot_on=0; }
   else if(shot_x>124) shot_on=0;
   else {
    int f;
    for(f=0;f<MAX_FLY;f++)
     if(fly_kind[f] && overlap(shot_x,shot_y,4,1,
                               fly_x[f],fly_y[f],12,9)){
      add_score(fly_kind[f]==2?100:50); kills++;
      repaint_bg(fly_x[f],fly_y[f],13,10);
      fly_kind[f]=0; shot_on=0; sfx_start(3); break;
     }
   }
  }
  /* bomba em arco */
  if(bomb_on){
   bomb_x+=3*dt; bomb_y+=bomb_vy*dt;
   if((frame_no&3)==0 && bomb_vy<4) bomb_vy++;
   i=hit_ground_obj(bomb_x+1,bomb_y+1);
   if(i>=0){ destroy_obj(i); bomb_on=0; }
   else if(bomb_y>=ground_top(scroll_col+(bomb_x>>2))-1){
    repaint_bg(bomb_x,bomb_y,2,2); bomb_on=0; sfx_start(3);
   }
   else if(bomb_x>126) bomb_on=0;
  }
  /* foguetes decolam quando a nave se aproxima */
  for(i=0;i<obj_n;i++){
   int sx;
   if(!obj_alive[i] || obj_type[i]!=2) continue;
   sx=(obj_col[i]-scroll_col)*4;
   if(sx>ship_x+10 && sx<ship_x+44){
    int f;
    for(f=0;f<MAX_FLY;f++) if(!fly_kind[f]){
     fly_kind[f]=1; fly_x[f]=sx; fly_y[f]=ground_top(obj_col[i])-9;
     fly_t[f]=0; obj_alive[i]=0;
     repaint_bg(sx,fly_y[f],13,10);
     break;
    }
   }
  }
  /* torres antiaereas atiram quando o helicoptero esta a vista */
  if((frame_no%80)==0){
   for(i=0;i<obj_n;i++){
    int sx;
    if(!obj_alive[i] || obj_type[i]!=5) continue;
    sx=(obj_col[i]-scroll_col)*4;
    if(sx>ship_x+16 && sx<120){
     int f;
     for(f=0;f<MAX_FLY;f++) if(!fly_kind[f]){
      fly_kind[f]=3; fly_x[f]=sx+2;
      fly_y[f]=ground_top(obj_col[i])-8; fly_t[f]=0;
      break;
     }
     break;
    }
   }
  }
  /* helicopteros inimigos periodicos */
  ufo_timer-=dt;
  if(ufo_timer<=0){
   int f; ufo_timer=260-lap*20; if(ufo_timer<110) ufo_timer=110;
   for(f=0;f<MAX_FLY;f++) if(!fly_kind[f]){
    fly_kind[f]=2; fly_x[f]=116; fly_y[f]=34+((frame_no*7)%60);
    fly_t[f]=0; break;
   }
  }
  /* voadores */
  for(i=0;i<MAX_FLY;i++){
   if(!fly_kind[i]) continue;
   fly_t[i]+=dt;
   if(fly_kind[i]==1){ fly_y[i]-=2*dt; fly_x[i]-=1*dt; }
   else if(fly_kind[i]==3){ fly_y[i]-=3*dt; fly_x[i]-=2*dt; }
   else { fly_x[i]-=2*dt;
          fly_y[i]+=((fly_t[i]>>3)&1)?1:-1; }
   if(fly_x[i]<-12||fly_y[i]<HUD_H) fly_kind[i]=0;
  }
  /* tesouro: coletar voando baixo sobre o bau (1000 pontos) */
  for(i=0;i<obj_n;i++){
   int sx;
   if(!obj_alive[i] || obj_type[i]!=4) continue;
   sx=(obj_col[i]-scroll_col)*4;
   if(overlap(ship_x,ship_y,14,7,sx,ground_top(obj_col[i])-6,12,6))
    destroy_obj(i);
  }
  /* colisoes da nave */
  if(invuln<=0){
   int c=scroll_col+((ship_x+7)>>2);
   int dead=0;
   if(ship_y+6>=ground_top(c)) dead=1;
   if(ceil_bot(c)>=0 && ship_y<=ceil_bot(c)) dead=1;
   if(hit_ground_obj(ship_x+12,ship_y+4)>=0) dead=1;
   for(i=0;i<MAX_FLY;i++)
    if(fly_kind[i] && overlap(ship_x,ship_y,13,6,
                              fly_x[i],fly_y[i],11,8)) dead=1;
   if(dead){ die(); if(lives<=0) break; continue; }
  }
  if(objects_dirty || (ship_y>110 && (frame_no&3)==0)){
   draw_objects_from(-16); objects_dirty=0; }
  draw_flyers(); draw_shots(); draw_ship();
  draw_hud(0);
  sfx_tick(dt);
  frame_wait();
 }
 game_state=2;
 if(score>hi_score) hi_score=score;
 mirror_score();
}

/* ---------------- telas ---------------- */
static int wait_start(void){
 int prev=read_input();
 for(;;){
  int input=read_input();
  if((input&MOVE_FIRE) && !(prev&MOVE_FIRE)){
   control_joystick_mode=input_fire_joy?1:0;
   return 1;
  }
  prev=input;
  frame_wait();
 }
}
static void title_screen(void){
 int c;
 game_state=0;
 score=0; lives=3; fuel=100; lap=1; scroll_col=6;
 build_terrain(); setup_lap(); ship_x=20; ship_y=64; invuln=0;
 for(c=0;c<32;c++) draw_column(c,scroll_col+c);
 rect_fast(0,0,128,HUD_H,COL_BLUE);
 draw_text_c(22,"SUPER COBRA",COL_YELLOW,2);
 draw_spr(56,44,spr_ship,7);
 draw_spr(16,138,spr_tank,5);
 draw_spr(96,134,spr_treasure,5);
 draw_spr(88,36,spr_ufo,5);
 draw_text_c(62,"HELICOPTERO DE COMBATE",COL_YELLOW,1);
 draw_text_c(74,"TIRO E BOMBA NO FOGO",COL_YELLOW,1);
 draw_text_c(86,"TANQUES DAO COMBUSTIVEL",COL_YELLOW,1);
 draw_text_c(98,"CAVERNAS APERTADAS",COL_YELLOW,1);
 draw_text_c(110,"PEGUE O TESOURO NO FIM",COL_YELLOW,1);
 rect_fast(24,124,80,9,COL_BLUE);
 draw_text_c(126,"M OU FOGO P COMECAR",COL_RED,1);
 if(hi_score>0){ draw_text(44,156,"RECORDE",COL_YELLOW,1);
  draw_num(76,156,hi_score,5,COL_YELLOW); }
 wait_start();
}
static void game_over_screen(void){
 rect_fast(14,60,100,64,COL_BLUE);
 draw_text_c(70,"FIM DE JOGO",COL_RED,2);
 draw_text(38,92,"PONTOS",COL_YELLOW,1);
 draw_num(66,92,score,5,COL_YELLOW);
 draw_text(38,102,"VOLTA",COL_YELLOW,1);
 draw_num(66,102,(unsigned)lap,1,COL_YELLOW);
 draw_text_c(114,"M OU FOGO",COL_YELLOW,1);
 wait_start();
}
#define MC_PLAY    ((volatile unsigned char *)0x0104)
#define MC_PLAYMX  ((volatile unsigned char *)0x0105)
#define MC_HEAD    ((volatile unsigned char *)0x0106)
#define MC_RCRDPT  ((volatile unsigned int *)0x0109)
#define MC_RECORD  ((volatile unsigned char *)0x010B)
#define MC_KEY0    ((volatile unsigned char *)0x011B)
#define MC_JOB     ((volatile unsigned char *)0x0120)
#define MC_SCOREA  ((volatile unsigned char *)0x0123)
#define MC_SCOREB  ((volatile unsigned char *)0x0124)
#define MC_SHAPE0  ((volatile unsigned char *)0x0125)
#define MC_JOBM    ((volatile unsigned char *)0x0130)
#define MC_DSNAM   ((volatile unsigned int *)0x0163)
#define MC_DENAM   ((volatile unsigned int *)0x0165)

static void gaming_mode_init(void)
{
    int i;
    volatile unsigned char *page = (volatile unsigned char *)0x0100;
    for (i = 0; i < 256; i++)
        page[i] = 0xFF;             /* musica/shape/etc. desligados */
    *MC_PLAY = 0x01;
    *MC_PLAYMX = 0x01;
    *MC_HEAD = 0x00;
    *MC_RCRDPT = 0x010B;
    for (i = 0; i < 16; i++)
        MC_RECORD[i] = 0;
    for (i = 0; i < 4; i++)
        MC_KEY0[i] = 0xFF;
    *MC_JOB = 0xC9;                 /* RET */
    *MC_SCOREA = 0;
    *MC_SCOREB = 0;
    *MC_SHAPE0 = 0xFF;
    *MC_JOBM = 0xC9;                /* RET */
    page[0x39] = 0;
    page[0x42] = 0;
    page[0x4B] = 0;
    page[0x5E] = 0;
    *MC_DSNAM = 0x8000;
    *MC_DENAM = 0x8200;
}


int main(void){
 hi_score=0;
 __asm__("\tdi\n");
 gaming_mode_init();
 z80_outp(0x80,0x98);           /* MC6847 CG6, CSS=0 */
 ay_init();
 *(unsigned char *)0x0038=0xC3;
 *(unsigned int *)0x0039=(unsigned int)tick_isr;
 ticks=0; next_frame=0;
 __asm__("\tei\n");
 for(;;){
  title_screen();
  play_game();
  game_over_screen();
 }
 return 0;
}
