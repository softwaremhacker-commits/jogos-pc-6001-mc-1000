/*
 * MOSQUITO MC-1000 - conversao homebrew para o CCE MC-1000
 * ---------------------------------------------------------
 * Sequencia 12 do conjunto "Jogos PC 6001 - MC 1000". Recriacao
 * ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000), a partir
 * da descricao catalogada do jogo de revista Micom Basic
 * (jan/1985) para o NEC PC-6001 (Mode 1, Page 2): mover a lata
 * de spray, borrifar mosquitos, 20 tiros por fase, fases
 * sucessivas e obstaculos que bloqueiam o spray. Nenhum codigo,
 * grafico, texto ou som do original foi copiado; sala, desenhos,
 * regras de apoio (cota por fase, picadas, bonus) e sons sao
 * originais, feitos para o hardware do MC-1000.
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo para a sala: azul da parede da noite e da janela,
 *    amarelo do assoalho, da lua e dos mosquitos, vermelho da
 *    lata e do tapete, verde do abajur, das prateleiras e do HUD.
 *    O CSS=1 (buff/ciano/magenta/laranja) tiraria o azul da
 *    noite e o verde dos moveis.
 *  - Desenho incremental: sala desenhada uma vez por fase; lata
 *    e mosquitos com save-under (bytes da VRAM sob o sprite
 *    guardados antes de desenhar e restaurados ao apagar);
 *    particulas do spray apagadas repintando a cor do fundo.
 *    Nada de apagar a tela toda a cada quadro.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados, M/espaco borrifa).
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Regras desta versao: a lata move-se em 4 direcoes e borrifa
 * para cima num cone; cada aperto do fogo gasta 1 dos 20 tiros
 * da fase. Mosquito dentro do cone cai (100 pontos), salvo se
 * um obstaculo (abajur, prateleira, quadro) estiver entre o
 * bico e ele - as particulas tambem morrem no obstaculo.
 * Cumprir a cota da fase avanca de fase (bonus de 50 por tiro
 * restante); acabar os tiros sem a cota, ou levar 3 picadas
 * (mosquito que mergulha na lata ou escapa pelo assoalho),
 * encerra a partida.
 */

#include <stdint.h>
#include <string.h>
#include <arch/z80.h>

#define MOVE_RIGHT 1
#define MOVE_LEFT  2
#define MOVE_DOWN  4
#define MOVE_UP    8
#define MOVE_FIRE  16

#define COL_GREEN   0
#define COL_YELLOW  1
#define COL_BLUE    2
#define COL_RED     3

#define HUD_H       14
#define CAN_W       12
#define CAN_H       18
#define MOSQ_W      12
#define MOSQ_H      8
#define MAX_MOSQ    6
#define MAX_PART    36
#define SHOTS_PHASE 20
#define SPRAY_RANGE 84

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
    {' ', {0,0,0,0,0}},
    {'0', {7,5,5,5,7}}, {'1', {2,6,2,2,7}}, {'2', {7,1,7,4,7}},
    {'3', {7,1,3,1,7}}, {'4', {5,5,7,1,1}}, {'5', {7,4,7,1,7}},
    {'6', {7,4,7,5,7}}, {'7', {7,1,2,2,2}}, {'8', {7,5,7,5,7}},
    {'9', {7,5,7,1,7}},
    {'A', {2,5,7,5,5}}, {'C', {3,4,4,4,3}},
    {'D', {6,5,5,5,6}}, {'E', {7,4,6,4,7}}, {'F', {7,4,6,4,4}},
    {'G', {3,4,5,5,3}}, {'H', {5,5,7,5,5}}, {'I', {7,2,2,2,7}},
    {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'V', {5,5,5,5,2}}, {'Y', {5,5,2,2,2}}, {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {'U', {5,5,5,5,7}}, {':', {0,2,0,2,0}},
    {'B', {6,5,6,5,6}}, {'J', {7,1,1,5,2}},
    {'K', {5,5,6,5,5}}, {'W', {5,5,7,7,5}},
    {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}},
    {0, {0,0,0,0,0}}
};

static void draw_text(int x, int y, const char *s, unsigned char c, int scale)
{
    int r, col;
    const struct glyph *g;
    for (; *s; s++) {
        g = font;
        while (g->ch && g->ch != *s) g++;
        for (r = 0; r < 5; r++)
            for (col = 0; col < 3; col++)
                if (g->rows[r] & (4 >> col)) {
                    if (scale == 1)
                        plot(x + col, y + r, c);
                    else
                        rect_fast(x + col * scale, y + r * scale,
                             scale, scale, c);
                }
        x += 4 * scale;
    }
}

static int text_w(const char *s, int scale)
{
    return (int)strlen(s) * 4 * scale - scale;
}

static void draw_text_c(int y, const char *s, unsigned char c, int scale)
{
    draw_text((128 - text_w(s, scale)) / 2, y, s, c, scale);
}

