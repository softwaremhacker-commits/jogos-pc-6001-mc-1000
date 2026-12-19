#!/usr/bin/env python3
"""Smoke test do binario do SPACE SATAN 1 num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): onda 1 com 10 demonios,
     3 vidas, 3 bombas; O/P move a nave; Q lanca a bomba e a
     explosao mata demonios em area e pontua.
  2. tiro: segurar M atira e mata demonio da formacao.
  3. onda limpa avanca; onda 4 e a do chefe; tiro no chefe
     com 1 HP mata, pontua e volta as ondas de demonios.
  4. formacao descendo ate a nave com 1 vida: fim de jogo e
     fogo volta ao titulo.
  5. fogo do joystick comeca (modo joystick): direita move,
     cima lanca bomba, fogo atira.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "space-satan"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/space-satan-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_ship_x", "_score", "_lives", "_wave", "_bombs",
             "_demons_alive", "_boss_active", "_boss_hp", "_boss_x",
             "_form_x", "_form_y", "_shots_fired", "_bombs_used",
             "_kills", "_game_state", "_control_joystick_mode",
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

    def hold(self, line, mask, sec, sample=None):
        self.pressed[line] = mask
        self.run(sec, sample=sample)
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
    sim.run(3.5)                        # faixa "ONDA 1" + cena + inicio
    return sim


# ---------- cenario 1: titulo, M comeca, move, bomba em area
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
check("tela de titulo desenhada (ceu azul, demonios vermelhos)",
      sim.colors()[2] > 12000 and sim.colors()[3] > 800
      and sim.colors()[1] > 300 and sim.var("_game_state") == 0,
      str(sim.colors()))
sim.run(0.2)
save_images(sim, "/tmp/space-satan-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(3.5)
check("M comeca no modo teclado: onda 1, 10 demonios, 3 vidas/bombas",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_game_state") == 1
      and sim.var("_wave") == 1 and sim.var("_demons_alive") == 10
      and sim.var("_lives") == 3 and sim.var("_bombs") == 3
      and sim.varu("_score") == 0,
      "onda=%d demonios=%d vidas=%d bombas=%d" % (
          sim.var("_wave"), sim.var("_demons_alive"),
          sim.var("_lives"), sim.var("_bombs")))
check("espaco CG6 desenhado (azul + vermelho + amarelo)",
      sim.colors()[2] > 15000 and sim.colors()[3] > 1200
      and sim.colors()[1] > 150,
      str(sim.colors()))
x0 = sim.var("_ship_x")
sim.hold(0, 0x04, 0.8)                  # P direita
check("P move a nave para a direita", sim.var("_ship_x") >= x0 + 24,
      "ship_x %d -> %d" % (x0, sim.var("_ship_x")))
x1 = sim.var("_ship_x")
sim.hold(7, 0x02, 0.8)                  # O esquerda
check("O move a nave para a esquerda", sim.var("_ship_x") <= x1 - 24,
      "ship_x %d -> %d" % (x1, sim.var("_ship_x")))

# previa de jogo: nave atirando sob a formacao
def pin(s):
    s.poke("_form_x", 22)
    s.poke("_form_y", 26)
    s.poke("_ship_x", 58)
sim.hold(5, 0x02, 0.35, sample=pin)     # M atira
best = (0, None)
for _ in range(10):
    sim.run(0.02, sample=pin)
    red = sim.colors()[3]
    if red > best[0]:
        best = (red, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")
sim.run(0.5, sample=pin)

# bomba em area sobre a formacao fixada
kills0 = sim.var("_kills")
sim.pressed[1] = 0x04                   # Q lanca a bomba
sim.run(0.2, sample=pin)
sim.pressed[1] = 0
sim.run(1.2, sample=pin)
check("Q lanca a bomba e a explosao mata em area",
      sim.var("_bombs_used") == 1 and sim.var("_bombs") == 2
      and sim.var("_kills") >= kills0 + 3
      and sim.varu("_score") > 0,
      "bombas=%d mortes=%d pontos=%d" % (
          sim.var("_bombs"), sim.var("_kills"), sim.varu("_score")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: tiro mata demonio
sim2 = start_keyboard()
sim2.hold(5, 0x02, 2.5, sample=pin)     # M segurado atira
check("tiro mata demonio da formacao e pontua",
      sim2.var("_shots_fired") >= 2 and sim2.var("_kills") >= 1
      and sim2.varu("_score") >= 10,
      "tiros=%d mortes=%d pontos=%d" % (
          sim2.var("_shots_fired"), sim2.var("_kills"),
          sim2.varu("_score")))

# ---------- cenario 3: ondas e chefe
sim3 = start_keyboard()
sim3.poke("_demons_alive", 0)
sim3.run(4)                             # faixa + cena + onda 2
check("onda limpa avanca para a onda 2 com bonus e bomba",
      sim3.var("_wave") == 2 and sim3.var("_demons_alive") == 10
      and sim3.varu("_score") >= 100 and sim3.var("_bombs") == 4,
      "onda=%d demonios=%d pontos=%d bombas=%d" % (
          sim3.var("_wave"), sim3.var("_demons_alive"),
          sim3.varu("_score"), sim3.var("_bombs")))
sim3.poke("_wave", 3)
sim3.poke("_demons_alive", 0)
sim3.run(4)                             # faixa + cena + onda 4
check("onda 4 e a do chefe",
      sim3.var("_wave") == 4 and sim3.var("_boss_active") == 1
      and sim3.var("_boss_hp") == 22,
      "onda=%d chefe=%d hp=%d" % (sim3.var("_wave"),
      sim3.var("_boss_active"), sim3.var("_boss_hp")))

def pin_boss(s):
    s.poke("_boss_x", 52)
    s.poke("_ship_x", 58)
sim3.poke("_boss_hp", 1)
sim3.hold(5, 0x02, 1.5, sample=pin_boss)
sim3.run(4)                             # faixa + cena + onda 5
check("matar o chefe pontua, espelha o placar e volta aos demonios",
      sim3.var("_wave") == 5 and sim3.var("_boss_active") == 0
      and sim3.var("_demons_alive") == 10
      and sim3.varu("_score") >= 700
      and sim3.m.memory[0x123] == sim3.varu("_score") // 100,
      "onda=%d pontos=%d espelho=%d" % (sim3.var("_wave"),
      sim3.varu("_score"), sim3.m.memory[0x123]))

# ---------- cenario 4: invasao, fim de jogo, volta ao titulo
sim4 = start_keyboard()
sim4.poke("_lives", 1)
poke_hold(sim4, {"_form_y": 150}, 1.5)
sim4.run(1.5)
check("formacao na nave com 1 vida: fim de jogo",
      sim4.var("_lives") == 0 and sim4.var("_game_state") == 2,
      "vidas=%d estado=%d" % (sim4.var("_lives"),
      sim4.var("_game_state")))
sim4.press(5, 0x02)
sim4.run(0.5)
check("fogo volta ao titulo", sim4.var("_game_state") == 0,
      "estado=%d" % sim4.var("_game_state"))

# ---------- cenario 5: joystick comeca e controla
sim5 = Sim()
sim5.run(2)
sim5.press(1, 0x20)                     # fogo do joystick
sim5.run(3.5)
check("fogo comeca no modo joystick",
      sim5.var("_control_joystick_mode") == 1
      and sim5.var("_game_state") == 1
      and sim5.var("_demons_alive") == 10)
x0 = sim5.var("_ship_x")
sim5.hold(1, 0x10, 0.8)                 # joystick direita
check("joystick direita move a nave", sim5.var("_ship_x") >= x0 + 24,
      "ship_x %d -> %d" % (x0, sim5.var("_ship_x")))
sim5.press(1, 0x02, 0.2)                # joystick cima: bomba
sim5.run(0.3)
check("joystick cima lanca a bomba", sim5.var("_bombs_used") >= 1,
      "bombas usadas=%d" % sim5.var("_bombs_used"))
sim5.hold(1, 0x20, 0.5)                 # fogo atira
check("fogo do joystick atira", sim5.var("_shots_fired") >= 1,
      "tiros=%d" % sim5.var("_shots_fired"))
check("nao travou (halted=False)", not sim5.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
