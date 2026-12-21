#!/usr/bin/env python3
"""Smoke test do binario do ASCEND num emulador Z80 generico.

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

Cenarios: titulo, M comeca, correr/pular/escada, bloco
empurrado de baixo, fantasma mata, fogo desce escada e mata,
"!" invencivel bane fantasma, porta vence fase e volta do
nivel, tempo acaba, game over/recomeco, fogo joystick.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "ascend"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/canyon-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_hero_x", "_hero_y", "_stage_no", "_level_no",
             "_score", "_lives", "_hero_state", "_jumps_count",
             "_deaths_count", "_stages_cleared", "_blocks_pushed",
             "_ghosts_banished", "_bonuses_found", "_hazard_speed",
             "_time_left", "_invuln", "_invincible",
             "_ghost_x", "_ghost_floor", "_ghost_on",
             "_fire_x", "_fire_y", "_fire_floor", "_fire_on",
             "_block_x", "_block_floor", "_bonus_on",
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


def poke_arr(sim, name, idx, value):
    addr = symbols[name] + idx * 2
    sim.m.memory[addr] = value & 0xFF
    sim.m.memory[addr + 1] = (value >> 8) & 0xFF


def var_arr(sim, name, idx):
    addr = symbols[name] + idx * 2
    value = sim.m.memory[addr] | (sim.m.memory[addr + 1] << 8)
    return value - 0x10000 if value & 0x8000 else value


def start_keyboard():
    sim = Sim()
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(3.5)                        # intro da fase
    return sim


# ---------- cenario 1: titulo, M comeca, correr/pular/escada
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
check("tela de titulo desenhada (fundo azul + torre vermelha)",
      sim.colors()[2] > 8000 and sim.colors()[3] > 800
      and sim.colors()[1] > 800,
      str(sim.colors()))
save_images(sim, "/tmp/ascend-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(3.5)
check("M comeca no modo teclado: 0 pts, 3 vidas, fase 1, tempo",
      sim.var("_control_joystick_mode") == 0
      and sim.varu("_score") == 0 and sim.var("_lives") == 3
      and sim.var("_stage_no") == 0 and sim.var("_level_no") == 1
      and sim.var("_time_left") >= 70,
      "pontos=%d vidas=%d tempo=%d" % (sim.varu("_score"),
      sim.var("_lives"), sim.var("_time_left")))
check("torre CG6 desenhada (4 cores presentes)",
      sim.colors()[0] > 300 and sim.colors()[1] > 500
      and sim.colors()[2] > 5000 and sim.colors()[3] > 800,
      str(sim.colors()))
x0 = sim.var("_hero_x")
sim.hold(0, 0x04, 0.8)                  # P direita
check("P corre para a direita", sim.var("_hero_x") >= x0 + 8,
      "hero_x %d -> %d" % (x0, sim.var("_hero_x")))
sim.run(0.3)
# volta para area livre e pula
poke_hold(sim, {"_hero_x": 50, "_hero_y": 172}, 0.2)
y_ground = sim.var("_hero_y")
jumps0 = sim.var("_jumps_count")
min_y = [y_ground]
sim.pressed[1] = 0x04                   # Q pula (fora da escada)
sim.run(0.5, sample=lambda s: min_y.__setitem__(
    0, min(min_y[0], s.var("_hero_y"))))
sim.pressed[1] = 0
sim.run(0.8)
check("Q pula sem cancelar (sobe e volta ao chao)",
      sim.var("_jumps_count") > jumps0 and min_y[0] <= y_ground - 10
      and sim.var("_hero_y") == y_ground,
      "hero_y %d -> min %d -> %d" % (y_ground, min_y[0],
      sim.var("_hero_y")))
# escada da fase 1: interface 0 em x=16 (chao -> andar 1)
poke_hold(sim, {"_hero_x": 15, "_hero_y": 172,
                "_invuln": 300}, 0.2)
sim.hold(1, 0x04, 1.4)                  # Q sobre a escada: sobe
sim.run(0.3)
check("escada sobe ao andar 1 e pontua por altura (+50)",
      sim.var("_hero_y") == 144 and sim.varu("_score") >= 50,
      "hero_y=%d pontos=%d estado=%d" % (sim.var("_hero_y"),
      sim.varu("_score"), sim.var("_hero_state")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: fase 4, heroi no andar 2, fogo e "!" em cena
poke_hold(sim, {"_stage_no": 3, "_hero_x": 20, "_hero_y": 116,
                "_invuln": 300}, 0.3)
sim.run(0.3)
def dress(s):
    poke_arr(s, "_fire_on", 0, 1)
    poke_arr(s, "_fire_x", 0, 80)
    poke_arr(s, "_fire_y", 0, 64)
    poke_arr(s, "_fire_floor", 0, 4)
    s.poke("_bonus_on", 1)
    for name, value in (("_bonus_x", 96), ("_bonus_floor", 3)):
        addr = symbols[name]
        s.m.memory[addr] = value & 0xFF
        s.m.memory[addr + 1] = (value >> 8) & 0xFF
    s.poke("_invuln", 300)
sim.run(0.4, sample=dress)
best = (0, None)
for _ in range(20):
    sim.run(0.02, sample=dress)
    yellow = sim.colors()[1]
    if yellow > best[0]:
        best = (yellow, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: bloco empurrado de baixo
sim2 = start_keyboard()
# fase 1: bloco 0 no andar 1, x=70; heroi no chao sob ele
check("bloco inicial no andar 1",
      var_arr(sim2, "_block_floor", 0) == 1
      and var_arr(sim2, "_block_x", 0) == 70,
      "andar=%d x=%d" % (var_arr(sim2, "_block_floor", 0),
      var_arr(sim2, "_block_x", 0)))
poke_hold(sim2, {"_hero_x": 71, "_hero_y": 172, "_invuln": 0}, 0.2)
sim2.press(1, 0x04, 0.15)               # Q pula sob o bloco
sim2.run(1.2)
check("pular de baixo empurra o bloco ao andar acima (+50)",
      var_arr(sim2, "_block_floor", 0) == 2
      and sim2.var("_blocks_pushed") >= 1
      and sim2.varu("_score") >= 50,
      "andar=%d empurrados=%d pontos=%d" % (
      var_arr(sim2, "_block_floor", 0),
      sim2.var("_blocks_pushed"), sim2.varu("_score")))

# ---------- cenario 3: fantasma mata
sim3 = start_keyboard()
def ghost_on_hero(s):
    poke_arr(s, "_ghost_on", 0, 1)
    poke_arr(s, "_ghost_floor", 0, 0)
    poke_arr(s, "_ghost_x", 0, s.var("_hero_x"))
    s.poke("_invuln", 0)
    s.poke("_invincible", 0)
sim3.run(0.4, sample=ghost_on_hero)
sim3.run(2.5)
check("fantasma mata e renasce no inicio da fase",
      sim3.var("_lives") == 2 and sim3.var("_deaths_count") == 1
      and sim3.var("_stage_no") == 0 and sim3.var("_hero_y") == 172,
      "vidas=%d mortes=%d pos=(%d,%d)" % (sim3.var("_lives"),
      sim3.var("_deaths_count"), sim3.var("_hero_x"),
      sim3.var("_hero_y")))

# ---------- cenario 4: fogo desce pela escada
sim4 = start_keyboard()
def fire_top(s):
    poke_arr(s, "_fire_on", 0, 1)
    poke_arr(s, "_fire_floor", 0, 5)
    poke_arr(s, "_fire_x", 0, 36)
    poke_arr(s, "_fire_y", 0, 36)
sim4.run(0.2, sample=fire_top)
sim4.run(4)
check("bola de fogo desce do topo usando a escada",
      var_arr(sim4, "_fire_floor", 0) < 5
      and var_arr(sim4, "_fire_y", 0) > 36,
      "andar=%d y=%d x=%d" % (var_arr(sim4, "_fire_floor", 0),
      var_arr(sim4, "_fire_y", 0), var_arr(sim4, "_fire_x", 0)))

# ---------- cenario 5: fogo mata
sim5 = start_keyboard()
def fire_on_hero(s):
    poke_arr(s, "_fire_on", 0, 1)
    poke_arr(s, "_fire_x", 0, s.var("_hero_x"))
    poke_arr(s, "_fire_y", 0, s.var("_hero_y") + 2)
    poke_arr(s, "_fire_floor", 0, 0)
    s.poke("_invuln", 0)
    s.poke("_invincible", 0)
sim5.run(0.4, sample=fire_on_hero)
sim5.run(2.5)
check("bola de fogo mata e perde vida",
      sim5.var("_lives") == 2 and sim5.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim5.var("_lives"),
      sim5.var("_deaths_count")))

# ---------- cenario 6: "!" da invencibilidade e bane fantasma
sim6 = start_keyboard()
poke_hold(sim6, {"_bonus_on": 1, "_invuln": 0}, 0.1)
# bonus_x/bonus_floor sao escalares: poe o "!" sobre o heroi
def bonus_on_hero(s):
    s.poke("_bonus_on", 1)
    # _bonus_x/_bonus_floor nao estao na lista obrigatoria;
    # usa os simbolos direto
    for name, value in (("_bonus_x", s.var("_hero_x")),
                        ("_bonus_floor", 0)):
        addr = symbols[name]
        s.m.memory[addr] = value & 0xFF
        s.m.memory[addr + 1] = (value >> 8) & 0xFF
bonus_on_hero(sim6)
sim6.run(0.5)
check('"!" coletado: +300 e invencibilidade',
      sim6.var("_bonuses_found") == 1
      and sim6.varu("_score") >= 300
      and sim6.var("_invincible") > 0,
      "bonus=%d pontos=%d invencivel=%d" % (
      sim6.var("_bonuses_found"), sim6.varu("_score"),
      sim6.var("_invincible")))
score_before = sim6.varu("_score")
def ghost_on_invincible(s):
    poke_arr(s, "_ghost_on", 0, 1)
    poke_arr(s, "_ghost_floor", 0, 0)
    poke_arr(s, "_ghost_x", 0, s.var("_hero_x"))
    s.poke("_invuln", 0)
ghost_on_invincible(sim6)
sim6.run(0.5)
check("invencivel bane o fantasma (+200) sem perder vida",
      sim6.var("_ghosts_banished") >= 1
      and sim6.var("_lives") == 3
      and sim6.varu("_score") >= score_before + 200,
      "banidos=%d vidas=%d pontos=%d" % (
      sim6.var("_ghosts_banished"), sim6.var("_lives"),
      sim6.varu("_score")))

# ---------- cenario 7: porta vence a fase; fase 10 volta nivel 2
sim7 = start_keyboard()
poke_hold(sim7, {"_hero_x": 104, "_hero_y": 32, "_invuln": 0}, 0.3)
sim7.run(3.5)
check("porta do topo vence a fase 1 (500 + bonus de tempo)",
      sim7.var("_stage_no") == 1
      and sim7.var("_stages_cleared") == 1
      and sim7.varu("_score") >= 900,
      "fase=%d vencidas=%d pontos=%d" % (sim7.var("_stage_no"),
      sim7.var("_stages_cleared"), sim7.varu("_score")))
speed1 = sim7.var("_hazard_speed")
poke_hold(sim7, {"_stage_no": 9}, 0.3)
sim7.run(0.3)
# fase 10 (impar? stage 9): porta a direita (stage par=108;
# 9 e impar -> porta em x=6, inicio a direita)
poke_hold(sim7, {"_hero_x": 8, "_hero_y": 32, "_invuln": 0}, 0.3)
sim7.run(3.5)
check("vencer a fase 10 volta a fase 1 no nivel 2, mais rapido",
      sim7.var("_stage_no") == 0 and sim7.var("_level_no") == 2
      and sim7.var("_stages_cleared") == 2
      and sim7.var("_hazard_speed") > speed1,
      "fase=%d nivel=%d velocidade %d -> %d" % (
      sim7.var("_stage_no"), sim7.var("_level_no"), speed1,
      sim7.var("_hazard_speed")))

# ---------- cenario 8: tempo acaba
sim8 = start_keyboard()
poke_hold(sim8, {"_time_left": 1}, 0.2)
sim8.run(4)
check("tempo esgotado perde vida e reinicia a fase",
      sim8.var("_lives") == 2 and sim8.var("_deaths_count") == 1
      and sim8.var("_time_left") > 40,
      "vidas=%d mortes=%d tempo=%d" % (sim8.var("_lives"),
      sim8.var("_deaths_count"), sim8.var("_time_left")))

# ---------- cenario 9: game over e recomeco
sim9 = start_keyboard()
sim9.poke("_lives", 1)
sim9.run(0.4, sample=ghost_on_hero)
sim9.run(3)
check("perder a ultima vida encerra o jogo",
      sim9.var("_lives") == 0 and sim9.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim9.var("_lives"),
      sim9.var("_deaths_count")))
sim9.press(5, 0x02)                     # M: volta ao titulo
sim9.run(0.5)
sim9.press(5, 0x02)                     # M: recomeca
sim9.run(2)
check("fogo apos o fim recomeca com 3 vidas",
      sim9.var("_lives") == 3 and sim9.varu("_score") == 0,
      "vidas=%d pontos=%d" % (sim9.var("_lives"),
      sim9.varu("_score")))

# ---------- cenario 10: fogo do joystick comeca (modo joystick)
sim10 = Sim()
sim10.run(2)
sim10.press(1, 0x20)                    # fogo / tecla 9
sim10.run(3.5)
check("fogo comeca no modo joystick",
      sim10.var("_control_joystick_mode") == 1
      and sim10.var("_lives") == 3)
x0 = sim10.var("_hero_x")
sim10.hold(1, 0x10, 0.8)                # joystick direita
check("joystick direita corre", sim10.var("_hero_x") >= x0 + 8,
      "hero_x %d -> %d" % (x0, sim10.var("_hero_x")))
sim10.run(0.3)
poke_hold(sim10, {"_hero_x": 50, "_hero_y": 172}, 0.2)
jumps0 = sim10.var("_jumps_count")
sim10.press(1, 0x02, 0.2)               # joystick cima pula
sim10.run(0.8)
check("joystick cima pula fora da escada",
      sim10.var("_jumps_count") > jumps0,
      "pulos=%d" % sim10.var("_jumps_count"))
poke_hold(sim10, {"_hero_x": 15, "_hero_y": 144}, 0.2)
sim10.hold(1, 0x04, 1.4)                # joystick baixo (bit Q)
sim10.run(0.3)
check("joystick baixo desce a escada no modo joystick",
      sim10.var("_hero_y") == 172,
      "hero_y=%d estado=%d" % (sim10.var("_hero_y"),
      sim10.var("_hero_state")))
check("nao travou (halted=False)", not sim10.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