static void draw_num(int x, int y, unsigned int value, int digits, unsigned char c)
{
    char buf[6];
    int i;
    for (i = digits - 1; i >= 0; i--) {
        buf[i] = (char)('0' + value % 10);
        value /= 10;
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
}

static const unsigned char spr_can[] = { 0x00,0x00,0x3C,0x28,0x00,0x00,0x00,0x00,0xFF,0xAA,0x00,0x00,0x00,0x00,0xFF,0x96,0x00,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x0F,0x0D,0xFF,0x55,0xF0,0x70,0x0F,0x0D,0xFF,0xFF,0xF0,0x70,0x0F,0x0D,0xFF,0xD7,0xF0,0x70,0x0F,0x0D,0xFF,0xFF,0xF0,0x70,0x0F,0x0D,0xFF,0x55,0xF0,0x70,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x0F,0x0C,0xFF,0x00,0xF0,0x30,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x03,0x02,0xFF,0xAA,0xC0,0x80,0x0F,0x0A,0xFF,0xAA,0xF0,0xA0 }; /* 12x18 wb=3 */
static const unsigned char spr_mosq_a[] = { 0x3C,0x00,0x00,0x00,0x3C,0x00,0x0F,0x00,0x00,0x00,0xF0,0x00,0x03,0x00,0xFF,0x55,0xC0,0x00,0x00,0x00,0xFF,0x7D,0x00,0x00,0x33,0x11,0xFF,0x55,0xCC,0x44,0x0C,0x04,0xC3,0x41,0x30,0x10,0x30,0x10,0xC3,0x41,0x0C,0x04,0x00,0x00,0xC3,0x41,0x00,0x00 }; /* 12x8 wb=3 */
static const unsigned char spr_mosq_b[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0xFF,0x55,0xC0,0x00,0x3F,0x01,0xFF,0xF4,0xC0,0x00,0xF3,0x01,0xFC,0x54,0xF0,0x00,0x33,0x11,0xFF,0x55,0xCC,0x44,0x0C,0x04,0xC3,0x41,0x30,0x10,0x30,0x10,0xC3,0x41,0x0C,0x04,0x00,0x00,0xC3,0x41,0x00,0x00 }; /* 12x8 wb=3 */

static void blit_sprite(int x, int y, int wb, int h,
                        const unsigned char *spr, int mirror);
#asm
_blit_sprite:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; mirror
    ld (bs_mirror),a
    ld l,(ix+6)         ; spr
    ld h,(ix+7)
    ld (bs_spr),hl
    ld a,(ix+8)         ; h
    ld (bs_h),a
    ld a,(ix+10)        ; wb
    ld (bs_wb),a
    ld l,(ix+12)        ; y
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(ix+14)        ; x
    ld b,a
    srl a
    srl a
    ld e,a
    ld d,0
    add hl,de
    ld (bs_dst),hl
    ld a,b
    and 3
    add a,a
    ld (bs_shift),a
    pop ix
bs_row:
    xor a
    ld (bs_pm),a
    ld (bs_pd),a
    ld (bs_col),a
bs_col_loop:
    xor a
    ld (bs_m),a
    ld (bs_d),a
    ld a,(bs_col)
    ld b,a
    ld a,(bs_wb)
    cp b
    jr z,bs_have
    jr c,bs_have
    ld a,(bs_mirror)
    or a
    jr z,bs_idx_ok
    ld a,(bs_wb)
    dec a
    sub b
    ld b,a
bs_idx_ok:
    ld a,b
    add a,a
    ld e,a
    ld d,0
    ld hl,(bs_spr)
    add hl,de
    ld a,(hl)
    ld (bs_m),a
    inc hl
    ld a,(hl)
    ld (bs_d),a
    ld a,(bs_mirror)
    or a
    jr z,bs_have
    ld a,(bs_m)
    call bs_mirror_byte
    ld (bs_m),a
    ld a,(bs_d)
    call bs_mirror_byte
    ld (bs_d),a
bs_have:
    ld a,(bs_shift)
    or a
    jr z,bs_noshift
    ld b,a
    ld a,(bs_m)
    call bs_shr
    ld c,a
    ld a,(bs_shift)
    ld b,a
    ld a,8
    sub b
    ld b,a
    ld a,(bs_pm)
    call bs_shl
    or c
    ld (bs_om),a
    ld a,(bs_shift)
    ld b,a
    ld a,(bs_d)
    call bs_shr
    ld c,a
    ld a,(bs_shift)
    ld b,a
    ld a,8
    sub b
    ld b,a
    ld a,(bs_pd)
    call bs_shl
    or c
    ld (bs_od),a
    jr bs_write
bs_noshift:
    ld a,(bs_m)
    ld (bs_om),a
    ld a,(bs_d)
    ld (bs_od),a
bs_write:
    ld a,(bs_om)
    or a
    jr z,bs_next
    ld hl,(bs_dst)
    ld a,(bs_col)
    ld e,a
    ld d,0
    add hl,de
    ld a,(bs_om)
    cpl
    and (hl)
    ld b,a
    ld a,(bs_od)
    or b
    ld (hl),a
bs_next:
    ld a,(bs_m)
    ld (bs_pm),a
    ld a,(bs_d)
    ld (bs_pd),a
    ld a,(bs_col)
    inc a
    ld (bs_col),a
    ld b,a
    ld a,(bs_wb)
    cp b
    jp nc,bs_col_loop
    ld hl,(bs_spr)
    ld a,(bs_wb)
    add a,a
    ld e,a
    ld d,0
    add hl,de
    ld (bs_spr),hl
    ld hl,(bs_dst)
    ld de,32
    add hl,de
    ld (bs_dst),hl
    ld a,(bs_h)
    dec a
    ld (bs_h),a
    jp nz,bs_row
    ret
bs_mirror_byte:
    ld b,a
    srl a
    srl a
    and $33
    ld c,a
    ld a,b
    sla a
    sla a
    and $CC
    or c
    rlca
    rlca
    rlca
    rlca
    ret
bs_shr:
    srl a
    djnz bs_shr
    ret
bs_shl:
    sla a
    djnz bs_shl
    ret
bs_dst: dw 0
bs_spr: dw 0
bs_wb: db 0
bs_h: db 0
bs_shift: db 0
bs_mirror: db 0
bs_col: db 0
bs_m: db 0
bs_d: db 0
bs_pm: db 0
bs_pd: db 0
bs_om: db 0
bs_od: db 0
#endasm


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

/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Ruido no canal C: spray e queda.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
#define AY_MIXER 0x5C

static int sfx_frames;
static int sfx_kind; /*1 spray 2 queda 3 picada 4 fase 5 fim 6 bloqueio*/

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

static void ay_init(void)
{
    ay_write(7, AY_MIXER);
    ay_tone(0, 0, 0);
    ay_tone(1, 0, 0);
    ay_tone(2, 0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
}

static void sound_off(void)
{
    ay_tone(0, 0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
}

static void sfx_start(int kind)
{
    sfx_kind = kind;
    sfx_frames = (kind == 1) ? 18 : (kind == 2) ? 16 :
                 (kind == 3) ? 30 : (kind == 4) ? 54 :
                 (kind == 5) ? 66 : 8;
}

static void sfx_tick(int dt)
{
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
    } else if (sfx_kind == 1) {
        ay_noise(5, 11);                               /* spray */
        ay_tone(0, 900, 4);
    } else if (sfx_kind == 2) {
        ay_tone(0, 160 + (16 - sfx_frames) * 36, 12);  /* queda */
        ay_noise(10, 7);
    } else if (sfx_kind == 3) {
        ay_tone(0, 110 + (30 - sfx_frames) * 9, 12);   /* picada */
    } else if (sfx_kind == 4) {
        ay_tone(0, 255 - ((54 - sfx_frames) / 10) * 36, 11);
    } else if (sfx_kind == 5) {
        ay_tone(0, 180 + ((66 - sfx_frames) / 11) * 45, 11);
    } else {
        ay_tone(0, 640, 9);                            /* bloqueio */
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int game_state;                 /* 0 titulo 1 jogo 2 fim */
int can_x, can_y;
unsigned int score;
int phase_no;
int shots_left;
int kills_phase;
int quota;
int hearts;
int spray_active;
int shots_fired;
int kills_total;
int blocked_count;
int mosquitoes_active;
int spawn_timer;
int mosq_x[MAX_MOSQ], mosq_y[MAX_MOSQ], mosq_alive[MAX_MOSQ];
int mosq_vx[MAX_MOSQ], mosq_mode[MAX_MOSQ], mosq_base_y[MAX_MOSQ];

static unsigned int hi_score;
static int frame_no;
static int spray_timer;
static int spray_cool;
static int invuln_timer;
static int banner_timer;
static int game_over_flag;
static unsigned int rng_state;
static int mosq_t[MAX_MOSQ], mosq_dive_t[MAX_MOSQ];
static int part_x[MAX_PART], part_y[MAX_PART];
static int part_vx[MAX_PART], part_vy[MAX_PART];
static int part_on[MAX_PART];
static unsigned char part_col[MAX_PART];

static unsigned int rand16(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (rng_state >> 8) & 0xFF;
}

/* save-under: slot 0 = lata, slots 1..6 = mosquitos */
#define NSAVE (1 + MAX_MOSQ)
static unsigned char buf_can[4 * CAN_H];
static unsigned char buf_mosq[MAX_MOSQ * 4 * MOSQ_H];
static unsigned char *save_buf[NSAVE] = {
    buf_can, buf_mosq, buf_mosq + 32, buf_mosq + 64,
    buf_mosq + 96, buf_mosq + 128, buf_mosq + 160
};
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_on[NSAVE];

static void save_under(int slot, int x, int y, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 28) bx = 28;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y;
    save_h[slot] = (unsigned char)h;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < h; r++, src += 32, dst += 4)
        memcpy(dst, src, 4);
}

static void restore_under(int slot)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = save_buf[slot];
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += 4)
        memcpy(dst, src, 4);
}

