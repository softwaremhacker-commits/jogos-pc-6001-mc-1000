/*
 * SHUT THE BOX MC-1000 - conversao homebrew para o CCE MC-1000
 * ------------------------------------------------------------
 * Sequencia 09 do conjunto "Jogos PC 6001 - MC 1000".
 * Recriacao ORIGINAL, escrita do zero em C (z88dk, alvo
 * +mc1000), das regras classicas do jogo de dados Shut the
 * Box (referencia: AX-4, ASCII, 1982, PC-6001 Mode 1):
 * rolar dois dados e fechar pecas numeradas de 1 a 9 cuja
 * soma iguale o total dos dados; repetir ate nao haver
 * combinacao possivel. Com a soma aberta baixa (6 ou menos)
 * rola-se um dado so. Os pontos da rodada sao a soma das
 * pecas que ficaram abertas (menor e melhor); fechar todas
 * e "shut the box", zero ponto. Partida de 5 rodadas, total
 * acumulado e melhor total da sessao. Nenhum codigo, grafico
 * ou som do original foi copiado; desenhos e sons sao
 * originais, feitos para o hardware do MC-1000.
 * Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.
 *
 * Motor reaproveitado dos portes anteriores (Freeway/H.E.R.O./
 * Missile Command MC-1000, provados no MAME4droid):
 *  - Modo de jogo: fita principal -subtype=gaming (TLOAD,
 *    origem 0x0100, entrada 0x0200), pagina de variaveis
 *    0x0100-0x01FF reinicializada, placar espelhado em
 *    MC_SCOREA (total da partida) e MC_SCOREB (melhor total),
 *    IRQ da ROM NAO encadeada; IRQ propria de 368 Hz (ticks).
 *  - AY-3-8910 direto, reg7 reescrito a cada varredura.
 *  - Joystick 1 em paralelo a linha Y1 (sobe=I, desce=Q,
 *    esquerda=Y, direita=1, fogo=9). Quem comeca escolhe:
 *    fogo = joystick; M/espaco = teclado.
 *  - Desenho incremental: so a peca/cursor/dado/HUD que muda
 *    e redesenhado; nada de apagar a tela por quadro.
 *
 * VIDEO: RG6/HGR 256x192, 2 cores (branco sobre preto),
 * VRAM em 0x8000, porta 0x80 = 0x9E (GM=111, CSS=1), como no
 * Missile Command. Escolha deliberada: o original rodava em
 * SCREEN 4 do PC-6001 (256x192 monocromatico, cor de
 * artefato nao crucial), entao o RG6 e a homenagem fiel -
 * mesma resolucao, pecas e dados legiveis em branco/preto.
 * O CG6 (128x192, 4 cores) daria cor mas cortaria a largura
 * das 9 pecas pela metade; sem duvida real, vai so o RG6.
 *
 * Controles: O/P ou esquerda/direita movem o cursor;
 * M ou fogo marca/desmarca a peca; ESPACO (teclado) ou cima
 * (joystick) rola os dados e confirma o fechamento;
 * A ou baixo limpa a selecao.
 */

#include <stdint.h>
#include <string.h>
#include <arch/z80.h>

#define MOVE_RIGHT 1
#define MOVE_LEFT  2
#define MOVE_DOWN  4
#define MOVE_UP    8
#define MOVE_FIRE  16
#define MOVE_CONFIRM 32

#define SCR_W   256
#define SCR_H   192

#define PHASE_ROLL_WAIT 0
#define PHASE_ROLLING   1
#define PHASE_SELECT    2
#define PHASE_ROUND_END 3
#define PHASE_MATCH_END 4
#define ROUNDS 5

static void plot(int x, int y, unsigned char c);

/* plot em assembly no formato RG6 (1 bit/pixel, 32 bytes/linha) */
#asm
_plot:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; cor (0/1)
    ld (plot_c),a
    ld l,(ix+6)         ; y
    ld h,(ix+7)
    ld (plot_y),hl
    ld l,(ix+8)         ; x
    ld h,(ix+9)
    ld (plot_x),hl
    pop ix
    ld a,h
    or a
    ret nz              ; x fora de 0..255 (inclui negativos)
    ld hl,(plot_y)
    ld a,h
    or a
    ret nz
    ld a,l
    cp 192
    ret nc
    ; p = $8000 + y*32 + x/8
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
    srl a
    ld e,a
    ld d,0
    add hl,de
    ; mascara = $80 >> (x&7)
    ld a,(plot_x)
    and 7
    ld b,a
    ld a,$80
    inc b
plot_sh:
    dec b
    jr z,plot_msk
    srl a
    jr plot_sh
