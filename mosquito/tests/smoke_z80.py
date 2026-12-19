#!/usr/bin/env python3
"""Smoke test do binario do MOSQUITO num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): fase 1, 20 tiros, cota 7,
     3 coracoes; P/O/Q/A movem a lata nas 4 direcoes; M borrifa
     gastando 1 tiro; mosquitos nascem.
  2. cone livre mata mosquito (+100, placar espelhado); atras do
     abajur o spray e bloqueado e o mosquito sobrevive; cumprir
     a cota avanca para a fase 2 com 20 tiros novos; gastar o
     ultimo tiro sem a cota encerra o jogo (SEM SPRAY).
  3. picada: mosquito sobre a lata tira 1 coracao.
  4. fogo do joystick comeca (modo joystick): direita/sobe/
     desce movem e o fogo borrifa.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "mosquito"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/mosquito-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_game_state", "_can_x", "_can_y", "_score", "_phase_no",
             "_shots_left", "_kills_phase", "_quota", "_hearts",
             "_spray_active", "_shots_fired", "_kills_total",
             "_blocked_count", "_mosquitoes_active", "_spawn_timer",
             "_mosq_x", "_mosq_y", "_mosq_alive", "_mosq_vx",
             "_mosq_mode", "_mosq_base_y",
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

    def var(self, name, idx=0):
        addr = symbols[name] + idx * 2
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def varu(self, name):
        addr = symbols[name]
        return self.m.memory[addr] | (self.m.memory[addr + 1] << 8)

    def poke(self, name, value, idx=0):
        addr = symbols[name] + idx * 2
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
    sim.run(1.2)                        # passa o letreiro da fase
    return sim


def place_mosquito(sim, x, y):
    """So o mosquito 0 vivo, parado em (x,y), sem novos nascimentos."""
    for i in range(6):
        sim.poke("_mosq_alive", 0, i)
    sim.poke("_mosq_alive", 1, 0)
    sim.poke("_mosq_x", x, 0)
    sim.poke("_mosq_y", y, 0)
    sim.poke("_mosq_base_y", y, 0)
    sim.poke("_mosq_vx", 0, 0)
    sim.poke("_mosq_mode", 0, 0)
    sim.poke("_spawn_timer", 10000)


# ---------- cenario 1: titulo, M comeca, mover e borrifar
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
check("titulo desenhado (parede azul + assoalho amarelo)",
      sim.var("_game_state") == 0 and sim.colors()[2] > 6000
      and sim.colors()[1] > 3000,
      "estado=%d cores=%s" % (sim.var("_game_state"), sim.colors()))
best_title = (0, None)
for _ in range(12):
    sim.run(0.04)
    score_title = sim.colors()[1] + sim.colors()[3]
    if score_title > best_title[0]:
        best_title = (score_title,
                      bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class TitleSnap:
    def pixel(self, x, y):
        b = best_title[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(TitleSnap(), "/tmp/mosquito-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(1.2)
check("M comeca no modo teclado: fase 1, 20 tiros, cota 7, 3 coracoes",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_game_state") == 1 and sim.var("_phase_no") == 1
      and sim.var("_shots_left") == 20 and sim.var("_quota") == 7
      and sim.var("_hearts") == 3 and sim.varu("_score") == 0,
      "fase=%d tiros=%d cota=%d coracoes=%d" % (
          sim.var("_phase_no"), sim.var("_shots_left"),
          sim.var("_quota"), sim.var("_hearts")))
check("sala CG6 desenhada (4 cores presentes)",
      sim.colors()[0] > 800 and sim.colors()[1] > 3000
      and sim.colors()[2] > 6000 and sim.colors()[3] > 300,
      str(sim.colors()))
x0, y0 = sim.var("_can_x"), sim.var("_can_y")
sim.hold(0, 0x04, 0.6)                  # P direita
check("P move a lata para a direita", sim.var("_can_x") >= x0 + 8,
      "can_x %d -> %d" % (x0, sim.var("_can_x")))
sim.hold(7, 0x02, 0.6)                  # O esquerda
check("O move a lata para a esquerda", sim.var("_can_x") <= x0 + 2,
      "can_x -> %d" % sim.var("_can_x"))
sim.hold(1, 0x04, 0.6)                  # Q sobe (modo teclado)
check("Q sobe a lata sem cancelar", sim.var("_can_y") <= y0 - 8,
      "can_y %d -> %d" % (y0, sim.var("_can_y")))
sim.hold(1, 0x01, 0.6)                  # A desce
check("A desce a lata", sim.var("_can_y") >= y0 - 2,
      "can_y -> %d" % sim.var("_can_y"))
sim.run(1.5)
check("mosquitos nascem na sala", sim.var("_mosquitoes_active") >= 1,
      "ativos=%d" % sim.var("_mosquitoes_active"))
shots0 = sim.var("_shots_left")
sim.pressed[5] = 0x02                   # M borrifa
sim.run(0.25)
spray_seen = sim.var("_spray_active")
sim.pressed[5] = 0
check("M borrifa e gasta 1 dos 20 tiros",
      sim.var("_shots_left") == shots0 - 1
      and sim.var("_shots_fired") >= 1 and spray_seen == 1,
      "tiros %d -> %d spray=%d" % (shots0, sim.var("_shots_left"),
                                   spray_seen))
sim.run(1.0)
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: matar, bloqueio, fase seguinte, sem spray
sim2 = start_keyboard()
sim2.poke("_can_x", 20)
sim2.poke("_can_y", 140)
place_mosquito(sim2, 20, 80)            # abaixo da prateleira: livre
sim2.pressed[5] = 0x02
sim2.run(0.2)
best = (0, None)
for _ in range(30):
    sim2.run(0.015)
    spray_px = 0
    for yy in range(56, 142):
        for xx in range(6, 46):
            if sim2.pixel(xx, yy) == 0:
                spray_px += 1
    for yy in range(140, 158):
        for xx in range(20, 32):
            if sim2.pixel(xx, yy) == 3:
                spray_px += 4
    if spray_px > best[0]:
        best = (spray_px, bytes(sim2.m.memory[0x8000:0x8000 + 6144]))
sim2.pressed[5] = 0
sim2.run(0.8)


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")
check("cone livre mata o mosquito (+100)",
      sim2.var("_kills_total") >= 1 and sim2.varu("_score") >= 100
      and sim2.var("_mosq_alive", 0) == 0,
      "mortos=%d pontos=%d" % (sim2.var("_kills_total"),
                               sim2.varu("_score")))
check("placar espelhado em MC_SCOREA (pontos/10)",
      sim2.m.memory[0x0123] == sim2.varu("_score") // 10,
      "MC_SCOREA=%d pontos=%d" % (sim2.m.memory[0x0123],
                                  sim2.varu("_score")))
sim2.run(1.6)                           # espera o resfriamento
sim2.poke("_can_x", 58)                 # centro 64, sob o abajur
sim2.poke("_can_y", 100)
place_mosquito(sim2, 58, 24)            # atras do abajur (54,36,20x12)
kills0 = sim2.var("_kills_total")
sim2.press(5, 0x02, 0.25)               # borrifa: obstaculo bloqueia
sim2.run(0.8)
check("obstaculo bloqueia o spray e o mosquito sobrevive",
      sim2.var("_mosq_alive", 0) == 1
      and sim2.var("_kills_total") == kills0
      and sim2.var("_blocked_count") > 0,
      "vivo=%d mortos=%d bloqueios=%d" % (
          sim2.var("_mosq_alive", 0), sim2.var("_kills_total"),
          sim2.var("_blocked_count")))
sim2.run(1.6)
sim2.poke("_kills_phase", sim2.var("_quota") - 1)
sim2.poke("_can_x", 20)
sim2.poke("_can_y", 140)
place_mosquito(sim2, 20, 80)
sim2.press(5, 0x02, 0.25)               # mata o da cota
sim2.run(1.8)                           # bonus + letreiro da fase 2
check("cumprir a cota avanca de fase com 20 tiros novos",
      sim2.var("_phase_no") == 2 and sim2.var("_shots_left") == 20
      and sim2.var("_quota") == 8 and sim2.var("_game_state") == 1,
      "fase=%d tiros=%d cota=%d pontos=%d" % (
          sim2.var("_phase_no"), sim2.var("_shots_left"),
          sim2.var("_quota"), sim2.varu("_score")))
sim2.poke("_kills_phase", 0)
sim2.poke("_shots_left", 1)
sim2.poke("_can_x", 2)
place_mosquito(sim2, 100, 24)           # longe do cone
sim2.press(5, 0x02, 0.25)               # ultimo tiro, erra
sim2.run(1.5)
check("acabar os 20 tiros sem a cota encerra o jogo",
      sim2.var("_shots_left") == 0 and sim2.var("_game_state") == 2,
      "tiros=%d estado=%d" % (sim2.var("_shots_left"),
                              sim2.var("_game_state")))

# ---------- cenario 3: picada
sim3 = start_keyboard()
place_mosquito(sim3, sim3.var("_can_x"), sim3.var("_can_y"))
sim3.run(0.8)
check("mosquito na lata pica e tira 1 coracao",
      sim3.var("_hearts") == 2 and sim3.var("_game_state") == 1,
      "coracoes=%d estado=%d" % (sim3.var("_hearts"),
                                 sim3.var("_game_state")))

# ---------- cenario 4: fogo do joystick comeca (modo joystick)
sim4 = Sim()
sim4.run(2)
sim4.press(1, 0x20)                     # fogo / tecla 9
sim4.run(1.2)
check("fogo comeca no modo joystick",
      sim4.var("_control_joystick_mode") == 1
      and sim4.var("_game_state") == 1
      and sim4.var("_shots_left") == 20)
x0, y0 = sim4.var("_can_x"), sim4.var("_can_y")
sim4.hold(1, 0x10, 0.6)                 # joystick direita
check("joystick direita move a lata", sim4.var("_can_x") >= x0 + 8,
      "can_x %d -> %d" % (x0, sim4.var("_can_x")))
sim4.hold(1, 0x02, 0.6)                 # joystick cima
check("joystick cima sobe a lata", sim4.var("_can_y") <= y0 - 8,
      "can_y %d -> %d" % (y0, sim4.var("_can_y")))
sim4.hold(1, 0x04, 0.6)                 # joystick baixo (bit Q)
check("joystick baixo desce a lata no modo joystick",
      sim4.var("_can_y") >= y0 - 2,
      "can_y -> %d" % sim4.var("_can_y"))
sim4.press(1, 0x20, 0.25)               # fogo borrifa
sim4.run(0.5)
check("fogo do joystick borrifa e gasta tiro",
      sim4.var("_shots_left") == 19 and sim4.var("_shots_fired") == 1,
      "tiros=%d" % sim4.var("_shots_left"))
check("nao travou (halted=False)", not sim4.m.halted)

passed = 0
for ok in checks:
    if ok:
        passed += 1
print("SMOKE TEST:", "OK" if passed == len(checks) else "FALHOU",
      "(%d/%d verificacoes)" % (passed, len(checks)))
sys.exit(0 if passed == len(checks) else 1)