/* ---------------- sala e obstaculos ----------------
 * Quatro arranjos de obstaculos que se repetem com fases mais
 * rapidas. Cada obstaculo e um retangulo (abajur pendurado,
 * prateleira ou quadro) que bloqueia o cone e as particulas. */
static const signed char obst_layout[4][3][4] = {
    {{54, 36, 20, 12}, {6, 62, 28, 8}, {94, 62, 28, 8}},
    {{14, 32, 20, 12}, {88, 54, 34, 8}, {52, 78, 24, 10}},
    {{4, 44, 30, 8}, {94, 44, 30, 8}, {54, 70, 20, 12}},
    {{8, 70, 26, 14}, {88, 34, 20, 12}, {46, 52, 36, 8}}
};
static const unsigned char obst_col[3] = {
    COL_GREEN, COL_RED, COL_YELLOW
};

static int point_in_obstacle(int x, int y)
{
    int i;
    const signed char (*lay)[4] =
        obst_layout[(phase_no - 1) & 3];
    for (i = 0; i < 3; i++)
        if (x >= lay[i][0] && x < lay[i][0] + lay[i][2] &&
            y >= lay[i][1] && y < lay[i][1] + lay[i][3])
            return 1;
    return 0;
}

/* cor do fundo em (x,y): repinta particulas e confere a cena */
static unsigned char bg_color_at(int x, int y)
{
    int i;
    const signed char (*lay)[4] =
        obst_layout[(phase_no - 1) & 3];
    if (y < HUD_H)
        return COL_BLUE;
    for (i = 0; i < 3; i++)
        if (x >= lay[i][0] && x < lay[i][0] + lay[i][2] &&
            y >= lay[i][1] && y < lay[i][1] + lay[i][3]) {
            if (x == lay[i][0] || y == lay[i][1] ||
                x == lay[i][0] + lay[i][2] - 1 ||
                y == lay[i][1] + lay[i][3] - 1)
                return COL_BLUE;
            if (((x - lay[i][0]) & 7) == 3)
                return COL_BLUE;
            return obst_col[i];
        }
    for (i = 0; i < 3; i++)                          /* fio do abajur */
        if (lay[i][3] >= 12 && x == lay[i][0] + lay[i][2] / 2 &&
            y >= HUD_H && y < lay[i][1])
            return COL_YELLOW;
    if (x >= 92 && x < 120 && y >= 20 && y < 54) {   /* janela */
        if (x < 94 || x >= 118 || y < 22 || y >= 52 ||
            x == 105 || x == 106)
            return COL_GREEN;
        if (x >= 110 && x < 116 && y >= 26 && y < 32)
            return COL_YELLOW;                       /* lua */
        return COL_BLUE;
    }
    if (x >= 8 && x < 32 && y >= 22 && y < 40) {     /* quadro */
        if (x < 10 || x >= 30 || y < 24 || y >= 38)
            return COL_GREEN;
        if (x >= 17 && x < 23 && y >= 28 && y < 34)
            return COL_YELLOW;
        return COL_RED;
    }
    if (y >= 164 && y < 184 && x >= 24 && x < 104) { /* tapete */
        if (x < 26 || x >= 102 || y < 166 || y >= 182)
            return COL_YELLOW;
        return COL_GREEN;
    }
    if (y >= 150)
        return COL_YELLOW;                           /* assoalho */
    if (y >= 146)
        return COL_GREEN;                            /* rodape */
    if ((x & 15) == 4 && (y & 15) == 6)
        return COL_GREEN;                            /* papel de parede */
    return COL_BLUE;
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 10 > 255 ? 255 : score / 10);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 10 > 255 ? 255 : hi_score / 10);
}

