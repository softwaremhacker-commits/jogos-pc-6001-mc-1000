#!/usr/bin/env python3
"""Smoke test do binario do HEAD-ON num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): 3 vidas, fase 1, 48 pontos,
     2 contrarios; carro gira, Q troca p/ dentro, A p/ fora,
     M segurado liga o turbo, coleta de ponto pontua.
  2. colisao frontal (poke do contrario sobre o jogador):
     perde vida e reposiciona; com 1 vida, fim de jogo e volta
     ao titulo pelo fogo.
  3. ultimo ponto da fase (poke dots_left=1): avanca p/ fase 2
     com 48 pontos novos e 3 contrarios.
  4. fogo do joystick comeca (modo joystick): cima p/ dentro,
     baixo (bit Q) p/ fora.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "head-on"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/head-on-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_score", "_lives", "_phase", "_dots_left",
             "_dots_collected", "_enemy_count", "_crashes",
             "_game_state", "_player_lane", "_player_lane_pos",
             "_player_angle_fp", "_player_x", "_player_y",
             "_turbo_on", "_enemy_angle_fp", "_enemy_lane_pos",
             "_enemy_lane", "_control_joystick_mode", "_ticks"):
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


# ---------- cenario 1: titulo, M comeca, girar/trocar/turbo/ponto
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
check("titulo: pista azul + grama verde + amarelo/vermelho",
      sim.colors()[2] > 6000 and sim.colors()[0] > 4000
      and sim.colors()[1] > 300 and sim.colors()[3] > 100,
      str(sim.colors()))
check("estado titulo", sim.var("_game_state") == 0)
save_images(sim, "/tmp/head-on-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: 3 vidas, fase 1, 48 pontos, "
      "2 contrarios, pista 2",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_game_state") == 1
      and sim.var("_lives") == 3 and sim.var("_phase") == 1
      and sim.var("_dots_left") >= 46
      and sim.var("_enemy_count") == 2
      and sim.var("_player_lane") == 2,
      "vidas=%d fase=%d faltam=%d contrarios=%d pista=%d" % (
          sim.var("_lives"), sim.var("_phase"), sim.var("_dots_left"),
          sim.var("_enemy_count"), sim.var("_player_lane")))

# previa de jogo: melhor quadro (mais vermelho = carros a vista)
best = (0, None)
for _ in range(40):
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

a0 = sim.var("_player_angle_fp")
sim.run(0.5)
da = (sim.var("_player_angle_fp") - a0) & 2047
check("carro gira pela pista (angulo avanca)", 60 < da < 400,
      "angulo %d -> %d" % (a0, sim.var("_player_angle_fp")))
lane0 = sim.var("_player_lane")
sim.hold(1, 0x04, 0.2)                  # Q = pista de dentro
sim.run(0.4)
check("Q troca para a pista de dentro",
      sim.var("_player_lane") == lane0 - 1,
      "pista %d -> %d" % (lane0, sim.var("_player_lane")))
sim.hold(1, 0x01, 0.2)                  # A = pista de fora
sim.run(0.4)
check("A troca para a pista de fora",
      sim.var("_player_lane") == lane0,
      "pista -> %d" % sim.var("_player_lane"))
turbo_seen = [0]
sim.pressed[5] = 0x02                   # M segurado = turbo
sim.run(0.5, sample=lambda s: turbo_seen.__setitem__(
    0, max(turbo_seen[0], s.var("_turbo_on"))))
sim.pressed[5] = 0
check("fogo segurado liga o turbo", turbo_seen[0] == 1)
score0 = sim.varu("_score")
dots0 = sim.var("_dots_collected")
# ponto da pista 0 (intocada ate aqui) no angulo 32 (dot_ang[3])
poke_hold(sim, {"_player_lane": 0, "_player_lane_pos": 0,
                "_player_angle_fp": 32 * 16}, 0.3)
sim.run(0.3)
check("coleta ponto da pista e pontua",
      sim.var("_dots_collected") > dots0
      and sim.varu("_score") > score0,
      "pontos %d -> %d, coletados %d -> %d" % (
          score0, sim.varu("_score"), dots0,
          sim.var("_dots_collected")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: colisao frontal, morte e fim de jogo
sim2 = start_keyboard()
sim2.run(2.2)                           # invulnerabilidade expira
lives0 = sim2.var("_lives")
poke_hold(sim2, {"_player_lane": 2, "_player_lane_pos": 512,
                 "_player_angle_fp": 512,
                 "_enemy_angle_fp": 512,
                 "_enemy_lane_pos": 512, "_enemy_lane": 2}, 0.3)
sim2.run(2.5)                           # explosao + reposiciona
check("colisao frontal perde vida e reposiciona",
      sim2.var("_crashes") >= 1
      and sim2.var("_lives") == lives0 - 1
      and sim2.var("_game_state") == 1,
      "batidas=%d vidas %d -> %d" % (sim2.var("_crashes"), lives0,
                                     sim2.var("_lives")))
sim2.poke("_lives", 1)
sim2.run(3.2)                           # invulnerabilidade expira
poke_hold(sim2, {"_player_lane": 2, "_player_lane_pos": 512,
                 "_player_angle_fp": 512,
                 "_enemy_angle_fp": 512,
                 "_enemy_lane_pos": 512, "_enemy_lane": 2}, 0.3)
sim2.run(2.5)
check("ultima vida: fim de jogo",
      sim2.var("_lives") == 0 and sim2.var("_game_state") == 2,
      "vidas=%d estado=%d" % (sim2.var("_lives"),
                              sim2.var("_game_state")))
sim2.press(5, 0x02)                     # M volta ao titulo
sim2.run(0.5)
check("fogo volta ao titulo", sim2.var("_game_state") == 0)

# ---------- cenario 3: ultimo ponto avanca de fase
sim3 = start_keyboard()
sim3.poke("_dots_left", 1)
score0 = sim3.varu("_score")
poke_hold(sim3, {"_player_lane": 2, "_player_lane_pos": 512,
                 "_player_angle_fp": 38 * 16}, 0.3)
sim3.run(2.5)                           # faixa FASE 2 + nova pista
check("coletar o ultimo ponto avanca para a fase 2",
      sim3.var("_phase") == 2 and sim3.var("_dots_left") >= 46
      and sim3.var("_enemy_count") == 3
      and sim3.varu("_score") >= score0 + 100,
      "fase=%d faltam=%d contrarios=%d pontos=%d" % (
          sim3.var("_phase"), sim3.var("_dots_left"),
          sim3.var("_enemy_count"), sim3.varu("_score")))

# ---------- cenario 4: fogo do joystick comeca (modo joystick)
sim4 = Sim()
sim4.run(2)
sim4.press(1, 0x20)                     # fogo / tecla 9
sim4.run(0.5)
check("fogo comeca no modo joystick",
      sim4.var("_control_joystick_mode") == 1
      and sim4.var("_game_state") == 1
      and sim4.var("_lives") == 3
      and sim4.var("_player_lane") == 2)
sim4.hold(1, 0x02, 0.2)                 # joystick cima = dentro
sim4.run(0.4)
check("joystick cima troca para dentro",
      sim4.var("_player_lane") == 1,
      "pista=%d" % sim4.var("_player_lane"))
sim4.hold(1, 0x04, 0.2)                 # joystick baixo (bit Q)
sim4.run(0.4)
check("joystick baixo troca para fora no modo joystick",
      sim4.var("_player_lane") == 2,
      "pista=%d" % sim4.var("_player_lane"))
check("nao travou (halted=False)", not sim4.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
