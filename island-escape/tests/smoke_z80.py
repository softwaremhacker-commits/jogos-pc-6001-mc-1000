#!/usr/bin/env python3
"""Smoke test do binario do ISLAND ESCAPE num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): O/P desvia, Q acelera,
     A freia, distancia e pontos avancam, obstaculos surgem.
  2. completar a distancia fecha a fase (bonus + fase 2).
  3. fruta: alinhar o fugitivo com a fruta coleta +100.
  4. batida: alinhar com um obstaculo perde vida e freia.
  5. fogo do joystick comeca: lados e cima/baixo mudam a
     velocidade no modo joystick; fase 5 completa = vitoria
     e fogo volta ao titulo.
"""

import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "island-escape"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/island-escape-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_player_x", "_player_y", "_score", "_lives",
             "_stage", "_speed_level", "_distance",
             "_goal_distance", "_hits_count", "_pickups_count",
             "_obstacles_active", "_stages_cleared", "_obs",
             "_fruit_x", "_fruit_y", "_fruit_active",
             "_control_joystick_mode", "_ticks", "_invuln"):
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


def start_keyboard():
    sim = Sim()
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim


def obs_field(sim, i, off):
    addr = symbols["_obs"] + i * 14 + off
    value = sim.m.memory[addr] | (sim.m.memory[addr + 1] << 8)
    return value - 0x10000 if value & 0x8000 else value


# ---------- cenario 1: titulo, M comeca, desviar/acelerar/frear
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
check("titulo desenhado (mar azul + areia amarela + mata verde)",
      sim.colors()[2] > 3000 and sim.colors()[1] > 6000
      and sim.colors()[0] > 1500,
      str(sim.colors()))
save_images(sim, "/tmp/island-escape-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: 3 vidas, fase 1, velocidade 1",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_lives") == 3 and sim.var("_stage") == 1
      and sim.var("_speed_level") == 1
      and sim.var("_goal_distance") == 850,
      "vidas=%d fase=%d vel=%d meta=%d" % (sim.var("_lives"),
      sim.var("_stage"), sim.var("_speed_level"),
      sim.var("_goal_distance")))
sim.poke("_invuln", 10000)              # isola controles da batida
check("praia CG6 desenhada (verde + amarelo + azul + vermelho)",
      sim.colors()[0] > 1500 and sim.colors()[1] > 6000
      and sim.colors()[2] > 3000 and sim.colors()[3] > 200,
      str(sim.colors()))
x0 = sim.var("_player_x")
sim.hold(0, 0x04, 0.6)                  # P direita
check("P desvia para a direita", sim.var("_player_x") >= x0 + 8,
      "player_x %d -> %d" % (x0, sim.var("_player_x")))
x1 = sim.var("_player_x")
sim.hold(7, 0x02, 0.6)                  # O esquerda
check("O desvia para a esquerda", sim.var("_player_x") <= x1 - 8,
      "player_x %d -> %d" % (x1, sim.var("_player_x")))
d0, s0 = sim.var("_distance"), sim.varu("_score")
sim.run(1.0)
check("corrida avanca distancia e pontos sozinha",
      sim.var("_distance") > d0 + 15 and sim.varu("_score") > s0,
      "dist %d -> %d pontos %d -> %d" % (d0, sim.var("_distance"),
      s0, sim.varu("_score")))
check("obstaculos/inimigos surgem no caminho",
      sim.var("_obstacles_active") >= 1,
      "ativos=%d" % sim.var("_obstacles_active"))
sim.poke("_invuln", 10000)              # isola o teste de velocidade
sim.press(1, 0x04, 0.2)                 # Q acelera (teclado)
check("Q acelera para a velocidade 2",
      sim.var("_speed_level") == 2, "vel=%d" % sim.var("_speed_level"))
sim.press(1, 0x04, 0.2)                 # Q acelera de novo
sim.press(1, 0x04, 0.2)
check("Q acelera ate a velocidade 4 (teto)",
      sim.var("_speed_level") == 4, "vel=%d" % sim.var("_speed_level"))
sim.press(1, 0x01, 0.2)                 # A freia
check("A freia para a velocidade 3",
      sim.var("_speed_level") == 3, "vel=%d" % sim.var("_speed_level"))
d0 = sim.var("_distance")
sim.run(0.5)
check("velocidade maior avanca mais distancia",
      sim.var("_distance") >= d0 + 24,
      "dist %d -> %d em 0.5s na vel 3" % (d0, sim.var("_distance")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))
