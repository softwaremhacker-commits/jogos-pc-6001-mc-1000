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
for name in ("_cross_x", "_cross_y", "_wave_no", "_score", "_lives",
             "_shield", "_kills_count", "_shots_count", "_hits_count",
             "_deaths_count", "_waves_cleared", "_passed_count",
             "_quota", "_kills_wave", "_invuln",
             "_ast_wx", "_ast_wy", "_ast_z", "_ast_sx", "_ast_sy",
             "_ast_r", "_ast_size", "_ast_on",
             "_drone_on", "_bolt_on",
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
        self.m.sp = 0x7FFF  # PL48: RAM ate a VRAM em 0x8000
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
    sim.run(2.5)                        # banner da onda 1
    return sim


def hold_ast(sim, index=0, wx=0, wy=0, z=80, size=1, sec=0.3,
             press=None):
    """Mantem um asteroide forcado (e opcionalmente uma tecla)."""
    def sample(s):
        s.poke_at("_ast_wx", index, wx)
        s.poke_at("_ast_wy", index, wy)
        s.poke_at("_ast_z", index, z)
        s.poke_at("_ast_size", index, size)
        s.poke_at("_ast_on", index, 1)
    if press is not None:
        sim.pressed[press[0]] = press[1]
    sim.run(sec, sample=sample)
    if press is not None:
        sim.pressed[press[0]] = 0
    sim.run(0.2)


# ---------- cenario 1: titulo, M comeca, mira anda, atira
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
check("tela de titulo desenhada (espaco azul + amarelo/vermelho)",
      sim.colors()[2] > 8000 and sim.colors()[1] > 500
      and sim.colors()[3] > 100, str(sim.colors()))
best = (0, None)
for _ in range(30):
    sim.run(0.02)
    c = sim.colors()
    # evita capturar o texto piscante do rodape pela metade
    bottom = sum(1 for i in range(0x8000 + 182 * 32, 0x8000 + 6144)
                 for shift in (6, 4, 2, 0)
                 if ((sim.m.memory[i] >> shift) & 3) == 1)
    score_img = c[0] + c[1] + c[3] - bottom * 4
    if score_img > best[0]:
        best = (score_img, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class SnapTitle:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(SnapTitle(), "/tmp/3d-asteroid-fire-title.ppm",
            "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(2.5)
check("M comeca no modo teclado: 3 vidas, onda 1, escudo 100, cota 10",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_lives") == 3 and sim.var("_wave_no") == 1
      and sim.var("_shield") == 100 and sim.var("_quota") == 10,
      "vidas=%d onda=%d escudo=%d cota=%d" % (sim.var("_lives"),
      sim.var("_wave_no"), sim.var("_shield"), sim.var("_quota")))
check("cabine CG6 desenhada (azul/verde/amarelo presentes)",
      sim.colors()[0] > 300 and sim.colors()[1] > 50
      and sim.colors()[2] > 8000, str(sim.colors()))
# asteroide se aproxima: z diminui e o raio cresce
hold_ast(sim, z=200, size=2, sec=0.1)
z0 = sim.var_at("_ast_z", 0)
sim.run(1.0)
check("asteroide se aproxima em 3D (z cai)",
      sim.var_at("_ast_on", 0) == 0 or sim.var_at("_ast_z", 0) < z0,
      "z %d -> %d" % (z0, sim.var_at("_ast_z", 0)))
# mira: P direita, O esquerda, Q sobe, A desce (teclado)
poke_hold(sim, {"_cross_x": 64, "_cross_y": 92, "_invuln": 300}, 0.1)
sim.hold(0, 0x04, 0.5)                  # P
check("P move a mira para a direita", sim.var("_cross_x") > 70,
      "cross_x=%d" % sim.var("_cross_x"))
sim.hold(7, 0x02, 0.5)                  # O
check("O move a mira para a esquerda", sim.var("_cross_x") < 64,
      "cross_x=%d" % sim.var("_cross_x"))
poke_hold(sim, {"_cross_x": 64, "_cross_y": 92}, 0.1)
sim.hold(1, 0x04, 0.5)                  # Q (teclado: sobe)
check("Q sobe a mira no modo teclado (sem cancelar)",
      sim.var("_cross_y") < 86, "cross_y=%d" % sim.var("_cross_y"))
sim.hold(1, 0x01, 0.5)                  # A
check("A desce a mira", sim.var("_cross_y") > 78,
      "cross_y=%d" % sim.var("_cross_y"))
shots0 = sim.var("_shots_count")
sim.press(5, 0x02, 0.2)                 # M atira
check("M atira", sim.var("_shots_count") > shots0,
      "tiros=%d" % sim.var("_shots_count"))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: asteroides forcados em varias distancias
def stage_preview(s):
    s.poke("_invuln", 300)
    s.poke("_cross_x", 64)
    s.poke("_cross_y", 92)
    for idx, (wx, wy, z, size) in enumerate([
            (-38, -22, 45, 2), (30, 14, 90, 2), (-12, 26, 150, 2),
            (42, -30, 210, 1), (8, -8, 120, 1)]):
        s.poke_at("_ast_wx", idx, wx)
        s.poke_at("_ast_wy", idx, wy)
        s.poke_at("_ast_z", idx, z)
        s.poke_at("_ast_size", idx, size)
        s.poke_at("_ast_on", idx, 1)
sim.run(0.4, sample=stage_preview)
best = (0, None)
for _ in range(30):
    sim.run(0.02, sample=stage_preview)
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

# ---------- cenario 2: tiro destroi fragmento e grande fragmenta
sim2 = start_keyboard()
poke_hold(sim2, {"_cross_x": 64, "_cross_y": 92, "_invuln": 300}, 0.1)
score0 = sim2.varu("_score")
hold_ast(sim2, z=80, size=1, sec=0.5, press=(5, 0x02))
check("tiro destroi fragmento e pontua",
      sim2.var("_kills_count") >= 1
      and sim2.varu("_score") > score0,
      "abates=%d pontos=%d" % (sim2.var("_kills_count"),
      sim2.varu("_score")))
kills0 = sim2.var("_kills_count")
hold_ast(sim2, z=90, size=2, sec=0.5, press=(5, 0x02))
frags = sum(1 for i in range(10)
            if sim2.var_at("_ast_on", i) == 1
            and sim2.var_at("_ast_size", i) == 1)
check("asteroide grande vira fragmentos ao ser atingido",
      sim2.var("_kills_count") > kills0 and frags >= 1,
      "abates=%d fragmentos vivos=%d" % (sim2.var("_kills_count"),
      frags))

# ---------- cenario 3: impacto no escudo e passagem raspando
sim3 = start_keyboard()
poke_hold(sim3, {"_invuln": 0, "_shield": 100}, 0.1)
hold_ast(sim3, wx=0, wy=0, z=6, size=2, sec=0.15)
sim3.run(0.3)
check("asteroide no centro bate no escudo (-25 por impacto)",
      sim3.var("_shield") <= 75,
      "escudo=%d" % sim3.var("_shield"))
passed0 = sim3.var("_passed_count")
poke_hold(sim3, {"_invuln": 300, "_shield": 100, "_lives": 3}, 0.1)
sim3.run(2.5)                           # sai de eventual banner
hold_ast(sim3, wx=80, wy=0, z=6, size=1, sec=0.4)
sim3.run(0.4)
check("asteroide longe do centro passa raspando (+10)",
      sim3.var("_passed_count") > passed0,
      "passagens=%d" % sim3.var("_passed_count"))

# ---------- cenario 4: cota vencida sobe a onda
sim4 = start_keyboard()
poke_hold(sim4, {"_cross_x": 64, "_cross_y": 92, "_invuln": 300}, 0.1)
sim4.poke("_kills_wave", sim4.var("_quota") - 1)
score4 = sim4.varu("_score")
hold_ast(sim4, z=80, size=1, sec=0.5, press=(5, 0x02))
sim4.run(2.5)
check("cumprir a cota vence a onda e sobe a seguinte",
      sim4.var("_wave_no") == 2 and sim4.var("_waves_cleared") == 1
      and sim4.varu("_score") >= score4 + 300
      and sim4.var("_quota") == 12,
      "onda=%d vencidas=%d pontos=%d cota=%d" % (sim4.var("_wave_no"),
      sim4.var("_waves_cleared"), sim4.varu("_score"),
      sim4.var("_quota")))

# ---------- cenario 5: escudo zerado perde vida; game over; recomeco
sim5 = start_keyboard()
sim5.poke("_lives", 1)
poke_hold(sim5, {"_invuln": 0, "_shield": 10}, 0.1)
hold_ast(sim5, wx=0, wy=0, z=6, size=2, sec=0.4)
sim5.run(5)
check("escudo zerado com 1 vida encerra o jogo",
      sim5.var("_lives") == 0 and sim5.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim5.var("_lives"),
      sim5.var("_deaths_count")))
for _ in range(5):                      # M: fim -> titulo -> recomeca
    if sim5.var("_lives") == 3:
        break
    sim5.press(5, 0x02)
    sim5.run(1)
check("fogo apos o fim recomeca com 3 vidas na onda 1",
      sim5.var("_lives") == 3 and sim5.var("_wave_no") == 1
      and sim5.var("_shield") == 100,
      "vidas=%d onda=%d escudo=%d" % (sim5.var("_lives"),
      sim5.var("_wave_no"), sim5.var("_shield")))

# ---------- cenario 6: fogo do joystick comeca (modo joystick)
sim6 = Sim()
sim6.run(2)
sim6.press(1, 0x20)                     # fogo / tecla 9
sim6.run(2.5)
check("fogo comeca no modo joystick",
      sim6.var("_control_joystick_mode") == 1
      and sim6.var("_lives") == 3)
poke_hold(sim6, {"_cross_x": 64, "_cross_y": 92, "_invuln": 300}, 0.1)
sim6.hold(1, 0x10, 0.5)                 # joystick direita
check("joystick direita move a mira", sim6.var("_cross_x") > 70,
      "cross_x=%d" % sim6.var("_cross_x"))
poke_hold(sim6, {"_cross_x": 64, "_cross_y": 92}, 0.1)
sim6.hold(1, 0x02, 0.5)                 # joystick cima
check("joystick cima sobe a mira", sim6.var("_cross_y") < 86,
      "cross_y=%d" % sim6.var("_cross_y"))
sim6.hold(1, 0x04, 0.5)                 # joystick baixo (bit Q)
check("joystick baixo desce a mira no modo joystick",
      sim6.var("_cross_y") > 78, "cross_y=%d" % sim6.var("_cross_y"))
shots6 = sim6.var("_shots_count")
sim6.press(1, 0x20, 0.2)                # fogo atira
check("fogo do joystick atira", sim6.var("_shots_count") > shots6,
      "tiros=%d" % sim6.var("_shots_count"))
check("nao travou (halted=False)", not sim6.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
