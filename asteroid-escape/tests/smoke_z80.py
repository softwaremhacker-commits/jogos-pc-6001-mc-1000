#!/usr/bin/env python3
"""Smoke test do binario do ASTEROID ESCAPE num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): 3 vidas, onda 1 com 3 rochas
     grandes, P/O giram, Q propulsor acelera e a nave deriva por
     inercia ao soltar, A freia, M atira, atravessa a borda.
  2. tiro parte asteroide grande em medios e pontua; destruir o
     ultimo pequeno limpa a arena e sobe a onda; disco da bonus.
  3. colisao com asteroide perde vida e renasce no centro.
  4. fogo do joystick comeca (modo joystick): gira, propulsor,
     freio e tiro pelo joystick.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "asteroid-escape"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/asteroid-escape-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_ship_x", "_ship_y", "_ship_angle", "_ship_vx",
             "_ship_vy", "_ship_fx", "_ship_fy", "_score", "_lives",
             "_wave", "_kills_count", "_splits_count",
             "_deaths_count", "_shots_fired", "_ast_alive",
             "_saucer_on", "_saucer_x", "_saucer_y",
             "_ast_x", "_ast_y", "_ast_on", "_ast_size",
             "_ast_fx", "_ast_fy", "_ast_vx", "_ast_vy", "_invuln",
             "_control_joystick_mode", "_ticks"):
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


def poke_hold(sim, values, sec=0.25):
    def sample(s):
        for name, value in values.items():
            if isinstance(value, tuple):
                s.poke(name, value[0], value[1])
            else:
                s.poke(name, value)
    sim.run(sec, sample=sample)


def start_keyboard():
    sim = Sim()
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim


# ---------- cenario 1: titulo, M comeca, girar/propulsor/inercia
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
check("tela de titulo desenhada (espaco azul + amarelo/verde)",
      sim.colors()[2] > 12000 and sim.colors()[1] > 300
      and sim.colors()[0] > 500,
      str(sim.colors()))
save_images(sim, "/tmp/asteroid-escape-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.3)
check("M comeca no modo teclado: 3 vidas, onda 1, 3 rochas grandes",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_lives") == 3 and sim.var("_wave") == 1
      and sim.var("_ast_alive") == 3
      and sim.var("_ast_size", 0) == 3,
      "vidas=%d onda=%d rochas=%d" % (sim.var("_lives"),
      sim.var("_wave"), sim.var("_ast_alive")))
check("arena CG6 desenhada (azul dominante + HUD verde)",
      sim.colors()[2] > 15000 and sim.colors()[0] > 1000,
      str(sim.colors()))
check("nave nasce no centro, bico para cima, parada",
      abs(sim.var("_ship_x") - 64) <= 2
      and abs(sim.var("_ship_y") - 105) <= 2
      and sim.var("_ship_angle") == 0
      and sim.var("_ship_vx") == 0 and sim.var("_ship_vy") == 0,
      "pos=%d,%d ang=%d" % (sim.var("_ship_x"), sim.var("_ship_y"),
      sim.var("_ship_angle")))

# previa de jogo: propulsor ligado, arena povoada (melhor quadro)
best = [0, None]
def grab(s):
    score_frame = s.var("_ast_alive") * 1000 + s.colors()[0] \
        + s.colors()[1] * 4 + s.colors()[3] * 8
    if score_frame > best[0]:
        best[0] = score_frame
        best[1] = bytes(s.m.memory[0x8000:0x8000 + 6144])
sim.pressed[1] = 0x04                   # Q propulsor
sim.run(1.2, sample=grab)
sim.pressed[1] = 0
check("Q propulsor acelera para cima", sim.var("_ship_vy") <= -16,
      "vy=%d ship_y=%d" % (sim.var("_ship_vy"), sim.var("_ship_y")))

class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3

save_images(Snap(), PPM)
print("preview.png atualizado")

y0 = sim.var("_ship_y")
sim.run(0.5)                            # soltou: deriva por inercia
check("inercia: continua subindo sem propulsor",
      sim.var("_ship_y") < y0 - 8 and sim.var("_ship_vy") <= -16,
      "ship_y %d -> %d vy=%d" % (y0, sim.var("_ship_y"),
      sim.var("_ship_vy")))
vy0 = abs(sim.var("_ship_vy"))
sim.hold(1, 0x01, 0.6)                  # A freia
check("A freia a deriva", abs(sim.var("_ship_vy")) < vy0 // 2,
      "vy %d -> %d" % (vy0, sim.var("_ship_vy")))
sim.hold(0, 0x04, 0.5)                  # P gira a direita
ang = sim.var("_ship_angle")
check("P gira a nave a direita", 2 <= ang <= 9, "angulo=%d" % ang)
sim.hold(7, 0x02, 0.5)                  # O gira a esquerda
ang = sim.var("_ship_angle")
check("O gira a nave a esquerda (volta perto do topo)",
      ang <= 2 or ang >= 14, "angulo=%d" % ang)
shots0 = sim.var("_shots_fired")
sim.hold(5, 0x02, 0.6)                  # M atira
check("M atira", sim.var("_shots_fired") > shots0,
      "tiros=%d" % sim.var("_shots_fired"))
# atravessa a borda esquerda e reaparece na direita
sim.poke("_ship_fx", 3 * 16)
sim.poke("_ship_vx", -40)
sim.poke("_ship_vy", 0)
sim.run(0.4)
check("atravessa a borda e reaparece do outro lado",
      sim.var("_ship_x") > 100, "ship_x=%d" % sim.var("_ship_x"))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: partir, limpar a arena, disco
sim2 = start_keyboard()

def stage_rock(s, size, dy=-42):
    sx, sy = s.var("_ship_x"), s.var("_ship_y")
    for i in range(12):
        s.poke("_ast_on", 0, i)
    s.poke("_ast_on", 1, 0)
    s.poke("_ast_size", size, 0)
    dim = {3: 12, 2: 8, 1: 6}[size]
    s.poke("_ast_fx", (sx - dim // 2) * 16, 0)
    s.poke("_ast_fy", (sy + dy) * 16, 0)
    s.poke("_ast_vx", 0, 0)
    s.poke("_ast_vy", 0, 0)
    s.poke("_ast_alive", 1)
    s.poke("_invuln", 300)
    s.poke("_ship_angle", 0)
    s.poke("_ship_vx", 0)
    s.poke("_ship_vy", 0)

seen = {"alive": 0, "med": 0}
def watch_split(s):
    if s.var("_splits_count") == 0:
        stage_rock(s, 3)
    s.poke("_invuln", 300)
    if s.var("_ast_alive") > seen["alive"]:
        seen["alive"] = s.var("_ast_alive")
    for i in range(12):
        if s.var("_ast_on", i) and s.var("_ast_size", i) == 2:
            seen["med"] = 1
score0 = sim2.varu("_score")
sim2.pressed[5] = 0x02                  # M atirando para cima
sim2.run(1.5, sample=watch_split)
sim2.pressed[5] = 0
sim2.run(0.2)
check("tiro parte asteroide grande em medios e pontua",
      sim2.var("_splits_count") >= 1 and seen["med"] == 1
      and sim2.varu("_score") >= score0 + 20,
      "particoes=%d pontos %d->%d" % (sim2.var("_splits_count"),
      score0, sim2.varu("_score")))

# ultimo pequeno destruido limpa a arena e sobe a onda
def watch_small(s):
    if s.var("_wave") == 1:
        stage_rock(s, 1)
    s.poke("_invuln", 300)
kills0 = sim2.var("_kills_count")
sim2.pressed[5] = 0x02
sim2.run(2.0, sample=watch_small)
sim2.pressed[5] = 0
sim2.run(0.3)
check("destruir o ultimo pequeno sobe a onda",
      sim2.var("_kills_count") > kills0 and sim2.var("_wave") == 2
      and sim2.var("_ast_alive") >= 3,
      "destruidos=%d onda=%d rochas=%d" % (sim2.var("_kills_count"),
      sim2.var("_wave"), sim2.var("_ast_alive")))

# disco voador de bonus
def stage_saucer(s):
    if s.varu("_score") > score0:
        return
    sx, sy = s.var("_ship_x"), s.var("_ship_y")
    for i in range(12):
        s.poke("_ast_on", 0, i)
    s.poke("_ast_alive", 1)             # segura a troca de onda
    s.poke("_saucer_on", 1)
    s.poke("_saucer_x", sx - 6)
    s.poke("_saucer_y", sy - 42)
    s.poke("_invuln", 300)
    s.poke("_ship_angle", 0)
    s.poke("_ship_vx", 0)
    s.poke("_ship_vy", 0)
score0 = sim2.varu("_score")
sim2.pressed[5] = 0x02
sim2.run(1.2, sample=stage_saucer)
sim2.pressed[5] = 0
sim2.run(0.2)
check("tiro no disco voador da bonus de 300",
      sim2.varu("_score") >= score0 + 300,
      "pontos %d->%d" % (score0, sim2.varu("_score")))

# ---------- cenario 3: colisao perde vida e renasce
sim3 = start_keyboard()
def stage_crash(s):
    sx, sy = s.var("_ship_x"), s.var("_ship_y")
    for i in range(12):
        s.poke("_ast_on", 0, i)
    s.poke("_ast_on", 1, 0)
    s.poke("_ast_size", 3, 0)
    s.poke("_ast_fx", (sx - 6) * 16, 0)
    s.poke("_ast_fy", (sy - 6) * 16, 0)
    s.poke("_ast_vx", 0, 0)
    s.poke("_ast_vy", 0, 0)
    s.poke("_ast_alive", 1)
    s.poke("_invuln", 0)
sim3.run(0.5, sample=stage_crash)
sim3.run(4)
check("colisao com asteroide perde vida",
      sim3.var("_deaths_count") >= 1 and sim3.var("_lives") == 2,
      "mortes=%d vidas=%d" % (sim3.var("_deaths_count"),
      sim3.var("_lives")))
check("renasce no centro parado",
      abs(sim3.var("_ship_x") - 64) <= 3
      and abs(sim3.var("_ship_y") - 105) <= 3
      and sim3.var("_ship_vx") == 0 and sim3.var("_ship_vy") == 0,
      "pos=%d,%d v=%d,%d" % (sim3.var("_ship_x"),
      sim3.var("_ship_y"), sim3.var("_ship_vx"),
      sim3.var("_ship_vy")))

# ---------- cenario 4: fogo do joystick comeca (modo joystick)
sim4 = Sim()
sim4.run(2)
sim4.press(1, 0x20)                     # fogo / tecla 9
sim4.run(0.5)
check("fogo comeca no modo joystick",
      sim4.var("_control_joystick_mode") == 1
      and sim4.var("_lives") == 3 and sim4.var("_wave") == 1)
sim4.hold(1, 0x10, 0.5)                 # joystick direita gira
ang = sim4.var("_ship_angle")
check("joystick direita gira a nave", 2 <= ang <= 9,
      "angulo=%d" % ang)
sim4.hold(1, 0x08, 0.5)                 # joystick esquerda gira
ang = sim4.var("_ship_angle")
check("joystick esquerda gira de volta", ang <= 2 or ang >= 14,
      "angulo=%d" % ang)
sim4.hold(1, 0x02, 0.6)                 # joystick cima: propulsor
check("joystick cima e o propulsor", sim4.var("_ship_vy") <= -16,
      "vy=%d" % sim4.var("_ship_vy"))
vy0 = abs(sim4.var("_ship_vy"))
sim4.hold(1, 0x04, 0.6)                 # joystick baixo (bit Q): freio
check("joystick baixo freia no modo joystick",
      abs(sim4.var("_ship_vy")) < vy0 // 2,
      "vy %d -> %d" % (vy0, sim4.var("_ship_vy")))
shots0 = sim4.var("_shots_fired")
sim4.hold(1, 0x20, 0.6)                 # fogo atira
check("fogo do joystick atira", sim4.var("_shots_fired") > shots0,
      "tiros=%d" % sim4.var("_shots_fired"))
check("nao travou (halted=False)", not sim4.m.halted)

ok_count = 0
for c in checks:
    if c:
        ok_count += 1
ok = ok_count == len(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (ok_count, len(checks)))
sys.exit(0 if ok else 1)
