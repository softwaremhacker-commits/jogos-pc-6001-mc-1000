#!/usr/bin/env python3
"""Smoke test do binario do TUMBLE BUGS num emulador Z80 generico.

Nao usa a BIOS do MC-1000: carrega o binario em 0x0100, entra em
0x0200 (modo gaming/TLOAD do z88dk), simula as portas do
AY-3-8910 e a porta 0x80, dispara o interrupt de 368 Hz e confere
a VRAM (0x8000, CG6 128x192). Variaveis do jogo sao lidas da
memoria pelos enderecos do .map do build (-m); o labirinto
(_maze, 15x19) e lido para achar cruzamentos e sementes.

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
  1. titulo -> M comeca (teclado): 3 vidas, fase 1, sementes;
     P/O/Q/A movem o inseto a partir de um cruzamento.
  2. comer semente pontua e baixa o contador; empurrao com fogo
     atordoa/pontua; semente grande liga o poder e besouro
     encostado e comido.
  3. ultima semente limpa a fase e passa para a fase 2.
  4. fogo do joystick comeca (modo joystick): lados/cima/baixo.
  5. besouro encostado custa vida; sem vidas, fim de jogo.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "tumble-bugs"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/tumble-bugs-screen.ppm"
MW, MH, OX, OY = 15, 19, 4, 24

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_player_x", "_player_y", "_player_dir", "_score",
             "_lives", "_phase", "_dots_left", "_beetle_count",
             "_eaten_count", "_push_count", "_death_count",
             "_beetles_eaten", "_powered_t", "_game_state",
             "_beetle_x", "_beetle_y", "_maze",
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


def maze(sim):
    base = symbols["_maze"]
    return [sim.m.memory[base + i] for i in range(MW * MH)]


def walkable(sim, tx, ty):
    return (0 <= tx < MW and 0 <= ty < MH
            and maze(sim)[ty * MW + tx] != 1)


def crossroads(sim):
    for ty in range(1, MH - 1):
        for tx in range(1, MW - 1):
            if (walkable(sim, tx, ty) and walkable(sim, tx + 1, ty)
                    and walkable(sim, tx - 1, ty)
                    and walkable(sim, tx, ty + 1)
                    and walkable(sim, tx, ty - 1)):
                return tx, ty
    return None


def place_player(sim, tx, ty):
    sim.poke("_player_x", OX + tx * 8)
    sim.poke("_player_y", OY + ty * 8)


def park_beetles(sim):
    for i, (tx, ty) in enumerate([(1, 1), (13, 1), (1, 17),
                                  (13, 17), (7, 1)]):
        sim.poke_at("_beetle_x", i, OX + tx * 8)
        sim.poke_at("_beetle_y", i, OY + ty * 8)


def start_keyboard():
    sim = Sim()
    sim.run(4)  # geracao + desenho inicial ~3 s de CPU
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(3)  # cena da fase desenha (~2 s de CPU)
    return sim


# ---------- cenario 1: titulo, M comeca, mover nas 4 direcoes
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
check("tela de titulo desenhada (chao azul + paredes verdes)",
      sim.colors()[2] > 8000 and sim.colors()[0] > 3000,
      str(sim.colors()))
save_images(sim, "/tmp/tumble-bugs-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(3)
check("M comeca no modo teclado: 3 vidas, fase 1, 2 besouros",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_game_state") == 1
      and sim.var("_lives") == 3
      and sim.var("_phase") == 1
      and sim.var("_beetle_count") == 2
      and sim.var("_dots_left") > 60,
      "vidas=%d fase=%d sementes=%d" % (sim.var("_lives"),
      sim.var("_phase"), sim.var("_dots_left")))
check("labirinto CG6 desenhado (azul + verde + amarelo + vermelho)",
      sim.colors()[2] > 5000 and sim.colors()[0] > 3000
      and sim.colors()[1] > 300 and sim.colors()[3] > 100,
      str(sim.colors()))
cross = crossroads(sim)
check("labirinto tem cruzamento de 4 saidas", cross is not None,
      str(cross))
park_beetles(sim)
for name, line, mask, axis, sign in (
        ("P move para a direita", 0, 0x04, "_player_x", 1),
        ("O move para a esquerda", 7, 0x02, "_player_x", -1),
        ("Q sobe sem cancelar (modo teclado)", 1, 0x04, "_player_y", -1),
        ("A desce", 1, 0x01, "_player_y", 1)):
    place_player(sim, *cross)
    before = sim.var(axis)
    sim.hold(line, mask, 0.9)
    moved = (sim.var(axis) - before) * sign
    check(name, moved >= 8, "%s %d -> %d" % (axis, before,
          sim.var(axis)))
    park_beetles(sim)
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))
place_player(sim, *cross)
park_beetles(sim)
sim.run(0.3)
save_images(sim, PPM)
print("preview.png atualizado")

# ---------- cenario 2: semente, empurrao, poder e besouro comido
sim2 = start_keyboard()
park_beetles(sim2)
dot = next((i % MW, i // MW) for i, t in enumerate(maze(sim2))
           if t == 2)
dots0, score0 = sim2.var("_dots_left"), sim2.varu("_score")
place_player(sim2, *dot)
sim2.run(0.4)
check("comer semente pontua e baixa o contador",
      sim2.var("_eaten_count") >= 1
      and sim2.var("_dots_left") < dots0
      and sim2.varu("_score") > score0,
      "comidas=%d sementes %d->%d pontos=%d" % (
      sim2.var("_eaten_count"), dots0, sim2.var("_dots_left"),
      sim2.varu("_score")))
cross2 = crossroads(sim2)
place_player(sim2, *cross2)
sim2.poke("_player_dir", 0)
sim2.poke_at("_beetle_x", 0, OX + (cross2[0] + 1) * 8)
sim2.poke_at("_beetle_y", 0, OY + cross2[1] * 8)
bx0 = sim2.var_at("_beetle_x", 0)
sim2.press(5, 0x02, 0.2)                # fogo: empurra
sim2.run(0.2)
check("fogo empurra o besouro a frente e pontua",
      sim2.var("_push_count") == 1
      and sim2.var_at("_beetle_x", 0) > bx0,
      "empurroes=%d besouro x %d->%d" % (sim2.var("_push_count"),
      bx0, sim2.var_at("_beetle_x", 0)))
park_beetles(sim2)
sim2.poke_at("_beetle_x", 0, OX + 13 * 8)  # longe da semente grande
place_player(sim2, 1, 1)
sim2.run(0.4)
check("semente grande liga o poder",
      sim2.var("_powered_t") > 0,
      "poder=%d" % sim2.var("_powered_t"))
sim2.poke_at("_beetle_x", 0, sim2.var("_player_x"))
sim2.poke_at("_beetle_y", 0, sim2.var("_player_y"))
sim2.run(0.5)
check("com poder, encostar come o besouro (+200)",
      sim2.var("_beetles_eaten") == 1 and sim2.var("_lives") == 3,
      "comidos=%d vidas=%d pontos=%d" % (sim2.var("_beetles_eaten"),
      sim2.var("_lives"), sim2.varu("_score")))

# ---------- cenario 3: ultima semente passa de fase
sim3 = start_keyboard()
park_beetles(sim3)
dot3 = next((i % MW, i // MW) for i, t in enumerate(maze(sim3))
            if t == 2)
sim3.poke("_dots_left", 1)
place_player(sim3, *dot3)
sim3.run(4)  # nova fase redesenha a cena
check("comer a ultima semente passa para a fase 2",
      sim3.var("_phase") == 2 and sim3.var("_beetle_count") == 3
      and sim3.var("_dots_left") > 60,
      "fase=%d besouros=%d sementes=%d pontos=%d" % (
      sim3.var("_phase"), sim3.var("_beetle_count"),
      sim3.var("_dots_left"), sim3.varu("_score")))

# ---------- cenario 4: fogo do joystick comeca (modo joystick)
sim4 = Sim()
sim4.run(4)
sim4.press(1, 0x20)                     # fogo / tecla 9
sim4.run(3)
check("fogo comeca no modo joystick",
      sim4.var("_control_joystick_mode") == 1
      and sim4.var("_game_state") == 1
      and sim4.var("_lives") == 3)
cross4 = crossroads(sim4)
park_beetles(sim4)
for name, mask, axis, sign in (
        ("joystick direita move", 0x10, "_player_x", 1),
        ("joystick esquerda move", 0x08, "_player_x", -1),
        ("joystick baixo desce (bit Q)", 0x04, "_player_y", 1),
        ("joystick cima sobe", 0x02, "_player_y", -1)):
    place_player(sim4, *cross4)
    before = sim4.var(axis)
    sim4.hold(1, mask, 0.9)
    moved = (sim4.var(axis) - before) * sign
    check(name, moved >= 8, "%s %d -> %d" % (axis, before,
          sim4.var(axis)))
    park_beetles(sim4)
check("nao travou (halted=False)", not sim4.m.halted)

# ---------- cenario 5: besouro encostado custa vida; fim de jogo
sim5 = start_keyboard()
sim5.run(3.5)                           # besouros saem do atordoamento
sim5.poke_at("_beetle_x", 0, sim5.var("_player_x"))
sim5.poke_at("_beetle_y", 0, sim5.var("_player_y"))
sim5.run(4)
check("besouro encostado custa uma vida",
      sim5.var("_death_count") == 1 and sim5.var("_lives") == 2,
      "mortes=%d vidas=%d" % (sim5.var("_death_count"),
      sim5.var("_lives")))
sim5.poke("_lives", 1)
sim5.run(3.5)
sim5.poke_at("_beetle_x", 0, sim5.var("_player_x"))
sim5.poke_at("_beetle_y", 0, sim5.var("_player_y"))
sim5.run(4)
check("sem vidas encerra a partida (fim de jogo)",
      sim5.var("_lives") == 0 and sim5.var("_game_state") == 2,
      "vidas=%d estado=%d" % (sim5.var("_lives"),
      sim5.var("_game_state")))

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
