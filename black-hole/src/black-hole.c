/*
 * BLACK HOLE MC-1000 - conversao homebrew para o CCE MC-1000
 * -----------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada apenas em descricoes publicas do classico de acao
 * espacial Black Hole (ASCII, 1982, NEC PC-6001, Mode 1, serie
 * AX-4): a nave voa com inercia ao redor de um buraco negro
 * central que atrai tudo -- nave, inimigos, capsulas e tiros --,
 * atira nos drones e resgata capsulas em espiral sem cair no
 * horizonte. Nenhuma ROM, codigo, arte ou som do original foi
 * copiado; desenhos, regras, sons e textos sao originais, feitos
 * para o hardware do MC-1000. Sequencia 08 do conjunto "Jogos
 * PC 6001 - MC 1000".
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall!/Asteroid Express MC-1000, provados no MAME4droid):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB (pontos/100) e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: azul e o espaco e o nucleo vazio do buraco
 *    (um vazio cercado pelos aneis), vermelho o anel de acrecao
 *    externo e os drones, amarelo o anel interno, a nave e as
 *    capsulas, verde o HUD e os cacadores. O CSS=1 (buff/ciano/
 *    magenta/laranja) tiraria o azul do espaco e o verde; o RG6
 *    (256x192, 2 cores) tiraria a leitura por cor de nave/
 *    inimigo/capsula/anel, entao CG6 direto, sem segunda imagem.
 *  - Desenho incremental com save-under: fundo (espaco, estrelas
 *    e o disco do buraco) desenhado uma vez, fagulhas orbitando
 *    o anel a cada quadro, e so as entidades
 *    sao apagadas (bytes sob cada sprite restaurados, ordem
 *    inversa) e redesenhadas (salvando o fundo de todas antes
 *    de desenhar qualquer uma). Nada de apagar a tela toda.
 *  - Fisica subpixel (1/256 px) com inercia: propulsao acelera,
 *    a gravidade puxa para o centro mais forte perto dele.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick; M/espaco = teclado (Q sobe, A desce,
 *    O/P esquerda/direita, M/espaco atira).
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Controles: direcoes = propulsao (a nave guarda o embalo);
 * fogo atira na direcao da ultima propulsao.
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
/* ---------------- fonte 3x5 original ---------------- */