plot_msk:
    ld b,a
    ld a,(plot_c)
    or a
    jr z,plot_off
    ld a,b
    or (hl)
    ld (hl),a
    ret
plot_off:
    ld a,b
    cpl
    and (hl)
    ld (hl),a
    ret
plot_x: dw 0
plot_y: dw 0
plot_c: db 0
#endasm

static int iabs(int v) { return v < 0 ? -v : v; }

static void hline(int x, int y, int w, unsigned char c);
#asm
_hline:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; cor
    or a
    ld a,0
    jr z,hl_fill
    ld a,$FF
hl_fill:
    ld (hl_pat),a
    ld l,(ix+6)         ; w
    ld h,(ix+7)
    ld (hl_w),hl
    ld a,(ix+8)         ; y
    ld (hl_y),a
    ld a,(ix+9)
    or a
    jp nz,hl_ret        ; y fora de 0..255
    ld a,(hl_y)
    cp 192
    jp nc,hl_ret
    ld l,(ix+10)        ; x
    ld h,(ix+11)
    ld (hl_x),hl
    pop ix
    ; recorte a esquerda
    ld hl,(hl_x)
    bit 7,h
    jr z,hl_xok
    ld de,(hl_w)
    add hl,de
    bit 7,h
    ret nz
    ld a,h
    or l
    ret z
    ld (hl_w),hl
    ld hl,0
    ld (hl_x),hl
hl_xok:
    ld a,(hl_x+1)
    or a
    ret nz              ; x >= 256
    ld hl,(hl_w)
    bit 7,h
    ret nz              ; w negativo
    ld a,h
    or l
    ret z               ; w = 0
    ; recorte a direita: x+w <= 256
    ld de,(hl_x)
    add hl,de
    ld a,h
    or a
    jr z,hl_wok
    ld a,0              ; 256-x (x>0 aqui se estourou)
    ld hl,(hl_x)
    ld a,l
    neg
    ld l,a
    ld h,0
    ld (hl_w),hl
hl_wok:
    ; x2 = x+w-1, b1 = x/8, b2 = x2/8, n = b2-b1
    ld hl,(hl_x)
    ld de,(hl_w)
    add hl,de
    dec hl
    ld a,l
    srl a
    srl a
    srl a
    ld (hl_b2),a
    ld a,(hl_x)
    srl a
    srl a
    srl a
    ld (hl_b1),a
    ld b,a
    ld a,(hl_b2)
    sub b
    ld (hl_n),a
    ; mascaras das bordas
    ld a,(hl_x)
    and 7
    ld e,a
    ld d,0
    ld hl,hl_m1tab
    add hl,de
    ld a,(hl)
    ld (hl_m1),a
    ld hl,(hl_x)
    ld de,(hl_w)
    add hl,de
    dec hl
    ld a,l
    and 7
    ld e,a
    ld d,0
    ld hl,hl_m2tab
    add hl,de
    ld a,(hl)
    ld (hl_m2),a
    ; p = $8000 + y*32 + b1
    ld a,(hl_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(hl_b1)
    ld e,a
    ld d,0
    add hl,de
    ld a,(hl_n)
    or a
    jr z,hl_single
    ; primeiro byte
    ld a,(hl_m1)
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(hl_pat)
    and b
    or c
    ld (hl),a
    inc hl
    ld a,(hl_n)
    dec a
    jr z,hl_last
    ld b,a
    ld a,(hl_pat)
hl_mid:
    ld (hl),a
    inc hl
    djnz hl_mid
hl_last:
    ld a,(hl_m2)
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(hl_pat)
    and b
    or c
    ld (hl),a
    ret
hl_single:
    ld a,(hl_m1)
    ld b,a
    ld a,(hl_m2)
    and b
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(hl_pat)
    and b
    or c
    ld (hl),a
    ret
hl_ret:
    pop ix
    ret
hl_m1tab: db $FF,$7F,$3F,$1F,$0F,$07,$03,$01
hl_m2tab: db $80,$C0,$E0,$F0,$F8,$FC,$FE,$FF
hl_x: dw 0
hl_w: dw 0
hl_y: db 0
hl_pat: db 0
hl_b1: db 0
hl_b2: db 0
hl_n: db 0
hl_m1: db 0
hl_m2: db 0
#endasm

/* retangulo cheio em assembly (1 bit/pixel, com recorte),
 * no espirito do rect_fast do Freeway/HERO */
static void rect_fill(int x, int y, int w, int h, unsigned char c);
#asm
_rect_fill:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)         ; cor
    or a
    ld a,0
    jr z,rf_fill
    ld a,$FF
