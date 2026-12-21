#!/usr/bin/env python3
"""Smoke test do PYRAMID MC-1000 (PL48) em emulador Z80 generico.
Sem BIOS: binario em 0x0100, entrada 0x0200 (gaming/TLOAD), AY e
porta 0x80 simulados, IRQ de 368 Hz, VRAM CG6 em 0x8000.
Pilha em 0x7F00 simulando a PL48 (48 KB): o binario passa dos
16 KB da maquina base. Matriz: Y1 A=01 I=02 Q=04 Y=08 1=10
9/fogo=20; Y0 P=04; Y5 M=02; Y7 O=02; Y4 espaco=08.
Cenarios: titulo, M comeca, correr/pular, escada, cavar areia,
tesouro, chave+porta avanca camara, mumia mata, espinhos matam,
ar acaba, game over/recomeco, fogo joystick (direita/cima/baixo).
"""
import os
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "pyramid"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/pyramid-screen.ppm"
symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_hero_x","_hero_y","_screen_no","_level_no","_score",
             "_lives","_hero_state","_jumps_count","_digs_count",
             "_deaths_count","_screens_cleared","_treasures_found",
             "_treasures_total","_has_key","_time_left","_hole_count",
             "_enemy_x","_enemy_y","_enemy_on","_boulder_on",
             "_invuln","_control_joystick_mode","_ticks"):
    if name not in symbols:
        print("SMOKE TEST: FALHOU (sem simbolo", name, "no .map)")
        sys.exit(1)

class Sim:
    def __init__(self):
        self.m = z80.Z80Machine()
        self.m.set_memory_block(0x0100, open(BIN, "rb").read())
        self.m.set_memory_block(0x0038, bytes([0xC3, 0x3B, 0x00, 0xED, 0x4D]))
        self.m.pc = 0x0200
        self.m.sp = 0x7F00   # PL48: pilha acima do BSS, abaixo da VRAM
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


def start_keyboard():
    sim = Sim()
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim



def start_keyboard():
    sim = Sim()
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(2.5)                        # banner da camara
    return sim

# ---------- cenario 1: titulo e inicio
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
      and mem[0x163] == 0x00 and mem[0x164] == 0x80)
check("vetor IM1 aponta para a IRQ propria",
      mem[0x38] == 0xC3 and (mem[0x39] | (mem[0x3A] << 8)) != 0x003B,
      hex(mem[0x39] | (mem[0x3A] << 8)))
check("binario passa de 16 KB (exige PL48) e cabe em 48 KB",
      16384 < os.path.getsize(BIN) < 49152,
      "%d bytes" % os.path.getsize(BIN))
check("titulo desenhado (ceu azul, piramide amarela/vermelha)",
      sim.colors()[2] > 4000 and sim.colors()[1] > 2000
      and sim.colors()[3] > 2000, str(sim.colors()))
