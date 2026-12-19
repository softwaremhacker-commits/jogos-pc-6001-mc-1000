#!/usr/bin/env python3
"""Smoke test do binario do STAR COMMAND SIGMA num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): 4 bases/onda 1/mira no centro,
     invasores nascem descendo rumo as bases, O/P/Q/A movem a
     mira, M atira interceptador.
  2. explosao no ponto mirado destroi invasor e pontua; invasor
     que chega fere a base; limpar a onda avanca com bonus/reparo.
  3. perder as quatro bases encerra a partida (tela de fim).
  4. fogo do joystick comeca (modo joystick): mira e atira.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "star-command-sigma"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/star-command-sigma-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_aim_x", "_aim_y", "_score", "_lives", "_wave",
             "_kills_count", "_shots_fired", "_enemies_alive",
             "_enemies_spawned", "_wave_quota", "_resolved_count",
             "_base_hits", "_sectors_lost", "_bases_alive",
             "_base_hp", "_en_on", "_en_x", "_en_y", "_en_hp",
             "_en_target", "_control_joystick_mode", "_ticks"):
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

    def var(self, name, idx=0):
        addr = symbols[name] + idx * 2
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def varu(self, name):
        addr = symbols[name]
        return self.m.memory[addr] | (self.m.memory[addr + 1] << 8)

    def poke(self, name, value, idx=0):
        addr = symbols[name] + idx * 2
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


def start_keyboard():
    sim = Sim()
    sim.run(4)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim


# ---------- cenario 1: titulo, M comeca, mirar
sim = Sim()
sim.run(4)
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
check("tela de titulo desenhada (espaco azul + bases verdes)",
      sim.colors()[2] > 10000 and sim.colors()[0] > 1000
      and sim.colors()[1] > 300,
      str(sim.colors()))
save_images(sim, "/tmp/star-command-sigma-title.ppm",
            "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: 4 bases, onda 1, mira no centro",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_bases_alive") == 4 and sim.var("_lives") == 4
      and sim.var("_wave") == 1
      and all(sim.var("_base_hp", b) == 3 for b in range(4))
      and 56 <= sim.var("_aim_x") <= 72
      and 72 <= sim.var("_aim_y") <= 88,
      "bases=%d onda=%d mira=%d,%d" % (sim.var("_bases_alive"),
      sim.var("_wave"), sim.var("_aim_x"), sim.var("_aim_y")))
check("espaco CG6 desenhado (azul dominante + HUD/terreno verdes)",
      sim.colors()[2] > 12000 and sim.colors()[0] > 1500,
      str(sim.colors()))
max_en = [0]
sim.run(3, sample=lambda s: max_en.__setitem__(
    0, max(max_en[0], s.var("_enemies_alive"))))
check("invasores nascem rumo as bases", max_en[0] >= 1,
      "max vivos=%d" % max_en[0])
idx = None
for i in range(8):
    if sim.var("_en_on", i):
        idx = i
        break
if idx is None:
    check("invasor desce em direcao ao solo", False, "sem invasor")
else:
    y0 = sim.var("_en_y", idx)
    sim.run(1)
    check("invasor desce em direcao ao solo",
          sim.var("_en_on", idx) == 0
          or sim.var("_en_y", idx) > y0 + 3,
          "y %d -> %d alvo=%d" % (y0, sim.var("_en_y", idx),
          sim.var("_en_target", idx)))
x0 = sim.var("_aim_x")
sim.pressed[7] = 0x02                   # O mira p/ esquerda
sim.run(0.5)
sim.pressed[7] = 0
check("O move a mira para a esquerda", sim.var("_aim_x") < x0 - 8,
      "x %d -> %d" % (x0, sim.var("_aim_x")))
x0 = sim.var("_aim_x")
sim.pressed[0] = 0x04                   # P mira p/ direita
sim.run(0.5)
sim.pressed[0] = 0
check("P move a mira para a direita", sim.var("_aim_x") > x0 + 8,
      "x %d -> %d" % (x0, sim.var("_aim_x")))
y0 = sim.var("_aim_y")
sim.pressed[1] = 0x04                   # Q mira p/ cima (teclado)
sim.run(0.5)
sim.pressed[1] = 0
check("Q move a mira para cima no modo teclado",
      sim.var("_aim_y") < y0 - 8,
      "y %d -> %d" % (y0, sim.var("_aim_y")))
y0 = sim.var("_aim_y")
sim.pressed[1] = 0x01                   # A mira p/ baixo
sim.run(0.5)
sim.pressed[1] = 0
check("A move a mira para baixo", sim.var("_aim_y") > y0 + 8,
      "y %d -> %d" % (y0, sim.var("_aim_y")))
shots0 = sim.var("_shots_fired")
sim.pressed[5] = 0x02                   # M atira
sim.run(0.6)
sim.pressed[5] = 0
check("M lanca interceptador da base", sim.var("_shots_fired") > shots0,
      "tiros=%d" % sim.var("_shots_fired"))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: bases, invasores e mira (melhor quadro)
best = (0, None)
for _ in range(60):
    sim.run(0.1)
    if sim.var("_bases_alive") < 4:
        break
    frame_score = (sim.var("_enemies_alive") * 1000
                   + sim.colors()[3] * 4 + sim.colors()[1])
    if frame_score > best[0]:
        best = (frame_score, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: destruir invasor, dano a base, limpar onda
sim2 = start_keyboard()
kills0 = sim2.var("_kills_count")
score0 = sim2.varu("_score")

# mira repetidamente na posicao atual de um invasor e atira
for _ in range(60):
    if sim2.var("_kills_count") > kills0:
        break
    for i in range(8):
        if sim2.var("_en_on", i):
            sim2.poke("_aim_x", sim2.var("_en_x", i))
            sim2.poke("_aim_y", max(30, sim2.var("_en_y", i) + 8))
            break
    sim2.pressed[5] = 0x02
    sim2.run(0.15)
    sim2.pressed[5] = 0
    sim2.run(0.05)
check("interceptador explode na mira, destroi invasor e pontua",
      sim2.var("_kills_count") > kills0
      and sim2.varu("_score") >= score0 + 100,
      "destruidos=%d pontos %d->%d" % (sim2.var("_kills_count"),
      score0, sim2.varu("_score")))

# invasor que chega fere a base alvo: deixa correr sem atirar
hits0 = sim2.var("_base_hits")
for _ in range(100):
    if sim2.var("_base_hits") > hits0:
        break
    sim2.run(0.25)
check("invasor que alcanca o solo fere a base",
      sim2.var("_base_hits") > hits0
      and sum(sim2.var("_base_hp", b) for b in range(4)) < 12,
      "impactos=%d hp=%s" % (sim2.var("_base_hits"),
      [sim2.var("_base_hp", b) for b in range(4)]))


def clear_wave(s):
    if s.var("_wave") != 1:
        return
    s.poke("_enemies_spawned", s.var("_wave_quota"))
    for i in range(8):
        s.poke("_en_on", 0, i)
    s.poke("_enemies_alive", 0)


score0 = sim2.varu("_score")
bases0 = sim2.var("_bases_alive")
sim2.run(0.6, sample=clear_wave)
check("limpar a onda avanca com bonus por base viva",
      sim2.var("_wave") == 2
      and sim2.varu("_score") >= score0 + 200 * bases0,
      "onda=%d pontos %d->%d" % (sim2.var("_wave"), score0,
      sim2.varu("_score")))

# ---------- cenario 3: perder as quatro bases encerra
sim3 = start_keyboard()
for b in range(4):
    sim3.poke("_base_hp", 1, b)


def doom(s):
    if s.var("_bases_alive") <= 0:
        return
    s.poke("_enemies_spawned", 0)
    for i in range(4):
        if s.var("_base_hp", i) > 0:
            s.poke("_en_on", 1, i)
            s.poke("_en_target", i, i)


for _ in range(160):
    if sim3.var("_bases_alive") <= 0:
        break
    sim3.run(0.5, sample=doom)
check("perder as quatro bases encerra a partida",
      sim3.var("_bases_alive") == 0 and sim3.var("_sectors_lost") >= 1,
      "bases=%d setores perdidos=%d impactos=%d"
      % (sim3.var("_bases_alive"), sim3.var("_sectors_lost"),
      sim3.var("_base_hits")))

# ---------- cenario 4: fogo do joystick comeca (modo joystick)
sim4 = Sim()
sim4.run(4)
sim4.press(1, 0x20)                     # fogo / tecla 9
sim4.run(0.5)
check("fogo comeca no modo joystick",
      sim4.var("_control_joystick_mode") == 1
      and sim4.var("_bases_alive") == 4 and sim4.var("_wave") == 1)
x0 = sim4.var("_aim_x")
sim4.pressed[1] = 0x10                  # joystick direita
sim4.run(0.5)
sim4.pressed[1] = 0
check("joystick direita move a mira", sim4.var("_aim_x") > x0 + 8,
      "x %d -> %d" % (x0, sim4.var("_aim_x")))
y0 = sim4.var("_aim_y")
sim4.pressed[1] = 0x02                  # joystick cima
sim4.run(0.5)
sim4.pressed[1] = 0
check("joystick cima move a mira", sim4.var("_aim_y") < y0 - 8,
      "y %d -> %d" % (y0, sim4.var("_aim_y")))
y0 = sim4.var("_aim_y")
sim4.pressed[1] = 0x04                  # joystick baixo
sim4.run(0.5)
sim4.pressed[1] = 0
check("joystick baixo move a mira no modo joystick",
      sim4.var("_aim_y") > y0 + 8,
      "y %d -> %d" % (y0, sim4.var("_aim_y")))
shots0 = sim4.var("_shots_fired")
sim4.pressed[1] = 0x20                  # fogo atira
sim4.run(0.6)
sim4.pressed[1] = 0
check("fogo do joystick atira", sim4.var("_shots_fired") > shots0,
      "tiros=%d" % sim4.var("_shots_fired"))
check("nao travou (halted=False)", not sim4.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
