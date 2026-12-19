#!/usr/bin/env python3
"""Smoke test do binario do MAZY num emulador Z80 generico.

Nao usa a BIOS do MC-1000: carrega o binario em 0x0100, entra em
0x0200 (modo gaming/TLOAD do z88dk), simula as portas do
AY-3-8910 e a porta 0x80, dispara o interrupt de 368 Hz e confere
a VRAM (0x8000, CG6 128x192). Variaveis do jogo sao lidas da
memoria pelos enderecos do .map do build (-m). O labirinto e
lido de _maze_grid para achar corredores livres para os testes
de movimento (o desenho muda com a semente).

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
  1. titulo -> M comeca (teclado): 3 vidas, fase 1, 3 monstros,
     saida trancada; P/O/Q/A movem o heroi num corredor livre.
  2. pegar a faca (+3), arremessar e matar um monstro (com
     monsters_left forcado a 1, a saida abre); chegar na saida
     passa para a fase 2.
  3. fogo do joystick comeca (modo joystick): direita, baixo
     (bit Q), cima e esquerda movem o heroi.
  4. monstro encostando com 1 vida encerra a partida.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "mazy"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/mazy-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_player_x", "_player_y", "_score", "_lives", "_phase",
             "_knives", "_monsters_left", "_exit_unlocked",
             "_kill_count", "_pickup_count", "_throw_count",
             "_death_count", "_game_state", "_facing", "_invuln",
             "_knife_x", "_knife_y", "_exit_x", "_exit_y",
             "_mon_x", "_mon_y", "_mon_on", "_maze_grid",
             "_control_joystick_mode", "_ticks"):
    if name not in symbols:
        print("SMOKE TEST: FALHOU (sem simbolo", name,
              "no .map; rode ./build.sh)")
        sys.exit(1)

GW, GH, OX, OY = 15, 21, 4, 20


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

    def wall(self, tx, ty):
        if tx < 0 or tx >= GW or ty < 0 or ty >= GH:
            return True
        return self.m.memory[symbols["_maze_grid"] + ty * GW + tx] != 0

    def corridor_h(self):
        """(tx,ty) com 3 casas livres na horizontal."""
        for ty in range(1, GH - 1):
            for tx in range(1, GW - 3):
                if not (self.wall(tx, ty) or self.wall(tx + 1, ty)
                        or self.wall(tx + 2, ty)):
                    return tx, ty
        return None

    def corridor_v(self):
        """(tx,ty) com 3 casas livres na vertical."""
        for tx in range(1, GW - 1):
            for ty in range(1, GH - 3):
                if not (self.wall(tx, ty) or self.wall(tx, ty + 1)
                        or self.wall(tx, ty + 2)):
                    return tx, ty
        return None

    def put_player(self, tx, ty):
        # poke duplo: um poke no meio de update_player seria
        # sobrescrito pelos locais nx/ny ja calculados
        for _ in range(2):
            self.poke("_player_x", OX + tx * 8)
            self.poke("_player_y", OY + ty * 8)
            self.poke("_invuln", 600)
            self.run(0.08)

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


def start_keyboard():
    sim = Sim()
    sim.run(3)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim


# ---------- cenario 1: titulo, M comeca, mover nos corredores
sim = Sim()
sim.run(3)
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
t0 = sim.varu("_ticks")
sim.run(0.5)
check("IRQ propria contando ticks", sim.varu("_ticks") > t0 + 100,
      "%d -> %d" % (t0, sim.varu("_ticks")))
check("tela de titulo desenhada (chao verde + paredes azuis)",
      sim.colors()[0] > 3000 and sim.colors()[2] > 3000
      and sim.colors()[1] > 500 and sim.colors()[3] > 500,
      str(sim.colors()))
best = (0, None)
for _ in range(50):
    sim.run(0.02)
    yellow = sim.colors()[1]
    if yellow > best[0]:
        best = (yellow, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class SnapTitle:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(SnapTitle(), "/tmp/mazy-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.8)
check("M comeca no modo teclado: 3 vidas, fase 1, 3 monstros, "
      "saida trancada",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_game_state") == 1
      and sim.var("_lives") == 3
      and sim.var("_phase") == 1
      and sim.var("_monsters_left") == 3
      and sim.var("_exit_unlocked") == 0
      and sim.var("_knives") == 0,
      "vidas=%d fase=%d monstros=%d" % (sim.var("_lives"),
      sim.var("_phase"), sim.var("_monsters_left")))
check("labirinto CG6 desenhado (verde + azul + amarelo + vermelho)",
      sim.colors()[0] > 3000 and sim.colors()[2] > 3000
      and sim.colors()[1] > 300 and sim.colors()[3] > 200,
      str(sim.colors()))

ch = sim.corridor_h()
cv = sim.corridor_v()
check("labirinto tem corredores livres H e V",
      ch is not None and cv is not None, "%s %s" % (ch, cv))
sim.put_player(ch[0], ch[1])
sim.run(0.1)
x0 = sim.var("_player_x")
sim.hold(0, 0x04, 0.5)                  # P direita
check("P move o heroi para a direita",
      sim.var("_player_x") >= x0 + 6,
      "x %d -> %d" % (x0, sim.var("_player_x")))
x1 = sim.var("_player_x")
sim.hold(7, 0x02, 0.5)                  # O esquerda
check("O move o heroi para a esquerda",
      sim.var("_player_x") <= x1 - 6,
      "x -> %d" % sim.var("_player_x"))
sim.put_player(cv[0], cv[1] + 2)
sim.run(0.1)
y0 = sim.var("_player_y")
sim.hold(1, 0x04, 0.5)                  # Q sobe (modo teclado)
check("Q sobe sem cancelar (modo teclado)",
      sim.var("_player_y") <= y0 - 6,
      "y %d -> %d" % (y0, sim.var("_player_y")))
y1 = sim.var("_player_y")
sim.hold(1, 0x01, 0.5)                  # A desce
check("A desce o heroi", sim.var("_player_y") >= y1 + 6,
      "y -> %d" % sim.var("_player_y"))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: heroi num corredor, monstros no labirinto
sim.put_player(ch[0] + 1, ch[1])
sim.run(0.3)
best = (0, None)
for _ in range(40):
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

# ---------- cenario 2: faca, arremesso, matar, saida, fase 2
sim2 = start_keyboard()
kx, ky = sim2.var("_knife_x"), sim2.var("_knife_y")
for _ in range(2):
    sim2.poke("_player_x", kx)
    sim2.poke("_player_y", ky)
    sim2.poke("_invuln", 600)
    sim2.run(0.15)
sim2.run(0.3)
check("pegar a faca da +3 facas e pontos",
      sim2.var("_pickup_count") >= 1 and sim2.var("_knives") >= 3
      and sim2.varu("_score") >= 10,
      "pegas=%d facas=%d pontos=%d" % (sim2.var("_pickup_count"),
      sim2.var("_knives"), sim2.varu("_score")))
check("placar espelhado em MC_SCOREA",
      sim2.m.memory[0x123] == min(255, sim2.varu("_score") // 10),
      "MC_SCOREA=%d" % sim2.m.memory[0x123])
# ultimo monstro: corredor H, heroi a esquerda, monstro 0 a direita
ch = sim2.corridor_h()
sim2.poke("_monsters_left", 1)
mx, my = OX + (ch[0] + 2) * 8, OY + ch[1] * 8
sim2.put_player(ch[0], ch[1])
sim2.poke("_facing", 0)
sim2.poke_at("_mon_x", 0, mx)
sim2.poke_at("_mon_y", 0, my)
sim2.poke_at("_mon_on", 0, 1)
sim2.run(0.1)
sim2.poke("_player_x", OX + ch[0] * 8)
sim2.poke("_player_y", OY + ch[1] * 8)
sim2.poke("_facing", 0)
sim2.poke_at("_mon_x", 0, mx)
sim2.poke_at("_mon_y", 0, my)
# fogo arremessa; segura o monstro no lugar durante o voo
sim2.pressed[5] = 0x02


def hold_monster(s):
    s.poke_at("_mon_x", 0, mx)
    s.poke_at("_mon_y", 0, my)
    s.poke("_invuln", 600)


sim2.run(0.25, sample=hold_monster)
sim2.pressed[5] = 0
sim2.run(0.8, sample=hold_monster)
check("fogo arremessa a faca",
      sim2.var("_throw_count") >= 1,
      "arremessos=%d facas=%d" % (sim2.var("_throw_count"),
      sim2.var("_knives")))
check("faca mata o monstro e abre a saida",
      sim2.var("_kill_count") >= 1
      and sim2.var("_monsters_left") == 0
      and sim2.var("_exit_unlocked") == 1
      and sim2.varu("_score") >= 110,
      "mortos=%d restantes=%d saida=%d pontos=%d" % (
      sim2.var("_kill_count"), sim2.var("_monsters_left"),
      sim2.var("_exit_unlocked"), sim2.varu("_score")))
# chegar na saida aberta passa de fase
for _ in range(2):
    sim2.poke("_player_x", sim2.var("_exit_x"))
    sim2.poke("_player_y", sim2.var("_exit_y"))
    sim2.poke("_invuln", 600)
    sim2.run(0.3)
check("sair pela porta aberta passa para a fase 2",
      sim2.var("_phase") == 2 and sim2.var("_monsters_left") == 4
      and sim2.var("_exit_unlocked") == 0
      and sim2.var("_game_state") == 1,
      "fase=%d monstros=%d pontos=%d" % (sim2.var("_phase"),
      sim2.var("_monsters_left"), sim2.varu("_score")))

# ---------- cenario 3: fogo do joystick comeca (modo joystick)
sim3 = Sim()
sim3.run(3)
sim3.press(1, 0x20)                     # fogo / tecla 9
sim3.run(0.5)
check("fogo comeca no modo joystick",
      sim3.var("_control_joystick_mode") == 1
      and sim3.var("_game_state") == 1
      and sim3.var("_monsters_left") == 3)
ch = sim3.corridor_h()
cv = sim3.corridor_v()
sim3.put_player(ch[0], ch[1])
sim3.run(0.1)
x0 = sim3.var("_player_x")
sim3.hold(1, 0x10, 0.5)                 # joystick direita
check("joystick direita move o heroi",
      sim3.var("_player_x") >= x0 + 6,
      "x %d -> %d" % (x0, sim3.var("_player_x")))
x1 = sim3.var("_player_x")
sim3.hold(1, 0x08, 0.5)                 # joystick esquerda
check("joystick esquerda move o heroi",
      sim3.var("_player_x") <= x1 - 6,
      "x -> %d" % sim3.var("_player_x"))
sim3.put_player(cv[0], cv[1])
sim3.run(0.1)
y0 = sim3.var("_player_y")
sim3.hold(1, 0x04, 0.5)                 # joystick baixo (bit Q)
check("joystick baixo desce o heroi no modo joystick",
      sim3.var("_player_y") >= y0 + 6,
      "y %d -> %d" % (y0, sim3.var("_player_y")))
y1 = sim3.var("_player_y")
sim3.hold(1, 0x02, 0.5)                 # joystick cima
check("joystick cima sobe o heroi",
      sim3.var("_player_y") <= y1 - 6,
      "y -> %d" % sim3.var("_player_y"))
check("nao travou (halted=False)", not sim3.m.halted)

# ---------- cenario 4: monstro encostando encerra a partida
sim4 = start_keyboard()
sim4.poke("_lives", 1)
sim4.poke("_invuln", 0)


def monster_on_player(s):
    s.poke_at("_mon_x", 0, s.var("_player_x"))
    s.poke_at("_mon_y", 0, s.var("_player_y"))
    s.poke_at("_mon_on", 0, 1)
    s.poke("_invuln", 0)


sim4.run(2.5, sample=monster_on_player)
check("monstro encostando com 1 vida encerra a partida",
      sim4.var("_death_count") >= 1 and sim4.var("_lives") <= 0
      and sim4.var("_game_state") == 2,
      "mortes=%d vidas=%d estado=%d" % (sim4.var("_death_count"),
      sim4.var("_lives"), sim4.var("_game_state")))

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