struct glyph { char ch; unsigned char rows[5]; };
static const struct glyph font[] = {
    {' ', {0,0,0,0,0}},
    {'0', {7,5,5,5,7}}, {'1', {2,6,2,2,7}}, {'2', {7,1,7,4,7}},
    {'3', {7,1,3,1,7}}, {'4', {5,5,7,1,1}}, {'5', {7,4,7,1,7}},
    {'6', {7,4,7,5,7}}, {'7', {7,1,2,2,2}}, {'8', {7,5,7,5,7}},
    {'9', {7,5,7,1,7}},
    {'A', {2,5,7,5,5}}, {'B', {6,5,6,5,6}},
    {'J', {7,1,1,5,2}}, {'K', {5,5,6,5,5}},
    {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}}, {'C', {3,4,4,4,3}},
    {'D', {6,5,5,5,6}}, {'E', {7,4,6,4,7}}, {'F', {7,4,6,4,4}},
    {'G', {3,4,5,5,3}}, {'H', {5,5,7,5,5}}, {'I', {7,2,2,2,7}},
    {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'V', {5,5,5,5,2}}, {'Y', {5,5,2,2,2}}, {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {'U', {5,5,5,5,7}}, {':', {0,2,0,2,0}},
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
    char buf[8];
    int i;
    for (i = digits - 1; i >= 0; i--) {
        buf[i] = (char)('0' + value % 10);
        value /= 10;
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
}

/* ---------------- sprites originais (mascara+dados) ------- */
static const unsigned char spr_ship[] = { 0x00,0x00,0xF0,0x50,0x00,0x00,0x03,0x01,0xFC,0x04,0x00,0x00,0x0F,0x04,0xFF,0x51,0x00,0x00,0x3F,0x11,0xFF,0x54,0xC0,0x40,0xFF,0x45,0xFF,0xF5,0xF0,0x10,0x3F,0x11,0xFF,0x54,0xC0,0x40,0x0F,0x04,0xFF,0x51,0x00,0x00,0x03,0x01,0xFC,0x04,0x00,0x00 }; /* 12x8 wb=3 */
static const unsigned char spr_drone[] = { 0x3C,0x3C,0x00,0x00,0x3C,0x3C,0x3F,0x3F,0x00,0x00,0xFC,0xFC,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x3D,0xFF,0x55,0xFC,0x7C,0xFF,0xF4,0xFF,0x00,0xFF,0x1F,0x3F,0x3D,0xFF,0x55,0xFC,0x7C,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3C,0x3C,0x00,0x00,0x3C,0x3C }; /* 12x8 wb=3 */
static const unsigned char spr_hunter[] = { 0x3C,0x00,0x00,0x00,0x3C,0x00,0x3F,0x00,0x00,0x00,0xFC,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x03,0xFF,0xFF,0xFC,0xC0,0xFF,0x0F,0xFF,0xFF,0xFF,0xF0,0x3F,0x03,0xFF,0xFF,0xFC,0xC0,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3C,0x00,0x00,0x00,0x3C,0x00 }; /* 12x8 wb=3 */
static const unsigned char spr_capsule[] = { 0x0F,0x05,0xF0,0x50,0x3F,0x10,0xFC,0x04,0xFF,0x43,0xFF,0xC1,0xFF,0x4F,0xFF,0xF1,0xFF,0x43,0xFF,0xC1,0x3F,0x10,0xFC,0x04,0x0F,0x05,0xF0,0x50,0x00,0x00,0x00,0x00 }; /* 8x8 wb=2 */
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
 * Canal A: efeitos. Ruido no canal C: respingo/queda.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */
#define AY_MIXER 0x5C

static int sfx_frames;
static int sfx_kind; /*1 tiro 2 resgate 3 alerta/perda 4 morte 5 impacto 6 explosao 7 nivel*/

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
    sfx_frames = (kind == 1) ? 10 : (kind == 2) ? 36 :
                 (kind == 3) ? 16 : (kind == 4) ? 40 :
                 (kind == 5) ? 8 : (kind == 6) ? 22 : 60;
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
        ay_tone(0, 60 + sfx_frames * 18, 10);          /* tiro */
    } else if (sfx_kind == 2) {
        ay_tone(0, 191 - ((36 - sfx_frames) / 9) * 32, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 300 - sfx_frames * 8, 11);          /* alerta */
    } else if (sfx_kind == 4) {
        ay_tone(0, 100 + (40 - sfx_frames) * 14, 12);  /* morte */
    } else if (sfx_kind == 5) {
        ay_tone(0, 700, 12);                           /* impacto */
    } else if (sfx_kind == 6) {
        ay_noise(8, 12);                               /* explosao */
        ay_tone(0, 400, 6);
    } else {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int ship_x, ship_y;             /* canto sup. esq. da nave (px) */
int ship_sx, ship_sy;           /* posicao 1/256 px, origem no centro
                                   do buraco (64,104): sx=(x-64)*256 */
int ship_vx, ship_vy;           /* velocidade 1/256 px/quadro */
unsigned int score;
int lives;
int level;
int energy;                     /* 0..1500 */
int kills_count;
int hole_kills;
int deaths_count;
int shots_fired;
int capsules_got;
int capsules_lost;
int enemy_alive;
int capsule_on, capsule_x, capsule_y;
int enemy_x[6], enemy_y[6], enemy_on[6];

static unsigned int hi_score;
static int frame_no;
static int invuln;
static int fire_cool;
static int spawn_timer;
static int capsule_timer;
static int death_timer;
static int banner_timer;
static int next_extra;
static unsigned int rng_state;
static int face_x, face_y;      /* direcao do tiro (ultima propulsao) */
static int thrust_on;
static int warn_timer;
static int energy_tick;
static int enemy_sx[6], enemy_sy[6], enemy_vx[6], enemy_vy[6];
static int enemy_hp[6], enemy_hunter[6];
static int capsule_sx, capsule_sy, capsule_vx, capsule_vy;
static int bul_sx[4], bul_sy[4], bul_vx[4], bul_vy[4];
static int bul_on[4], bul_life[4], bul_x[4], bul_y[4];
static int star_x[28], star_y[28];
static int hud_score, hud_lives, hud_level, hud_energy, hud_caps;

#define ENERGY_MAX 1500
#define PLAY_TOP 18
#define NENEMY 6
#define NBUL 4
#define HOLE_X 64
#define HOLE_Y 104

/* save-under generico: 0 nave, 1-6 inimigos, 7-10 tiros,
 * 11 capsula. Salva TODOS antes de desenhar qualquer um (fundo
 * limpo, incluindo o disco do buraco ja redesenhado) e restaura
 * na ordem inversa ao apagar. */
#define NSAVE 12
static unsigned char buf_ship[60], buf_enemy[192], buf_bul[24],
                     buf_cap[24];
static unsigned char *save_buf[NSAVE] = {
    buf_ship,
    buf_enemy, buf_enemy + 32, buf_enemy + 64, buf_enemy + 96,
    buf_enemy + 128, buf_enemy + 160,
    buf_bul, buf_bul + 6, buf_bul + 12, buf_bul + 18,
    buf_cap
};
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_bw[NSAVE],
                     save_h[NSAVE], save_on[NSAVE];

static void save_under(int slot, int x, int y, int bw, int h)
{
    int bx = x >> 2, r;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx > 32 - bw) bx = 32 - bw;
    if (y < 0) y = 0;
    if (y > 192 - h) y = 192 - h;
    save_bx[slot] = (unsigned char)bx;
    save_y[slot] = (unsigned char)y;
    save_bw[slot] = (unsigned char)bw;
    save_h[slot] = (unsigned char)h;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    for (r = 0; r < h; r++, src += 32, dst += bw)
        memcpy(dst, src, bw);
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
    for (r = 0; r < save_h[slot]; r++, dst += 32, src += save_bw[slot])
        memcpy(dst, src, save_bw[slot]);
}

