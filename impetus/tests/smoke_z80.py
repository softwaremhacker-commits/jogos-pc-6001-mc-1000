#!/usr/bin/env python3
"""Smoke test do IMPETUS MC-1000 (PL48) em emulador Z80 generico.
Sem BIOS: binario em 0x0100, entrada 0x0200 (gaming/TLOAD), AY e
porta 0x80 simulados, IRQ de 368 Hz, VRAM CG6 em 0x8000.
A simulacao impoe a direcao do reg7 (comeca errada de proposito).
Matriz: Y1 A=01 I=02 Q=04 Y=08 1=10 9/fogo=20; Y0 P=04;
Y5 M=02; Y7 O=02; Y4 espaco=08 (bomba)."""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "impetus"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/impetus-screen.ppm"
symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_ship_x", "_ship_y", "_score", "_lives", "_area_no",
             "_scroll_pos", "_area_pos", "_kills", "_ground_kills",
             "_bombs_dropped", "_shots_fired", "_deaths",
             "_areas_cleared", "_reticle_x", "_reticle_y",
             "_bomb_on", "_invuln", "_game_state", "_fortress_on",
             "_control_joystick_mode", "_ticks", "_en_on", "_en_x",
             "_en_y", "_en_type", "_en_hp", "_gt_on", "_gt_x",
             "_gt_y", "_gt_type", "_gt_hp"):
    if name not in symbols:
        print("SMOKE TEST: FALHOU (sem simbolo", name, "no .map)")
        sys.exit(1)


class Sim:
    def __init__(self):
        self.m = z80.Z80Machine()
        self.m.set_memory_block(0x0100, open(BIN, "rb").read())
        self.m.set_memory_block(0x0038, bytes([0xC3, 0x3B, 0x00, 0xED, 0x4D]))
        self.m.pc = 0x0200
        self.m.sp = 0x7FFF
        self.ay_reg = 0
        self.ay_regs = [0] * 16
        self.ay_regs[7] = 0xFF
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

    def poke_b(self, name, idx, value):
        self.m.memory[symbols[name] + idx] = value & 0xFF

    def poke_i(self, name, idx, value):
        addr = symbols[name] + idx * 2
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def get_b(self, name, idx):
        return self.m.memory[symbols[name] + idx]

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
    sim.run(6)                        # passa o PREPARE
    return sim


def set_enemy(sim, idx, typ, x, y, hp):
    sim.poke_b("_en_type", idx, typ)
    sim.poke_i("_en_x", idx, x)
    sim.poke_i("_en_y", idx, y)
    sim.poke_b("_en_hp", idx, hp)
    sim.poke_b("_en_on", idx, 1)


def set_ground(sim, idx, typ, x, y, hp):
    sim.poke_b("_gt_type", idx, typ)
    sim.poke_i("_gt_x", idx, x)
    sim.poke_i("_gt_y", idx, y)
    sim.poke_b("_gt_hp", idx, hp)
    sim.poke_b("_gt_on", idx, 1)


