/*
 * ROBOT BOMBER MC-1000 - conversao homebrew para o CCE MC-1000
 * ------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), da arena de tela unica do RB-1710 / Robot Bomber
 * (ONION software, PC-6001 RAM16K Page1, 1982), inspirado em
 * Robotron: 2084: o jogador no centro da arena, robos
 * perseguindo de todos os lados, humanos para resgatar
 * encostando neles, eletrodos mortais espalhados e ondas
 * seguintes cada vez mais cheias e rapidas. Nenhuma ROM foi
 * baixada e nenhum codigo, desenho ou som do original foi
 * copiado; sprites, sons e regras de pontuacao sao originais,
 * feitos para o hardware do MC-1000 a partir de descricoes
 * publicas. Sequencia 05 do conjunto "Jogos PC 6001 - MC 1000".
 * Credito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
 * OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall!/Berzerk MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado
 *    em MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CG6 e o
 *    certo aqui (e nao o RG6/HGR de 256x192 em 2 cores): numa
 *    arena cheia a cor e a leitura do jogo - jogador verde,
 *    humanos amarelos, robos vermelhos, eletrodos amarelos com
 *    nucleo vermelho sobre fundo azul. Com CSS=1 (buff/ciano/
 *    magenta/laranja) o fundo viraria magenta e humanos e
 *    robos perderiam o contraste de "salvar x fugir".
 *  - Desenho incremental: arena desenhada uma vez por onda;
 *    dentro da onda so as entidades sao apagadas (save-under)
 *    e redesenhadas, nunca a tela toda.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados, M/espaco atira). Sem isso Q geraria
 *    sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Controles (um controle so, adaptacao do twin-stick): a
 * direcao move em 8 direcoes E mira; segurando o fogo, atira
 * na direcao apontada (ou na ultima, se soltar a direcao) e
 * continua andando, mais devagar. Mover e atirar ao mesmo
 * tempo, sem precisar de segundo joystick.
 */

#pragma output nostreams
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

#define HUD_H       16
#define MAXROBOTS   10
#define MAXHUMANS   4
#define MAXELEC     5
#define MAXBULLETS  8

static void plot(int x, int y, unsigned char c);
static void rect_fast(int x, int y, int w, int h, unsigned char c);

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

/* ---------------- fonte 3x5 original (15 bits por glifo) ---- */
static const char font_chars[] = " 0123456789ABCDEFGHIJKLMNOPRSTUVYZ-!";
static const unsigned int font_bits[] = {
    0x0000, 0xF6DE, 0x592E, 0xE7CE, 0xE59E, 0xB792, 0xF39E, 0xF3DE, 0xE524, 0xF7DE, 0xF79E, 0x57DA, 0xD75C, 0x7246, 0xD6DC, 0xF34E, 0xF348, 0x72D6, 0xB7DA, 0xE92E, 0x24D4, 0xB75A, 0x924E, 0xBFDA, 0xBFFA, 0x56D4, 0xD748, 0xD75A, 0x711C, 0xE924, 0xB6DE, 0xB6D4, 0xB524, 0xE54E, 0x0380, 0x4904
};

static void draw_text(int x, int y, const char *s, unsigned char c,
                      int scale)
{
    int r, col, idx;
    unsigned int bits;
    for (; *s; s++) {
        idx = 0;
        while (font_chars[idx] && font_chars[idx] != *s)
            idx++;
        bits = font_bits[idx];
        for (r = 0; r < 5; r++)
            for (col = 0; col < 3; col++) {
                if (bits & 0x8000)
                    rect_fast(x + col + col * (scale - 1),
                              y + r + r * (scale - 1),
                              scale, scale, c);
                bits <<= 1;
            }
        x += 4 * scale;
    }
}

static void draw_num(int x, int y, unsigned int value, int digits,
                     unsigned char c)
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