rf_fill:
    ld (rf_pat),a
    ld a,(ix+6)         ; h
    ld (rf_h),a
    ld a,(ix+7)
    or a
    jp nz,rf_ret
    ld a,(rf_h)
    or a
    jp z,rf_ret
    ld l,(ix+8)         ; w
    ld h,(ix+9)
    ld (rf_w),hl
    ld a,(ix+10)        ; y
    ld (rf_y),a
    ld a,(ix+11)
    or a
    jp nz,rf_ret
    ld a,(rf_y)
    cp 192
    jp nc,rf_ret
    ld l,(ix+12)        ; x
    ld h,(ix+13)
    ld (rf_x),hl
    pop ix
    ; recorte vertical: y+h <= 192
    ld a,(rf_y)
    ld b,a
    ld a,(rf_h)
    add a,b
    jr nc,rf_hok
    ld a,192
    sub b
    ld (rf_h),a
rf_hok:
    ld a,b
    ld c,a
    ld a,(rf_h)
    add a,c
    cp 193
    jr c,rf_hok2
    ld a,192
    sub c
    ld (rf_h),a
rf_hok2:
    ; recorte a esquerda
    ld hl,(rf_x)
    bit 7,h
    jr z,rf_xok
    ld de,(rf_w)
    add hl,de
    bit 7,h
    ret nz
    ld a,h
    or l
    ret z
    ld (rf_w),hl
    ld hl,0
    ld (rf_x),hl
rf_xok:
    ld a,(rf_x+1)
    or a
    ret nz
    ld hl,(rf_w)
    bit 7,h
    ret nz
    ld a,h
    or l
    ret z
    ld de,(rf_x)
    add hl,de
    ld a,h
    or a
    jr z,rf_wok
    ld hl,(rf_x)
    ld a,l
    neg
    ld l,a
    ld h,0
    ld (rf_w),hl
rf_wok:
    ld hl,(rf_x)
    ld de,(rf_w)
    add hl,de
    dec hl
    ld a,l
    srl a
    srl a
    srl a
    ld (rf_b2),a
    ld a,(rf_x)
    srl a
    srl a
    srl a
    ld (rf_b1),a
    ld b,a
    ld a,(rf_b2)
    sub b
    ld (rf_n),a
    ld a,(rf_x)
    and 7
    ld e,a
    ld d,0
    ld hl,rf_m1tab
    add hl,de
    ld a,(hl)
    ld (rf_m1),a
    ld hl,(rf_x)
    ld de,(rf_w)
    add hl,de
    dec hl
    ld a,l
    and 7
    ld e,a
    ld d,0
    ld hl,rf_m2tab
    add hl,de
    ld a,(hl)
    ld (rf_m2),a
    ; p = $8000 + y*32 + b1
    ld a,(rf_y)
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,$8000
    add hl,de
    ld a,(rf_b1)
    ld e,a
    ld d,0
    add hl,de
    ld (rf_p),hl
    ld a,(rf_h)
    ld (rf_rows),a
rf_row:
    ld hl,(rf_p)
    ld a,(rf_n)
    or a
    jr z,rf_single
    ld a,(rf_m1)
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(rf_pat)
    and b
    or c
    ld (hl),a
    inc hl
    ld a,(rf_n)
    dec a
    jr z,rf_last
    ld b,a
    ld a,(rf_pat)
rf_mid:
    ld (hl),a
    inc hl
    djnz rf_mid
rf_last:
    ld a,(rf_m2)
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(rf_pat)
    and b
    or c
    ld (hl),a
    jr rf_next
rf_single:
    ld a,(rf_m1)
    ld b,a
    ld a,(rf_m2)
    and b
    ld b,a
    cpl
    and (hl)
    ld c,a
    ld a,(rf_pat)
    and b
    or c
    ld (hl),a
rf_next:
    ld hl,(rf_p)
    ld de,32
    add hl,de
    ld (rf_p),hl
    ld a,(rf_rows)
    dec a
    ld (rf_rows),a
    jr nz,rf_row
    ret
rf_ret:
    pop ix
    ret
rf_m1tab: db $FF,$7F,$3F,$1F,$0F,$07,$03,$01
rf_m2tab: db $80,$C0,$E0,$F0,$F8,$FC,$FE,$FF
rf_x: dw 0
rf_w: dw 0
rf_p: dw 0
rf_y: db 0
rf_h: db 0
rf_pat: db 0
rf_b1: db 0
rf_b2: db 0
rf_n: db 0
rf_m1: db 0
rf_m2: db 0
rf_rows: db 0
#endasm


