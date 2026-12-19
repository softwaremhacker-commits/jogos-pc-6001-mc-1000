#!/usr/bin/env python3
"""Smoke test do binario do TACOM ISLAND num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): O/P/Q/A move nos 4 sentidos,
     jangada bloqueada sem os tesouros, coleta de tesouro +100,
     pedra do M atordoa inimigo +50.
  2. coletar tudo e alcancar a jangada fecha a ilha (fase 2).
  3. encostar em inimigo perde vida; tempo acabar tambem.
  4. fogo do joystick comeca: 4 sentidos no modo joystick;
     fechar a ilha 5 e vitoria e fogo volta ao titulo.
"""


import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "tacom-island"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/tacom-island-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_player_x", "_player_y", "_score", "_lives",
             "_stage", "_items_left", "_items_collected",
             "_hits_count", "_stages_cleared", "_enemies_active",
             "_time_left", "_time_frames", "_stone_active",
             "_enemies", "_items", "_control_joystick_mode",
             "_ticks", "_invuln"):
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


def field(sim, base, i, size, off):
    addr = symbols[base] + i * size + off
    value = sim.m.memory[addr] | (sim.m.memory[addr + 1] << 8)
    return value - 0x10000 if value & 0x8000 else value


def poke_field(sim, base, i, size, off, value):
    addr = symbols[base] + i * size + off
    sim.m.memory[addr] = value & 0xFF
    sim.m.memory[addr + 1] = (value >> 8) & 0xFF


def enemy(sim, i, off):
    return field(sim, "_enemies", i, 14, off)


def item(sim, i, off):
    return field(sim, "_items", i, 6, off)


# ---------- cenario 1: titulo, M comeca, mover/coletar/atordoar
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
      sim.colors()[2] > 2500 and sim.colors()[1] > 4000
      and sim.colors()[0] > 1200,
      str(sim.colors()))
save_images(sim, "/tmp/tacom-island-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: 3 vidas, ilha 1, 6 tesouros",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_lives") == 3 and sim.var("_stage") == 1
      and sim.var("_items_left") == 6
      and sim.var("_enemies_active") == 3
      and 85 <= sim.var("_time_left") <= 90,
      "vidas=%d ilha=%d tesouros=%d inimigos=%d tempo=%d" %
      (sim.var("_lives"), sim.var("_stage"), sim.var("_items_left"),
       sim.var("_enemies_active"), sim.var("_time_left")))
check("ilha CG6 desenhada (verde + amarelo + azul + vermelho)",
      sim.colors()[0] > 1200 and sim.colors()[1] > 4000
      and sim.colors()[2] > 2500 and sim.colors()[3] > 200,
      str(sim.colors()))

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

sim.poke("_invuln", 10000)              # isola o teste de movimento
x0 = sim.var("_player_x")
sim.hold(0, 0x04, 0.6)                  # P direita
check("P move para a direita", sim.var("_player_x") >= x0 + 8,
      "player_x %d -> %d" % (x0, sim.var("_player_x")))
x1 = sim.var("_player_x")
sim.hold(7, 0x02, 0.6)                  # O esquerda
check("O move para a esquerda", sim.var("_player_x") <= x1 - 8,
      "player_x %d -> %d" % (x1, sim.var("_player_x")))
y0 = sim.var("_player_y")
sim.hold(1, 0x04, 0.6)                  # Q sobe (teclado)
check("Q sobe no modo teclado", sim.var("_player_y") <= y0 - 8,
      "player_y %d -> %d" % (y0, sim.var("_player_y")))
y1 = sim.var("_player_y")
sim.hold(1, 0x01, 0.6)                  # A desce
check("A desce", sim.var("_player_y") >= y1 + 8,
      "player_y %d -> %d" % (y1, sim.var("_player_y")))

# jangada bloqueada enquanto faltam tesouros
sim.poke("_player_x", 59)
sim.poke("_player_y", 44)
sim.hold(1, 0x04, 0.8)                  # Q rumo a jangada
check("jangada bloqueada sem todos os tesouros",
      sim.var("_player_y") >= 32 and sim.var("_stage") == 1
      and sim.var("_stages_cleared") == 0,
      "player_y=%d ilha=%d" % (sim.var("_player_y"), sim.var("_stage")))

# coleta de tesouro
score0 = sim.varu("_score")
left0 = sim.var("_items_left")
col0 = sim.var("_items_collected")
sim.poke("_player_x", item(sim, 0, 0))
sim.poke("_player_y", item(sim, 0, 2))
sim.run(0.4)
check("coleta tesouro (+100, falta um a menos)",
      sim.var("_items_left") == left0 - 1
      and sim.var("_items_collected") == col0 + 1
      and sim.varu("_score") >= score0 + 100,
      "faltam=%d coletados=%d pontos=%d" %
      (sim.var("_items_left"), sim.var("_items_collected"),
       sim.varu("_score")))
