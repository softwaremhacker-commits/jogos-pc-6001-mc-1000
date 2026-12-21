#!/usr/bin/env python3
"""Smoke test do binario do DOOR DOOR num emulador Z80 generico.

Nao usa a BIOS do MC-1000: carrega o binario em 0x0100, entra em
0x0200 (modo gaming/TLOAD do z88dk), simula as portas do
AY-3-8910 e a porta 0x80, dispara o interrupt de 368 Hz e confere
a VRAM (0x8000, CG6 128x192). Variaveis do jogo sao lidas da
memoria pelos enderecos do .map do build (-m). A pilha fica em
0x7FFF: o jogo exige ROM B + PL48 (48 KB), o BSS passa de
0x3FFF mas fica abaixo da janela de VRAM (0x8000).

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
  1. titulo -> M comeca (teclado): 3 vidas, P corre, Q pula,
     escada sobe ao andar de cima.
  2. porta: abre passando pelo lado da macaneta, alienigena
     entra no sentido contrario, heroi fecha e prende (pontos,
     porta selada, fase vencida e proxima fase).
  3. doce pontua e da vida extra ao cruzar 10.000.
  4. alienigena encostando mata e a fase recomeca.
  5. bomba mata.
  6. game over com 1 vida e recomeco pelo M.
  7. fogo do joystick comeca (modo joystick): direita corre,
     cima pula, baixo desce a escada.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "door-door"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/door-screen.ppm"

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
             "_deaths_count", "_stages_cleared", "_trapped_count",
             "_aliens_total", "_doors_opened", "_doors_sealed",
             "_candy_found", "_invuln", "_lad_x", "_door_x",
             "_door_floor", "_door_handle", "_door_state",
             "_door_prog", "_door_inside", "_alien_x", "_alien_y",
             "_alien_state", "_hazard_kind", "_hazard_floor",
             "_hazard_x", "_candy_on", "_candy_x", "_candy_feet",
             "_candy_kind", "_control_joystick_mode", "_ticks"):
    if name not in symbols:
        print("SMOKE TEST: FALHOU (sem simbolo", name,
              "no .map; rode ./build.sh)")
        sys.exit(1)

FLOOR_FEET = [186, 152, 118, 84, 50]


class Sim:
    def __init__(self):
        self.m = z80.Z80Machine()
        self.m.set_memory_block(0x0100, open(BIN, "rb").read())
        self.m.set_memory_block(0x0038, bytes([0xC3, 0x3B, 0x00, 0xED, 0x4D]))
        self.m.pc = 0x0200
        self.m.sp = 0x7FFF          # PL48: RAM acima dos 16 KB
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
    """values: {nome: valor} ou {(nome, indice): valor}"""
    def sample(s):
        for key, value in values.items():
            if isinstance(key, tuple):
                s.poke(key[0], value, key[1])
            else:
                s.poke(key, value)
    sim.run(sec, sample=sample)


def start_keyboard():
    sim = Sim()
    sim.run(4)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim


# ---------- cenario 1: titulo, M comeca, correr/pular/escada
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
check("binario exige PL48 (passa de 16 KB, BSS acima de 0x3FFF)",
      len(open(BIN, "rb").read()) > 16384
      and symbols.get("__BSS_END_head", 0x5872) > 0x3FFF
      and symbols.get("__BSS_END_head", 0x5872) < 0x8000,
      "%d bytes, BSS ate %s" % (len(open(BIN, "rb").read()),
      hex(symbols.get("__BSS_END_head", 0))))
check("tela de titulo desenhada (parede azul + portas vermelhas)",
      sim.colors()[2] > 8000 and sim.colors()[3] > 400
      and sim.colors()[1] > 800,
      str(sim.colors()))
save_images(sim, "/tmp/door-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: 0 pts, 3 vidas, fase 1",
      sim.var("_control_joystick_mode") == 0
      and sim.varu("_score") == 0 and sim.var("_lives") == 3
      and sim.var("_stage_no") == 1 and sim.var("_aliens_total") >= 2,
      "pontos=%d vidas=%d bichos=%d" % (sim.varu("_score"),
      sim.var("_lives"), sim.var("_aliens_total")))
check("fase CG6 desenhada (4 cores presentes)",
      sim.colors()[0] > 300 and sim.colors()[1] > 800
      and sim.colors()[2] > 6000 and sim.colors()[3] > 400,
      str(sim.colors()))
sim.poke("_invuln", 600)
x0 = sim.var("_hero_x")
sim.hold(0, 0x04, 0.8)                  # P direita
check("P corre para a direita", sim.var("_hero_x") >= x0 + 8,
      "hero_x %d -> %d" % (x0, sim.var("_hero_x")))
sim.run(0.3)
y_ground = sim.var("_hero_y")
jumps0 = sim.var("_jumps_count")
min_y = [y_ground]
sim.pressed[1] = 0x04                   # Q pula (fora da escada)
sim.run(0.5, sample=lambda s: min_y.__setitem__(
    0, min(min_y[0], s.var("_hero_y"))))
sim.pressed[1] = 0
sim.run(0.8)
check("Q pula sem cancelar (sobe e volta ao chao)",
      sim.var("_jumps_count") > jumps0 and min_y[0] <= y_ground - 12
      and sim.var("_hero_y") == y_ground,
      "hero_y %d -> min %d -> %d" % (y_ground, min_y[0],
      sim.var("_hero_y")))
lad0 = sim.var("_lad_x", 0)
poke_hold(sim, {"_hero_x": lad0 - 1, "_hero_y": 172,
                "_invuln": 600}, 0.2)
sim.hold(1, 0x04, 1.2)                  # Q sobre a escada: sobe
sim.run(0.3)
check("escada sobe ao andar de cima",
      sim.var("_hero_y") == 138,
      "hero_y=%d estado=%d escada=%d" % (sim.var("_hero_y"),
      sim.var("_hero_state"), lad0))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: fase 9 (3 portas), uma aberta com bicho dentro
poke_hold(sim, {"_stage_no": 9}, 0.2)
sim.run(0.5)
sim.poke("_door_state", 1, 0)
sim.poke("_door_prog", 7, 0)
sim.poke("_door_inside", 1, 0)
sim.poke("_invuln", 0)
best = (0, None)
for _ in range(20):
    sim.run(0.02)
    yellow = sim.colors()[1]
    if yellow > best[0]:
        best = (yellow, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: abrir, atrair, fechar e prender
sim2 = start_keyboard()
poke_hold(sim2, {"_stage_no": 9}, 0.3)   # fase 9: porta central
sim2.run(0.5)
door_floor = sim2.var("_door_floor", 0)
door_x = sim2.var("_door_x", 0)
handle = sim2.var("_door_handle", 0)
feet = FLOOR_FEET[door_floor]
center = door_x + 6
# macaneta esquerda (-1) abre andando p/ direita; direita (+1)
# abre p/ esquerda; dos dois lados (0) abrimos p/ direita
open_dir = 1 if handle <= 0 else -1
entry_dir = -open_dir
# so 1 bicho conta p/ vencer a fase; os outros somem
poke_hold(sim2, {("_alien_state", 1): 2, ("_alien_state", 2): 2,
                 "_aliens_total": 1, "_invuln": 900,
                 "_hero_x": center - open_dir * 22 - 5,
                 "_hero_y": feet - 14}, 0.25)
if open_dir > 0:
    sim2.hold(0, 0x04, 0.7)             # P: cruza p/ direita
else:
    sim2.hold(7, 0x02, 0.7)             # O: cruza p/ esquerda
sim2.run(0.6)
check("passar pelo lado da macaneta abre a porta",
      sim2.var("_doors_opened") >= 1
      and sim2.var("_door_state", 0) == 2
      and sim2.var("_door_prog", 0) == 8,
      "abertas=%d estado=%d prog=%d macaneta=%d" % (
          sim2.var("_doors_opened"), sim2.var("_door_state", 0),
          sim2.var("_door_prog", 0), handle))
# bicho do lado de entrada, heroi do outro lado: ele persegue
# o heroi e entra na porta no sentido de entrada
poke_hold(sim2, {("_alien_state", 0): 0,
                 ("_alien_x", 0): center - entry_dir * 34 - 6,
                 ("_alien_y", 0): feet - 12,
                 "_hero_x": center + entry_dir * 30 - 5,
                 "_hero_y": feet - 14,
                 "_invuln": 900}, 0.25)
sim2.run(2.5)
check("alienigena entra na porta aberta perseguindo o heroi",
      sim2.var("_alien_state", 0) == 1
      and sim2.var("_door_inside", 0) == 1,
      "estado_bicho=%d dentro=%d" % (sim2.var("_alien_state", 0),
      sim2.var("_door_inside", 0)))
# heroi volta cruzando no sentido de fechar (contrario ao de abrir)
poke_hold(sim2, {"_hero_x": center - entry_dir * 22 - 5,
                 "_hero_y": feet - 14, "_invuln": 900}, 0.25)
if entry_dir > 0:
    sim2.hold(0, 0x04, 0.7)             # P fecha
else:
    sim2.hold(7, 0x02, 0.7)             # O fecha
sim2.run(3.0)
check("fechar com o bicho dentro prende, pontua e vence a fase",
      sim2.var("_doors_sealed") >= 1 and sim2.varu("_score") >= 100
      and sim2.var("_stages_cleared") == 1
      and sim2.var("_stage_no") == 10,
      "seladas=%d pontos=%d fases=%d fase_atual=%d" % (
          sim2.var("_doors_sealed"), sim2.varu("_score"),
          sim2.var("_stages_cleared"), sim2.var("_stage_no")))

# ---------- cenario 3: doce pontua e da vida extra
sim3 = start_keyboard()
sim3.poke("_score", 9950)
sim3.poke("_candy_x", sim3.var("_hero_x"))
sim3.poke("_candy_feet", 186)
sim3.poke("_candy_kind", 0)
sim3.poke("_invuln", 600)
sim3.poke("_candy_on", 1)
sim3.run(0.5)
check("doce pontua (+100) e cruzar 10.000 da vida extra",
      sim3.var("_candy_found") == 1 and sim3.varu("_score") >= 10050
      and sim3.var("_lives") == 4,
      "doces=%d pontos=%d vidas=%d" % (sim3.var("_candy_found"),
      sim3.varu("_score"), sim3.var("_lives")))

# ---------- cenario 4: alienigena encostando mata
sim4 = start_keyboard()
poke_hold(sim4, {("_alien_x", 0): sim4.var("_hero_x"),
                 ("_alien_y", 0): 174, "_invuln": 0}, 0.3)
sim4.run(2.5)
check("alienigena encostando mata e a fase recomeca",
      sim4.var("_lives") == 2 and sim4.var("_deaths_count") == 1
      and sim4.var("_stage_no") == 1
      and sim4.var("_trapped_count") == 0,
      "vidas=%d mortes=%d fase=%d" % (sim4.var("_lives"),
      sim4.var("_deaths_count"), sim4.var("_stage_no")))

# ---------- cenario 5: bomba mata
sim5 = start_keyboard()
poke_hold(sim5, {("_hazard_kind", 0): 1, ("_hazard_floor", 0): 0,
                 ("_hazard_x", 0): sim5.var("_hero_x"),
                 "_invuln": 0}, 0.3)
sim5.run(2.5)
check("bomba mata e perde vida",
      sim5.var("_lives") == 2 and sim5.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim5.var("_lives"),
      sim5.var("_deaths_count")))

# ---------- cenario 6: game over e recomeco
sim6 = start_keyboard()
sim6.poke("_lives", 1)
poke_hold(sim6, {("_alien_x", 0): sim6.var("_hero_x"),
                 ("_alien_y", 0): 174, "_invuln": 0}, 0.3)
sim6.run(3)
check("perder a ultima vida encerra o jogo",
      sim6.var("_lives") == 0 and sim6.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim6.var("_lives"),
      sim6.var("_deaths_count")))
sim6.press(5, 0x02)                     # M: volta ao titulo
sim6.run(0.5)
sim6.press(5, 0x02)                     # M: recomeca
sim6.run(1)
check("fogo apos o fim recomeca com 3 vidas",
      sim6.var("_lives") == 3 and sim6.varu("_score") == 0,
      "vidas=%d pontos=%d" % (sim6.var("_lives"),
      sim6.varu("_score")))

# ---------- cenario 7: fogo do joystick comeca (modo joystick)
sim7 = Sim()
sim7.run(4)
sim7.press(1, 0x20)                     # fogo / tecla 9
sim7.run(0.5)
check("fogo comeca no modo joystick",
      sim7.var("_control_joystick_mode") == 1
      and sim7.var("_lives") == 3)
sim7.poke("_invuln", 600)
x0 = sim7.var("_hero_x")
sim7.hold(1, 0x10, 0.8)                 # joystick direita
check("joystick direita corre", sim7.var("_hero_x") >= x0 + 8,
      "hero_x %d -> %d" % (x0, sim7.var("_hero_x")))
sim7.run(0.3)
jumps0 = sim7.var("_jumps_count")
sim7.press(1, 0x02, 0.2)                # joystick cima pula
sim7.run(0.8)
check("joystick cima pula fora da escada",
      sim7.var("_jumps_count") > jumps0,
      "pulos=%d" % sim7.var("_jumps_count"))
lad0 = sim7.var("_lad_x", 0)
poke_hold(sim7, {"_hero_x": lad0 - 1, "_hero_y": 138,
                 "_invuln": 600}, 0.2)
sim7.hold(1, 0x04, 1.2)                 # joystick baixo (bit Q)
sim7.run(0.3)
check("joystick baixo desce a escada no modo joystick",
      sim7.var("_hero_y") == 172,
      "hero_y=%d estado=%d" % (sim7.var("_hero_y"),
      sim7.var("_hero_state")))
check("nao travou (halted=False)", not sim7.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