static void clear_screen(void)
{
    memset((void *)0x8000, 0, 6144);
}

/* linha de Bresenham (rastros e trajetorias) */
static void draw_line(int x0, int y0, int x1, int y1, unsigned char c)
{
    int dx = iabs(x1 - x0), dy = -iabs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy, e2;
    for (;;) {
        plot(x0, y0, c);
        if (x0 == x1 && y0 == y1)
            break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* disco cheio (explosao): meia-largura por linha de tabela,
 * uma hline em assembly por linha */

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
    {'J', {1,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'L', {4,4,4,4,7}},
    {'M', {5,7,5,5,5}}, {'N', {5,6,7,3,5}}, {'O', {2,5,5,5,2}},
    {'P', {6,5,6,4,4}}, {'Q', {2,5,5,6,3}}, {'R', {6,5,6,5,5}},
    {'S', {3,4,2,1,6}}, {'T', {7,2,2,2,2}}, {'U', {5,5,5,5,7}},
    {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}},
    {'Y', {5,5,2,2,2}}, {'Z', {7,1,2,4,7}},
    {'+', {0,2,7,2,0}}, {'-', {0,0,7,0,0}}, {'.', {0,0,0,0,2}},
    {'!', {2,2,2,0,2}}, {':', {0,2,0,2,0}}, {'/', {1,1,2,4,4}},
    {0, {0,0,0,0,0}}
};

static void draw_text(int x, int y, const char *s, unsigned char c,
                      int scale)
{
    int r, col, start;
    const struct glyph *g;
    for (; *s; s++) {
        g = font;
        while (g->ch && g->ch != *s) g++;
        for (r = 0; r < 5; r++) {
            if (scale == 1) {
                for (col = 0; col < 3; col++)
                    if (g->rows[r] & (4 >> col))
                        plot(x + col, y + r, c);
            } else {
                col = 0;
                while (col < 3) {
                    if (g->rows[r] & (4 >> col)) {
                        start = col;
                        while (col < 3 && (g->rows[r] & (4 >> col)))
                            col++;
                        rect_fill(x + start * scale, y + r * scale,
                                  (col - start) * scale, scale, c);
                    } else {
                        col++;
                    }
                }
            }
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
    draw_text((SCR_W - text_w(s, scale)) / 2, y, s, c, scale);
}

static void draw_num(int x, int y, long value, int digits,
                     unsigned char c)
{
    char buf[8];
    int i;
    if (value < 0) value = 0;
    if (value <= 65535L) {
        unsigned int v = (unsigned int)value;
        for (i = digits - 1; i >= 0; i--) {
            buf[i] = (char)('0' + v % 10);
            v /= 10;
        }
    } else {
        for (i = digits - 1; i >= 0; i--) {
            buf[i] = (char)('0' + (int)(value % 10));
            value /= 10;
        }
    }
    buf[digits] = 0;
    draw_text(x, y, buf, c, 1);
}

struct txt { unsigned char y, c, scale; const char *s; };
static void draw_texts_c(const struct txt *t, int n)
{
    for (; n > 0; n--, t++)
        draw_text_c(t->y, t->s, t->c, t->scale);
}

/* ---------------- som (AY-3-8910) ----------------
 * Canal A: efeitos. Ruido no canal C: explosoes. Mixer 0x5C:
 * IOA saida (bit6=1), IOB entrada (bit7=0), tons A/B ligados,
 * tom C desligado, ruido so no C. A varredura da matriz
 * reescreve este mesmo valor no reg7, entao som e entrada nao

/* ---------------- som (AY-3-8910) ----------------
 * Mixer 0x5C: IOA saida, IOB entrada, tons A/B ligados,
 * ruido so no C. A varredura reescreve o mesmo reg7. */
#define AY_MIXER 0x5C
static int sfx_frames;
static int sfx_kind; /* 1 clique 2 fecha 3 invalido 4 shut 5 dado 6 fim rodada */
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
    ay_tone(1, 0, 0);
    ay_noise(16, 0);
    sfx_frames = 0;
}

static void sfx_start(int kind)
{
    sfx_kind = kind;
    if (kind == 2) sfx_frames = 16;
    else if (kind == 3) sfx_frames = 18;
    else if (kind == 4) sfx_frames = 48;
    else if (kind == 6) sfx_frames = 30;
    else sfx_frames = 5;
}

static void sfx_tick(int dt)
{
    if (sfx_frames <= 0)
        return;
    sfx_frames -= dt;
    if (sfx_frames <= 0) {
        ay_tone(0, 0, 0);
        ay_noise(8, 0);
    } else if (sfx_kind == 1) {
        ay_tone(0, 500, 8);
    } else if (sfx_kind == 2) {
        static const int notes_close[4] = { 255, 191, 152, 127 };
        ay_tone(0, notes_close[(16 - sfx_frames) / 4], 11);
    } else if (sfx_kind == 3) {
        ay_tone(0, 700, 10);
    } else if (sfx_kind == 4) {
        static const int notes_shut[6] = { 255, 191, 152, 127, 95, 76 };
        ay_tone(0, notes_shut[(48 - sfx_frames) / 8], 11);
    } else if (sfx_kind == 5) {
        ay_noise(6, 9);
    } else {
        ay_tone(0, 300 + (30 - sfx_frames) * 8, 9);
    }
}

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
static int input_confirm_key;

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
            {0xEF, 0x08, MOVE_CONFIRM} /* espaco */
        };
        int i;
        input_fire_key = 0;
        input_confirm_key = 0;
        for (i = 0; i < 4; i++)
            if (scan_line(keys[i][0]) & keys[i][1]) {
                input |= keys[i][2];
                if (keys[i][2] == MOVE_FIRE)
                    input_fire_key = 1;
                if (keys[i][2] == MOVE_CONFIRM)
                    input_confirm_key = 1;
            }
    }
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

