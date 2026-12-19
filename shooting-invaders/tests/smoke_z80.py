#!/usr/bin/env python3
"""Smoke test do binario do SHOOTING INVADERS num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): 3 vidas, onda 1, 40 invasores,
     P/O movem o canhao, M atira, formacao marcha.
  2. tiro mata o ultimo invasor (poke) -> pontua e abre a onda 2.
  3. tiro corroi o escudo (poke do tiro sob o escudo).
  4. bomba atinge o canhao (poke) -> perde vida e renasce.
  5. nave-mae (poke) atingida -> bonus de 50 a 300.
  6. formacao na borda desce e inverte; dizimada, acelera.
  7. invasao ate o canhao (poke) -> fim de jogo.
  8. fogo do joystick comeca (modo joystick): direita e tiro.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "shooting-invaders"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/shooting-invaders-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_cannon_x", "_score", "_lives", "_wave",
             "_invaders_alive", "_form_x", "_form_y", "_form_dir",
             "_form_interval", "_step_count", "_descend_count",
             "_shots_count", "_kills_count", "_deaths_count",
             "_shield_cells", "_bullet_active", "_bullet_x",
             "_bullet_y", "_bombs_active", "_bomb_x", "_bomb_y",
             "_bomb_on", "_mothership_active", "_mothership_x",
             "_mothership_y", "_invaded", "_invader_alive",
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
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim


def leave_one_invader(sim, row=4, col=3):
    addr = symbols["_invader_alive"]
    for i in range(40):
        sim.m.memory[addr + i] = 1 if i == row * 8 + col else 0
    sim.poke("_invaders_alive", 1)


# ---------- cenario 1: titulo, M comeca, mover/atirar/marchar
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
check("tela de titulo desenhada (fundo azul + verde/amarelo/vermelho)",
      sim.colors()[2] > 15000 and sim.colors()[0] > 400
      and sim.colors()[1] > 400 and sim.colors()[3] > 150,
      str(sim.colors()))
save_images(sim, "/tmp/shooting-invaders-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: 3 vidas, onda 1, 40 invasores",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_lives") == 3 and sim.var("_wave") == 1
      and sim.var("_invaders_alive") == 40
      and sim.varu("_score") == 0,
      "vidas=%d onda=%d vivos=%d" % (sim.var("_lives"),
      sim.var("_wave"), sim.var("_invaders_alive")))
check("campo CG6 desenhado (azul + invasores/escudos coloridos)",
      sim.colors()[2] > 15000 and sim.colors()[0] > 800
      and sim.colors()[1] > 300 and sim.colors()[3] > 100,
      str(sim.colors()))
check("escudos inteiros (4 escudos)", sim.var("_shield_cells") > 100,
      "celulas=%d" % sim.var("_shield_cells"))
x0 = sim.var("_cannon_x")
sim.hold(0, 0x04, 0.7)                  # P direita
check("P move o canhao para a direita",
      sim.var("_cannon_x") >= x0 + 10,
      "cannon_x %d -> %d" % (x0, sim.var("_cannon_x")))
x1 = sim.var("_cannon_x")
sim.hold(7, 0x02, 0.7)                  # O esquerda
check("O move o canhao para a esquerda",
      sim.var("_cannon_x") <= x1 - 10,
      "cannon_x %d -> %d" % (x1, sim.var("_cannon_x")))
shots0 = sim.var("_shots_count")
sim.press(5, 0x02, 0.25)                # M atira
check("M atira (um tiro por vez)", sim.var("_shots_count") > shots0,
      "tiros=%d" % sim.var("_shots_count"))
steps0 = sim.var("_step_count")
fx0 = sim.var("_form_x")
sim.run(2.5)
check("formacao marcha sozinha",
      sim.var("_step_count") > steps0 and sim.var("_form_x") != fx0,
      "passos=%d form_x %d -> %d" % (sim.var("_step_count"), fx0,
      sim.var("_form_x")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: melhor quadro de uma janela (com bombas/tiro)
sim.pressed[5] = 0x02
best = (0, None)
for _ in range(60):
    sim.run(0.05)
    metric = sim.colors()[3] + sim.colors()[1]
    # evita capturar o quadro no meio do redesenho do placar
    if metric > best[0] and sim.pixel(28, 2) == 1 \
            and sim.pixel(46, 2) == 1:
        best = (metric, bytes(sim.m.memory[0x8000:0x8000 + 6144]))
sim.pressed[5] = 0


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: mata o ultimo invasor -> onda 2
sim2 = start_keyboard()
leave_one_invader(sim2, row=4, col=3)
# invasor em form_x+39, form_y+44; tiro pokado logo abaixo dele
# (o ultimo invasor marcha rapido demais p/ mirar do canhao)
poke_hold(sim2, {"_form_x": 13, "_form_y": 40, "_cannon_x": 52},
          0.15)
score0 = sim2.varu("_score")
sim2.poke("_bullet_x", 13 + 39 + 4)
sim2.poke("_bullet_y", 40 + 44 + 9)
sim2.poke("_bullet_active", 1)
sim2.run(3)
check("tiro mata invasor, pontua e abre a onda 2",
      sim2.var("_kills_count") >= 1 and sim2.varu("_score") > score0
      and sim2.var("_wave") == 2
      and sim2.var("_invaders_alive") == 40,
      "mortes=%d pontos=%d onda=%d vivos=%d" % (
      sim2.var("_kills_count"), sim2.varu("_score"),
      sim2.var("_wave"), sim2.var("_invaders_alive")))

# ---------- cenario 3: tiro corroi o escudo
sim3 = start_keyboard()
cells0 = sim3.var("_shield_cells")
poke_hold(sim3, {"_bullet_active": 1, "_bullet_x": 46,
                 "_bullet_y": 150}, 0.1)
sim3.run(0.6)
check("tiro corroi o escudo (celulas somem)",
      sim3.var("_shield_cells") < cells0,
      "celulas %d -> %d" % (cells0, sim3.var("_shield_cells")))

# ---------- cenario 4: bomba atinge o canhao
sim4 = start_keyboard()
cx = sim4.var("_cannon_x")
addr = symbols["_bomb_x"]
sim4.m.memory[addr] = (cx + 5) & 0xFF
sim4.m.memory[addr + 1] = ((cx + 5) >> 8) & 0xFF
addr = symbols["_bomb_y"]
sim4.m.memory[addr] = 160
sim4.m.memory[addr + 1] = 0
addr = symbols["_bomb_on"]
sim4.m.memory[addr] = 1
sim4.m.memory[addr + 1] = 0
sim4.poke("_bombs_active", 1)
sim4.run(3)
check("bomba atinge o canhao: perde vida e renasce",
      sim4.var("_deaths_count") >= 1 and sim4.var("_lives") == 2,
      "mortes=%d vidas=%d" % (sim4.var("_deaths_count"),
      sim4.var("_lives")))

# ---------- cenario 5: nave-mae bonus
sim5 = start_keyboard()
poke_hold(sim5, {"_mothership_active": 1, "_mothership_x": 58,
                 "_mothership_y": 17, "_bullet_active": 1,
                 "_bullet_x": 64, "_bullet_y": 26}, 0.1)
sim5.run(0.8)
check("nave-mae atingida da bonus (50 a 300)",
      sim5.var("_mothership_active") == 0
      and 50 <= sim5.varu("_score") <= 300,
      "pontos=%d" % sim5.varu("_score"))

# ---------- cenario 6: borda desce/inverte; dizimada acelera
sim6 = start_keyboard()
poke_hold(sim6, {"_form_x": 22, "_form_dir": 1}, 0.1)
fy0 = sim6.var("_form_y")
sim6.run(2)
check("formacao na borda desce e inverte o sentido",
      sim6.var("_descend_count") >= 1 and sim6.var("_form_y") > fy0
      and sim6.var("_form_dir") == -1,
      "descidas=%d form_y %d -> %d dir=%d" % (
      sim6.var("_descend_count"), fy0, sim6.var("_form_y"),
      sim6.var("_form_dir")))
iv_full = sim6.var("_form_interval")
leave_one_invader(sim6, row=0, col=0)
sim6.run(1)
check("formacao dizimada acelera (intervalo menor)",
      0 < sim6.var("_form_interval") < iv_full,
      "intervalo %d -> %d" % (iv_full, sim6.var("_form_interval")))

# ---------- cenario 7: invasao ate o canhao
sim7 = start_keyboard()
poke_hold(sim7, {"_form_y": 122}, 0.1)
sim7.run(3)
check("invasao chegando ao canhao encerra a partida",
      sim7.var("_invaded") == 1,
      "invaded=%d form_y=%d" % (sim7.var("_invaded"),
      sim7.var("_form_y")))

# ---------- cenario 8: fogo do joystick comeca (modo joystick)
sim8 = Sim()
sim8.run(2)
sim8.press(1, 0x20)                     # fogo / tecla 9
sim8.run(0.5)
check("fogo comeca no modo joystick",
      sim8.var("_control_joystick_mode") == 1
      and sim8.var("_lives") == 3
      and sim8.var("_invaders_alive") == 40)
x0 = sim8.var("_cannon_x")
sim8.hold(1, 0x10, 0.7)                 # joystick direita
check("joystick direita move o canhao",
      sim8.var("_cannon_x") >= x0 + 10,
      "cannon_x %d -> %d" % (x0, sim8.var("_cannon_x")))
shots0 = sim8.var("_shots_count")
sim8.press(1, 0x20, 0.25)               # fogo atira
check("fogo do joystick atira", sim8.var("_shots_count") > shots0,
      "tiros=%d" % sim8.var("_shots_count"))
check("nao travou (halted=False)", not sim8.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
