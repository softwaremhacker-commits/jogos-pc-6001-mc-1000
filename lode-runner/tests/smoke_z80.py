#!/usr/bin/env python3
"""Smoke test do binario do LODE RUNNER num emulador Z80 generico.

Nao usa a BIOS do MC-1000: carrega o binario em 0x0100, entra em
0x0200 (modo gaming/TLOAD do z88dk), simula as portas do
AY-3-8910 e a porta 0x80, dispara o interrupt de 368 Hz e confere
a VRAM (0x8000, CG6 128x192). Variaveis do jogo sao lidas da
memoria pelos enderecos do .map do build (-m). A pilha comeca em
0xBFFF, como o crt0 faz ao detectar os 48 KB da PL48.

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

Cenarios, cada um numa maquina fresca (guardas desligados por
poke onde o cenario nao e sobre eles):
  1. titulo -> M comeca (teclado): 5 vidas, fase 1, P corre e
     pega o ouro do chao, escada sobe e desce.
  2. cavar buraco, cair nele e sair na diagonal.
  3. guarda cai no buraco, fica preso e pontua; buraco fecha
     com ele dentro e ele morre (+150).
  4. corda da fase 2: agarra caindo, atravessa e larga com A.
  5. ouro zerado revela a escada de saida; subir ate o topo
     vence a fase 1 e vai para a 2 com vida extra.
  6. guarda encosta e mata; renasce na mesma fase.
  7. game over com 1 vida e recomeco pelo M.
  8. fogo do joystick comeca (modo joystick): direita corre,
     fogo cava, cima sobe a escada.
"""
import glob
import os
import re
import sys
for _p in glob.glob(os.path.expanduser(
        "~/.local/lib/python*/site-packages")):
    if _p not in sys.path:
        sys.path.append(_p)
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "lode-runner"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/lode-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_hero_x", "_hero_y", "_hero_state", "_level_no",
             "_score", "_lives", "_gold_left", "_gold_total",
             "_exit_revealed", "_digs_count", "_deaths_count",
             "_levels_cleared", "_guards_trapped_count",
             "_guards_dead_count", "_guard_x", "_guard_y",
             "_guard_state", "_holes_open", "_hole_timer",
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
        self.m.sp = 0xBFFF          # PL48: pilha no topo dos 48 KB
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
        addr = symbols[name] + 2 * idx
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def varu(self, name):
        addr = symbols[name]
        return self.m.memory[addr] | (self.m.memory[addr + 1] << 8)

    def poke(self, name, value, idx=0):
        addr = symbols[name] + 2 * idx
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


def disable_guards(sim, keep=()):
    for i in range(4):
        if i not in keep:
            sim.poke("_guard_state", 4, i)


def start_keyboard():
    sim = Sim()
    sim.run(4)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(1.5)                        # setup da fase + 1os quadros
    return sim


# ---------- cenario 1: titulo, M comeca, correr/ouro/escada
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
check("tela de titulo desenhada (fundo azul + tijolo vermelho)",
      sim.colors()[2] > 6000 and sim.colors()[3] > 1500
      and sim.colors()[1] > 500,
      str(sim.colors()))
