#!/usr/bin/env python3
"""Smoke test do binario do AERIAL num emulador Z80 generico.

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

Cenarios: titulo, M comeca, voo/inclinacao/tiro, solo sem colisao, abate de aviao e de alvo, missil, vida extra, dirigivel-chefe, dois chefes no nivel 3, morte/game over, fogo joystick.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "aerial"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/aerial-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_hero_x", "_hero_y", "_tilt", "_score", "_lives",
             "_level_no", "_dist", "_boss_on", "_boss_hp", "_boss_x",
             "_boss_y", "_kills", "_shots_fired", "_deaths_count",
             "_powerups_got", "_levels_cleared", "_invuln",
             "_enemy_on", "_enemy_x", "_enemy_y", "_tgt_on",
             "_tgt_x", "_tgt_y", "_tgt_kind", "_tgt_hp",
             "_mis_on", "_mis_x", "_mis_y", "_pow_on", "_pow_x",
             "_pow_y", "_enemy_speed", "_control_joystick_mode",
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
        self.m.sp = 0x7FFF  # PL48: pilha acima do BSS, abaixo da VRAM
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


def start_keyboard():
    sim = Sim()
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(3)                          # cartao do nivel + entrada
    return sim


# ---------- cenario 1: titulo, M comeca, voo, inclinacao, tiro
sim = Sim()
sim.run(2)
check("video CG6 (porta 0x80=0x98, CSS=0)", sim.video_mode == 0x98,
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
check("titulo desenhado (ceu azul, solo verde, montanha vermelha)",
      sim.colors()[2] > 5000 and sim.colors()[0] > 800
      and sim.colors()[3] > 800 and sim.colors()[1] > 500,
      str(sim.colors()))
save_images(sim, "/tmp/aerial-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(3)
check("M comeca no modo teclado: nivel 1, 3 vidas, 0 pts",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_level_no") == 1 and sim.var("_lives") == 3
      and sim.varu("_score") == 0,
      "nivel=%d vidas=%d" % (sim.var("_level_no"), sim.var("_lives")))
check("paisagem CG6 desenhada (4 cores)",
      sim.colors()[0] > 800 and sim.colors()[1] > 300
      and sim.colors()[2] > 4000 and sim.colors()[3] > 800,
      str(sim.colors()))
x0 = sim.var("_hero_x")
sim.hold(0, 0x04, 0.6)                  # P direita
check("P voa para a direita", sim.var("_hero_x") >= x0 + 8,
      "hero_x %d -> %d" % (x0, sim.var("_hero_x")))
y0 = sim.var("_hero_y")
tilts = []
sim.pressed[1] = 0x04                   # Q sobe e inclina
sim.run(0.6, sample=lambda s: tilts.append(s.var("_tilt")))
sim.pressed[1] = 0
check("Q sobe inclinando para cima (tiro mirado p/ cima)",
      sim.var("_hero_y") < y0 - 8 and -1 in tilts,
      "hero_y %d -> %d inclinacoes=%s" % (y0, sim.var("_hero_y"),
      sorted(set(tilts))))
tilts = []
sim.pressed[1] = 0x01                   # A desce e inclina
sim.run(0.6, sample=lambda s: tilts.append(s.var("_tilt")))
sim.pressed[1] = 0
check("A desce inclinando para baixo", 1 in tilts,
      "inclinacoes=%s" % sorted(set(tilts)))
shots0 = sim.var("_shots_fired")
sim.hold(5, 0x02, 0.8)                  # M atira
check("M atira para a frente", sim.var("_shots_fired") > shots0,
      "tiros=%d" % sim.var("_shots_fired"))
poke_hold(sim, {"_hero_y": 175, "_invuln": 500}, 0.4)
sim.run(0.4)
check("raspar o solo nao mata (sem colisao com o terreno)",
      sim.var("_lives") == 3 and sim.var("_hero_y") <= 165,
      "vidas=%d hero_y=%d" % (sim.var("_lives"), sim.var("_hero_y")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: aviao, inimigo, alvo de solo e dirigivel ao fundo
poke_hold(sim, {"_hero_x": 22, "_hero_y": 66, "_invuln": 500,
                "_enemy_on": 1, "_enemy_x": 84, "_enemy_y": 52,
                "_tgt_on": 1, "_tgt_x": 92, "_tgt_y": 158,
                "_tgt_kind": 1}, 0.3)
best = (0, None)
for _ in range(24):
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

# ---------- cenario 2: abater aviao inimigo a tiro
sim2 = start_keyboard()
poke_hold(sim2, {"_hero_x": 20, "_hero_y": 70, "_invuln": 500}, 0.2)
sim2.pressed[5] = 0x02                  # M atirando
sim2.run(1.5, sample=lambda s: (s.poke("_enemy_on", 1),
                                s.poke("_enemy_x", 58),
                                s.poke("_enemy_y", 70),
                                s.poke("_invuln", 500)))
sim2.pressed[5] = 0
check("tiro derruba aviao inimigo (+100)",
      sim2.var("_kills") >= 1 and sim2.varu("_score") >= 100,
      "abates=%d pontos=%d" % (sim2.var("_kills"),
      sim2.varu("_score")))

# ---------- cenario 3: destruir alvo de solo (silo, tiro inclinado)
sim3 = start_keyboard()
poke_hold(sim3, {"_hero_x": 20, "_hero_y": 130, "_invuln": 500}, 0.2)
sim3.pressed[1] = 0x01                  # A: inclina p/ baixo
sim3.pressed[5] = 0x02                  # M: atira p/ baixo-direita
sim3.run(1.5, sample=lambda s: (s.poke("_tgt_on", 1),
                                s.poke("_tgt_x", 84),
                                s.poke("_tgt_y", 150),
                                s.poke("_tgt_kind", 1),
                                s.poke("_tgt_hp", 1),
                                s.poke("_hero_y", 130),
                                s.poke("_invuln", 500)))
sim3.pressed[1] = 0
sim3.pressed[5] = 0
check("tiro inclinado destroi silo no solo (+200)",
      sim3.var("_kills") >= 1 and sim3.varu("_score") >= 200,
      "abates=%d pontos=%d" % (sim3.var("_kills"),
      sim3.varu("_score")))

# ---------- cenario 4: missil teleguiado mata
sim4 = start_keyboard()
poke_hold(sim4, {"_mis_on": 1, "_mis_x": 26, "_mis_y": 68,
                 "_hero_x": 20, "_hero_y": 70, "_invuln": 0}, 0.3)
sim4.run(3)
check("missil atinge o biplano e perde vida",
      sim4.var("_lives") == 2 and sim4.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim4.var("_lives"),
      sim4.var("_deaths_count")))

# ---------- cenario 5: estrela de vida extra
sim5 = start_keyboard()
poke_hold(sim5, {"_pow_on": 1, "_pow_x": 24, "_pow_y": 72,
                 "_hero_x": 20, "_hero_y": 70, "_invuln": 500}, 0.4)
sim5.run(0.4)
check("estrela recolhida da vida extra",
      sim5.var("_powerups_got") >= 1 and sim5.var("_lives") >= 4,
      "estrelas=%d vidas=%d" % (sim5.var("_powerups_got"),
      sim5.var("_lives")))

# ---------- cenario 6: fim do nivel traz o dirigivel; derrubar sobe
sim6 = start_keyboard()
poke_hold(sim6, {"_dist": 899, "_invuln": 500}, 0.3)
sim6.run(1.5)
check("fim do nivel traz o dirigivel-chefe",
      sim6.var("_boss_on") == 1 and sim6.var("_boss_hp") > 0,
      "chefe=%d hp=%d" % (sim6.var("_boss_on"), sim6.var("_boss_hp")))
poke_hold(sim6, {"_boss_hp": 1, "_hero_x": 20, "_hero_y": 56,
                 "_invuln": 500}, 0.2)
sim6.pressed[5] = 0x02
sim6.run(2.5, sample=lambda s: (s.poke("_hero_y", 56),
                                s.poke("_invuln", 500)))
sim6.pressed[5] = 0
sim6.run(2.5)                           # cartao do nivel 2
check("derrubar o dirigivel vence o nivel (+1000) e sobe o nivel",
      sim6.var("_levels_cleared") == 1 and sim6.var("_level_no") == 2
      and sim6.varu("_score") >= 1000,
      "niveis=%d nivel=%d pontos=%d" % (sim6.var("_levels_cleared"),
      sim6.var("_level_no"), sim6.varu("_score")))

# ---------- cenario 7: nivel 3 tem dois dirigiveis
sim7 = start_keyboard()
sim7.poke("_level_no", 3)
poke_hold(sim7, {"_dist": 899, "_invuln": 500}, 0.3)
sim7.run(1.5)
hp2 = sim7.m.memory[symbols["_boss_hp"] + 2] | \
    (sim7.m.memory[symbols["_boss_hp"] + 3] << 8)
check("nivel 3: dois dirigiveis ao mesmo tempo",
      sim7.var("_boss_on") == 1 and sim7.var("_boss_hp") > 0
      and hp2 > 0,
      "hp1=%d hp2=%d" % (sim7.var("_boss_hp"), hp2))

# ---------- cenario 8: game over e recomeco
sim8 = start_keyboard()
sim8.poke("_lives", 1)
poke_hold(sim8, {"_mis_on": 1, "_mis_x": 26, "_mis_y": 68,
                 "_hero_x": 20, "_hero_y": 70, "_invuln": 0}, 0.3)
sim8.run(3.5)
check("perder a ultima vida encerra o jogo",
      sim8.var("_lives") == 0 and sim8.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim8.var("_lives"),
      sim8.var("_deaths_count")))
sim8.run(1)
sim8.press(5, 0x02)                     # M: volta ao titulo
sim8.run(1.5)
sim8.press(5, 0x02)                     # M: recomeca
sim8.run(3.5)
check("fogo apos o fim recomeca com 3 vidas no nivel 1",
      sim8.var("_lives") == 3 and sim8.var("_level_no") == 1
      and sim8.varu("_score") == 0,
      "vidas=%d nivel=%d" % (sim8.var("_lives"),
      sim8.var("_level_no")))

# ---------- cenario 9: fogo do joystick comeca (modo joystick)
sim9 = Sim()
sim9.run(2)
sim9.press(1, 0x20)                     # fogo / tecla 9
sim9.run(3)
check("fogo comeca no modo joystick",
      sim9.var("_control_joystick_mode") == 1
      and sim9.var("_lives") == 3)
x0 = sim9.var("_hero_x")
sim9.hold(1, 0x10, 0.6)                 # joystick direita
check("joystick direita voa", sim9.var("_hero_x") >= x0 + 8,
      "hero_x %d -> %d" % (x0, sim9.var("_hero_x")))
y0 = sim9.var("_hero_y")
sim9.hold(1, 0x02, 0.6)                 # joystick cima
check("joystick cima sobe", sim9.var("_hero_y") < y0 - 8,
      "hero_y %d -> %d" % (y0, sim9.var("_hero_y")))
y0 = sim9.var("_hero_y")
sim9.hold(1, 0x04, 0.6)                 # joystick baixo (bit Q)
check("joystick baixo desce no modo joystick",
      sim9.var("_hero_y") > y0 + 8,
      "hero_y %d -> %d" % (y0, sim9.var("_hero_y")))
shots0 = sim9.var("_shots_fired")
sim9.hold(1, 0x20, 0.8)                 # fogo atira
check("fogo do joystick atira", sim9.var("_shots_fired") > shots0,
      "tiros=%d" % sim9.var("_shots_fired"))
check("nao travou (halted=False)", not sim9.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