/* ---------------- estado do jogo ----------------

/* ---------------- estado do jogo ---------------- */
int score;              /* total da partida (menor e melhor) */
int best_score;         /* melhor total da sessao */
int best_set;
int round_no;
int open_mask;          /* bit i = peca i+1 aberta */
int selected_mask;
int dice1, dice2, dice_total, one_die;
int phase, cursor, round_points, shut_count, rolls;
int force_dice_total;   /* gancho de teste (smoke): 0 = livre */
static int phase_timer, frame_no, msg_kind;
static unsigned int rng_state;

static unsigned int rnd(void)
{
    rng_state = rng_state * 25173U + 13849U;
    return (rng_state >> 8) & 0xFF;
}

static void mirror_score(void)
{
    *(volatile unsigned char *)0x0123 = (unsigned char)(score & 0xFF);
    *(volatile unsigned char *)0x0124 =
        (unsigned char)(best_score & 0xFF);
}

static int mask_sum(int mask)
{
    int i, s = 0;
    for (i = 0; i < 9; i++)
        if (mask & (1 << i))
            s += i + 1;
    return s;
}

/* existe subconjunto das pecas abertas somando total? */
static int possible(int total)
{
    int m, i, s;
    for (m = 1; m < 512; m++) {
        if (m & ~open_mask)
            continue;
        s = 0;
        for (i = 0; i < 9; i++)
            if (m & (1 << i))
                s += i + 1;
        if (s == total)
            return 1;
    }
    return 0;
}

/* ---------------- desenho incremental ---------------- */
#define TILE_X 8
#define TILE_Y 30
#define TILE_W 24
#define TILE_H 44
#define TILE_GAP 3

static void frame_rect(int x, int y, int w, int h, unsigned char c)
{
    hline(x, y, w, c);
    hline(x, y + h - 1, w, c);
    rect_fill(x, y, 1, h, c);
    rect_fill(x + w - 1, y, 1, h, c);
}

static void draw_tile(int i)
{
    int x = TILE_X + i * (TILE_W + TILE_GAP);
    char buf[2];
    buf[0] = (char)('1' + i);
    buf[1] = 0;
    rect_fill(x - 2, TILE_Y - 4, TILE_W + 4, TILE_H + 16, 0);
    if (!(open_mask & (1 << i))) {
        /* peca fechada/virada: contorno com X */
        frame_rect(x, TILE_Y, TILE_W, TILE_H, 1);
        draw_line(x + 3, TILE_Y + 4, x + TILE_W - 4,
                  TILE_Y + TILE_H - 5, 1);
        draw_line(x + TILE_W - 4, TILE_Y + 4, x + 3,
                  TILE_Y + TILE_H - 5, 1);
    } else if (selected_mask & (1 << i)) {
        /* selecionada: cheia, numero em preto */
        rect_fill(x, TILE_Y, TILE_W, TILE_H, 1);
        draw_text(x + 6, TILE_Y + 14, buf, 0, 3);
    } else {
        frame_rect(x, TILE_Y, TILE_W, TILE_H, 1);
        frame_rect(x + 2, TILE_Y + 2, TILE_W - 4, TILE_H - 4, 1);
        draw_text(x + 6, TILE_Y + 14, buf, 1, 3);
    }
    if (i == cursor) {
        /* cursor: moldura grossa por fora + seta embaixo */
        frame_rect(x - 2, TILE_Y - 4, TILE_W + 4, TILE_H + 8, 1);
        frame_rect(x - 1, TILE_Y - 3, TILE_W + 2, TILE_H + 6, 1);
        draw_line(x + 8, TILE_Y + TILE_H + 6, x + 12,
                  TILE_Y + TILE_H + 10, 1);
        draw_line(x + 16, TILE_Y + TILE_H + 6, x + 12,
                  TILE_Y + TILE_H + 10, 1);
    }
}

