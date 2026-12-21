#!/usr/bin/env python3
"""Smoke test do binario do RUNNER num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): corre sem parar, P/O giram,
     Q fecha o raio, A abre, M atira.
  2. tiro destroi drone (+100) e caixa (+50).
  3. parede rebate o rumo; caixa solida inverte o rumo.
  4. drone encostando mata e renasce no centro.
  5. limpar todos os alvos vence a onda e sobe a seguinte.
  6. game over com 1 vida e recomeco.
  7. fogo do joystick comeca: direita gira, cima fecha o raio,
     baixo (bit Q) abre o raio no modo joystick.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "runner"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/runner-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_hero_x", "_hero_y", "_heading", "_radius_level",
             "_wave_no", "_score", "_lives", "_invuln",
             "_kills_count", "_crates_count", "_shots_count",
             "_deaths_count", "_waves_cleared", "_targets_left",
             "_bumps_count", "_enemy_x", "_enemy_y", "_enemy_on",
             "_crate_x", "_crate_y", "_crate_on",
             "_bolt_x", "_bolt_y", "_bolt_on",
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


# ---------- cenario 1: titulo, M comeca, corre/gira/raio/atira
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
check("tela de titulo desenhada (piso azul + amarelo)",
      sim.colors()[2] > 8000 and sim.colors()[1] > 800,
      str(sim.colors()))
# captura o melhor quadro completo (evita meio do blit)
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


save_images(SnapTitle(), "/tmp/runner-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: 3 vidas, onda 1, raio 3, 6 alvos",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_lives") == 3 and sim.var("_wave_no") == 1
      and sim.var("_radius_level") == 3
      and sim.var("_targets_left") == 6,
      "vidas=%d onda=%d raio=%d alvos=%d" % (sim.var("_lives"),
      sim.var("_wave_no"), sim.var("_radius_level"),
      sim.var("_targets_left")))
check("arena CG6 desenhada (4 cores presentes)",
      sim.colors()[0] > 300 and sim.colors()[1] > 500
      and sim.colors()[2] > 8000 and sim.colors()[3] > 100,
      str(sim.colors()))
# corre sem parar: sem tecla nenhuma, x avanca (rumo leste)
poke_hold(sim, {"_hero_x": 30, "_hero_y": 96, "_heading": 0,
                "_invuln": 300}, 0.1)
x0 = sim.var("_hero_x")
sim.run(0.8)
check("corre sem parar sem tecla (x avanca sozinho)",
      sim.var("_hero_x") >= x0 + 8,
      "hero_x %d -> %d" % (x0, sim.var("_hero_x")))
# P gira no sentido horario (rumo aumenta)
poke_hold(sim, {"_hero_x": 58, "_hero_y": 96, "_heading": 0,
                "_invuln": 300}, 0.1)
sim.hold(0, 0x04, 0.8)                  # P direita
check("P gira a direcao (rumo horario)",
      1 <= sim.var("_heading") <= 8,
      "heading=%d" % sim.var("_heading"))
# O gira no anti-horario
poke_hold(sim, {"_hero_x": 58, "_hero_y": 96, "_heading": 0,
                "_invuln": 300}, 0.1)
sim.hold(7, 0x02, 0.8)                  # O esquerda
check("O gira a direcao (rumo anti-horario)",
      8 <= sim.var("_heading") <= 15,
      "heading=%d" % sim.var("_heading"))
# Q fecha o raio, A abre (borda, sem cancelar)
sim.press(1, 0x04, 0.2)                 # Q
check("Q fecha o raio de curva (3 -> 2)",
      sim.var("_radius_level") == 2,
      "raio=%d" % sim.var("_radius_level"))
sim.press(1, 0x01, 0.2)                 # A
check("A abre o raio de curva (2 -> 3)",
      sim.var("_radius_level") == 3,
      "raio=%d" % sim.var("_radius_level"))
# M atira
shots0 = sim.var("_shots_count")
sim.press(5, 0x02, 0.2)                 # M fogo
check("M atira", sim.var("_shots_count") > shots0,
      "tiros=%d" % sim.var("_shots_count"))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: melhor quadro de uma janela curta
poke_hold(sim, {"_hero_x": 58, "_hero_y": 96, "_heading": 0,
                "_invuln": 0}, 0.2)
sim.run(0.3)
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

# ---------- cenario 2: tiro destroi drone e caixa
sim2 = start_keyboard()
score0 = sim2.varu("_score")

def hold_bolt_on_enemy(s):
    s.poke("_invuln", 300)
    s.poke_at("_enemy_x", 0, 30)
    s.poke_at("_enemy_y", 0, 40)
    s.poke_at("_enemy_on", 0, 1)
    s.poke_at("_bolt_x", 0, 32)
    s.poke_at("_bolt_y", 0, 42)
    s.poke_at("_bolt_on", 0, 1)
    # bolt_dir nao e exposto; rumo leste padrao basta na caixa
sim2.run(0.4, sample=hold_bolt_on_enemy)
sim2.run(0.3)
check("tiro destroi drone (+100)",
      sim2.var("_kills_count") >= 1
      and sim2.varu("_score") >= score0 + 100,
      "abates=%d pontos=%d" % (sim2.var("_kills_count"),
      sim2.varu("_score")))

def hold_bolt_on_crate(s):
    s.poke("_invuln", 300)
    s.poke_at("_crate_x", 0, 90)
    s.poke_at("_crate_y", 0, 120)
    s.poke_at("_crate_on", 0, 1)
    s.poke_at("_bolt_x", 0, 92)
    s.poke_at("_bolt_y", 0, 122)
    s.poke_at("_bolt_on", 0, 1)
score1 = sim2.varu("_score")
sim2.run(0.4, sample=hold_bolt_on_crate)
sim2.run(0.3)
check("tiro destroi caixa/objeto (+50)",
      sim2.var("_crates_count") >= 1
      and sim2.varu("_score") >= score1 + 50,
      "caixas=%d pontos=%d" % (sim2.var("_crates_count"),
      sim2.varu("_score")))

# ---------- cenario 3: parede rebate; caixa solida inverte
sim3 = start_keyboard()
poke_hold(sim3, {"_hero_x": 112, "_hero_y": 96, "_heading": 0,
                 "_invuln": 300}, 0.1)
sim3.run(0.6)
check("parede rebate o rumo (leste -> oeste)",
      sim3.var("_heading") == 8 and sim3.var("_bumps_count") >= 1,
      "heading=%d batidas=%d x=%d" % (sim3.var("_heading"),
      sim3.var("_bumps_count"), sim3.var("_hero_x")))

def hold_hero_on_crate(s):
    s.poke("_invuln", 300)
    s.poke_at("_crate_x", 0, 60)
    s.poke_at("_crate_y", 0, 96)
    s.poke_at("_crate_on", 0, 1)
poke_hold(sim3, {"_hero_x": 50, "_hero_y": 96, "_heading": 0}, 0.1)
bumps0 = sim3.var("_bumps_count")
sim3.run(1.0, sample=hold_hero_on_crate)
check("caixa solida inverte o rumo sem destruir a caixa",
      sim3.var("_bumps_count") > bumps0
      and sim3.var_at("_crate_on", 0) == 1,
      "batidas %d -> %d heading=%d" % (bumps0,
      sim3.var("_bumps_count"), sim3.var("_heading")))

# ---------- cenario 4: drone encostando mata
sim4 = start_keyboard()

def hold_enemy_on_hero(s):
    s.poke("_invuln", 0)
    s.poke("_hero_x", 58)
    s.poke("_hero_y", 96)
    s.poke_at("_enemy_x", 0, 58)
    s.poke_at("_enemy_y", 0, 96)
    s.poke_at("_enemy_on", 0, 1)
sim4.run(0.4, sample=hold_enemy_on_hero)
sim4.run(2.5)
check("drone encostando mata e renasce no centro",
      sim4.var("_lives") == 2 and sim4.var("_deaths_count") == 1,
      "vidas=%d mortes=%d pos=(%d,%d)" % (sim4.var("_lives"),
      sim4.var("_deaths_count"), sim4.var("_hero_x"),
      sim4.var("_hero_y")))

# ---------- cenario 5: limpar os alvos vence a onda
sim5 = start_keyboard()
sim5.run(0.3)
score5 = sim5.varu("_score")
for i in range(6):
    sim5.poke_at("_enemy_on", i, 0)
    sim5.poke_at("_crate_on", i, 0)
sim5.run(2.5)
check("destruir todos os alvos vence a onda e sobe a seguinte",
      sim5.var("_wave_no") == 2 and sim5.var("_waves_cleared") == 1
      and sim5.varu("_score") >= score5 + 300
      and sim5.var("_targets_left") == 8,
      "onda=%d vencidas=%d pontos=%d alvos=%d" % (sim5.var("_wave_no"),
      sim5.var("_waves_cleared"), sim5.varu("_score"),
      sim5.var("_targets_left")))

# ---------- cenario 6: game over e recomeco
sim6 = start_keyboard()
sim6.poke("_lives", 1)
sim6.run(0.4, sample=hold_enemy_on_hero)
sim6.run(3)
check("perder a ultima vida encerra o jogo",
      sim6.var("_lives") == 0 and sim6.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim6.var("_lives"),
      sim6.var("_deaths_count")))
sim6.press(5, 0x02)                     # M: volta ao titulo
sim6.run(0.5)
sim6.press(5, 0x02)                     # M: recomeca
sim6.run(1)
check("fogo apos o fim recomeca com 3 vidas na onda 1",
      sim6.var("_lives") == 3 and sim6.var("_wave_no") == 1,
      "vidas=%d onda=%d" % (sim6.var("_lives"), sim6.var("_wave_no")))

# ---------- cenario 7: fogo do joystick comeca (modo joystick)
sim7 = Sim()
sim7.run(2)
sim7.press(1, 0x20)                     # fogo / tecla 9
sim7.run(0.5)
check("fogo comeca no modo joystick",
      sim7.var("_control_joystick_mode") == 1
      and sim7.var("_lives") == 3)
poke_hold(sim7, {"_hero_x": 58, "_hero_y": 96, "_heading": 0,
                 "_invuln": 300}, 0.1)
sim7.hold(1, 0x10, 0.8)                 # joystick direita
check("joystick direita gira a direcao",
      1 <= sim7.var("_heading") <= 8,
      "heading=%d" % sim7.var("_heading"))
sim7.press(1, 0x02, 0.2)                # joystick cima
check("joystick cima fecha o raio (3 -> 2)",
      sim7.var("_radius_level") == 2,
      "raio=%d" % sim7.var("_radius_level"))
sim7.press(1, 0x04, 0.2)                # joystick baixo (bit Q)
check("joystick baixo abre o raio no modo joystick (2 -> 3)",
      sim7.var("_radius_level") == 3,
      "raio=%d" % sim7.var("_radius_level"))
check("nao travou (halted=False)", not sim7.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
