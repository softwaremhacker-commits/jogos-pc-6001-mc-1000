#!/usr/bin/env python3
"""Smoke test do binario do BINGO GAME num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): aposta O/P, confirma, chama
     bolas com M (marcacao, quadro de sorteadas), linha forcada
     por poke pagando 2x, cartela cheia forcada pagando 10x e
     encerrando a rodada, nova rodada, fim de jogo sem pontos.
  2. fogo do joystick comeca (modo joystick): direita muda a
     aposta, fogo confirma e chama bola.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "bingo-game"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/bingo-game-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_score", "_cpu_score", "_bet", "_pot", "_round_no",
             "_balls_drawn", "_last_ball", "_game_state",
             "_player_marks", "_cpu_marks", "_lines_won",
             "_full_cards", "_card_num", "_card_mark",
             "_card_line_done", "_draw_order",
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

    def press(self, line, mask, sec=0.2):
        self.pressed[line] = mask
        self.run(sec)
        self.pressed[line] = 0
        self.run(0.3)

    def var(self, name):
        addr = symbols[name]
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def poke(self, name, value):
        addr = symbols[name]
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def card_num(self, k, idx):
        addr = symbols["_card_num"] + (k * 25 + idx) * 2
        return self.m.memory[addr] | (self.m.memory[addr + 1] << 8)

    def card_mark(self, k, idx):
        return self.m.memory[symbols["_card_mark"] + k * 25 + idx]

    def set_mark(self, k, idx, v):
        self.m.memory[symbols["_card_mark"] + k * 25 + idx] = v

    def line_done(self, k, line):
        return self.m.memory[symbols["_card_line_done"] + k * 12 + line]

    def set_next_ball(self, n):
        addr = symbols["_draw_order"] + self.var("_balls_drawn") * 2
        self.m.memory[addr] = n & 0xFF
        self.m.memory[addr + 1] = (n >> 8) & 0xFF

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


def line_cells(line):
    if line < 5:
        return [line * 5 + j for j in range(5)]
    if line < 10:
        return [j * 5 + (line - 5) for j in range(5)]
    if line == 10:
        return [j * 5 + j for j in range(5)]
    return [j * 5 + (4 - j) for j in range(5)]


def call_ball(sim):
    """M chama a bola e espera o globo parar e revelar."""
    before = sim.var("_balls_drawn")
    for _ in range(4):
        sim.press(5, 0x02, 0.15)       # M
        sim.run(1.0)
        if sim.var("_balls_drawn") > before:
            sim.run(1.2)   # revelacao termina (marcas/premios)
            return True
    return False


# ---------- cenario 1: titulo, aposta, sorteio, linha, cheia
sim = Sim()
sim.run(2.5)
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
check("tela de titulo desenhada (fundo azul + feltro verde + bolas)",
      sim.colors()[2] > 8000 and sim.colors()[0] > 2000
      and sim.colors()[1] > 500 and sim.colors()[3] > 200,
      str(sim.colors()))
check("estado titulo", sim.var("_game_state") == 0)
save_images(sim, "/tmp/bingo-game-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(3)   # cena pinta progressivamente
check("M comeca no modo teclado: fase de aposta, 100 pts, rodada 1",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_game_state") == 1
      and sim.var("_score") == 100 and sim.var("_cpu_score") == 200
      and sim.var("_round_no") == 1 and sim.var("_bet") == 10,
      "estado=%d pts=%d aposta=%d" % (sim.var("_game_state"),
      sim.var("_score"), sim.var("_bet")))
check("cartelas geradas (centro livre, colunas B/I/N/G/O)",
      sim.card_num(0, 12) == 0 and sim.card_mark(0, 12) == 1
      and all(1 <= sim.card_num(0, r * 5) <= 15 for r in range(5))
      and all(61 <= sim.card_num(0, r * 5 + 4) <= 75 for r in range(5))
      and sim.var("_player_marks") == 1 and sim.var("_cpu_marks") == 2)
check("mesa CG6 desenhada (feltro verde + cartelas amarelas)",
      sim.colors()[0] > 4000 and sim.colors()[1] > 3000
      and sim.colors()[2] > 3000,
      str(sim.colors()))
save_images(sim, "/tmp/bingo-game-bet.ppm", "preview-bet.png")
print("preview-bet.png atualizado")

sim.press(0, 0x04)                      # P sobe a aposta
check("P sobe a aposta para 20", sim.var("_bet") == 20,
      "aposta=%d" % sim.var("_bet"))
sim.press(0, 0x04)                      # P -> 50
sim.press(7, 0x02)                      # O volta para 20
check("O desce a aposta de volta para 20", sim.var("_bet") == 20,
      "aposta=%d" % sim.var("_bet"))

sim.press(5, 0x02)                      # M confirma a aposta
sim.run(0.4)
check("confirmar desconta a aposta e monta o pote (3x)",
      sim.var("_game_state") == 2 and sim.var("_score") == 80
      and sim.var("_cpu_score") == 160 and sim.var("_pot") == 60,
      "pts=%d cpu=%d pote=%d" % (sim.var("_score"),
      sim.var("_cpu_score"), sim.var("_pot")))

called = []
for _ in range(8):
    if not call_ball(sim):
        break
    called.append(sim.var("_last_ball"))
check("M chama bolas 1-75 sem repetir",
      len(called) == 8 and len(set(called)) == 8
      and all(1 <= n <= 75 for n in called)
      and sim.var("_balls_drawn") == 8,
      "bolas=%s" % called)
marks = sum(sim.card_mark(0, i) for i in range(25))
check("marcacao automatica confere com as bolas chamadas",
      marks == sim.var("_player_marks")
      and all(sim.card_mark(0, i) == 1
              for i in range(25)
              if sim.card_num(0, i) in called)
      and sim.var("_cpu_marks") >= 2,
      "marcas=%d cpu=%d" % (marks, sim.var("_cpu_marks")))
check("placar espelhado no modo de jogo (pontos/10)",
      mem[0x123] == sim.var("_score") // 10
      and mem[0x124] == sim.var("_cpu_score") // 10,
      "A=%d B=%d" % (mem[0x123], mem[0x124]))
save_images(sim, PPM)
print("preview.png atualizado")

# linha forcada: marca uma linha nao premiada menos uma casa e
# poe o numero dessa casa como proxima bola
target = None
for line in range(5):
    if sim.line_done(0, line):
        continue
    cells = line_cells(line)
    missing = [i for i in cells
               if sim.card_num(0, i) not in called]
    if missing:
        target = (line, cells, missing[0])
        break
line, cells, missing = target
for i in cells:
    if i != missing:
        sim.set_mark(0, i, 1)
sim.set_mark(0, missing, 0)
sim.set_next_ball(sim.card_num(0, missing))
score0, lines0 = sim.var("_score"), sim.var("_lines_won")
call_ball(sim)
check("linha completa paga 2x a aposta",
      sim.var("_lines_won") == lines0 + 1
      and sim.var("_score") >= score0 + 2 * sim.var("_bet")
      and sim.line_done(0, line) == 1,
      "linhas=%d pts %d -> %d" % (sim.var("_lines_won"),
      score0, sim.var("_score")))

# cartela cheia forcada: tudo marcado menos uma casa nao chamada
missing = None
for i in range(25):
    if sim.card_num(0, i) not in called and i != 12:
        missing = i
        break
for i in range(25):
    sim.set_mark(0, i, 0 if i == missing else 1)
sim.set_next_ball(sim.card_num(0, missing))
score0 = sim.var("_score")
call_ball(sim)
check("cartela cheia paga 10x e encerra a rodada",
      sim.var("_game_state") == 3 and sim.var("_full_cards") == 1
      and sim.var("_score") >= score0 + 10 * sim.var("_bet"),
      "estado=%d pts %d -> %d" % (sim.var("_game_state"),
      score0, sim.var("_score")))

sim.press(5, 0x02)                      # M: nova rodada
sim.run(3)
check("nova rodada: aposta de novo, cartelas novas, pontos ficam",
      sim.var("_game_state") == 1 and sim.var("_round_no") == 2
      and sim.var("_balls_drawn") == 0
      and sim.var("_player_marks") == 1
      and sim.var("_score") >= 80,
      "rodada=%d pts=%d" % (sim.var("_round_no"), sim.var("_score")))

# fim de jogo: confirma, fecha a cartela por poke com poucos pts
sim.press(5, 0x02)
sim.run(0.4)
called2 = []
call_ball(sim)
called2.append(sim.var("_last_ball"))
missing = None
for i in range(25):
    if sim.card_num(0, i) not in called2 and i != 12:
        missing = i
        break
for i in range(25):
    sim.set_mark(0, i, 0 if i == missing else 1)
sim.set_next_ball(sim.card_num(0, missing))
call_ball(sim)
check("segunda rodada tambem encerra na cheia",
      sim.var("_game_state") == 3,
      "estado=%d" % sim.var("_game_state"))
sim.poke("_score", 5)                   # sem pontos p/ apostar
sim.press(5, 0x02)
sim.run(0.5)
check("sem pontos para apostar: fim de jogo",
      sim.var("_game_state") == 4,
      "estado=%d" % sim.var("_game_state"))
sim.press(5, 0x02)
sim.run(0.5)
check("fogo no fim de jogo volta ao titulo",
      sim.var("_game_state") == 0,
      "estado=%d" % sim.var("_game_state"))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: fogo do joystick comeca (modo joystick)
sim2 = Sim()
sim2.run(2.5)
sim2.press(1, 0x20)                     # fogo / tecla 9
sim2.run(3)
check("fogo comeca no modo joystick (fase de aposta)",
      sim2.var("_control_joystick_mode") == 1
      and sim2.var("_game_state") == 1
      and sim2.var("_score") == 100)
sim2.press(1, 0x10)                     # joystick direita
check("joystick direita sobe a aposta",
      sim2.var("_bet") == 20, "aposta=%d" % sim2.var("_bet"))
sim2.press(1, 0x20)                     # fogo confirma
sim2.run(0.4)
check("fogo confirma a aposta no modo joystick",
      sim2.var("_game_state") == 2 and sim2.var("_score") == 80)
sim2.press(1, 0x20, 0.15)               # fogo chama a bola
sim2.run(0.8)
check("fogo chama bola no modo joystick",
      sim2.var("_balls_drawn") >= 1
      and 1 <= sim2.var("_last_ball") <= 75,
      "bolas=%d ultima=%d" % (sim2.var("_balls_drawn"),
      sim2.var("_last_ball")))
check("nao travou (halted=False)", not sim2.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