# ---------- cenario 1: titulo
sim = Sim()
sim.run(4)
check("video CG6 (porta 0x80=0x98, CSS=0)", sim.video_mode == 0x98,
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
check("titulo desenhado (campo verde + rio azul + painel)",
      sim.colors()[0] > 5000 and sim.colors()[2] > 1500
      and sim.colors()[1] > 500, str(sim.colors()))
save_images(sim, "/tmp/impetus-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)
sim.run(6)
check("M comeca no modo teclado: 3 vidas, area 1, jogando",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_lives") == 3 and sim.var("_area_no") == 0
      and sim.var("_game_state") == 1,
      "vidas=%d estado=%d" % (sim.var("_lives"),
                              sim.var("_game_state")))
check("mira a frente da nave (reticle = ship - 38)",
      sim.var("_reticle_x") == sim.var("_ship_x")
      and sim.var("_reticle_y") == sim.var("_ship_y") - 38,
      "mira=(%d,%d) nave=(%d,%d)" % (sim.var("_reticle_x"),
      sim.var("_reticle_y"), sim.var("_ship_x"), sim.var("_ship_y")))
scroll0 = sim.varu("_scroll_pos")
sim.run(2)
check("terreno rola (scroll_pos avanca)",
      sim.varu("_scroll_pos") > scroll0 + 20,
      "%d -> %d" % (scroll0, sim.varu("_scroll_pos")))
# previa de jogo: melhor quadro de uma janela
poke_hold(sim, {"_invuln": 900}, 0.2)
best = (0, None)
for _ in range(30):
    sim.run(0.05)
    ship_px = sum(1 for yy in range(164, 172)
                  for xx in range(58, 70) if sim.pixel(xx, yy) == 1)
    red = sim.colors()[3] + ship_px * 1000
    if red > best[0]:
        best = (red, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")
poke_hold(sim, {"_invuln": 500}, 0.2)
x0 = sim.var("_ship_x")
sim.hold(0, 0x04, 0.8)                  # P direita
check("P move para a direita", sim.var("_ship_x") >= x0 + 8,
      "ship_x %d -> %d" % (x0, sim.var("_ship_x")))
y0 = sim.var("_ship_y")
sim.hold(1, 0x04, 0.6)                  # Q sobe (teclado)
check("Q sobe no modo teclado (sem cancelar)",
      sim.var("_ship_y") <= y0 - 8,
      "ship_y %d -> %d" % (y0, sim.var("_ship_y")))
sim.hold(1, 0x01, 0.6)                  # A desce
check("A desce", sim.var("_ship_y") >= y0 - 12,
      "ship_y=%d" % sim.var("_ship_y"))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: tiro mata aereo, nao mata solo
sim2 = start_keyboard()
poke_hold(sim2, {"_ship_x": 58, "_ship_y": 164, "_invuln": 500}, 0.2)
set_enemy(sim2, 0, 0, 58, 120, 1)
sim2.hold(5, 0x02, 1.0)                 # M atira
sim2.run(0.5)
check("tiro (M) derruba drone e pontua",
      sim2.var("_kills") >= 1 and sim2.varu("_score") >= 100
      and sim2.var("_shots_fired") >= 1,
      "abates=%d pontos=%d tiros=%d" % (sim2.var("_kills"),
      sim2.varu("_score"), sim2.var("_shots_fired")))
set_ground(sim2, 0, 0, 58, 130, 1)
sim2.hold(5, 0x02, 0.8)
check("tiro NAO destroi alvo de solo (so bomba)",
      sim2.get_b("_gt_on", 0) == 1
      and sim2.var("_ground_kills") == 0,
      "solo=%d" % sim2.var("_ground_kills"))

# ---------- cenario 3: bomba na mira destroi solo
sim3 = start_keyboard()
poke_hold(sim3, {"_ship_x": 58, "_ship_y": 164, "_invuln": 500}, 0.2)
set_ground(sim3, 0, 0, sim3.var("_reticle_x"),
           sim3.var("_reticle_y"), 1)
sim3.press(4, 0x08, 0.2)                # espaco = bomba
sim3.run(1.2)
check("bomba (espaco) cai na mira e destroi o tanque",
      sim3.var("_bombs_dropped") >= 1
      and sim3.var("_ground_kills") >= 1
      and sim3.varu("_score") >= 150,
      "bombas=%d solo=%d pontos=%d" % (sim3.var("_bombs_dropped"),
      sim3.var("_ground_kills"), sim3.varu("_score")))

# ---------- cenario 4: fortaleza no fim da area
sim4 = start_keyboard()
poke_hold(sim4, {"_ship_x": 58, "_ship_y": 164, "_invuln": 900,
                 "_area_pos": 996}, 0.2)
sim4.run(1.5)
check("fortaleza surge no fim da area",
      sim4.var("_fortress_on") == 1,
      "fortaleza=%d area_pos=%d" % (sim4.var("_fortress_on"),
                                    sim4.varu("_area_pos")))
core = -1
for i in range(10):
    if sim4.get_b("_gt_on", i) and sim4.get_b("_gt_type", i) == 6:
        core = i
check("nucleo da fortaleza presente", core >= 0, "idx=%d" % core)
if core >= 0:
    sim4.poke_b("_gt_hp", core, 1)
    sim4.poke_i("_gt_x", core, sim4.var("_reticle_x"))
    sim4.poke_i("_gt_y", core, sim4.var("_reticle_y"))
    sim4.press(4, 0x08, 0.2)
    sim4.run(1.2)
    check("bombardear o nucleo vence a area",
          sim4.var("_areas_cleared") == 1
          and sim4.var("_game_state") == 3,
          "vencidas=%d estado=%d pontos=%d"
          % (sim4.var("_areas_cleared"), sim4.var("_game_state"),
             sim4.varu("_score")))
    sim4.run(4)
    check("avanca para a area 2 (deserto)",
          sim4.var("_area_no") == 1 and sim4.var("_game_state") == 1,
          "area=%d estado=%d" % (sim4.var("_area_no"),
                                 sim4.var("_game_state")))

# ---------- cenario 5: morte, renascimento, game over, recomeco
sim5 = start_keyboard()
poke_hold(sim5, {"_ship_x": 58, "_ship_y": 164, "_invuln": 0}, 0.2)
set_enemy(sim5, 0, 0, 58, 164, 1)
sim5.run(1)
check("colisao com inimigo perde vida",
      sim5.var("_lives") == 2 and sim5.var("_deaths") == 1,
      "vidas=%d mortes=%d" % (sim5.var("_lives"),
                              sim5.var("_deaths")))
sim5.run(3.5)
check("renasce jogando com invulnerabilidade",
      sim5.var("_game_state") == 1 and sim5.var("_lives") == 2,
      "estado=%d" % sim5.var("_game_state"))
sim5.poke("_lives", 1)
poke_hold(sim5, {"_invuln": 0}, 0.2)
set_enemy(sim5, 0, 0, sim5.var("_ship_x"), sim5.var("_ship_y"), 1)
sim5.run(4)
check("perder a ultima vida encerra o jogo",
      sim5.var("_lives") == 0 and sim5.var("_game_state") == 4,
      "vidas=%d estado=%d" % (sim5.var("_lives"),
                              sim5.var("_game_state")))
sim5.run(2)
sim5.press(5, 0x02, 0.5)                # M: volta ao titulo
sim5.run(4)
sim5.press(5, 0x02, 0.5)                # M: recomeca
sim5.run(6)
check("fogo apos o fim recomeca com 3 vidas",
      sim5.var("_lives") == 3 and sim5.var("_game_state") == 1,
      "vidas=%d estado=%d" % (sim5.var("_lives"),
                              sim5.var("_game_state")))

# ---------- cenario 6: fogo do joystick (tiro + bomba juntos)
sim6 = Sim()
sim6.run(4)
sim6.press(1, 0x20)                     # fogo / tecla 9
sim6.run(6)
check("fogo comeca no modo joystick",
      sim6.var("_control_joystick_mode") == 1
      and sim6.var("_lives") == 3
      and sim6.var("_game_state") == 1)
x0 = sim6.var("_ship_x")
sim6.hold(1, 0x10, 0.8)                 # joystick direita
check("joystick direita move", sim6.var("_ship_x") >= x0 + 8,
      "ship_x %d -> %d" % (x0, sim6.var("_ship_x")))
y0 = sim6.var("_ship_y")
sim6.hold(1, 0x02, 0.6)                 # joystick cima
check("joystick cima sobe", sim6.var("_ship_y") <= y0 - 8,
      "ship_y %d -> %d" % (y0, sim6.var("_ship_y")))
sim6.hold(1, 0x04, 0.6)                 # joystick baixo (bit Q)
check("joystick baixo desce no modo joystick",
      sim6.var("_ship_y") >= y0 - 4,
      "ship_y=%d" % sim6.var("_ship_y"))
sim6.hold(1, 0x20, 0.8)                 # fogo: tiro e bomba
sim6.run(0.5)
check("fogo do joystick atira E solta bomba (um botao)",
      sim6.var("_shots_fired") >= 1
      and sim6.var("_bombs_dropped") >= 1,
      "tiros=%d bombas=%d" % (sim6.var("_shots_fired"),
                              sim6.var("_bombs_dropped")))
check("sem violacao de direcao do AY no jogo",
      sim6.direction_violations == 0, str(sim6.direction_violations))
check("nao travou (halted=False)", not sim6.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