/* sprites originais 8x12 (mascara+dados 2bpp por linha) */
static const unsigned char spr_player[] = { 0x0F,0x00,0xF0,0x00,0x3F,0x00,0xFC,0x00,0x3F,0x05,0xF0,0x00,0x3F,0x00,0xFC,0x00,0x0F,0x00,0xF0,0x00,0x3F,0x00,0xFF,0x01,0xFF,0x00,0xFC,0x00,0x3F,0x00,0xC0,0x00,0x0F,0x00,0xF0,0x00,0x3C,0x00,0x3C,0x00,0x3C,0x00,0x3C,0x00,0xFC,0x00,0x3F,0x00 }; /* 8x12 wb=2 */
static const unsigned char spr_robot[] = { 0x30,0x30,0x0C,0x0C,0x0C,0x0C,0x30,0x30,0x3F,0x3F,0xFC,0xFC,0xFF,0xFF,0xFF,0xFF,0xFF,0xDF,0xFF,0xF7,0xFF,0xFF,0xFF,0xFF,0x3F,0x3F,0xFC,0xFC,0xFF,0xFF,0xFF,0xFF,0xCF,0xCF,0xF3,0xF3,0x0C,0x0C,0x30,0x30,0x3C,0x3C,0x3C,0x3C,0xFC,0xFC,0x3F,0x3F }; /* 8x12 wb=2 */
static const unsigned char spr_shooter[] = { 0x03,0x01,0xC0,0x40,0x0F,0x07,0xF0,0xD0,0x3F,0x3F,0xFC,0xFC,0xFF,0xF7,0xFF,0xDF,0xFF,0xFF,0xFF,0xFF,0x3F,0x35,0xFC,0x5C,0xFF,0xFF,0xFF,0xFF,0x3F,0x3F,0xFC,0xFC,0x0C,0x0C,0x30,0x30,0x3C,0x3C,0x3C,0x3C,0x30,0x30,0x0C,0x0C,0xF0,0xF0,0x0F,0x0F }; /* 8x12 wb=2 */
static const unsigned char spr_heavy[] = { 0xF0,0xF0,0x0F,0x0F,0xFC,0xFC,0x3F,0x3F,0x3F,0x3F,0xFC,0xFC,0xFF,0xFF,0xFF,0xFF,0xFF,0xD7,0xFF,0xD7,0xFF,0xFF,0xFF,0xFF,0xFF,0xF5,0xFF,0x5F,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x3F,0x3F,0xFC,0xFC,0x3C,0x3C,0x3C,0x3C,0xFC,0xFC,0x3F,0x3F }; /* 8x12 wb=2 */
static const unsigned char spr_human[] = { 0x0F,0x05,0xF0,0x50,0x3F,0x15,0xFC,0x54,0x3F,0x10,0xFC,0x44,0x3F,0x15,0xFC,0x54,0x0F,0x05,0xF0,0x50,0x3F,0x15,0xFC,0x54,0xF3,0x51,0xCF,0x45,0x0F,0x05,0xF0,0x50,0x0C,0x04,0x30,0x10,0x0C,0x04,0x30,0x10,0x3C,0x14,0x3C,0x14,0x3C,0x14,0x3C,0x14 }; /* 8x12 wb=2 */
static const unsigned char spr_explosion[] = { 0xC3,0x43,0xC3,0xC1,0x33,0x13,0xCC,0xC4,0x0F,0x07,0xF0,0xD0,0xCF,0xC5,0xF3,0x53,0x3F,0x37,0xFC,0xDC,0xFF,0x5F,0xFF,0xF5,0x3F,0x37,0xFC,0xDC,0xCF,0xC5,0xF3,0x53,0x0F,0x07,0xF0,0xD0,0x33,0x13,0xCC,0xC4,0xC3,0x43,0xC3,0xC1,0x00,0x00,0x00,0x00 }; /* 8x12 wb=2 */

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
    if (scan_line(0x7F) & 0x02) input |= MOVE_LEFT;   /* O */
    if (scan_line(0xFE) & 0x04) input |= MOVE_RIGHT;  /* P */
    input_fire_key = (scan_line(0xDF) & 0x02) != 0 ||  /* M */
                     (scan_line(0xEF) & 0x08) != 0;    /* espaco */
    if (input_fire_joy || input_fire_key)
        input |= MOVE_FIRE;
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
 * Canal A: efeitos. Ruido no canal C: explosoes e choque.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. Sons originais. */
#define AY_MIXER 0x5C

static int sfx_frames;
static int sfx_kind;

static void ay_write(unsigned char reg, unsigned char val)
{
    z80_outp(0x20, reg);
    z80_outp(0x60, val);
}