static int hud_score, hud_phase, hud_shots, hud_kills, hud_hearts;

static void draw_hud(int force)
{
    int i;
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(62, 2, "FASE", COL_GREEN, 1);
        draw_text(2, 8, "TIROS", COL_GREEN, 1);
        draw_text(62, 8, "ALVO", COL_GREEN, 1);
        hud_score = hud_phase = hud_shots = -1;
        hud_kills = hud_hearts = -1;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 20, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (phase_no != hud_phase) {
        hud_phase = phase_no;
        rect_fast(80, 2, 8, 5, COL_BLUE);
        draw_num(80, 2, (unsigned int)phase_no, 2, COL_YELLOW);
    }
    if (hearts != hud_hearts) {
        hud_hearts = hearts;
        rect_fast(104, 1, 22, 6, COL_BLUE);
        for (i = 0; i < hearts && i < 3; i++) {
            rect_fast(104 + i * 7, 2, 5, 2, COL_RED);
            rect_fast(105 + i * 7, 4, 3, 2, COL_RED);
        }
    }
    if (shots_left != hud_shots) {
        hud_shots = shots_left;
        rect_fast(26, 8, 8, 5, COL_BLUE);
        draw_num(26, 8, (unsigned int)shots_left, 2, COL_YELLOW);
        rect_fast(36, 9, 20, 3, COL_BLUE);
        for (i = 0; i < shots_left && i < SHOTS_PHASE; i++)
            plot(36 + i, 10, COL_GREEN);
    }
    if (kills_phase != hud_kills) {
        hud_kills = kills_phase;
        rect_fast(80, 8, 20, 5, COL_BLUE);
        draw_num(80, 8, (unsigned int)kills_phase, 2, COL_YELLOW);
        draw_text(88, 8, "-", COL_YELLOW, 1);
        draw_num(92, 8, (unsigned int)quota, 2, COL_YELLOW);
    }
}

