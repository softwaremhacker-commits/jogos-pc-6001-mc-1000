/*
 * ASTEROID ESCAPE MC-1000 - conversao homebrew para o CCE MC-1000
 * -----------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada apenas na descricao publica do jogo de fuga de
 * asteroides do NEC PC-6001 (Mycom BASIC, 1987, Mode 1 Page 1).
 * Nenhuma ROM, codigo, arte ou som do original foi copiado;
 * desenhos, regras, sons e textos sao originais, feitos para o
 * hardware do MC-1000. Sequencia 12 do conjunto "Jogos PC 6001 -
 * MC 1000".
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266.
 *
 * Diferente do Asteroid Express (rolagem, combustivel, estacao):
 * aqui e uma ARENA fechada com inercia, no espirito de Asteroids:
 * a nave gira em 16 direcoes, o propulsor acelera e ela deriva,
 * tudo atravessa as bordas e reaparece do outro lado, e cada
 * asteroide atingido SE PARTE em dois menores (grande -> medio
 * -> pequeno) ate sumir. Limpar a arena sobe a onda.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB (pontos/100) e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: azul e o espaco (fundo da arena), amarelo a nave
 *    vetorial e os tiros, verde os asteroides e o HUD, vermelho
 *    o perigo (chama, disco voador, vidas). O CSS=1
 *    (buff/ciano/magenta/laranja) daria fundo magenta ou buff e
 *    tiraria o azul do espaco; o RG6 (256x192, 2 cores) tiraria a
 *    leitura por cor nave/asteroide/disco, entao nao houve duvida
 *    real: CG6 direto, sem segunda imagem.
 *  - Desenho incremental com save-under: fundo (espaco+estrelas)
 *    desenhado uma vez; a cada quadro so as entidades sao
 *    apagadas (bytes sob cada sprite restaurados, ordem inversa)
 *    e redesenhadas (salvando o fundo de todas antes de desenhar
 *    qualquer uma). Nada de apagar a tela toda.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q freia); M/espaco = teclado (Q propulsor,
 *    A freia, O/P giram, M/espaco atira).
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Controles: esquerda/direita giram a nave; cima propulsor
 * (acelera na direcao do bico, com inercia); baixo freia;
 * fogo atira na direcao do bico.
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
    {'J', {7,1,1,5,2}}, 
    {'C', {3,4,4,4,3}},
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
/* asteroides gerados por regra propria (rocha com crateras) */
static const unsigned char spr_ast_big1[] = { 0x00,0x00,0xFC,0x00,0x00,0x00,0x03,0x00,0xFF,0x00,0x00,0x00,0x0F,0x01,0xFF,0x00,0x00,0x00,0x3F,0x05,0xFF,0x40,0xFC,0x00,0x3F,0x01,0xFF,0x00,0xFF,0x00,0x0F,0x00,0xFF,0x00,0xFF,0x00,0x0F,0x00,0xFF,0x00,0xFF,0x40,0x0F,0x00,0xFF,0x01,0xFC,0x50,0x3F,0x00,0xFF,0x00,0xF0,0x40,0x3F,0x00,0xFF,0x10,0xF0,0x00,0x3F,0x00,0xFF,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_ast_big2[] = { 0x00,0x00,0x03,0x00,0xC0,0x00,0x00,0x00,0x3F,0x00,0xF0,0x00,0x3F,0x00,0xFF,0x00,0xF0,0x40,0xFF,0x00,0xFF,0x01,0xFC,0x50,0xFF,0x00,0xFF,0x00,0xFC,0x40,0xFF,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x00,0x3F,0x01,0xFF,0x00,0xF0,0x00,0x3F,0x05,0xFF,0x40,0xF0,0x00,0x0F,0x01,0xFF,0x00,0xF0,0x10,0x00,0x00,0x3F,0x00,0xF0,0x00,0x00,0x00,0x0F,0x00,0xC0,0x00 }; /* 12x12 wb=3 */
static const unsigned char spr_ast_med1[] = { 0x0F,0x00,0x00,0x00,0x3F,0x00,0x00,0x00,0x3F,0x04,0xFF,0x00,0x3F,0x00,0xFF,0x00,0x3F,0x00,0xFC,0x10,0x0F,0x00,0xFC,0x54,0x0F,0x00,0xC0,0x00,0x0F,0x00,0x00,0x00 }; /* 8x8 wb=2 */
static const unsigned char spr_ast_med2[] = { 0x03,0x00,0xC0,0x00,0x03,0x00,0xFC,0x00,0x33,0x00,0xFC,0x10,0xFF,0x00,0xFC,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x04,0xFC,0x00,0x0F,0x00,0xFC,0x00,0x00,0x00,0x3C,0x00 }; /* 8x8 wb=2 */
static const unsigned char spr_ast_small1[] = { 0x0F,0x00,0x00,0x00,0x3F,0x00,0x00,0x00,0x0F,0x04,0xF0,0x00,0x3F,0x00,0xF0,0x00,0xFF,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 6x6 wb=2 */
static const unsigned char spr_ast_small2[] = { 0x00,0x00,0xC0,0x00,0xFF,0x00,0xC0,0x00,0x3F,0x00,0xC0,0x00,0x3F,0x01,0xC0,0x00,0x0F,0x00,0x00,0x00,0x0F,0x00,0x00,0x00 }; /* 6x6 wb=2 */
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
static int sfx_kind; /*1 tiro 2 bonus 3 quebra 4 morte 5 impacto 6 explosao 7 onda/extra*/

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

static const unsigned char sfx_len[8] = {
    0, 10, 36, 16, 40, 8, 22, 60
};

static void sfx_start(int kind)
{
    sfx_kind = kind;
    sfx_frames = sfx_len[kind];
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
        ay_tone(0, 60 + sfx_frames * 18, 10);          /* pulo */
    } else if (sfx_kind == 2) {
        ay_tone(0, 191 - ((36 - sfx_frames) / 9) * 32, 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 300 - sfx_frames * 8, 11);          /* tombo */
    } else if (sfx_kind == 4) {
        ay_tone(0, 100 + (40 - sfx_frames) * 14, 12);  /* morte */
    } else if (sfx_kind == 5) {
        ay_tone(0, 700, 12);                           /* tronco */
    } else if (sfx_kind == 6) {
        ay_noise(8, 12);                               /* respingo */
        ay_tone(0, 400, 6);
    } else {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int ship_x, ship_y;             /* centro da nave */
int ship_angle;                 /* 0..15, 0 = bico para cima */
int ship_vx, ship_vy;           /* 1/16 px por quadro */
unsigned int score;
int lives;
int wave;
int kills_count;                /* asteroides destruidos de vez */
int splits_count;               /* asteroides que se partiram */
int deaths_count;
int shots_fired;
int ast_alive;
int saucer_on, saucer_x, saucer_y;
int ast_x[12], ast_y[12], ast_on[12], ast_size[12]; /* 3/2/1 */
int invuln;
int thrusting;

static unsigned int hi_score;
static int frame_no;
static int fire_cool;
static int rot_cool;
static int death_timer;
static int pending_respawn;
static int banner_timer;
static int saucer_timer;
static int saucer_vx, saucer_vy;
static int next_extra;
static unsigned int rng_state;
int ship_fx, ship_fy;    /* centro * 16 */
int ast_fx[12], ast_fy[12], ast_vx[12], ast_vy[12];
static int bul_fx[6], bul_fy[6], bul_vx[6], bul_vy[6];
static unsigned char bul_on[6], bul_life[6];
static unsigned char star_x[28], star_y[28];
static int hud_score, hud_lives, hud_wave, hud_rocks;

#define PLAY_TOP 18
#define NAST 12
#define NBUL 6

/* direcoes do bico: 0=cima, sentido horario, vetor * 16 */
static const signed char dir_x[16] = {
    0, 6, 11, 15, 16, 15, 11, 6, 0, -6, -11, -15, -16, -15, -11, -6
};
static const signed char dir_y[16] = {
    -16, -15, -11, -6, 0, 6, 11, 15, 16, 15, 11, 6, 0, -6, -11, -15
};

/* save-under generico: 0 nave, 1-12 asteroides, 13-18 tiros,
 * 19 disco. Salva TODOS antes de desenhar qualquer um (fundo
 * limpo) e restaura na ordem inversa ao apagar. */
#define NSAVE 20
static unsigned char buf_ship[85], buf_ast[576], buf_bul[48],
                     buf_saucer[28];
static unsigned char *save_buf[NSAVE] = {
    buf_ship,
    buf_ast, buf_ast + 48, buf_ast + 96, buf_ast + 144,
    buf_ast + 192, buf_ast + 240, buf_ast + 288, buf_ast + 336,
    buf_ast + 384, buf_ast + 432, buf_ast + 480, buf_ast + 528,
    buf_bul, buf_bul + 8, buf_bul + 16, buf_bul + 24,
    buf_bul + 32, buf_bul + 40,
    buf_saucer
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
        next_extra += 10000;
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

static const unsigned char dim_of[4] = {0, 6, 8, 12};
#define ast_dim(size) dim_of[size]

/* ---------------- fundo: arena azul + estrelas fixas ------------- */
static void init_stars(void)
{
    int i;
    for (i = 0; i < 28; i++) {
        star_x[i] = (int)rnd() & 127;
        star_y[i] = PLAY_TOP + ((int)rnd() & 127) + ((int)rnd() & 31);
    }
}

static void draw_stars(void)
{
    int i;
    for (i = 0; i < 28; i++)
        plot(star_x[i], star_y[i],
             (i & 3) == 0 ? COL_YELLOW : COL_GREEN);
}

static void draw_background(void)
{
    rect_fast(0, 0, 128, 192, COL_BLUE);
    rect_fast(0, 0, 128, 16, COL_GREEN);
    rect_fast(0, 16, 128, 2, COL_YELLOW);
    draw_text(2, 2, "PONTOS", COL_BLUE, 1);
    draw_text(70, 2, "ONDA", COL_BLUE, 1);
    draw_text(2, 9, "ROCHAS", COL_BLUE, 1);
    hud_score = -1; hud_lives = -1; hud_wave = -1; hud_rocks = -1;
    draw_stars();
}

static void draw_hud(void)
{
    int i;
    if (hud_score != (int)score) {
        hud_score = (int)score;
        rect_fast(28, 2, 26, 5, COL_GREEN);
        draw_num(28, 2, score, 6, COL_YELLOW);
    }
    if (hud_wave != wave) {
        hud_wave = wave;
        rect_fast(90, 2, 10, 5, COL_GREEN);
        draw_num(90, 2, (unsigned int)wave, 2, COL_YELLOW);
    }
    if (hud_lives != lives) {
        hud_lives = lives;
        rect_fast(104, 1, 23, 7, COL_GREEN);
        for (i = 0; i < lives && i < 5; i++)
            rect_fast(104 + i * 5, 3, 3, 3, COL_RED);
    }
    if (hud_rocks != ast_alive) {
        hud_rocks = ast_alive;
        rect_fast(28, 9, 10, 5, COL_GREEN);
        draw_num(28, 9, (unsigned int)ast_alive, 2, COL_YELLOW);
        draw_text(52, 9, "QUEBRE TODAS", COL_BLUE, 1);
    }
}

/* ---------------- nave vetorial (triangulo que gira) ------------- */
static void draw_line(int x0, int y0, int x1, int y1,
                      unsigned char c)
{
    int dx, dy, sx, sy, err, e2;
    dx = x1 - x0; if (dx < 0) dx = -dx;
    dy = y1 - y0; if (dy < 0) dy = -dy;
    sx = x0 < x1 ? 1 : -1;
    sy = y0 < y1 ? 1 : -1;
    err = dx - dy;
    for (;;) {
        plot(x0, y0, c);
        if (x0 == x1 && y0 == y1)
            break;
        e2 = err * 2;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx)  { err += dx; y0 += sy; }
    }
}

/* vertices da nave por direcao: bico, traseira esq/dir, chama */
static const signed char ship_pts[16][8] = {
    {0,-7,5,5,-5,5,0,8},
    {2,-6,3,5,-5,3,-3,7},
    {4,-4,0,6,-6,0,-5,5},
    {6,-2,-3,5,-5,-3,-7,3},
    {7,0,-5,5,-5,-5,-8,0},
    {6,2,-5,3,-3,-5,-7,-3},
    {4,4,-6,0,0,-6,-5,-5},
    {2,6,-5,-3,3,-5,-3,-7},
    {0,7,-5,-5,5,-5,0,-8},
    {-2,6,-3,-5,5,-3,3,-7},
    {-4,4,0,-6,6,0,5,-5},
    {-6,2,3,-5,5,3,7,-3},
    {-7,0,5,-5,5,5,8,0},
    {-6,-2,5,-3,3,5,7,3},
    {-4,-4,6,0,0,6,5,5},
    {-2,-6,5,3,-3,5,3,7},
};

static void draw_ship_at(int cx, int cy, int angle, int flame)
{
    const signed char *p = ship_pts[angle];
    if (flame)
        draw_line(cx + ((p[2] + p[4]) >> 1),
                  cy + ((p[3] + p[5]) >> 1),
                  cx + p[6], cy + p[7],
                  (frame_no & 2) ? COL_RED : COL_YELLOW);
    draw_line(cx + p[0], cy + p[1], cx + p[2], cy + p[3],
              COL_YELLOW);
    draw_line(cx + p[0], cy + p[1], cx + p[4], cy + p[5],
              COL_YELLOW);
    draw_line(cx + p[2], cy + p[3], cx + p[4], cy + p[5],
              COL_YELLOW);
    plot(cx, cy, COL_RED);
}

static void draw_saucer(void)
{
    rect_fast(saucer_x + 3, saucer_y, 6, 3, COL_YELLOW);
    rect_fast(saucer_x, saucer_y + 3, 12, 3, COL_RED);
    plot(saucer_x + 2, saucer_y + 4, COL_GREEN);
    plot(saucer_x + 6, saucer_y + 4,
         (frame_no & 8) ? COL_YELLOW : COL_GREEN);
    plot(saucer_x + 9, saucer_y + 4, COL_GREEN);
}

static void draw_entities(void)
{
    int i, blink, dim;
    /* salva o fundo de todos antes de desenhar qualquer um */
    if (saucer_on)
        save_under(19, saucer_x, saucer_y, 4, 7);
    for (i = 0; i < NAST; i++)
        if (ast_on[i]) {
            dim = ast_dim(ast_size[i]);
            save_under(1 + i, ast_x[i], ast_y[i], 4, dim);
        }
    for (i = 0; i < NBUL; i++)
        if (bul_on[i])
            save_under(13 + i, bul_fx[i] >> 4, bul_fy[i] >> 4, 2, 3);
    save_under(0, ship_x - 8, ship_y - 8, 5, 17);

    if (saucer_on)
        draw_saucer();
    for (i = 0; i < NAST; i++) {
        int alt;
        if (!ast_on[i])
            continue;
        alt = ((frame_no >> 4) ^ i) & 1;
        if (ast_size[i] == 3)
            blit_sprite(ast_x[i], ast_y[i], 3, 12,
                        alt ? spr_ast_big2 : spr_ast_big1, 0);
        else if (ast_size[i] == 2)
            blit_sprite(ast_x[i], ast_y[i], 2, 8,
                        alt ? spr_ast_med2 : spr_ast_med1, 0);
        else
            blit_sprite(ast_x[i], ast_y[i], 2, 6,
                        alt ? spr_ast_small2 : spr_ast_small1, 0);
    }
    for (i = 0; i < NBUL; i++)
        if (bul_on[i])
            rect_fast(bul_fx[i] >> 4, bul_fy[i] >> 4, 2, 2,
                      COL_YELLOW);
    blink = invuln > 0 && ((frame_no >> 2) & 1);
    if (death_timer == 0 && !pending_respawn && !blink)
        draw_ship_at(ship_x, ship_y, ship_angle, thrusting);
}

/* ---------------- mundo: arena com inercia ----------------------- */
static int clamp_vel(int v, int lim)
{
    if (v > lim) return lim;
    if (v < -lim) return -lim;
    return v;
}

static void spawn_ast(int size, int cx, int cy, int vx, int vy)
{
    int i, dim = ast_dim(size);
    for (i = 0; i < NAST; i++) {
        if (ast_on[i])
            continue;
        ast_on[i] = 1;
        ast_size[i] = size;
        ast_fx[i] = (cx - dim / 2) * 16;
        ast_fy[i] = (cy - dim / 2) * 16;
        if (ast_fx[i] < 0) ast_fx[i] = 0;
        if (ast_fx[i] > (128 - dim) * 16)
            ast_fx[i] = (128 - dim) * 16;
        if (ast_fy[i] < PLAY_TOP * 16) ast_fy[i] = PLAY_TOP * 16;
        if (ast_fy[i] > (192 - dim) * 16)
            ast_fy[i] = (192 - dim) * 16;
        ast_x[i] = ast_fx[i] >> 4;
        ast_y[i] = ast_fy[i] >> 4;
        ast_vx[i] = vx;
        ast_vy[i] = vy;
        ast_alive++;
        return;
    }
}

static int rand_vel(void)
{
    int v = (int)(rnd() & 31) - 16;
    if (v >= -3 && v <= 3)
        v += v >= 0 ? 7 : -7;
    return v;
}

static void start_wave(void)
{
    int i, n, cx, cy;
    for (i = 0; i < NAST; i++) ast_on[i] = 0;
    for (i = 0; i < NBUL; i++) bul_on[i] = 0;
    ast_alive = 0;
    n = 2 + wave;
    if (n > 6) n = 6;
    for (i = 0; i < n; i++) {
        /* nasce longe do centro, perto das bordas */
        if (i & 1) {
            cx = 14 + ((int)rnd() & 63) + ((int)rnd() & 31);
            cy = (i & 2) ? 34 : 176;
        } else {
            cx = (i & 2) ? 14 : 114;
            cy = 40 + ((int)rnd() & 127);
        }
        spawn_ast(3, cx, cy, (rand_vel() >> 1) + wave,
                  (rand_vel() >> 1) + wave);
    }
    if (invuln < 60) invuln = 60;
}

static void kill_ship(void)
{
    deaths_count++;
    death_timer = 36;
    pending_respawn = 0;
    thrusting = 0;
    sfx_start(4);
}

static int center_clear(void)
{
    int i, dim;
    for (i = 0; i < NAST; i++) {
        if (!ast_on[i])
            continue;
        dim = ast_dim(ast_size[i]);
        if (boxes_overlap(64 - 16, 105 - 16, 32, 32,
                          ast_x[i], ast_y[i], dim, dim))
            return 0;
    }
    return 1;
}

static void respawn(void)
{
    ship_fx = 64 * 16;
    ship_fy = 105 * 16;
    ship_x = 64;
    ship_y = 105;
    ship_vx = 0;
    ship_vy = 0;
    ship_angle = 0;
    invuln = 120;
    pending_respawn = 0;
}

/* asteroide atingido: parte em dois menores ou some */
static void break_ast(int j)
{
    int size = ast_size[j];
    int dim = ast_dim(size);
    int cx = ast_x[j] + dim / 2, cy = ast_y[j] + dim / 2;
    int pvx = ast_vx[j], pvy = ast_vy[j];
    ast_on[j] = 0;
    ast_alive--;
    if (size > 1) {
        splits_count++;
        add_score(size == 3 ? 20 : 50);
        spawn_ast(size - 1, cx, cy,
                  clamp_vel(pvx + (rand_vel() >> 1) + 4, 30),
                  clamp_vel(pvy + (rand_vel() >> 1) + 4, 30));
        spawn_ast(size - 1, cx, cy,
                  clamp_vel(pvx - (rand_vel() >> 1) - 4, 30),
                  clamp_vel(pvy - (rand_vel() >> 1) - 4, 30));
        sfx_start(3);
    } else {
        kills_count++;
        add_score(100);
        sfx_start(5);
    }
}

static void update_world(int input)
{
    int i, j, dim;
    thrusting = 0;
    if (death_timer > 0) {
        death_timer--;
        if (death_timer == 0) {
            if (!pending_respawn) {
                lives--;
                pending_respawn = 1;
            }
            if (lives > 0) {
                if (center_clear())
                    respawn();
                else
                    death_timer = 10;   /* espera o centro limpar */
            }
        }
    } else if (!pending_respawn) {
        /* girar */
        if (rot_cool > 0) rot_cool--;
        if (rot_cool == 0) {
            if (input & MOVE_LEFT) {
                ship_angle = (ship_angle + 15) & 15;
                rot_cool = 3;
            } else if (input & MOVE_RIGHT) {
                ship_angle = (ship_angle + 1) & 15;
                rot_cool = 3;
            }
        }
        /* propulsor: acelera no bico; a inercia faz o resto */
        if (input & MOVE_UP) {
            thrusting = 1;
            ship_vx += dir_x[ship_angle] >> 3;
            ship_vy += dir_y[ship_angle] >> 3;
            ship_vx = clamp_vel(ship_vx, 44);
            ship_vy = clamp_vel(ship_vy, 44);
        }
        /* freio: amortece a deriva */
        if (input & MOVE_DOWN) {
            ship_vx -= ship_vx >> 2;
            ship_vy -= ship_vy >> 2;
        }
        ship_fx += ship_vx;
        ship_fy += ship_vy;
        if (ship_fx < 0) ship_fx += 128 * 16;
        if (ship_fx >= 128 * 16) ship_fx -= 128 * 16;
        if (ship_fy < PLAY_TOP * 16) ship_fy += 174 * 16;
        if (ship_fy >= 192 * 16) ship_fy -= 174 * 16;
        ship_x = ship_fx >> 4;
        ship_y = ship_fy >> 4;
        /* atirar na direcao do bico, somando metade da deriva */
        if (fire_cool > 0) fire_cool--;
        if ((input & MOVE_FIRE) && fire_cool == 0) {
            for (i = 0; i < NBUL; i++)
                if (!bul_on[i]) {
                    bul_on[i] = 1;
                    bul_life[i] = 42;
                    bul_fx[i] = ship_fx + dir_x[ship_angle] * 8;
                    bul_fy[i] = ship_fy + dir_y[ship_angle] * 8;
                    bul_vx[i] = dir_x[ship_angle] * 4 +
                                (ship_vx >> 1);
                    bul_vy[i] = dir_y[ship_angle] * 4 +
                                (ship_vy >> 1);
                    shots_fired++;
                    fire_cool = 8;
                    sfx_start(1);
                    break;
                }
        }
    }
    if (invuln > 0) invuln--;

    /* asteroides derivam e atravessam as bordas */
    for (i = 0; i < NAST; i++) {
        if (!ast_on[i])
            continue;
        dim = ast_dim(ast_size[i]);
        ast_fx[i] += ast_vx[i];
        ast_fy[i] += ast_vy[i];
        if (ast_fx[i] < 0) ast_fx[i] = (128 - dim) * 16;
        if (ast_fx[i] > (128 - dim) * 16) ast_fx[i] = 0;
        if (ast_fy[i] < PLAY_TOP * 16)
            ast_fy[i] = (192 - dim) * 16;
        if (ast_fy[i] > (192 - dim) * 16)
            ast_fy[i] = PLAY_TOP * 16;
        ast_x[i] = ast_fx[i] >> 4;
        ast_y[i] = ast_fy[i] >> 4;
    }
    /* disco voador de bonus atravessa a arena */
    if (saucer_on) {
        saucer_x += saucer_vx;
        if ((frame_no & 7) == 0) {
            saucer_y += saucer_vy;
            if (saucer_y < 26) saucer_vy = 1;
            if (saucer_y > 172) saucer_vy = -1;
        }
        if (saucer_x < 0 || saucer_x > 116)
            saucer_on = 0;
    } else {
        saucer_timer--;
        if (saucer_timer <= 0) {
            saucer_timer = 1000;
            saucer_on = 1;
            saucer_vx = (rnd() & 1) ? 1 : -1;
            saucer_x = saucer_vx > 0 ? 0 : 116;
            saucer_y = 36 + ((int)rnd() & 127);
            saucer_vy = (rnd() & 1) ? 1 : -1;
        }
    }
    /* tiros derivam com vida curta e atravessam as bordas */
    for (i = 0; i < NBUL; i++) {
        if (!bul_on[i])
            continue;
        bul_fx[i] += bul_vx[i];
        bul_fy[i] += bul_vy[i];
        if (bul_fx[i] < 0) bul_fx[i] += 128 * 16;
        if (bul_fx[i] >= 128 * 16) bul_fx[i] -= 128 * 16;
        if (bul_fy[i] < PLAY_TOP * 16) bul_fy[i] += 174 * 16;
        if (bul_fy[i] >= 192 * 16) bul_fy[i] -= 174 * 16;
        if (--bul_life[i] <= 0)
            bul_on[i] = 0;
    }
    /* tiro x asteroide (parte) e tiro x disco (bonus) */
    for (i = 0; i < NBUL; i++) {
        if (!bul_on[i])
            continue;
        for (j = 0; j < NAST; j++) {
            if (!ast_on[j])
                continue;
            dim = ast_dim(ast_size[j]);
            if (boxes_overlap(bul_fx[i] >> 4, bul_fy[i] >> 4, 2, 2,
                              ast_x[j] + 1, ast_y[j] + 1,
                              dim - 2, dim - 2)) {
                bul_on[i] = 0;
                break_ast(j);
                break;
            }
        }
        if (bul_on[i] && saucer_on &&
            boxes_overlap(bul_fx[i] >> 4, bul_fy[i] >> 4, 2, 2,
                          saucer_x, saucer_y, 12, 7)) {
            bul_on[i] = 0;
            saucer_on = 0;
            add_score(300);
            sfx_start(6);
        }
    }
    /* arena limpa: proxima onda, mais rochas */
    if (ast_alive == 0 && death_timer == 0 && lives > 0) {
        wave++;
        banner_timer = 70;
        add_score(250);
        sfx_start(7);
        start_wave();
        return;
    }
    if (death_timer > 0 || pending_respawn)
        return;
    /* nave x asteroides e disco */
    if (invuln == 0) {
        for (i = 0; i < NAST; i++) {
            if (!ast_on[i])
                continue;
            dim = ast_dim(ast_size[i]);
            if (boxes_overlap(ship_x - 3, ship_y - 3, 7, 7,
                              ast_x[i] + 1, ast_y[i] + 1,
                              dim - 2, dim - 2)) {
                break_ast(i);
                kill_ship();
                return;
            }
        }
        if (saucer_on &&
            boxes_overlap(ship_x - 3, ship_y - 3, 7, 7,
                          saucer_x, saucer_y, 12, 7)) {
            saucer_on = 0;
            kill_ship();
        }
    }
}

static void draw_banner(void)
{
    if (banner_timer > 0) {
        banner_timer--;
        if (banner_timer == 0) {
            rect_fast(24, 84, 80, 18, COL_BLUE);
            draw_stars();
        } else if (banner_timer == 69) {
            rect_fast(24, 84, 80, 18, COL_GREEN);
            draw_text(34, 88, "ONDA", COL_BLUE, 2);
            draw_num(72, 88, (unsigned int)wave, 2, COL_YELLOW);
            draw_text_c(97, "MAIS ROCHAS", COL_YELLOW, 1);
        }
    }
}

static void draw_explosion(void)
{
    int r;
    if (death_timer == 0 || pending_respawn)
        return;
    r = (36 - death_timer) / 3;
    if (r > 10) r = 10;
    rect_fast(ship_x - r, ship_y - 1, r * 2, 2, COL_RED);
    rect_fast(ship_x - 1, ship_y - r, 2, r * 2, COL_YELLOW);
    rect_fast(ship_x - r, ship_y - r, 3, 3, COL_YELLOW);
    rect_fast(ship_x + r - 2, ship_y + r - 2, 3, 3, COL_RED);
}

static int play_game(void)
{
    int i, input, dt, step;
    unsigned int prev_ticks;
    score = 0;
    lives = 3;
    wave = 1;
    next_extra = 10000;
    kills_count = 0;
    splits_count = 0;
    deaths_count = 0;
    shots_fired = 0;
    saucer_on = 0;
    saucer_timer = 750;
    death_timer = 0;
    pending_respawn = 0;
    banner_timer = 0;
    invuln = 90;
    fire_cool = 0;
    rot_cool = 0;
    thrusting = 0;
    ship_fx = 64 * 16;
    ship_fy = 105 * 16;
    ship_x = 64;
    ship_y = 105;
    ship_vx = 0;
    ship_vy = 0;
    ship_angle = 0;
    for (i = 0; i < NSAVE; i++) save_on[i] = 0;
    mirror_score();
    start_wave();
    init_stars();
    draw_background();
    draw_hud();
    draw_entities();
    prev_ticks = ticks;
    while (lives > 0) {
        input = read_input();
        frame_wait();
        dt = (int)(ticks - prev_ticks) / 12;
        prev_ticks = ticks;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        erase_entities();
        if (death_timer > 0 && !pending_respawn) {
            rect_fast(ship_x - 12, ship_y - 12, 25, 25, COL_BLUE);
            draw_stars();
        }
        for (step = 0; step < dt; step++) {
            frame_no++;
            update_world(input);
            if (lives <= 0)
                break;
        }
        draw_hud();
        draw_banner();
        draw_entities();
        draw_explosion();
        sfx_tick(dt);
        /* ruido do propulsor quando nenhum efeito esta tocando */
        if (sfx_frames <= 0)
            ay_noise(22, thrusting ? 6 : 0);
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
    draw_text_c(16, "ASTEROID", COL_RED, 3);
    draw_text_c(14, "ASTEROID", COL_YELLOW, 3);
    draw_text_c(42, "ESCAPE", COL_GREEN, 3);
    blit_sprite(12, 72, 3, 12, spr_ast_big1, 0);
    blit_sprite(102, 78, 2, 8, spr_ast_med1, 0);
    blit_sprite(88, 98, 2, 6, spr_ast_small1, 0);
    blit_sprite(24, 100, 2, 6, spr_ast_small2, 0);
    saucer_on = 1; saucer_x = 8; saucer_y = 118;
    draw_saucer();
    saucer_on = 0;
    draw_ship_at(64, 84, 2, 1);
    draw_text_c(132, "ARENA COM INERCIA", COL_YELLOW, 1);
    draw_text_c(140, "O P GIRAM - Q PROPULSOR", COL_GREEN, 1);
    draw_text_c(148, "A FREIA - M ATIRA", COL_GREEN, 1);
    draw_text_c(158, "QUEBRE AS ROCHAS", COL_YELLOW, 1);
    draw_text_c(166, "ELAS SE PARTEM!", COL_RED, 1);
    draw_text_c(178, "MARCELO COELHO SILVA", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(34, 186, "RECORDE", COL_GREEN, 1);
        draw_num(66, 186, hi_score, 6, COL_YELLOW);
    }
}

static void title_screen(void)
{
    int input, prev = 0xFFFF, angle = 2;
    draw_title();
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            control_joystick_mode = input_fire_joy && !input_fire_key;
            return;
        }
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 7) == 0) {
            rect_fast(52, 72, 25, 25, COL_BLUE);
            angle = (angle + 1) & 15;
            draw_ship_at(64, 84, angle, 1);
        }
        if ((frame_no & 15) == 0) {
            rect_fast(8, 108, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(109, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(28, 86, "PONTOS", COL_GREEN, 1);
    draw_num(58, 86, score, 6, COL_YELLOW);
    draw_text(28, 96, "ONDA", COL_GREEN, 1);
    draw_num(58, 96, (unsigned int)wave, 2, COL_YELLOW);
    draw_text(28, 106, "RECORDE", COL_GREEN, 1);
    draw_num(62, 106, hi_score, 6, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(118, "NOVO RECORDE!", COL_RED, 1);
    draw_text_c(126, "FOGO VOLTA", COL_GREEN, 1);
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