static void ay_tone(int chan, int period, int vol)
{
    ay_write((unsigned char)(chan * 2), (unsigned char)period);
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
    int chan;
    ay_write(7, AY_MIXER);
    for (chan = 0; chan < 3; chan++)
        ay_tone(chan, 0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
}

static void sound_off(void)
{
    ay_tone(0, 0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
}

/* tipos: 1 tiro 3 explosao/choque 4 morte
 * 5 bonus 6 alarme do Otto */
static void sfx_start(int kind)
{
    sfx_kind = kind;
    {
        static const unsigned char dur[7] =
            {0, 12, 10, 18, 45, 40, 36};
        sfx_frames = dur[kind];
    }
}

static void sfx_tick(int dt)
{
    int elapsed;
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
        return;
    }
    if (sfx_kind == 1) {
        ay_tone(0, 70 + (12 - sfx_frames) * 26, 11);   /* tiro */
    } else if (sfx_kind == 3) {
        ay_noise(9, 12);                               /* explosao */
        ay_tone(0, 420, 7);
    } else if (sfx_kind == 4) {
        ay_tone(0, 110 + (45 - sfx_frames) * 11, 12);  /* morte */
        ay_noise(12, 6);
    } else if (sfx_kind == 5) {
        elapsed = 40 - sfx_frames;                     /* bonus */
        ay_tone(0, 191 - (elapsed / 8) * 24, 11);
    } else if (sfx_kind == 6) {
        ay_tone(0, ((36 - sfx_frames) / 6) & 1 ? 150 : 230, 11);
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int player_x, player_y;
int player_fx, player_fy;
int wave_no;
unsigned int score;
int lives;
int robots_alive, robots_total;
int humans_alive, humans_total, humans_rescued, rescue_chain;
int player_bullets_active, enemy_bullets_active;
int shots_fired, robots_killed, bonus_last, death_cause;
int game_state;                 /* 0 titulo 1 jogando 2 fim */
int invuln;
/* robos: fx,fy em 1/16 px; x,y pixel; state 0 fora 1 vivo
 * 2 explodindo; type 0 perseguidor 1 atirador 2 pesado.
 * Layout fixo de 12 bytes, o smoke test le os bytes daqui. */
struct Robot {
    int fx, fy;
    unsigned char x, y, state, type, hp, cooldown, dying, pad;
};
struct Robot robots[MAXROBOTS];
/* humanos: layout fixo de 10 bytes */
struct Human {
    int fx, fy;
    unsigned char x, y, state, dir, timer, pad;
};
struct Human humans[MAXHUMANS];
unsigned char electrode_x[MAXELEC];
unsigned char electrode_y[MAXELEC];
int electrodes_on;

struct Bullet {
    int fx, fy, vx, vy;
    unsigned char active, owner;   /* owner 255 = jogador */
};
static struct Bullet bullets[MAXBULLETS];

static unsigned int base_seed, rng_state;
static int drawn_wave, frame_no;
static int face_x, face_y, fire_cooldown;
static int player_moving, player_exploding;
static int robot_inc, next_extra;
static int wave_clear_pending;

static int iabs(int v) { return v < 0 ? -v : v; }
static int isign(int v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }
static int cap_hi(int v, int hi) { return v > hi ? hi : v; }
static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static unsigned int rng_next(void)
{
    rng_state ^= rng_state << 7;
    rng_state ^= rng_state >> 9;
    rng_state ^= rng_state << 8;
    return rng_state;
}

static int rand_below(int n)
{
    return (int)(rng_next() % (unsigned int)n);
}

static void mirror_score(void)
{
    unsigned int v = score / 10;
    if (v > 255)
        v = 255;
    *(volatile unsigned char *)0x0123 = (unsigned char)v;
    *(volatile unsigned char *)0x0124 = (unsigned char)v;
}

static void add_score(int points)
{
    score = (unsigned int)((int)score + points);
    if ((int)score >= next_extra) {
        next_extra += 10000;
        if (lives < 9)
            lives++;
        sfx_start(5);
    }
    mirror_score();
}

/* eletrodos: 4 padroes de 5, longe do centro onde o jogador nasce */
static const unsigned char elec_pat[4][10] = {
    {28, 52, 92, 52, 28, 140, 92, 140, 60, 44},
    {20, 92, 100, 92, 60, 140, 36, 36, 84, 156},
    {44, 64, 76, 64, 44, 128, 76, 128, 16, 160},
    {60, 36, 24, 116, 96, 116, 44, 156, 76, 84}
};
/* nascimentos dos robos nas bordas da arena (12 pontos) */
static const unsigned char spawn_x[12] = {
    8, 60, 112, 8, 112, 8, 112, 32, 88, 32, 88, 60
};
static const unsigned char spawn_y[12] = {
    24, 24, 24, 92, 92, 164, 164, 24, 24, 164, 164, 164
};
static const unsigned char human_x[8] = {
    24, 96, 24, 96, 44, 76, 16, 104
};
static const unsigned char human_y[8] = {
    64, 64, 128, 128, 96, 96, 44, 148
};

static void setup_wave(void)
{
    int i, off, step, idx;
    struct Robot *rb;
    struct Human *hu;
    struct Bullet *bu;

    drawn_wave = wave_no;
    rng_state = (unsigned int)(base_seed ^
                (unsigned int)(wave_no * 0x9E37));
    if (rng_state == 0)
        rng_state = 1;
    for (i = 0; i < 8; i++)
        rng_next();

    player_x = 60;
    player_y = 92;
    player_fx = player_x << 4;
    player_fy = player_y << 4;
    face_x = 1;
    face_y = 0;
    invuln = 60;
    fire_cooldown = 0;
    player_moving = 0;
    player_exploding = 0;
    rescue_chain = 0;
    wave_clear_pending = 0;

    robots_total = 5 + wave_no;
    if (robots_total > MAXROBOTS)
        robots_total = MAXROBOTS;
    robot_inc = 9 + wave_no;
    if (robot_inc > 19)
        robot_inc = 19;
    humans_total = 4;
    humans_alive = humans_total;
    electrodes_on = 5;
    for (i = 0; i < MAXELEC; i++) {
        electrode_x[i] = elec_pat[(wave_no - 1) & 3][i << 1];
        electrode_y[i] = elec_pat[(wave_no - 1) & 3][(i << 1) + 1];
    }

    off = rand_below(12);
    step = 5;                   /* coprimo com 12: visita tudo */
    rb = robots;
    for (i = 0; i < MAXROBOTS; i++, rb++) {
        rb->state = 0;
        rb->dying = 0;
        if (i >= robots_total)
            continue;
        idx = off + i * step;
        while (idx >= 12)
            idx -= 12;
        rb->x = spawn_x[idx];
        rb->y = spawn_y[idx];
        rb->fx = rb->x << 4;
        rb->fy = rb->y << 4;
        rb->state = 1;
        rb->type = 0;
        rb->hp = 1;
        if (wave_no >= 3 && i >= robots_total - 2) {
            rb->type = 2;       /* pesado: 3 tiros */
            rb->hp = 3;
        } else if (wave_no >= 2 && (i & 1)) {
            rb->type = 1;       /* atirador */
        }
        rb->cooldown = (unsigned char)(60 + rand_below(60) + i * 12);
    }
    robots_alive = robots_total;

    off = rand_below(8);
    hu = humans;
    for (i = 0; i < MAXHUMANS; i++, hu++) {
        idx = off + i * 3;
        while (idx >= 8)
            idx -= 8;
        hu->x = human_x[idx];
        hu->y = human_y[idx];
        hu->fx = hu->x << 4;
        hu->fy = hu->y << 4;
        hu->state = 1;
        hu->dir = (unsigned char)rand_below(8);
        hu->timer = (unsigned char)(30 + rand_below(60));
    }
    for (bu = bullets; bu < bullets + MAXBULLETS; bu++)
        bu->active = 0;
    player_bullets_active = 0;
    enemy_bullets_active = 0;
}

/* ---------------- desenho ---------------- */
#define NSAVE 15
static unsigned char save_buf[NSAVE * 36];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_on[NSAVE],
                     save_w[NSAVE];

static void save_under(int slot, int x, int y, int wb)
{
    int r;
    unsigned char *dst = save_buf + (slot << 5) + (slot << 2);
    const unsigned char *src =
        (const unsigned char *)(0x8000 + y * 32 + (x >> 2));
    save_bx[slot] = (unsigned char)(x >> 2);
    save_y[slot] = (unsigned char)y;
    save_w[slot] = (unsigned char)wb;
    save_on[slot] = 1;
    for (r = 0; r < 12; r++, src += 32, dst += wb)
        memcpy(dst, src, wb);
}

static void restore_under(int slot)
{
    int r, wb;
    unsigned char *dst;
    const unsigned char *src = save_buf + (slot << 5) + (slot << 2);
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    wb = save_w[slot];
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 +
                            save_bx[slot]);
    for (r = 0; r < 12; r++, dst += 32, src += wb)
        memcpy(dst, src, wb);
}

struct TextItem {
    unsigned char x, y, color, scale;
    const char *s;
};

static void draw_texts(const struct TextItem *t, int n)
{
    for (; n > 0; n--, t++)
        draw_text(t->x, t->y, t->s, t->color, t->scale);
}

static int hud_val[5];

static void hud_num(int idx, int x, int y, int digits, int value)
{
    if (value == hud_val[idx])
        return;
    hud_val[idx] = value;
    rect_fast(x, y, digits * 4, 5, COL_BLUE);
    draw_num(x, y, (unsigned int)value, digits, COL_YELLOW);
}

static void draw_hud(int force)
{
    static const struct TextItem labels[] = {
        {2, 2, COL_GREEN, 1, "PTS"},
        {46, 2, COL_GREEN, 1, "ONDA"},
        {86, 2, COL_GREEN, 1, "ROBO"},
        {2, 9, COL_GREEN, 1, "VIDAS"},
        {62, 9, COL_GREEN, 1, "HUMANO"}
    };
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_texts(labels, 5);
        hud_val[0] = hud_val[1] = hud_val[2] = -1;
        hud_val[3] = hud_val[4] = -1;
    }
    hud_num(0, 16, 2, 5, (int)score);
    hud_num(1, 66, 2, 2, wave_no);
    hud_num(2, 106, 2, 2, robots_alive);
    hud_num(3, 26, 9, 1, lives);
    hud_num(4, 90, 9, 1, humans_alive);
}

static void draw_electrode(int x, int y)
{
    rect_fast(x, y, 6, 6, COL_YELLOW);
    rect_fast(x + 2, y + 2, 2, 2, COL_RED);
    plot(x, y, COL_RED);
    plot(x + 5, y, COL_RED);
    plot(x, y + 5, COL_RED);
    plot(x + 5, y + 5, COL_RED);
}

/* cena inteira: so na troca de onda */
static void draw_scene(void)
{
    int i, x, y;
    memset(save_on, 0, NSAVE);  /* cena nova: save-under antigo fora */
    draw_hud(1);
    rect_fast(0, HUD_H, 128, 192 - HUD_H, COL_BLUE);
    /* grade de pontos da arena (save-under restaura por baixo) */
    for (y = HUD_H + 12; y < 186; y += 16)
        for (x = 8; x < 124; x += 16)
            plot(x, y, COL_GREEN);
    /* borda da arena */
    rect_fast(0, HUD_H, 128, 3, COL_YELLOW);
    rect_fast(0, HUD_H + 1, 128, 1, COL_RED);
    rect_fast(0, 189, 128, 3, COL_YELLOW);
    rect_fast(0, 190, 128, 1, COL_RED);
    rect_fast(0, HUD_H, 3, 192 - HUD_H, COL_YELLOW);
    rect_fast(1, HUD_H, 1, 192 - HUD_H, COL_RED);
    rect_fast(125, HUD_H, 3, 192 - HUD_H, COL_YELLOW);
    rect_fast(126, HUD_H, 1, 192 - HUD_H, COL_RED);
    for (i = 0; i < electrodes_on; i++)
        draw_electrode(electrode_x[i], electrode_y[i]);
}

static void erase_entities(void)
{
    int i;
    struct Bullet *bu;
    for (bu = bullets; bu < bullets + MAXBULLETS; bu++)
        if (bu->active)
            rect_fast(bu->fx >> 4, bu->fy >> 4, 2, 2, COL_BLUE);
    /* ordem inversa do desenho: jogador, robos, humanos */
    restore_under(0);
    for (i = MAXROBOTS - 1; i >= 0; i--)
        restore_under(1 + i);
    for (i = MAXHUMANS - 1; i >= 0; i--)
        restore_under(11 + i);
}

static void draw_slot(int slot, int x, int y,
                      const unsigned char *spr)
{
    x = clampi(x, 0, 116);
    y = clampi(y, HUD_H, 180);
    save_under(slot, x, y, 3);
    blit_sprite(x, y, 2, 12, spr, 0);
}

static void draw_entities(void)
{
    int i;
    struct Robot *rb;
    struct Human *hu;
    struct Bullet *bu;
    hu = humans;
    for (i = 0; i < MAXHUMANS; i++, hu++) {
        if (hu->state == 0)
            continue;
        draw_slot(11 + i, hu->x,
                  hu->y + (((frame_no >> 3) + i) & 1),
                  hu->state == 2 ? spr_explosion : spr_human);
    }
    rb = robots;
    for (i = 0; i < MAXROBOTS; i++, rb++) {
        if (rb->state == 0)
            continue;
        draw_slot(1 + i, rb->x,
                  rb->y + (((frame_no >> 3) + i) & 1),
                  rb->state == 2 ? spr_explosion :
                  rb->type == 2 ? spr_heavy :
                  rb->type == 1 ? spr_shooter : spr_robot);
    }
    if (player_exploding)
        draw_slot(0, player_x, player_y, spr_explosion);
    else if (!(invuln > 0 && ((frame_no >> 2) & 1)))
        draw_slot(0, player_x,
                  player_y + (player_moving &&
                              ((frame_no >> 2) & 1)),
                  spr_player);
    for (bu = bullets; bu < bullets + MAXBULLETS; bu++)
        if (bu->active)
            rect_fast(bu->fx >> 4, bu->fy >> 4, 2, 2,
                      bu->owner == 255 ? COL_YELLOW : COL_RED);
}

/* ---------------- atualizacao ---------------- */
static void move_inc(int dx, int dy, int inc, int *mx, int *my)
{
    if (dx && dy)
        inc -= (inc >> 2) + (inc >> 5);  /* diagonal ~0,72x */
    *mx = dx * inc;
    *my = dy * inc;
}

static int overlap(int ax, int ay, int bx, int by, int mx, int my)
{
    int dx = ax - bx;
    int dy = ay - by;
    return dx > -mx && dx < mx && dy > -my && dy < my;
}

static int point_in(int bx, int by, int x, int y, int w, int h)
{
    return bx >= x && bx < x + w && by >= y && by < y + h;
}

static int electrode_at(int bx, int by)
{
    int i;
    for (i = 0; i < electrodes_on; i++)
        if (point_in(bx, by, electrode_x[i], electrode_y[i], 6, 6))
            return 1;
    return 0;
}

static void kill_robot(struct Robot *rb, int award)
{
    if (rb->state != 1)
        return;
    rb->state = 2;
    rb->dying = 14;
    robots_alive--;
    robots_killed++;
    if (award)
        add_score(rb->type == 2 ? 300 :
                  rb->type == 1 ? 150 : 100);
    sfx_start(3);
    if (robots_alive <= 0)
        wave_clear_pending = 1;
}

static void kill_human(struct Human *hu)
{
    if (hu->state != 1)
        return;
    hu->state = 2;
    hu->timer = 14;
    humans_alive--;
    sfx_start(3);
}

static void fire_bullet(int owner, int sx, int sy, int dx, int dy,
                        int speed)
{
    struct Bullet *bu;
    int mx, my;
    for (bu = bullets; bu < bullets + MAXBULLETS; bu++)
        if (!bu->active)
            break;
    if (bu >= bullets + MAXBULLETS)
        return;
    move_inc(dx, dy, speed, &mx, &my);
    bu->active = 1;
    bu->owner = (unsigned char)owner;
    bu->fx = (sx + 3 + dx * 5) << 4;
    bu->fy = (sy + 5 + dy * 5) << 4;
    bu->vx = mx;
    bu->vy = my;
    if (owner == 255) {
        player_bullets_active++;
        shots_fired++;
    } else {
        enemy_bullets_active++;
    }
    sfx_start(1);
}

/* devolve 0 normal, 1 morreu (eletrodo) */
static int update_player(int input)
{
    int dx, dy, mx, my, nx, ny;
    dx = (input & MOVE_RIGHT) ? 1 : 0;
    if (input & MOVE_LEFT)
        dx--;
    dy = (input & MOVE_DOWN) ? 1 : 0;
    if (input & MOVE_UP)
        dy--;
    if (dx || dy) {
        face_x = dx;
        face_y = dy;
    }
    player_moving = 0;
    if (fire_cooldown > 0)
        fire_cooldown--;

    /* Um controle so: a direcao move E mira. Segurando o fogo,
     * atira na direcao apontada (ou na ultima, se soltar a
     * direcao) e continua andando, mais devagar. */
    if ((input & MOVE_FIRE) && fire_cooldown == 0 &&
        player_bullets_active < 4) {
        fire_bullet(255, player_x, player_y, face_x, face_y, 76);
        fire_cooldown = 6;
    }
    if (dx || dy) {
        move_inc(dx, dy, (input & MOVE_FIRE) ? 17 : 28, &mx, &my);
        player_fx = clampi(player_fx + mx, 4 << 4, 116 << 4);
        player_fy = clampi(player_fy + my, 20 << 4, 176 << 4);
        nx = player_fx >> 4;
        ny = player_fy >> 4;
        player_x = nx;
        player_y = ny;
        player_moving = 1;
    }
    if (invuln <= 0 &&
        electrode_at(player_x + 4, player_y + 6)) {
        death_cause = 1;
        return 1;
    }
    return 0;
}

static int update_bullets(void)
{
    int s, i, bx, by;
    struct Robot *rb;
    struct Bullet *bu;
    for (bu = bullets; bu < bullets + MAXBULLETS; bu++) {
        if (!bu->active)
            continue;
        for (s = 0; s < 3 && bu->active; s++) {
            bu->fx += bu->vx / 3;
            bu->fy += bu->vy / 3;
            bx = bu->fx >> 4;
            by = bu->fy >> 4;
            if (bx < 4 || bx > 122 || by < HUD_H + 4 || by > 186 ||
                electrode_at(bx, by)) {
                bu->active = 0;
                break;
            }
            if (bu->owner != 255 && invuln <= 0 &&
                point_in(bx, by, player_x + 1, player_y + 1, 6, 10)) {
                bu->active = 0;
                death_cause = 2;
                return 1;
            }
            rb = robots;
            for (i = 0; i < MAXROBOTS; i++, rb++) {
                if (rb->state != 1)
                    continue;
                if (bu->owner != 255 && bu->owner == i)
                    continue;
                if (point_in(bx, by, rb->x, rb->y, 8, 12)) {
                    bu->active = 0;
                    if (rb->hp > 1) {
                        rb->hp--;
                        sfx_start(1);
                    } else {
                        kill_robot(rb, bu->owner == 255);
                    }
                    break;
                }
            }
        }
        if (!bu->active) {
            if (bu->owner == 255)
                player_bullets_active--;
            else
                enemy_bullets_active--;
        }
    }
    return 0;
}

static void update_humans(int dt)
{
    int i, dx, dy, mx, my;
    static const signed char dir_x[8] = {1, 1, 0, -1, -1, -1, 0, 1};
    static const signed char dir_y[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    struct Human *hu = humans;
    for (i = 0; i < MAXHUMANS; i++, hu++) {
        if (hu->state == 2) {
            if (hu->timer <= dt)
                hu->state = 0;
            else
                hu->timer -= dt;
            continue;
        }
        if (hu->state != 1)
            continue;
        /* resgate: encostar salva, em cadeia crescente */
        if (overlap(hu->x, hu->y, player_x, player_y, 7, 10)) {
            hu->state = 0;
            humans_alive--;
            humans_rescued++;
            rescue_chain++;
            add_score(rescue_chain > 5 ? 5000 :
                      rescue_chain * 1000);
            sfx_start(5);
            continue;
        }
        if (hu->timer <= dt) {
            hu->dir = (unsigned char)rand_below(8);
            hu->timer = (unsigned char)(40 + rand_below(70));
        } else {
            hu->timer -= dt;
        }
        dx = dir_x[hu->dir];
        dy = dir_y[hu->dir];
        move_inc(dx, dy, 5 * dt, &mx, &my);
        hu->fx = clampi(hu->fx + mx, 6 << 4, 114 << 4);
        hu->fy = clampi(hu->fy + my, 22 << 4, 174 << 4);
        hu->x = (unsigned char)(hu->fx >> 4);
        hu->y = (unsigned char)(hu->fy >> 4);
        if (electrode_at(hu->x + 4, hu->y + 6)) {
            hu->dir = (unsigned char)((hu->dir + 4) & 7);
            hu->fx += dx * -32;
            hu->fy += dy * -32;
            hu->x = (unsigned char)(hu->fx >> 4);
            hu->y = (unsigned char)(hu->fy >> 4);
        }
    }
}

/* devolve 1 se um robo encostou no jogador */
static int update_robots(int dt)
{
    int i, j, dx, dy, adx, ady, mx, my, inc;
    struct Robot *rb = robots;
    struct Human *hu;
    for (i = 0; i < MAXROBOTS; i++, rb++) {
        if (rb->state == 2) {
            if (rb->dying <= dt)
                rb->state = 0;
            else
                rb->dying -= dt;
            continue;
        }
        if (rb->state != 1)
            continue;
        if (rb->cooldown > dt)
            rb->cooldown -= dt;
        else
            rb->cooldown = 0;
        adx = player_x - rb->x;
        ady = player_y - rb->y;
        dx = iabs(adx) < 2 ? 0 : isign(adx);
        dy = iabs(ady) < 2 ? 0 : isign(ady);
        inc = robot_inc;
        if (rb->type == 1)
            inc -= 2;
        if (rb->type == 2)
            inc -= 4;
        if (inc < 5)
            inc = 5;
        move_inc(dx, dy, inc * dt, &mx, &my);
        rb->fx = clampi(rb->fx + mx, 4 << 4, 116 << 4);
        rb->fy = clampi(rb->fy + my, 20 << 4, 176 << 4);
        rb->x = (unsigned char)(rb->fx >> 4);
        rb->y = (unsigned char)(rb->fy >> 4);

        if (electrode_at(rb->x + 4, rb->y + 6)) {
            kill_robot(rb, 0);  /* eletrodo mata robo, sem pontos */
            continue;
        }
        hu = humans;
        for (j = 0; j < MAXHUMANS; j++, hu++)
            if (hu->state == 1 &&
                overlap(rb->x, rb->y, hu->x, hu->y, 6, 9))
                kill_human(hu);
        if (rb->type == 1 && rb->cooldown == 0 &&
            enemy_bullets_active < 4) {
            int sx = isign(adx);
            int sy = isign(ady);
            if (iabs(ady) * 2 < iabs(adx))
                sy = 0;
            if (iabs(adx) * 2 < iabs(ady))
                sx = 0;
            if (sx || sy)
                fire_bullet(i, rb->x, rb->y, sx, sy, 44);
            rb->cooldown = (unsigned char)(70 + rand_below(50));
        }
        if (invuln <= 0 &&
            overlap(rb->x, rb->y, player_x, player_y, 6, 10)) {
            death_cause = 3;
            return 1;
        }
    }
    return 0;
}

static void death_animation(void)
{
    int i;
    sfx_start(death_cause == 1 ? 3 : 4);
    invuln = 0;
    player_exploding = 1;
    for (i = 0; i < 24; i++) {
        erase_entities();
        frame_no++;
        draw_entities();
        sfx_tick(1);
        frame_wait();
    }
    player_exploding = 0;
    sound_off();
}

static void play_game(void)
{
    unsigned int last_ticks = ticks;

    game_state = 1;
    score = 0;
    lives = 3;
    wave_no = 1;
    next_extra = 10000;
    death_cause = 0;
    shots_fired = 0;
    robots_killed = 0;
    humans_rescued = 0;
    bonus_last = 0;
    setup_wave();
    draw_scene();
    mirror_score();
    sfx_start(6);

    while (lives > 0) {
        int input, dt, step, result = 0;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1)
            dt = 1;
        if (dt > 6)
            dt = 6;
        frame_no++;

        erase_entities();
        if (wave_no != drawn_wave) {   /* poke/transicao externa */
            setup_wave();
            draw_scene();
        }
        input = read_input();
        for (step = 0; step < dt && result == 0; step++) {
            result = update_player(input);
            if (result == 0)
                result = update_bullets();
            if (invuln > 0)
                invuln--;
        }
        if (result == 0) {
            update_humans(dt);
            result = update_robots(dt);
        }

        if (result == 1) {              /* morreu */
            lives--;
            draw_hud(0);
            death_animation();
            if (lives <= 0)
                break;
            setup_wave();               /* mesma onda, do zero */
            draw_scene();
            last_ticks = ticks;
            continue;
        }
        if (wave_clear_pending) {       /* onda limpa */
            bonus_last = 500 + humans_alive * 100;
            add_score(bonus_last);
            sfx_start(5);
            wave_no++;
            setup_wave();
            draw_scene();
            last_ticks = ticks;
            continue;
        }
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();
    }
}

/* ---------------- titulo e fim de jogo -------------------------- */
static void draw_box(int x, int y, int w, int h)
{
    rect_fast(x, y, w, h, COL_GREEN);
    rect_fast(x + 2, y + 2, w - 4, h - 4, COL_BLUE);
}

static void draw_title(void)
{
    static const struct TextItem texts[] = {
        {19, 32, COL_RED, 2, "ROBOT BOMBER"},
        {19, 30, COL_YELLOW, 2, "ROBOT BOMBER"},
        {18, 152, COL_RED, 1, "SALVE OS HUMANOS!"},
        {14, 162, COL_GREEN, 1, "MARCELO COELHO SILVA"}
    };
    base_seed = 0xBEEF;
    wave_no = 1;
    score = 0;
    lives = 3;
    next_extra = 10000;
    setup_wave();
    invuln = 0;
    player_moving = 1;
    /* titulo: entidades estacionadas fora das caixas de texto */
    robots[0].x = 8;   robots[0].y = 92;
    robots[1].x = 112; robots[1].y = 92;
    robots[2].x = 8;   robots[2].y = 122;
    robots[3].x = 112; robots[3].y = 122;
    robots[4].x = 32;  robots[4].y = 64;
    robots[5].x = 88;  robots[5].y = 64;
    humans[0].x = 36;  humans[0].y = 92;
    humans[1].x = 76;  humans[1].y = 92;
    humans[2].x = 36;  humans[2].y = 122;
    humans[3].x = 76;  humans[3].y = 122;
    draw_scene();
    draw_box(10, 24, 108, 32);
    draw_box(8, 146, 112, 42);
    draw_texts(texts, 4);
    draw_entities();
}

static int fire_pressed(int *prev)
{
    int input = read_input();
    int edge = (input & MOVE_FIRE) && !(*prev & MOVE_FIRE);
    *prev = input;
    return edge;
}

static void title_screen(void)
{
    int prev = 0xFFFF;
    game_state = 0;
    draw_title();
    for (;;) {
        if (fire_pressed(&prev)) {
            control_joystick_mode = input_fire_joy && !input_fire_key;
            return;
        }
        frame_wait();
        frame_no++;
        if ((frame_no & 3) == 0) {      /* anima robos e humanos */
            erase_entities();
            draw_entities();
        }
        if ((frame_no & 15) == 0) {
            rect_fast(14, 180, 100, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text(20, 181, "M TECLADO FOGO JOYSTICK",
                          COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(void)
{
    int prev = 0xFFFF;
    static const struct TextItem texts[] = {
        {26, 64, COL_RED, 2, "FIM DE JOGO"},
        {26, 62, COL_YELLOW, 2, "FIM DE JOGO"},
        {30, 86, COL_GREEN, 1, "PTS"},
        {44, 126, COL_GREEN, 1, "FOGO VOLTA"}
    };
    game_state = 2;
    erase_entities();
    draw_box(14, 52, 100, 84);
    draw_texts(texts, 4);
    draw_num(46, 86, score, 5, COL_YELLOW);
    for (;;) {
        if (fire_pressed(&prev))
            return;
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
#define MC_SCOREA  ((volatile unsigned char *)0x0123)
#define MC_SCOREB  ((volatile unsigned char *)0x0124)
#define MC_SHAPE0  ((volatile unsigned char *)0x0125)
#define MC_JOBM    ((volatile unsigned char *)0x0130)
#define MC_DSNAM   ((volatile unsigned int *)0x0163)
#define MC_DENAM   ((volatile unsigned int *)0x0165)

static void gaming_mode_init(void)
{
    volatile unsigned char *page = (volatile unsigned char *)0x0100;
    memset((void *)page, 0xFF, 256);   /* musica/shape desligados */
    *MC_PLAY = 0x01;
    *MC_PLAYMX = 0x01;
    *MC_HEAD = 0x00;
    *MC_RCRDPT = 0x010B;
    memset((void *)MC_RECORD, 0, 16);
    memset((void *)MC_KEY0, 0xFF, 4);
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
        base_seed = (unsigned int)(ticks ^ 0x5A5A);
        if (base_seed == 0)
            base_seed = 1;
        play_game();
        game_over_screen();
    }
    return 0;
}
