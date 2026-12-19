#!/usr/bin/env python3
"""Smoke test do binario do HIGH SPEED BARRICADE num emulador
Z80 generico.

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
  1. titulo -> M comeca (teclado): rodada 1, 1 oponente,
     A desce e P vira a direita deixando rastro verde;
     o rastro vermelho do oponente aparece na arena.
  2. oponente bate na parede -> jogador vence a rodada.
  3. jogador bate na parede -> CPU vence a rodada.
  4. arena toda ocupada -> todos batem, empate sem ponto.
  5. rodada 5: 3 oponentes e velocidade maior.
  6. quinta vitoria encerra a partida (match_over).
  7. fogo do joystick comeca (modo joystick): Q desce.
"""
import os
import re
import sys

sys.path.insert(0, os.path.expanduser(
    "~/.local/lib/python3.12/site-packages"))
import z80  # noqa: E402

BIN = sys.argv[1] if len(sys.argv) > 1 else "high-speed-barricade"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/hsb-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_head_x", "_head_y", "_head_dir", "_head_alive",
             "_player_x", "_player_y", "_score", "_round_no",
             "_player_wins", "_cpu_wins", "_opponents",
             "_speed_level", "_round_result", "_match_over",
             "_steps_count", "_cpu_crashes", "_player_crashes",
             "_occ", "_control_joystick_mode", "_ticks"):
    if name not in symbols:
        print("SMOKE TEST: FALHOU (sem simbolo", name,
              "no .map; rode ./build.sh)")
        sys.exit(1)

class Sim:
    def __init__(self):
        self.m = z80.Z80Machine()
        self.m.set_memory_block(0x0100, open(BIN, "rb").read())
        self.m.set_memory_block(0x0038,
                                bytes([0xC3, 0x3B, 0x00, 0xED, 0x4D]))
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

    def var(self, name, idx=0):
        addr = symbols[name] + idx * 2
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def varu(self, name, idx=0):
        addr = symbols[name] + idx * 2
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
    # CSS=0: verde, amarelo, azul, vermelho
    palette = [(0, 200, 0), (240, 220, 0), (0, 60, 220),
               (220, 30, 30)]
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



def start_keyboard(steer=None):
    """Titulo -> M (teclado); segura a direcao dada na largada."""
    sim = Sim()
    sim.run(3)                          # desenho do titulo
    sim.press(5, 0x02)                  # M comeca (teclado)
    if steer is not None:
        sim.hold(steer[0], steer[1], 2.2)
    else:
        sim.run(2.2)
    return sim


# ---------- cenario 1: titulo, M comeca, duelo com rastros
sim = Sim()
sim.run(3)
check("video CG6 (porta 0x80=0x98, CSS=0)",
      sim.video_mode == 0x98, hex(sim.video_mode or 0))
