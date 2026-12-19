#!/usr/bin/env python3
"""Smoke test do PRO RACER MC-1000 em emulador Z80 generico.

Sem BIOS: binario em 0x0100, entrada 0x0200 (gaming/TLOAD),
AY-3-8910 e porta 0x80 simulados, IRQ de 368 Hz, VRAM CG6
conferida e variaveis lidas pelo .map. A simulacao do AY impoe
a direcao do reg7 (comeca errada de proposito, 0xFF): latch de
linha so com IOA saida, leitura so com IOB entrada.

Matriz (bits ativos em 0):
  Y1 (0xFD): A/freio=01 I/joy-cima=02 Q/joy-baixo=04
             Y/joy-esq=08 1/joy-dir=10 9/fogo=20
  Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
  Y4 (0xEF): espaco=08

Cenarios: titulo; M comeca (teclado), Q acelera, A freia,
P/O trocam de faixa; ultrapassagem pontua; colisao com rival
perde vida e velocidade, obstaculo so velocidade; avancar de
trecho da tempo e sobe a dificuldade; fogo comeca no joystick
(cima acelera, direita faixa, baixo freia).
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "pro-racer"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/pro-racer-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_player_x", "_player_lane", "_speed", "_score",
             "_lives", "_stage", "_time_sec", "_distance_m",
             "_stage_dist_m", "_overtakes", "_crashes",
             "_invuln_frames", "_rival_lane", "_rival_y",
             "_rival_on", "_rival_speed", "_obs_lane", "_obs_y",
             "_obs_on", "_obs_type",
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


def poke_arr(sim, name, idx, value):
    addr = symbols[name] + idx * 2
    sim.m.memory[addr] = value & 0xFF
    sim.m.memory[addr + 1] = (value >> 8) & 0xFF


def var_arr(sim, name, idx):
    addr = symbols[name] + idx * 2
    value = sim.m.memory[addr] | (sim.m.memory[addr + 1] << 8)
    return value - 0x10000 if value & 0x8000 else value


def start_keyboard():
    sim = Sim()
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim


# ---------- cenario 1: titulo, M comeca, acelerar/frear/faixa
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
check("titulo desenhado (grama verde, pista azul, carro vermelho)",
      sim.colors()[0] > 1500 and sim.colors()[2] > 6000
      and sim.colors()[3] > 300 and sim.colors()[1] > 300,
      str(sim.colors()))
best = (0, None)
for _ in range(24):
    sim.run(0.03)
    red = sim.colors()[3]
    if red > best[0]:
        best = (red, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class SnapT:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(SnapT(), "/tmp/pro-racer-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no teclado: trecho 1, 3 vidas, tempo 60, parado",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_stage") == 1 and sim.var("_lives") == 3
      and 56 <= sim.var("_time_sec") <= 60
      and sim.var("_speed") == 0 and sim.var("_player_lane") == 1,
      "trecho=%d vidas=%d tempo=%d vel=%d faixa=%d" % (
          sim.var("_stage"), sim.var("_lives"), sim.var("_time_sec"),
          sim.var("_speed"), sim.var("_player_lane")))
check("pista CG6 desenhada (verde+azul+amarelo+vermelho)",
      sim.colors()[0] > 1500 and sim.colors()[2] > 4000
      and sim.colors()[1] > 500 and sim.colors()[3] > 200,
      str(sim.colors()))
sim.hold(1, 0x04, 1.4)                  # Q acelera (teclado)
check("Q acelera e a distancia anda",
      sim.var("_speed") >= 6 and sim.varu("_distance_m") > 5,
      "vel=%d dist=%d" % (sim.var("_speed"),
                          sim.varu("_distance_m")))
v_fast = sim.var("_speed")
sim.hold(1, 0x01, 0.9)                  # A freia
check("A freia", sim.var("_speed") <= v_fast - 3,
      "vel %d -> %d" % (v_fast, sim.var("_speed")))
x0 = sim.var("_player_x")
sim.press(0, 0x04, 0.2)                 # P: faixa da direita
sim.run(0.5)
check("P troca para a faixa da direita",
      sim.var("_player_lane") == 2
      and sim.var("_player_x") >= x0 + 16,
      "faixa=%d x %d -> %d" % (sim.var("_player_lane"), x0,
                               sim.var("_player_x")))
sim.press(7, 0x02, 0.2)                 # O: volta
sim.run(0.5)
check("O troca para a faixa da esquerda",
      sim.var("_player_lane") == 1
      and sim.var("_player_x") <= x0 + 2,
      "faixa=%d x=%d" % (sim.var("_player_lane"),
                         sim.var("_player_x")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: rivais e cone na pista, jogador acelerando
sim.poke("_invuln_frames", 600)
sim.poke("_speed", 9)
poke_arr(sim, "_rival_on", 0, 1)
poke_arr(sim, "_rival_lane", 0, 0)
poke_arr(sim, "_rival_y", 0, 64)
poke_arr(sim, "_rival_on", 1, 1)
poke_arr(sim, "_rival_lane", 1, 3)
poke_arr(sim, "_rival_y", 1, 104)
poke_arr(sim, "_obs_on", 0, 1)
poke_arr(sim, "_obs_lane", 0, 2)
poke_arr(sim, "_obs_y", 0, 40)
poke_arr(sim, "_obs_type", 0, 0)
sim.pressed[1] = 0x04                   # Q acelerando
sim.run(0.9)
sim.pressed[1] = 0
best = (0, None)
for _ in range(24):
    sim.poke("_invuln_frames", 0)
    sim.run(0.03)
    red = sim.colors()[3]
    if red > best[0]:
        best = (red, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: ultrapassagem pontua
sim2 = start_keyboard()
sim2.poke("_invuln_frames", 900)
sim2.poke("_speed", 11)
poke_arr(sim2, "_rival_on", 0, 1)
poke_arr(sim2, "_rival_lane", 0, 0)
poke_arr(sim2, "_rival_y", 0, 116)
poke_arr(sim2, "_rival_speed", 0, 3)
score0 = sim2.varu("_score")
sim2.hold(1, 0x04, 1.6)                 # Q mantem a velocidade
check("ultrapassar rival vale pontos",
      sim2.var("_overtakes") >= 1
      and sim2.varu("_score") >= score0 + 100,
      "ultrapassagens=%d pontos %d -> %d" % (
          sim2.var("_overtakes"), score0, sim2.varu("_score")))

# ---------- cenario 3: colisoes (rival = vida, obstaculo = velocidade)
sim3 = start_keyboard()
sim3.poke("_speed", 9)
sim3.poke("_invuln_frames", 0)
poke_arr(sim3, "_rival_on", 0, 1)
poke_arr(sim3, "_rival_lane", 0, 1)     # mesma faixa do jogador
poke_arr(sim3, "_rival_y", 0, 152)
poke_arr(sim3, "_rival_speed", 0, 4)
sim3.run(0.6)
check("colidir com rival perde vida e velocidade",
      sim3.var("_lives") == 2 and sim3.var("_crashes") >= 1
      and sim3.var("_speed") <= 3,
      "vidas=%d batidas=%d vel=%d" % (sim3.var("_lives"),
      sim3.var("_crashes"), sim3.var("_speed")))
sim3.poke("_invuln_frames", 0)
sim3.poke("_speed", 9)
poke_arr(sim3, "_obs_on", 0, 1)
poke_arr(sim3, "_obs_lane", 0, 1)
poke_arr(sim3, "_obs_y", 0, 156)
poke_arr(sim3, "_obs_type", 0, 0)       # cone
sim3.run(0.6)
check("bater em obstaculo perde velocidade, nao vida",
      sim3.var("_lives") == 2 and sim3.var("_crashes") >= 2
      and sim3.var("_speed") <= 4,
      "vidas=%d batidas=%d vel=%d" % (sim3.var("_lives"),
      sim3.var("_crashes"), sim3.var("_speed")))

# ---------- cenario 4: avancar de trecho (tempo + dificuldade)
sim4 = start_keyboard()
sim4.poke("_invuln_frames", 900)
sim4.poke("_stage_dist_m", 985)
sim4.poke("_speed", 11)
sim4.hold(1, 0x04, 1.2)                 # Q ate fechar os 1000 m
check("completar o trecho avanca e da tempo",
      sim4.var("_stage") == 2 and sim4.var("_time_sec") > 62,
      "trecho=%d tempo=%d dist=%d" % (sim4.var("_stage"),
      sim4.var("_time_sec"), sim4.varu("_distance_m")))

# ---------- cenario 5: fogo comeca no joystick
sim5 = Sim()
sim5.run(2)
sim5.press(1, 0x20)                     # fogo / tecla 9
sim5.run(0.5)
check("fogo comeca no modo joystick",
      sim5.var("_control_joystick_mode") == 1
      and sim5.var("_lives") == 3 and sim5.var("_stage") == 1)
sim5.hold(1, 0x02, 1.2)                 # joystick cima acelera
check("joystick cima acelera", sim5.var("_speed") >= 5,
      "vel=%d" % sim5.var("_speed"))
sim5.press(1, 0x10, 0.2)                # joystick direita
sim5.run(0.5)
check("joystick direita troca de faixa",
      sim5.var("_player_lane") == 2,
      "faixa=%d x=%d" % (sim5.var("_player_lane"),
                         sim5.var("_player_x")))
v5 = sim5.var("_speed")
sim5.hold(1, 0x04, 0.9)                 # joystick baixo freia
check("joystick baixo freia (sem cancelar com o cima)",
      sim5.var("_speed") <= v5 - 3,
      "vel %d -> %d" % (v5, sim5.var("_speed")))
check("nao travou (halted=False)", not sim5.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
