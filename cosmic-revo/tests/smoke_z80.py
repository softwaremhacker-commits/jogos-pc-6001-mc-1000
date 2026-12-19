#!/usr/bin/env python3
"""Smoke test do binario do COSMIC REVO num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): 3 vidas/onda 1/orbita estavel,
     nave avanca no sentido horario, inimigos nascem orbitando
     no sentido contrario, P acelera e a orbita sobe, O freia e
     a gravidade puxa para baixo, Q afasta, A aproxima, M atira.
  2. tiro radial destroi inimigo e pontua; limpar a onda avanca
     para a onda 2 com bonus.
  3. cair no planeta e escapar da orbita perdem vida e renascem
     em orbita estavel.
  4. fogo do joystick comeca (modo joystick): acelera/afasta/
     aproxima/atira pelo joystick.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "cosmic-revo"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/cosmic-revo-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_ship_x", "_ship_y", "_ship_angle", "_ship_radius",
             "_ship_r_fp", "_ship_angvel", "_score", "_lives",
             "_wave", "_kills_count", "_deaths_count",
             "_shots_fired", "_enemies_alive", "_enemies_spawned",
             "_wave_quota", "_invuln", "_en_on", "_en_angle",
             "_en_ang_fp", "_en_rbase", "_en_hp",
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


def ang_delta(a, b):
    d = (a - b) & 255
    return d - 256 if d > 127 else d


def start_keyboard():
    sim = Sim()
    sim.run(4)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim


def keep_invuln(sim):
    sim.poke("_invuln", 300)


# ---------- cenario 1: titulo, M comeca, pilotar a orbita
sim = Sim()
sim.run(4)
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
check("tela de titulo desenhada (espaco azul + planeta verde)",
      sim.colors()[2] > 12000 and sim.colors()[0] > 1000
      and sim.colors()[1] > 300,
      str(sim.colors()))
save_images(sim, "/tmp/cosmic-revo-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: 3 vidas, onda 1, orbita estavel",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_lives") == 3 and sim.var("_wave") == 1
      and 36 <= sim.var("_ship_radius") <= 44
      and sim.var("_ship_angvel") == 26,
      "vidas=%d onda=%d raio=%d vel=%d" % (sim.var("_lives"),
      sim.var("_wave"), sim.var("_ship_radius"),
      sim.var("_ship_angvel")))
check("espaco CG6 desenhado (azul dominante + HUD/planeta verdes)",
      sim.colors()[2] > 15000 and sim.colors()[0] > 1500,
      str(sim.colors()))
a0 = sim.var("_ship_angle")
sim.run(1, sample=keep_invuln)
check("nave orbita (angulo avanca no sentido horario)",
      ang_delta(sim.var("_ship_angle"), a0) > 20,
      "angulo %d -> %d" % (a0, sim.var("_ship_angle")))
max_en = [0]
sim.run(3, sample=lambda s: (keep_invuln(s),
        max_en.__setitem__(0, max(max_en[0],
                                  s.var("_enemies_alive")))))
check("inimigos nascem em orbita", max_en[0] >= 1,
      "max vivos=%d" % max_en[0])
# sentido contrario: o angulo do inimigo 0 diminui
idx = None
for i in range(6):
    if sim.var("_en_on", i):
        idx = i
        break
if idx is None:
    check("inimigo orbita no sentido contrario", False, "sem inimigo")
else:
    ea0 = sim.var("_en_angle", idx)
    sim.run(1, sample=keep_invuln)
    check("inimigo orbita no sentido contrario",
          sim.var("_en_on", idx) == 0
          or ang_delta(sim.var("_en_angle", idx), ea0) < -5,
          "angulo inimigo %d -> %d" % (ea0, sim.var("_en_angle", idx)))
r0, v0 = sim.var("_ship_radius"), sim.var("_ship_angvel")
sim.pressed[0] = 0x04                   # P acelera (prograda)
sim.run(1.2, sample=keep_invuln)
sim.pressed[0] = 0
check("P acelera e a orbita sobe",
      sim.var("_ship_angvel") > v0 + 6
      and sim.var("_ship_radius") > r0 + 3,
      "vel %d->%d raio %d->%d" % (v0, sim.var("_ship_angvel"),
      r0, sim.var("_ship_radius")))
r0, v0 = sim.var("_ship_radius"), sim.var("_ship_angvel")
sim.pressed[7] = 0x02                   # O freia (retrograda)
sim.run(1.6, sample=keep_invuln)
sim.pressed[7] = 0
sim.run(0.5, sample=keep_invuln)
check("O freia e a gravidade puxa a orbita para baixo",
      sim.var("_ship_angvel") < v0 - 6
      and sim.var("_ship_radius") < r0 - 3,
      "vel %d->%d raio %d->%d" % (v0, sim.var("_ship_angvel"),
      r0, sim.var("_ship_radius")))
sim.poke("_ship_angvel", 26)
sim.poke("_ship_r_fp", 40 * 16)
sim.run(0.5, sample=keep_invuln)
r0 = sim.var("_ship_radius")
sim.pressed[1] = 0x04                   # Q empuxo para fora
sim.run(0.5, sample=keep_invuln)
sim.pressed[1] = 0
check("Q afasta a nave do planeta", sim.var("_ship_radius") > r0 + 2,
      "raio %d -> %d" % (r0, sim.var("_ship_radius")))
sim.poke("_ship_r_fp", 44 * 16)
sim.run(0.3, sample=keep_invuln)
r0 = sim.var("_ship_radius")
sim.pressed[1] = 0x01                   # A empuxo para dentro
sim.run(0.5, sample=keep_invuln)
sim.pressed[1] = 0
check("A aproxima a nave do planeta",
      sim.var("_ship_radius") < r0 - 2,
      "raio %d -> %d" % (r0, sim.var("_ship_radius")))
shots0 = sim.var("_shots_fired")
sim.pressed[5] = 0x02                   # M atira
sim.run(0.6, sample=keep_invuln)
sim.pressed[5] = 0
check("M atira para fora", sim.var("_shots_fired") > shots0,
      "tiros=%d" % sim.var("_shots_fired"))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: planeta, aneis, nave e inimigos (melhor quadro)
sim.poke("_ship_angvel", 26)
sim.poke("_ship_r_fp", 40 * 16)
best = (0, None)
for _ in range(50):
    sim.run(0.1)
    if sim.var("_lives") < 3:
        break
    frame_score = (sim.var("_enemies_alive") * 1000
                   + sim.colors()[3] * 4 + sim.colors()[1])
    if frame_score > best[0]:
        best = (frame_score, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: destruir inimigo e limpar a onda
sim2 = start_keyboard()
kills0 = sim2.var("_kills_count")
score0 = sim2.varu("_score")


def hold_target(s):
    keep_invuln(s)
    s.poke("_en_on", 1, 0)
    s.poke("_en_hp", 1, 0)
    s.poke("_en_ang_fp", (s.var("_ship_angle") & 255) << 4, 0)
    s.poke("_en_rbase", s.var("_ship_radius") + 14, 0)


sim2.pressed[5] = 0x02                  # M atirando
sim2.run(1.2, sample=hold_target)
sim2.pressed[5] = 0
sim2.run(0.3, sample=keep_invuln)
check("tiro radial destroi inimigo e pontua",
      sim2.var("_kills_count") > kills0
      and sim2.varu("_score") >= score0 + 150,
      "destruidos=%d pontos %d->%d" % (sim2.var("_kills_count"),
      score0, sim2.varu("_score")))


def clear_wave(s):
    keep_invuln(s)
    if s.var("_wave") != 1:
        return
    s.poke("_enemies_spawned", s.var("_wave_quota"))
    for i in range(6):
        s.poke("_en_on", 0, i)
    s.poke("_enemies_alive", 0)


score0 = sim2.varu("_score")
sim2.run(0.6, sample=clear_wave)
check("limpar a onda avanca com bonus",
      sim2.var("_wave") == 2 and sim2.varu("_score") >= score0 + 500,
      "onda=%d pontos %d->%d" % (sim2.var("_wave"), score0,
      sim2.varu("_score")))

# ---------- cenario 3: cair no planeta e escapar perdem vida
sim3 = start_keyboard()
sim3.poke("_ship_r_fp", 18 * 16)        # dentro do planeta
sim3.run(2.5)
check("cair no planeta perde vida e renasce em orbita estavel",
      sim3.var("_deaths_count") >= 1 and sim3.var("_lives") == 2
      and 36 <= sim3.var("_ship_radius") <= 44,
      "mortes=%d vidas=%d raio=%d" % (sim3.var("_deaths_count"),
      sim3.var("_lives"), sim3.var("_ship_radius")))
sim3.poke("_invuln", 0)
sim3.poke("_ship_r_fp", 63 * 16)        # fora da orbita
sim3.run(2.5)
check("escapar da orbita perde vida",
      sim3.var("_deaths_count") >= 2 and sim3.var("_lives") == 1,
      "mortes=%d vidas=%d" % (sim3.var("_deaths_count"),
      sim3.var("_lives")))

# ---------- cenario 4: fogo do joystick comeca (modo joystick)
sim4 = Sim()
sim4.run(4)
sim4.press(1, 0x20)                     # fogo / tecla 9
sim4.run(0.5)
check("fogo comeca no modo joystick",
      sim4.var("_control_joystick_mode") == 1
      and sim4.var("_lives") == 3 and sim4.var("_wave") == 1)
v0 = sim4.var("_ship_angvel")
sim4.pressed[1] = 0x10                  # joystick direita (acelera)
sim4.run(1, sample=keep_invuln)
sim4.pressed[1] = 0
check("joystick direita acelera a orbita",
      sim4.var("_ship_angvel") > v0 + 4,
      "vel %d -> %d" % (v0, sim4.var("_ship_angvel")))
sim4.poke("_ship_angvel", 26)
sim4.poke("_ship_r_fp", 40 * 16)
sim4.run(0.3, sample=keep_invuln)
r0 = sim4.var("_ship_radius")
sim4.pressed[1] = 0x02                  # joystick cima (afasta)
sim4.run(0.5, sample=keep_invuln)
sim4.pressed[1] = 0
check("joystick cima afasta do planeta",
      sim4.var("_ship_radius") > r0 + 2,
      "raio %d -> %d" % (r0, sim4.var("_ship_radius")))
sim4.poke("_ship_r_fp", 44 * 16)
sim4.run(0.3, sample=keep_invuln)
r0 = sim4.var("_ship_radius")
sim4.pressed[1] = 0x04                  # joystick baixo (aproxima)
sim4.run(0.5, sample=keep_invuln)
sim4.pressed[1] = 0
check("joystick baixo aproxima no modo joystick",
      sim4.var("_ship_radius") < r0 - 2,
      "raio %d -> %d" % (r0, sim4.var("_ship_radius")))
shots0 = sim4.var("_shots_fired")
sim4.pressed[1] = 0x20                  # fogo atira
sim4.run(0.6, sample=keep_invuln)
sim4.pressed[1] = 0
check("fogo do joystick atira", sim4.var("_shots_fired") > shots0,
      "tiros=%d" % sim4.var("_shots_fired"))
check("nao travou (halted=False)", not sim4.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