/* cena inteira: so na troca de fase (transicao) */
static void draw_scene(void)
{
    int x, y, i;
    const signed char (*lay)[4] =
        obst_layout[(phase_no - 1) & 3];
    rect_fast(0, HUD_H, 128, 146 - HUD_H, COL_BLUE); /* parede */
    for (y = 22; y < 146; y += 16)      /* papel de parede */
        for (x = 4; x < 128; x += 16)
            if (bg_color_at(x, y) == COL_GREEN)
                plot(x, y, COL_GREEN);
    rect_fast(92, 20, 28, 34, COL_GREEN);            /* janela */
    rect_fast(94, 22, 24, 30, COL_BLUE);
    rect_fast(105, 22, 2, 30, COL_GREEN);
    rect_fast(110, 26, 6, 6, COL_YELLOW);            /* lua */
    rect_fast(8, 22, 24, 18, COL_GREEN);             /* quadro */
    rect_fast(10, 24, 20, 14, COL_RED);
    rect_fast(17, 28, 6, 6, COL_YELLOW);
    rect_fast(0, 146, 128, 4, COL_GREEN);            /* rodape */
    rect_fast(0, 150, 128, 42, COL_YELLOW);          /* assoalho */
    rect_fast(24, 164, 80, 20, COL_YELLOW);          /* tapete */
    rect_fast(26, 166, 76, 16, COL_GREEN);
    for (i = 0; i < 3; i++) {                       /* obstaculos */
        int ox = lay[i][0], oy = lay[i][1];
        int ow = lay[i][2], oh = lay[i][3];
        rect_fast(ox, oy, ow, oh, obst_col[i]);
        rect_fast(ox, oy, ow, 1, COL_BLUE);
        rect_fast(ox, oy + oh - 1, ow, 1, COL_BLUE);
        rect_fast(ox, oy, 1, oh, COL_BLUE);
        rect_fast(ox + ow - 1, oy, 1, oh, COL_BLUE);
        for (x = ox + 3; x < ox + ow - 1; x += 8)
            rect_fast(x, oy + 1, 1, oh - 2, COL_BLUE);
        if (oh >= 12)                                /* fio do abajur */
            rect_fast(ox + ow / 2, HUD_H, 1, oy - HUD_H,
                      COL_YELLOW);
    }
    draw_hud(1);
}

/* ---------------- entidades: apagar / desenhar ------------------- */
static void erase_particles(void)
{
    int i, dx, dy;
    for (i = 0; i < MAX_PART; i++)
        if (part_on[i])
            for (dy = 0; dy < 2; dy++)
                for (dx = 0; dx < 2; dx++)
                    plot(part_x[i] + dx, part_y[i] + dy,
                         bg_color_at(part_x[i] + dx,
                                     part_y[i] + dy));
}

static void draw_particles(void)
{
    int i;
    for (i = 0; i < MAX_PART; i++)
        if (part_on[i])
            rect_fast(part_x[i], part_y[i], 2, 2, part_col[i]);
}

static void erase_entities(void)
{
    int i;
    restore_under(0);                   /* lata por cima: apaga antes */
    for (i = MAX_MOSQ - 1; i >= 0; i--)
        restore_under(1 + i);
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < MAX_MOSQ; i++)
        if (mosq_alive[i]) {
            save_under(1 + i, mosq_x[i], mosq_y[i], MOSQ_H);
            blit_sprite(mosq_x[i], mosq_y[i], 3, MOSQ_H,
                        ((frame_no >> 2) & 1) ? spr_mosq_b
                                              : spr_mosq_a,
                        mosq_vx[i] < 0);
        }
    if (invuln_timer <= 0 || ((frame_no >> 2) & 1) == 0) {
        save_under(0, can_x, can_y, CAN_H);
        blit_sprite(can_x, can_y, 3, CAN_H, spr_can, 0);
    }
}

static void spawn_particle(int x, int y, int vx, int vy,
                           unsigned char col)
{
    int i;
    for (i = 0; i < MAX_PART; i++)
        if (!part_on[i]) {
            part_on[i] = 1;
            part_x[i] = x; part_y[i] = y;
            part_vx[i] = vx; part_vy[i] = vy;
            part_col[i] = col;
            return;
        }
}

