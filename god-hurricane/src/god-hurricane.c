/*
 * GOD HURRICANE MC-1000 - conversao homebrew para o CCE MC-1000
 * -------------------------------------------------------------
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo +mc1000),
 * inspirada apenas na ideia geral do classico de acao do PC-6001
 * (God Hurricane, AX-7, ASCII, 1983, Mode 1): o jogador comanda
 * um furacao, suga objetos e inimigos do chao, gira com eles no
 * funil e os arremessa contra os predios-alvo, administrando a
 * energia do furacao fase apos fase. Nenhuma ROM, codigo, arte,
 * mapa ou som do original foi copiado; desenhos, regras, fases e
 * sons sao originais, feitos para o hardware do MC-1000.
 * Sequencia 11 do conjunto "Jogos PC 6001 - MC 1000".
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Pitfall! MC-1000, provados no MAME4droid do Marcelo):
 *  - Modo de jogo do MC-1000: fita principal -subtype=gaming
 *    (TLOAD, origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada na partida, placar espelhado em
 *    MC_SCOREA/MC_SCOREB e IRQ da ROM NAO encadeada.
 *  - MC6847 em CG6: 128x192, 4 cores, VRAM em 0x8000, porta
 *    0x80 = 0x98 (CSS=0: verde/amarelo/azul/vermelho). CSS=0 e o
 *    certo aqui: azul e o ceu de tempestade, verde e o chao,
 *    amarelo sao o funil, as nuvens e as janelas, vermelho sao
 *    os predios-alvo, os soldados e as explosoes. O CSS=1 (buff/
 *    ciano/magenta/laranja) tiraria o azul do ceu e o verde do
 *    chao, as duas cores de fundo da cena.
 *  - Desenho incremental: cena desenhada uma vez por fase (e o
 *    predio atingido, ao ser atingido); as entidades sao apagadas
 *    com save-under (bytes da VRAM sob cada uma guardados antes de
 *    desenhar e restaurados ao apagar, em ordem inversa) e
 *    redesenhadas so onde estao - nada de apagar a tela toda.
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura da matriz.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe o modo:
 *    fogo = joystick (Q desce); M/espaco = teclado (Q sobe,
 *    A desce, O/P lados, M/espaco fogo). Sem isso Q geraria
 *    sobe+desce e cancelaria.
 *  - IRQ propria de 368 Hz so contando ticks; movimento
 *    compensado por dt (passos por quadro).
 *
 * Regras (originais): mova o funil com as direcoes; desca sobre
 * um objeto (caixa, barril, carro ou soldado) e aperte fogo para
 * SUGAR; aperte fogo de novo para ARREMESSAR na direcao em que
 * estiver apontando (segurar cima arremessa alto, segurar baixo
 * arremessa para baixo). Atingir um predio-alvo tira vida dele
 * conforme o peso do objeto (caixa 1, barril 2, carro 2, soldado
 * 3); derrubar os 3 predios passa de fase (5 fases = vitoria).
 * A energia cai 1 por segundo e 8 por tiro de soldado que acerte
 * o funil; sugar devolve um pouco (soldado devolve mais) e cada
 * fase nova devolve 40. Energia zero = fim de jogo.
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
#define GROUND_Y    168         /* base dos predios/objetos */
#define NOBJ        8
#define NBULLET     4
#define NTARGET     3
#define LAST_PHASE  5

/* tipos de objeto (obj_type) */
#define OT_CRATE   0
#define OT_BARREL  1
#define OT_CAR     2
#define OT_SOLDIER 3

