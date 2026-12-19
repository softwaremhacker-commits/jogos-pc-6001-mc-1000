#!/usr/bin/env python3
"""Smoke test do binario do IN THE WOODS num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): 3 vidas, noite 1, 18:00,
     diamantes na floresta; O/P/Q/A andam nos corredores e
     arvore verde bloqueia.
  2. diamante: poke sobre um diamante -> coleta, pontua e
     espelha em MC_SCOREB.
  3. arvore mortal: poke sobre ela sem invulnerabilidade ->
     perde vida e renasce na largada.
  4. coruja: poke da coruja sobre o heroi -> perde vida.
  5. cabana com todos os diamantes -> noite completa, bonus e
     noite 2 com relogio de volta as 18:00.
  6. meia-noite: relogio forcado para 23:58 -> fim de jogo.
  7. fogo do joystick comeca (modo joystick): direita, baixo
     (bit Q) e cima funcionam.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "in-the-woods"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/in-the-woods-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_hero_x", "_hero_y", "_score", "_lives", "_level_no",
             "_diamonds_found", "_diamonds_total", "_time_min",
             "_game_state", "_deaths_count", "_owl_x", "_owl_y",
             "_grid", "_gem_x", "_gem_y", "_invuln",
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


def grid_cell(sim, cx, cy):
    return sim.m.memory[symbols["_grid"] + cy * 16 + cx]


def find_cell(sim, want):
    for cy in range(21):
        for cx in range(16):
            if grid_cell(sim, cx, cy) == want:
                return cx, cy
    return None


# ---------- cenario 1: titulo, M comeca, andar nos corredores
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
check("tela de titulo desenhada (floresta verde + noite azul)",
      sim.colors()[0] > 1500 and sim.colors()[2] > 8000,
      str(sim.colors()))
save_images(sim, "/tmp/in-the-woods-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: noite 1, 3 vidas, 18:00, diamantes",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_game_state") == 1 and sim.var("_level_no") == 1
      and sim.var("_lives") == 3
      and 1080 <= sim.var("_time_min") <= 1086
      and sim.var("_diamonds_total") == 8
      and sim.var("_diamonds_found") == 0,
      "vidas=%d hora=%d diamantes=%d" % (sim.var("_lives"),
      sim.var("_time_min"), sim.var("_diamonds_total")))
check("floresta CG6 desenhada (verde + azul + amarelo + vermelho)",
      sim.colors()[0] > 2500 and sim.colors()[2] > 5000
      and sim.colors()[1] > 500 and sim.colors()[3] > 300,
      str(sim.colors()))
# corredor horizontal da linha 17 (pes nela: hero_y=147)
poke_hold(sim, {"_hero_x": 9, "_hero_y": 147, "_invuln": 300}, 0.2)
sim.hold(0, 0x04, 0.8)                  # P direita
check("P anda para a direita no corredor", sim.var("_hero_x") >= 17,
      "hero_x -> %d" % sim.var("_hero_x"))
poke_hold(sim, {"_hero_x": 9, "_hero_y": 147, "_invuln": 300}, 0.2)
sim.hold(1, 0x04, 0.8)                  # Q sobe (modo teclado)
check("Q sobe sem cancelar (modo teclado)", sim.var("_hero_y") <= 139,
      "hero_y -> %d" % sim.var("_hero_y"))
sim.hold(1, 0x01, 0.8)                  # A desce
check("A desce de volta", sim.var("_hero_y") >= 143,
      "hero_y -> %d" % sim.var("_hero_y"))
# arvore verde bloqueia: heroi a esquerda de uma arvore interna
tree = None
for cy in range(2, 20):
    for cx in range(3, 14):
        if grid_cell(sim, cx, cy) == 1 and grid_cell(sim, cx - 1, cy) == 0:
            tree = (cx, cy)
            break
    if tree:
        break
cx, cy = tree
poke_hold(sim, {"_hero_x": (cx - 1) * 8 + 1,
                "_hero_y": 12 + cy * 8, "_invuln": 300}, 0.2)
sim.hold(0, 0x04, 1.0)                  # P contra a arvore
check("arvore verde bloqueia o caminho",
      sim.var("_hero_x") + 6 < (cx + 1) * 8
      and sim.var("_hero_x") < cx * 8,
      "arvore=(%d,%d) hero_x=%d" % (cx, cy, sim.var("_hero_x")))
check("relogio da noite andando", sim.var("_time_min") > 1082,
      "hora=%d" % sim.var("_time_min"))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: heroi no corredor central, coruja ao lado
poke_hold(sim, {"_hero_x": 57, "_hero_y": 86, "_owl_x": 90,
                "_owl_y": 89, "_invuln": 0}, 0.3)
best = (0, None)
for _ in range(20):
    sim.run(0.02)
    red = sim.colors()[3]
    if red > best[0]:
        best = (red, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: coletar diamante
sim2 = start_keyboard()
gx = sim2.var("_gem_x") if False else None
gem0x = sim2.m.memory[symbols["_gem_x"]] | \
    (sim2.m.memory[symbols["_gem_x"] + 1] << 8)
gem0y = sim2.m.memory[symbols["_gem_y"]] | \
    (sim2.m.memory[symbols["_gem_y"] + 1] << 8)
poke_hold(sim2, {"_hero_x": gem0x * 8, "_hero_y": 14 + gem0y * 8,
                 "_invuln": 300}, 0.3)
sim2.run(0.4)
check("coleta diamante, pontua 100 e espelha o placar",
      sim2.var("_diamonds_found") >= 1
      and sim2.varu("_score") >= 100
      and sim2.m.memory[0x124] == sim2.var("_diamonds_found"),
      "diamantes=%d pontos=%d espelho=%d" % (
          sim2.var("_diamonds_found"), sim2.varu("_score"),
          sim2.m.memory[0x124]))

# ---------- cenario 3: arvore mortal mata
sim3 = start_keyboard()
dead = find_cell(sim3, 2)
check("floresta tem arvores mortais", dead is not None, str(dead))
cx, cy = dead
poke_hold(sim3, {"_hero_x": cx * 8 + 1, "_hero_y": 12 + cy * 8,
                 "_invuln": 0}, 0.3)
sim3.run(2.5)
check("encostar na arvore mortal perde vida e renasce na largada",
      sim3.var("_lives") == 2 and sim3.var("_deaths_count") == 1
      and sim3.var("_hero_x") <= 12 and sim3.var("_hero_y") >= 160,
      "vidas=%d mortes=%d pos=(%d,%d)" % (sim3.var("_lives"),
      sim3.var("_deaths_count"), sim3.var("_hero_x"),
      sim3.var("_hero_y")))

# ---------- cenario 4: coruja mata
sim4 = start_keyboard()
poke_hold(sim4, {"_hero_x": 57, "_hero_y": 86, "_owl_x": 57,
                 "_owl_y": 88, "_invuln": 0}, 0.3)
sim4.run(2.5)
check("coruja encostando perde vida",
      sim4.var("_lives") == 2 and sim4.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim4.var("_lives"),
      sim4.var("_deaths_count")))

# ---------- cenario 5: cabana com todos os diamantes
sim5 = start_keyboard()
total = sim5.var("_diamonds_total")
poke_hold(sim5, {"_diamonds_found": total, "_hero_x": 106,
                 "_hero_y": 26, "_invuln": 300}, 0.3)
sim5.run(5)
check("cabana com todos os diamantes completa a noite (bonus, noite 2)",
      sim5.var("_level_no") == 2 and sim5.varu("_score") > 0
      and sim5.var("_game_state") == 1
      and 1080 <= sim5.var("_time_min") <= 1095
      and sim5.var("_diamonds_total") == 10,
      "noite=%d pontos=%d hora=%d diamantes=%d" % (
          sim5.var("_level_no"), sim5.varu("_score"),
          sim5.var("_time_min"), sim5.var("_diamonds_total")))

# ---------- cenario 6: meia-noite encerra
sim6 = start_keyboard()
sim6.poke("_time_min", 1438)
sim6.run(3)
check("meia-noite encerra a partida",
      sim6.var("_time_min") >= 1440 and sim6.var("_game_state") == 2,
      "hora=%d estado=%d" % (sim6.var("_time_min"),
      sim6.var("_game_state")))

# ---------- cenario 7: fogo do joystick comeca (modo joystick)
sim7 = Sim()
sim7.run(3)
sim7.press(1, 0x20)                     # fogo / tecla 9
sim7.run(0.5)
check("fogo comeca no modo joystick",
      sim7.var("_control_joystick_mode") == 1
      and sim7.var("_lives") == 3 and sim7.var("_game_state") == 1)
poke_hold(sim7, {"_hero_x": 9, "_hero_y": 147, "_invuln": 300}, 0.2)
sim7.hold(1, 0x10, 0.8)                 # joystick direita
check("joystick direita anda", sim7.var("_hero_x") >= 17,
      "hero_x -> %d" % sim7.var("_hero_x"))
poke_hold(sim7, {"_hero_x": 9, "_hero_y": 139, "_invuln": 300}, 0.2)
sim7.hold(1, 0x04, 0.8)                 # joystick baixo (bit Q)
check("joystick baixo desce no modo joystick",
      sim7.var("_hero_y") >= 145,
      "hero_y -> %d" % sim7.var("_hero_y"))
sim7.hold(1, 0x02, 0.8)                 # joystick cima
check("joystick cima sobe", sim7.var("_hero_y") <= 141,
      "hero_y -> %d" % sim7.var("_hero_y"))
check("nao travou (halted=False)", not sim7.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
