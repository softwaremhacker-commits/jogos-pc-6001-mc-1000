/*
 * SPACE MOUSE MC-1000 - conversao homebrew para o CCE MC-1000
 * ----------------------------------------------------------------
 * EXIGE ROM B + expansao PL48 (48 KB de RAM). NAO roda na maquina
 * base de 16 KB nem so com a ROM A: o binario passa de 16 KB de
 * proposito. Conjunto "PC 6001 - PL48 + MC 1000", pedido de
 * Marcelo Coelho Silva em 2026-12-18.
 *
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, +mc1000), das
 * regras publicamente descritas de Space Mouse (NEC PC-6001,
 * 32 KB; classico de Takanari Suzuki, 1981): a gata Alice sobe
 * uma torre pelos vaos de cada piso, sem poder descer, antes que
 * o oxigenio acabe e sem ser pega pelos ratos espaciais, que
 * correm em frente, caem pelos vaos e so viram ao bater em
 * parede, obstaculo, outro rato ou moeda pousada. A moeda de
 * poder que cai da invencibilidade para socar ratos e quebrar
 * tetos subindo varios pisos. Escopo PL48 desenhado aqui: 5
 * torres (30 a 60 andares, camera por andar), portas com chave,
 * lajes duras que o poder nao quebra, obstaculos, tesouros,
 * capsulas de oxigenio, vida extra, 4 tipos de rato (normal,
 * veloz, blindado de 2 socos, saltador de vao), soco em cadeia
 * com bonus crescente, particulas, musica no canal B do AY e
 * 3 dificuldades; depois da 5a torre, o ciclo recomeca mais
 * rapido (modo infinito). Nenhuma ROM foi baixada e nenhum
 * codigo, desenho ou som do original foi copiado: sprites, sons,
 * torres e regras de detalhe sao originais.
 * Preparado por Marcelo Coelho Silva.
 *
 * Memoria PL48: RAM 0x0000-0xBFFF, mas 0x8000-0x9FFF e a janela
 * da VRAM (bit0 da porta 0x80 = 0), por isso codigo/dados/BSS
 * ficam abaixo de 0x8000 (conferido no.map) e a VRAM CG6 segue
 * em 0x8000. Motor dos portes provados: modo de jogo/TLOAD,
 * pagina 0x0100 reinicializada, placar espelhado, IRQ propria de
 * 368 Hz sem encadear a da ROM, matriz direta pelo AY (reg7
 * reescrito a cada varredura), modo escolhido por quem comeca
 * (M = teclado, fogo = joystick; nao misturar: Q e o "baixo" do
 * joystick 1), desenho incremental com save-under; a cena so e
 * redesenhada na transicao de torre/camera.
 * Video CG6 128x192, porta 0x80=0x98, CSS=0 (verde/amarelo/azul/
 * vermelho): azul e o interior da torre, amarelo Alice/lajes,
 * vermelho ratos/perigo, verde portas/oxigenio. CSS=1 daria
 * fundo magenta e tiraria verde e vermelho.
 */

#include <stdint.h>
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

/* plot/rect_fast em assembly, reaproveitados do Freeway v2 */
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
    {'A', {2,5,7,5,5}}, {'B', {6,5,6,5,6}}, {'C', {3,4,4,4,3}},
    {'D', {6,5,5,5,6}}, {'E', {7,4,6,4,7}}, {'F', {7,4,6,4,4}},
    {'G', {3,4,5,5,3}}, {'H', {5,5,7,5,5}}, {'I', {7,2,2,2,7}},
    {'J', {1,1,1,5,2}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,7,5,5}}, {'N', {5,7,7,7,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, 
    {'Y', {5,5,2,2,2}}, {'K', {5,5,6,5,5}},
    {'Q', {2,5,5,6,3}}, {'W', {5,5,7,7,5}},
    {'X', {5,5,2,5,5}}, {'Z', {7,1,2,4,7}},
    {':', {0,2,0,2,0}}, {'+', {0,2,7,2,0}},
    {'-', {0,0,7,0,0}}, {'!', {2,2,2,0,2}}, 
    {'/', {1,1,2,4,4}},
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
    int n = 0;
    while (s[n])
        n++;
    return n * 4 * scale - scale;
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
        unsigned int q = 0;
        while (value >= 10) {
            value -= 10;
            q++;
        }
        buf[i] = (char)('0' + value);
        value = q;
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
}

static void blit_sprite(int x, int y, int wb, int h,
                        const unsigned char *spr, int mirror);
/* blit especializado 12x8 (wb=3, h=8, sem espelho): shifts de
 * 0/2/4/6 bits desenrolados com rrca/rlca+mascara, sem laco de
 * deslocamento por byte (o generico dos portes anteriores era
 * lento demais com 18 inimigos por quadro). */
#asm
_blit_sprite:
    push ix
    ld ix,0
    add ix,sp
    ld l,(ix+6)         ; spr
    ld h,(ix+7)
    ld (bs_spr),hl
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
    ld a,8
    ld (bs_rows),a
bs_row:
    ; linha do sprite: m0 d0 m1 d1 m2 d2 (intercalado)
    ld hl,(bs_spr)
    ld a,(hl)
    ld (bs_m),a
    inc hl
    ld a,(hl)
    ld (bs_d),a
    inc hl
    ld a,(hl)
    ld (bs_m+1),a
    inc hl
    ld a,(hl)
    ld (bs_d+1),a
    inc hl
    ld a,(hl)
    ld (bs_m+2),a
    inc hl
    ld a,(hl)
    ld (bs_d+2),a
    inc hl
    ld (bs_spr),hl
    ld hl,bs_m
    ld de,bs_om
    call bs_shift3
    ld hl,bs_d
    ld de,bs_od
    call bs_shift3
    ld hl,(bs_dst)
    ld de,bs_om
    ld bc,bs_od
    ld a,4
    ld (bs_cols),a
bs_merge:
    ld a,(de)
    or a
    jr z,bs_skip
    cpl
    and (hl)
    ld (bs_tmp),a
    ld a,(bc)
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (hl),a
bs_skip:
    inc hl
    inc de
    inc bc
    ld a,(bs_cols)
    dec a
    ld (bs_cols),a
    jr nz,bs_merge
    ld hl,(bs_dst)
    ld de,32
    add hl,de
    ld (bs_dst),hl
    ld a,(bs_rows)
    dec a
    ld (bs_rows),a
    jr nz,bs_row
    ret
; bs_shift3: hl=3 bytes fonte, de=4 bytes destino, bs_shift=0/2/4/6
bs_shift3:
    ld a,(bs_shift)
    or a
    jp z,bs_s0
    cp 2
    jp z,bs_s2
    cp 4
    jp z,bs_s4
    ; shift 6: out0=a>>6 out1=a<<2|b>>6 out2=b<<2|c>>6 out3=c<<2
    ld a,(hl)
    rlca
    rlca
    and $03
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    and $FC
    ld (bs_tmp),a
    inc hl
    ld a,(hl)
    rlca
    rlca
    and $03
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    and $FC
    ld (bs_tmp),a
    inc hl
    ld a,(hl)
    rlca
    rlca
    and $03
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    and $FC
    ld (de),a
    ret
bs_s0:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    ld a,(hl)
    ld (de),a
    inc de
    xor a
    ld (de),a
    ret
bs_s2:
    ld a,(hl)
    rrca
    rrca
    and $3F
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    and $C0
    ld (bs_tmp),a
    inc hl
    ld a,(hl)
    rrca
    rrca
    and $3F
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    and $C0
    ld (bs_tmp),a
    inc hl
    ld a,(hl)
    rrca
    rrca
    and $3F
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    and $C0
    ld (de),a
    ret
bs_s4:
    ld a,(hl)
    rrca
    rrca
    rrca
    rrca
    and $0F
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    rlca
    rlca
    and $F0
    ld (bs_tmp),a
    inc hl
    ld a,(hl)
    rrca
    rrca
    rrca
    rrca
    and $0F
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    rlca
    rlca
    and $F0
    ld (bs_tmp),a
    inc hl
    ld a,(hl)
    rrca
    rrca
    rrca
    rrca
    and $0F
    push hl
    ld hl,bs_tmp
    or (hl)
    pop hl
    ld (de),a
    inc de
    ld a,(hl)
    rlca
    rlca
    rlca
    rlca
    and $F0
    ld (de),a
    ret
bs_dst: dw 0
bs_spr: dw 0
bs_shift: db 0
bs_rows: db 0
bs_cols: db 0
bs_tmp: db 0
bs_m: ds 3
bs_d: ds 3
bs_om: ds 4
bs_od: ds 4
#endasm
#define AY_MIXER 0x5A /* tom A+B, ruido C, IOA saida, IOB entrada */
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
 * Canal A: efeitos. Ruido no canal C: explosoes.
 * Mixer 0x5C: IOA saida (bit6=1), IOB entrada (bit7=0), tom A
 * ligado, tons B/C desligados, ruido so no C. A varredura da
 * matriz reescreve este mesmo valor no reg7. */

static int sfx_frames;
static int music_on;
static int music_step;
static int game_frame_fwd;
static int sfx_kind; /*1 subir 2 soco/morte 3 moeda 4 batida
                       5 onda completa 6 vida extra*/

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
    ay_tone(1, 0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
}
/* Linha de baixo original (canal B), 32 passos; 0 = pausa. */
static const unsigned int bass_line[32] = {
    340,0,255,0,340,0,428,0, 382,0,285,0,382,0,321,0,
    340,0,255,0,340,0,428,0, 285,0,321,0,255,0,214,0
};
static void music_tick(void)
{
    unsigned int per;
    if (!music_on) { ay_tone(1, 0, 0); return; }
    if ((game_frame_fwd & 7) != 0)
        return;
    per = bass_line[music_step & 31];
    music_step++;
    if (per)
        ay_tone(1, (int)per, 7);
    else
        ay_tone(1, 0, 0);
}

static void sfx_start(int kind)
{
    if (kind == 1 && sfx_kind == 2 && sfx_frames > 4)
        return;                     /* nao corta a explosao */
    static const unsigned char dur[9] = {0, 7, 26, 28, 34, 60, 48, 36, 72};
    sfx_kind = kind;
    sfx_frames = dur[kind];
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
        ay_tone(0, 90 + (7 - sfx_frames) * 55, 10);    /* tiro */
    } else if (sfx_kind == 2) {
        ay_noise(6 + (26 - sfx_frames) / 3, 13);       /* explosao */
        ay_tone(0, 220 + (26 - sfx_frames) * 16, 7);
    } else if (sfx_kind == 3) {
        int ph = (28 - sfx_frames) & 7;                /* sirene */
        ay_tone(0, ph < 4 ? 340 - ph * 45 : 160 + (ph - 4) * 45, 9);
    } else if (sfx_kind == 4) {
        ay_noise(10, 13);                              /* impacto */
        ay_tone(0, 140 + (34 - sfx_frames) * 12, 11);
    } else if (sfx_kind == 5) {
        ay_tone(0, 255 - ((60 - sfx_frames) / 12) * 40, 11);
    } else if (sfx_kind == 6) {
        ay_tone(0, 191 - ((48 - sfx_frames) / 12) * 32, 11);
    } else if (sfx_kind == 7) {          /* power-up */
        ay_tone(0, 255 - ((36 - sfx_frames) / 6) * 30, 11);
    } else {                             /* nave-mae */
        int ph = (72 - sfx_frames) & 15;
        ay_tone(0, 180 + ph * 18, 11);
        ay_noise(12, 8);
    }
}


