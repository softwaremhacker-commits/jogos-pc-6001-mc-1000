#!/usr/bin/env python3
"""Smoke test do EGGY MC-1000 (PL48) num emulador Z80 generico.

Carrega o binario em 0x0100, entra em 0x0200 (gaming/TLOAD),
simula AY (reg7 comecando errado de proposito) e porta 0x80,
dispara IRQ de 368 Hz e confere a VRAM CG6. SP em 0x7FFF
(PL48: codigo/BSS abaixo de 0x8000, VRAM em 0x8000).
Matriz: Y1 A=01 I=02 Q=04 Y=08 1=10 9/fogo=20; Y0 P=04;
Y5 M=02; Y7 O=02; Y4 espaco=08.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "eggy"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/eggy-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_ena_x", "_ena_y", "_cam_x", "_stage_no", "_score",
             "_fuel", "_quota", "_collected", "_civilians",
             "_crouch_charge", "_grounded", "_jumps_count",
             "_shots_fired", "_harvests", "_transforms",
             "_stages_cleared", "_invuln", "_supply_x", "_supply_y",
             "_supply_on", "_zorum_x", "_zorum_on", "_zorum_state",
             "_human_x", "_human_on", "_drone_on", "_bullet_x",
             "_bullet_y", "_bullet_life",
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
        self.m.sp = 0x7FFF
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


def jump_and_fire(sim):
    sim.pressed[1] = 0x01               # A: agacha
    sim.run(0.6)
    sim.pressed[1] = 0                  # solta: pula
    sim.run(0.25)
    sim.press(5, 0x02, 0.15)            # M no ar: atira
    sim.run(1.2)


# ---------- cenario 1: titulo, M comeca, andar/agachar/pular/atirar
sim = Sim()
sim.run(3.5)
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
check("titulo desenhado (ceu azul + colinas + Ena amarela)",
      sim.colors()[2] > 6000 and sim.colors()[0] > 800
      and sim.colors()[1] > 500 and sim.colors()[3] > 300,
      str(sim.colors()))
save_images(sim, "/tmp/eggy-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: fase 1, cota 4, 4 civis, tanque cheio",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_stage_no") == 1 and sim.var("_quota") == 4
      and sim.var("_civilians") == 4 and sim.var("_fuel") > 950
      and sim.varu("_score") == 0,
      "fase=%d cota=%d civis=%d combustivel=%d" % (
          sim.var("_stage_no"), sim.var("_quota"),
          sim.var("_civilians"), sim.var("_fuel")))
check("planeta CG6 desenhado (4 cores presentes)",
      sim.colors()[0] > 500 and sim.colors()[1] > 300
      and sim.colors()[2] > 4000 and sim.colors()[3] > 500,
      str(sim.colors()))
x0 = sim.var("_ena_x")
cam0 = sim.var("_cam_x")
sim.hold(0, 0x04, 0.8)                  # P direita
check("P anda para a direita e a camera rola junto",
      sim.var("_ena_x") >= x0 + 10
      and sim.var("_cam_x") != cam0,
      "ena_x %d -> %d cam %d -> %d" % (x0, sim.var("_ena_x"),
      cam0, sim.var("_cam_x")))
sim.run(0.3)
sim.press(5, 0x02, 0.2)                 # M no chao: nao atira
check("fogo no chao nao atira (arma so no ar)",
      sim.var("_shots_fired") == 0,
      "tiros=%d" % sim.var("_shots_fired"))
charge = [0]
sim.pressed[1] = 0x01                   # A segura: agacha
sim.run(0.7, sample=lambda s: charge.__setitem__(
    0, max(charge[0], s.var("_crouch_charge"))))
check("segurar A agacha e carrega o pulo", charge[0] >= 8,
      "carga=%d" % charge[0])
sim.pressed[1] = 0                      # solta: pula
min_y = [sim.var("_ena_y")]
sim.run(0.35, sample=lambda s: min_y.__setitem__(
    0, min(min_y[0], s.var("_ena_y"))))
check("soltar pula alto (altura do tempo agachado)",
      sim.var("_jumps_count") >= 1 and min_y[0] <= 148 - 25,
      "pulos=%d ena_y min=%d" % (sim.var("_jumps_count"), min_y[0]))
sim.press(5, 0x02, 0.15)                # M no ar: atira diagonal
check("fogo no ar atira", sim.var("_shots_fired") >= 1,
      "tiros=%d" % sim.var("_shots_fired"))
sim.run(1.5)
check("pousa de volta no chao",
      sim.var("_grounded") == 1 and sim.var("_ena_y") == 148,
      "ena_y=%d" % sim.var("_ena_y"))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: suprimento caindo, Zorum e civil na tela
poke_hold(sim, {"_ena_x": 160, "_invuln": 500}, 0.2)
sim.run(1.0)                            # camera assenta
ex = sim.var("_ena_x")
poke_hold(sim, {"_supply_on": 1, "_supply_x": (ex + 34) & 511,
                "_supply_y": 66, "_zorum_on": 1,
                "_zorum_x": (ex - 34) & 511, "_zorum_state": 1,
                "_human_on": 1, "_human_x": (ex + 20) & 511,
                "_invuln": 500}, 0.2)
best = (0, None)
for _ in range(24):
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

# ---------- cenario 2: mundo gira (wrap) e suprimento recolhido
sim2 = start_keyboard()
poke_hold(sim2, {"_ena_x": 506, "_invuln": 500}, 0.2)
sim2.hold(0, 0x04, 0.6)                 # P: atravessa a emenda
check("mundo horizontal gira em loop (wrap 512)",
      sim2.var("_ena_x") < 100,
      "ena_x=%d" % sim2.var("_ena_x"))
sim2.run(0.3)
ex = sim2.var("_ena_x")
sim2.poke("_supply_on", 1); sim2.poke("_supply_x", ex)
sim2.poke("_supply_y", 140); sim2.poke("_invuln", 500)
sim2.run(0.5)
check("suprimento recolhido pontua e conta para a cota",
      sim2.var("_collected") == 1 and sim2.varu("_score") >= 200,
      "recolhidos=%d pontos=%d" % (sim2.var("_collected"),
      sim2.varu("_score")))

# ---------- cenario 3: Zorum atingido pisca e e colhido (combustivel)
sim3 = start_keyboard()
ex = sim3.var("_ena_x")
sim3.poke("_fuel", 500)
poke_hold(sim3, {"_zorum_on": 1, "_zorum_x": (ex + 42) & 511,
                 "_zorum_state": 1, "_invuln": 500}, 0.2)
zx = sim3.var("_zorum_x")
sim3.poke("_bullet_on", 1); sim3.poke("_bullet_x", (zx + 6) & 511)
sim3.poke("_bullet_y", 154); sim3.poke("_bullet_life", 40)
sim3.poke("_invuln", 500); sim3.run(0.4)
check("tiro deixa o Zorum piscando (colhivel)",
      sim3.var("_zorum_state") == 2,
      "estado=%d" % sim3.var("_zorum_state"))
sim3.poke("_fuel", 500)
sim3.hold(0, 0x04, 1.4)                 # anda por cima dele
check("colher o Zorum piscando repoe combustivel",
      sim3.var("_harvests") == 1 and sim3.var("_fuel") > 600,
      "colheitas=%d combustivel=%d" % (sim3.var("_harvests"),
      sim3.var("_fuel")))

# ---------- cenario 4: humano atingido vira Zorum
sim4 = start_keyboard()
ex = sim4.var("_ena_x")
poke_hold(sim4, {"_human_on": 1, "_human_x": (ex + 34) & 511,
                 "_invuln": 500}, 0.2)
hx = sim4.var("_human_x")
sim4.poke("_bullet_on", 1); sim4.poke("_bullet_x", (hx + 4) & 511)
sim4.poke("_bullet_y", 154); sim4.poke("_bullet_life", 40)
sim4.poke("_invuln", 500); sim4.run(0.4)
check("humano atingido vira Zorum e o civil se perde",
      sim4.var("_transforms") == 1 and sim4.var("_civilians") == 3
      and sim4.var("_human_on") == 0,
      "transformacoes=%d civis=%d" % (sim4.var("_transforms"),
      sim4.var("_civilians")))

# ---------- cenario 5: contato com Zorum ativo tira combustivel
sim5 = start_keyboard()
ex = sim5.var("_ena_x")
sim5.poke("_fuel", 800)
poke_hold(sim5, {"_zorum_on": 1, "_zorum_x": ex,
                 "_zorum_state": 1, "_invuln": 0}, 0.3)
sim5.run(0.4)
check("contato com Zorum ativo tira combustivel (vida)",
      sim5.var("_fuel") < 760,
      "combustivel=%d" % sim5.var("_fuel"))

# ---------- cenario 6: cota cumprida passa de fase com bonus
sim6 = start_keyboard()
sim6.poke("_collected", sim6.var("_quota") - 1)
ex = sim6.var("_ena_x")
sim6.poke("_supply_on", 1); sim6.poke("_supply_x", ex)
sim6.poke("_supply_y", 140); sim6.poke("_invuln", 500)
sim6.run(4.5)
check("cota cumprida: bonus e fase 2",
      sim6.var("_stage_no") == 2 and sim6.var("_stages_cleared") == 1
      and sim6.varu("_score") >= 500,
      "fase=%d pontos=%d" % (sim6.var("_stage_no"),
      sim6.varu("_score")))

# ---------- cenario 7: combustivel acaba, fim de jogo e recomeco
sim7 = start_keyboard()
sim7.poke("_fuel", 2)
sim7.run(3.5)
check("combustivel zerado encerra o jogo",
      sim7.var("_fuel") == 0,
      "combustivel=%d" % sim7.var("_fuel"))
sim7.press(5, 0x02)                     # M: volta ao titulo
sim7.run(0.5)
sim7.press(5, 0x02)                     # M: recomeca
sim7.run(1)
check("fogo apos o fim recomeca na fase 1 com tanque cheio",
      sim7.var("_stage_no") == 1 and sim7.var("_fuel") > 900,
      "fase=%d combustivel=%d" % (sim7.var("_stage_no"),
      sim7.var("_fuel")))

# ---------- cenario 8: fogo do joystick comeca (modo joystick)
sim8 = Sim()
sim8.run(2)
sim8.press(1, 0x20)                     # fogo / tecla 9
sim8.run(0.5)
check("fogo comeca no modo joystick",
      sim8.var("_control_joystick_mode") == 1
      and sim8.var("_stage_no") == 1)
x0 = sim8.var("_ena_x")
sim8.hold(1, 0x10, 0.8)                 # joystick direita
check("joystick direita anda", sim8.var("_ena_x") >= x0 + 10,
      "ena_x %d -> %d" % (x0, sim8.var("_ena_x")))
sim8.run(0.3)
sim8.pressed[1] = 0x04                  # joystick baixo: agacha
sim8.run(0.7)
sim8.pressed[1] = 0                     # solta: pula
sim8.run(0.3)
check("joystick baixo agacha e soltar pula",
      sim8.var("_jumps_count") >= 1,
      "pulos=%d ena_y=%d" % (sim8.var("_jumps_count"),
      sim8.var("_ena_y")))
sim8.press(1, 0x20, 0.15)               # fogo no ar
check("fogo do joystick atira no ar",
      sim8.var("_shots_fired") >= 1,
      "tiros=%d" % sim8.var("_shots_fired"))
sim8.run(1.5)
check("nao travou (halted=False)", not sim8.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
