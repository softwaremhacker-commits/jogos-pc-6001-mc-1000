#!/usr/bin/env python3
"""Smoke test do binario do STEAL ALIEN num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): 3 vidas, P corre, escada
     sobe um andar, fogo cava buraco e o piso fecha sozinho.
  2. alien que pisa no buraco fica preso e pontua.
  3. alien encostando captura e tira vida.
  4. saco de ouro pontua.
  5. todo o ouro abre a porta; fugir vence o nivel e o
     proximo tem mais aliens, mais rapidos.
  6. alarme (tempo zero) tira vida.
  7. game over com 1 vida e fogo recomeca.
  8. fogo do joystick comeca: direita corre, baixo desce a
     escada, fogo cava.
  9. alien persegue pela escada atras do ladrao.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "steal-alien"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/steal-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_hero_x", "_hero_y", "_level_no", "_layout_no",
             "_score", "_lives", "_hero_state", "_gold_found",
             "_gold_total", "_door_open", "_holes_dug",
             "_traps_count", "_deaths_count", "_levels_cleared",
             "_alien_count", "_alien_speed", "_time_left",
             "_invuln", "_alien_x", "_alien_y", "_alien_state",
             "_hole_timer",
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
    sim.run(3)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim


def hole_active(sim):
    base = symbols["_hole_timer"]
    total = 0
    for i in range(5 * 16):
        v = sim.m.memory[base + 2 * i] | (sim.m.memory[base + 2 * i + 1] << 8)
        if v and v < 0x8000:
            total += 1
    return total


# ---------- cenario 1: titulo, M comeca, correr/escada/cavar
sim = Sim()
sim.run(3)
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
check("tela de titulo desenhada (cofre azul + porta vermelha)",
      sim.colors()[2] > 6000 and sim.colors()[3] > 800
      and sim.colors()[1] > 800,
      str(sim.colors()))
save_images(sim, "/tmp/steal-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: 0 pts, 3 vidas, nivel 1, 3 aliens",
      sim.var("_control_joystick_mode") == 0
      and sim.varu("_score") == 0 and sim.var("_lives") == 3
      and sim.var("_level_no") == 1 and sim.var("_alien_count") == 3
      and sim.var("_gold_total") == 6 and sim.var("_door_open") == 0,
      "pontos=%d vidas=%d aliens=%d tempo=%d" % (
          sim.varu("_score"), sim.var("_lives"),
          sim.var("_alien_count"), sim.var("_time_left")))
check("cofre CG6 desenhado (4 cores presentes)",
      sim.colors()[0] > 300 and sim.colors()[1] > 1000
      and sim.colors()[2] > 3000 and sim.colors()[3] > 800,
      str(sim.colors()))
x0 = sim.var("_hero_x")
sim.hold(0, 0x04, 0.8)                  # P direita
check("P corre para a direita", sim.var("_hero_x") >= x0 + 8,
      "hero_x %d -> %d" % (x0, sim.var("_hero_x")))
sim.run(0.3)
# escada do terreo (x=24) sobe ao andar de cima (pes 152, y=138)
poke_hold(sim, {"_hero_x": 23, "_hero_y": 172, "_invuln": 3000}, 0.2)
sim.pressed[1] = 0x04                   # Q sobe...
sim.pressed[0] = 0x04                   # ...com P junto: sai no piso
sim.run(1.2)
sim.pressed[1] = 0
sim.pressed[0] = 0
sim.run(0.3)
sim.run(0.3)
check("escada sobe um andar (pes 186 -> 152)",
      sim.var("_hero_y") == 138 and sim.var("_hero_state") == 0,
      "hero_y=%d estado=%d" % (sim.var("_hero_y"),
                               sim.var("_hero_state")))
# cavar: de frente para a direita, M abre buraco no piso da frente
poke_hold(sim, {"_hero_x": 40, "_hero_y": 138, "_invuln": 3000}, 0.2)
sim.hold(0, 0x04, 0.15)                 # garante facing=1
sim.run(0.2)
sim.press(5, 0x02, 0.4)                 # M cava
sim.run(0.3)
check("fogo cava buraco no piso a frente",
      sim.var("_holes_dug") >= 1 and hole_active(sim) >= 1,
      "cavados=%d abertos=%d" % (sim.var("_holes_dug"),
                                 hole_active(sim)))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: ladrao no andar do meio, aliens a vista
poke_hold(sim, {"_hero_x": 56, "_hero_y": 104, "_invuln": 3000}, 0.2)
sim.run(0.4)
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

# o buraco fecha sozinho depois de ~6 s
sim.run(11)
check("piso fecha sozinho (buraco nao fica aberto)",
      hole_active(sim) == 0, "abertos=%d" % hole_active(sim))

# ---------- cenario 2: alien preso no buraco
sim2 = start_keyboard()
poke_hold(sim2, {"_hero_x": 40, "_hero_y": 138, "_invuln": 3000}, 0.2)
sim2.hold(0, 0x04, 0.15)
sim2.run(0.2)
sim2.press(5, 0x02, 0.4)               # cava a frente (tile ~6)
sim2.run(0.2)
# coloca o alien 0 sobre o buraco, no mesmo andar (pes 152)
sim2.poke("_alien_x", sim2.var("_hero_x") + 14)
sim2.poke("_alien_y", 138)
sim2.poke("_alien_state", 0)
sim2.run(0.6)
check("alien que pisa no buraco fica preso e pontua (+50)",
      sim2.var("_traps_count") >= 1 and sim2.var("_alien_state") == 3
      and sim2.varu("_score") >= 50,
      "presos=%d estado=%d pontos=%d" % (sim2.var("_traps_count"),
      sim2.var("_alien_state"), sim2.varu("_score")))

# ---------- cenario 3: captura tira vida
sim3 = start_keyboard()
poke_hold(sim3, {"_invuln": 0, "_alien_x": 10, "_alien_y": 172,
                 "_alien_state": 0}, 0.3)
sim3.run(4.5)
check("alien encostando captura: perde vida e renasce no terreo",
      sim3.var("_lives") == 2 and sim3.var("_deaths_count") == 1
      and sim3.var("_hero_y") == 172,
      "vidas=%d mortes=%d pos=(%d,%d)" % (sim3.var("_lives"),
      sim3.var("_deaths_count"), sim3.var("_hero_x"),
      sim3.var("_hero_y")))

# ---------- cenario 4: ouro pontua
sim4 = start_keyboard()
poke_hold(sim4, {"_hero_x": 100, "_hero_y": 172, "_invuln": 3000}, 0.3)
sim4.run(0.4)
check("saco de ouro pontua (+100)",
      sim4.var("_gold_found") >= 1 and sim4.varu("_score") >= 100,
      "ouro=%d pontos=%d" % (sim4.var("_gold_found"),
                             sim4.varu("_score")))

# ---------- cenario 5: porta abre e fuga vence o nivel
sim5 = start_keyboard()
speed1 = sim5.var("_alien_speed")
count1 = sim5.var("_alien_count")
poke_hold(sim5, {"_gold_found": 6, "_hero_x": 100, "_hero_y": 36,
                 "_invuln": 3000}, 0.3)
# a porta so abre ao coletar; forca pelo estado e anda ate ela
sim5.poke("_door_open", 1)
sim5.hold(0, 0x04, 0.5)
sim5.run(2.5)
check("fugir pela porta vence o nivel: nivel 2, mais aliens rapidos",
      sim5.var("_levels_cleared") == 1 and sim5.var("_level_no") == 2
      and sim5.var("_alien_count") > count1
      and sim5.var("_alien_speed") > speed1
      and sim5.varu("_score") >= 500,
      "nivel=%d aliens %d->%d vel %d->%d pontos=%d" % (
          sim5.var("_level_no"), count1, sim5.var("_alien_count"),
          speed1, sim5.var("_alien_speed"), sim5.varu("_score")))

# ---------- cenario 6: alarme (tempo zero)
sim6 = start_keyboard()
sim6.poke("_time_left", 1)
sim6.run(3.5)
check("alarme com tempo zero tira vida",
      sim6.var("_lives") == 2 and sim6.var("_deaths_count") == 1,
      "vidas=%d mortes=%d tempo=%d" % (sim6.var("_lives"),
      sim6.var("_deaths_count"), sim6.var("_time_left")))

# ---------- cenario 7: game over e recomeco
sim7 = start_keyboard()
sim7.poke("_lives", 1)
poke_hold(sim7, {"_invuln": 0, "_alien_x": 10, "_alien_y": 172,
                 "_alien_state": 0}, 0.3)
sim7.run(3)
check("perder a ultima vida encerra o jogo",
      sim7.var("_lives") == 0 and sim7.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim7.var("_lives"),
      sim7.var("_deaths_count")))
sim7.press(5, 0x02)                     # M: volta ao titulo
sim7.run(2.5)
sim7.press(5, 0x02)                     # M: recomeca
sim7.run(2.5)
check("fogo apos o fim recomeca com 3 vidas",
      sim7.var("_lives") == 3 and sim7.varu("_score") == 0,
      "vidas=%d pontos=%d" % (sim7.var("_lives"),
      sim7.varu("_score")))

# ---------- cenario 8: fogo do joystick comeca (modo joystick)
sim8 = Sim()
sim8.run(3)
sim8.press(1, 0x20)                     # fogo / tecla 9
sim8.run(0.5)
check("fogo comeca no modo joystick",
      sim8.var("_control_joystick_mode") == 1
      and sim8.var("_lives") == 3)
x0 = sim8.var("_hero_x")
sim8.hold(1, 0x10, 0.8)                 # joystick direita
check("joystick direita corre", sim8.var("_hero_x") >= x0 + 8,
      "hero_x %d -> %d" % (x0, sim8.var("_hero_x")))
# desce a escada: ladrao no andar pes 152 sobre a escada x=24
poke_hold(sim8, {"_hero_x": 23, "_hero_y": 138, "_invuln": 3000}, 0.2)
sim8.pressed[1] = 0x04                  # joystick baixo (bit Q)
sim8.run(1.2, sample=lambda s: s.pressed.__setitem__(
    1, 0 if s.var("_hero_y") >= 170 else 0x04))
sim8.pressed[1] = 0
sim8.hold(1, 0x10, 0.3)                 # direita sai no terreo
sim8.run(0.3)
check("joystick baixo desce a escada no modo joystick",
      sim8.var("_hero_y") == 172 and sim8.var("_hero_state") == 0,
      "hero_y=%d estado=%d" % (sim8.var("_hero_y"),
                               sim8.var("_hero_state")))
# fogo do joystick cava (precisa estar num andar acima do terreo)
poke_hold(sim8, {"_hero_x": 40, "_hero_y": 138, "_invuln": 3000}, 0.2)
sim8.hold(1, 0x10, 0.15)
sim8.run(0.2)
sim8.press(1, 0x20, 0.4)               # fogo cava
sim8.run(0.3)
check("fogo do joystick cava buraco",
      sim8.var("_holes_dug") >= 1 and hole_active(sim8) >= 1,
      "cavados=%d abertos=%d" % (sim8.var("_holes_dug"),
                                 hole_active(sim8)))
check("nao travou (halted=False)", not sim8.m.halted)

# ---------- cenario 9: alien persegue pela escada
sim9 = start_keyboard()
# ladrao um andar acima; alien 0 no terreo, junto a escada x=24
poke_hold(sim9, {"_hero_x": 80, "_hero_y": 138, "_invuln": 3000,
                 "_alien_x": 23, "_alien_y": 172,
                 "_alien_state": 0}, 0.2)
y0 = 172
sim9.run(1.5)
check("alien sobe a escada atras do ladrao",
      sim9.var("_alien_y") < y0 - 8,
      "alien_y %d -> %d estado=%d" % (y0, sim9.var("_alien_y"),
                                      sim9.var("_alien_state")))

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