/* ---------------- sprites originais 12x8 (mascara+dados) ------- */
static const unsigned char spr_alice1[] = { 0x30, 0x10, 0x00, 0x00, 0x0C, 0x04, 0x3C, 0x14, 0x00, 0x00, 0x3C, 0x14, 0x0F, 0x05, 0xFF, 0x55, 0xF0, 0x50, 0x3F, 0x1F, 0xFF, 0x55, 0xFC, 0xF4, 0x3F, 0x15, 0xFF, 0x55, 0xFC, 0x54, 0x03, 0x00, 0xFF, 0x00, 0xC0, 0x00, 0x0F, 0x00, 0xFF, 0x41, 0xF0, 0x00, 0x0F, 0x00, 0x00, 0x00, 0xF0, 0x00 }; /* 12x8 */
static const unsigned char spr_alice2[] = { 0x30, 0x10, 0x00, 0x00, 0x0C, 0x04, 0x3C, 0x14, 0x00, 0x00, 0x3C, 0x14, 0x0F, 0x05, 0xFF, 0x55, 0xF0, 0x50, 0x3F, 0x1F, 0xFF, 0x55, 0xFC, 0xF4, 0x3F, 0x15, 0xFF, 0x55, 0xFC, 0x54, 0x03, 0x00, 0xFF, 0x00, 0xC0, 0x00, 0x0F, 0x00, 0xFF, 0x41, 0xF0, 0x00, 0x0C, 0x00, 0x00, 0x00, 0x30, 0x00 }; /* 12x8 */
static const unsigned char spr_alice_pow[] = { 0x30, 0x30, 0x00, 0x00, 0x0C, 0x0C, 0x3C, 0x3C, 0x00, 0x00, 0x3C, 0x3C, 0x0F, 0x0F, 0xFF, 0xFF, 0xF0, 0xF0, 0x3F, 0x3F, 0xFF, 0xFF, 0xFC, 0xFC, 0x3F, 0x3F, 0xFF, 0xFF, 0xFC, 0xFC, 0x03, 0x01, 0xFF, 0x55, 0xC0, 0x40, 0x0F, 0x05, 0xFF, 0xD7, 0xF0, 0x50, 0x0F, 0x05, 0x00, 0x00, 0xF0, 0x50 }; /* 12x8 */
static const unsigned char spr_alice1_l[] = { 0x30, 0x10, 0x00, 0x00, 0x0C, 0x04, 0x3C, 0x14, 0x00, 0x00, 0x3C, 0x14, 0x0F, 0x05, 0xFF, 0x55, 0xF0, 0x50, 0x3F, 0x1F, 0xFF, 0x55, 0xFC, 0xF4, 0x3F, 0x15, 0xFF, 0x55, 0xFC, 0x54, 0x03, 0x00, 0xFF, 0x00, 0xC0, 0x00, 0x0F, 0x00, 0xFF, 0x41, 0xF0, 0x00, 0x0F, 0x00, 0x00, 0x00, 0xF0, 0x00 }; /* 12x8 */
static const unsigned char spr_alice2_l[] = { 0x30, 0x10, 0x00, 0x00, 0x0C, 0x04, 0x3C, 0x14, 0x00, 0x00, 0x3C, 0x14, 0x0F, 0x05, 0xFF, 0x55, 0xF0, 0x50, 0x3F, 0x1F, 0xFF, 0x55, 0xFC, 0xF4, 0x3F, 0x15, 0xFF, 0x55, 0xFC, 0x54, 0x03, 0x00, 0xFF, 0x00, 0xC0, 0x00, 0x0F, 0x00, 0xFF, 0x41, 0xF0, 0x00, 0x0C, 0x00, 0x00, 0x00, 0x30, 0x00 }; /* 12x8 */
static const unsigned char spr_mouse_r1[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x3F, 0x35, 0xC0, 0xC0, 0x00, 0x00, 0x3F, 0x3F, 0xFF, 0xFF, 0xF0, 0xF0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFD, 0x3F, 0x3F, 0xFF, 0xFF, 0xF0, 0xF0, 0x0C, 0x0C, 0xC3, 0xC3, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30 }; /* 12x8 */
static const unsigned char spr_mouse_r2[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x3F, 0x35, 0xC0, 0xC0, 0x00, 0x00, 0x3F, 0x3F, 0xFF, 0xFF, 0xF0, 0xF0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFD, 0x3F, 0x3F, 0xFF, 0xFF, 0xF0, 0xF0, 0x0C, 0x0C, 0xC3, 0xC3, 0x30, 0x30, 0x03, 0x03, 0x03, 0x03, 0x00, 0x00 }; /* 12x8 */
static const unsigned char spr_mouse_l1[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF0, 0xF0, 0x00, 0x00, 0x03, 0x03, 0xFC, 0x5C, 0x0F, 0x0F, 0xFF, 0xFF, 0xFC, 0xFC, 0xFF, 0x7F, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x0F, 0xFF, 0xFF, 0xFC, 0xFC, 0x0C, 0x0C, 0xC3, 0xC3, 0x30, 0x30, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C }; /* 12x8 */
static const unsigned char spr_mouse_l2[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF0, 0xF0, 0x00, 0x00, 0x03, 0x03, 0xFC, 0x5C, 0x0F, 0x0F, 0xFF, 0xFF, 0xFC, 0xFC, 0xFF, 0x7F, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x0F, 0xFF, 0xFF, 0xFC, 0xFC, 0x0C, 0x0C, 0xC3, 0xC3, 0x30, 0x30, 0x00, 0x00, 0xC0, 0xC0, 0xC0, 0xC0 }; /* 12x8 */
static const unsigned char spr_mouse_fast_r1[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x05, 0x00, 0x00, 0x00, 0x00, 0x3F, 0x1F, 0xC0, 0x40, 0x00, 0x00, 0x3F, 0x15, 0xFF, 0x55, 0xF0, 0x50, 0xFF, 0x55, 0xFF, 0x55, 0xFF, 0x57, 0x3F, 0x15, 0xFF, 0x55, 0xF0, 0x50, 0x0C, 0x04, 0xC3, 0x41, 0x30, 0x10, 0x30, 0x10, 0x30, 0x10, 0x30, 0x10 }; /* 12x8 */
static const unsigned char spr_mouse_fast_r2[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x05, 0x00, 0x00, 0x00, 0x00, 0x3F, 0x1F, 0xC0, 0x40, 0x00, 0x00, 0x3F, 0x15, 0xFF, 0x55, 0xF0, 0x50, 0xFF, 0x55, 0xFF, 0x55, 0xFF, 0x57, 0x3F, 0x15, 0xFF, 0x55, 0xF0, 0x50, 0x0C, 0x04, 0xC3, 0x41, 0x30, 0x10, 0x03, 0x01, 0x03, 0x01, 0x00, 0x00 }; /* 12x8 */
static const unsigned char spr_mouse_fast_l1[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF0, 0x50, 0x00, 0x00, 0x03, 0x01, 0xFC, 0xF4, 0x0F, 0x05, 0xFF, 0x55, 0xFC, 0x54, 0xFF, 0xD5, 0xFF, 0x55, 0xFF, 0x55, 0x0F, 0x05, 0xFF, 0x55, 0xFC, 0x54, 0x0C, 0x04, 0xC3, 0x41, 0x30, 0x10, 0x0C, 0x04, 0x0C, 0x04, 0x0C, 0x04 }; /* 12x8 */
static const unsigned char spr_mouse_fast_l2[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF0, 0x50, 0x00, 0x00, 0x03, 0x01, 0xFC, 0xF4, 0x0F, 0x05, 0xFF, 0x55, 0xFC, 0x54, 0xFF, 0xD5, 0xFF, 0x55, 0xFF, 0x55, 0x0F, 0x05, 0xFF, 0x55, 0xFC, 0x54, 0x0C, 0x04, 0xC3, 0x41, 0x30, 0x10, 0x00, 0x00, 0xC0, 0x40, 0xC0, 0x40 }; /* 12x8 */
static const unsigned char spr_mouse_arm_r1[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3F, 0x05, 0xC0, 0x00, 0x00, 0x00, 0x3F, 0x00, 0xFF, 0x00, 0xF0, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x01, 0x3F, 0x00, 0xFF, 0x00, 0xF0, 0x00, 0x0C, 0x00, 0xC3, 0x00, 0x30, 0x00, 0x30, 0x00, 0x30, 0x00, 0x30, 0x00 }; /* 12x8 */
static const unsigned char spr_mouse_arm_r2[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3F, 0x05, 0xC0, 0x00, 0x00, 0x00, 0x3F, 0x00, 0xFF, 0x00, 0xF0, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x01, 0x3F, 0x00, 0xFF, 0x00, 0xF0, 0x00, 0x0C, 0x00, 0xC3, 0x00, 0x30, 0x00, 0x03, 0x00, 0x03, 0x00, 0x00, 0x00 }; /* 12x8 */
static const unsigned char spr_mouse_arm_l1[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF0, 0x00, 0x00, 0x00, 0x03, 0x00, 0xFC, 0x50, 0x0F, 0x00, 0xFF, 0x00, 0xFC, 0x00, 0xFF, 0x40, 0xFF, 0x00, 0xFF, 0x00, 0x0F, 0x00, 0xFF, 0x00, 0xFC, 0x00, 0x0C, 0x00, 0xC3, 0x00, 0x30, 0x00, 0x0C, 0x00, 0x0C, 0x00, 0x0C, 0x00 }; /* 12x8 */
static const unsigned char spr_mouse_arm_l2[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF0, 0x00, 0x00, 0x00, 0x03, 0x00, 0xFC, 0x50, 0x0F, 0x00, 0xFF, 0x00, 0xFC, 0x00, 0xFF, 0x40, 0xFF, 0x00, 0xFF, 0x00, 0x0F, 0x00, 0xFF, 0x00, 0xFC, 0x00, 0x0C, 0x00, 0xC3, 0x00, 0x30, 0x00, 0x00, 0x00, 0xC0, 0x00, 0xC0, 0x00 }; /* 12x8 */
static const unsigned char spr_mouse_jump_r1[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x3F, 0x30, 0xC0, 0xC0, 0x00, 0x00, 0x3F, 0x3F, 0xFF, 0xFF, 0xF0, 0xF0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFC, 0x3F, 0x3F, 0xFF, 0xFF, 0xF0, 0xF0, 0x0C, 0x0C, 0xC3, 0xC3, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30 }; /* 12x8 */
static const unsigned char spr_mouse_jump_r2[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x3F, 0x30, 0xC0, 0xC0, 0x00, 0x00, 0x3F, 0x3F, 0xFF, 0xFF, 0xF0, 0xF0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFC, 0x3F, 0x3F, 0xFF, 0xFF, 0xF0, 0xF0, 0x0C, 0x0C, 0xC3, 0xC3, 0x30, 0x30, 0x03, 0x03, 0x03, 0x03, 0x00, 0x00 }; /* 12x8 */
static const unsigned char spr_mouse_jump_l1[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF0, 0xF0, 0x00, 0x00, 0x03, 0x03, 0xFC, 0x0C, 0x0F, 0x0F, 0xFF, 0xFF, 0xFC, 0xFC, 0xFF, 0x3F, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x0F, 0xFF, 0xFF, 0xFC, 0xFC, 0x0C, 0x0C, 0xC3, 0xC3, 0x30, 0x30, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C }; /* 12x8 */
static const unsigned char spr_mouse_jump_l2[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xF0, 0xF0, 0x00, 0x00, 0x03, 0x03, 0xFC, 0x0C, 0x0F, 0x0F, 0xFF, 0xFF, 0xFC, 0xFC, 0xFF, 0x3F, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0x0F, 0xFF, 0xFF, 0xFC, 0xFC, 0x0C, 0x0C, 0xC3, 0xC3, 0x30, 0x30, 0x00, 0x00, 0xC0, 0xC0, 0xC0, 0xC0 }; /* 12x8 */
static const unsigned char spr_coin[] = { 0x00, 0x00, 0xFF, 0x55, 0x00, 0x00, 0x0F, 0x05, 0xFF, 0xFF, 0xF0, 0x50, 0x3F, 0x1D, 0xFF, 0x55, 0xFC, 0x74, 0x3F, 0x1D, 0xFF, 0xD7, 0xFC, 0x74, 0x3F, 0x1D, 0xFF, 0xD7, 0xFC, 0x74, 0x3F, 0x1D, 0xFF, 0x55, 0xFC, 0x74, 0x0F, 0x05, 0xFF, 0xFF, 0xF0, 0x50, 0x00, 0x00, 0xFF, 0x55, 0x00, 0x00 }; /* 12x8 */
static const unsigned char spr_key[] = { 0x0F, 0x05, 0xC0, 0x40, 0x00, 0x00, 0x30, 0x10, 0x30, 0x10, 0x00, 0x00, 0x30, 0x10, 0x3F, 0x15, 0xFC, 0x54, 0x0F, 0x05, 0xCC, 0x44, 0xCC, 0x44, 0x00, 0x00, 0x0C, 0x04, 0xC0, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 }; /* 12x8 */
static const unsigned char spr_oxy[] = { 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x03, 0x00, 0xFF, 0x55, 0xC0, 0x00, 0x0F, 0x01, 0xFF, 0x00, 0xF0, 0x40, 0x0F, 0x01, 0xFF, 0x14, 0xF0, 0x40, 0x0F, 0x01, 0xFF, 0x00, 0xF0, 0x40, 0x0F, 0x01, 0xFF, 0x00, 0xF0, 0x40, 0x03, 0x00, 0xFF, 0x55, 0xC0, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00 }; /* 12x8 */
static const unsigned char spr_gem[] = { 0x03, 0x03, 0xFF, 0xFF, 0xC0, 0xC0, 0x0F, 0x0D, 0xFF, 0x55, 0xF0, 0x70, 0x3F, 0x37, 0xFF, 0x55, 0xFC, 0xDC, 0x0F, 0x0D, 0xFF, 0x55, 0xF0, 0x70, 0x03, 0x03, 0xFF, 0x55, 0xC0, 0xC0, 0x00, 0x00, 0xFF, 0xD7, 0x00, 0x00, 0x00, 0x00, 0x3C, 0x3C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 }; /* 12x8 */
static const unsigned char spr_heart[] = { 0x3F, 0x3F, 0x00, 0x00, 0xFC, 0xFC, 0xFF, 0xDF, 0xC3, 0xC3, 0xFF, 0xFF, 0xFF, 0xD5, 0xFF, 0xFF, 0xFF, 0xFF, 0x3F, 0x37, 0xFF, 0xFF, 0xFC, 0xFC, 0x0F, 0x0F, 0xFF, 0xFF, 0xF0, 0xF0, 0x03, 0x03, 0xFF, 0xFF, 0xC0, 0xC0, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x3C, 0x3C, 0x00, 0x00 }; /* 12x8 */


