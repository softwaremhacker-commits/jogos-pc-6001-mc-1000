#!/usr/bin/env python3
"""Smoke test do binario do GOD HURRICANE num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): energia 100, fase 1, 3 alvos;
     P/O/Q/A movem o funil; energia cai com o tempo.
  2. sugar e arremessar: poke do funil sobre o objeto 0, fogo
     suga, fogo arremessa e o objeto atinge o predio do meio.
  3. derrubar o ultimo predio passa de fase (poke de hp/alvos).
  4. fogo do joystick comeca (modo joystick): direita, cima e
     baixo (bit Q) movem o funil.
  5. energia zerada encerra a partida (tela de fim de jogo).
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "god-hurricane"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/god-hurricane-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_hurricane_x", "_hurricane_y", "_score", "_energy",
             "_phase", "_targets_left", "_held_type", "_suck_count",
             "_throw_count", "_hit_count", "_destroyed_count",
             "_damage_count", "_game_state", "_obj_x", "_obj_y",
             "_obj_state", "_target_hp",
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

    def var_at(self, name, idx):
        addr = symbols[name] + idx * 2
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def poke_at(self, name, idx, value):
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


def suck_object0(sim):
    """Poe o funil sobre o objeto 0 e aperta fogo (M)."""
    poke_hold(sim, {"_hurricane_x": sim.var_at("_obj_x", 0) + 6,
                    "_hurricane_y": 160}, 0.2)
    sim.press(5, 0x02, 0.2)            # fogo: suga
    sim.run(0.3)


# ---------- cenario 1: titulo, M comeca, mover o funil, energia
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
check("tela de titulo desenhada (ceu azul + funil amarelo)",
      sim.colors()[2] > 8000 and sim.colors()[1] > 1500,
      str(sim.colors()))
# previa do titulo: melhor quadro de uma janela (funil visivel)
best = (0, None)
for _ in range(30):
    sim.run(0.02)
    yellow = sim.colors()[1]
    if yellow > best[0]:
        best = (yellow, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class SnapTitle:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(SnapTitle(), "/tmp/god-hurricane-title.ppm",
            "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: energia 100, fase 1, 3 alvos",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_game_state") == 1
      and 97 <= sim.var("_energy") <= 100
      and sim.var("_phase") == 1
      and sim.var("_targets_left") == 3
      and sim.var("_held_type") == -1,
      "energia=%d fase=%d alvos=%d" % (sim.var("_energy"),
      sim.var("_phase"), sim.var("_targets_left")))
check("cidade CG6 desenhada (azul + verde + amarelo + vermelho)",
      sim.colors()[2] > 3000 and sim.colors()[0] > 1500
      and sim.colors()[1] > 1000 and sim.colors()[3] > 500,
      str(sim.colors()))
x0, y0 = sim.var("_hurricane_x"), sim.var("_hurricane_y")
sim.hold(0, 0x04, 0.5)                  # P direita
check("P move o funil para a direita",
      sim.var("_hurricane_x") >= x0 + 8,
      "x %d -> %d" % (x0, sim.var("_hurricane_x")))
x1 = sim.var("_hurricane_x")
sim.hold(7, 0x02, 0.5)                  # O esquerda
check("O move o funil para a esquerda",
      sim.var("_hurricane_x") <= x1 - 6,
      "x -> %d" % sim.var("_hurricane_x"))
sim.hold(1, 0x04, 0.5)                  # Q sobe (modo teclado)
check("Q sobe sem cancelar (modo teclado)",
      sim.var("_hurricane_y") <= y0 - 8,
      "y %d -> %d" % (y0, sim.var("_hurricane_y")))
y1 = sim.var("_hurricane_y")
sim.hold(1, 0x01, 0.5)                  # A desce
check("A desce o funil", sim.var("_hurricane_y") >= y1 + 4,
      "y -> %d" % sim.var("_hurricane_y"))
e0 = sim.var("_energy")
sim.run(2.2)
check("energia cai com o tempo (1/s)",
      sim.var("_energy") <= e0 - 1,
      "energia %d -> %d" % (e0, sim.var("_energy")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: funil sugando sobre a cidade
poke_hold(sim, {"_hurricane_x": 64, "_hurricane_y": 138}, 0.2)
sim.run(0.4)
best = (0, None)
for _ in range(20):
    sim.run(0.02)
    red = sim.colors()[3]
    if red > best[0]:
        best = (red, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: sugar e arremessar no predio do meio
sim2 = start_keyboard()
suck_object0(sim2)
check("fogo suga o objeto do chao",
      sim2.var("_suck_count") == 1 and sim2.var("_held_type") >= 0
      and sim2.var_at("_obj_state", 0) == 1,
      "sugados=%d segurado=%d" % (sim2.var("_suck_count"),
      sim2.var("_held_type")))
# posiciona a esquerda do predio do meio (x=54) e arremessa
poke_hold(sim2, {"_hurricane_x": 40, "_hurricane_y": 142}, 0.15)
sim2.hold(0, 0x04, 0.1)                 # P: aponta para a direita
sim2.press(5, 0x02, 0.2)                # fogo: arremessa
check("fogo arremessa o objeto segurado",
      sim2.var("_throw_count") == 1 and sim2.var("_held_type") == -1,
      "arremessos=%d" % sim2.var("_throw_count"))
sim2.run(1.2)
check("objeto arremessado atinge o predio e pontua",
      sim2.var("_hit_count") >= 1 and sim2.varu("_score") >= 100,
      "impactos=%d pontos=%d hp_meio=%d" % (sim2.var("_hit_count"),
      sim2.varu("_score"), sim2.var_at("_target_hp", 1)))

# ---------- cenario 3: derrubar o ultimo predio passa de fase
sim3 = start_keyboard()
sim3.poke_at("_target_hp", 0, 1)
sim3.poke_at("_target_hp", 1, 0)
sim3.poke_at("_target_hp", 2, 0)
sim3.poke("_targets_left", 1)
for _attempt in range(4):
    if sim3.var("_phase") == 2:
        break
    for _wait in range(20):             # espera o objeto 0 renascer
        if sim3.var_at("_obj_state", 0) == 0:
            break
        sim3.run(0.3)
    suck_object0(sim3)
    if sim3.var("_held_type") < 0:
        continue
    # arremessa da direita para a esquerda, no predio 0
    poke_hold(sim3, {"_hurricane_x": 40, "_hurricane_y": 146}, 0.15)
    sim3.hold(7, 0x02, 0.1)             # O: aponta para a esquerda
    sim3.press(5, 0x02, 0.2)            # arremessa
    sim3.run(1.5)
check("derrubar o ultimo predio passa para a fase 2",
      sim3.var("_destroyed_count") >= 1 and sim3.var("_phase") == 2
      and sim3.var("_targets_left") == 3,
      "derrubados=%d fase=%d alvos=%d pontos=%d" % (
      sim3.var("_destroyed_count"), sim3.var("_phase"),
      sim3.var("_targets_left"), sim3.varu("_score")))

# ---------- cenario 4: fogo do joystick comeca (modo joystick)
sim4 = Sim()
sim4.run(2)
sim4.press(1, 0x20)                     # fogo / tecla 9
sim4.run(0.5)
check("fogo comeca no modo joystick",
      sim4.var("_control_joystick_mode") == 1
      and sim4.var("_game_state") == 1
      and sim4.var("_targets_left") == 3)
x0, y0 = sim4.var("_hurricane_x"), sim4.var("_hurricane_y")
sim4.hold(1, 0x10, 0.5)                 # joystick direita
check("joystick direita move o funil",
      sim4.var("_hurricane_x") >= x0 + 8,
      "x %d -> %d" % (x0, sim4.var("_hurricane_x")))
sim4.hold(1, 0x04, 0.5)                 # joystick baixo (bit Q)
check("joystick baixo desce o funil no modo joystick",
      sim4.var("_hurricane_y") >= y0 + 8,
      "y %d -> %d" % (y0, sim4.var("_hurricane_y")))
y1 = sim4.var("_hurricane_y")
sim4.hold(1, 0x02, 0.5)                 # joystick cima
check("joystick cima sobe o funil",
      sim4.var("_hurricane_y") <= y1 - 6,
      "y -> %d" % sim4.var("_hurricane_y"))
check("nao travou (halted=False)", not sim4.m.halted)

# ---------- cenario 5: energia zero encerra a partida
sim5 = start_keyboard()
sim5.poke("_energy", 1)
sim5.run(3)
check("energia zero encerra a partida (fim de jogo)",
      sim5.var("_energy") == 0 and sim5.var("_game_state") == 2,
      "energia=%d estado=%d" % (sim5.var("_energy"),
      sim5.var("_game_state")))

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
