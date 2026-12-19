#!/usr/bin/env python3
"""Smoke test do binario do JINTORI GAME num emulador Z80 generico.

Mesmo harness dos portes anteriores: binario em 0x0100, entrada
0x0200 (gaming/TLOAD), AY simulado impondo a direcao do reg7
(comecando errada de proposito), IRQ de 368 Hz, VRAM CG6 em
0x8000. Variaveis lidas pelos enderecos do .map.

Matriz (bits ativos em 0): Y1 (0xFD): A=01 I/joy-sobe=02
Q/joy-desce=04 Y/joy-esq=08 1/joy-dir=10 9/fogo=20;
Y0 (0xFE): P=04  Y5 (0xDF): M=02  Y7 (0x7F): O=02
Y4 (0xEF): espaco=08

Cenarios: titulo; M comeca e Q vira deixando rastro; fechar
retangulo captura area e pontua; bater no territorio da CPU
perde vida e renasce; CPU fecha area e pinta percentual;
meta vencida sobe a fase com 2 CPUs mais rapidas; CPU
encurralada morre e da bonus; game over e recomeco; fogo do
joystick comeca e vira para cima/direita.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "jintori"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/jintori-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_player_x", "_player_y", "_player_dir",
             "_player_trail_len", "_cpu_x", "_cpu_y", "_cpu_count",
             "_cpu_speed", "_score", "_lives", "_level_no",
             "_player_pct", "_cpu_pct", "_target_pct",
             "_deaths_count", "_captures_count",
             "_cpu_captures_count", "_cpu_deaths",
             "_phases_cleared", "_grid",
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
    sim.run(4)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(1.5)                        # desenho do campo + largada
    return sim


def set_cell(sim, x, y, value):
    sim.m.memory[symbols["_grid"] + y * 32 + x] = value


def setup_capture(sim):
    # rastro em U encostado no territorio: interior 5x3 cercado
    for x in range(4, 11):
        set_cell(sim, x, 18, 3)         # C_PTRAIL
    for y in range(19, 23):
        set_cell(sim, 10, y, 3)
    for x in range(4, 10):
        set_cell(sim, x, 22, 3)
    poke_hold(sim, {"_player_x": 4, "_player_y": 22,
                    "_player_dir": 2, "_player_trail_len": 17}, 0.2)


# ---------- cenario 1: titulo e partida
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
check("titulo desenhado (verde/vermelho/azul/amarelo)",
      sim.colors()[0] > 1500 and sim.colors()[3] > 1000
      and sim.colors()[2] > 3000 and sim.colors()[1] > 800,
      str(sim.colors()))
save_images(sim, "/tmp/jintori-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(1.5)
check("M comeca: 0 pts, 3 vidas, fase 1, 1 CPU, meta 40%",
      sim.var("_control_joystick_mode") == 0
      and sim.varu("_score") == 0 and sim.var("_lives") == 3
      and sim.var("_level_no") == 1 and sim.var("_cpu_count") == 1
      and sim.var("_target_pct") == 40,
      "vidas=%d fase=%d meta=%d" % (sim.var("_lives"),
      sim.var("_level_no"), sim.var("_target_pct")))
check("percentuais iniciais 10% x 10%",
      sim.var("_player_pct") == 10 and sim.var("_cpu_pct") == 10,
      "voce=%d cpu=%d" % (sim.var("_player_pct"),
      sim.var("_cpu_pct")))
check("campo CG6 desenhado (4 cores)",
      sim.colors()[0] > 1000 and sim.colors()[1] > 300
      and sim.colors()[2] > 8000 and sim.colors()[3] > 1000,
      str(sim.colors()))
y0 = sim.var("_player_y")
sim.hold(1, 0x04, 0.8)                  # Q vira para cima
check("Q vira para cima deixando rastro",
      sim.var("_player_y") <= y0 - 3
      and sim.var("_player_trail_len") >= 3,
      "y %d -> %d rastro=%d" % (y0, sim.var("_player_y"),
      sim.var("_player_trail_len")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: retangulo do jogador + rastro da CPU
sim.hold(0, 0x04, 0.8)                  # P direita
sim.hold(1, 0x01, 0.8)                  # A baixo
sim.run(1.5)
best = (0, None)
for _ in range(20):
    sim.run(0.02)
    painted = sim.colors()[0] + sim.colors()[3]
    if painted > best[0]:
        best = (painted, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: fechar retangulo captura e pontua
sim2 = start_keyboard()
setup_capture(sim2)
sim2.run(0.3)                           # entra no territorio: captura
sim2.hold(1, 0x04, 0.6)                 # vira p/ cima dentro da base
sim2.run(0.3)
check("fechar a area pinta e pontua (+320)",
      sim2.var("_captures_count") >= 1
      and sim2.varu("_score") >= 320
      and sim2.var("_player_pct") >= 12
      and sim2.var("_lives") == 3,
      "capturas=%d pontos=%d voce=%d%%" % (
      sim2.var("_captures_count"), sim2.varu("_score"),
      sim2.var("_player_pct")))

# ---------- cenario 3: bater perde vida e renasce
sim3 = start_keyboard()
poke_hold(sim3, {"_player_x": 26, "_player_y": 10,
                 "_player_dir": 0, "_player_trail_len": 5}, 0.2)
sim3.run(2.2)
check("bater no territorio da CPU perde vida e renasce na base",
      sim3.var("_lives") == 2 and sim3.var("_deaths_count") == 1
      and sim3.var("_player_x") <= 12,
      "vidas=%d mortes=%d x=%d" % (sim3.var("_lives"),
      sim3.var("_deaths_count"), sim3.var("_player_x")))

# ---------- cenario 4: CPU fecha area e pinta percentual
sim4 = start_keyboard()
for _ in range(40):
    if sim4.var("_cpu_captures_count") >= 1:
        break
    poke_hold(sim4, {"_player_x": 2, "_player_y": 20,
                     "_player_dir": 0}, 0.25)
check("CPU fecha area e sobe o percentual dela",
      sim4.var("_cpu_captures_count") >= 1
      and sim4.var("_cpu_pct") > 10,
      "capturas CPU=%d cpu=%d%%" % (
      sim4.var("_cpu_captures_count"), sim4.var("_cpu_pct")))

# ---------- cenario 5: meta vencida, fase 2 com 2 CPUs rapidas
sim5 = start_keyboard()
speed1 = sim5.var("_cpu_speed")
for yy in range(2, 38):
    for xx in range(5, 21):
        set_cell(sim5, xx, yy, 1)       # quase tudo verde ja
setup_capture(sim5)
sim5.run(0.3)
sim5.hold(1, 0x04, 0.6)
sim5.run(3.5)
check("alcancar a meta vence a fase: fase 2, 2 CPUs, mais rapidas",
      sim5.var("_level_no") == 2 and sim5.var("_phases_cleared") == 1
      and sim5.var("_cpu_count") == 2
      and sim5.var("_cpu_speed") > speed1
      and sim5.var("_target_pct") == 45,
      "fase=%d cpus=%d velocidade %d -> %d meta=%d" % (
      sim5.var("_level_no"), sim5.var("_cpu_count"), speed1,
      sim5.var("_cpu_speed"), sim5.var("_target_pct")))

# ---------- cenario 6: CPU encurralada morre e da bonus
sim6 = start_keyboard()
set_cell(sim6, 2, 1, 3)
set_cell(sim6, 1, 2, 3)
poke_hold(sim6, {"_cpu_x": 1, "_cpu_y": 1}, 0.3)
sim6.run(0.5)
check("CPU encurralada morre e da bonus de 200",
      sim6.var("_cpu_deaths") >= 1 and sim6.varu("_score") >= 200,
      "mortes CPU=%d pontos=%d" % (sim6.var("_cpu_deaths"),
      sim6.varu("_score")))

# ---------- cenario 7: game over e recomeco
sim7 = start_keyboard()
sim7.poke("_lives", 1)
poke_hold(sim7, {"_player_x": 26, "_player_y": 10,
                 "_player_dir": 0, "_player_trail_len": 5}, 0.2)
sim7.run(3.5)
check("perder a ultima vida encerra o jogo",
      sim7.var("_lives") == 0 and sim7.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim7.var("_lives"),
      sim7.var("_deaths_count")))
sim7.press(5, 0x02)                     # M: volta ao titulo
sim7.run(0.5)
sim7.press(5, 0x02)                     # M: recomeca
sim7.run(1)
check("fogo apos o fim recomeca com 3 vidas na fase 1",
      sim7.var("_lives") == 3 and sim7.varu("_score") == 0
      and sim7.var("_level_no") == 1,
      "vidas=%d pontos=%d fase=%d" % (sim7.var("_lives"),
      sim7.varu("_score"), sim7.var("_level_no")))

# ---------- cenario 8: fogo do joystick comeca (modo joystick)
sim8 = Sim()
sim8.run(4)
sim8.press(1, 0x20)                     # fogo / tecla 9
sim8.run(1.5)
check("fogo comeca no modo joystick",
      sim8.var("_control_joystick_mode") == 1
      and sim8.var("_lives") == 3)
y0 = sim8.var("_player_y")
sim8.hold(1, 0x02, 0.8)                 # joystick cima
check("joystick cima vira para cima",
      sim8.var("_player_y") <= y0 - 3,
      "y %d -> %d" % (y0, sim8.var("_player_y")))
x0 = sim8.var("_player_x")
sim8.hold(1, 0x10, 0.8)                 # joystick direita
check("joystick direita vira para a direita",
      sim8.var("_player_x") >= x0 + 3,
      "x %d -> %d" % (x0, sim8.var("_player_x")))
check("nao travou (halted=False)", not sim8.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