/* ---------------- estado exposto (smoke test le pelo.map) ------- */
#define MAXM 14
#define MAXF 65
#define MAXPART 32
#define NSAVE 16            /* Alice + 14 ratos + moeda */
#define SLOT_ALICE 0
#define SLOT_MOUSE 1
#define SLOT_COIN 15

int alice_x, alice_floor, alice_climb, alice_face;
unsigned int score;
int lives, stage, tower_height, cam_floor;
int oxygen, oxygen_max, power_timer, keys_held, kills;
int mice_on, coin_on, coin_x, coin_floor, invuln_timer;
int difficulty, game_state, chain_count;
unsigned char gap1_x[MAXF], gap2_x[MAXF], broken_x[MAXF];
unsigned char door_on[MAXF], slab_hard[MAXF], obst_x[MAXF];
unsigned char item_type[MAXF], item_x[MAXF];
unsigned char mouse_on[MAXM], mouse_type[MAXM], mouse_floor[MAXM];
unsigned char mouse_x[MAXM], mouse_fall[MAXM], mouse_hp[MAXM];
signed char mouse_dir[MAXM];

#define ST_PREPARE 0
#define ST_PLAY 1
#define ST_DEATH 2
#define ST_CLEAR 3
#define ST_OVER 4

static unsigned int hi_score, rng_state, next_extra;
static int game_frame, state_timer, spawn_timer, coin_timer;
static int coin_prog, coin_landed, coin_wait, cycle_num;
static int alice_moving, bump_cool, death_by_oxygen;
static signed char mouse_acc[MAXM], mouse_cool[MAXM];
static unsigned char mouse_jump_used[MAXM];
static signed char part_x[MAXPART], part_y[MAXPART];
static signed char part_vx[MAXPART], part_vy[MAXPART];
static unsigned char part_life[MAXPART], part_col[MAXPART];
static int hud_cache[8];

