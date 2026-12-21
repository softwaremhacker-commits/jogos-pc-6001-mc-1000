#!/usr/bin/env python3
"""Smoke test do TINY XEVIOUS (PL48) em emulador Z80 generico.

Carrega o binario gaming em 0x0100, entra em 0x0200, simula AY
(reg7 com direcao errada de proposito) e porta 0x80, dispara IRQ
de 368 Hz e confere VRAM CG6 e variaveis pelo .map.
Matriz: Y1 A=01 I/sobe=02 Q/desce=04 Y/esq=08 1/dir=10 9/fogo=20;
Y0 P=04; Y5 M=02; Y7 O=02; Y4 espaco=08 (bomba).
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "tiny-xevious"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/xevious-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_ship_x", "_ship_y", "_score", "_lives", "_area_no",
             "_scroll_dist", "_shots_fired", "_bombs_dropped",
             "_air_kills", "_ground_kills", "_deaths_count",
             "_sols_found", "_bosses_killed", "_boss_on", "_boss_x",
             "_boss_y", "_boss_hp", "_sight_lock", "_invuln",
             "_air_on", "_air_x", "_air_y", "_ground_on",
             "_ground_x", "_ground_y", "_control_joystick_mode",
             "_ticks"):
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
        self.m.sp = 0x7FFF  # PL48: pilha abaixo da VRAM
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
    sim.run(0.5)
    return sim


# ---------- cenario 1: titulo, M comeca, movimento e rolagem
sim = Sim()
sim.run(4)
check("video CG6 (porta 0x80=0x98, CSS=0)",
      sim.video_mode == 0x98, hex(sim.video_mode or 0))
check("reg7 configurado no titulo (IOA saida, IOB entrada)",
      (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
check("sem violacao de direcao do AY",
      sim.direction_violations == 0, str(sim.direction_violations))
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
check("titulo desenhado (paineis azuis, terra verde, amarelo)",
      sim.colors()[0] > 3000 and sim.colors()[2] > 8000
      and sim.colors()[1] > 800 and sim.colors()[3] > 100,
      str(sim.colors()))
save_images(sim, "/tmp/xevious-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: 0 pts, 3 vidas, area 1",
      sim.var("_control_joystick_mode") == 0
      and sim.varu("_score") == 0 and sim.var("_lives") == 3
      and sim.var("_area_no") == 1,
      "pontos=%d vidas=%d" % (sim.varu("_score"), sim.var("_lives")))
check("cenario CG6 com as 4 cores (verde dominante, rio azul)",
      sim.colors()[0] > 12000 and sim.colors()[2] > 2500
      and sim.colors()[1] > 500 and sim.colors()[3] > 30,
      str(sim.colors()))
x0, y0 = sim.var("_ship_x"), sim.var("_ship_y")
sim.hold(0, 0x04, 0.5)                  # P direita
check("P move a nave para a direita",
      sim.var("_ship_x") >= x0 + 8,
      "ship_x %d -> %d" % (x0, sim.var("_ship_x")))
sim.hold(7, 0x02, 0.5)                  # O esquerda
check("O move a nave para a esquerda",
      sim.var("_ship_x") <= x0 + 2,
      "ship_x -> %d" % sim.var("_ship_x"))
sim.hold(1, 0x04, 0.5)                  # Q sobe (modo teclado)
check("Q sobe sem cancelar no modo teclado",
      sim.var("_ship_y") <= y0 - 8,
      "ship_y %d -> %d" % (y0, sim.var("_ship_y")))
sim.hold(1, 0x01, 0.8)                  # A desce
check("A desce a nave", sim.var("_ship_y") >= y0 - 2,
      "ship_y -> %d" % sim.var("_ship_y"))
d0 = sim.var("_scroll_dist")
sim.run(1)
check("terreno rola (scroll_dist avanca)",
      sim.var("_scroll_dist") >= d0 + 10,
      "scroll %d -> %d" % (d0, sim.var("_scroll_dist")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: nave, mira sobre alvo, aereos e terrestres
poke_hold(sim, {"_ship_x": 58, "_ship_y": 158,
                "_ground_on": 1, "_ground_x": 58, "_ground_y": 124,
                "_air_on": 1, "_air_x": 30, "_air_y": 60,
                "_invuln": 0}, 0.2)
best = (0, None)
for _ in range(24):
    sim.run(0.02)
    red = sim.colors()[3] + (10000 if sim.pixel(64, 162) == 2 else 0)
    if red > best[0]:
        best = (red, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: zapper acerta alvo aereo
sim2 = start_keyboard()
poke_hold(sim2, {"_ship_x": 58, "_ship_y": 158,
                 "_air_on": 1, "_air_x": 58, "_air_y": 110,
                 "_invuln": 90}, 0.2)
sim2.press(5, 0x02, 0.15)               # M: zapper
sim2.run(1)
check("zapper (M) derruba alvo aereo e pontua",
      sim2.var("_shots_fired") >= 1 and sim2.var("_air_kills") >= 1
      and sim2.varu("_score") >= 100,
      "tiros=%d abates=%d pontos=%d" % (sim2.var("_shots_fired"),
      sim2.var("_air_kills"), sim2.varu("_score")))

# ---------- cenario 3: bomba na mira destroi alvo terrestre
sim3 = start_keyboard()
poke_hold(sim3, {"_ship_x": 58, "_ship_y": 158,
                 "_ground_on": 1, "_ground_x": 58, "_ground_y": 124,
                 "_invuln": 90}, 0.2)
check("mira trava no alvo terrestre a frente (sight_lock)",
      sim3.var("_sight_lock") == 1, str(sim3.var("_sight_lock")))
sim3.press(4, 0x08, 0.15)               # espaco: bomba
sim3.run(1.2)
check("bomba (espaco) explode na mira e destroi o solo",
      sim3.var("_bombs_dropped") >= 1
      and sim3.var("_ground_kills") >= 1
      and sim3.varu("_score") >= 200,
      "bombas=%d solo=%d pontos=%d" % (sim3.var("_bombs_dropped"),
      sim3.var("_ground_kills"), sim3.varu("_score")))

# ---------- cenario 4: colisao aerea mata e renasce
sim4 = start_keyboard()
poke_hold(sim4, {"_ship_x": 58, "_ship_y": 158,
                 "_air_on": 1, "_air_x": 58, "_air_y": 158,
                 "_invuln": 0}, 0.3)
sim4.run(2.5)
check("colisao com aereo perde vida e renasce embaixo",
      sim4.var("_lives") == 2 and sim4.var("_deaths_count") == 1
      and sim4.var("_ship_y") == 158,
      "vidas=%d mortes=%d pos=(%d,%d)" % (sim4.var("_lives"),
      sim4.var("_deaths_count"), sim4.var("_ship_x"),
      sim4.var("_ship_y")))

# ---------- cenario 5: nave-mae surge, nucleo cai, area avanca
sim5 = start_keyboard()
poke_hold(sim5, {"_scroll_dist": 1798, "_invuln": 90}, 0.3)
sim5.run(0.5)
check("fim da area chama a nave-mae (rolagem pausa)",
      sim5.var("_boss_on") == 1 and sim5.var("_boss_hp") > 0,
      "boss=%d hp=%d" % (sim5.var("_boss_on"), sim5.var("_boss_hp")))
sim5.poke("_boss_hp", 1)
poke_hold(sim5, {"_boss_x": 40, "_boss_y": 24,
                 "_ship_x": 58, "_ship_y": 90, "_invuln": 90}, 0.15)
sim5.press(5, 0x02, 0.15)               # zapper no nucleo
sim5.run(1.5)
check("tiro no nucleo derruba a nave-mae e avanca a area",
      sim5.var("_bosses_killed") == 1 and sim5.var("_area_no") == 2
      and sim5.varu("_score") >= 2000,
      "chefes=%d area=%d pontos=%d" % (sim5.var("_bosses_killed"),
      sim5.var("_area_no"), sim5.varu("_score")))

# ---------- cenario 6: game over e recomeco
sim6 = start_keyboard()
sim6.poke("_lives", 1)
poke_hold(sim6, {"_ship_x": 58, "_ship_y": 158,
                 "_air_on": 1, "_air_x": 58, "_air_y": 158,
                 "_invuln": 0}, 0.3)
sim6.run(3)
check("perder a ultima vida encerra o jogo",
      sim6.var("_lives") == 0 and sim6.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim6.var("_lives"),
      sim6.var("_deaths_count")))
sim6.run(2)
sim6.press(5, 0x02)                     # M: volta ao titulo
sim6.run(3)
sim6.press(5, 0x02)                     # M: recomeca
sim6.run(2)
check("M apos o fim recomeca com 3 vidas e 0 pontos",
      sim6.var("_lives") == 3 and sim6.varu("_score") == 0,
      "vidas=%d pontos=%d" % (sim6.var("_lives"),
      sim6.varu("_score")))

# ---------- cenario 7: fogo do joystick comeca (modo joystick)
sim7 = Sim()
sim7.run(4)
sim7.press(1, 0x20)                     # fogo / tecla 9
sim7.run(0.5)
check("fogo comeca no modo joystick",
      sim7.var("_control_joystick_mode") == 1
      and sim7.var("_lives") == 3)
x0, y0 = sim7.var("_ship_x"), sim7.var("_ship_y")
sim7.hold(1, 0x10, 0.5)                 # joystick direita
check("joystick direita move", sim7.var("_ship_x") >= x0 + 8,
      "ship_x %d -> %d" % (x0, sim7.var("_ship_x")))
sim7.hold(1, 0x02, 0.5)                 # joystick cima
check("joystick cima sobe", sim7.var("_ship_y") <= y0 - 8,
      "ship_y %d -> %d" % (y0, sim7.var("_ship_y")))
sim7.hold(1, 0x04, 0.8)                 # joystick baixo (bit Q)
check("joystick baixo desce no modo joystick",
      sim7.var("_ship_y") >= y0 - 6,
      "ship_y -> %d" % sim7.var("_ship_y"))
shots0 = sim7.var("_shots_fired")
bombs0 = sim7.var("_bombs_dropped")
sim7.press(1, 0x20, 0.2)                # fogo: zapper + bomba
sim7.run(0.5)
check("fogo do joystick dispara zapper e bomba juntos",
      sim7.var("_shots_fired") > shots0
      and sim7.var("_bombs_dropped") > bombs0,
      "tiros %d->%d bombas %d->%d" % (shots0,
      sim7.var("_shots_fired"), bombs0, sim7.var("_bombs_dropped")))
check("nao travou (halted=False)", not sim7.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