check("placar espelhado no modo de jogo (MC_SCOREA)",
      mem[0x123] == min(255, sim.varu("_score") // 100),
      "espelho=%d pontos=%d" % (mem[0x123], sim.varu("_score")))

# pedra arremessada atordoa o inimigo a frente (+50)
sim.poke("_player_x", 44)
sim.poke("_player_y", 110)
sim.hold(1, 0x04, 0.15)                 # Q: olha para cima
px, py = sim.var("_player_x"), sim.var("_player_y")
poke_field(sim, "_enemies", 0, 14, 0, px - 1)    # x
poke_field(sim, "_enemies", 0, 14, 2, py - 26)   # y
poke_field(sim, "_enemies", 0, 14, 4, 0)         # vx
poke_field(sim, "_enemies", 0, 14, 6, 0)         # vy
poke_field(sim, "_enemies", 0, 14, 10, 0)        # stun
score0 = sim.varu("_score")
sim.press(5, 0x02, 0.2)                 # M arremessa
sim.run(0.4)
check("pedra do M atordoa inimigo (+50)",
      enemy(sim, 0, 10) > 0 and sim.varu("_score") >= score0 + 50,
      "stun=%d pontos %d -> %d" %
      (enemy(sim, 0, 10), score0, sim.varu("_score")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: coletar tudo e ir a jangada fecha a ilha
sim2 = start_keyboard()
sim2.poke("_invuln", 10000)
score0 = sim2.varu("_score")
sim2.poke("_items_left", 0)
sim2.poke("_player_x", 59)
sim2.poke("_player_y", 24)
sim2.run(3.5)                           # banner + ilha 2
check("alcancar a jangada fecha a ilha (bonus e ilha 2)",
      sim2.var("_stage") == 2 and sim2.var("_stages_cleared") == 1
      and sim2.varu("_score") >= score0 + 250
      and sim2.var("_items_left") == 7
      and sim2.var("_enemies_active") == 4,
      "ilha=%d concluidas=%d pontos=%d tesouros=%d inimigos=%d" %
      (sim2.var("_stage"), sim2.var("_stages_cleared"),
       sim2.varu("_score"), sim2.var("_items_left"),
       sim2.var("_enemies_active")))

# ---------- cenario 3: inimigo e tempo tiram vida
sim3 = start_keyboard()
hit = False
for _ in range(200):
    sim3.run(0.05)
    sim3.poke("_player_x", enemy(sim3, 0, 0))
    sim3.poke("_player_y", enemy(sim3, 0, 2))
    if sim3.var("_hits_count") >= 1:
        hit = True
        break
sim3.run(1.5)                           # animacao da batida
check("encostar em inimigo perde vida e renasce na praia",
      hit and sim3.var("_lives") == 2
      and sim3.var("_player_y") >= 150,
      "batidas=%d vidas=%d player_y=%d" %
      (sim3.var("_hits_count"), sim3.var("_lives"),
       sim3.var("_player_y")))
sim3.poke("_time_frames", 30)           # 1 segundo para o fim
sim3.run(3.0)
check("tempo acabar perde vida e reinicia o relogio",
      sim3.var("_lives") == 1 and sim3.var("_time_left") > 60,
      "vidas=%d tempo=%d" % (sim3.var("_lives"),
                             sim3.var("_time_left")))

# ---------- cenario 4: joystick + vitoria na ilha 5
sim4 = Sim()
sim4.run(2)
sim4.press(1, 0x20)                     # fogo / tecla 9
sim4.run(0.5)
check("fogo comeca no modo joystick",
      sim4.var("_control_joystick_mode") == 1
      and sim4.var("_lives") == 3 and sim4.var("_stage") == 1)
sim4.poke("_invuln", 10000)
x0 = sim4.var("_player_x")
sim4.hold(1, 0x10, 0.6)                 # joystick direita
check("joystick direita move", sim4.var("_player_x") >= x0 + 8,
      "player_x %d -> %d" % (x0, sim4.var("_player_x")))
y0 = sim4.var("_player_y")
sim4.hold(1, 0x02, 0.6)                 # joystick cima
check("joystick cima move", sim4.var("_player_y") <= y0 - 8,
      "player_y %d -> %d" % (y0, sim4.var("_player_y")))
y1 = sim4.var("_player_y")
sim4.hold(1, 0x04, 0.6)                 # joystick baixo (bit Q)
check("joystick baixo desce no modo joystick",
      sim4.var("_player_y") >= y1 + 8,
      "player_y %d -> %d" % (y1, sim4.var("_player_y")))
x1 = sim4.var("_player_x")
sim4.hold(1, 0x08, 0.6)                 # joystick esquerda
check("joystick esquerda move", sim4.var("_player_x") <= x1 - 8,
      "player_x %d -> %d" % (x1, sim4.var("_player_x")))
sim4.poke("_stage", 5)
sim4.poke("_items_left", 0)
sim4.poke("_player_x", 59)
sim4.poke("_player_y", 24)
sim4.run(5.0)                           # banner VITORIA + fim
check("fechar a ilha 5 e vitoria",
      sim4.var("_stages_cleared") >= 1
      and sim4.varu("_score") >= 1250,
      "concluidas=%d pontos=%d" %
      (sim4.var("_stages_cleared"), sim4.varu("_score")))
sim4.press(1, 0x20)                     # fogo volta ao titulo
sim4.run(1.0)
check("fogo volta ao titulo apos a vitoria",
      sim4.var("_stage") == 1 and sim4.colors()[1] > 4000,
      "ilha=%d cores=%s" % (sim4.var("_stage"), sim4.colors()))
check("nao travou (halted=False)", not sim4.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