struct stage_def {
    const char *name;
    unsigned char height, mice_cap, spawn_gap, doors, hard;
    unsigned char wall_col, slab_col;
};
static const struct stage_def stages[5] = {
    { "TORRE AZUL",     30, 5, 150, 0, 0, COL_GREEN,  COL_YELLOW },
    { "TORRE VERDE",    38, 6, 135, 1, 0, COL_YELLOW, COL_GREEN  },
    { "TORRE DOURADA",  44, 7, 120, 1, 1, COL_RED,    COL_YELLOW },
    { "TORRE VERMELHA", 52, 8, 105, 1, 1, COL_GREEN,  COL_RED    },
    { "TORRE FINAL",    60, 9,  90, 1, 1, COL_YELLOW, COL_RED    }
};
static const struct stage_def *sdef(void)
{
    return &stages[(stage - 1) % 5];
}

static int rnd(int n)
{
    int r;
    rng_state = rng_state * 25173U + 13849U;
    r = (int)((rng_state >> 8) & 127);
    while (r >= n)
        r -= n;
    return r;
}

static void mirror_score(void)
{
    unsigned int a = 0, b = 0, v = score;
    while (v >= 10) { v -= 10; a++; }
    v = hi_score;
    while (v >= 10) { v -= 10; b++; }
    *(volatile unsigned char *)0x0123 =
        (unsigned char)(a > 255 ? 255 : a);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(b > 255 ? 255 : b);
}

static void add_score(int pts)
{
    score += (unsigned int)pts;
    if (score >= next_extra) {
        next_extra += 10000;
        lives++;
        sfx_start(6);
    }
    mirror_score();
}

/* save-under (desenho incremental): pool e asm do motor provado */
static unsigned char save_pool[NSAVE * 32];
static unsigned char save_bx[NSAVE], save_y[NSAVE], save_h[NSAVE],
                     save_on[NSAVE];
static void save_under(int slot, int x, int y, int h);
static void restore_under(int slot);
#asm
_save_under:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; h
    ld (su_h),a
    ld a,(ix+6)         ; y
    ld (su_y),a
    ld a,(ix+8)         ; x
    srl a
    srl a
    cp 29
    jr c,su_bxok
    ld a,28
