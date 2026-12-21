#!/usr/bin/env python3
"""Smoke test do BATTLOT PL48 num emulador Z80 generico.

Sem BIOS: carrega o binario em 0x0100, entra em 0x0200 (modo
gaming/TLOAD), pilha em 0xBFFF (PL48), simula AY-3-8910 e a
porta 0x80, dispara a IRQ de 368 Hz e confere a VRAM CG6.
A simulacao do AY impoe a direcao do reg7 (comeca errada de
proposito): latch de linha so com IOA saida, leitura da matriz
so com IOB entrada.

Matriz: Y1(0xFD) A=01 I/joy-cima=02 Q/joy-baixo=04 Y/joy-esq=08
1/joy-dir=10 9/fogo=20; Y0(0xFE) P=04; Y5(0xDF) M=02;
Y7(0x7F) O=02; Y4(0xEF) espaco=08.

Cenarios (maquina fresca cada um):
 1. titulo, dificuldade O/P, M comeca (teclado), mover 4
    direcoes, atirar e quebrar tijolo.
 2. inimigos nascem e avancam; tiro do jogador destroi tanque.
 3. destruir a base inimiga vence a fase e soma bonus.
 4. base aliada destruida: perde 1 das 3 e refaz a fase;
    na terceira, fim de jogo; fogo recomeca.
 5. jogador atingido renasce; power-up recolhido.
 6. fogo do joystick comeca (modo joystick), direcoes e tiro.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "battlot"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/battlot-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
NAMES = ("_player_x", "_player_y", "_player_dir", "_player_on",
         "_stage_no", "_level_no", "_score", "_base_lives",
         "_ally_hp", "_enemy_hp", "_enemies_left",
         "_enemies_alive", "_kills", "_deaths", "_stages_cleared",
         "_shots_fired", "_brick_broken", "_powerups_taken",
         "_bases_lost", "_game_state", "_difficulty", "_invuln",
         "_enemy_x", "_enemy_y", "_enemy_on", "_eb_x", "_eb_y",
         "_eb_on", "_eb_dir", "_powerup_on",
         "_control_joystick_mode", "_ticks")
for name in NAMES:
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
        self.m.sp = 0xBFFF          # PL48: RAM ate 0xBFFF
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

    def var(self, name, idx=0):
        addr = symbols[name] + idx * 2
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def varu(self, name):
        addr = symbols[name]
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


def poke_hold(sim, values, sec=0.25):
    def sample(s):
        for name, value in values.items():
            if isinstance(value, tuple):
                s.poke(name, value[0], value[1])
            else:
                s.poke(name, value)
    sim.run(sec, sample=sample)


def start_keyboard():
    sim = Sim()
    sim.run(3.5)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(6)                          # intro da fase
    return sim


# ---------- 1: titulo, dificuldade, M, mover, atirar, tijolo
sim = Sim()
sim.run(3.5)
check("video CG6 (porta 0x80=0x98, CSS=0)", sim.video_mode == 0x98,
      hex(sim.video_mode or 0))
check("reg7 no titulo (IOA saida, IOB entrada)",
      (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
check("sem violacao de direcao do AY",
      sim.direction_violations == 0, str(sim.direction_violations))
check("linhas varridas Y0/Y1/Y4/Y5/Y7",
      {0xFE, 0xFD, 0xEF, 0xDF, 0x7F} <= sim.latches_seen,
      str(sorted(hex(x) for x in sim.latches_seen)))
mem = sim.m.memory
check("modo de jogo: variaveis 0x0100 inicializadas",
      mem[0x103] == 0xFF and mem[0x104] == 0x01 and mem[0x106] == 0x00
      and mem[0x11B] == 0xFF and mem[0x120] == 0xC9
      and mem[0x125] == 0xFF and mem[0x130] == 0xC9
      and mem[0x163] == 0x00 and mem[0x164] == 0x80)
check("vetor IM1 aponta para a IRQ propria",
      mem[0x38] == 0xC3 and (mem[0x39] | (mem[0x3A] << 8)) != 0x003B,
      hex(mem[0x39] | (mem[0x3A] << 8)))
check("titulo desenhado (campo verde, tijolo vermelho, azul)",
      sim.colors()[0] > 3000 and sim.colors()[3] > 1000
      and sim.colors()[2] > 2000 and sim.colors()[1] > 500,
      str(sim.colors()))
save_images(sim, "/tmp/battlot-title.ppm", "preview-title.png")
print("preview-title.png atualizado")
sim.press(7, 0x02)                      # O: dificuldade desce
check("O no titulo baixa a dificuldade",
      sim.var("_difficulty") == 1, str(sim.var("_difficulty")))
sim.press(0, 0x04)                      # P: volta ao normal
check("P no titulo sobe a dificuldade",
      sim.var("_difficulty") == 2, str(sim.var("_difficulty")))
sim.press(5, 0x02)                      # M comeca
sim.run(6)
check("M comeca no modo teclado: fase 1, 3 bases, HP cheios",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_game_state") == 1 and sim.var("_stage_no") == 0
      and sim.var("_base_lives") == 3 and sim.var("_ally_hp") == 6
      and sim.var("_enemy_hp") == 5 and sim.varu("_score") == 0,
      "bases=%d ally=%d enemy=%d" % (sim.var("_base_lives"),
                                     sim.var("_ally_hp"),
                                     sim.var("_enemy_hp")))
x0, y0 = sim.var("_player_x"), sim.var("_player_y")
sim.hold(1, 0x04, 1.1)                  # Q sobe (teclado)
check("Q sobe no modo teclado (sem cancelar)",
      sim.var("_player_y") <= y0 - 8 and sim.var("_player_dir") == 0,
      "y %d -> %d" % (y0, sim.var("_player_y")))
sim.run(0.2)
y1 = sim.var("_player_y")
sim.hold(1, 0x01, 1.1)                  # A desce
check("A desce", sim.var("_player_y") >= y1 + 8
      and sim.var("_player_dir") == 2,
      "y %d -> %d" % (y1, sim.var("_player_y")))
sim.hold(0, 0x04, 1.1)                  # P direita
check("P vai para a direita", sim.var("_player_x") >= x0 + 6
      and sim.var("_player_dir") == 1,
      "x %d -> %d" % (x0, sim.var("_player_x")))
x1 = sim.var("_player_x")
sim.hold(7, 0x02, 1.1)                  # O esquerda
check("O vai para a esquerda", sim.var("_player_x") <= x1 - 6
      and sim.var("_player_dir") == 3,
      "x %d -> %d" % (x1, sim.var("_player_x")))
# atirar para cima contra o anel de tijolo da base aliada:
# coloca o tanque sob o anel (col 7, linha 19 = tijolo)
poke_hold(sim, {"_player_x": 16, "_player_y": 16 + 10 * 8,
                "_player_dir": 0}, 0.1)
sim.poke("_invuln", 300)
sim.poke("_player_on", 1)
shots0 = sim.var("_shots_fired")
sim.press(5, 0x02, 0.6)                 # M atira
sim.run(0.8)
check("M atira e quebra tijolo",
      sim.var("_shots_fired") > shots0
      and sim.var("_brick_broken") >= 1,
      "tiros=%d tijolos=%d" % (sim.var("_shots_fired"),
                               sim.var("_brick_broken")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))
# previa: fase 3 (mata) com inimigos em campo
poke_hold(sim, {"_stage_no": 2, "_invuln": 900}, 0.2)
sim.run(4, sample=lambda s: s.poke("_invuln", 900))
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

# ---------- 2: inimigos nascem, avancam e morrem a tiro
sim2 = start_keyboard()
sim2.run(6)
check("inimigos nascem da cota da fase",
      sim2.var("_enemies_alive") >= 1,
      "vivos=%d restantes=%d" % (sim2.var("_enemies_alive"),
                                 sim2.var("_enemies_left")))
moved = False
for i in range(6):
    if sim2.var("_enemy_on", i) and sim2.var("_enemy_y", i) > 16:
        moved = True
check("inimigo avanca para o sul (rumo a base aliada)", moved,
      "ys=%s" % [sim2.var("_enemy_y", i) for i in range(6)])
# poe um inimigo na mira do jogador e atira
poke_hold(sim2, {"_player_x": 0, "_player_y": 16 + 10 * 8,
                 "_player_dir": 0, "_invuln": 300}, 0.1)
# forca o slot 0 como padrao (2 HP) parado na frente
def place_enemy(s):
    s.poke("_enemy_on", 1, 0)
    s.poke("_enemy_x", 0, 0)
    s.poke("_enemy_y", 16 + 7 * 8, 0)
sim2.run(0.1, sample=place_enemy)
kills0 = sim2.var("_kills")
for _ in range(6):
    sim2.press(5, 0x02, 0.12)
    sim2.run(0.5, sample=place_enemy)
    if sim2.var("_kills") > kills0:
        break
check("tiros do jogador destroem tanque inimigo e pontuam",
      sim2.var("_kills") > kills0 and sim2.varu("_score") >= 100,
      "kills=%d pontos=%d" % (sim2.var("_kills"),
                              sim2.varu("_score")))

# ---------- 3: destruir a base inimiga vence a fase
sim3 = start_keyboard()


def aim_at_enemy_base(s):
    s.poke("_enemy_hp", 1)
    s.poke("_player_x", 56)
    s.poke("_player_y", 16 + 3 * 8)
    s.poke("_player_dir", 0)
    s.poke("_player_on", 1)
    s.poke("_invuln", 300)


sim3.run(0.2, sample=aim_at_enemy_base)
for _ in range(8):
    sim3.press(5, 0x02, 0.15)           # quebra o anel, depois a base
    sim3.run(0.8, sample=aim_at_enemy_base)
    if sim3.var("_stages_cleared") >= 1:
        break
sim3.run(9)
check("destruir a base inimiga vence a fase com bonus",
      sim3.var("_stages_cleared") == 1 and sim3.var("_stage_no") == 1
      and sim3.varu("_score") >= 1000,
      "fase=%d vencidas=%d pontos=%d" % (sim3.var("_stage_no"),
                                         sim3.var("_stages_cleared"),
                                         sim3.varu("_score")))

# ---------- 4: base aliada cai 3 vezes = fim de jogo
sim4 = start_keyboard()


def enemy_bullet_on_ally(s):
    s.poke("_ally_hp", 1)
    s.poke("_eb_on", 1, 0)
    s.poke("_eb_x", 63, 0)
    s.poke("_eb_y", 176, 0)
    s.poke("_eb_dir", 2, 0)             # para baixo


sim4.run(0.3, sample=enemy_bullet_on_ally)
sim4.run(10)                            # banner + intro
check("base aliada destruida: restam 2 e a fase recomeca",
      sim4.var("_base_lives") == 2 and sim4.var("_bases_lost") == 1
      and sim4.var("_ally_hp") == 6 and sim4.var("_stage_no") == 0,
      "bases=%d ally=%d" % (sim4.var("_base_lives"),
                            sim4.var("_ally_hp")))
sim4.poke("_base_lives", 1)
sim4.run(0.3, sample=enemy_bullet_on_ally)
sim4.run(10)
check("terceira base perdida encerra o jogo",
      sim4.var("_base_lives") == 0 and sim4.var("_game_state") == 2,
      "bases=%d estado=%d" % (sim4.var("_base_lives"),
                              sim4.var("_game_state")))
sim4.press(5, 0x02)                     # volta ao titulo
sim4.run(3.5)
sim4.press(5, 0x02)                     # recomeca
sim4.run(7)
check("fogo apos o fim recomeca com 3 bases",
      sim4.var("_base_lives") == 3 and sim4.var("_game_state") == 1
      and sim4.varu("_score") == 0,
      "bases=%d estado=%d" % (sim4.var("_base_lives"),
                              sim4.var("_game_state")))

# ---------- 5: jogador atingido renasce; power-up
sim5 = start_keyboard()
poke_hold(sim5, {"_invuln": 0}, 0.1)


def bullet_on_player(s):
    px = s.var("_player_x")
    py = s.var("_player_y")
    s.poke("_invuln", 0)
    s.poke("_eb_on", 1, 0)
    s.poke("_eb_x", px + 3, 0)
    s.poke("_eb_y", py - 6, 0)
    s.poke("_eb_dir", 2, 0)


sim5.run(0.4, sample=bullet_on_player)
sim5.run(7)
check("jogador atingido renasce junto a base (sem perder base)",
      sim5.var("_deaths") == 1 and sim5.var("_player_on") == 1
      and sim5.var("_base_lives") == 3,
      "mortes=%d bases=%d" % (sim5.var("_deaths"),
                              sim5.var("_base_lives")))


def drop_on_player(s):
    s.poke("_powerup_on", 1)
    # kind/x/y nao expostos: usa o que estiver; forca via memoria
    # pelos simbolos internos se existirem
    for nm, val in (("_powerup_kind", 0), ("_powerup_timer", 600),
                    ("_powerup_x", s.var("_player_x")),
                    ("_powerup_y", s.var("_player_y"))):
        if nm in symbols:
            s.poke(nm, val)


if "_powerup_x" in symbols:
    sim5.run(0.5, sample=drop_on_player)
    sim5.run(0.5)
    check("power-up recolhido ao passar por cima",
          sim5.var("_powerups_taken") >= 1,
          "powerups=%d" % sim5.var("_powerups_taken"))
else:
    check("power-up recolhido ao passar por cima", False,
          "sem simbolo _powerup_x")

# ---------- 6: joystick
sim6 = Sim()
sim6.run(3.5)
sim6.press(1, 0x20)                     # fogo comeca
sim6.run(6)
check("fogo comeca no modo joystick",
      sim6.var("_control_joystick_mode") == 1
      and sim6.var("_game_state") == 1
      and sim6.var("_base_lives") == 3)
y0 = sim6.var("_player_y")
sim6.hold(1, 0x02, 1.1)                 # joystick cima
check("joystick cima sobe", sim6.var("_player_y") <= y0 - 8,
      "y %d -> %d" % (y0, sim6.var("_player_y")))
y1 = sim6.var("_player_y")
sim6.hold(1, 0x04, 1.1)                 # joystick baixo (bit Q)
check("joystick baixo desce no modo joystick",
      sim6.var("_player_y") >= y1 + 8,
      "y %d -> %d" % (y1, sim6.var("_player_y")))
x0 = sim6.var("_player_x")
sim6.hold(1, 0x10, 1.1)                 # joystick direita
check("joystick direita anda", sim6.var("_player_x") >= x0 + 6,
      "x %d -> %d" % (x0, sim6.var("_player_x")))
sim6.poke("_invuln", 300)
sim6.poke("_player_on", 1)
shots0 = sim6.var("_shots_fired")
sim6.press(1, 0x20, 0.6)                # fogo atira
sim6.run(0.5)
check("fogo do joystick atira", sim6.var("_shots_fired") > shots0,
      "tiros=%d" % sim6.var("_shots_fired"))
check("nao travou (halted=False)", not sim6.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
