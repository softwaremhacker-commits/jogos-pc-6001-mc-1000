#!/usr/bin/env python3
"""Smoke test do binario do METEOR EVADER num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): 3 vidas/onda 1/escudo e
     energia cheios, O/P/Q/A movem nos dois eixos, M atira,
     meteoros nascem e caem.
  2. tiro abate meteoro pequeno e pontua.
  3. meteoro na nave: escudo absorve 25.
  4. meteoro na base: escudo perde 10, passado conta.
  5. capsula restaura escudo.
  6. onda limpa avanca para a onda 2 com bonus.
  7. sem energia nao atira; energia regenera.
  8. escudo zerado perde nave e renasce com escudo cheio.
  9. fogo do joystick comeca (modo joystick): lados/cima/
     baixo/fogo funcionam.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "meteor-evader"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/meteor-evader-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_ship_x", "_ship_y", "_score", "_lives", "_wave",
             "_shield", "_energy", "_kills_count", "_passed_count",
             "_hits_taken", "_deaths_count", "_shots_fired",
             "_capsules_taken", "_meteors_alive", "_wave_left",
             "_invuln", "_met_on", "_met_size", "_met_hp",
             "_met_fx", "_met_fy", "_met_vx", "_met_vy",
             "_cap_on", "_cap_x", "_cap_y",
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




def poke_off(sim, name, idx, value):
    addr = symbols[name] + idx * 2
    sim.m.memory[addr] = value & 0xFF
    sim.m.memory[addr + 1] = (value >> 8) & 0xFF


def clear_meteors(sim):
    for i in range(10):
        poke_off(sim, "_met_on", i, 0)


def place_meteor(sim, x, y, size=1, hp=1, vx=0, vy=0):
    clear_meteors(sim)
    sim.poke("_wave_left", 5)
    poke_off(sim, "_met_on", 0, 1)
    poke_off(sim, "_met_size", 0, size)
    poke_off(sim, "_met_hp", 0, hp)
    poke_off(sim, "_met_fx", 0, x * 16)
    poke_off(sim, "_met_fy", 0, y * 16)
    poke_off(sim, "_met_vx", 0, vx)
    poke_off(sim, "_met_vy", 0, vy)


def start_keyboard():
    sim = Sim()
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim


# ---------- cenario 1: titulo, M comeca, mover nos eixos, atirar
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
check("titulo desenhado (espaco azul + meteoros vermelhos)",
      sim.colors()[2] > 6000 and sim.colors()[3] > 200
      and sim.colors()[1] > 500 and sim.colors()[0] > 2000,
      str(sim.colors()))
save_images(sim, "/tmp/meteor-evader-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: 3 vidas, onda 1, escudo/energia 100",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_lives") == 3 and sim.var("_wave") == 1
      and sim.var("_shield") == 100 and sim.var("_energy") >= 95
      and sim.var("_wave_left") <= 14,
      "vidas=%d onda=%d escudo=%d energia=%d restam=%d" % (
      sim.var("_lives"), sim.var("_wave"), sim.var("_shield"),
      sim.var("_energy"), sim.var("_wave_left")))
x0 = sim.var("_ship_x")
sim.hold(0, 0x04, 0.5)                  # P direita
check("P move para a direita", sim.var("_ship_x") >= x0 + 8,
      "ship_x %d -> %d" % (x0, sim.var("_ship_x")))
x0 = sim.var("_ship_x")
sim.hold(7, 0x02, 0.5)                  # O esquerda
check("O move para a esquerda", sim.var("_ship_x") <= x0 - 8,
      "ship_x %d -> %d" % (x0, sim.var("_ship_x")))
y0 = sim.var("_ship_y")
sim.hold(1, 0x04, 0.5)                  # Q sobe (modo teclado)
check("Q sobe sem cancelar", sim.var("_ship_y") <= y0 - 8,
      "ship_y %d -> %d" % (y0, sim.var("_ship_y")))
y0 = sim.var("_ship_y")
sim.hold(1, 0x01, 0.5)                  # A desce
check("A desce", sim.var("_ship_y") >= y0 + 8,
      "ship_y %d -> %d" % (y0, sim.var("_ship_y")))
shots0 = sim.var("_shots_fired")
sim.hold(5, 0x02, 0.8)                  # M atira
check("M atira (tiros saem, energia gasta e regenera)",
      sim.var("_shots_fired") > shots0,
      "tiros %d -> %d energia=%d" % (shots0,
      sim.var("_shots_fired"), sim.var("_energy")))
sim.run(2.5)
check("meteoros nascem e estao caindo na onda",
      sim.var("_meteors_alive") > 0 or sim.var("_kills_count") > 0
      or sim.var("_passed_count") > 0,
      "vivos=%d abatidos=%d passaram=%d" % (
      sim.var("_meteors_alive"), sim.var("_kills_count"),
      sim.var("_passed_count")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: melhor quadro (mais vermelho) atirando e andando
sim.pressed[5] = 0x02                   # M fogo
sim.pressed[1] = 0x10                   # 1 direita
best = (0, None)
for _ in range(60):
    sim.run(0.05)
    red = sim.colors()[3]
    sx, sy = sim.var("_ship_x"), sim.var("_ship_y")
    ship_px = sum(1 for yy in range(sy, sy + 10)
                  for xx in range(sx, sx + 12)
                  if sim.pixel(xx, yy) == 1)
    if ship_px > 15:
        red += 10000
    if red > best[0]:
        best = (red, bytes(sim.m.memory[0x8000:0x8000 + 6144]))
sim.pressed[5] = 0
sim.pressed[1] = 0


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: tiro abate meteoro pequeno
sim2 = start_keyboard()
place_meteor(sim2, sim2.var("_ship_x") + 2,
             sim2.var("_ship_y") - 34, size=1, hp=1, vy=4)
sim2.hold(5, 0x02, 0.8)
check("tiro abate meteoro pequeno e pontua",
      sim2.var("_kills_count") >= 1 and sim2.varu("_score") >= 50,
      "abatidos=%d pontos=%d" % (sim2.var("_kills_count"),
      sim2.varu("_score")))

# ---------- cenario 3: meteoro na nave, escudo absorve 25
sim3 = start_keyboard()
sim3.poke("_invuln", 0)
sim3.poke("_shield", 100)
place_meteor(sim3, sim3.var("_ship_x"), sim3.var("_ship_y"))
sim3.run(0.5)
check("batida na nave tira 25 do escudo, sem perder vida",
      sim3.var("_hits_taken") >= 1 and sim3.var("_shield") == 75
      and sim3.var("_lives") == 3,
      "batidas=%d escudo=%d vidas=%d" % (sim3.var("_hits_taken"),
      sim3.var("_shield"), sim3.var("_lives")))

# ---------- cenario 4: meteoro atinge a base (-10 de escudo)
sim4 = start_keyboard()
sim4.poke("_shield", 100)
place_meteor(sim4, 10, 182, size=1, hp=1, vy=32)
sim4.run(0.5)
check("meteoro na base tira 10 do escudo e conta passado",
      sim4.var("_passed_count") >= 1 and sim4.var("_shield") == 90,
      "passaram=%d escudo=%d" % (sim4.var("_passed_count"),
      sim4.var("_shield")))

# ---------- cenario 5: capsula restaura escudo e energia
sim5 = start_keyboard()
sim5.poke("_shield", 50)
sim5.poke("_energy", 10)
sim5.poke("_invuln", 999)
sim5.poke("_cap_on", 1)
sim5.poke("_cap_x", sim5.var("_ship_x"))
sim5.poke("_cap_y", sim5.var("_ship_y"))
sim5.run(0.4)
check("capsula restaura escudo (+35) e energia",
      sim5.var("_capsules_taken") == 1
      and sim5.var("_shield") == 85 and sim5.var("_energy") > 60,
      "capsulas=%d escudo=%d energia=%d" % (
      sim5.var("_capsules_taken"), sim5.var("_shield"),
      sim5.var("_energy")))

# ---------- cenario 6: onda limpa avanca com bonus
sim6 = start_keyboard()
clear_meteors(sim6)
sim6.poke("_wave_left", 0)
sim6.run(0.6)
check("fechar a onda avanca para a onda 2 com bonus",
      sim6.var("_wave") == 2 and sim6.varu("_score") >= 250
      and sim6.var("_wave_left") > 0,
      "onda=%d pontos=%d restam=%d" % (sim6.var("_wave"),
      sim6.varu("_score"), sim6.var("_wave_left")))

# ---------- cenario 7: sem energia nao atira; regenera
sim7 = start_keyboard()
sim7.poke("_energy", 0)
sim7.poke("_shots_fired", 0)
sim7.hold(5, 0x02, 0.2)
check("sem energia o canhao nao atira, mas ela regenera",
      sim7.var("_shots_fired") == 0 and sim7.var("_energy") > 0,
      "tiros=%d energia=%d" % (sim7.var("_shots_fired"),
      sim7.var("_energy")))

# ---------- cenario 8: escudo zerado perde nave e renasce
sim8 = start_keyboard()
sim8.poke("_invuln", 0)
sim8.poke("_shield", 10)
place_meteor(sim8, sim8.var("_ship_x"), sim8.var("_ship_y"))
sim8.run(2.5)
check("escudo zerado perde a nave e renasce com escudo cheio",
      sim8.var("_deaths_count") >= 1 and sim8.var("_lives") == 2
      and sim8.var("_shield") == 100,
      "mortes=%d vidas=%d escudo=%d" % (sim8.var("_deaths_count"),
      sim8.var("_lives"), sim8.var("_shield")))

# ---------- cenario 9: fogo do joystick comeca (modo joystick)
sim9 = Sim()
sim9.run(2)
sim9.press(1, 0x20)                     # fogo / tecla 9
sim9.run(0.5)
check("fogo comeca no modo joystick",
      sim9.var("_control_joystick_mode") == 1
      and sim9.var("_lives") == 3 and sim9.var("_wave") == 1)
x0 = sim9.var("_ship_x")
sim9.hold(1, 0x10, 0.5)                 # joystick direita
check("joystick direita move", sim9.var("_ship_x") >= x0 + 8,
      "ship_x %d -> %d" % (x0, sim9.var("_ship_x")))
y0 = sim9.var("_ship_y")
sim9.hold(1, 0x02, 0.5)                 # joystick cima
check("joystick cima sobe", sim9.var("_ship_y") <= y0 - 8,
      "ship_y %d -> %d" % (y0, sim9.var("_ship_y")))
y0 = sim9.var("_ship_y")
sim9.hold(1, 0x04, 0.5)                 # joystick baixo (bit Q)
check("joystick baixo desce no modo joystick",
      sim9.var("_ship_y") >= y0 + 8,
      "ship_y %d -> %d" % (y0, sim9.var("_ship_y")))
shots0 = sim9.var("_shots_fired")
sim9.hold(1, 0x20, 0.6)                 # fogo atira
check("fogo do joystick atira",
      sim9.var("_shots_fired") > shots0,
      "tiros %d -> %d" % (shots0, sim9.var("_shots_fired")))
check("nao travou (halted=False)", not sim9.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
