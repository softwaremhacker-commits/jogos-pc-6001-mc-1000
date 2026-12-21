#!/usr/bin/env python3
"""Smoke test do binario do SLENDER ISLAND num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): empuxo P/Q/A/O com inercia
     (velocidade persiste apos soltar), M atira, esquadrao surge.
  2. tiro derruba inimigo (+100) e lider (+200).
  3. inimigo atravessando bombardeia a ilha (hp cai).
  4. colisao mata e renasce; ilha destruida encerra.
  5. limpar a cota vence a onda e sobe a seguinte.
  6. game over com 1 vida e recomeco.
  7. fogo do joystick comeca: direita empurra, cima empurra,
     baixo (bit Q) empurra p/ baixo no modo joystick.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "slender-island"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/slender-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_hero_x", "_hero_y", "_vel_x", "_vel_y",
             "_wave_no", "_score", "_lives", "_invuln",
             "_kills_count", "_shots_count", "_deaths_count",
             "_waves_cleared", "_targets_left", "_island_hp",
             "_escapes_count", "_enemy_x", "_enemy_y",
             "_enemy_on", "_bolt_x", "_bolt_y", "_bolt_on",
             "_ebolt_x", "_ebolt_y", "_ebolt_on",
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

    def poke_at(self, name, index, value):
        addr = symbols[name] + index * 2
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def var_at(self, name, index):
        addr = symbols[name] + index * 2
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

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


# ---------- cenario 1: titulo, M comeca, empuxo/inercia/tiro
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
check("tela de titulo desenhada (mar azul + amarelo)",
      sim.colors()[2] > 8000 and sim.colors()[1] > 800,
      str(sim.colors()))
best = (0, None)
for _ in range(30):
    sim.run(0.02)
    c = sim.colors()
    score_img = c[0] + c[1] + c[3]
    if score_img > best[0]:
        best = (score_img, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class SnapTitle:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(SnapTitle(), "/tmp/slender-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: 3 vidas, onda 1, ilha 6, cota 12",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_lives") == 3 and sim.var("_wave_no") == 1
      and sim.var("_island_hp") == 6
      and sim.var("_targets_left") == 12,
      "vidas=%d onda=%d ilha=%d alvos=%d" % (sim.var("_lives"),
      sim.var("_wave_no"), sim.var("_island_hp"),
      sim.var("_targets_left")))
check("cena CG6 desenhada (4 cores: mar/areia/vegetacao/perigo)",
      sim.colors()[0] > 300 and sim.colors()[1] > 500
      and sim.colors()[2] > 8000 and sim.colors()[3] > 100,
      str(sim.colors()))
sim.run(2.5)
active = sum(1 for i in range(8) if sim.var_at("_enemy_on", i))
check("esquadrao em formacao surge sobre a ilha", active >= 3,
      "ativos=%d" % active)
poke_hold(sim, {"_hero_x": 16, "_hero_y": 150, "_vel_x": 0,
                "_vel_y": 0, "_invuln": 600}, 0.1)
sim.hold(0, 0x04, 0.5)                  # P direita
vx1 = sim.var("_vel_x")
x1 = sim.var("_hero_x")
sim.run(0.5)                            # sem tecla: desliza
check("empuxo P acelera e a inercia mantem o deslize sem tecla",
      vx1 > 15 and sim.var("_hero_x") > x1 + 4
      and sim.var("_vel_x") > 5,
      "vel_x=%d->%d x=%d->%d" % (vx1, sim.var("_vel_x"), x1,
      sim.var("_hero_x")))
sim.hold(7, 0x02, 1.2)                  # O esquerda
check("empuxo contrario O freia e inverte a velocidade",
      sim.var("_vel_x") < 0, "vel_x=%d" % sim.var("_vel_x"))
poke_hold(sim, {"_hero_x": 58, "_hero_y": 140, "_vel_x": 0,
                "_vel_y": 0, "_invuln": 600}, 0.1)
sim.hold(1, 0x04, 0.6)                  # Q cima
check("Q empurra p/ cima no modo teclado (sem cancelar)",
      sim.var("_vel_y") < -10 and sim.var("_hero_y") < 140,
      "vel_y=%d y=%d" % (sim.var("_vel_y"), sim.var("_hero_y")))
poke_hold(sim, {"_hero_x": 58, "_hero_y": 60, "_vel_x": 0,
                "_vel_y": 0, "_invuln": 600}, 0.1)
sim.hold(1, 0x01, 0.6)                  # A baixo
check("A empurra p/ baixo", sim.var("_vel_y") > 10,
      "vel_y=%d" % sim.var("_vel_y"))
shots0 = sim.var("_shots_count")
sim.press(5, 0x02, 0.2)
check("M atira", sim.var("_shots_count") > shots0,
      "tiros=%d" % sim.var("_shots_count"))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

def pose_preview(s):
    s.poke("_hero_x", 24)
    s.poke("_hero_y", 150)
    s.poke("_vel_x", 0)
    s.poke("_vel_y", 0)
    s.poke("_invuln", 0)
    for i, (ex, ey) in enumerate([(46, 34), (30, 22), (62, 22),
                                  (78, 34)]):
        s.poke_at("_enemy_x", i, ex)
        s.poke_at("_enemy_y", i, ey)
        s.poke_at("_enemy_on", i, 1)
    for i in range(4, 8):
        s.poke_at("_enemy_on", i, 0)


sim.run(0.3, sample=pose_preview)
best = (0, None)
for _ in range(30):
    sim.run(0.02)
    c = sim.colors()
    score_img = c[0] + c[1] + c[3]
    if score_img > best[0]:
        best = (score_img, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: tiro derruba inimigo
sim2 = start_keyboard()
score0 = sim2.varu("_score")


def hold_bolt_on_enemy(s):
    s.poke("_invuln", 600)
    s.poke_at("_enemy_x", 0, 30)
    s.poke_at("_enemy_y", 0, 40)
    s.poke_at("_enemy_on", 0, 1)
    s.poke_at("_bolt_x", 0, 34)
    s.poke_at("_bolt_y", 0, 42)
    s.poke_at("_bolt_on", 0, 1)


sim2.run(0.4, sample=hold_bolt_on_enemy)
sim2.run(0.3)
check("tiro derruba inimigo (+100 ou mais)",
      sim2.var("_kills_count") >= 1
      and sim2.varu("_score") >= score0 + 100,
      "abates=%d pontos=%d" % (sim2.var("_kills_count"),
      sim2.varu("_score")))

# ---------- cenario 3: inimigo atravessa e bombardeia a ilha
sim3 = start_keyboard()
hp0 = sim3.var("_island_hp")


def hold_enemy_escaping(s):
    s.poke("_invuln", 600)
    s.poke_at("_enemy_x", 0, 58)
    s.poke_at("_enemy_y", 0, 184)
    s.poke_at("_enemy_on", 0, 1)


sim3.run(0.4, sample=hold_enemy_escaping)
sim3.run(0.5)
check("inimigo que atravessa bombardeia a ilha (hp cai)",
      sim3.var("_island_hp") < hp0
      and sim3.var("_escapes_count") >= 1,
      "ilha %d->%d escapes=%d" % (hp0, sim3.var("_island_hp"),
      sim3.var("_escapes_count")))

# ---------- cenario 4: colisao mata; ilha destruida encerra
sim4 = start_keyboard()


def hold_enemy_on_hero(s):
    s.poke("_invuln", 0)
    s.poke("_hero_x", 58)
    s.poke("_hero_y", 150)
    s.poke("_vel_x", 0)
    s.poke("_vel_y", 0)
    s.poke_at("_enemy_x", 0, 58)
    s.poke_at("_enemy_y", 0, 150)
    s.poke_at("_enemy_on", 0, 1)


sim4.run(0.4, sample=hold_enemy_on_hero)
sim4.run(2.5)
check("colisao com inimigo mata e renasce",
      sim4.var("_lives") == 2 and sim4.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim4.var("_lives"),
      sim4.var("_deaths_count")))

sim4b = start_keyboard()
sim4b.poke("_island_hp", 1)
sim4b.run(0.4, sample=hold_enemy_escaping)
sim4b.run(3)
check("ilha destruida encerra o jogo",
      sim4b.var("_island_hp") <= 0 and sim4b.var("_lives") == 0,
      "ilha=%d vidas=%d" % (sim4b.var("_island_hp"),
      sim4b.var("_lives")))

# ---------- cenario 5: derrubar a cota vence a onda
sim5 = start_keyboard()
sim5.run(0.3)
score5 = sim5.varu("_score")


def shoot_all(s):
    s.poke("_invuln", 600)
    s.poke("_island_hp", 6)
    for i in range(8):
        if s.var_at("_enemy_on", i):
            s.poke_at("_bolt_x", i % 4, s.var_at("_enemy_x", i) + 4)
            s.poke_at("_bolt_y", i % 4, s.var_at("_enemy_y", i) + 4)
            s.poke_at("_bolt_on", i % 4, 1)


for _ in range(60):
    sim5.run(0.5, sample=shoot_all)
    if sim5.var("_wave_no") >= 2:
        break
check("derrubar a cota inteira vence a onda e sobe a seguinte",
      sim5.var("_wave_no") == 2 and sim5.var("_waves_cleared") == 1
      and sim5.varu("_score") >= score5 + 300,
      "onda=%d vencidas=%d abates=%d pontos=%d" % (
          sim5.var("_wave_no"), sim5.var("_waves_cleared"),
          sim5.var("_kills_count"), sim5.varu("_score")))

# ---------- cenario 6: game over e recomeco
sim6 = start_keyboard()
sim6.poke("_lives", 1)
sim6.run(0.4, sample=hold_enemy_on_hero)
sim6.run(3)
check("perder a ultima vida encerra o jogo",
      sim6.var("_lives") == 0 and sim6.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim6.var("_lives"),
      sim6.var("_deaths_count")))
sim6.press(5, 0x02)
sim6.run(0.5)
sim6.press(5, 0x02)
sim6.run(1)
check("fogo apos o fim recomeca com 3 vidas, onda 1, ilha 6",
      sim6.var("_lives") == 3 and sim6.var("_wave_no") == 1
      and sim6.var("_island_hp") == 6,
      "vidas=%d onda=%d ilha=%d" % (sim6.var("_lives"),
      sim6.var("_wave_no"), sim6.var("_island_hp")))

# ---------- cenario 7: fogo do joystick comeca (modo joystick)
sim7 = Sim()
sim7.run(2)
sim7.press(1, 0x20)                     # fogo / tecla 9
sim7.run(0.5)
check("fogo comeca no modo joystick",
      sim7.var("_control_joystick_mode") == 1
      and sim7.var("_lives") == 3)
poke_hold(sim7, {"_hero_x": 30, "_hero_y": 150, "_vel_x": 0,
                 "_vel_y": 0, "_invuln": 600}, 0.1)
sim7.hold(1, 0x10, 0.7)                 # joystick direita
check("joystick direita empurra p/ direita",
      sim7.var("_vel_x") > 10, "vel_x=%d" % sim7.var("_vel_x"))
poke_hold(sim7, {"_hero_x": 58, "_hero_y": 140, "_vel_x": 0,
                 "_vel_y": 0, "_invuln": 600}, 0.1)
sim7.hold(1, 0x02, 0.6)                 # joystick cima
check("joystick cima empurra p/ cima",
      sim7.var("_vel_y") < -10, "vel_y=%d" % sim7.var("_vel_y"))
poke_hold(sim7, {"_hero_x": 58, "_hero_y": 60, "_vel_x": 0,
                 "_vel_y": 0, "_invuln": 600}, 0.1)
sim7.hold(1, 0x04, 0.6)                 # joystick baixo (bit Q)
check("joystick baixo empurra p/ baixo no modo joystick",
      sim7.var("_vel_y") > 10, "vel_y=%d" % sim7.var("_vel_y"))
check("nao travou (halted=False)", not sim7.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
