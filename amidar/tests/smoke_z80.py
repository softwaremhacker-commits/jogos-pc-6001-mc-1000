#!/usr/bin/env python3
"""Smoke test do binario do AMIDAR num emulador Z80 generico.

Nao usa a BIOS do MC-1000: carrega o binario em 0x0100, entra em
0x0200 (modo gaming/TLOAD do z88dk), simula as portas do
AY-3-8910 e a porta 0x80, dispara o interrupt de 368 Hz e confere
a VRAM (0x8000, CG6 128x192). Variaveis do jogo sao lidas da
memoria pelos enderecos do .map do build (-m).

A simulacao do AY impoe a direcao do registrador 7, comecando de
proposito com reg7=0xFF (IOA entrada, IOB saida): o latch de
linha (reg 14) so e aceito com IOA saida e a leitura da matriz
(reg 15) so devolve dados com IOB entrada. Se o jogo nao
reescrever o reg7 a cada varredura, nenhuma tecla aparece.

Matriz simulada (bits ativos em 0):
  Y1 (0xFD): A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
             1/joy-dir=10 9/fogo=20
  Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
  Y4 (0xEF): espaco=08

Cenarios, cada um numa maquina fresca:
  1. titulo -> M comeca (teclado): grade, andar e pintar
     segmento, virar para cima, pulo inverte perseguidores.
  2. fechar o contorno de um retangulo pinta e pontua.
  3. pintar o ultimo retangulo avanca para a fase 2 (pintor).
  4. patrulheiro alcanca o jogador parado: perde vida e renasce.
  5. fogo do joystick comeca (modo joystick): direita/cima/baixo
     e pulo pelo fogo.
  6. cacador se aproxima do jogador parado.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "amidar"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/amidar-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_player_x", "_player_y", "_player_dir", "_score",
             "_lives", "_level", "_rects_filled", "_painted_edges",
             "_jumps_left", "_jump_timer", "_flee_timer",
             "_enemy_count", "_enemy0_dir", "_hunter_x", "_hunter_y",
             "_deaths", "_redraw_request", "_intro_timer", "_frame_no", "_invuln_timer", "_edges_h", "_edges_v",
             "_rect_filled_arr", "_control_joystick_mode", "_ticks"):
    if name not in symbols:
        print("SMOKE TEST: FALHOU (sem simbolo", name,
              "no .map; rode ./build.sh)")
        sys.exit(1)


class Sim:
    def __init__(self):
        self.m = z80.Z80Machine()
        self.m.set_memory_block(0x0100, open(BIN, "rb").read())
        self.m.set_memory_block(0x0038, bytes([0xC3, 0x3B, 0x00, 0xED, 0x4D]))
        self.m.pc = 0x0200
        self.m.sp = 0x3FFF
        self.ay_reg = 0
        self.ay_regs = [0] * 16
        self.ay_regs[7] = 0xFF      # direcao errada de proposito
        self.keylatch = 0xFF
        self.video_mode = None
        self.pressed = {line: 0 for line in range(8)}
        self.reg7_writes = 0
        self.latches_seen = set()
        self.direction_violations = 0
        self.m.set_output_callback(self.on_output)
        self.m.set_input_callback(self.on_input)

    def on_output(self, port, value):
        port &= 0xFF
        if port == 0x80:
            self.video_mode = value
        elif port == 0x20:
            self.ay_reg = value & 0x0F
        elif port == 0x60:
            reg = self.ay_reg
            if reg == 7:
                self.reg7_writes += 1
            if reg == 14:
                if self.ay_regs[7] & 0x40:
                    self.keylatch = value
                    self.latches_seen.add(value)
                else:
                    self.direction_violations += 1
            self.ay_regs[reg] = value

    def on_input(self, port):
        port &= 0xFF
        if port == 0x40:
            if self.ay_reg == 15:
                if self.ay_regs[7] & 0x80:
                    self.direction_violations += 1
                    return self.ay_regs[15]
                data = 0xFF
                for line, mask in self.pressed.items():
                    if not (self.keylatch >> line) & 1:
                        data &= ~mask
                return data & 0xFF
            return self.ay_regs[self.ay_reg]
        return 0xFF

    def run(self, sec, sample=None):
        steps = int(sec * 368)
        for i in range(steps):
            self.m.ticks_to_stop = 3579545 // 368
            self.m.run()
            self.m.on_handle_active_int()
            if sample is not None and i % 6 == 0:
                sample(self)

    def press(self, line, mask, sec=0.3):
        self.pressed[line] = mask
        self.run(sec)
        self.pressed[line] = 0
        self.run(0.3)

    def hold(self, line, mask, sec):
        self.pressed[line] = mask
        self.run(sec)
        self.pressed[line] = 0

    def var(self, name):
        addr = symbols[name]
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def varu(self, name):
        addr = symbols[name]
        return self.m.memory[addr] | (self.m.memory[addr + 1] << 8)

    def poke(self, name, value):
        addr = symbols[name]
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def colors(self):
        counts = [0, 0, 0, 0]
        for i in range(0x8000, 0x8000 + 6144):
            b = self.m.memory[i]
            for shift in (6, 4, 2, 0):
                counts[(b >> shift) & 3] += 1
        return counts

    def pixel(self, x, y):
        b = self.m.memory[0x8000 + y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


def save_images(sim, ppm_path, png="preview.png"):
    palette = [(0, 200, 0), (240, 220, 0), (0, 60, 220), (220, 30, 30)]
    with open(ppm_path, "wb") as f:
        f.write(b"P6\n128 192\n255\n")
        for y in range(192):
            for x in range(128):
                f.write(bytes(palette[sim.pixel(x, y)]))
    try:
        from PIL import Image
    except ImportError:
        return False
    img = Image.new("RGB", (128, 192))
    img.putdata([palette[sim.pixel(x, y)]
                 for y in range(192) for x in range(128)])
    img = img.resize((512, 768), Image.NEAREST)
    img.save(png)
    return True


checks = []


def check(name, ok, detail=""):
    checks.append(ok)
    print(("OK  " if ok else "FALHA"), name, detail)


def poke_hold(sim, values, sec=0.25):
    def sample(s):
        for name, value in values.items():
            s.poke(name, value)
    sim.run(sec, sample=sample)



def poke_byte(sim, name, offset, value):
    sim.m.memory[symbols[name] + offset] = value


def wait_intro(sim):
    # espera a apresentacao da fase acabar (desenho da cena +
    # contagem), sem depender de tempos fixos
    for _ in range(60):
        if sim.var("_frame_no") >= 30 and sim.var("_intro_timer") == 0:
            return
        sim.run(0.25)


def start_keyboard():
    sim = Sim()
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    wait_intro(sim)
    return sim


OPP = {1: 2, 2: 1, 4: 8, 8: 4}

# ---------- cenario 1: titulo, M comeca, pintar, virar, pular
sim = Sim()
sim.run(2)
check("video CG6 (porta 0x80=0x98)", sim.video_mode == 0x98,
      hex(sim.video_mode or 0))
check("reg7 configurado no titulo (IOA saida, IOB entrada)",
      (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
check("sem violacao de direcao do AY", sim.direction_violations == 0,
      str(sim.direction_violations))
check("linhas varridas Y0/Y1/Y4/Y5/Y7",
      {0xFE, 0xFD, 0xEF, 0xDF, 0x7F} <= sim.latches_seen,
      str(sorted(hex(x) for x in sim.latches_seen)))
mem = sim.m.memory
check("modo de jogo: variaveis 0x0100 inicializadas",
      mem[0x103] == 0xFF and mem[0x104] == 0x01 and mem[0x106] == 0x00
      and mem[0x11B] == 0xFF and mem[0x120] == 0xC9
      and mem[0x125] == 0xFF and mem[0x130] == 0xC9
      and mem[0x163] == 0x00 and mem[0x164] == 0x80
      and mem[0x165] == 0x00 and mem[0x166] == 0x82)
check("vetor IM1 aponta para a IRQ propria",
      mem[0x38] == 0xC3 and (mem[0x39] | (mem[0x3A] << 8)) != 0x003B,
      hex(mem[0x39] | (mem[0x3A] << 8)))
check("tela de titulo desenhada (azul + verde + amarelo + vermelho)",
      sim.colors()[2] > 8000 and sim.colors()[0] > 1000
      and sim.colors()[1] > 1000 and sim.colors()[3] > 300,
      str(sim.colors()))
save_images(sim, "/tmp/amidar-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
wait_intro(sim)
check("M comeca no modo teclado: fase 1, 3 vidas, 3 pulos, 4 inimigos",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_level") == 1 and sim.var("_lives") == 3
      and sim.var("_jumps_left") == 3 and sim.var("_enemy_count") == 4
      and sim.var("_rects_filled") == 0,
      "fase=%d vidas=%d pulos=%d inimigos=%d" % (sim.var("_level"),
      sim.var("_lives"), sim.var("_jumps_left"), sim.var("_enemy_count")))
check("grade CG6 desenhada (selva verde + moldura azul + linhas vermelhas)",
      sim.colors()[0] > 8000 and sim.colors()[2] > 2000
      and sim.colors()[3] > 500,
      str(sim.colors()))
x0, y0 = sim.var("_player_x"), sim.var("_player_y")
sim.hold(0, 0x04, 0.9)                  # P direita pela linha de baixo
check("P anda pela grade e pinta o segmento (+10)",
      sim.var("_player_x") >= x0 + 20
      and sim.var("_painted_edges") >= 1
      and sim.varu("_score") >= 10,
      "player_x %d -> %d segmentos=%d pontos=%d" % (x0,
      sim.var("_player_x"), sim.var("_painted_edges"),
      sim.varu("_score")))
sim.hold(1, 0x04, 1.0)                  # Q sobe no cruzamento (teclado)
check("Q vira para cima no cruzamento",
      sim.var("_player_y") <= y0 - 12,
      "player_y %d -> %d" % (y0, sim.var("_player_y")))
dir_before = sim.var("_enemy0_dir")
sim.pressed[5] = 0x02                   # M pula
sim.run(0.15)
sim.pressed[5] = 0
sim.run(0.1)
check("pulo gasta 1 pulo, inverte perseguidores e poe cacador em fuga",
      sim.var("_jumps_left") == 2 and sim.var("_flee_timer") > 0
      and sim.var("_enemy0_dir") == OPP.get(dir_before, -1),
      "pulos=%d fuga=%d dir %d -> %d" % (sim.var("_jumps_left"),
      sim.var("_flee_timer"), dir_before, sim.var("_enemy0_dir")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: alguns retangulos ja pintados (poke + redesenho)
filled = 0
for ry in range(7):
    for cx in range(5):
        if (cx + ry) % 3 == 0:
            poke_byte(sim, "_rect_filled_arr", ry * 5 + cx, 1)
            poke_byte(sim, "_edges_h", ry * 5 + cx, 1)
            poke_byte(sim, "_edges_h", (ry + 1) * 5 + cx, 1)
            poke_byte(sim, "_edges_v", ry * 6 + cx, 1)
            poke_byte(sim, "_edges_v", ry * 6 + cx + 1, 1)
            filled += 1
sim.poke("_rects_filled", filled)
sim.poke("_redraw_request", 1)
sim.run(1.2)
best = (0, None)
for _ in range(30):
    sim.poke("_jump_timer", 20)      # nao morrer durante a previa
    sim.run(0.03)
    red = sim.colors()[3]
    if red > best[0]:
        best = (red, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM, "preview.png")
print("preview.png atualizado")
check("retangulos pintados aparecem em amarelo",
      sim.colors()[1] > 3000, str(sim.colors()))

# ---------- cenario 2: fechar o contorno pinta o retangulo
sim2 = start_keyboard()
# retangulo de baixo a esquerda (ry=6, cx=0): falta so a base
poke_byte(sim2, "_edges_h", 6 * 5 + 0, 1)   # topo
poke_byte(sim2, "_edges_v", 6 * 6 + 0, 1)   # esquerda
poke_byte(sim2, "_edges_v", 6 * 6 + 1, 1)   # direita
sim2.hold(0, 0x04, 0.6)                     # P pinta a base
check("fechar o contorno pinta o retangulo (+100)",
      sim2.var("_rects_filled") == 1 and sim2.varu("_score") == 110,
      "retangulos=%d pontos=%d" % (sim2.var("_rects_filled"),
      sim2.varu("_score")))

# ---------- cenario 3: ultimo retangulo avanca a fase
sim3 = start_keyboard()
for i in range(8 * 5):
    poke_byte(sim3, "_edges_h", i, 1)
for i in range(7 * 6):
    poke_byte(sim3, "_edges_v", i, 1)
for i in range(7 * 5):
    poke_byte(sim3, "_rect_filled_arr", i, 1)
poke_byte(sim3, "_edges_h", 7 * 5 + 0, 0)       # base do ultimo
poke_byte(sim3, "_rect_filled_arr", 6 * 5 + 0, 0)
sim3.poke("_rects_filled", 34)
sim3.hold(0, 0x04, 0.6)                         # pinta o ultimo
for _ in range(40):                             # fanfarra e fase 2
    if sim3.var("_level") == 2:
        break
    sim3.run(0.25)
check("pintar todos avanca para a fase 2 (pintor, 5 inimigos)",
      sim3.var("_level") == 2 and sim3.var("_rects_filled") == 0
      and sim3.var("_jumps_left") == 3 and sim3.var("_enemy_count") == 5,
      "fase=%d retangulos=%d inimigos=%d pontos=%d" % (
      sim3.var("_level"), sim3.var("_rects_filled"),
      sim3.var("_enemy_count"), sim3.varu("_score")))

# ---------- cenario 4: patrulheiro alcanca o jogador parado
sim4 = start_keyboard()
sim4.run(7)
check("perseguidor alcanca o jogador: perde vida e renasce",
      sim4.var("_lives") == 2 and sim4.var("_deaths") == 1,
      "vidas=%d mortes=%d" % (sim4.var("_lives"), sim4.var("_deaths")))

# ---------- cenario 5: fogo do joystick comeca (modo joystick)
sim5 = Sim()
sim5.run(2)
sim5.press(1, 0x20)                     # fogo / tecla 9
wait_intro(sim5)
check("fogo comeca no modo joystick",
      sim5.var("_control_joystick_mode") == 1
      and sim5.var("_lives") == 3 and sim5.var("_level") == 1)
x0, y0 = sim5.var("_player_x"), sim5.var("_player_y")
sim5.hold(1, 0x10, 0.9)                 # joystick direita
check("joystick direita anda pela grade",
      sim5.var("_player_x") >= x0 + 20,
      "player_x %d -> %d" % (x0, sim5.var("_player_x")))
sim5.hold(1, 0x02, 1.0)                 # joystick cima
check("joystick cima vira no cruzamento",
      sim5.var("_player_y") <= y0 - 12,
      "player_y %d -> %d" % (y0, sim5.var("_player_y")))
sim5.press(1, 0x20, 0.15)               # fogo pula
check("fogo do joystick pula e inverte perseguidores",
      sim5.var("_jumps_left") == 2 and sim5.var("_flee_timer") > 0,
      "pulos=%d fuga=%d" % (sim5.var("_jumps_left"),
      sim5.var("_flee_timer")))
y1 = sim5.var("_player_y")
sim5.hold(1, 0x04, 0.8)                 # joystick baixo (bit Q)
check("joystick baixo desce no modo joystick",
      sim5.var("_player_y") >= y1 + 12,
      "player_y %d -> %d" % (y1, sim5.var("_player_y")))
check("nao travou (halted=False)", not sim5.m.halted)

# ---------- cenario 6: cacador se aproxima do jogador parado
sim6 = start_keyboard()
hx0, hy0 = sim6.var("_hunter_x"), sim6.var("_hunter_y")
px, py = sim6.var("_player_x"), sim6.var("_player_y")
d0 = abs(hx0 - px) + abs(hy0 - py)
sim6.run(2)
d1 = abs(sim6.var("_hunter_x") - px) + abs(sim6.var("_hunter_y") - py)
check("cacador escolhe caminho que aproxima do jogador",
      d1 < d0 - 40,
      "distancia %d -> %d" % (d0, d1))

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