check("reg7 configurado no titulo (IOA saida, IOB entrada)",
      (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
check("sem violacao de direcao do AY",
      sim.direction_violations == 0,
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
check("tela de titulo desenhada (arena azul + rastros)",
      sim.colors()[2] > 8000 and sim.colors()[0] > 200
      and sim.colors()[1] > 200 and sim.colors()[3] > 50,
      str(sim.colors()))
save_images(sim, "/tmp/hsb-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.hold(1, 0x01, 2.8)                  # A: desce desde a largada
check("M comeca no modo teclado: rodada 1, 1 oponente, vel 1",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_round_no") == 1
      and sim.var("_opponents") == 1
      and sim.var("_speed_level") == 1
      and sim.var("_player_wins") == 0
      and sim.var("_cpu_wins") == 0,
      "rodada=%d oponentes=%d vel=%d" % (
          sim.var("_round_no"), sim.var("_opponents"),
          sim.var("_speed_level")))
check("A desce deixando rastro (jogador vivo, passos e pontos)",
      sim.var("_player_y") >= 52
      and sim.var("_head_alive", 0) == 1
      and sim.var("_steps_count") >= 10
      and sim.varu("_score") >= 20,
      "player=(%d,%d) passos=%d pontos=%d" % (
          sim.var("_player_x"), sim.var("_player_y"),
          sim.var("_steps_count"), sim.varu("_score")))
check("arena CG6 com rastro verde e vermelho sobre azul",
      sim.colors()[2] > 15000 and sim.colors()[0] > 40
      and sim.colors()[3] > 40 and sim.colors()[1] > 500,
      str(sim.colors()))
x0 = sim.var("_player_x")
sim.hold(0, 0x04, 1.6)                  # P: vira a direita
check("P vira a direita no meio do duelo",
      sim.var("_player_x") >= x0 + 8
      and sim.var("_head_alive", 0) == 1,
      "player_x %d -> %d" % (x0, sim.var("_player_x")))
save_images(sim, PPM)
print("preview.png atualizado")
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0,
      str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: oponente bate na parede, rodada do jogador
sim2 = start_keyboard(steer=(1, 0x01))

def cpu_into_wall(s):
    if s.var("_cpu_crashes") == 0:
        s.poke("_head_x", 59, 1)        # encostado na parede direita
        s.poke("_head_y", 5, 1)
        s.poke("_head_dir", 0, 1)       # rumo a parede (a IA desvia
        # do rumo fatal, mas a celula vizinha de cima/baixo esta
        # livre: forca a batida ocupando tambem as saidas)
        occ = symbols["_occ"]
        for (cx, cy) in ((59, 4), (59, 6), (58, 5)):
            idx = cy * 60 + cx
            s.m.memory[occ + (idx >> 3)] |= 0x80 >> (idx & 7)

sim2.run(1.0, sample=cpu_into_wall)
check("oponente sem saida bate: jogador vence a rodada",
      sim2.var("_cpu_crashes") >= 1
      and sim2.var("_player_wins") == 1
      and sim2.var("_round_result") == 1
      and sim2.varu("_score") >= 350,
      "batidas cpu=%d vitorias=%d pontos=%d" % (
          sim2.var("_cpu_crashes"), sim2.var("_player_wins"),
          sim2.varu("_score")))

# ---------- cenario 3: jogador bate na parede, rodada da CPU
sim3 = start_keyboard(steer=(1, 0x01))

def player_into_wall(s):
    if s.var("_player_crashes") == 0:
        s.poke("_head_x", 59, 0)
        s.poke("_head_y", 5, 0)
        s.poke("_player_x", 59)
        s.poke("_player_y", 5)

# queued_dir segue para baixo (A segurado na largada): da
# celula (59,5) o passo para baixo esta livre, entao aponta
# o jogador para a direita com P antes de encostar na parede
sim3.hold(0, 0x04, 0.5)
sim3.run(1.0, sample=player_into_wall)
check("jogador bate na parede: CPU vence a rodada",
      sim3.var("_player_crashes") >= 1
      and sim3.var("_cpu_wins") == 1
      and sim3.var("_round_result") == 2,
      "batidas jogador=%d vitorias cpu=%d" % (
          sim3.var("_player_crashes"), sim3.var("_cpu_wins")))

# ---------- cenario 4: todos batem no mesmo passo, empate
sim4 = start_keyboard(steer=(1, 0x01))
occ = symbols["_occ"]
for i in range(630):
    sim4.m.memory[occ + i] = 0xFF       # arena toda ocupada
sim4.run(1.0)
check("todos batem juntos: empate, ninguem pontua na rodada",
      sim4.var("_round_result") == 3
      and sim4.var("_player_wins") == 0
      and sim4.var("_cpu_wins") == 0,
      "resultado=%d placar=%d-%d" % (
          sim4.var("_round_result"), sim4.var("_player_wins"),
          sim4.var("_cpu_wins")))

# ---------- cenario 5: rodada 5 tem 3 oponentes e mais velocidade
sim5 = start_keyboard(steer=(1, 0x01))
sim5.poke("_round_no", 4)               # proxima rodada sera a 5
sim5.run(1.0, sample=cpu_into_wall)
sim5.run(4.5)                           # faixa + largada da rodada 5
check("rodada 5: 3 oponentes vivos e velocidade nivel 5",
      sim5.var("_round_no") == 5
      and sim5.var("_opponents") == 3
      and sim5.var("_speed_level") == 5
      and sim5.var("_head_alive", 2) == 1
      and sim5.var("_head_alive", 3) == 1,
      "rodada=%d oponentes=%d vel=%d" % (
          sim5.var("_round_no"), sim5.var("_opponents"),
          sim5.var("_speed_level")))

# ---------- cenario 6: quinta vitoria encerra a partida
sim6 = start_keyboard(steer=(1, 0x01))
sim6.poke("_player_wins", 4)
sim6.run(1.0, sample=cpu_into_wall)
sim6.run(3.0)                           # faixa + tela de vitoria
check("quinta vitoria encerra a partida",
      sim6.var("_player_wins") == 5
      and sim6.var("_match_over") == 1,
      "vitorias=%d fim=%d" % (sim6.var("_player_wins"),
                              sim6.var("_match_over")))

# ---------- cenario 7: fogo do joystick comeca (modo joystick)
sim7 = Sim()
sim7.run(3)
sim7.press(1, 0x20)                     # fogo / tecla 9
sim7.hold(1, 0x04, 2.8)                 # joystick baixo (Q)
check("fogo comeca no modo joystick e Q desce",
      sim7.var("_control_joystick_mode") == 1
      and sim7.var("_round_no") == 1
      and sim7.var("_player_y") >= 52
      and sim7.var("_head_alive", 0) == 1,
      "modo=%d player=(%d,%d)" % (
          sim7.var("_control_joystick_mode"),
          sim7.var("_player_x"), sim7.var("_player_y")))
check("nao travou (halted=False)", not sim7.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