static void erase_entities(void)
{
    int i;
    for (i = NSAVE - 1; i >= 0; i--)
        restore_under(i);
}

static unsigned int rnd(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (rng_state >> 8) & 0xFF;
}

#define MC_SCOREA  ((volatile unsigned char *)0x0123)
#define MC_SCOREB  ((volatile unsigned char *)0x0124)

static void mirror_score(void)
{
    unsigned int s = score / 100;
    *MC_SCOREA = (unsigned char)(s & 0xFF);
    *MC_SCOREB = (unsigned char)((s >> 8) & 0xFF);
}

static void add_score(int points)
{
    score += (unsigned int)points;
    if ((int)score >= next_extra) {
        next_extra += 8000;
        if (lives < 9)
            lives++;
        sfx_start(7);
    }
    mirror_score();
}

static int boxes_overlap(int x1, int y1, int w1, int h1,
                         int x2, int y2, int w2, int h2)
{
    if (x1 + w1 <= x2 || x2 + w2 <= x1)
        return 0;
    if (y1 + h1 <= y2 || y2 + h2 <= y1)
        return 0;
    return 1;
}

static int clamp_v(int v, int max)
{
    if (v > max) return max;
    if (v < -max) return -max;
    return v;
}

/* Gravidade do buraco: aceleracao (1/256 px/quadro^2) em direcao
 * ao centro, mais forte perto dele. k ~460 na nave: a 40 px do
 * centro puxa ~22/quadro, a 15 px ~41 (mais que a propulsao de
 * 32: perto demais, so o embalo salva), a 70 px ~13. Vale para
 * nave, inimigos, capsulas e tiros: o buraco atrai tudo. */
static void gravity(int cx, int cy, int *vx, int *vy, int k)
{
    int dx = HOLE_X - cx;
    int dy = HOLE_Y - cy;
    int denom = ((dx * dx + dy * dy) / 2 + 60) >> 3;
    *vx += dx * (k >> 3) / denom;
    *vy += dy * (k >> 3) / denom;
}

static int hole_dist2(int cx, int cy)
{
    int dx = cx - HOLE_X;
    int dy = cy - HOLE_Y;
    return dx * dx + dy * dy;
}

/* Integra posicao subpixel e rebate suave nas bordas da arena.
 * sx/sy tem origem no centro do buraco; w/h sao do sprite. */
static void integrate(int *sx, int *sy, int *vx, int *vy,
                      int w, int h, int vmax)
{
    int min_sx = (2 + w / 2 - HOLE_X) * 256;
    int max_sx = (126 - w / 2 - HOLE_X) * 256;
    int min_sy = (PLAY_TOP + h / 2 - HOLE_Y) * 256;
    int max_sy = (190 - h / 2 - HOLE_Y) * 256;
    *vx = clamp_v(*vx, vmax);
    *vy = clamp_v(*vy, vmax);
    *sx += *vx;
    *sy += *vy;
    if (*sx < min_sx) { *sx = min_sx; *vx = -(*vx) / 2; }
    if (*sx > max_sx) { *sx = max_sx; *vx = -(*vx) / 2; }
    if (*sy < min_sy) { *sy = min_sy; *vy = -(*vy) / 2; }
    if (*sy > max_sy) { *sy = max_sy; *vy = -(*vy) / 2; }
}

static void sync_ship(void)
{
    ship_x = HOLE_X + (ship_sx >> 8) - 6;
    ship_y = HOLE_Y + (ship_sy >> 8) - 4;
}

/* ---------------- fundo: espaco, estrelas e o buraco ------------ */
static void init_stars(void)
{
    int i;
    for (i = 0; i < 28; i++) {
        star_x[i] = (int)rnd() & 127;
        star_y[i] = PLAY_TOP + ((int)rnd() % 172);
    }
}

static void draw_stars(void)
{
    int i;
    for (i = 0; i < 28; i++)
        plot(star_x[i], star_y[i],
             (i & 3) == 0 ? COL_YELLOW : COL_GREEN);
}

/* Meias-larguras do disco por |dy|: anel externo vermelho (r=14),
 * anel interno amarelo (r=11) e nucleo azul (r=8) -- o mesmo azul
 * do espaco, um vazio cercado pelos aneis de acrecao. */