/* estados do objeto (obj_state) */
#define OS_IDLE    0            /* no chao (soldado patrulha/atira) */
#define OS_HELD    1            /* girando no funil */
#define OS_FLYING  2            /* arremessado */
#define OS_GONE    3            /* destruido, aguardando renascer */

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
    {'A', {2,5,7,5,5}}, {'C', {3,4,4,4,3}},
    {'D', {6,5,5,5,6}}, {'E', {7,4,6,4,7}}, {'F', {7,4,6,4,4}},
    {'G', {3,4,5,5,3}}, {'H', {5,5,7,5,5}}, {'I', {7,2,2,2,7}},
    {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'V', {5,5,5,5,2}}, {'Y', {5,5,2,2,2}}, {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, {'U', {5,5,5,5,7}}, {':', {0,2,0,2,0}},
    {'B', {6,5,6,5,6}}, {'J', {7,1,1,5,2}}, {'K', {5,5,6,5,5}},
    {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}},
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
/* sprites originais 12x10 (wb=3): pares mascara/dado 2bpp */
static const unsigned char spr_crate[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x3F,0x15,0xFF,0x55,0xFC,0x54,0x3F,0x1F,0xFF,0x55,0xFC,0xF4,0x3F,0x17,0xFF,0x55,0xFC,0xD4,0x3F,0x15,0xFF,0xFF,0xFC,0x54,0x3F,0x17,0xFF,0x55,0xFC,0xD4,0x3F,0x1F,0xFF,0x55,0xFC,0xF4,0x3F,0x15,0xFF,0x55,0xFC,0x54,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x10 wb=3 */
static const unsigned char spr_barrel[] = { 0x00,0x00,0xFF,0xFF,0x00,0x00,0x03,0x03,0xFF,0x55,0xC0,0xC0,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x0F,0x0D,0xFF,0x55,0xF0,0x70,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x0F,0x0D,0xFF,0x55,0xF0,0x70,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x03,0x03,0xFF,0x55,0xC0,0xC0,0x00,0x00,0xFF,0xFF,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x10 wb=3 */
static const unsigned char spr_car[] = { 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF,0xFF,0x00,0x00,0x03,0x03,0xFF,0x55,0xC0,0xC0,0x0F,0x0F,0xFF,0xFF,0xF0,0xF0,0x3F,0x3F,0xFF,0xFF,0xFC,0xFC,0xFF,0xDF,0xFF,0xFF,0xFF,0xF7,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x3C,0x28,0x3C,0x28,0x3C,0x28,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 }; /* 12x10 wb=3 */
static const unsigned char spr_soldier[] = { 0x00,0x00,0xFF,0x00,0x00,0x00,0x03,0x03,0xFF,0xFF,0xC0,0xC0,0x03,0x01,0xFF,0x55,0xC0,0x40,0x00,0x00,0xFF,0x55,0x00,0x00,0x0F,0x00,0xFF,0x00,0xF0,0x00,0x3F,0x00,0xFF,0x00,0xFC,0x3C,0x0F,0x00,0xFF,0x00,0x00,0x00,0x03,0x02,0xFC,0xA8,0x00,0x00,0x03,0x02,0xCF,0x8A,0x00,0x00,0x0F,0x0A,0xCF,0x8A,0xC0,0x80 }; /* 12x10 wb=3 */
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
 * Canal A: efeitos. Ruido no canal C: vento/impacto.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */

static int sfx_frames;
static int sfx_kind;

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

/* efeitos originais: 1 sugar 2 arremessar 3 impacto 4 dano no
 * funil 5 predio cai 6 fase nova 7 vitoria 8 tiro de soldado */
static void sfx_start(int kind)
{
    sfx_kind = kind;
    sfx_frames = (kind == 1) ? 18 : (kind == 2) ? 14 :
                 (kind == 3) ? 20 : (kind == 4) ? 24 :
                 (kind == 5) ? 44 : (kind == 6) ? 36 :
                 (kind == 8) ? 6 : 64;
}

static void sfx_tick(int dt)
{
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(16, 0);
    } else if (sfx_kind == 1) {                 /* sugar: sobe */
        ay_tone(0, 420 - sfx_frames * 18, 11);
        ay_noise(24, 5);
    } else if (sfx_kind == 2) {                 /* arremesso */
        ay_tone(0, 140 + sfx_frames * 22, 10);
        ay_noise(18, 6);
    } else if (sfx_kind == 3) {                 /* impacto */
        ay_noise(6, 13);
        ay_tone(0, 500, 8);
    } else if (sfx_kind == 4) {                 /* dano */
        ay_tone(0, 160 + (24 - sfx_frames) * 16, 12);
    } else if (sfx_kind == 5) {                 /* predio cai */
        ay_noise(10, 12);
        ay_tone(0, 320 - ((44 - sfx_frames) / 6) * 34, 11);
    } else if (sfx_kind == 6) {                 /* fase nova */
        ay_tone(0, 255 - ((36 - sfx_frames) / 9) * 42, 11);
    } else if (sfx_kind == 8) {                 /* tiro */
        ay_tone(0, 90, 9);
    } else {                                    /* vitoria */
        ay_tone(0, 255 - ((64 - sfx_frames) / 10) * 30, 11);
    }
}

/* ---------------- estado exposto (smoke test le pelo .map) ------- */
int hurricane_x, hurricane_y;   /* centro e ponta do funil */
unsigned int score;
int energy;                     /* 0..100 */
int phase;                      /* 1..5 */
int targets_left;
int held_type;                  /* -1 = funil vazio */
int suck_count;
int throw_count;
int hit_count;                  /* impactos em predio */
int destroyed_count;            /* predios derrubados */
int damage_count;               /* tiros que acertaram o funil */
int game_state;                 /* 0 titulo 1 jogando 2 fim 3 vitoria */
int obj_x[NOBJ], obj_y[NOBJ], obj_type[NOBJ], obj_state[NOBJ];
int target_hp[NTARGET];

static unsigned int hi_score;
static int facing;              /* -1 esquerda, 1 direita */
static int held_index;
static int obj_vx[NOBJ], obj_vy[NOBJ], obj_dir[NOBJ];
static int obj_timer[NOBJ];     /* renascimento / tiro do soldado */
static int obj_grav[NOBJ];
static int target_max[NTARGET];
static int bullet_x[NBULLET], bullet_y[NBULLET];
static int bullet_vx[NBULLET], bullet_vy[NBULLET];
static int bullet_on[NBULLET];
static int expl_x, expl_y, expl_t;
static int invuln;
static int frame_no;
static int banner_t;            /* aviso "FASE N" na tela */
static int rng_state;

static const int target_x[NTARGET] = { 6, 54, 102 };
static const int target_h[NTARGET] = { 34, 46, 38 };
#define TARGET_W 20
static const int spawn_x[NOBJ] = { 30, 38, 46, 78, 86, 94, 34, 82 };
static const int spawn_type[NOBJ] = {
    OT_CRATE, OT_BARREL, OT_CAR, OT_SOLDIER,
    OT_CRATE, OT_CAR, OT_BARREL, OT_SOLDIER
};
static const int obj_power[4] = { 1, 2, 2, 3 };
static const char *obj_name[4] = { "CAIXA", "BARRIL", "CARRO", "SOLDADO" };
/* deslocamento do objeto girando no funil, periodo 16 */
static const signed char orbit_x[16] = {
    14, 13, 10, 5, 0, -5, -10, -13,
    -14, -13, -10, -5, 0, 5, 10, 13
};
static const signed char orbit_y[16] = {
    0, -3, -5, -6, -7, -6, -5, -3,
    0, 3, 5, 6, 7, 6, 5, 3
};
/* balanco das faixas do funil, periodo 16 */
static const signed char sway[16] = {
    0, 1, 2, 3, 3, 2, 1, 0, 0, -1, -2, -3, -3, -2, -1, 0
};

static int rnd(int n)
{
    rng_state = rng_state * 75 + 74;
    if (rng_state < 0)
        rng_state = -rng_state;
    return (rng_state >> 4) % n;
}

static int iabs(int v)
{
    return v < 0 ? -v : v;
}

/* save-under generico: guarda os bytes da VRAM sob cada entidade
 * (largura em bytes de VRAM) e restaura ao apagar. Slots:
 * 0..7 objetos, 8..11 balas, 12 explosao, 13 furacao. */
#define NSAVE 14
static unsigned char buf_obj[NOBJ][40];
static unsigned char buf_bullet[NBULLET][16];
static unsigned char buf_expl[128]; /* wb<=6, h=19 */
static unsigned char buf_hurr[1024]; /* wb<=15, h=67 */
static unsigned char *save_buf[NSAVE];
static unsigned char save_bx[NSAVE], save_wb[NSAVE];
static unsigned char save_y[NSAVE], save_h[NSAVE], save_on[NSAVE];


/* copia wb bytes por linha, h linhas, com passos de origem/destino
 * (LDIR em assembly: o memcpy do sccz80 por linha e lento demais
 * para o save-under grande do funil) */
static void copy_rows(unsigned char *dst, const unsigned char *src,
                      int wb, int h, int src_stride, int dst_stride);
#asm
_copy_rows:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; dst_stride (avanco total por linha)
    ld (cr_ds),a
    ld a,(ix+6)         ; src_stride
    ld (cr_ss),a
    ld a,(ix+8)         ; h
    ld (cr_h),a
    ld a,(ix+10)        ; wb
    ld (cr_wb),a
    ld l,(ix+12)        ; src
    ld h,(ix+13)
    ld e,(ix+14)        ; dst
    ld d,(ix+15)
    pop ix
cr_row:
    ld a,(cr_wb)
    ld c,a
    ld b,0
    push hl
    push de
    ldir
    pop de
    pop hl
    ld a,(cr_ss)
    ld c,a
    ld b,0
    add hl,bc
    ld a,(cr_ds)
    ld c,a
    ld b,0
    ex de,hl
    add hl,bc
    ex de,hl
    ld a,(cr_h)
    dec a
    ld (cr_h),a
    jr nz,cr_row
    ret
cr_wb: db 0
cr_h: db 0
cr_ss: db 0
cr_ds: db 0
#endasm

static void save_under(int slot, int x, int y, int w, int h)
{
    int bx = x >> 2;
    int bx2 = (x + w - 1) >> 2;
    int r;
    unsigned char *dst = save_buf[slot];
    const unsigned char *src;
    if (bx < 0) bx = 0;
    if (bx2 > 31) bx2 = 31;
    if (y < 0) { h += y; y = 0; }
    if (y + h > 192) h = 192 - y;
    if (h <= 0 || bx2 < bx) {
        save_on[slot] = 0;
        return;
    }
    save_bx[slot] = (unsigned char)bx;
    save_wb[slot] = (unsigned char)(bx2 - bx + 1);
    save_y[slot] = (unsigned char)y;
    save_h[slot] = (unsigned char)h;
    save_on[slot] = 1;
    src = (const unsigned char *)(0x8000 + y * 32 + bx);
    copy_rows(dst, src, save_wb[slot], h, 32, save_wb[slot]);
    (void)r;
}

static void restore_under(int slot)
{
    int r;
    unsigned char *dst;
    const unsigned char *src = save_buf[slot];
    if (!save_on[slot])
        return;
    save_on[slot] = 0;
    dst = (unsigned char *)(0x8000 + save_y[slot] * 32 + save_bx[slot]);
    copy_rows(dst, src, save_wb[slot], save_h[slot],
              save_wb[slot], 32);
    (void)r;
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(score / 10 > 255 ? 255 : score / 10);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(hi_score / 10 > 255 ? 255 : hi_score / 10);
}

/* ---------------- cena (desenhada uma vez por fase) ------------- */

static void draw_building(int i)
{
    int x = target_x[i];
    int top = GROUND_Y - target_h[i];
    int wx, wy, broken;
    if (target_hp[i] <= 0) {                    /* escombros */
        rect_fast(x - 2, top, TARGET_W + 4, GROUND_Y - top, COL_BLUE);
        rect_fast(x - 2, GROUND_Y - 6, TARGET_W + 4, 6, COL_RED);
        rect_fast(x + 2, GROUND_Y - 10, 6, 4, COL_YELLOW);
        rect_fast(x + 12, GROUND_Y - 9, 5, 3, COL_RED);
        rect_fast(x + 7, GROUND_Y - 13, 4, 3, COL_YELLOW);
        return;
    }
    rect_fast(x, top, TARGET_W, target_h[i], COL_RED);
    rect_fast(x - 1, top - 3, TARGET_W + 2, 3, COL_YELLOW);
    rect_fast(x + 8, top - 8, 4, 5, COL_YELLOW);    /* antena */
    plot(x + 9, top - 10, COL_RED);
    plot(x + 10, top - 10, COL_RED);
    broken = target_max[i] - target_hp[i];
    for (wy = top + 5; wy < GROUND_Y - 6; wy += 9)
        for (wx = x + 3; wx < x + TARGET_W - 4; wx += 7) {
            if (broken > 0) {                   /* janela quebrada */
                rect_fast(wx, wy, 4, 5, COL_BLUE);
                broken--;
            } else {
                rect_fast(wx, wy, 4, 5, COL_YELLOW);
            }
        }
    rect_fast(x + 8, GROUND_Y - 8, 5, 8, COL_BLUE);  /* porta */
}

static int hud_score, hud_energy, hud_phase, hud_targets, hud_held;

static void draw_hud(int force)
{
    if (force) {
        rect_fast(0, 0, 128, HUD_H, COL_BLUE);
        rect_fast(0, HUD_H - 1, 128, 1, COL_GREEN);
        draw_text(2, 2, "PONTOS", COL_GREEN, 1);
        draw_text(2, 8, "ENERGIA", COL_GREEN, 1);
        draw_text(76, 2, "FASE", COL_GREEN, 1);
        draw_text(76, 8, "ALVOS", COL_GREEN, 1);
        hud_score = hud_energy = hud_phase = hud_targets = -1;
        hud_held = -2;
    }
    if ((int)score != hud_score) {
        hud_score = (int)score;
        rect_fast(28, 2, 24, 5, COL_BLUE);
        draw_num(28, 2, score, 5, COL_YELLOW);
        mirror_score();
    }
    if (energy != hud_energy) {
        hud_energy = energy;
        rect_fast(32, 8, 32, 5, COL_BLUE);
        rect_fast(32, 8, 32, 5, COL_GREEN);
        if (energy > 0)
            rect_fast(32, 8, energy * 32 / 100, 5,
                      energy > 25 ? COL_YELLOW : COL_RED);
    }
    if (phase != hud_phase) {
        hud_phase = phase;
        rect_fast(94, 2, 8, 5, COL_BLUE);
        draw_num(94, 2, (unsigned int)phase, 1, COL_YELLOW);
    }
    if (targets_left != hud_targets) {
        hud_targets = targets_left;
        rect_fast(100, 8, 8, 5, COL_BLUE);
        draw_num(100, 8, (unsigned int)targets_left, 1, COL_YELLOW);
    }
    if (held_type != hud_held) {
        hud_held = held_type;
        rect_fast(100, 1, 28, 6, COL_BLUE);
        if (held_type >= 0)
            draw_text(100, 2, obj_name[held_type], COL_RED, 1);
    }
}

static void draw_scene(void)
{
    int i, x;
    rect_fast(0, HUD_H, 128, GROUND_Y - HUD_H, COL_BLUE);
    /* nuvens de tempestade */
    for (i = 0; i < 4; i++) {
        x = 6 + i * 32;
        rect_fast(x, 20 + (i & 1) * 6, 24, 5, COL_YELLOW);
        rect_fast(x + 4, 16 + (i & 1) * 6, 16, 4, COL_YELLOW);
    }
    /* colinas ao fundo */
    for (i = 0; i < 5; i++) {
        rect_fast(i * 28, 152, 28, 16, COL_GREEN);
        rect_fast(i * 28 + 6, 146, 16, 6, COL_GREEN);
    }
    rect_fast(0, GROUND_Y, 128, 192 - GROUND_Y, COL_GREEN);
    rect_fast(0, GROUND_Y, 128, 3, COL_YELLOW);
    for (x = 4; x < 128; x += 16)               /* marcas da rua */
        rect_fast(x, GROUND_Y + 10, 8, 2, COL_YELLOW);
    for (i = 0; i < NTARGET; i++)
        draw_building(i);
    draw_hud(1);
    draw_hud(0);
    for (i = 0; i < NSAVE; i++)
        save_on[i] = 0;
}

/* ---------------- entidades: apagar / desenhar ------------------ */

static const unsigned char *obj_sprite(int type)
{
    return type == OT_CRATE ? spr_crate :
           type == OT_BARREL ? spr_barrel :
           type == OT_CAR ? spr_car : spr_soldier;
}

static void draw_hurricane(void)
{
    int i, w, y, cx;
    /* nuvem do topo */
    rect_fast(hurricane_x - 24, hurricane_y - 58, 48, 6, COL_YELLOW);
    rect_fast(hurricane_x - 19, hurricane_y - 63, 38, 5, COL_YELLOW);
    rect_fast(hurricane_x - 24, hurricane_y - 52, 48, 3, COL_RED);
    /* funil: faixas que estreitam e balancam (giro) */
    for (i = 0; i < 16; i++) {
        y = hurricane_y - 49 + i * 3;
        w = 38 - i * 2;
        if (w < 5) w = 5;
        cx = hurricane_x + sway[(frame_no + i) & 15];
        rect_fast(cx - w / 2, y, w, 3,
                  (i % 3 == 2) ? COL_RED : COL_YELLOW);
    }
    rect_fast(hurricane_x - 2, hurricane_y - 2, 5, 3, COL_YELLOW);
    /* detritos girando em volta */
    for (i = 0; i < 4; i++) {
        int p = (frame_no * 2 + i * 4) & 15;
        plot(hurricane_x + orbit_x[p] * 2,
             hurricane_y - 34 + orbit_y[p] * 2, COL_RED);
        plot(hurricane_x + orbit_x[p] * 2 + 1,
             hurricane_y - 34 + orbit_y[p] * 2, COL_RED);
    }
}

static void erase_entities(void)
{
    int i;
    restore_under(13);
    restore_under(12);
    for (i = NBULLET - 1; i >= 0; i--)
        restore_under(8 + i);
    for (i = NOBJ - 1; i >= 0; i--)
        restore_under(i);
}

static void draw_entities(void)
{
    int i;
    for (i = 0; i < NOBJ; i++) {
        if (obj_state[i] == OS_GONE)
            continue;
        save_under(i, obj_x[i], obj_y[i], 12, 10);
        blit_sprite(obj_x[i], obj_y[i], 3, 10,
                    obj_sprite(obj_type[i]),
                    obj_type[i] == OT_SOLDIER && obj_dir[i] < 0);
    }
    for (i = 0; i < NBULLET; i++) {
        if (!bullet_on[i])
            continue;
        save_under(8 + i, bullet_x[i], bullet_y[i], 5, 2);
        rect_fast(bullet_x[i], bullet_y[i], 4, 2, COL_YELLOW);
    }
    if (expl_t > 0) {
        int r = expl_t > 8 ? 8 : expl_t;
        save_under(12, expl_x - 9, expl_y - 9, 19, 19);
        rect_fast(expl_x - r, expl_y - 2, r * 2, 4, COL_RED);
        rect_fast(expl_x - 2, expl_y - r, 4, r * 2, COL_YELLOW);
        rect_fast(expl_x - r / 2, expl_y - r / 2, r, r, COL_YELLOW);
    }
    save_under(13, hurricane_x - 25, hurricane_y - 64, 51, 67);
    draw_hurricane();
    if (banner_t > 0) {
        /* aviso de fase por cima (apagado ao redesenhar a cena) */
        rect_fast(34, 44, 60, 16, COL_GREEN);
        rect_fast(36, 46, 56, 12, COL_BLUE);
        draw_text(46, 50, "FASE", COL_YELLOW, 1);
        draw_num(66, 50, (unsigned int)phase, 1, COL_RED);
    }
}

/* ---------------- regras ---------------------------------------- */

static void setup_phase(void)
{
    int i;
    targets_left = NTARGET;
    for (i = 0; i < NTARGET; i++) {
        target_max[i] = 2 + phase + i;
        if (target_max[i] > 9)
            target_max[i] = 9;
        target_hp[i] = target_max[i];
    }
    for (i = 0; i < NOBJ; i++) {
        obj_type[i] = spawn_type[i];
        obj_x[i] = spawn_x[i];
        obj_y[i] = GROUND_Y - 10;
        obj_state[i] = OS_IDLE;
        obj_dir[i] = (i & 1) ? -1 : 1;
        obj_vx[i] = obj_vy[i] = 0;
        obj_timer[i] = 50 + i * 23;
    }
    for (i = 0; i < NBULLET; i++)
        bullet_on[i] = 0;
    held_type = -1;
    held_index = -1;
    expl_t = 0;
    invuln = 0;
    draw_scene();
}

static void respawn_object(int i)
{
    obj_x[i] = spawn_x[rnd(NOBJ)];
    obj_y[i] = GROUND_Y - 10;
    obj_state[i] = OS_IDLE;
    obj_vx[i] = obj_vy[i] = 0;
    obj_timer[i] = 50 + rnd(60);
}

static void try_suck(void)
{
    int i, best = -1, best_dx = 99;
    if (hurricane_y < 128)
        return;                     /* precisa descer ate o chao */
    for (i = 0; i < NOBJ; i++) {
        int dx;
        if (obj_state[i] != OS_IDLE)
            continue;
        dx = iabs(obj_x[i] + 6 - hurricane_x);
        if (dx <= 16 && dx < best_dx) {
            best_dx = dx;
            best = i;
        }
    }
    if (best < 0)
        return;
    held_index = best;
    held_type = obj_type[best];
    obj_state[best] = OS_HELD;
    suck_count++;
    score += held_type == OT_SOLDIER ? 50 : 10;
    energy += held_type == OT_SOLDIER ? 6 : 2;
    if (energy > 100)
        energy = 100;
    sfx_start(1);
}

static void throw_held(int input)
{
    int i = held_index;
    if (i < 0)
        return;
    obj_state[i] = OS_FLYING;
    obj_x[i] = hurricane_x - 6;
    obj_y[i] = hurricane_y - 22;
    obj_vx[i] = facing * 3;
    if (input & MOVE_LEFT) obj_vx[i] = -4;
    if (input & MOVE_RIGHT) obj_vx[i] = 4;
    obj_vy[i] = -1;
    if (input & MOVE_UP) obj_vy[i] = -4;
    if (input & MOVE_DOWN) obj_vy[i] = 2;
    obj_grav[i] = 0;
    held_index = -1;
    held_type = -1;
    throw_count++;
    sfx_start(2);
}

/* devolve 1 se a fase acabou (todos os predios no chao) */
static int hit_building(int i, int b)
{
    int power = obj_power[obj_type[i]];
    target_hp[b] -= power;
    hit_count++;
    score += (unsigned int)(100 * power);
    expl_x = obj_x[i] + 6;
    expl_y = obj_y[i] + 5;
    expl_t = 12;
    obj_state[i] = OS_GONE;
    obj_timer[i] = 80;
    if (target_hp[b] <= 0) {
        target_hp[b] = 0;
        targets_left--;
        destroyed_count++;
        score += 500;
        sfx_start(5);
    } else {
        sfx_start(3);
    }
    draw_building(b);
    return targets_left <= 0;
}

static void update_objects(void)
{
    int i, b;
    for (i = 0; i < NOBJ; i++) {
        if (obj_state[i] == OS_GONE) {
            if (--obj_timer[i] <= 0)
                respawn_object(i);
        } else if (obj_state[i] == OS_HELD) {
            int p = (frame_no * 2) & 15;
            obj_x[i] = hurricane_x + orbit_x[p] - 6;
            obj_y[i] = hurricane_y - 30 + orbit_y[p];
        } else if (obj_state[i] == OS_FLYING) {
            obj_x[i] += obj_vx[i];
            obj_y[i] += obj_vy[i];
            if (++obj_grav[i] >= 3) {
                obj_grav[i] = 0;
                if (obj_vy[i] < 6)
                    obj_vy[i]++;
            }
            for (b = 0; b < NTARGET; b++) {
                if (target_hp[b] <= 0)
                    continue;
                if (obj_x[i] + 10 >= target_x[b] &&
                    obj_x[i] + 2 <= target_x[b] + TARGET_W &&
                    obj_y[i] + 9 >= GROUND_Y - target_h[b] &&
                    obj_y[i] <= GROUND_Y) {
                    hit_building(i, b);
                    break;
                }
            }
            if (obj_state[i] == OS_FLYING &&
                (obj_y[i] >= GROUND_Y - 10 || obj_x[i] < -12 ||
                 obj_x[i] > 128)) {
                /* caiu no chao: quebra e renasce depois */
                expl_x = obj_x[i] + 6;
                expl_y = GROUND_Y - 4;
                expl_t = 8;
                obj_state[i] = OS_GONE;
                obj_timer[i] = 70;
                sfx_start(3);
            }
        } else if (obj_type[i] == OT_SOLDIER) {
            /* patrulha e atira no funil */
            int nx = obj_x[i] + obj_dir[i];
            int blocked = 0;
            for (b = 0; b < NTARGET; b++)
                if (target_hp[b] > 0 && nx + 10 >= target_x[b] &&
                    nx + 2 <= target_x[b] + TARGET_W)
                    blocked = 1;
            if (blocked || nx < 2 || nx > 114)
                obj_dir[i] = -obj_dir[i];
            else
                obj_x[i] = nx;
            if (--obj_timer[i] <= 0) {
                int j;
                obj_timer[i] = 95 - phase * 8 + rnd(40);
                if (obj_timer[i] < 45)
                    obj_timer[i] = 45;
                for (j = 0; j < NBULLET; j++)
                    if (!bullet_on[j]) {
                        bullet_on[j] = 1;
                        bullet_x[j] = obj_x[i] + 6;
                        bullet_y[j] = obj_y[i] + 2;
                        bullet_vx[j] = hurricane_x >= obj_x[i] ? 3 : -3;
                        bullet_vy[j] =
                            (hurricane_y - 24 - bullet_y[j]) / 18;
                        if (bullet_vy[j] < -2) bullet_vy[j] = -2;
                        if (bullet_vy[j] > 2) bullet_vy[j] = 2;
                        sfx_start(8);
                        break;
                    }
            }
        }
    }
}

static void update_bullets(void)
{
    int i;
    for (i = 0; i < NBULLET; i++) {
        if (!bullet_on[i])
            continue;
        bullet_x[i] += bullet_vx[i];
        bullet_y[i] += bullet_vy[i];
        if (bullet_x[i] < -4 || bullet_x[i] > 128 ||
            bullet_y[i] < HUD_H || bullet_y[i] > GROUND_Y) {
            bullet_on[i] = 0;
            continue;
        }
        if (invuln <= 0 &&
            iabs(bullet_x[i] - hurricane_x) <= 12 &&
            bullet_y[i] >= hurricane_y - 50 &&
            bullet_y[i] <= hurricane_y) {
            bullet_on[i] = 0;
            energy -= 8;
            damage_count++;
            invuln = 36;
            expl_x = bullet_x[i];
            expl_y = bullet_y[i];
            expl_t = 8;
            sfx_start(4);
        }
    }
}

/* joga uma partida; devolve 1 = venceu as 5 fases, 0 = energia zero */
static int play_game(void)
{
    int prev_input = 0xFFFF;
    unsigned int last_ticks = ticks;
    unsigned int sec_ticks = ticks;

    score = 0;
    energy = 100;
    phase = 1;
    suck_count = throw_count = hit_count = 0;
    destroyed_count = damage_count = 0;
    hurricane_x = 64;
    hurricane_y = 120;
    facing = 1;
    banner_t = 0;
    game_state = 1;
    setup_phase();

    while (energy > 0) {
        int input, dt, step;
        unsigned int now = ticks;
        dt = (int)((now - last_ticks) / 12U);
        last_ticks = now;
        if (dt < 1) dt = 1;
        if (dt > 3) dt = 3;
        frame_no++;
        input = read_input();
        erase_entities();
        for (step = 0; step < dt; step++) {
            int fire_edge = step == 0 &&
                ((input & MOVE_FIRE) && !(prev_input & MOVE_FIRE));
            if (input & MOVE_LEFT) {
                hurricane_x -= 2;
                facing = -1;
            }
            if (input & MOVE_RIGHT) {
                hurricane_x += 2;
                facing = 1;
            }
            if (input & MOVE_UP)
                hurricane_y -= 2;
            if (input & MOVE_DOWN)
                hurricane_y += 2;
            if (hurricane_x < 14) hurricane_x = 14;
            if (hurricane_x > 114) hurricane_x = 114;
            if (hurricane_y < 78) hurricane_y = 78;
            if (hurricane_y > 164) hurricane_y = 164;
            if (fire_edge) {
                if (held_type >= 0)
                    throw_held(input);
                else
                    try_suck();
            }
            update_objects();
            update_bullets();
            if (expl_t > 0)
                expl_t--;
            if (invuln > 0)
                invuln--;
            if (banner_t > 0) {
                banner_t--;
                if (banner_t == 0)
                    draw_scene();
            }
            if (step == 0 && now - sec_ticks >= 368U) {
                sec_ticks += 368U;
                energy--;               /* 1 por segundo (ticks) */
            }
            if (targets_left <= 0) {
                score += (unsigned int)(250 * phase);
                if (phase >= LAST_PHASE) {
                    draw_entities();
                    draw_hud(0);
                    sfx_start(7);
                    {
                        int i;
                        for (i = 0; i < 64; i++) {
                            sfx_tick(1);
                            frame_wait();
                            frame_no++;
                        }
                    }
                    sound_off();
                    game_state = 3;
                    return 1;
                }
                phase++;
                energy += 40;
                if (energy > 100)
                    energy = 100;
                setup_phase();
                banner_t = 55;
                sfx_start(6);
                break;
            }
            if (energy <= 0)
                break;
        }
        prev_input = input;
        if (energy < 0)
            energy = 0;
        draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        frame_wait();
    }
    game_state = 2;
    sfx_start(4);
    {
        int i;
        for (i = 0; i < 36; i++) {
            sfx_tick(1);
            frame_wait();
            frame_no++;
        }
    }
    sound_off();
    return 0;
}

/* ---------------- titulo e fim de jogo -------------------------- */

static void draw_title(void)
{
    phase = 1;
    score = 0;
    energy = 100;
    hurricane_x = 64;
    hurricane_y = 142;
    facing = 1;
    banner_t = 0;
    setup_phase();
    rect_fast(14, 16, 100, 38, COL_BLUE);
    draw_text_c(24, "GOD", COL_RED, 3);
    draw_text_c(22, "GOD", COL_YELLOW, 3);
    draw_text_c(42, "HURRICANE", COL_RED, 2);
    draw_text_c(40, "HURRICANE", COL_YELLOW, 2);
    rect_fast(0, 176, 128, 16, COL_BLUE);
    draw_text_c(178, "FOGO SUGA - FOGO ARREMESSA", COL_YELLOW, 1);
    draw_text_c(185, "DR MARCELO COELHO SILVA", COL_GREEN, 1);
    if (hi_score > 0) {
        draw_text(36, 58, "RECORDE", COL_GREEN, 1);
        draw_num(64, 58, hi_score, 5, COL_YELLOW);
    }
    draw_entities();
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    game_state = 0;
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
        if ((frame_no & 1) == 0) {
            erase_entities();
            draw_entities();
        }
        if ((frame_no & 15) == 0) {
            rect_fast(8, 58, 112, 7, COL_BLUE);
            if ((frame_no >> 4) & 1)
                draw_text_c(59, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
    }
}

static void game_over_screen(int won)
{
    int input, prev = 0xFFFF;
    rect_fast(14, 52, 100, 84, COL_GREEN);
    rect_fast(16, 54, 96, 80, COL_BLUE);
    if (won) {
        draw_text_c(64, "VITORIA!", COL_RED, 2);
        draw_text_c(62, "VITORIA!", COL_YELLOW, 2);
    } else {
        draw_text_c(64, "FIM DE JOGO", COL_RED, 2);
        draw_text_c(62, "FIM DE JOGO", COL_YELLOW, 2);
    }
    draw_text(30, 86, "PONTOS", COL_GREEN, 1);
    draw_num(58, 86, score, 5, COL_YELLOW);
    draw_text(30, 96, "FASE", COL_GREEN, 1);
    draw_num(58, 96, (unsigned int)phase, 1, COL_YELLOW);
    draw_text(30, 106, "RECORDE", COL_GREEN, 1);
    draw_num(62, 106, hi_score, 5, COL_YELLOW);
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
    int won, i;
    hi_score = 0;
    rng_state = 12345;
    for (i = 0; i < NOBJ; i++)
        save_buf[i] = buf_obj[i];
    for (i = 0; i < NBULLET; i++)
        save_buf[8 + i] = buf_bullet[i];
    save_buf[12] = buf_expl;
    save_buf[13] = buf_hurr;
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
        won = play_game();
        if (score > hi_score)
            hi_score = score;
        mirror_score();
        game_over_screen(won);
    }
    return 0;
}