static void burst(int x, int y)
{
    int i;
    static const signed char bv[8][2] = {
        {-2,-2},{0,-3},{2,-2},{-3,0},{3,0},{-2,1},{0,2},{2,1}
    };
    for (i = 0; i < 8; i++)
        spawn_particle(x, y, bv[i][0], bv[i][1],
                       (i & 1) ? COL_RED : COL_YELLOW);
}

static void update_particles(int dt)
{
    int i, s;
    for (i = 0; i < MAX_PART; i++) {
        if (!part_on[i])
            continue;
        for (s = 0; s < dt; s++) {
            part_x[i] += part_vx[i];
            part_y[i] += part_vy[i];
        }
        if (part_y[i] < HUD_H || part_y[i] > 189 ||
            part_x[i] < 0 || part_x[i] > 125 ||
            point_in_obstacle(part_x[i] + 1, part_y[i] + 1))
            part_on[i] = 0;
    }
}

/* segmento bico->mosquito cruza algum obstaculo? */
static int spray_blocked(int x0, int y0, int x1, int y1)
{
    int s, steps = 16, x, y;
    for (s = 1; s < steps; s++) {
        x = x0 + (x1 - x0) * s / steps;
        y = y0 + (y1 - y0) * s / steps;
        if (point_in_obstacle(x, y))
            return 1;
    }
    return 0;
}

static const signed char sine16[16] = {
    0, 2, 3, 4, 4, 3, 2, 0, 0, -2, -3, -4, -4, -3, -2, 0
};

static void spawn_mosquito(void)
{
    int i, speed;
    for (i = 0; i < MAX_MOSQ; i++) {
        if (mosq_alive[i])
            continue;
        speed = 1;
        if (phase_no >= 3 && (rand16() & 1))
            speed = 2;
        if (rand16() & 1) {             /* entra pela janela */
            mosq_x[i] = 96 + (rand16() % 12);
            mosq_vx[i] = -speed;
        } else {                        /* entra pela esquerda */
            mosq_x[i] = 2;
            mosq_vx[i] = speed;
        }
        mosq_base_y[i] = 22 + (rand16() % 44);
        mosq_y[i] = mosq_base_y[i];
        mosq_t[i] = rand16() & 15;
        mosq_mode[i] = 0;
        mosq_dive_t[i] = 150 + (rand16() % 150) - phase_no * 8;
        if (mosq_dive_t[i] < 70)
            mosq_dive_t[i] = 70;
        mosq_alive[i] = 1;
        return;
    }
}

static void sting(void)
{
    if (invuln_timer > 0)
        return;
    hearts--;
    invuln_timer = 60;
    sfx_start(3);
    if (hearts <= 0)
        game_over_flag = 1;
}

static void kill_mosquito(int i)
{
    mosq_alive[i] = 0;
    kills_phase++;
    kills_total++;
    score += 100;
    burst(mosq_x[i] + 5, mosq_y[i] + 3);
    sfx_start(2);
    if (spawn_timer > 25)
        spawn_timer = 25;
}

static void update_mosquitoes(int dt)
{
    int i, s, active = 0, max_active;
    max_active = 3 + phase_no;
    if (max_active > MAX_MOSQ)
        max_active = MAX_MOSQ;
    for (i = 0; i < MAX_MOSQ; i++)
        if (mosq_alive[i])
            active++;
    mosquitoes_active = active;
    if (spawn_timer > 0)
        spawn_timer -= dt;
    else if (active < max_active) {
        spawn_mosquito();
        spawn_timer = 55 - phase_no * 3;
        if (spawn_timer < 22)
            spawn_timer = 22;
    }
    for (i = 0; i < MAX_MOSQ; i++) {
        if (!mosq_alive[i])
            continue;
        for (s = 0; s < dt; s++) {
            mosq_t[i]++;
            if (mosq_mode[i] == 1) {    /* mergulho na lata */
                mosq_y[i] += (phase_no >= 4) ? 2 : 1;
                if (mosq_x[i] + 6 < can_x + 6)
                    mosq_x[i]++;
                else if (mosq_x[i] + 6 > can_x + 6)
                    mosq_x[i]--;
            } else {
                mosq_x[i] += mosq_vx[i];
                if (mosq_x[i] <= 2) {
                    mosq_x[i] = 2;
                    if (mosq_vx[i] < 0)
                        mosq_vx[i] = -mosq_vx[i];
                }
                if (mosq_x[i] >= 114) {
                    mosq_x[i] = 114;
                    if (mosq_vx[i] > 0)
                        mosq_vx[i] = -mosq_vx[i];
                }
                mosq_y[i] = mosq_base_y[i] +
                            sine16[(mosq_t[i] >> 2) & 15];
                if (mosq_dive_t[i] > 0)
                    mosq_dive_t[i]--;
                else
                    mosq_mode[i] = 1;
            }
        }
        /* picada: encostou na lata */
        if (mosq_x[i] + MOSQ_W > can_x + 2 &&
            mosq_x[i] < can_x + CAN_W - 2 &&
            mosq_y[i] + MOSQ_H > can_y + 2 &&
            mosq_y[i] < can_y + CAN_H) {
            mosq_alive[i] = 0;
            burst(mosq_x[i] + 5, mosq_y[i] + 3);
            sting();
            continue;
        }
        /* escapou pelo assoalho: picou e fugiu */
        if (mosq_y[i] >= 176) {
            mosq_alive[i] = 0;
            sting();
        }
    }
}