static const unsigned char hole_hw[3][15] = {
    {14,14,14,14,13,13,13,12,11,11,10,9,7,5,0},
    {11,11,11,11,10,10,9,8,8,6,5,0,0,0,0},
    {8,8,8,7,7,6,5,4,0,0,0,0,0,0,0}
};

static void draw_hole(void)
{
    int dy, ady, hw;
    for (dy = -14; dy <= 14; dy++) {
        ady = dy < 0 ? -dy : dy;
        hw = hole_hw[0][ady];
        if (hw > 0)
            rect_fast(HOLE_X - hw, HOLE_Y + dy, hw * 2, 1, COL_RED);
        hw = hole_hw[1][ady];
        if (hw > 0)
            rect_fast(HOLE_X - hw, HOLE_Y + dy, hw * 2, 1,
                      COL_YELLOW);
        hw = hole_hw[2][ady];
        if (hw > 0)
            rect_fast(HOLE_X - hw, HOLE_Y + dy, hw * 2, 1, COL_BLUE);
    }
}

/* Fagulhas orbitando o disco (animacao do anel de acrecao). */
static const signed char orb_cos[16] = {
    16,15,11,6,0,-6,-11,-15,-16,-15,-11,-6,0,6,11,15
};
static const signed char orb_sin[16] = {
    0,6,11,15,16,15,11,6,0,-6,-11,-15,-16,-15,-11,-6
};

static void draw_sparkles(int fr, unsigned char c)
{
    int i, ph, rad;
    for (i = 0; i < 8; i++) {
        ph = ((fr >> 2) + i * 2) & 15;
        rad = (i & 1) ? 20 : 17;
        plot(HOLE_X + ((orb_cos[ph] * rad) >> 4),
             HOLE_Y + ((orb_sin[ph] * rad) >> 4), c);
    }
}

static void draw_background(void)
{
    rect_fast(0, 0, 128, 192, COL_BLUE);
    rect_fast(0, 0, 128, 16, COL_GREEN);
    rect_fast(0, 16, 128, 2, COL_YELLOW);
    draw_text(2, 2, "PONTOS", COL_BLUE, 1);
    draw_text(74, 2, "NIVEL", COL_BLUE, 1);
    draw_text(2, 9, "ENERGIA", COL_BLUE, 1);
    draw_text(96, 9, "CAPS", COL_BLUE, 1);
    hud_score = -1; hud_lives = -1; hud_level = -1;
    hud_energy = -1; hud_caps = -1;
    draw_stars();
    draw_hole();
}

static void draw_hud(void)
{
    int i, w;
    unsigned char c;
    if (hud_score != (int)score) {
        hud_score = (int)score;
        rect_fast(28, 2, 34, 5, COL_GREEN);
        draw_num(28, 2, score, 6, COL_YELLOW);
    }
    if (hud_level != level) {
        hud_level = level;
        rect_fast(98, 2, 12, 5, COL_GREEN);
        draw_num(98, 2, (unsigned int)level, 2, COL_YELLOW);
    }
    if (hud_lives != lives) {
        hud_lives = lives;
        rect_fast(112, 1, 15, 7, COL_GREEN);
        for (i = 0; i < lives && i < 4; i++)
            rect_fast(112 + i * 4, 3, 3, 3, COL_RED);
    }
    if (hud_caps != capsules_got) {
        hud_caps = capsules_got;
        rect_fast(114, 9, 12, 5, COL_GREEN);
        draw_num(114, 9, (unsigned int)capsules_got, 2, COL_YELLOW);
    }
    if (hud_energy != energy / 25) {
        hud_energy = energy / 25;
        rect_fast(32, 9, 62, 5, COL_BLUE);
        w = energy / 25;        /* 1500/25 = 60 px */
        if (w < 0) w = 0;
        if (w > 60) w = 60;
        c = COL_GREEN;
        if (energy < 375) c = COL_RED;
        else if (energy < 750) c = COL_YELLOW;
        if (w > 0)
            rect_fast(33, 10, w, 3, c);
    }
}

