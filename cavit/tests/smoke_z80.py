#!/usr/bin/env python3
"""Smoke test do binario do CAVIT num emulador Z80 generico.

Nao usa a BIOS do MC-1000: carrega o binario em 0x0100, entra em
0x0200 (modo gaming/TLOAD do z88dk), simula as portas do
AY-3-8910 e a porta 0x80, dispara o interrupt de 368 Hz e confere
a VRAM (0x8000, CG6 128x192). Variaveis do jogo sao lidas da
memoria pelos enderecos do .map do build (-m). A grade da
caverna (_grid, 14x16) e lida/escrita direto para montar
cenarios (tunel sob a pedra, rocha-mae ao lado do cavador).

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
  1. titulo, dificuldade O/P, M comeca, cavar para baixo.
  2. cavar ate o primeiro bau e recolher.
  3. rocha-mae nao se cava.
  4. fantasma piscando nao mata; inimigo solido mata e renasce.
  5. pedra derrubada esmaga inimigo e pontua combo.
  6. ultimo bau vence o nivel, bonus de tempo, nivel 2.
  7. tempo esgotado perde vida e o relogio volta a 45.
  8. pausa com M e retoma.
  9. game over e recomeco.
 10. fogo do joystick comeca: direita cava, baixo desce.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "cavit"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/cavit-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_hero_x", "_hero_y", "_hero_cx", "_hero_cy",
             "_level_no", "_cycle_no", "_score", "_lives",
             "_chests_left", "_chests_found", "_enemies_crushed",
             "_deaths_count", "_levels_cleared", "_digs_count",
             "_time_left", "_time_frames", "_difficulty",
             "_game_state", "_invuln", "_enemy_x", "_enemy_y",
             "_enemy_on", "_enemy_ghost", "_rock_x", "_rock_y",
             "_rock_state", "_first_chest_x", "_first_chest_y",
             "_enemy_count", "_rock_count", "_grid",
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
        self.m.sp = 0x7F00  # PL48: pilha acima do binario de 24 KB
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

    def var_arr(self, name, idx):
        addr = symbols[name] + idx * 2
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def poke_arr(self, name, idx, value):
        addr = symbols[name] + idx * 2
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def grid_get(self, cx, cy):
        return self.m.memory[symbols["_grid"] + cy * 16 + cx]

    def grid_set(self, cx, cy, value):
        self.m.memory[symbols["_grid"] + cy * 16 + cx] = value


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


def wait_state(sim, state, sec=9):
    waited = 0.0
    while sim.var("_game_state") != state and waited < sec:
        sim.run(0.25)
        waited += 0.25
    return sim


def start_keyboard():
    sim = Sim()
    sim.run(3.5)
    sim.press(5, 0x02)                  # M comeca (teclado)
    return wait_state(sim, 2)           # intro do nivel


# ---------- cenario 1: titulo, dificuldade, M comeca, cavar
sim = Sim()
sim.run(3.5)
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
      mem[0x103] == 0xFF and mem[0x104] == 1 and mem[0x106] == 0
      and mem[0x11B] == 0xFF and mem[0x120] == 0xC9
      and mem[0x125] == 0xFF and mem[0x130] == 0xC9
      and mem[0x163] == 0 and mem[0x164] == 0x80
      and mem[0x165] == 0 and mem[0x166] == 0x82)
check("vetor IM1 aponta para a IRQ propria",
      mem[0x38] == 0xC3 and (mem[0x39] | (mem[0x3A] << 8)) != 0x003B,
      hex(mem[0x39] | (mem[0x3A] << 8)))
check("titulo desenhado (terra vermelha + tunel azul)",
      sim.colors()[3] > 4000 and sim.colors()[2] > 3000
      and sim.colors()[1] > 500,
      str(sim.colors()))
save_images(sim, "/tmp/cavit-title.ppm", "preview-title.png")
print("preview-title.png atualizado")
sim.press(0, 0x04)                      # P: dificuldade sobe
check("P no titulo sobe a dificuldade", sim.var("_difficulty") == 2,
      str(sim.var("_difficulty")))
sim.press(7, 0x02)                      # O: dificuldade desce
check("O no titulo desce a dificuldade", sim.var("_difficulty") == 1,
      str(sim.var("_difficulty")))
sim.press(5, 0x02)                      # M comeca (teclado)
wait_state(sim, 2)
check("M comeca: modo teclado, 3 vidas, nivel 1, 4 baus, tempo",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_game_state") == 2 and sim.var("_lives") == 3
      and sim.var("_level_no") == 1 and sim.var("_chests_left") == 4
      and sim.var("_time_left") > 100,
      "vidas=%d baus=%d tempo=%d" % (sim.var("_lives"),
      sim.var("_chests_left"), sim.var("_time_left")))
check("caverna CG6 desenhada (terra vermelha dominante)",
      sim.colors()[3] > 8000 and sim.colors()[2] > 1000
      and sim.colors()[1] > 300 and sim.colors()[0] > 200,
      str(sim.colors()))
sim.poke("_invuln", 3000)
sim.hold(1, 0x01, 1.6)                  # A: desce e cava
check("A desce pelo poco e cava a terra (+10 por celula)",
      sim.var("_hero_cy") >= 2 and sim.var("_digs_count") >= 1
      and sim.varu("_score") >= 10,
      "hero=(%d,%d) cavadas=%d pontos=%d" % (sim.var("_hero_cx"),
      sim.var("_hero_cy"), sim.var("_digs_count"),
      sim.varu("_score")))
sim.hold(0, 0x04, 1.2)                  # P: cava para a direita
sim.hold(1, 0x01, 1.2)                  # A: cava mais fundo
check("cavar para o lado e fundo abre tuneis",
      sim.var("_digs_count") >= 3,
      "cavadas=%d hero=(%d,%d)" % (sim.var("_digs_count"),
      sim.var("_hero_cx"), sim.var("_hero_cy")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))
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

# ---------- cenario 2: cavar ate o primeiro bau
sim2 = start_keyboard()
fcx, fcy = sim2.var("_first_chest_x"), sim2.var("_first_chest_y")
sim2.poke("_invuln", 3000)
if fcx > 0:
    sim2.poke("_hero_cx", fcx - 1)
    sim2.poke("_hero_cy", fcy)
    sim2.grid_set(fcx - 1, fcy, 1)
    sim2.run(0.2)
    sim2.hold(0, 0x04, 1.0)             # P cava ate o bau
else:
    sim2.poke("_hero_cx", fcx + 1)
    sim2.poke("_hero_cy", fcy)
    sim2.grid_set(fcx + 1, fcy, 1)
    sim2.run(0.2)
    sim2.hold(7, 0x02, 1.0)             # O cava ate o bau
check("cavar ate o bau recolhe e pontua por profundidade",
      sim2.var("_chests_found") == 1 and sim2.var("_chests_left") == 3
      and sim2.varu("_score") >= 100 + fcy * 50,
      "bau=(%d,%d) pontos=%d" % (fcx, fcy, sim2.varu("_score")))

# ---------- cenario 3: rocha-mae nao se cava
sim3 = start_keyboard()
sim3.poke("_invuln", 3000)
sim3.grid_set(8, 0, 4)                  # rocha-mae a direita
digs0 = sim3.var("_digs_count")
sim3.hold(0, 0x04, 0.9)                 # P contra a rocha-mae
check("rocha-mae bloqueia (nao cava nem atravessa)",
      sim3.var("_hero_cx") == 7 and sim3.var("_digs_count") == digs0,
      "hero_cx=%d cavadas=%d" % (sim3.var("_hero_cx"),
      sim3.var("_digs_count")))

# ---------- cenario 4: fantasma nao mata, solido mata
sim4 = start_keyboard()
sim4.poke("_invuln", 0)
sim4.poke_arr("_enemy_ghost", 0, 1)
hx, hy = sim4.var("_hero_x"), sim4.var("_hero_y")

def hold_enemy_on_hero(s):
    s.poke_arr("_enemy_x", 0, hx)
    s.poke_arr("_enemy_y", 0, hy)
    s.poke_arr("_enemy_ghost", 0, 1)
    s.poke("_invuln", 0)

sim4.run(0.6, sample=hold_enemy_on_hero)
check("inimigo fantasma piscando nao mata",
      sim4.var("_lives") == 3 and sim4.var("_game_state") == 2,
      "vidas=%d" % sim4.var("_lives"))

def hold_solid_on_hero(s):
    s.poke_arr("_enemy_x", 0, hx)
    s.poke_arr("_enemy_y", 0, hy)
    s.poke_arr("_enemy_ghost", 0, 0)
    s.poke("_invuln", 0)

sim4.run(0.4, sample=hold_solid_on_hero)
wait_state(sim4, 2)
check("inimigo solido mata e renasce na boca do poco",
      sim4.var("_lives") == 2 and sim4.var("_deaths_count") == 1
      and sim4.var("_hero_cx") == 7 and sim4.var("_hero_cy") == 0
      and sim4.var("_game_state") == 2,
      "vidas=%d mortes=%d hero=(%d,%d)" % (sim4.var("_lives"),
      sim4.var("_deaths_count"), sim4.var("_hero_cx"),
      sim4.var("_hero_cy")))

# ---------- cenario 5: pedra derrubada esmaga
sim5 = start_keyboard()
sim5.poke("_invuln", 3000)
rcx = sim5.var_arr("_rock_x", 0) // 8
rcy = (sim5.var_arr("_rock_y", 0) - 24) // 12
for dy in (1, 2, 3):
    if rcy + dy < 14:
        sim5.grid_set(rcx, rcy + dy, 1)     # tunel sob a pedra
ex, ey = rcx * 8, 24 + min(rcy + 2, 13) * 12

def hold_enemy_under_rock(s):
    s.poke_arr("_enemy_x", 0, ex)
    s.poke_arr("_enemy_y", 0, ey)
    s.poke("_invuln", 3000)

sim5.run(2.2, sample=hold_enemy_under_rock)
check("cavar sob a pedra derruba e esmaga o inimigo (+200)",
      sim5.var("_enemies_crushed") >= 1
      and sim5.varu("_score") >= 200,
      "pedra=(%d,%d) esmagados=%d pontos=%d" % (rcx, rcy,
      sim5.var("_enemies_crushed"), sim5.varu("_score")))

# ---------- cenario 6: ultimo bau vence o nivel
sim6 = start_keyboard()
sim6.poke("_invuln", 3000)
sim6.poke("_chests_left", 0)
sim6.run(1.0)
check("recolher o ultimo bau vence o nivel com bonus de tempo",
      sim6.var("_levels_cleared") == 1 and sim6.varu("_score") > 500,
      "vencidos=%d pontos=%d" % (sim6.var("_levels_cleared"),
      sim6.varu("_score")))
wait_state(sim6, 2)
check("nivel 2 comeca com baus novos",
      sim6.var("_level_no") == 2 and sim6.var("_game_state") == 2
      and sim6.var("_chests_left") == 4,
      "nivel=%d baus=%d estado=%d" % (sim6.var("_level_no"),
      sim6.var("_chests_left"), sim6.var("_game_state")))

# ---------- cenario 7: tempo esgotado
sim7 = start_keyboard()
sim7.poke("_invuln", 3000)
sim7.poke("_time_frames", 20)
for _ in range(40):
    if sim7.var("_deaths_count") >= 1:
        break
    sim7.run(0.25)
wait_state(sim7, 2)
sim7.run(0.5)
check("tempo esgotado perde vida e o relogio volta a 45",
      sim7.var("_lives") == 2 and sim7.var("_deaths_count") == 1
      and 40 <= sim7.var("_time_left") <= 45,
      "vidas=%d tempo=%d" % (sim7.var("_lives"),
      sim7.var("_time_left")))

# ---------- cenario 8: pausa
sim8 = start_keyboard()
sim8.press(5, 0x02, 0.25)               # M pausa
check("M pausa o jogo", sim8.var("_game_state") == 5,
      "estado=%d" % sim8.var("_game_state"))
sim8.press(5, 0x02, 0.25)               # M retoma
sim8.run(0.5)
check("M retoma o jogo", sim8.var("_game_state") == 2,
      "estado=%d" % sim8.var("_game_state"))

# ---------- cenario 9: game over e recomeco
sim9 = start_keyboard()
sim9.poke("_lives", 1)
hx, hy = sim9.var("_hero_x"), sim9.var("_hero_y")

def hold_killer(s):
    s.poke_arr("_enemy_x", 0, hx)
    s.poke_arr("_enemy_y", 0, hy)
    s.poke_arr("_enemy_ghost", 0, 0)
    s.poke("_invuln", 0)

sim9.run(0.4, sample=hold_killer)
wait_state(sim9, 6)
check("perder a ultima vida encerra o jogo",
      sim9.var("_lives") == 0 and sim9.var("_game_state") == 6,
      "vidas=%d estado=%d" % (sim9.var("_lives"),
      sim9.var("_game_state")))
sim9.press(5, 0x02)                     # M volta ao titulo
sim9.run(3.5)                           # desenho do titulo
for _ in range(8):                      # M: fim -> titulo -> jogo
    if sim9.var("_game_state") in (1, 2):
        break
    sim9.press(5, 0x02)
    sim9.run(1.0)
wait_state(sim9, 2)
check("recomeco com 3 vidas e 0 pontos",
      sim9.var("_lives") == 3 and sim9.varu("_score") == 0
      and sim9.var("_game_state") == 2,
      "vidas=%d pontos=%d estado=%d" % (sim9.var("_lives"),
      sim9.varu("_score"), sim9.var("_game_state")))

# ---------- cenario 10: fogo do joystick comeca
sim10 = Sim()
sim10.run(3.5)
sim10.press(1, 0x20)                    # fogo / tecla 9
wait_state(sim10, 2)
check("fogo comeca no modo joystick",
      sim10.var("_control_joystick_mode") == 1
      and sim10.var("_lives") == 3 and sim10.var("_game_state") == 2)
sim10.poke("_invuln", 3000)
sim10.hold(1, 0x10, 2.0)                # joystick direita: cava
check("joystick direita cava para o lado",
      sim10.var("_hero_cx") >= 8 and sim10.var("_digs_count") >= 1,
      "hero=(%d,%d) cavadas=%d" % (sim10.var("_hero_cx"),
      sim10.var("_hero_cy"), sim10.var("_digs_count")))
sim10.hold(1, 0x04, 1.4)                # joystick baixo (bit Q)
check("joystick baixo desce/cava no modo joystick",
      sim10.var("_hero_cy") >= 1,
      "hero=(%d,%d)" % (sim10.var("_hero_cx"),
      sim10.var("_hero_cy")))
check("nao travou (halted=False)", not sim10.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