check("placar espelhado no modo de jogo (MC_SCOREA)",
      mem[0x123] == min(255, sim.varu("_score") // 100),
      "espelho=%d pontos=%d" % (mem[0x123], sim.varu("_score")))

# previa de jogo: melhor quadro (mais vermelho = mais entidades)
best = (0, None)
for _ in range(40):
    sim.run(0.05)
    red = sim.colors()[3]
    if red > best[0]:
        best = (red, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: completar a distancia fecha a fase
sim2 = start_keyboard()
sim2.poke("_invuln", 10000)
score0 = sim2.varu("_score")
sim2.poke("_distance", sim2.var("_goal_distance") - 3)
sim2.run(3.5)                           # banner + fase 2
check("avancar a distancia fecha a fase (bonus e fase 2)",
      sim2.var("_stage") == 2 and sim2.var("_stages_cleared") == 1
      and sim2.varu("_score") >= score0 + 250
      and sim2.var("_goal_distance") == 1000
      and sim2.var("_speed_level") == 1,
      "fase=%d concluidas=%d pontos=%d meta=%d" %
      (sim2.var("_stage"), sim2.var("_stages_cleared"),
       sim2.varu("_score"), sim2.var("_goal_distance")))

# ---------- cenario 3: fruta vale 100
sim3 = start_keyboard()
sim3.poke("_invuln", 10000)             # isola a coleta da batida
got = False
for _ in range(400):                    # ate ~20 s simulados
    sim3.run(0.05)
    if sim3.var("_fruit_active"):
        fx = sim3.var("_fruit_x")
        sim3.poke("_player_x", max(24, min(92, fx)))
    if sim3.var("_pickups_count") >= 1:
        got = True
        break
    if sim3.var("_lives") < 3:          # bateu no caminho; segue
        pass
check("coleta a fruta no caminho (+100)",
      got and sim3.var("_pickups_count") >= 1,
      "frutas=%d pontos=%d vidas=%d" % (sim3.var("_pickups_count"),
      sim3.varu("_score"), sim3.var("_lives")))

# ---------- cenario 4: batida perde vida e freia
sim4 = start_keyboard()
sim4.press(1, 0x04, 0.2)                # velocidade 2
hit = False
for _ in range(400):
    sim4.run(0.05)
    # alinha com o obstaculo ativo mais baixo (perto do fugitivo)
    target = None
    for i in range(7):
        if obs_field(sim4, i, 10):
            oy = obs_field(sim4, i, 2)
            if target is None or oy > target[1]:
                target = (obs_field(sim4, i, 0), oy)
    if target is not None:
        sim4.poke("_player_x", max(24, min(92, target[0])))
    if sim4.var("_hits_count") >= 1:
        hit = True
        break
sim4.run(1.5)                           # animacao da batida
check("bater em obstaculo/inimigo perde vida e freia",
      hit and sim4.var("_lives") == 2
      and sim4.var("_speed_level") == 1,
      "batidas=%d vidas=%d vel=%d" % (sim4.var("_hits_count"),
      sim4.var("_lives"), sim4.var("_speed_level")))

# ---------- cenario 5: joystick + vitoria na fase 5
sim5 = Sim()
sim5.run(2)
sim5.press(1, 0x20)                     # fogo / tecla 9
sim5.run(0.5)
check("fogo comeca no modo joystick",
      sim5.var("_control_joystick_mode") == 1
      and sim5.var("_lives") == 3 and sim5.var("_stage") == 1)
x0 = sim5.var("_player_x")
sim5.hold(1, 0x10, 0.6)                 # joystick direita
check("joystick direita desvia", sim5.var("_player_x") >= x0 + 8,
      "player_x %d -> %d" % (x0, sim5.var("_player_x")))
sim5.press(1, 0x02, 0.2)                # joystick cima acelera
check("joystick cima acelera", sim5.var("_speed_level") == 2,
      "vel=%d" % sim5.var("_speed_level"))
sim5.press(1, 0x04, 0.2)                # joystick baixo (bit Q) freia
check("joystick baixo freia no modo joystick",
      sim5.var("_speed_level") == 1, "vel=%d" % sim5.var("_speed_level"))
sim5.poke("_invuln", 10000)
sim5.poke("_stage", 5)
sim5.poke("_distance", sim5.var("_goal_distance") - 3)
sim5.run(5.0)                           # banner ESCAPOU + vitoria
check("completar a fase 5 e vitoria (fuga completa)",
      sim5.var("_stages_cleared") >= 1
      and sim5.varu("_score") >= 1250,
      "concluidas=%d pontos=%d" % (sim5.var("_stages_cleared"),
      sim5.varu("_score")))
sim5.press(1, 0x20)                     # fogo volta ao titulo
sim5.run(1.0)
check("fogo volta ao titulo apos a vitoria",
      sim5.var("_stage") == 1 and sim5.colors()[1] > 6000,
      "fase=%d cores=%s" % (sim5.var("_stage"), sim5.colors()))
check("nao travou (halted=False)", not sim5.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