/* ---------------- entidades: desenhar ---------------------------- */
static void draw_entities(void)
{
    int i, blink;
    /* salva o fundo de todos antes de desenhar qualquer um */
    if (capsule_on)
        save_under(11, capsule_x, capsule_y, 3, 8);
    for (i = 0; i < NENEMY; i++)
        if (enemy_on[i])
            save_under(1 + i, enemy_x[i], enemy_y[i], 4, 8);
    for (i = 0; i < NBUL; i++)
        if (bul_on[i])
            save_under(7 + i, bul_x[i], bul_y[i], 2, 3);
    save_under(0, ship_x - 3, ship_y - 2, 5, 12);

    if (capsule_on) {
        blit_sprite(capsule_x, capsule_y, 2, 8, spr_capsule, 0);
        if ((frame_no & 15) < 8)
            plot(capsule_x + 3, capsule_y - 1, COL_YELLOW);
    }
    for (i = 0; i < NENEMY; i++) {
        if (!enemy_on[i])
            continue;
        blit_sprite(enemy_x[i], enemy_y[i], 3, 8,
                    enemy_hunter[i] ? spr_hunter : spr_drone, 0);
    }
    for (i = 0; i < NBUL; i++)
        if (bul_on[i]) {
            rect_fast(bul_x[i], bul_y[i], 3, 3, COL_YELLOW);
            plot(bul_x[i] + 1, bul_y[i] + 1, COL_RED);
        }
    blink = invuln > 0 && ((frame_no >> 2) & 1);
    if (death_timer == 0 && !blink) {
        if (thrust_on)          /* chama oposta a propulsao */
            rect_fast(ship_x + 5 - face_x * 8,
                      ship_y + 3 - face_y * 6, 3, 3,
                      (frame_no & 2) ? COL_RED : COL_YELLOW);
        blit_sprite(ship_x, ship_y, 3, 8, spr_ship, 0);
        plot(ship_x + 6 + face_x * 6, ship_y + 4 + face_y * 5,
             COL_RED);          /* nariz: direcao do tiro */
    }
}

/* ---------------- mundo ------------------------------------------ */
static void spawn_enemy(void)
{
    int i, cap, corner;
    cap = 2 + level;
    if (cap > NENEMY) cap = NENEMY;
    if (enemy_alive >= cap)
        return;
    for (i = 0; i < NENEMY; i++) {
        if (enemy_on[i])
            continue;
        corner = (int)rnd() & 3;
        enemy_on[i] = 1;
        enemy_hunter[i] = (level >= 2 && (rnd() % 3) == 0);
        enemy_hp[i] = enemy_hunter[i] ? 2 : 1;
        if (corner == 0) {
            enemy_sx[i] = (8 - HOLE_X) * 256;
            enemy_sy[i] = (26 - HOLE_Y) * 256;
            enemy_vx[i] = 220; enemy_vy[i] = 70;
        } else if (corner == 1) {
            enemy_sx[i] = (112 - HOLE_X) * 256;
            enemy_sy[i] = (26 - HOLE_Y) * 256;
            enemy_vx[i] = -70; enemy_vy[i] = 220;
        } else if (corner == 2) {
            enemy_sx[i] = (112 - HOLE_X) * 256;
            enemy_sy[i] = (178 - HOLE_Y) * 256;
            enemy_vx[i] = -220; enemy_vy[i] = -70;
        } else {
            enemy_sx[i] = (8 - HOLE_X) * 256;
            enemy_sy[i] = (178 - HOLE_Y) * 256;
            enemy_vx[i] = 70; enemy_vy[i] = -220;
        }
        enemy_x[i] = HOLE_X + (enemy_sx[i] >> 8) - 5;
        enemy_y[i] = HOLE_Y + (enemy_sy[i] >> 8) - 4;
        enemy_alive++;
        return;
    }
}

static void spawn_capsule(void)
{
    int x, y;
    x = 10 + ((int)rnd() % 104);
    y = 26 + ((int)rnd() % 152);
    if (hole_dist2(x, y) < 1600) {      /* longe do buraco */
        x += 44;
        if (x > 114) x -= 88;
    }
    capsule_on = 1;
    capsule_sx = (x - HOLE_X) * 256;
    capsule_sy = (y - HOLE_Y) * 256;
    /* velocidade tangencial: entra em orbita, mas a gravidade
     * vai apertando a espiral se ninguem resgatar */
    capsule_vx = clamp_v(-(y - HOLE_Y) * 3, 230);
    capsule_vy = clamp_v((x - HOLE_X) * 3, 230);
    capsule_x = x - 4;
    capsule_y = y - 4;
}

static void kill_ship(void)
{
    deaths_count++;
    death_timer = 36;
    thrust_on = 0;
    sfx_start(4);
}

static void respawn(void)
{
    int i;
    ship_sx = (16 - HOLE_X) * 256;
    ship_sy = (32 - HOLE_Y) * 256;
    ship_vx = 300;              /* embalo tangencial p/ orbitar */
    ship_vy = 60;
    face_x = 1;
    face_y = 0;
    invuln = 120;
    if (energy < 800)
        energy = 800;
    for (i = 0; i < NBUL; i++)
        bul_on[i] = 0;
    for (i = 0; i < NENEMY; i++)
        if (enemy_on[i] &&
            enemy_x[i] < 52 && enemy_y[i] < 76) {
            enemy_on[i] = 0;
            enemy_alive--;
        }
    sync_ship();
}