static void draw_tiles(void)
{
    int i;
    for (i = 0; i < 9; i++)
        draw_tile(i);
}

static void draw_hud(void)
{
    rect_fill(0, 0, 256, 16, 0);
    draw_text(8, 4, "RODADA", 1, 1);
    draw_num(36, 4, round_no, 1, 1);
    draw_text(42, 4, "/5", 1, 1);
    draw_text(84, 4, "PONTOS", 1, 1);
    draw_num(112, 4, score, 3, 1);
    draw_text(152, 4, "ABERTA", 1, 1);
    draw_num(180, 4, mask_sum(open_mask), 2, 1);
    if (best_set) {
        draw_text(204, 4, "MELHOR", 1, 1);
        draw_num(232, 4, best_score, 3, 1);
    }
    hline(0, 15, 256, 1);
}

static void draw_die(int x, int y, int face)
{
    static const unsigned char pips[7][9] = {
        {0,0,0, 0,0,0, 0,0,0},
        {0,0,0, 0,1,0, 0,0,0},
        {1,0,0, 0,0,0, 0,0,1},
        {1,0,0, 0,1,0, 0,0,1},
        {1,0,1, 0,0,0, 1,0,1},
        {1,0,1, 0,1,0, 1,0,1},
        {1,0,1, 1,0,1, 1,0,1}
    };
    int r, c;
    rect_fill(x, y, 38, 38, 0);
    if (face < 1 || face > 6)
        return;
    frame_rect(x, y, 38, 38, 1);
    frame_rect(x + 2, y + 2, 34, 34, 1);
    for (r = 0; r < 3; r++)
        for (c = 0; c < 3; c++)
            if (pips[face][r * 3 + c]) {
                int px = x + 9 + c * 10;
                int py = y + 9 + r * 10;
                rect_fill(px - 2, py - 2, 5, 5, 1);
            }
}

static void draw_dice_area(void)
{
    rect_fill(0, 92, 256, 52, 0);
    draw_die(52, 96, dice1);
    if (one_die) {
        draw_text(104, 112, "1 DADO", 1, 1);
    } else {
        draw_die(104, 96, dice2);
    }
    if (phase == PHASE_SELECT || phase == PHASE_ROUND_END) {
        draw_text(160, 100, "SOMA", 1, 1);
        draw_num(182, 100, dice_total, 2, 1);
        draw_text(160, 112, "MARCADO", 1, 1);
        draw_num(192, 112, mask_sum(selected_mask), 2, 1);
        draw_text(160, 124, "FALTA", 1, 1);
        draw_num(184, 124, dice_total - mask_sum(selected_mask), 2, 1);
    }
}

static void draw_marcado(void)
{
    rect_fill(188, 112, 24, 18, 0);
    draw_num(192, 112, mask_sum(selected_mask), 2, 1);
    draw_num(184, 124, dice_total - mask_sum(selected_mask), 2, 1);
}

static void draw_status(void)
{
    rect_fill(0, 148, 256, 18, 0);
    if (phase == PHASE_ROLL_WAIT) {
        if (control_joystick_mode)
            draw_text_c(152, "CIMA ROLA OS DADOS", 1, 1);
        else
            draw_text_c(152, "ESPACO ROLA OS DADOS", 1, 1);
    } else if (phase == PHASE_ROLLING) {
        draw_text_c(152, "ROLANDO...", 1, 1);
    } else if (phase == PHASE_SELECT) {
        if (msg_kind == 1)
            draw_text_c(152, "SOMA NAO FECHA! AJUSTE AS PECAS", 1, 1);
        else if (control_joystick_mode)
            draw_text_c(152, "FOGO MARCA - CIMA FECHA - BAIXO LIMPA", 1, 1);
        else
            draw_text_c(152, "M MARCA - ESPACO FECHA - A LIMPA", 1, 1);
    } else if (phase == PHASE_ROUND_END) {
        if (round_points == 0)
            draw_text_c(152, "SHUT THE BOX! ZERO PONTO!", 1, 2);
        else {
            draw_text(56, 152, "SEM JOGADA. RODADA +", 1, 1);
            draw_num(140, 152, round_points, 2, 1);
            draw_text(150, 152, "PONTOS", 1, 1);
        }
    }
}