best_t = (0, None)
for _ in range(30):
    sim.run(0.02)
    yellow = sim.colors()[1]
    if yellow > best_t[0]:
        best_t = (yellow, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class SnapT:
    def pixel(self, x, y):
        b = best_t[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(SnapT(), "/tmp/lode-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(1.5)
check("M comeca no modo teclado: fase 1, 5 vidas, 4 ouros",
      sim.var("_control_joystick_mode") == 0
      and sim.varu("_score") == 0 and sim.var("_lives") == 5
      and sim.var("_level_no") == 1
      and sim.var("_gold_left") == 4
      and sim.var("_gold_total") == 4,
      "pontos=%d vidas=%d ouro=%d" % (sim.varu("_score"),
      sim.var("_lives"), sim.var("_gold_left")))
check("mina CG6 desenhada (4 cores presentes)",
      sim.colors()[0] > 200 and sim.colors()[1] > 800
      and sim.colors()[2] > 4000 and sim.colors()[3] > 1500,
      str(sim.colors()))
disable_guards(sim)
x0 = sim.var("_hero_x")
sim.hold(0, 0x04, 0.8)                  # P direita, pega o ouro
check("P corre para a direita e pega o ouro (+100)",
      sim.var("_hero_x") >= x0 + 16
      and sim.var("_gold_left") == 3
      and sim.varu("_score") >= 100,
      "hero_x %d -> %d ouro=%d pontos=%d" % (x0,
      sim.var("_hero_x"), sim.var("_gold_left"),
      sim.varu("_score")))
poke_hold(sim, {"_hero_x": 72, "_hero_y": 161}, 0.2)   # pe da escada
min_y = [161]
sim.pressed[1] = 0x04                   # Q sobre a escada: sobe
sim.run(0.9, sample=lambda s: min_y.__setitem__(
    0, min(min_y[0], s.var("_hero_y"))))
sim.pressed[1] = 0
sim.run(0.3)
check("Q sobe a escada do chao ao piso do meio",
      min_y[0] <= 125,
      "hero_y min=%d atual=%d" % (min_y[0], sim.var("_hero_y")))
sim.hold(1, 0x01, 1.2)                  # A desce a escada
sim.run(0.3)
check("A desce a escada de volta ao chao",
      sim.var("_hero_y") == 161,
      "hero_y=%d estado=%d" % (sim.var("_hero_y"),
      sim.var("_hero_state")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: fase 1 com heroi no piso do meio e guardas vivos
sim_p = start_keyboard()
poke_hold(sim_p, {"_hero_x": 56, "_hero_y": 89}, 0.15)
best = (0, None)
for _ in range(40):
    sim_p.run(0.01)
    # quadro com entidades desenhadas: verde+vermelho na faixa do jogo
    score_px = 0
    for yy in range(60, 170):
        for xx in range(128):
            if sim_p.pixel(xx, yy) in (0, 3):
                score_px += 1
    if score_px > best[0]:
        best = (score_px, bytes(sim_p.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: cavar, cair no buraco e sair
sim2 = start_keyboard()
disable_guards(sim2)
poke_hold(sim2, {"_hero_x": 32, "_hero_y": 125}, 0.2)  # piso do meio
sim2.press(5, 0x02, 0.15)               # M cava a direita-abaixo
sim2.run(0.3)
check("M cava o tijolo diagonal-abaixo",
      sim2.var("_digs_count") == 1 and sim2.var("_holes_open") == 1,
      "cavadas=%d buracos=%d" % (sim2.var("_digs_count"),
      sim2.var("_holes_open")))
max_y = [125]
sim2.pressed[0] = 0x04                  # P: anda e cai no buraco
sim2.run(0.7, sample=lambda s: max_y.__setitem__(
    0, max(max_y[0], s.var("_hero_y"))))
sim2.pressed[0] = 0
check("heroi cai dentro do proprio buraco",
      max_y[0] == 137,
      "hero_y max=%d pos=(%d,%d)" % (max_y[0],
      sim2.var("_hero_x"), sim2.var("_hero_y")))
sim2.hold(0, 0x04, 0.7)                 # P: sai na diagonal
sim2.run(0.3)
check("heroi sai do buraco na diagonal antes de fechar",
      sim2.var("_hero_y") == 125 and sim2.var("_lives") == 5,
      "pos=(%d,%d) vidas=%d" % (sim2.var("_hero_x"),
      sim2.var("_hero_y"), sim2.var("_lives")))

# ---------- cenario 3: guarda preso no buraco e morto ao fechar
sim3 = start_keyboard()
disable_guards(sim3, keep=(0,))
poke_hold(sim3, {"_hero_x": 32, "_hero_y": 125}, 0.2)
sim3.press(5, 0x02, 0.15)               # cava em (5,10)
sim3.run(0.3)
sim3.poke("_guard_x", 40, 0)            # guarda sobre o buraco
sim3.poke("_guard_y", 125, 0)
sim3.poke("_guard_state", 0, 0)
sim3.hold(7, 0x02, 0.5)                 # O: heroi se afasta
sim3.run(0.8)
check("guarda cai no buraco, fica preso e pontua (+50)",
      sim3.var("_guards_trapped_count") >= 1
      and sim3.var("_guard_state", 0) == 1
      and sim3.varu("_score") >= 50,
      "presos=%d estado=%d pontos=%d" % (
      sim3.var("_guards_trapped_count"),
      sim3.var("_guard_state", 0), sim3.varu("_score")))
score_before = sim3.varu("_score")
for i in range(10):
    if sim3.var("_hole_timer", i) > 0:
        sim3.poke("_hole_timer", 4, i)
sim3.run(0.8)
check("buraco fecha com o guarda dentro: morre (+150)",
      sim3.var("_guards_dead_count") == 1
      and sim3.var("_guard_state", 0) == 3
      and sim3.varu("_score") >= score_before + 150,
      "mortos=%d estado=%d pontos %d -> %d" % (
      sim3.var("_guards_dead_count"),
      sim3.var("_guard_state", 0), score_before,
      sim3.varu("_score")))

# ---------- cenario 4: corda da fase 2
sim4 = start_keyboard()
sim4.poke("_level_no", 2)
sim4.run(1.2)
disable_guards(sim4)
poke_hold(sim4, {"_hero_x": 72, "_hero_y": 89}, 0.15)  # sobre a corda
sim4.run(0.6)
check("heroi cai e agarra a corda da fase 2",
      sim4.var("_hero_state") == 2 and sim4.var("_hero_y") == 101,
      "estado=%d hero_y=%d" % (sim4.var("_hero_state"),
      sim4.var("_hero_y")))
x0 = sim4.var("_hero_x")
sim4.hold(0, 0x04, 0.6)                 # P atravessa pendurado
check("P atravessa a corda pendurado",
      sim4.var("_hero_x") >= x0 + 12
      and sim4.var("_hero_y") == 101,
      "hero_x %d -> %d hero_y=%d" % (x0, sim4.var("_hero_x"),
      sim4.var("_hero_y")))
sim4.hold(1, 0x01, 0.3)                 # A larga a corda
sim4.run(0.8)
check("A larga a corda e cai no piso de baixo",
      sim4.var("_hero_y") == 125 and sim4.var("_lives") == 5,
      "hero_y=%d vidas=%d" % (sim4.var("_hero_y"),
      sim4.var("_lives")))

# ---------- cenario 5: saida revelada e avanco de fase
sim5 = start_keyboard()
disable_guards(sim5)
poke_hold(sim5, {"_gold_left": 0, "_hero_x": 112,
                 "_hero_y": 53}, 0.25)  # base da saida, fase 1
sim5.run(0.3)
check("sem ouro restante a escada de saida aparece",
      sim5.var("_exit_revealed") == 1,
      "revelada=%d" % sim5.var("_exit_revealed"))
sim5.hold(1, 0x04, 1.0)                 # Q sobe ate o topo
sim5.run(2.5)
check("subir a saida vence a fase 1 e vai para a 2 (+500, vida extra)",
      sim5.var("_level_no") == 2
      and sim5.var("_levels_cleared") == 1
      and sim5.varu("_score") >= 500
      and sim5.var("_lives") == 6,
      "fase=%d vencidas=%d pontos=%d vidas=%d" % (
      sim5.var("_level_no"), sim5.var("_levels_cleared"),
      sim5.varu("_score"), sim5.var("_lives")))

# ---------- cenario 6: guarda mata
sim6 = start_keyboard()
disable_guards(sim6, keep=(0,))
poke_hold(sim6, {"_guard_x": 16}, 0.1)
sim6.poke("_guard_x", sim6.var("_hero_x"), 0)
sim6.poke("_guard_y", sim6.var("_hero_y"), 0)
sim6.poke("_guard_state", 0, 0)
sim6.run(2.5)
check("guarda encosta, mata e renasce na mesma fase",
      sim6.var("_lives") == 4 and sim6.var("_deaths_count") == 1
      and sim6.var("_level_no") == 1
      and sim6.var("_hero_y") == 161,
      "vidas=%d mortes=%d fase=%d pos=(%d,%d)" % (
      sim6.var("_lives"), sim6.var("_deaths_count"),
      sim6.var("_level_no"), sim6.var("_hero_x"),
      sim6.var("_hero_y")))

# ---------- cenario 7: game over e recomeco
sim7 = start_keyboard()
disable_guards(sim7, keep=(0,))
sim7.poke("_lives", 1)
sim7.poke("_guard_x", sim7.var("_hero_x"), 0)
sim7.poke("_guard_y", sim7.var("_hero_y"), 0)
sim7.poke("_guard_state", 0, 0)
sim7.run(3)
check("perder a ultima vida encerra o jogo",
      sim7.var("_lives") == 0 and sim7.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim7.var("_lives"),
      sim7.var("_deaths_count")))
sim7.press(5, 0x02)                     # M: volta ao titulo
sim7.run(0.5)
sim7.press(5, 0x02)                     # M: recomeca
sim7.run(1)
check("M apos o fim recomeca com 5 vidas na fase 1",
      sim7.var("_lives") == 5 and sim7.varu("_score") == 0
      and sim7.var("_level_no") == 1,
      "vidas=%d pontos=%d fase=%d" % (sim7.var("_lives"),
      sim7.varu("_score"), sim7.var("_level_no")))

# ---------- cenario 8: fogo do joystick comeca (modo joystick)
sim8 = Sim()
sim8.run(4)
sim8.press(1, 0x20)                     # fogo / tecla 9
sim8.run(1.5)
check("fogo comeca no modo joystick",
      sim8.var("_control_joystick_mode") == 1
      and sim8.var("_lives") == 5)
disable_guards(sim8)
x0 = sim8.var("_hero_x")
sim8.hold(1, 0x10, 0.8)                 # joystick direita
check("joystick direita corre", sim8.var("_hero_x") >= x0 + 12,
      "hero_x %d -> %d" % (x0, sim8.var("_hero_x")))
poke_hold(sim8, {"_hero_x": 32, "_hero_y": 125}, 0.2)
sim8.press(1, 0x20, 0.15)               # fogo cava
sim8.run(0.3)
check("fogo do joystick cava o tijolo",
      sim8.var("_digs_count") == 1 and sim8.var("_holes_open") == 1,
      "cavadas=%d buracos=%d" % (sim8.var("_digs_count"),
      sim8.var("_holes_open")))
poke_hold(sim8, {"_hero_x": 72, "_hero_y": 161}, 0.2)
min_y = [161]
sim8.pressed[1] = 0x02                  # joystick cima: escada
sim8.run(0.9, sample=lambda s: min_y.__setitem__(
    0, min(min_y[0], s.var("_hero_y"))))
sim8.pressed[1] = 0
check("joystick cima sobe a escada no modo joystick",
      min_y[0] <= 125, "hero_y min=%d" % min_y[0])
check("nao travou (halted=False)", not sim8.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