static void update_world(int input)
{
    int i, j, k, steer, new_level, bs;
    k = 460 + (level - 1) * 45;
    if (k > 640) k = 640;

    /* nivel sobe a cada 4 capsulas resgatadas */
    new_level = 1 + capsules_got / 4;
    if (new_level > level) {
        level = new_level;
        banner_timer = 70;
        add_score(500);
        sfx_start(7);
    }

    if (death_timer > 0) {
        death_timer--;
        if (death_timer == 0) {
            lives--;
            if (lives > 0)
                respawn();
        }
    } else {
        /* propulsao com inercia: acelera, nao teleporta */
        thrust_on = 0;
        if (energy > 0) {
            if (input & MOVE_UP) {
                ship_vy -= 32; face_y = -1; thrust_on = 1;
            }
            if (input & MOVE_DOWN) {
                ship_vy += 32; face_y = 1; thrust_on = 1;
            }
            if (input & MOVE_LEFT) {
                ship_vx -= 32; face_x = -1; thrust_on = 1;
            }
            if (input & MOVE_RIGHT) {
                ship_vx += 32; face_x = 1; thrust_on = 1;
            }
            if (input & (MOVE_UP | MOVE_DOWN |
                         MOVE_LEFT | MOVE_RIGHT)) {
                if ((input & (MOVE_UP | MOVE_DOWN)) == 0)
                    face_y = 0;
                if ((input & (MOVE_LEFT | MOVE_RIGHT)) == 0)
                    face_x = 0;
            }
            if (thrust_on)
                energy--;
        }
        energy_tick++;
        if (energy_tick >= 3) {
            energy_tick = 0;
            if (energy > 0)
                energy--;
        }
        gravity(ship_x + 6, ship_y + 4, &ship_vx, &ship_vy, k);
        integrate(&ship_sx, &ship_sy, &ship_vx, &ship_vy,
                  12, 8, 700);
        sync_ship();
        /* caiu no buraco */
        if (hole_dist2(ship_x + 6, ship_y + 4) < 100) {
            kill_ship();
        }
        /* aviso de proximidade do horizonte */
        if (warn_timer > 0)
            warn_timer--;
        if (death_timer == 0 &&
            hole_dist2(ship_x + 6, ship_y + 4) < 576 &&
            warn_timer == 0) {
            warn_timer = 22;
            if (sfx_frames <= 0)
                sfx_start(3);
        }
        if (fire_cool > 0) fire_cool--;
        if ((input & MOVE_FIRE) && fire_cool == 0 &&
            death_timer == 0) {
            for (i = 0; i < NBUL; i++)
                if (!bul_on[i]) {
                    bs = (face_x != 0 && face_y != 0) ? 540 : 760;
                    bul_on[i] = 1;
                    bul_life[i] = 45;
                    bul_sx[i] = ship_sx;
                    bul_sy[i] = ship_sy;
                    bul_vx[i] = face_x * bs + ship_vx / 3;
                    bul_vy[i] = face_y * bs + ship_vy / 3;
                    bul_x[i] = ship_x + 5;
                    bul_y[i] = ship_y + 3;
                    shots_fired++;
                    fire_cool = 8;
                    sfx_start(1);
                    break;
                }
        }
    }
    if (invuln > 0) invuln--;

    /* nascimento de inimigos e capsulas */
    spawn_timer--;
    if (spawn_timer <= 0) {
        int iv = 110 - level * 10;
        if (iv < 50) iv = 50;
        spawn_timer = iv;
        spawn_enemy();
    }
    if (!capsule_on) {
        capsule_timer--;
        if (capsule_timer <= 0)
            spawn_capsule();
    }

    /* inimigos: gravidade + perseguicao leve da nave */
    steer = 2 + level / 2;
    for (i = 0; i < NENEMY; i++) {
        if (!enemy_on[i])
            continue;
        gravity(enemy_x[i] + 5, enemy_y[i] + 4,
                &enemy_vx[i], &enemy_vy[i], k - 30);
        if (death_timer == 0) {
            int s = enemy_hunter[i] ? steer + 2 : steer;
            if (ship_x > enemy_x[i]) enemy_vx[i] += s;
            if (ship_x < enemy_x[i]) enemy_vx[i] -= s;
            if (ship_y > enemy_y[i]) enemy_vy[i] += s;
            if (ship_y < enemy_y[i]) enemy_vy[i] -= s;
        }
        integrate(&enemy_sx[i], &enemy_sy[i],
                  &enemy_vx[i], &enemy_vy[i], 10, 8,
                  enemy_hunter[i] ? 430 : 360);
        enemy_x[i] = HOLE_X + (enemy_sx[i] >> 8) - 5;
        enemy_y[i] = HOLE_Y + (enemy_sy[i] >> 8) - 4;
        if (hole_dist2(enemy_x[i] + 5, enemy_y[i] + 4) < 81) {
            enemy_on[i] = 0;    /* o buraco devorou: bonus */
            enemy_alive--;
            hole_kills++;
            add_score(100);
            sfx_start(6);
        }
    }
    /* capsula deriva em espiral para o buraco */
    if (capsule_on) {
        gravity(capsule_x + 4, capsule_y + 4,
                &capsule_vx, &capsule_vy, k - 30);
        integrate(&capsule_sx, &capsule_sy,
                  &capsule_vx, &capsule_vy, 8, 8, 520);
        capsule_x = HOLE_X + (capsule_sx >> 8) - 4;
        capsule_y = HOLE_Y + (capsule_sy >> 8) - 4;
        if (hole_dist2(capsule_x + 4, capsule_y + 4) < 81) {
            capsule_on = 0;
            capsules_lost++;
            capsule_timer = 300;
            sfx_start(3);
        }
    }
    /* tiros tambem sao atraidos */
    for (i = 0; i < NBUL; i++) {
        if (!bul_on[i])
            continue;
        gravity(bul_x[i] + 1, bul_y[i] + 1,
                &bul_vx[i], &bul_vy[i], 320);
        bul_sx[i] += bul_vx[i];
        bul_sy[i] += bul_vy[i];
        bul_x[i] = HOLE_X + (bul_sx[i] >> 8) - 1;
        bul_y[i] = HOLE_Y + (bul_sy[i] >> 8) - 1;
        bul_life[i]--;
        if (bul_life[i] <= 0 || bul_x[i] < 1 || bul_x[i] > 124 ||
            bul_y[i] < PLAY_TOP || bul_y[i] > 188 ||
            hole_dist2(bul_x[i] + 1, bul_y[i] + 1) < 64)
            bul_on[i] = 0;
    }
    /* tiro x inimigo */
    for (i = 0; i < NBUL; i++) {
        if (!bul_on[i])
            continue;
        for (j = 0; j < NENEMY; j++) {
            if (!enemy_on[j])
                continue;
            if (boxes_overlap(bul_x[i], bul_y[i], 3, 3,
                              enemy_x[j] + 1, enemy_y[j] + 1,
                              8, 6)) {
                bul_on[i] = 0;
                enemy_hp[j]--;
                if (enemy_hp[j] <= 0) {
                    enemy_on[j] = 0;
                    enemy_alive--;
                    kills_count++;
                    add_score(enemy_hunter[j] ? 250 : 150);
                    sfx_start(6);
                } else {
                    add_score(25);
                    sfx_start(5);
                }
                break;
            }
        }
    }
    if (death_timer > 0)
        return;
    /* nave x inimigos */
    for (i = 0; i < NENEMY; i++) {
        if (!enemy_on[i])
            continue;
        if (invuln == 0 &&
            boxes_overlap(ship_x + 1, ship_y + 1, 10, 6,
                          enemy_x[i] + 1, enemy_y[i] + 1, 8, 6)) {
            enemy_on[i] = 0;
            enemy_alive--;
            kill_ship();
            return;
        }
    }
    /* nave x capsula: resgate, energia e bonus */
    if (capsule_on &&
        boxes_overlap(ship_x, ship_y, 12, 8,
                      capsule_x, capsule_y, 8, 8)) {
        capsule_on = 0;
        capsules_got++;
        capsule_timer = 300;
        energy += 500;
        if (energy > ENERGY_MAX) energy = ENERGY_MAX;
        add_score(300);
        sfx_start(2);
    }
}