save_images(sim, "/tmp/pyramid-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)
sim.run(2.5)
check("M comeca no modo teclado: 0 pts, 3 vidas, camara 1",
      sim.var("_control_joystick_mode") == 0
      and sim.varu("_score") == 0 and sim.var("_lives") == 3
      and sim.var("_screen_no") == 0 and sim.var("_level_no") == 1
      and sim.var("_treasures_total") == 3,
      "pontos=%d vidas=%d ar=%d" % (sim.varu("_score"),
      sim.var("_lives"), sim.var("_time_left")))
check("camara CG6 desenhada (4 cores presentes)",
      sim.colors()[0] > 200 and sim.colors()[1] > 1000
      and sim.colors()[2] > 2000 and sim.colors()[3] > 2000,
      str(sim.colors()))
x0 = sim.var("_hero_x")
sim.hold(0, 0x04, 0.8)                  # P direita
check("P corre para a direita", sim.var("_hero_x") >= x0 + 8,
      "hero_x %d -> %d" % (x0, sim.var("_hero_x")))
poke_hold(sim, {"_hero_x": 24, "_hero_y": 32, "_hero_state": 0}, 0.2)
sim.run(0.3)
y_ground = sim.var("_hero_y")
jumps0 = sim.var("_jumps_count")
min_y = [y_ground]
sim.pressed[1] = 0x04                   # Q pula
sim.run(0.5, sample=lambda s: min_y.__setitem__(
    0, min(min_y[0], s.var("_hero_y"))))
sim.pressed[1] = 0
sim.run(0.8)
check("Q pula sem cancelar (sobe ate o teto e volta)",
      sim.var("_jumps_count") > jumps0 and min_y[0] <= y_ground - 4
      and sim.var("_hero_y") >= y_ground - 2,
      "hero_y %d -> min %d -> %d" % (y_ground, min_y[0],
      sim.var("_hero_y")))
# escada da camara 1: coluna 11, do chao a plataforma da linha 8
poke_hold(sim, {"_hero_x": 88, "_hero_y": 160, "_invuln": 999}, 0.2)
sim.hold(1, 0x04, 1.6)                  # Q sobre a escada: sobe
sim.run(0.3)
check("escada sobe a plataforma (hero_y 160 -> 128)",
      sim.var("_hero_y") == 128,
      "hero_y=%d estado=%d" % (sim.var("_hero_y"),
      sim.var("_hero_state")))
# cavar: sobre a plataforma linha 8, areia na coluna 7
poke_hold(sim, {"_hero_x": 48, "_hero_y": 128, "_hero_state": 0, "_invuln": 999}, 0.2)
sim.press(5, 0x02, 0.2)                 # M = fogo cava a frente
sim.run(0.4)
check("fogo cava a areia a frente (buraco aberto)",
      sim.var("_digs_count") >= 1 and sim.var("_hole_count") >= 1,
      "cavadas=%d buracos=%d" % (sim.var("_digs_count"),
      sim.var("_hole_count")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa: camara 3 com heroi na galeria
poke_hold(sim, {"_screen_no": 2}, 0.2)
sim.run(0.6)
best = (0, None)
for _ in range(20):
    sim.run(0.02)
    yellow = sim.colors()[1]
    if yellow > best[0]:
        best = (yellow, bytes(sim.m.memory[0x8000:0x8000 + 6144]))

class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3

save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: tesouro
sim2 = start_keyboard()
poke_hold(sim2, {"_hero_x": 24, "_hero_y": 32}, 0.3)
sim2.run(0.5)
check("tesouro pontua (+250)",
      sim2.var("_treasures_found") == 1 and sim2.varu("_score") >= 250,
      "tesouros=%d pontos=%d" % (sim2.var("_treasures_found"),
      sim2.varu("_score")))

# ---------- cenario 3: chave + tesouros abrem a porta
sim3 = start_keyboard()
poke_hold(sim3, {"_has_key": 1, "_treasures_found": 3,
                 "_hero_x": 88, "_hero_y": 32}, 0.3)
sim3.run(5)
check("porta com chave e tesouros avanca a camara",
      sim3.var("_screen_no") == 1 and sim3.var("_screens_cleared") == 1
      and sim3.varu("_score") >= 500,
      "camara=%d vencidas=%d pontos=%d" % (sim3.var("_screen_no"),
      sim3.var("_screens_cleared"), sim3.varu("_score")))

# ---------- cenario 4: mumia mata
sim4 = start_keyboard()
poke_hold(sim4, {"_hero_x": 56, "_hero_y": 96, "_invuln": 0}, 0.3)
sim4.run(5)
check("mumia mata e renasce no inicio da camara",
      sim4.var("_lives") == 2 and sim4.var("_deaths_count") == 1
      and sim4.var("_hero_y") == 160,
      "vidas=%d mortes=%d pos=(%d,%d)" % (sim4.var("_lives"),
      sim4.var("_deaths_count"), sim4.var("_hero_x"),
      sim4.var("_hero_y")))

# ---------- cenario 5: espinhos matam
sim5 = start_keyboard()
poke_hold(sim5, {"_hero_x": 96, "_hero_y": 160, "_invuln": 0}, 0.3)
sim5.run(5)
check("espinhos matam e perde vida",
      sim5.var("_lives") == 2 and sim5.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim5.var("_lives"),
      sim5.var("_deaths_count")))

# ---------- cenario 6: o ar acaba
sim6 = start_keyboard()
poke_hold(sim6, {"_time_left": 1}, 0.2)
sim6.run(5)
check("ar zerado mata e perde vida",
      sim6.var("_lives") == 2 and sim6.var("_deaths_count") == 1,
      "vidas=%d mortes=%d ar=%d" % (sim6.var("_lives"),
      sim6.var("_deaths_count"), sim6.var("_time_left")))

# ---------- cenario 7: game over e recomeco
sim7 = start_keyboard()
sim7.poke("_lives", 1)
poke_hold(sim7, {"_hero_x": 96, "_hero_y": 160, "_invuln": 0}, 0.3)
sim7.run(5)
check("perder a ultima vida encerra o jogo",
      sim7.var("_lives") == 0 and sim7.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim7.var("_lives"),
      sim7.var("_deaths_count")))
sim7.press(5, 0x02)
sim7.run(0.5)
sim7.press(5, 0x02)
sim7.run(2.5)
check("fogo apos o fim recomeca com 3 vidas",
      sim7.var("_lives") == 3 and sim7.varu("_score") == 0,
      "vidas=%d pontos=%d" % (sim7.var("_lives"),
      sim7.varu("_score")))

# ---------- cenario 8: fogo do joystick comeca
sim8 = Sim()
sim8.run(2)
sim8.press(1, 0x20)                     # fogo / tecla 9
sim8.run(2.5)
check("fogo comeca no modo joystick",
      sim8.var("_control_joystick_mode") == 1
      and sim8.var("_lives") == 3)
x0 = sim8.var("_hero_x")
sim8.hold(1, 0x10, 0.8)                 # joystick direita
check("joystick direita corre", sim8.var("_hero_x") >= x0 + 8,
      "hero_x %d -> %d" % (x0, sim8.var("_hero_x")))
sim8.run(0.3)
jumps0 = sim8.var("_jumps_count")
sim8.press(1, 0x02, 0.2)                # joystick cima pula
sim8.run(0.8)
check("joystick cima pula fora da escada",
      sim8.var("_jumps_count") > jumps0,
      "pulos=%d" % sim8.var("_jumps_count"))
poke_hold(sim8, {"_hero_x": 88, "_hero_y": 128, "_hero_state": 0, "_invuln": 999}, 0.2)
sim8.hold(1, 0x04, 1.6)                 # joystick baixo (bit Q)
sim8.run(0.3)
check("joystick baixo desce a escada no modo joystick",
      sim8.var("_hero_y") == 160,
      "hero_y=%d estado=%d" % (sim8.var("_hero_y"),
      sim8.var("_hero_state")))
check("nao travou (halted=False)", not sim8.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