su_bxok:
    ld (su_bx),a
    ld a,(ix+10)        ; slot
    ld (su_slot),a
    pop ix
    ld e,a
    ld d,0
    ld hl,_save_bx
    add hl,de
    ld a,(su_bx)
    ld (hl),a
    ld hl,_save_y
    add hl,de
    ld a,(su_y)
    ld (hl),a
    ld hl,_save_h
    add hl,de
    ld a,(su_h)
    ld (hl),a
    ld hl,_save_on
    add hl,de
    ld (hl),1
    ; src = $8000 + y*32 + bx ; dst = pool + slot*32
    ld a,(su_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(su_bx)
    ld e,a
    ld d,0
    add hl,de
    ex de,hl            ; de = src (VRAM)
    ld a,(su_slot)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld bc,_save_pool
    add hl,bc           ; hl = dst (pool)
    ld bc,28
    ld (su_sadd),bc     ; src (VRAM) salta 28 apos 4 bytes
    ld bc,0
    ld (su_dadd),bc
    ex de,hl            ; hl=src, de=dst
    jp su_copy
_restore_under:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; slot
    ld (su_slot),a
    pop ix
    ld e,a
    ld d,0
    ld hl,_save_on
    add hl,de
    ld a,(hl)
    or a
    ret z
    ld (hl),0
    ld hl,_save_h
    add hl,de
    ld a,(hl)
    ld (su_h),a
    ld hl,_save_y
    add hl,de
    ld a,(hl)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld bc,$8000
    add hl,bc
    push hl
    ld a,(su_slot)
    ld e,a
    ld d,0
    ld hl,_save_bx
    add hl,de
    ld a,(hl)
    ld e,a
    ld d,0
    pop hl
    add hl,de
    ex de,hl            ; de = dst (VRAM)
    ld a,(su_slot)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld bc,_save_pool
    add hl,bc           ; hl = src (pool)
    ld bc,0
    ld (su_sadd),bc
    ld bc,28
    ld (su_dadd),bc
su_copy:
    ld a,(su_h)
    ld (su_rows),a
su_row:
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    ld a,(hl)
    ld (de),a
    inc hl
    inc de
    push de
    ld de,(su_sadd)
    add hl,de
    pop de
    push hl
    ld hl,(su_dadd)
    add hl,de
    ex de,hl
    pop hl
    ld a,(su_rows)
    dec a
    ld (su_rows),a
    jr nz,su_row
    ret
su_slot: db 0
su_bx: db 0
su_y: db 0
su_h: db 0
su_rows: db 0
su_sadd: dw 0
su_dadd: dw 0
#endasm


/* ---------------- torre: geometria e regras ---------------------- */
static int slab_y(int f)
{
    return 182 - (f - cam_floor) * 17;
}
static int alice_y(void)
{
    return slab_y(alice_floor) - 8 - alice_climb;
}
static int mouse_y(int i)
{
    return slab_y(mouse_floor[i]) - 8 + mouse_fall[i];
}
static int in_gap(int gx, int cx)
{
    if (gx >= 200)
        return 0;
    if (cx >= gx && cx < gx + 16)
        return 1;
    return 0;
}
static int solid_at(int f, int cx)
{
    if (f <= 0)
        return 1;
    if (in_gap(broken_x[f], cx))
        return 0;
    if (in_gap(gap1_x[f], cx) && !door_on[f])
        return 0;
    if (in_gap(gap2_x[f], cx))
        return 0;
    return 1;
}
/* centro do vao alcancavel a partir de cx no piso f, ou -1;
 * -2 = vao com porta trancada */
static int climb_gap(int f, int cx)
{
    int gx;
    gx = broken_x[f];
    if (gx < 200 && cx >= gx - 2 && cx < gx + 18)
        return gx + 8;
    gx = gap1_x[f];
    if (cx >= gx - 2 && cx < gx + 18) {
        if (door_on[f])
            return -2;
        return gx + 8;
    }
    gx = gap2_x[f];
    if (gx < 200 && cx >= gx - 2 && cx < gx + 18)
        return gx + 8;
    return -1;
}
static int overlap12(int ax, int bx)
{
    int d = ax - bx;
    if (d < 0)
        d = -d;
    if (d < 10)
        return 1;
    return 0;
}

static void spawn_particles(int x, int y, unsigned char col)
{
    int i, n = 0;
    for (i = 0; i < MAXPART && n < 10; i++) {
        if (!part_life[i]) {
            part_x[i] = (signed char)x;
            part_y[i] = (signed char)y;
            part_vx[i] = (signed char)(rnd(5) - 2);
            part_vy[i] = (signed char)(-(1 + rnd(3)));
            part_life[i] = (unsigned char)(8 + rnd(8));
            part_col[i] = col;
            n++;
        }
    }
}
static void update_particles(void)
{
    int i;
    for (i = 0; i < MAXPART; i++) {
        if (part_life[i]) {
            part_life[i]--;
            part_x[i] += part_vx[i];
            part_y[i] += part_vy[i];
            if ((game_frame & 1) == 0)
                part_vy[i]++;
            if (part_x[i] < 1 || part_x[i] > 126 ||
                part_y[i] < 15 || part_y[i] > 190)
                part_life[i] = 0;
        }
    }
}

/* ---------------- desenho da cena ------------------------------- */
static void draw_slab(int f)
{
    int y = slab_y(f), x;
    unsigned char col = sdef()->slab_col;
    if (y < 14 || y > 190)
        return;
    rect_fast(0, y - 9, 128, 14, COL_BLUE);
    /* janelinhas do fundo */
    for (x = 0; x < 5; x++) {
        int wx = 10 + ((f * 37 + x * 29) % 104);
        rect_fast(wx, y - 13, 3, 3,
                  ((f + x) & 1) ? COL_GREEN : COL_YELLOW);
    }
    if (slab_hard[f])
        col = COL_RED;
    x = 0;
    while (x < 128) {
        if (solid_at(f, x + 2)) {
            int x0 = x;
            while (x < 128 && solid_at(f, x + 2))
                x += 4;
            rect_fast(x0, y, x - x0, 4, col);
            rect_fast(x0, y, x - x0, 1, COL_YELLOW);
            if (slab_hard[f]) {
                int hx;
                for (hx = x0 + 1; hx < x; hx += 8)
                    plot(hx, y + 2, COL_YELLOW);
            }
        } else
            x += 4;
    }
    if (f == 0)
        rect_fast(0, y + 4, 128, 4, COL_RED);
    /* porta trancada sobre o vao */
    if (door_on[f]) {
        int gx = gap1_x[f];
        rect_fast(gx, y - 9, 2, 13, COL_GREEN);
        rect_fast(gx + 7, y - 9, 2, 13, COL_GREEN);
        rect_fast(gx + 14, y - 9, 2, 13, COL_GREEN);
        rect_fast(gx + 5, y - 5, 6, 5, COL_YELLOW);
        plot(gx + 7, y - 3, COL_RED);
        plot(gx + 8, y - 3, COL_RED);
    }
    /* obstaculo: bloco que vira os ratos e barra Alice */
    if (obst_x[f] < 200) {
        rect_fast(obst_x[f], y - 8, 12, 8, COL_RED);
        rect_fast(obst_x[f], y - 8, 12, 2, COL_YELLOW);
        plot(obst_x[f] + 3, y - 4, COL_BLUE);
        plot(obst_x[f] + 8, y - 4, COL_BLUE);
    }
    if (item_type[f] == 1)
        blit_sprite(item_x[f], y - 8, 3, 8, spr_gem, 0);
    else if (item_type[f] == 2)
        blit_sprite(item_x[f], y - 8, 3, 8, spr_key, 0);
    else if (item_type[f] == 3)
        blit_sprite(item_x[f], y - 8, 3, 8, spr_oxy, 0);
    else if (item_type[f] == 4)
        blit_sprite(item_x[f], y - 8, 3, 8, spr_heart, 0);
    /* foguete no telhado */
    if (f == tower_height) {
        rect_fast(102, y - 16, 10, 16, COL_YELLOW);
        rect_fast(104, y - 20, 6, 4, COL_RED);
        rect_fast(98, y - 6, 4, 6, COL_RED);
        rect_fast(112, y - 6, 4, 6, COL_RED);
        rect_fast(105, y - 12, 4, 4, COL_BLUE);
    }
}

static void draw_hud(int force)
{
    int vals[8], i, changed = force;
    vals[0] = (int)score; vals[1] = lives; vals[2] = stage;
    vals[3] = alice_floor; vals[4] = oxygen / 30;
    vals[5] = keys_held; vals[6] = power_timer / 30;
    vals[7] = difficulty;
    for (i = 0; i < 8; i++)
        if (vals[i] != hud_cache[i])
            changed = 1;
    if (!changed)
        return;
    if (!force && vals[0] == hud_cache[0] && vals[1] == hud_cache[1] &&
        vals[2] == hud_cache[2] && vals[3] == hud_cache[3] &&
        vals[5] == hud_cache[5]) {
        for (i = 0; i < 8; i++)
            hud_cache[i] = vals[i];
        rect_fast(12, 8, 42, 5, COL_RED);
        if (oxygen > 0 && oxygen_max > 0) {
            int w = oxygen / (oxygen_max / 40 + 1);
            if (w > 40) w = 40;
            rect_fast(13, 9, w, 3, COL_GREEN);
        }
        rect_fast(92, 8, 36, 5, COL_BLUE);
        if (power_timer > 0) {
            draw_text(92, 8, "PODER", COL_RED, 1);
            draw_num(114, 8, (unsigned int)(power_timer / 30 + 1),
                     1, COL_YELLOW);
        }
        return;
    }
    for (i = 0; i < 8; i++)
        hud_cache[i] = vals[i];
    rect_fast(0, 0, 128, 14, COL_BLUE);
    draw_text(2, 1, "PTS", COL_GREEN, 1);
    draw_num(16, 1, score, 5, COL_YELLOW);
    draw_text(44, 1, "VID", COL_GREEN, 1);
    draw_num(56, 1, (unsigned int)lives, 1, COL_YELLOW);
    draw_text(66, 1, "TORRE", COL_GREEN, 1);
    draw_num(88, 1, (unsigned int)stage, 1, COL_YELLOW);
    draw_text(98, 1, "AND", COL_GREEN, 1);
    draw_num(112, 1, (unsigned int)alice_floor, 2, COL_YELLOW);
    draw_text(2, 8, "O2", COL_GREEN, 1);
    rect_fast(12, 8, 42, 5, COL_RED);
    if (oxygen > 0 && oxygen_max > 0) {
        int w = oxygen / (oxygen_max / 40 + 1);
        if (w > 40) w = 40;
        rect_fast(13, 9, w, 3, COL_GREEN);
    }
    draw_text(60, 8, "CHAVE", COL_GREEN, 1);
    draw_num(82, 8, (unsigned int)keys_held, 1, COL_YELLOW);
    if (power_timer > 0) {
        draw_text(92, 8, "PODER", COL_RED, 1);
        draw_num(114, 8, (unsigned int)(power_timer / 30 + 1),
                 1, COL_YELLOW);
    }
}

static void draw_scene(void)
{
    int f, i;
    rect_fast(0, 14, 128, 178, COL_BLUE);
    rect_fast(0, 14, 3, 178, sdef()->wall_col);
    rect_fast(125, 14, 3, 178, sdef()->wall_col);
    for (f = cam_floor; f <= cam_floor + 9 && f <= tower_height; f++)
        draw_slab(f);
    for (i = 0; i < MAXPART; i++)
        part_life[i] = 0;
    draw_hud(1);
}

static void erase_entities(void)
{
    int i;
    restore_under(SLOT_ALICE);
    restore_under(SLOT_COIN);
    for (i = MAXM - 1; i >= 0; i--)
        restore_under(SLOT_MOUSE + i);
    for (i = 0; i < MAXPART; i++)
        if (part_life[i])
            plot(part_x[i], part_y[i], COL_BLUE);
}

static const unsigned char *mouse_sprite(int i)
{
    int fr = (game_frame >> 3) & 1;
    if (mouse_dir[i] > 0) {
        if (mouse_type[i] == 1)
            return fr ? spr_mouse_fast_r2 : spr_mouse_fast_r1;
        if (mouse_type[i] == 2)
            return fr ? spr_mouse_arm_r2 : spr_mouse_arm_r1;
        if (mouse_type[i] == 3)
            return fr ? spr_mouse_jump_r2 : spr_mouse_jump_r1;
        return fr ? spr_mouse_r2 : spr_mouse_r1;
    }
    if (mouse_type[i] == 1)
        return fr ? spr_mouse_fast_l2 : spr_mouse_fast_l1;
    if (mouse_type[i] == 2)
        return fr ? spr_mouse_arm_l2 : spr_mouse_arm_l1;
    if (mouse_type[i] == 3)
        return fr ? spr_mouse_jump_l2 : spr_mouse_jump_l1;
    return fr ? spr_mouse_l2 : spr_mouse_l1;
}

static void draw_entities(void)
{
    int i, y;
    for (i = 0; i < MAXM; i++) {
        if (!mouse_on[i])
            continue;
        y = mouse_y(i);
        if (y < 14 || y > 184)
            continue;
        save_under(SLOT_MOUSE + i, mouse_x[i], y, 8);
        blit_sprite(mouse_x[i], y, 3, 8, mouse_sprite(i), 0);
    }
    if (coin_on) {
        y = slab_y(coin_floor) - 8 + coin_prog;
        if (y >= 14 && y <= 184) {
            save_under(SLOT_COIN, coin_x, y, 8);
            blit_sprite(coin_x, y, 3, 8, spr_coin, 0);
        }
    }
    if (invuln_timer == 0 || ((game_frame >> 2) & 1)) {
        const unsigned char *spr;
        y = alice_y();
        if (power_timer > 0 && ((game_frame >> 2) & 1))
            spr = spr_alice_pow;
        else if (alice_face < 0)
            spr = alice_moving && ((game_frame >> 3) & 1)
                ? spr_alice2_l : spr_alice1_l;
        else
            spr = alice_moving && ((game_frame >> 3) & 1)
                ? spr_alice2 : spr_alice1;
        save_under(SLOT_ALICE, alice_x, y, 8);
        blit_sprite(alice_x, y, 3, 8, spr, 0);
    }
    for (i = 0; i < MAXPART; i++)
        if (part_life[i])
            plot(part_x[i], part_y[i], part_col[i]);
}

static void draw_banner(const char *l1, const char *l2)
{
    rect_fast(10, 66, 108, 44, COL_GREEN);
    rect_fast(12, 68, 104, 40, COL_BLUE);
    draw_text_c(76, l1, COL_YELLOW, 2);
    draw_text_c(96, l2, COL_GREEN, 1);
}

/* ---------------- montagem da torre ------------------------------ */
static int x_free_on_floor(int f, int x)
{
    if (in_gap(gap1_x[f], x + 6) || in_gap(gap2_x[f], x + 6))
        return 0;
    if (obst_x[f] < 200 && overlap12(x, obst_x[f]))
        return 0;
    return 1;
}
static int pick_x(int f)
{
    int tries, x;
    for (tries = 0; tries < 12; tries++) {
        x = 8 + 4 * rnd(27);
        if (x_free_on_floor(f, x))
            return x;
    }
    return 8;
}

static void setup_stage(void)
{
    int f, i;
    const struct stage_def *d = sdef();
    tower_height = d->height;
    rng_state = (unsigned int)(12345 + stage * 777 + cycle_num * 3131);
    for (f = 0; f <= tower_height; f++) {
        gap1_x[f] = (unsigned char)(16 + 4 * rnd(20));
        gap2_x[f] = 255;
        if ((stage - 1) % 5 >= 1 && rnd(100) < 35)
            gap2_x[f] = (unsigned char)(16 + 4 * rnd(20));
        broken_x[f] = 255;
        door_on[f] = 0;
        slab_hard[f] = 0;
        obst_x[f] = 255;
        item_type[f] = 0;
        item_x[f] = 8;
        if (f > 2 && f < tower_height && rnd(100) < 18 + ((stage - 1) % 5) * 5)
            obst_x[f] = (unsigned char)(8 + 4 * rnd(27));
        if (f > 1 && f < tower_height) {
            int roll = rnd(100);
            if (roll < 13)
                item_type[f] = 1;          /* tesouro */
            else if (roll < 19 && f > 5)
                item_type[f] = 3;          /* oxigenio */
        }
        if (d->hard && f >= 7 && (f % 7) == 3 && f < tower_height)
            slab_hard[f] = 1;
        if (d->doors && f >= 9 && (f % 9) == 4 && f < tower_height) {
            door_on[f] = 1;
            slab_hard[f] = 0;
            gap2_x[f] = 255;
            item_type[f - 3] = 2;          /* chave abaixo da porta */
        }
    }
    gap1_x[0] = 255; gap2_x[0] = 255;
    gap1_x[1] = 56; gap2_x[1] = 255;      /* primeiro vao: centro */
    obst_x[0] = 255; obst_x[1] = 255; obst_x[2] = 255;
    item_type[0] = 0; item_type[1] = 0;
    item_type[tower_height / 2] = 4;       /* vida extra no meio */
    for (f = 0; f <= tower_height; f++)
        if (item_type[f])
            item_x[f] = (unsigned char)pick_x(f);
    alice_x = 58; alice_floor = 0; alice_climb = 0; alice_face = 1;
    cam_floor = 0;
    oxygen_max = (tower_height * 4 + 70 - difficulty * 15) * 30;
    oxygen = oxygen_max;
    power_timer = 0; chain_count = 0; invuln_timer = 60;
    coin_on = 0; coin_timer = 420; coin_prog = 0; coin_landed = 0;
    spawn_timer = 100;
    for (i = 0; i < MAXM; i++)
        mouse_on[i] = 0;
    mice_on = 0;
    for (i = 0; i < NSAVE; i++)
        save_on[i] = 0;
    game_state = ST_PREPARE;
    state_timer = 70;
    draw_scene();
    draw_banner(sdef()->name, "SUBA ATE O FOGUETE!");
}

/* ---------------- ratos ------------------------------------------ */
static void spawn_mouse(void)
{
    int i, roll;
    for (i = 0; i < MAXM; i++)
        if (!mouse_on[i])
            break;
    if (i >= MAXM)
        return;
    mouse_on[i] = 1;
    mouse_floor[i] = (unsigned char)
        (cam_floor + 9 < tower_height ? cam_floor + 9 : tower_height);
    if (rnd(2)) {
        mouse_x[i] = 6; mouse_dir[i] = 1;
    } else {
        mouse_x[i] = 110; mouse_dir[i] = -1;
    }
    roll = rnd(100);
    mouse_type[i] = 0;
    if (roll < 20)
        mouse_type[i] = 1;                 /* veloz */
    else if (((stage - 1) % 5) >= 2 && roll < 35)
        mouse_type[i] = 2;                 /* blindado, 2 socos */
    else if (((stage - 1) % 5) >= 3 && roll < 50)
        mouse_type[i] = 3;                 /* saltador de vao */
    mouse_hp[i] = mouse_type[i] == 2 ? 2 : 1;
    mouse_fall[i] = 0;
    mouse_acc[i] = 0;
    mouse_cool[i] = 0;
    mouse_jump_used[i] = 0;
}

static void turn_mouse(int i)
{
    if (mouse_cool[i] > 0)
        return;
    mouse_dir[i] = (signed char)-mouse_dir[i];
    mouse_cool[i] = 18;
}

static void update_mice(void)
{
    int i, j, cap, count = 0;
    cap = sdef()->mice_cap + difficulty * 2 + cycle_num;
    if (cap > MAXM)
        cap = MAXM;
    for (i = 0; i < MAXM; i++)
        if (mouse_on[i])
            count++;
    mice_on = count;
    if (spawn_timer > 0)
        spawn_timer--;
    else if (count < cap) {
        spawn_mouse();
        spawn_timer = sdef()->spawn_gap - difficulty * 25;
        if (spawn_timer < 35)
            spawn_timer = 35;
    }
    for (i = 0; i < MAXM; i++) {
        int cx, speed;
        if (!mouse_on[i])
            continue;
        if (mouse_cool[i] > 0)
            mouse_cool[i]--;
        if (mouse_floor[i] < cam_floor - 1 ||
            mouse_floor[i] > cam_floor + 10) {
            mouse_on[i] = 0;
            continue;
        }
        if (mouse_fall[i] > 0) {
            mouse_fall[i] += 3;
            if (mouse_fall[i] >= 17) {
                mouse_fall[i] = 0;
                if (mouse_floor[i] > 0)
                    mouse_floor[i]--;
                mouse_jump_used[i] = 0;
                if (mouse_floor[i] < cam_floor - 1)
                    mouse_on[i] = 0;
            }
            continue;
        }
        cx = mouse_x[i] + 6;
        /* cai pelo vao do proprio piso, como no classico */
        if (mouse_floor[i] > 0 && !solid_at(mouse_floor[i], cx) &&
            mouse_cool[i] == 0) {
            if (mouse_type[i] == 3 && !mouse_jump_used[i] &&
                rnd(100) < 65) {
                mouse_jump_used[i] = 1;
                mouse_cool[i] = 22;        /* salta este vao */
            } else {
                mouse_fall[i] = 3;
                continue;
            }
        }
        speed = mouse_type[i] == 1 ? 3 : 2;
        if (difficulty == 2 && mouse_type[i] != 1)
            speed = 3;
        mouse_acc[i] += (signed char)speed;
        while (mouse_acc[i] >= 2) {
            mouse_acc[i] -= 2;
            mouse_x[i] = (unsigned char)(mouse_x[i] + mouse_dir[i]);
        }
        if (mouse_x[i] <= 4) {
            mouse_x[i] = 4;
            if (mouse_dir[i] < 0)
                turn_mouse(i);
        }
        if (mouse_x[i] >= 112) {
            mouse_x[i] = 112;
            if (mouse_dir[i] > 0)
                turn_mouse(i);
        }
        /* obstaculo e moeda pousada viram o rato */
        if (obst_x[mouse_floor[i]] < 200 &&
            overlap12(mouse_x[i], obst_x[mouse_floor[i]])) {
            mouse_x[i] = (unsigned char)
                (mouse_dir[i] > 0 ? obst_x[mouse_floor[i]] - 12
                                  : obst_x[mouse_floor[i]] + 12);
            turn_mouse(i);
        }
        if (coin_on && coin_landed &&
            coin_floor == mouse_floor[i] &&
            overlap12(mouse_x[i], coin_x))
            turn_mouse(i);
        /* encontro com outro rato: os dois viram */
        for (j = 0; j < MAXM; j++) {
            if (j == i || !mouse_on[j] || mouse_fall[j])
                continue;
            if (mouse_floor[j] == mouse_floor[i] &&
                overlap12(mouse_x[i], mouse_x[j]) &&
                mouse_dir[i] != mouse_dir[j]) {
                turn_mouse(i);
                turn_mouse(j);
            }
        }
    }
    count = 0;
    for (i = 0; i < MAXM; i++)
        if (mouse_on[i])
            count++;
    mice_on = count;
}

/* ---------------- moeda de poder que cai ------------------------- */
static void update_coin(void)
{
    if (!coin_on) {
        if (coin_timer > 0)
            coin_timer--;
        else {
            coin_on = 1;
            coin_x = 16 + 4 * rnd(24);
            coin_floor = cam_floor + 9 < tower_height
                ? cam_floor + 9 : tower_height;
            coin_prog = 0;
            coin_landed = 0;
            coin_wait = 0;
        }
        return;
    }
    if (coin_floor < cam_floor - 1) {
        coin_on = 0;
        coin_timer = 480;
        return;
    }
    if (coin_landed) {
        coin_wait++;
        if (coin_wait > 360) {
            coin_on = 0;
            coin_timer = 480;
        }
        return;
    }
    if (coin_floor > 0 && solid_at(coin_floor, coin_x + 6) &&
        coin_prog == 0) {
        coin_landed = 1;
        coin_wait = 0;
        return;
    }
    coin_prog += 3;
    if (coin_prog >= 17) {
        coin_prog = 0;
        if (coin_floor > 0)
            coin_floor--;
        if (coin_floor == 0) {
            coin_landed = 1;
            coin_wait = 0;
        }
    }
}

/* ---------------- Alice ------------------------------------------ */
static void start_climb(int center)
{
    alice_x = center - 6;
    alice_climb = 2;
    sfx_start(1);
}
static void try_climb(void)
{
    int above = alice_floor + 1, cx = alice_x + 6, gc;
    if (above > tower_height || alice_climb > 0)
        return;
    gc = climb_gap(above, cx);
    if (gc >= 0) {
        start_climb(gc);
        return;
    }
    if (gc == -2) {
        if (keys_held > 0) {
            keys_held--;
            door_on[above] = 0;
            draw_slab(above);
            add_score(50);
            sfx_start(7);
            start_climb(gap1_x[above] + 8);
        } else if (bump_cool == 0) {
            bump_cool = 20;
            sfx_start(4);
        }
        return;
    }
    if (power_timer > 0 && !slab_hard[above]) {
        int bx = cx - 8;
        if (bx < 8) bx = 8;
        if (bx > 104) bx = 104;
        broken_x[above] = (unsigned char)bx;
        draw_slab(above);
        spawn_particles(cx, slab_y(above), COL_YELLOW);
        sfx_start(4);
        start_climb(bx + 8);
        return;
    }
    if (bump_cool == 0) {
        bump_cool = 20;
        sfx_start(4);
    }
}

static void pickup_check(void)
{
    int f = alice_floor;
    if (!item_type[f] || !overlap12(alice_x, item_x[f]))
        return;
    if (item_type[f] == 1) {
        add_score(200);
        sfx_start(7);
    } else if (item_type[f] == 2) {
        keys_held++;
        add_score(50);
        sfx_start(7);
    } else if (item_type[f] == 3) {
        oxygen += 45 * 30;
        if (oxygen > oxygen_max)
            oxygen = oxygen_max;
        add_score(50);
        sfx_start(7);
    } else if (item_type[f] == 4) {
        lives++;
        sfx_start(6);
    }
    spawn_particles(alice_x + 6, alice_y() + 2, COL_YELLOW);
    item_type[f] = 0;
    rect_fast(item_x[f], slab_y(f) - 8, 12, 8, COL_BLUE);
}

static void die(int by_oxygen)
{
    lives--;
    death_by_oxygen = by_oxygen;
    game_state = ST_DEATH;
    state_timer = 50;
    sfx_start(2);
    draw_banner(by_oxygen ? "SEM OXIGENIO!" : "PEGARAM ALICE!",
                lives > 0 ? "ELA VOLTA JA" : "ULTIMA VIDA...");
}

static void stage_clear(void)
{
    int bonus = 1000 + (oxygen / 30) * 10;
    add_score(bonus);
    game_state = ST_CLEAR;
    state_timer = 100;
    sfx_start(5);
    draw_banner("TORRE VENCIDA!", "BONUS DE OXIGENIO");
}

static void update_alice(int input, int edge)
{
    int nx;
    alice_moving = 0;
    if (bump_cool > 0)
        bump_cool--;
    if (alice_climb > 0) {
        alice_climb += 2;
        if (alice_climb >= 17) {
            alice_climb = 0;
            alice_floor++;
            add_score(10);
            if (alice_floor >= tower_height) {
                stage_clear();
                return;
            }
            if (alice_floor - cam_floor >= 6) {
                int want = alice_floor - 5;
                int maxcam = tower_height - 9;
                if (maxcam < 0)
                    maxcam = 0;
                if (want > maxcam)
                    want = maxcam;
                if (want > cam_floor) {
                    cam_floor = want;
                    draw_scene();
                }
            }
            pickup_check();
        }
        return;
    }
    if (input & MOVE_LEFT) {
        alice_face = -1;
        alice_moving = 1;
        nx = alice_x - 2;
        if (nx < 4) nx = 4;
        if (obst_x[alice_floor] < 200 &&
            overlap12(nx, obst_x[alice_floor]) &&
            alice_x >= obst_x[alice_floor] + 10)
            nx = obst_x[alice_floor] + 12;
        alice_x = nx;
    }
    if (input & MOVE_RIGHT) {
        alice_face = 1;
        alice_moving = 1;
        nx = alice_x + 2;
        if (nx > 112) nx = 112;
        if (obst_x[alice_floor] < 200 &&
            overlap12(nx, obst_x[alice_floor]) &&
            alice_x <= obst_x[alice_floor] - 10)
            nx = obst_x[alice_floor] - 12;
        alice_x = nx;
    }
    /* subir: cima ou fogo; nao ha descer, como no classico.
     * Com poder, segurar cima atravessa tetos em sequencia. */
    if ((edge & (MOVE_UP | MOVE_FIRE)) ||
        (power_timer > 0 && (input & (MOVE_UP | MOVE_FIRE))))
        try_climb();
    pickup_check();
}

static void collisions(void)
{
    int i, ay = alice_y();
    if (coin_on && overlap12(alice_x, coin_x)) {
        int cy = slab_y(coin_floor) - 8 + coin_prog;
        int dy = ay - cy;
        if (dy < 0)
            dy = -dy;
        if (dy < 8) {
            coin_on = 0;
            coin_timer = 540;
            power_timer += 8 * 30;
            if (power_timer > 20 * 30)
                power_timer = 20 * 30;
            add_score(100);
            sfx_start(3);
            spawn_particles(alice_x + 6, ay, COL_YELLOW);
        }
    }
    for (i = 0; i < MAXM; i++) {
        int dy;
        if (!mouse_on[i] || !overlap12(alice_x, mouse_x[i]))
            continue;
        dy = ay - mouse_y(i);
        if (dy < 0)
            dy = -dy;
        if (dy >= 7)
            continue;
        if (power_timer > 0) {
            if (mouse_hp[i] > 1) {
                mouse_hp[i]--;
                mouse_dir[i] = (signed char)-mouse_dir[i];
                mouse_cool[i] = 25;
                mouse_x[i] = (unsigned char)
                    (mouse_x[i] + mouse_dir[i] * 8);
                if (mouse_x[i] < 4) mouse_x[i] = 4;
                if (mouse_x[i] > 112) mouse_x[i] = 112;
                add_score(50);
                sfx_start(4);
            } else {
                mouse_on[i] = 0;
                kills++;
                chain_count++;
                if (chain_count > 8)
                    chain_count = 8;
                add_score(100 * chain_count);
                sfx_start(2);
                spawn_particles(mouse_x[i] + 6, mouse_y(i),
                                COL_RED);
            }
        } else if (invuln_timer == 0) {
            die(0);
            return;
        }
    }
}

static void update_play(int input, int edge)
{
    if (game_state == ST_PREPARE) {
        if (--state_timer <= 0) {
            game_state = ST_PLAY;
            draw_scene();
        }
        return;
    }
    if (game_state == ST_DEATH) {
        if (--state_timer <= 0) {
            int i;
            if (lives <= 0) {
                game_state = ST_OVER;
                state_timer = 10;
                return;
            }
            for (i = 0; i < MAXM; i++)
                mouse_on[i] = 0;
            mice_on = 0;
            alice_climb = 0;
            if (death_by_oxygen || oxygen < oxygen_max / 2)
                oxygen = oxygen_max / 2;
            invuln_timer = 100;
            spawn_timer = 80;
            {
                int want = alice_floor - 5;
                int maxcam = tower_height - 9;
                if (want < 0) want = 0;
                if (maxcam < 0) maxcam = 0;
                if (want > maxcam) want = maxcam;
                cam_floor = want;
            }
            game_state = ST_PLAY;
            draw_scene();
        }
        return;
    }
    if (game_state == ST_CLEAR) {
        if (--state_timer <= 0) {
            stage++;
            cycle_num = (stage - 1) / 5;
            setup_stage();
        }
        return;
    }
    if (game_state != ST_PLAY)
        return;
    if (invuln_timer > 0)
        invuln_timer--;
    if (power_timer > 0) {
        power_timer--;
        if (power_timer == 0)
            chain_count = 0;
    }
    oxygen--;
    if (oxygen <= 0) {
        oxygen = 0;
        die(1);
        return;
    }
    update_alice(input, edge);
    if (game_state != ST_PLAY)
        return;
    update_mice();
    update_coin();
    update_particles();
    collisions();
}

/* ---------------- telas ------------------------------------------ */
static void draw_difficulty(void)
{
    static const char *names[3] = { "FACIL", "NORMAL", "DIFICIL" };
    rect_fast(24, 124, 80, 16, COL_BLUE);
    draw_text_c(124, "O P DIFICULDADE:", COL_GREEN, 1);
    draw_text_c(133, names[difficulty], COL_YELLOW, 1);
}

static void title_screen(void)
{
    int input, prev = 0xFFFF, i;
    score = 0; lives = 5; stage = 1; cycle_num = 0;
    keys_held = 0; kills = 0; next_extra = 10000;
    mirror_score();
    setup_stage();
    rect_fast(6, 30, 116, 146, COL_GREEN);
    rect_fast(8, 32, 112, 142, COL_BLUE);
    draw_text_c(36, "SPACE", COL_RED, 3);
    draw_text_c(34, "SPACE", COL_YELLOW, 3);
    draw_text_c(54, "MOUSE", COL_RED, 3);
    draw_text_c(52, "MOUSE", COL_YELLOW, 3);
    draw_text_c(74, "PL48 - SUBA A TORRE", COL_GREEN, 1);
    draw_text_c(82, "ANTES DO O2 ACABAR", COL_GREEN, 1);
    blit_sprite(28, 94, 3, 8, spr_alice1, 0);
    blit_sprite(56, 94, 3, 8, spr_coin, 0);
    blit_sprite(84, 94, 3, 8, spr_mouse_l1, 0);
    draw_text_c(106, "MOEDA: SOCO E QUEBRA TETO", COL_YELLOW, 1);
    draw_text_c(115, "RATOS CAEM PELOS VAOS", COL_GREEN, 1);
    draw_difficulty();
    draw_text_c(146, "MARCELO COELHO SILVA", COL_YELLOW, 1);
    music_on = 1;
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) {
            if (input_fire_joy && !input_fire_key)
                control_joystick_mode = 1;
            else
                control_joystick_mode = 0;
            score = 0; lives = 5; stage = 1; cycle_num = 0;
            keys_held = 0; kills = 0; next_extra = 10000;
            mirror_score();
            setup_stage();
            return;
        }
        if ((input & MOVE_LEFT) && !(prev & MOVE_LEFT)) {
            difficulty = difficulty > 0 ? difficulty - 1 : 2;
            draw_difficulty();
        }
        if ((input & MOVE_RIGHT) && !(prev & MOVE_RIGHT)) {
            difficulty = difficulty < 2 ? difficulty + 1 : 0;
            draw_difficulty();
        }
        prev = input;
        frame_wait();
        game_frame++; game_frame_fwd = game_frame;
        music_tick();
        if ((game_frame & 15) == 0) {
            rect_fast(8, 160, 112, 7, COL_BLUE);
            if ((game_frame >> 4) & 1)
                draw_text_c(160, "M TECLADO - FOGO JOYSTICK",
                            COL_YELLOW, 1);
        }
        i = 0; (void)i;
    }
}

