#!/usr/bin/env python3
"""Smoke test do TOM AND JERRY MC-1000 num emulador Z80 generico.

Carrega o binario em 0x0100, entra em 0x0200 (gaming/TLOAD),
simula AY-3-8910 (reg7 comecando errado de proposito: latch da
matriz so aceito com IOA saida, leitura so com IOB entrada) e a
porta 0x80, dispara a IRQ de 368 Hz e confere a VRAM CG6.
Variaveis lidas pelos enderecos do .map.

Matriz: Y1(0xFD) A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
1/joy-dir=10 9/fogo=20; Y0(0xFE) P=04; Y5(0xDF) M=02;
Y7(0x7F) O=02; Y4(0xEF) espaco=08.

Cenarios: titulo; M comeca (teclado) e Tom move nas 8 direcoes
(cardinais + diagonais); espaco arma ratoeira e ela pega um
rato (+150); Tom come rato encostando (+100); 4 ratos + novo
spawn = 5 juntos encerra (game_state=2); fogo do joystick
comeca, diagonal do joystick e fogo arma ratoeira.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "tom-and-jerry"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/tom-and-jerry-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_tom_x", "_tom_y", "_score", "_mice_alive",
             "_eaten", "_traps_active", "_traps_placed", "_level",
             "_game_state", "_spawn_in", "_cheese_on", "_stun",
             "_mouse_x", "_mouse_y", "_mouse_on",
             "_trap_x", "_trap_y", "_trap_on",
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


# ---------- cenario 1: titulo e partida no teclado, 8 direcoes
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
check("titulo desenhado (sala amarela + paredes azuis)",
      sim.colors()[1] > 4000 and sim.colors()[2] > 5000,
      str(sim.colors()))
check("estado titulo", sim.var("_game_state") == 0)
save_images(sim, "/tmp/tom-and-jerry-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: 1 rato, nivel 1, jogando",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_game_state") == 1
      and sim.var("_mice_alive") == 1
      and sim.var("_level") == 1
      and sim.varu("_score") == 0,
      "ratos=%d nivel=%d" % (sim.var("_mice_alive"),
      sim.var("_level")))
check("sala CG6 desenhada (4 cores)",
      sim.colors()[0] > 500 and sim.colors()[1] > 5000
      and sim.colors()[2] > 1000 and sim.colors()[3] > 500,
      str(sim.colors()))
# congela spawns/queijo p/ os testes de movimento
poke_hold(sim, {"_spawn_in": 30000}, 0.1)
x0, y0 = sim.var("_tom_x"), sim.var("_tom_y")
sim.hold(0, 0x04, 0.5)                  # P direita
check("P move para a direita", sim.var("_tom_x") >= x0 + 8,
      "tom_x %d -> %d" % (x0, sim.var("_tom_x")))
x0, y0 = sim.var("_tom_x"), sim.var("_tom_y")
sim.hold(1, 0x04, 0.5)                  # Q sobe (modo teclado)
check("Q sobe no modo teclado", sim.var("_tom_y") <= y0 - 8,
      "tom_y %d -> %d" % (y0, sim.var("_tom_y")))
x0, y0 = sim.var("_tom_x"), sim.var("_tom_y")
sim.pressed[0] = 0x04                   # P + Q = diagonal NE
sim.pressed[1] = 0x04
sim.run(0.5)
sim.pressed[0] = 0
sim.pressed[1] = 0
check("diagonal P+Q (NE): x sobe e y desce",
      sim.var("_tom_x") >= x0 + 4 and sim.var("_tom_y") <= y0 - 4,
      "tom (%d,%d) -> (%d,%d)" % (x0, y0, sim.var("_tom_x"),
      sim.var("_tom_y")))
x0, y0 = sim.var("_tom_x"), sim.var("_tom_y")
sim.pressed[7] = 0x02                   # O + A = diagonal SO
sim.pressed[1] = 0x01
sim.run(0.5)
sim.pressed[7] = 0
sim.pressed[1] = 0
check("diagonal O+A (SO): x desce e y sobe",
      sim.var("_tom_x") <= x0 - 4 and sim.var("_tom_y") >= y0 + 4,
      "tom (%d,%d) -> (%d,%d)" % (x0, y0, sim.var("_tom_x"),
      sim.var("_tom_y")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: Tom no tapete, ratos e ratoeira armados
def stage(s):
    s.poke("_spawn_in", 30000)
    s.poke("_tom_x", 58)
    s.poke("_tom_y", 104)
    s.poke_at("_mouse_on", 0, 1)
    s.poke_at("_mouse_x", 0, 20)
    s.poke_at("_mouse_y", 0, 40)
    s.poke_at("_mouse_on", 1, 1)
    s.poke_at("_mouse_x", 1, 96)
    s.poke_at("_mouse_y", 1, 80)
    s.poke_at("_trap_on", 0, 1)
    s.poke_at("_trap_x", 0, 80)
    s.poke_at("_trap_y", 0, 104)
    s.poke("_traps_active", 1)
    s.poke("_cheese_on", 1)
    s.poke("_cheese_x", 20)
    s.poke("_cheese_y", 104)


sim.run(0.3, sample=stage)
best = (0, None)
for _ in range(40):
    sim.run(0.01, sample=stage)
    blue = 0
    for yy in range(96, 124):
        for xx in range(44, 84):
            if sim.pixel(xx, yy) == 2:
                blue += 1
    if blue > best[0]:
        best = (blue, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: espaco arma ratoeira e ela pega o rato
sim2 = start_keyboard()
poke_hold(sim2, {"_spawn_in": 30000, "_tom_x": 58, "_tom_y": 104}, 0.2)
sim2.press(4, 0x08, 0.2)                # espaco arma (a frente: dir)
sim2.run(0.3)
check("espaco arma ratoeira a frente do Tom",
      sim2.var("_traps_active") == 1
      and sim2.var("_traps_placed") == 1
      and sim2.var_at("_trap_x", 0) > 58,
      "ativas=%d pos=%d" % (sim2.var("_traps_active"),
      sim2.var_at("_trap_x", 0)))
tx, ty = sim2.var_at("_trap_x", 0), sim2.var_at("_trap_y", 0)
sim2.run(1.2)                           # espera armar (25 quadros)


def mouse_on_trap(s):
    s.poke("_spawn_in", 30000)
    s.poke_at("_mouse_on", 0, 1)
    s.poke_at("_mouse_x", 0, tx)
    s.poke_at("_mouse_y", 0, ty)


sim2.run(0.4, sample=mouse_on_trap)
sim2.run(0.3)
check("ratoeira pega o rato (+150, consome a armadilha)",
      sim2.var("_eaten") == 1 and sim2.varu("_score") == 150
      and sim2.var("_traps_active") == 0,
      "comidos=%d pontos=%d ativas=%d" % (sim2.var("_eaten"),
      sim2.varu("_score"), sim2.var("_traps_active")))

# ---------- cenario 3: Tom come o rato encostando
sim3 = start_keyboard()


def mouse_on_tom(s):
    s.poke("_spawn_in", 30000)
    if s.var("_eaten") > 0:
        return
    s.poke_at("_mouse_on", 0, 1)
    s.poke_at("_mouse_x", 0, s.var("_tom_x"))
    s.poke_at("_mouse_y", 0, s.var("_tom_y"))


sim3.run(0.4, sample=mouse_on_tom)
sim3.run(0.3)
check("Tom come o rato encostando (+100)",
      sim3.var("_eaten") == 1 and sim3.varu("_score") == 100
      and sim3.var("_mice_alive") == 0,
      "comidos=%d pontos=%d ratos=%d" % (sim3.var("_eaten"),
      sim3.varu("_score"), sim3.var("_mice_alive")))
check("placar espelhado em MC_SCOREA (pontos/10)",
      sim3.m.memory[0x0123] == 10, str(sim3.m.memory[0x0123]))

# ---------- cenario 4: 5 ratos juntos = fim de jogo
sim4 = start_keyboard()


def four_mice(s):
    s.poke("_spawn_in", 2)
    for i, (mx, my) in enumerate([(18, 26), (98, 26),
                                  (18, 166), (98, 100)]):
        s.poke_at("_mouse_on", i, 1)
        s.poke_at("_mouse_x", i, mx)
        s.poke_at("_mouse_y", i, my)
    s.poke("_tom_x", 58)
    s.poke("_tom_y", 104)


sim4.run(0.2, sample=four_mice)
sim4.run(3.5)                           # spawn do 5o + pausa do fim
check("5o rato junto encerra a partida",
      sim4.var("_mice_alive") == 5
      and sim4.var("_game_state") == 2,
      "ratos=%d estado=%d" % (sim4.var("_mice_alive"),
      sim4.var("_game_state")))

# ---------- cenario 5: fogo do joystick comeca, diagonal e fogo
sim5 = Sim()
sim5.run(2)
sim5.press(1, 0x20)                     # fogo / tecla 9
sim5.run(0.5)
check("fogo comeca no modo joystick",
      sim5.var("_control_joystick_mode") == 1
      and sim5.var("_game_state") == 1
      and sim5.var("_mice_alive") == 1)
poke_hold(sim5, {"_spawn_in": 30000}, 0.1)
x0, y0 = sim5.var("_tom_x"), sim5.var("_tom_y")
sim5.hold(1, 0x12, 0.5)                 # joystick dir+cima (NE)
check("joystick diagonal NE move nos dois eixos",
      sim5.var("_tom_x") >= x0 + 4 and sim5.var("_tom_y") <= y0 - 4,
      "tom (%d,%d) -> (%d,%d)" % (x0, y0, sim5.var("_tom_x"),
      sim5.var("_tom_y")))
sim5.press(1, 0x20, 0.2)                # fogo arma ratoeira
sim5.run(0.3)
check("fogo do joystick arma ratoeira",
      sim5.var("_traps_active") == 1,
      "ativas=%d" % sim5.var("_traps_active"))
check("nao travou (halted=False)", not sim5.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