static void draw_banner(void)
{
    if (banner_timer > 0) {
        banner_timer--;
        if (banner_timer == 0) {
            rect_fast(24, 62, 80, 18, COL_BLUE);
        } else if (banner_timer == 69) {
            rect_fast(24, 62, 80, 18, COL_GREEN);
            draw_text(34, 66, "NIVEL", COL_BLUE, 2);
            draw_num(76, 66, (unsigned int)level, 2, COL_YELLOW);
            draw_text_c(75, "GRAVIDADE MAIOR", COL_YELLOW, 1);
        }
    }
}

static void draw_explosion(void)
{
    int r;
    if (death_timer == 0)
        return;
    r = (36 - death_timer) / 3;
    if (r > 10) r = 10;
    rect_fast(ship_x + 6 - r, ship_y + 3, r * 2, 2, COL_RED);
    rect_fast(ship_x + 5, ship_y + 4 - r, 2, r * 2, COL_YELLOW);
    rect_fast(ship_x + 6 - r, ship_y + 4 - r, 3, 3, COL_YELLOW);
    rect_fast(ship_x + 4 + r, ship_y + 2 + r, 3, 3, COL_RED);
}

static int play_game(void)
{
    int i, input, prev = 0xFFFF, dt, step, prev_frame;
    unsigned int prev_ticks;
    score = 0;
    lives = 3;
    level = 1;
    energy = ENERGY_MAX;
    next_extra = 8000;
    kills_count = 0;
    hole_kills = 0;
    deaths_count = 0;
    shots_fired = 0;
    capsules_got = 0;
    capsules_lost = 0;
    enemy_alive = 0;
    capsule_on = 0;
    death_timer = 0;
    banner_timer = 0;
    invuln = 90;
    fire_cool = 0;
    spawn_timer = 40;
    capsule_timer = 200;
    warn_timer = 0;
    energy_tick = 0;
    thrust_on = 0;
    ship_sx = (16 - HOLE_X) * 256;
    ship_sy = (32 - HOLE_Y) * 256;
    ship_vx = 300;
    ship_vy = 60;
    face_x = 1;
    face_y = 0;
    for (i = 0; i < NENEMY; i++) enemy_on[i] = 0;
    for (i = 0; i < NBUL; i++) bul_on[i] = 0;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    sync_ship();
    mirror_score();
    spawn_enemy();
    spawn_enemy();
    init_stars();
    draw_background();
    draw_hud();
    draw_sparkles(frame_no, COL_YELLOW);
    draw_entities();
    prev_ticks = ticks;
    while (lives > 0) {
        input = read_input();
        frame_wait();
        dt = (int)(ticks - prev_ticks) / 12;
        prev_ticks = ticks;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        prev_frame = frame_no;
        erase_entities();
        draw_sparkles(prev_frame, COL_BLUE);
        if (death_timer > 0) {
            rect_fast(ship_x - 6, ship_y - 8, 26, 24, COL_BLUE);
            draw_hole();        /* explosao pode cobrir o disco */
        }
        for (step = 0; step < dt; step++) {
            frame_no++;
            update_world(input);
            if (lives <= 0)
                break;
        }
        prev = input;
        (void)prev;
        draw_sparkles(frame_no, COL_YELLOW);
        draw_hud();
        draw_banner();
        draw_entities();
        draw_explosion();
        sfx_tick(dt);
    }
    sound_off();
    return 0;
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_title(void)
{
    rect_fast(0, 0, 128, 192, COL_BLUE);
    init_stars();
    draw_stars();
    draw_text_c(14, "BLACK", COL_RED, 3);
    draw_text_c(12, "BLACK", COL_YELLOW, 3);
    draw_text_c(38, "HOLE", COL_GREEN, 3);
    draw_hole();
    blit_sprite(12, 100, 3, 8, spr_ship, 0);
    rect_fast(8, 103, 3, 3, COL_RED);
    blit_sprite(104, 96, 3, 8, spr_drone, 0);
    blit_sprite(104, 130, 2, 8, spr_capsule, 0);
    blit_sprite(14, 132, 3, 8, spr_hunter, 0);
    draw_text_c(148, "Q A O P PROPULSAO", COL_GREEN, 1);
    draw_text_c(156, "M OU ESPACO ATIRA", COL_GREEN, 1);
    draw_text_c(166, "RESGATE AS CAPSULAS", COL_YELLOW, 1);
    draw_text_c(174, "FUJA DO BURACO!", COL_RED, 1);
    draw_text_c(184, "MARCELO COELHO SILVA", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(2, 2, "RECORDE", COL_GREEN, 1);
        draw_num(32, 2, hi_score, 6, COL_YELLOW);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF, bob = 0, prev_frame;
    draw_title();
    draw_sparkles(frame_no, COL_YELLOW);
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode = input_fire_joy && !input_fire_key;
            return;
        }
        prev = input;
        frame_wait();
        prev_frame = frame_no;
        frame_no++;
        draw_sparkles(prev_frame, COL_BLUE);
        draw_sparkles(frame_no, COL_YELLOW);
        if ((frame_no & 7) == 0) {
            rect_fast(6, 98 + bob, 22, 12, COL_BLUE);
            bob = bob ? 0 : 2;
            rect_fast(8, 103 + bob, 3, 3,
                      (frame_no & 16) ? COL_RED : COL_YELLOW);
            blit_sprite(12, 100 + bob, 3, 8, spr_ship, 0);
        }
        if ((frame_no & 15) == 0) {
            rect_fast(8, 60, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(61, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 92, COL_GREEN);
    rect_fast(16, 54, 96, 88, COL_BLUE);
    draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(28, 86, "PONTOS", COL_GREEN, 1);
    draw_num(58, 86, score, 6, COL_YELLOW);
    draw_text(28, 96, "NIVEL", COL_GREEN, 1);
    draw_num(58, 96, (unsigned int)level, 2, COL_YELLOW);
    draw_text(28, 106, "CAPSULAS", COL_GREEN, 1);
    draw_num(62, 106, (unsigned int)capsules_got, 2, COL_YELLOW);
    draw_text(28, 116, "RECORDE", COL_GREEN, 1);
    draw_num(62, 116, hi_score, 6, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(128, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(136, "FOGO VOLTA", COL_GREEN, 1);
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE))
            return;
        prev = input;
        frame_wait();
        frame_no++;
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
    rng_state = 0xACE1;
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