static void update_spray(int dt)
{
    int i, nozzle_x, nozzle_y, dx, dy, half;
    spray_active = 0;
    if (spray_cool > 0)
        spray_cool -= dt;
    if (spray_timer <= 0)
        return;
    spray_active = 1;
    spray_timer -= dt;
    nozzle_x = can_x + 6;
    nozzle_y = can_y - 2;
    for (i = 0; i < 3; i++)
        spawn_particle(nozzle_x - 1 + (rand16() % 3), nozzle_y - 3,
                       (int)(rand16() % 5) - 2,
                       -3 - (int)(rand16() % 3),
                       (i == 1) ? COL_YELLOW : COL_GREEN);
    for (i = 0; i < MAX_MOSQ; i++) {
        if (!mosq_alive[i])
            continue;
        dx = mosq_x[i] + 6 - nozzle_x;
        if (dx < 0)
            dx = -dx;
        dy = nozzle_y - (mosq_y[i] + 4);
        half = 5 + dy / 3;
        if (dy >= 2 && dy <= SPRAY_RANGE && dx <= half) {
            if (spray_blocked(nozzle_x, nozzle_y,
                              mosq_x[i] + 6, mosq_y[i] + 4)) {
                blocked_count++;
                if (sfx_frames <= 0)
                    sfx_start(6);
            } else {
                kill_mosquito(i);
            }
        }
    }
}

static void setup_phase(void)
{
    int i;
    shots_left = SHOTS_PHASE;
    kills_phase = 0;
    quota = 6 + phase_no;
    if (quota > 12)
        quota = 12;
    can_x = 58;
    can_y = 158;
    spray_timer = 0;
    spray_cool = 0;
    spray_active = 0;
    invuln_timer = 0;
    spawn_timer = 30;
    mosquitoes_active = 0;
    for (i = 0; i < MAX_MOSQ; i++)
        mosq_alive[i] = 0;
    for (i = 0; i < MAX_PART; i++)
        part_on[i] = 0;
    for (i = 0; i < NSAVE; i++)
        save_on[i] = 0;
    draw_scene();
    banner_timer = 14;
    rect_fast(24, 92, 80, 24, COL_GREEN);
    rect_fast(26, 94, 76, 20, COL_BLUE);
    draw_text(38, 98, "FASE", COL_GREEN, 1);
    draw_num(56, 98, (unsigned int)phase_no, 2, COL_YELLOW);
    draw_text(38, 106, "ALVO", COL_GREEN, 1);
    draw_num(56, 106, (unsigned int)quota, 2, COL_YELLOW);
    draw_text(68, 106, "20 TIROS", COL_GREEN, 1);
}

