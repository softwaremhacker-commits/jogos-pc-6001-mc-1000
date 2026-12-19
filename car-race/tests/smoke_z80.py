#!/usr/bin/env python3
"""Smoke test do CAR RACE MC-1000 em emulador Z80 generico.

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

Cenarios: titulo; M comeca (teclado), Q acelera limitado pela
1a marcha, M sobe marcha e libera velocidade, A freia e desce
marcha, P/O volante continuo; curva deriva o carro, grama
segura; ultrapassagem sobe posicao; colisoes; completar volta
da tempo; completar 3 voltas vence; fogo comeca no joystick
(cima acelera, fogo sobe marcha, direita volante, baixo
freia/desce marcha).
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "car-race"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/car-race-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_player_x", "_speed", "_gear", "_lap",
             "_position", "_curve_val", "_offroad", "_won",
             "_score", "_lives", "_time_sec", "_distance_m",
             "_lap_dist_m", "_overtakes", "_crashes",
             "_invuln_frames", "_scroll_off", "_rival_rel",
             "_rival_y", "_rival_on", "_rival_speed",
             "_obs_rel", "_obs_y", "_obs_on", "_obs_type",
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


def snapshot(sim, ppm, png):
    best = (0, None)
    for _ in range(24):
        sim.run(0.03)
        red = sim.colors()[3]
        if red > best[0]:
            best = (red, bytes(sim.m.memory[0x8000:0x8000 + 6144]))

    class Snap:
        def pixel(self, x, y):
            b = best[1][y * 32 + (x >> 2)]
            return (b >> (6 - (x & 3) * 2)) & 3

    save_images(Snap(), ppm, png)
    print(png, "atualizado")


# ---------- cenario 1: titulo, M comeca, marchas e volante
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
snapshot(sim, "/tmp/car-race-title.ppm", "preview-title.png")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no teclado: volta 1, 1a marcha, pos 12, parado",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_lap") == 1 and sim.var("_gear") == 1
      and sim.var("_position") == 12 and sim.var("_lives") == 3
      and 56 <= sim.var("_time_sec") <= 60
      and sim.var("_speed") == 0,
      "volta=%d marcha=%d pos=%d vidas=%d tempo=%d vel=%d" % (
          sim.var("_lap"), sim.var("_gear"), sim.var("_position"),
          sim.var("_lives"), sim.var("_time_sec"), sim.var("_speed")))
check("pista curva CG6 desenhada (verde+azul+amarelo+vermelho)",
      sim.colors()[0] > 1500 and sim.colors()[2] > 4000
      and sim.colors()[1] > 500 and sim.colors()[3] > 200,
      str(sim.colors()))
sim.poke("_invuln_frames", 900)
sim.hold(1, 0x04, 1.6)                  # Q acelera (teclado)
check("Q acelera mas a 1a marcha limita a velocidade",
      3 <= sim.var("_speed") <= 4
      and sim.varu("_distance_m") > 5,
      "vel=%d dist=%d" % (sim.var("_speed"),
                          sim.varu("_distance_m")))
sim.press(5, 0x02, 0.2)                 # M sobe para a 2a
check("M sobe a marcha", sim.var("_gear") == 2,
      "marcha=%d" % sim.var("_gear"))
sim.hold(1, 0x04, 1.4)                  # Q de novo
check("2a marcha libera velocidade maior",
      sim.var("_speed") >= 6, "vel=%d" % sim.var("_speed"))
v_fast = sim.var("_speed")
sim.hold(1, 0x01, 0.9)                  # A freia (e desce marcha)
check("A freia e desce a marcha",
      sim.var("_speed") <= v_fast - 3 and sim.var("_gear") == 1,
      "vel %d -> %d marcha=%d" % (v_fast, sim.var("_speed"),
                                  sim.var("_gear")))
sim.poke("_speed", 8)
sim.poke("_gear", 3)
x0 = sim.var("_player_x")
sim.hold(0, 0x04, 0.5)                  # P: volante p/ direita
check("P vira o volante para a direita (continuo)",
      sim.var("_player_x") >= x0 + 8,
      "x %d -> %d" % (x0, sim.var("_player_x")))
x1 = sim.var("_player_x")
sim.hold(7, 0x02, 0.5)                  # O: volante p/ esquerda
check("O vira o volante para a esquerda",
      sim.var("_player_x") <= x1 - 8,
      "x %d -> %d" % (x1, sim.var("_player_x")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: curva, rivais e cone, jogador em velocidade
sim.poke("_invuln_frames", 900)
sim.poke("_scroll_off", 64)
sim.poke("_speed", 12)
sim.poke("_gear", 4)
sim.poke("_player_x", 70)
poke_arr(sim, "_rival_on", 0, 1)
poke_arr(sim, "_rival_rel", 0, -18)
poke_arr(sim, "_rival_y", 0, 64)
poke_arr(sim, "_rival_on", 1, 1)
poke_arr(sim, "_rival_rel", 1, 18)
poke_arr(sim, "_rival_y", 1, 104)
poke_arr(sim, "_obs_on", 0, 1)
poke_arr(sim, "_obs_rel", 0, 6)
poke_arr(sim, "_obs_y", 0, 40)
poke_arr(sim, "_obs_type", 0, 0)
sim.pressed[1] = 0x04                   # Q acelerando
sim.run(0.7)
sim.pressed[1] = 0
sim.poke("_invuln_frames", 0)
snapshot(sim, PPM, "preview.png")

# ---------- cenario 2: curva deriva, grama segura
sim2 = start_keyboard()
sim2.poke("_invuln_frames", 900)
sim2.poke("_scroll_off", 0)             # curva forte p/ direita
sim2.poke("_speed", 12)
sim2.poke("_gear", 4)
sim2.poke("_player_x", 57)
sim2.hold(1, 0x04, 0.6)                 # Q sem virar o volante
check("curva a frente detectada e deriva o carro p/ fora",
      sim2.var("_curve_val") > 0 and sim2.var("_player_x") < 57,
      "curva=%d x=57 -> %d" % (sim2.var("_curve_val"),
                               sim2.var("_player_x")))
sim2.poke("_player_x", 2)               # joga na grama
sim2.poke("_speed", 12)
sim2.hold(1, 0x04, 0.8)
check("fora da pista (grama) segura a velocidade",
      sim2.var("_offroad") == 1 and sim2.var("_speed") <= 6,
      "offroad=%d vel=%d" % (sim2.var("_offroad"),
                             sim2.var("_speed")))

# ---------- cenario 3: ultrapassagem sobe posicao
sim3 = start_keyboard()
sim3.poke("_invuln_frames", 900)
sim3.poke("_speed", 12)
sim3.poke("_gear", 4)
poke_arr(sim3, "_rival_on", 0, 1)
poke_arr(sim3, "_rival_rel", 0, -18)
poke_arr(sim3, "_rival_y", 0, 116)
poke_arr(sim3, "_rival_speed", 0, 3)
score0 = sim3.varu("_score")
sim3.hold(1, 0x04, 1.6)
check("ultrapassar rival vale pontos e sobe posicao",
      sim3.var("_overtakes") >= 1 and sim3.var("_position") < 12
      and sim3.varu("_score") >= score0 + 150,
      "ultrapassagens=%d pos=%d pontos %d -> %d" % (
          sim3.var("_overtakes"), sim3.var("_position"),
          score0, sim3.varu("_score")))

# ---------- cenario 4: colisoes (rival = vida, obstaculo = velocidade)
sim4 = start_keyboard()
sim4.poke("_speed", 9)
sim4.poke("_gear", 3)
sim4.poke("_invuln_frames", 0)
sim4.poke("_scroll_off", 0)
sim4.poke("_player_x", 57)
poke_arr(sim4, "_rival_on", 0, 1)
poke_arr(sim4, "_rival_rel", 0, 0)      # mesma linha do jogador
poke_arr(sim4, "_rival_y", 0, 152)
poke_arr(sim4, "_rival_speed", 0, 4)
sim4.run(0.6)
check("colidir com rival perde vida, velocidade e marcha",
      sim4.var("_lives") == 2 and sim4.var("_crashes") >= 1
      and sim4.var("_speed") <= 2 and sim4.var("_gear") == 1,
      "vidas=%d batidas=%d vel=%d marcha=%d" % (
          sim4.var("_lives"), sim4.var("_crashes"),
          sim4.var("_speed"), sim4.var("_gear")))
sim4.poke("_invuln_frames", 0)
sim4.poke("_speed", 9)
sim4.poke("_gear", 3)
sim4.poke("_scroll_off", 0)
sim4.poke("_player_x", 57)
poke_arr(sim4, "_obs_on", 0, 1)
poke_arr(sim4, "_obs_rel", 0, 0)
poke_arr(sim4, "_obs_y", 0, 156)
poke_arr(sim4, "_obs_type", 0, 0)       # cone
sim4.run(0.6)
check("bater em obstaculo perde velocidade, nao vida",
      sim4.var("_lives") == 2 and sim4.var("_crashes") >= 2
      and sim4.var("_speed") <= 4,
      "vidas=%d batidas=%d vel=%d" % (sim4.var("_lives"),
      sim4.var("_crashes"), sim4.var("_speed")))

# ---------- cenario 5: completar volta da tempo; 3 voltas vence
sim5 = start_keyboard()
sim5.poke("_invuln_frames", 900)
sim5.poke("_lap_dist_m", 1785)
sim5.poke("_speed", 12)
sim5.poke("_gear", 4)
sim5.hold(1, 0x04, 1.2)
check("completar a volta avanca e da tempo",
      sim5.var("_lap") == 2 and sim5.var("_time_sec") > 85,
      "volta=%d tempo=%d dist=%d" % (sim5.var("_lap"),
      sim5.var("_time_sec"), sim5.varu("_distance_m")))
sim5.poke("_invuln_frames", 900)
sim5.poke("_lap", 3)
sim5.poke("_lap_dist_m", 1785)
sim5.poke("_speed", 12)
sim5.poke("_gear", 4)
sim5.hold(1, 0x04, 1.6)
check("completar a 3a volta vence a corrida",
      sim5.var("_won") == 1 and sim5.var("_lap") == 4,
      "won=%d volta=%d pontos=%d" % (sim5.var("_won"),
      sim5.var("_lap"), sim5.varu("_score")))

# ---------- cenario 6: fogo comeca no joystick
sim6 = Sim()
sim6.run(2)
sim6.press(1, 0x20)                     # fogo / tecla 9
sim6.run(0.5)
check("fogo comeca no modo joystick",
      sim6.var("_control_joystick_mode") == 1
      and sim6.var("_lives") == 3 and sim6.var("_lap") == 1
      and sim6.var("_gear") == 1)
sim6.poke("_invuln_frames", 900)
sim6.hold(1, 0x02, 1.4)                 # joystick cima acelera
check("joystick cima acelera (limitado pela 1a marcha)",
      3 <= sim6.var("_speed") <= 4, "vel=%d" % sim6.var("_speed"))
sim6.press(1, 0x20, 0.2)                # fogo sobe marcha
check("fogo do joystick sobe a marcha", sim6.var("_gear") == 2,
      "marcha=%d" % sim6.var("_gear"))
sim6.hold(1, 0x02, 1.2)
check("joystick acelera mais na 2a marcha",
      sim6.var("_speed") >= 6, "vel=%d" % sim6.var("_speed"))
x6 = sim6.var("_player_x")
sim6.hold(1, 0x10, 0.5)                 # joystick direita
check("joystick direita vira o volante",
      sim6.var("_player_x") >= x6 + 8,
      "x %d -> %d" % (x6, sim6.var("_player_x")))
v6 = sim6.var("_speed")
sim6.hold(1, 0x04, 0.9)                 # joystick baixo freia
check("joystick baixo freia e desce marcha (sem cancelar)",
      sim6.var("_speed") <= v6 - 3 and sim6.var("_gear") == 1,
      "vel %d -> %d marcha=%d" % (v6, sim6.var("_speed"),
                                  sim6.var("_gear")))
check("nao travou (halted=False)", not sim6.m.halted)

ok_count = 0
for c in checks:
    if c:
        ok_count += 1
ok = ok_count == len(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (ok_count, len(checks)))
sys.exit(0 if ok else 1)
