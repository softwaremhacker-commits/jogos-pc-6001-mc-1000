#!/usr/bin/env python3
"""Smoke test do binario do ROBOT BOMBER num emulador Z80 generico.

Nao usa a BIOS do MC-1000: carrega o binario em 0x0100, entra em
0x0200 (modo gaming/TLOAD do z88dk), simula as portas do
AY-3-8910 e a porta 0x80, dispara o interrupt de 368 Hz e confere
a VRAM (0x8000, CG6 128x192). Variaveis do jogo sao lidas da
memoria pelos enderecos do .map do build (-m). Os robos sao a
struct Robot (12 bytes: fx,fy int; x,y,state,type,hp,cooldown,
dying,pad bytes); os humanos, struct Human de 10 bytes.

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
  1. titulo -> M comeca (teclado): onda 1, 3 vidas, robos e
     humanos; move nas 4 direcoes e diagonal; fogo+direcao
     atira E anda ao mesmo tempo.
  2. tiro do jogador mata robo perseguidor (+100).
  3. encostar no humano resgata (+1000, cadeia).
  4. robo encosta no jogador e mata; renasce na mesma onda.
  5. eletrodo mata o jogador.
  6. limpar a onda paga bonus e avanca (onda 2 tem atirador).
  7. fogo do joystick comeca (modo joystick): direita, baixo
     (bit Q) e fogo+direita atirando e andando.
  8. atirador dispara contra o jogador; onda 5 e mais cheia
     e tem robo pesado.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "robot-bomber"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/robot-bomber-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_player_x", "_player_y", "_player_fx", "_player_fy",
             "_wave_no", "_score", "_lives", "_robots_alive",
             "_robots_total", "_humans_alive", "_humans_rescued",
             "_rescue_chain", "_player_bullets_active",
             "_enemy_bullets_active", "_shots_fired",
             "_robots_killed", "_bonus_last", "_death_cause",
             "_game_state", "_robots", "_humans", "_electrode_x",
             "_electrode_y", "_invuln", "_control_joystick_mode",
             "_ticks"):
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

    def poke_player(self, x, y):
        self.poke("_player_x", x)
        self.poke("_player_y", y)
        self.poke("_player_fx", x << 4)
        self.poke("_player_fy", y << 4)

    def robot_addr(self, i):
        return symbols["_robots"] + i * 12

    def robot_state(self, i):
        return self.m.memory[self.robot_addr(i) + 6]

    def robot_type(self, i):
        return self.m.memory[self.robot_addr(i) + 7]

    def poke_robot(self, i, x, y, state=1, rtype=0, hp=1, cooldown=200):
        addr = self.robot_addr(i)
        for off, val in ((0, x << 4), (2, y << 4)):
            self.m.memory[addr + off] = val & 0xFF
            self.m.memory[addr + off + 1] = (val >> 8) & 0xFF
        self.m.memory[addr + 4] = x
        self.m.memory[addr + 5] = y
        self.m.memory[addr + 6] = state
        self.m.memory[addr + 7] = rtype
        self.m.memory[addr + 8] = hp
        self.m.memory[addr + 9] = cooldown
        self.m.memory[addr + 10] = 0

    def only_robots(self, keep):
        for i in range(10):
            if i not in keep:
                self.m.memory[self.robot_addr(i) + 6] = 0
        self.poke("_robots_alive", len(keep))

    def human_addr(self, i):
        return symbols["_humans"] + i * 10

    def human_state(self, i):
        return self.m.memory[self.human_addr(i) + 6]

    def poke_human(self, i, x, y, state=1):
        addr = self.human_addr(i)
        for off, val in ((0, x << 4), (2, y << 4)):
            self.m.memory[addr + off] = val & 0xFF
            self.m.memory[addr + off + 1] = (val >> 8) & 0xFF
        self.m.memory[addr + 4] = x
        self.m.memory[addr + 5] = y
        self.m.memory[addr + 6] = state
        self.m.memory[addr + 8] = 200

    def park_humans(self):
        for i in range(4):
            self.poke_human(i, 8 + i * 4, 170)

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
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim


def settle(sim, x=60, y=92):
    # um robo longe e jogador invulneravel: nada morre no teste
    def sample(s):
        s.poke_player(x, y)
        s.poke("_invuln", 600)
        s.poke_robot(0, 8, 24)
        s.park_humans()
    sim.only_robots([0])
    sim.run(0.3, sample=sample)


# ---------- cenario 1: titulo, M comeca, mover e atirar andando
sim = Sim()
sim.run(1.6)
best = (0, None)
for _ in range(20):
    sim.run(0.02)
    score_img = sim.colors()[0] * 3 + sim.colors()[1] + sim.colors()[3]
    if score_img > best[0]:
        best = (score_img, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class SnapTitle:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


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
check("tela de titulo desenhada (arena azul + borda amarela)",
      sim.colors()[2] > 8000 and sim.colors()[1] > 500,
      str(sim.colors()))
save_images(SnapTitle(), "/tmp/robot-bomber-title.ppm",
            "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: onda 1, 3 vidas, robos, humanos",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_wave_no") == 1 and sim.var("_lives") == 3
      and sim.var("_robots_total") == 6
      and sim.var("_robots_alive") >= 5
      and sim.var("_humans_alive") == 4
      and sim.var("_game_state") == 1,
      "onda=%d vidas=%d robos=%d humanos=%d" % (
          sim.var("_wave_no"), sim.var("_lives"),
          sim.var("_robots_alive"), sim.var("_humans_alive")))
check("arena CG6 desenhada (azul + amarelo + vermelho + verde)",
      sim.colors()[2] > 8000 and sim.colors()[1] > 500
      and sim.colors()[3] > 200 and sim.colors()[0] > 100,
      str(sim.colors()))

for name, line, mask, axis, delta in (
        ("P move para a direita", 0, 0x04, "_player_x", 1),
        ("O move para a esquerda", 7, 0x02, "_player_x", -1),
        ("Q move para cima (teclado)", 1, 0x04, "_player_y", -1),
        ("A move para baixo", 1, 0x01, "_player_y", 1)):
    settle(sim)
    before = sim.var(axis)
    sim.hold(line, mask, 0.4)
    moved = (sim.var(axis) - before) * delta
    check(name, moved >= 4, "%s %d -> %d" % (axis, before,
          sim.var(axis)))
settle(sim)
x0, y0 = sim.var("_player_x"), sim.var("_player_y")
sim.pressed[0] = 0x04                   # P
sim.pressed[1] = 0x04                   # Q (diagonal)
sim.run(0.4)
sim.pressed[0] = sim.pressed[1] = 0
check("diagonal P+Q move nos dois eixos",
      sim.var("_player_x") >= x0 + 3 and sim.var("_player_y") <= y0 - 3,
      "pos (%d,%d) -> (%d,%d)" % (x0, y0, sim.var("_player_x"),
      sim.var("_player_y")))

settle(sim)
shots0 = sim.var("_shots_fired")
saw_bullet = [False]
sim.pressed[5] = 0x02                   # M fogo
sim.pressed[0] = 0x04                   # P apontando p/ direita
sim.run(0.6, sample=lambda s: saw_bullet.__setitem__(
    0, saw_bullet[0] or s.var("_player_bullets_active") >= 1))
sim.pressed[5] = sim.pressed[0] = 0
check("fogo+direcao atira E anda ao mesmo tempo",
      sim.var("_shots_fired") > shots0 and saw_bullet[0]
      and sim.var("_player_x") > 60,
      "tiros=%d player_x=%d" % (sim.var("_shots_fired"),
      sim.var("_player_x")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 50,
      str(sim.reg7_writes))

# previa de jogo: arena cheia, jogador atirando
sim2p = start_keyboard()
sim2p.poke_player(60, 92)
sim2p.poke("_invuln", 600)
sim2p.pressed[5] = 0x02
sim2p.pressed[0] = 0x04
sim2p.run(0.18)
sim2p.pressed[5] = sim2p.pressed[0] = 0
best = (0, None)
for _ in range(30):
    sim2p.run(0.02)
    sim2p.poke("_invuln", 600)
    score_img = sim2p.colors()[0] * 3 + sim2p.colors()[1] \
        + sim2p.colors()[3]
    if score_img > best[0]:
        best = (score_img, bytes(sim2p.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado (robos=%d humanos=%d)" % (
    sim2p.var("_robots_alive"), sim2p.var("_humans_alive")))

# ---------- cenario 2: tiro mata robo (+100)
sim2 = start_keyboard()
sim2.only_robots([0])
sim2.park_humans()
sim2.poke_player(30, 92)
sim2.poke_robot(0, 84, 92)
sim2.poke("_invuln", 600)
sim2.run(0.2)
sim2.pressed[5] = 0x02                  # M fogo
sim2.pressed[0] = 0x04                  # P direita
sim2.run(1.2)
sim2.pressed[5] = sim2.pressed[0] = 0
check("tiro mata robo perseguidor e pontua 100",
      sim2.var("_robots_killed") >= 1
      and sim2.varu("_score") >= 100,
      "mortos=%d pontos=%d" % (sim2.var("_robots_killed"),
      sim2.varu("_score")))
check("placar espelhado no modo de jogo (pontos/10)",
      sim2.m.memory[0x123] == min(sim2.varu("_score") // 10, 255),
      "MC_SCOREA=%d" % sim2.m.memory[0x123])

# ---------- cenario 3: resgatar humano
sim3 = start_keyboard()
settle(sim3)
sim3.poke_human(0, 60, 92)
sim3.run(0.5)
check("encostar resgata o humano (+1000, cadeia 1)",
      sim3.var("_humans_rescued") >= 1
      and sim3.varu("_score") >= 1000
      and sim3.var("_rescue_chain") >= 1
      and sim3.human_state(0) == 0,
      "resgatados=%d pontos=%d cadeia=%d" % (
          sim3.var("_humans_rescued"), sim3.varu("_score"),
          sim3.var("_rescue_chain")))

# ---------- cenario 4: robo encosta e mata
sim4 = start_keyboard()
sim4.only_robots([0])
sim4.park_humans()
sim4.poke_player(60, 92)
sim4.poke_robot(0, 60, 92)
sim4.poke("_invuln", 0)
sim4.run(3.0)
check("robo encosta, mata e renasce na mesma onda",
      sim4.var("_lives") == 2 and sim4.var("_death_cause") == 3
      and sim4.var("_wave_no") == 1
      and sim4.var("_robots_alive") >= 1,
      "vidas=%d causa=%d onda=%d robos=%d" % (
          sim4.var("_lives"), sim4.var("_death_cause"),
          sim4.var("_wave_no"), sim4.var("_robots_alive")))

# ---------- cenario 5: eletrodo mata
sim5 = start_keyboard()
sim5.only_robots([0])
sim5.poke_robot(0, 8, 24)
sim5.park_humans()
ex = sim5.m.memory[symbols["_electrode_x"]]
ey = sim5.m.memory[symbols["_electrode_y"]]
sim5.poke_player(ex - 1, ey - 3)        # centro do jogador no eletrodo
sim5.poke("_invuln", 0)
sim5.run(3.0)
check("eletrodo mata o jogador e renasce na mesma onda",
      sim5.var("_lives") == 2 and sim5.var("_death_cause") == 1
      and sim5.var("_wave_no") == 1,
      "vidas=%d causa=%d onda=%d eletrodo=(%d,%d)" % (
          sim5.var("_lives"), sim5.var("_death_cause"),
          sim5.var("_wave_no"), ex, ey))

# ---------- cenario 6: limpar a onda avanca com bonus
sim6 = start_keyboard()
sim6.only_robots([0])
sim6.park_humans()
sim6.poke_player(30, 92)
sim6.poke_robot(0, 84, 92)
sim6.poke("_invuln", 600)
sim6.run(0.2)
sim6.pressed[5] = 0x02
sim6.pressed[0] = 0x04
sim6.run(2.0)
sim6.pressed[5] = sim6.pressed[0] = 0
types2 = [sim6.robot_type(i) for i in range(10)
          if sim6.robot_state(i) == 1]
check("limpar a onda paga bonus e avanca p/ onda 2 c/ atirador",
      sim6.var("_wave_no") == 2
      and sim6.var("_bonus_last") >= 500
      and sim6.var("_robots_total") == 7
      and 1 in types2,
      "onda=%d bonus=%d robos=%d tipos=%s" % (
          sim6.var("_wave_no"), sim6.var("_bonus_last"),
          sim6.var("_robots_total"), types2))

# ---------- cenario 7: fogo do joystick comeca
sim7 = Sim()
sim7.run(2)
sim7.press(1, 0x20)                     # fogo / tecla 9
sim7.run(0.5)
check("fogo comeca no modo joystick",
      sim7.var("_control_joystick_mode") == 1
      and sim7.var("_lives") == 3 and sim7.var("_wave_no") == 1)
settle(sim7)
x0 = sim7.var("_player_x")
sim7.hold(1, 0x10, 0.4)                 # joystick direita
check("joystick direita move", sim7.var("_player_x") >= x0 + 4,
      "player_x %d -> %d" % (x0, sim7.var("_player_x")))
settle(sim7)
y0 = sim7.var("_player_y")
sim7.hold(1, 0x04, 0.4)                 # joystick baixo (bit Q)
check("joystick baixo desce no modo joystick",
      sim7.var("_player_y") >= y0 + 4,
      "player_y %d -> %d" % (y0, sim7.var("_player_y")))
settle(sim7)
shots0 = sim7.var("_shots_fired")
sim7.pressed[1] = 0x20 | 0x10           # fogo + direita
sim7.run(0.6)
sim7.pressed[1] = 0
check("joystick fogo+direita atira e anda",
      sim7.var("_shots_fired") > shots0
      and sim7.var("_player_x") > 60,
      "tiros=%d player_x=%d" % (sim7.var("_shots_fired"),
      sim7.var("_player_x")))
check("nao travou (halted=False)", not sim7.m.halted)

# ---------- cenario 8: atirador dispara; onda 5 mais cheia
sim8 = start_keyboard()
sim8.poke("_wave_no", 2)
sim8.run(0.5)
shooter = None
for i in range(10):
    if sim8.robot_state(i) == 1 and sim8.robot_type(i) == 1:
        shooter = i
        break
check("onda 2 tem robo atirador", shooter is not None,
      "indice=%s" % shooter)
if shooter is not None:
    sim8.only_robots([shooter])
    sim8.park_humans()
    sim8.poke_player(84, 92)
    sim8.poke_robot(shooter, 30, 92, rtype=1, cooldown=0)
    saw_enemy = [False]

    def keep(s):
        s.poke("_invuln", 600)
        s.m.memory[s.robot_addr(shooter) + 9] = 0
        saw_enemy[0] = saw_enemy[0] or \
            s.var("_enemy_bullets_active") >= 1
    sim8.run(2.0, sample=keep)
    check("atirador dispara contra o jogador", saw_enemy[0],
          "tiros inimigos=%d" % sim8.var("_enemy_bullets_active"))
sim8.poke("_wave_no", 5)
sim8.run(0.5)
types5 = [sim8.robot_type(i) for i in range(10)
          if sim8.robot_state(i) == 1]
check("dificuldade sobe: onda 5 cheia e com robo pesado",
      sim8.var("_robots_total") == 10 and 2 in types5,
      "robos=%d tipos=%s" % (sim8.var("_robots_total"), types5))

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