static void draw_board(void)
{
    clear_screen();
    frame_rect(2, 20, 252, 68, 1);
    draw_hud();
    draw_tiles();
    draw_dice_area();
    draw_status();
    draw_text_c(176, "FECHE PECAS SOMANDO OS DADOS", 1, 1);
    draw_text_c(184, "MENOR TOTAL EM 5 RODADAS VENCE", 1, 1);
}

/* ---------------- fluxo da partida ---------------- */
static void start_round(void)
{
    open_mask = 0x1FF;
    selected_mask = 0;
    dice1 = 0;
    dice2 = 0;
    dice_total = 0;
    one_die = 0;
    cursor = 4;
    msg_kind = 0;
    phase = PHASE_ROLL_WAIT;
    draw_board();
}

static void end_round(void)
{
    round_points = mask_sum(open_mask);
    score += round_points;
    if (round_points == 0) {
        shut_count++;
        sfx_start(4);
    } else {
        sfx_start(6);
    }
    phase = PHASE_ROUND_END;
    phase_timer = 110;
    mirror_score();
    draw_hud();
    draw_tiles();
    draw_status();
}

static void finish_roll(void)
{
    if (force_dice_total > 0) {
        dice_total = force_dice_total;
        force_dice_total = 0;
        if (one_die) {
            dice1 = dice_total;
            dice2 = 0;
        } else {
            dice1 = dice_total - 1;
            if (dice1 > 6) dice1 = 6;
            if (dice1 < 1) dice1 = 1;
            dice2 = dice_total - dice1;
        }
    } else {
        dice_total = dice1 + dice2;
    }
    rolls++;
    if (possible(dice_total)) {
        phase = PHASE_SELECT;
        msg_kind = 0;
        draw_dice_area();
        draw_status();
    } else {
        end_round();
    }
}

static void start_roll(void)
{
    one_die = mask_sum(open_mask) <= 6;
    selected_mask = 0;
    msg_kind = 0;
    phase = PHASE_ROLLING;
    phase_timer = 26;
    draw_status();
}

static void confirm_action(void)
{
    if (phase == PHASE_ROLL_WAIT) {
        start_roll();
    } else if (phase == PHASE_SELECT) {
        if (mask_sum(selected_mask) == dice_total &&
            selected_mask != 0) {
            {
                int closed = selected_mask;
                int i;
                open_mask &= ~selected_mask;
                selected_mask = 0;
                sfx_start(2);
                if (open_mask == 0) {
                    end_round();
                } else {
                    phase = PHASE_ROLL_WAIT;
                    draw_hud();
                    for (i = 0; i < 9; i++)
                        if (closed & (1 << i))
                            draw_tile(i);
                    draw_marcado();
                    draw_status();
                }
            }
        } else {
            msg_kind = 1;
            sfx_start(3);
            draw_status();
        }
    }
}

static void toggle_cursor(void)
{
    if (phase != PHASE_SELECT)
        return;
    if (!(open_mask & (1 << cursor))) {
        sfx_start(3);
        return;
    }
    selected_mask ^= (1 << cursor);
    sfx_start(1);
    draw_tile(cursor);
    draw_marcado();
    if (msg_kind) {
        msg_kind = 0;
        draw_status();
    }
}

static void move_cursor(int dir)
{
    int old = cursor;
    cursor += dir;
    if (cursor < 0) cursor = 0;
    if (cursor > 8) cursor = 8;
    if (cursor != old) {
        sfx_start(1);
        draw_tile(old);
        draw_tile(cursor);
    }
}

static void draw_match_end(void)
{
    rect_fill(38, 56, 180, 84, 0);
    frame_rect(38, 56, 180, 84, 1);
    frame_rect(40, 58, 176, 80, 1);
    draw_text_c(66, "FIM DA PARTIDA", 1, 2);
    draw_text(84, 92, "TOTAL", 1, 1);
    draw_num(108, 92, score, 3, 1);
    draw_text(84, 102, "SHUT THE BOX", 1, 1);
    draw_num(136, 102, shut_count, 1, 1);
    draw_text(84, 112, "MELHOR", 1, 1);
    draw_num(112, 112, best_score, 3, 1);
    draw_text_c(126, "ESPACO OU FOGO VOLTA", 1, 1);
}