static void play_game(void)
{
    int input, prev, edge, dt, step;
    unsigned int last_tick;
    prev = read_input();
    last_tick = ticks;
    for (;;) {
        input = read_input();
        edge = input & ~prev;
        prev = input;
        dt = (int)((ticks - last_tick) / 12);
        last_tick = ticks;
        if (dt < 1)
            dt = 1;
        if (dt > 3)
            dt = 3;
        erase_entities();
        for (step = 0; step < dt; step++) {
            update_play(input, step == 0 ? edge : 0);
            game_frame++;
            game_frame_fwd = game_frame;
            if (game_state == ST_OVER)
                break;
        }
        if (game_state == ST_PLAY)
            draw_entities();
        draw_hud(0);
        sfx_tick(dt);
        music_tick();
        if (game_state == ST_OVER)
            return;
        frame_wait();
    }
}

static void game_over_screen(void)
{
    int input, prev = 0xFFFF;
    rect_fast(10, 52, 108, 84, COL_GREEN);
    rect_fast(12, 54, 104, 80, COL_BLUE);
    draw_text_c(62, "FIM DE JOGO", COL_RED, 2);
    draw_text_c(60, "FIM DE JOGO", COL_YELLOW, 2);
    draw_text(30, 84, "PONTOS", COL_GREEN, 1);
    draw_num(62, 84, score, 5, COL_YELLOW);
    draw_text(30, 94, "TORRE", COL_GREEN, 1);
    draw_num(62, 94, (unsigned int)stage, 2, COL_YELLOW);
    draw_text(30, 104, "RATOS", COL_GREEN, 1);
    draw_num(62, 104, (unsigned int)kills, 3, COL_YELLOW);
    draw_text(30, 114, "RECORDE", COL_GREEN, 1);
    draw_num(62, 114, hi_score, 5, COL_YELLOW);
    if (score >= hi_score && score > 0)
        draw_text_c(124, "NOVO RECORDE!", COL_RED, 1);
    for (;;) {
        input = read_input();
        if ((input & MOVE_FIRE) && !(prev & MOVE_FIRE))
            return;
        prev = input;
        frame_wait();
        game_frame++; game_frame_fwd = game_frame;
        if ((game_frame & 15) == 0) {
            rect_fast(24, 168, 80, 7, COL_BLUE);
            if ((game_frame >> 4) & 1)
                draw_text_c(168, "FOGO VOLTA", COL_GREEN, 1);
        }
    }
}

/* ---------------- modo de jogo e partida ------------------------ */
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
    difficulty = 1;
    game_frame = 0; game_frame_fwd = 0;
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
        sound_off();
        game_over_screen();
    }
    return 0;
}