static int play_game(void)
{
    int input, prev = 0xFFFF, dt, step, tick_carry = 0;
    unsigned int last_ticks;
    score = 0;
    phase_no = 1;
    hearts = 3;
    shots_fired = 0;
    kills_total = 0;
    blocked_count = 0;
    game_over_flag = 0;
    game_state = 1;
    rng_state = (unsigned int)(ticks * 7 + 12345);
    setup_phase();
    last_ticks = ticks;
    for (;;) {
        input = read_input();
        dt = (int)(ticks - last_ticks) + tick_carry;
        last_ticks = ticks;
        tick_carry = dt % 12;
        dt /= 12;
        if (dt < 1)
            dt = 1;
        if (dt > 3) {
            dt = 3;
            tick_carry = 0;
        }
        erase_particles();
        erase_entities();
        if (banner_timer > 0) {
            banner_timer -= dt;
            if (banner_timer <= 0) {
                draw_scene();
                prev = input;   /* fogo segurado nao borrifa ja */
            }
        } else {
            for (step = 0; step < dt; step++) {
                if (input & MOVE_LEFT)
                    can_x -= 2;
                if (input & MOVE_RIGHT)
                    can_x += 2;
                if (input & MOVE_UP)
                    can_y -= 2;
                if (input & MOVE_DOWN)
                    can_y += 2;
            }
            if (can_x < 2) can_x = 2;
            if (can_x > 114) can_x = 114;
            if (can_y < 96) can_y = 96;
            if (can_y > 170) can_y = 170;
            if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE) &&
                spray_timer <= 0 && spray_cool <= 0 &&
                shots_left > 0) {
                shots_left--;
                shots_fired++;
                spray_timer = 18;
                spray_cool = 21;
                sfx_start(1);
            }
            update_spray(dt);
            update_mosquitoes(dt);
            update_particles(dt);
            if (invuln_timer > 0)
                invuln_timer -= dt;
            if (kills_phase >= quota) {
                score += (unsigned int)shots_left * 50;
                phase_no++;
                if ((phase_no % 3) == 1 && hearts < 3)
                    hearts++;
                sfx_start(4);
                setup_phase();
                prev = input;
                draw_entities();
                draw_hud(0);
                sfx_tick(dt);
                frame_wait();
                frame_no++;
                continue;
            }
            if (shots_left <= 0 && spray_timer <= 0)
                game_over_flag = 1;
        }
        prev = input;
        draw_entities();
        draw_particles();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();
        frame_no++;
        if (game_over_flag) {
            game_state = 2;
            sound_off();
            sfx_start(5);
            return 0;
        }
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    int i;
    phase_no = 1;
    score = 0; hearts = 3; shots_left = SHOTS_PHASE;
    kills_phase = 0; quota = 7;
    invuln_timer = 0;
    for (i = 0; i < MAX_PART; i++)
        part_on[i] = 0;
    for (i = 0; i < NSAVE; i++)
        save_on[i] = 0;
    draw_scene();
    rect_fast(0, 0, 128, HUD_H, COL_BLUE);
    draw_text_c(18, "MOSQUITO", COL_RED, 3);
    draw_text_c(16, "MOSQUITO", COL_YELLOW, 3);
    draw_text_c(36, "MC-1000", COL_YELLOW, 2);
    can_x = 58; can_y = 158;
    for (i = 0; i < MAX_MOSQ; i++) {
        mosq_alive[i] = 0;
        mosq_vx[i] = 1;
        mosq_mode[i] = 0;
    }
    mosq_alive[0] = 1; mosq_x[0] = 20; mosq_base_y[0] = 56;
    mosq_alive[1] = 1; mosq_x[1] = 84; mosq_base_y[1] = 74;
    mosq_alive[2] = 1; mosq_x[2] = 52; mosq_base_y[2] = 104;
    for (i = 0; i < 3; i++) {
        mosq_y[i] = mosq_base_y[i];
        mosq_t[i] = i * 5;
    }
    mosquitoes_active = 3;
    draw_entities();
    rect_fast(0, 118, 128, 24, COL_BLUE);
    draw_text_c(120, "20 TIROS POR FASE", COL_YELLOW, 1);
    draw_text_c(128, "O P Q A MOVE  M BORRIFA", COL_GREEN, 1);
    draw_text_c(136, "OBSTACULO BLOQUEIA O SPRAY", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(30, 186, "RECORDE", COL_GREEN, 1);
        draw_num(62, 186, hi_score, 5, COL_YELLOW);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF, i;
    game_state = 0;
    draw_title();
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode = 0;
            if (input_fire_joy && !input_fire_key)
                control_joystick_mode = 1;
            return;
        }
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 3) == 0) {      /* mosquitos do titulo */
            erase_entities();
            for (i = 0; i < 3; i++) {
                mosq_t[i]++;
                mosq_y[i] = mosq_base_y[i] +
                            sine16[(mosq_t[i] >> 1) & 15];
            }
            draw_entities();
        }
        if ((frame_no & 15) == 0) {
            rect_fast(8, 143, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(144, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 92, COL_GREEN);
    rect_fast(16, 54, 96, 88, COL_BLUE);
    draw_text_c(62, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(60, "FIM DE JOGO", COL_YELLOW, 2);
    if (hearts <= 0)
        draw_text_c(78, "3 PICADAS!", COL_RED, 1);
    else
        draw_text_c(78, "SEM SPRAY!", COL_RED, 1);
    draw_text(30, 90, "PONTOS", COL_GREEN, 1);
    draw_num(58, 90, score, 5, COL_YELLOW);
    draw_text(30, 100, "FASE", COL_GREEN, 1);
    draw_num(58, 100, (unsigned int)phase_no, 2, COL_YELLOW);
    draw_text(30, 110, "MOSQUITOS", COL_GREEN, 1);
    draw_num(70, 110, (unsigned int)kills_total, 3, COL_YELLOW);
    draw_text(30, 120, "RECORDE", COL_GREEN, 1);
    draw_num(62, 120, hi_score, 5, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(130, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(138, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE))
            return;
        prev = input;
        frame_wait();
        frame_no++;
        sfx_tick(1);
    }
}

/* ---------------- modo de jogo e partida ---------------- */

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

int main(void)
{
    hi_score = 0;
    phase_no = 1;
    __asm__("\tdi\n");
    gaming_mode_init();
    z80_outp(0x80, 0x98);           /* MC6847 CG6, CSS=0 */
    ay_init();
    *(unsigned char *)0x0038 = 0xC3;
    *(unsigned int *)0x0039 = (unsigned int)tick_isr;
    ticks = 0;
    next_frame = 0;
    __asm__("\tei\n");
    for (;;) {
        title_screen();
        play_game();
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        game_over_screen();
    }
    return 0;
}
