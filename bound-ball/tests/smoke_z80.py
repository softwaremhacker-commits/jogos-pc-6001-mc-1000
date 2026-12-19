#!/usr/bin/env python3
"""Smoke test do binario do BOUND BALL num emulador Z80 generico.

Nao usa a BIOS do MC-1000: carrega o binario em 0x0100, entra em
0x0200 (modo gaming/TLOAD do z88dk), simula as portas do
AY-3-8910 e a porta 0x80, dispara o interrupt de 368 Hz e confere
a VRAM (0x8000, CG6 128x192). Variaveis do jogo sao lidas da
memoria pelos enderecos do .map do build (-m). ball_x/ball_y e
velocidades estao em ponto fixo 1/8 de pixel.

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
  1. titulo -> M comeca (teclado): fase 1, 3 vidas, bola quica
     sozinha (gravidade+rebote), P/O guiam, A acelera a queda.
  2. estrela coleta e pontua; todas abrem a porta; porta passa
     de fase (fechada, nao passa).
  3. pino da impulso maior. 4. espinhos e queda custam vida.
  5. plataforma movel anda; fragil some apos o rebote.
  6. fogo do joystick comeca (modo joystick): direita guia,
     baixo (bit Q) acelera a queda.
  7. vitoria na fase 8; fogo volta ao titulo.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "bound-ball"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/bound-ball-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_ball_x", "_ball_y", "_ball_vx", "_ball_vy",
             "_level_no", "_score", "_lives", "_time_sec",
             "_items_got", "_items_total", "_exit_open",
             "_bounces_count", "_pin_count", "_deaths_count",
             "_level_done_count", "_fragile_gone", "_moving_x",
             "_won_flag", "_control_joystick_mode", "_ticks"):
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


def bx(sim):
    return sim.var("_ball_x") >> 3


def by(sim):
    return sim.var("_ball_y") >> 3


# ---------- cenario 1: titulo, M comeca, quicar e guiar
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
check("tela de titulo desenhada (arena azul + plataformas verdes)",
      sim.colors()[2] > 8000 and sim.colors()[0] > 1000,
      str(sim.colors()))
save_images(sim, "/tmp/bound-ball-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: fase 1, 3 vidas, 0 pontos",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_level_no") == 0 and sim.var("_lives") == 3
      and sim.varu("_score") == 0 and sim.var("_items_total") == 3
      and 85 <= sim.var("_time_sec") <= 90,
      "fase=%d vidas=%d tempo=%d" % (sim.var("_level_no"),
      sim.var("_lives"), sim.var("_time_sec")))
check("arena CG6 desenhada (azul + verde + amarelo + vermelho)",
      sim.colors()[2] > 8000 and sim.colors()[0] > 1000
      and sim.colors()[1] > 200 and sim.colors()[3] > 100,
      str(sim.colors()))
b0 = sim.var("_bounces_count")
ys = []
sim.run(2.0, sample=lambda s: ys.append(by(s)))
check("bola quica sozinha (gravidade e rebotes na plataforma)",
      sim.var("_bounces_count") >= b0 + 2
      and max(ys) - min(ys) >= 25 and sim.var("_lives") == 3,
      "rebotes=%d y %d..%d" % (sim.var("_bounces_count"),
      min(ys), max(ys)))
x0 = bx(sim)
sim.hold(0, 0x04, 0.7)                  # P guia p/ direita
check("P guia a bola para a direita", bx(sim) >= x0 + 10,
      "ball_x %d -> %d" % (x0, bx(sim)))
x1 = bx(sim)
sim.hold(7, 0x02, 0.7)                  # O guia p/ esquerda
check("O guia a bola para a esquerda", bx(sim) <= x1 - 10,
      "ball_x %d -> %d" % (x1, bx(sim)))
# A acelera a queda: vy bem maior que a queda normal (teto 48)
poke_hold(sim, {"_ball_x": 24 << 3, "_ball_y": 90 << 3,
                "_ball_vx": 0, "_ball_vy": 0}, 0.15)
vys = []
sim.pressed[1] = 0x01                   # A = queda rapida
sim.run(0.25, sample=lambda s: vys.append(s.var("_ball_vy")))
sim.pressed[1] = 0
check("A acelera a queda (vy sobe rapido)", max(vys) >= 36,
      "vy max=%d" % max(vys))
sim.run(1.0)
check("relogio da fase andando", sim.var("_time_sec") < 88,
      "tempo=%d" % sim.var("_time_sec"))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: fase 2 (movel) com a bola no ar
poke_hold(sim, {"_level_no": 1, "_ball_x": 52 << 3,
                "_ball_y": 120 << 3, "_ball_vx": 6,
                "_ball_vy": -20}, 0.2)
best = (0, None)
for _ in range(24):
    sim.run(0.03)
    red = sim.colors()[3]
    if red > best[0]:
        best = (red, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: estrela, porta abre, passa de fase
sim2 = start_keyboard()
poke_hold(sim2, {"_ball_x": 28 << 3, "_ball_y": 124 << 3,
                 "_ball_vx": 0, "_ball_vy": 0}, 0.2)
sim2.run(0.3)
check("coleta estrela e pontua (+100)",
      sim2.var("_items_got") == 1 and sim2.varu("_score") == 100
      and sim2.var("_exit_open") == 0,
      "estrelas=%d pontos=%d" % (sim2.var("_items_got"),
      sim2.varu("_score")))
# porta fechada nao passa de fase
poke_hold(sim2, {"_ball_x": 102 << 3, "_ball_y": 44 << 3,
                 "_ball_vx": 0, "_ball_vy": 0}, 0.3)
sim2.run(0.3)
check("porta fechada nao passa de fase",
      sim2.var("_level_no") == 0 and sim2.var("_level_done_count") == 0)
poke_hold(sim2, {"_items_got": 3}, 0.2)
sim2.run(0.3)
check("todas as estrelas abrem a porta",
      sim2.var("_exit_open") == 1)
poke_hold(sim2, {"_ball_x": 102 << 3, "_ball_y": 44 << 3,
                 "_ball_vx": 0, "_ball_vy": 0}, 0.3)
sim2.run(2.5)
check("entrar na porta passa para a fase 2 e pontua",
      sim2.var("_level_no") == 1 and sim2.var("_level_done_count") == 1
      and sim2.varu("_score") >= 1000,
      "fase=%d pontos=%d" % (sim2.var("_level_no"),
      sim2.varu("_score")))

# ---------- cenario 3: pino da fase 1 da impulso maior
sim3 = start_keyboard()
poke_hold(sim3, {"_ball_x": 100 << 3, "_ball_y": 150 << 3,
                 "_ball_vx": 0, "_ball_vy": 16}, 0.1)
vys = []
sim3.run(0.5, sample=lambda s: vys.append(s.var("_ball_vy")))
check("pino rebate com impulso maior que a plataforma",
      sim3.var("_pin_count") >= 1 and min(vys) <= -44,
      "pinos=%d vy min=%d" % (sim3.var("_pin_count"), min(vys)))

# ---------- cenario 4: espinhos e queda custam vida
sim4 = start_keyboard()
poke_hold(sim4, {"_ball_x": 60 << 3, "_ball_y": 170 << 3,
                 "_ball_vx": 0, "_ball_vy": 24}, 0.2)
sim4.run(2.5)
check("espinhos perdem vida e renasce na fase",
      sim4.var("_lives") == 2 and sim4.var("_deaths_count") == 1
      and sim4.var("_level_no") == 0,
      "vidas=%d mortes=%d" % (sim4.var("_lives"),
      sim4.var("_deaths_count")))
# queda no vazio: fase 4 (indice 3) so tem chao a direita
poke_hold(sim4, {"_level_no": 3}, 0.2)
sim4.run(0.3)
poke_hold(sim4, {"_ball_x": 16 << 3, "_ball_y": 184 << 3,
                 "_ball_vx": 0, "_ball_vy": 32}, 0.2)
sim4.run(2.5)
check("cair no vazio perde vida",
      sim4.var("_lives") == 1 and sim4.var("_deaths_count") == 2,
      "vidas=%d mortes=%d" % (sim4.var("_lives"),
      sim4.var("_deaths_count")))

# ---------- cenario 5: plataforma movel e fragil
sim5 = start_keyboard()
poke_hold(sim5, {"_level_no": 1}, 0.2)
sim5.run(0.3)
mx = []
sim5.run(2.0, sample=lambda s: mx.append(s.var("_moving_x")))
check("plataforma movel da fase 2 anda",
      max(mx) - min(mx) >= 8, "moving_x %d..%d" % (min(mx), max(mx)))
poke_hold(sim5, {"_level_no": 2}, 0.2)
sim5.run(0.3)
# fragil da fase 3 em (52,152): cai sobre ela e ela some
poke_hold(sim5, {"_ball_x": 60 << 3, "_ball_y": 138 << 3,
                 "_ball_vx": 0, "_ball_vy": 16}, 0.1)
gone = []
sim5.run(1.2, sample=lambda s: gone.append(s.var("_fragile_gone")))
check("plataforma fragil some apos o rebote",
      max(gone) == 1 and sim5.var("_bounces_count") >= 1,
      "fragile_gone max=%d" % max(gone))

# ---------- cenario 6: fogo do joystick comeca (modo joystick)
sim6 = Sim()
sim6.run(2)
sim6.press(1, 0x20)                     # fogo / tecla 9
sim6.run(0.5)
check("fogo comeca no modo joystick",
      sim6.var("_control_joystick_mode") == 1
      and sim6.var("_lives") == 3 and sim6.var("_level_no") == 0)
x0 = bx(sim6)
sim6.hold(1, 0x10, 0.7)                 # joystick direita
check("joystick direita guia a bola", bx(sim6) >= x0 + 10,
      "ball_x %d -> %d" % (x0, bx(sim6)))
sim6.run(1.5)                           # espera eventual morte/renascimento
poke_hold(sim6, {"_ball_x": 24 << 3, "_ball_y": 90 << 3,
                 "_ball_vx": 0, "_ball_vy": 0}, 0.15)
vys = []
sim6.pressed[1] = 0x04                  # joystick baixo (bit Q)
sim6.run(0.25, sample=lambda s: vys.append(s.var("_ball_vy")))
sim6.pressed[1] = 0
check("joystick baixo acelera a queda no modo joystick",
      max(vys) >= 36, "vy max=%d" % max(vys))
check("nao travou (halted=False)", not sim6.m.halted)

# ---------- cenario 7: vitoria na fase 8 e volta ao titulo
sim7 = start_keyboard()
poke_hold(sim7, {"_level_no": 7}, 0.2)
sim7.run(0.3)
total = sim7.var("_items_total")
poke_hold(sim7, {"_items_got": total}, 0.2)
sim7.run(0.3)
poke_hold(sim7, {"_ball_x": 106 << 3, "_ball_y": 20 << 3,
                 "_ball_vx": 0, "_ball_vy": 0}, 0.3)
sim7.run(3.0)
check("porta da fase 8 vence o jogo",
      sim7.var("_won_flag") == 1 and sim7.var("_level_done_count") == 1,
      "won=%d fases=%d pontos=%d" % (sim7.var("_won_flag"),
      sim7.var("_level_done_count"), sim7.varu("_score")))
sim7.press(5, 0x02)                     # M volta ao titulo
sim7.run(0.5)
check("fogo volta ao titulo (arena desenhada)",
      sim7.colors()[2] > 8000 and not sim7.m.halted,
      str(sim7.colors()))

ok = all(checks)
n_ok = 0
for c in checks:
    if c:
        n_ok += 1
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (n_ok, len(checks)))
sys.exit(0 if ok else 1)