static void play_match(void)
{
    int input, prev = 0xFFFF;
    score = 0;
    round_no = 1;
    shut_count = 0;
    rolls = 0;
    mirror_score();
    start_round();
    for (;;) {
        input = read_input();
        {
            int pressed = input & ~prev;
            int confirm = 0;
            if (pressed & MOVE_CONFIRM)
                confirm = 1;
            if (control_joystick_mode) {
                if (pressed & MOVE_UP)
                    confirm = 1;
            }
            if (phase == PHASE_MATCH_END) {
                if (confirm) return;
                if (pressed & MOVE_FIRE) return;
            } else {
                if (pressed & MOVE_LEFT) move_cursor(-1);
                if (pressed & MOVE_RIGHT) move_cursor(1);
                if (pressed & MOVE_FIRE) toggle_cursor();
                if (pressed & MOVE_DOWN) {
                    if (phase == PHASE_SELECT) {
                        selected_mask = 0;
                        draw_tiles();
                        draw_marcado();
                        if (msg_kind) {
                            msg_kind = 0;
                            draw_status();
                        }
                    }
                }
                if (confirm) confirm_action();
            }
        }
        prev = input;

        if (phase == PHASE_ROLLING) {
            phase_timer--;
            if ((phase_timer % 3) == 0) {
                dice1 = (int)(rnd() % 6) + 1;
                dice2 = one_die ? 0 : (int)(rnd() % 6) + 1;
                sfx_start(5);
                draw_die(52, 96, dice1);
                if (!one_die)
                    draw_die(104, 96, dice2);
            }
            if (phase_timer <= 0)
                finish_roll();
        } else if (phase == PHASE_ROUND_END) {
            phase_timer--;
            if (phase_timer <= 0) {
                if (round_no >= ROUNDS) {
                    if (!best_set) {
                        best_score = score;
                        best_set = 1;
                    } else if (score < best_score) {
                        best_score = score;
                    }
                    phase = PHASE_MATCH_END;
                    mirror_score();
                    draw_match_end();
                } else {
                    round_no++;
                    start_round();
                }
            }
        }
        sfx_tick(1);
        frame_wait();
        frame_no++;
    }
}

/* ---------------- titulo ---------------- */
static void draw_title(void)
{
    int i;
    clear_screen();
    draw_text_c(4, "SHUT THE BOX", 1, 3);
    draw_text_c(20, "MC-1000", 1, 1);
    open_mask = 0x1FF;
    selected_mask = 0x010;      /* peca 5 marcada na vitrine */
    cursor = 4;
    /* reaproveita as pecas, deslocadas via redesenho simples */
    draw_tiles();
    selected_mask = 0;
    dice1 = 3;
    dice2 = 4;
    one_die = 0;
    phase = PHASE_SELECT;
    dice_total = 7;
    draw_dice_area();
    draw_text_c(150, "ROLE OS DADOS E FECHE PECAS", 1, 1);
    draw_text_c(158, "CUJA SOMA IGUALE O TOTAL", 1, 1);
    draw_text_c(168, "O/P CURSOR - M MARCA - ESPACO FECHA", 1, 1);
    if (best_set) {
        draw_text(96, 182, "MELHOR", 1, 1);
        draw_num(124, 182, best_score, 3, 1);
    }
    (void)i;
}

static void title_screen(void)
{
    int input, prev = 0xFFFF;
    draw_title();
    for (;;) {
        input = read_input();
        if (((input & MOVE_FIRE) && !(prev & MOVE_FIRE)) ||
            ((input & MOVE_CONFIRM) && !(prev & MOVE_CONFIRM))) {
            control_joystick_mode = input_fire_joy && !input_fire_key;
            rng_state ^= (unsigned int)ticks;
            sound_off();
            return;
        }
        prev = input;
        frame_wait();
        frame_no++;
        if ((frame_no & 15) == 0) {
            rect_fill(28, 136, 200, 7, 0);
            if ((frame_no >> 4) & 1)
                draw_text_c(136, "M TECLADO - FOGO JOYSTICK", 1, 1);
        }
    }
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

int main(void)
{
    best_score = 0;
    best_set = 0;
    score = 0;
    force_dice_total = 0;
    rng_state = 0xACE1;
    __asm__("\tdi\n");
    gaming_mode_init();
    z80_outp(0x80, 0x9E);           /* MC6847 RG6, CSS=1 */
    ay_init();
    *(unsigned char *)0x0038 = 0xC3;
    *(unsigned int *)0x0039 = (unsigned int)tick_isr;
    ticks = 0;
    next_frame = 0;
    __asm__("\tei\n");
    for (;;) {
        title_screen();
        play_match();
        sound_off();
    }
    return 0;
}
