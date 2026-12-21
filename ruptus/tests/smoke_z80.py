#!/usr/bin/env python3
"""Smoke test do binario do RUPTUS num emulador Z80 generico.

Nao usa a BIOS do MC-1000: carrega o binario em 0x0100, entra em
0x0200 (modo gaming/TLOAD do z88dk), simula as portas do
AY-3-8910 e a porta 0x80, dispara o interrupt de 368 Hz e confere
a VRAM (0x8000, CG6 128x192). Variaveis lidas pelo .map (-m).
O jogo exige ROM B + PL48 (48 KB); aqui a RAM e a do emulador.

A simulacao do AY impoe a direcao do registrador 7, comecando com
reg7=0xFF (errado de proposito): sem reescrever o reg7 a cada
varredura, nenhuma tecla aparece.

Matriz simulada (bits ativos em 0):
  Y1 (0xFD): A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
             1/joy-dir=10 9/fogo=20
  Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
  Y4 (0xEF): espaco=08

Cenarios: titulo/M teclado/rumos/diagonal/tiro frente+tras,
cacador abatido, canhao+nucleo destruidos, nivel vencido,
colisao com cacador e com mina, espiao disparando ALERTA,
game over/recomeco, fogo do joystick (modo joystick).
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "ruptus"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/ruptus-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_ship_hx", "_ship_hy", "_ship_wx", "_ship_wy",
             "_heading", "_score", "_lives", "_level_no",
             "_bases_left", "_bullets_on", "_kills_count",
             "_bases_destroyed", "_cannons_destroyed",
             "_deaths_count", "_alert_on", "_spy_on", "_spy_x",
             "_spy_y", "_spy_vx", "_spy_seen", "_invuln",
             "_base_x", "_base_y", "_base_on", "_base_hp",
             "_cannon_mask", "_fighter_x", "_fighter_y",
             "_fighter_on", "_mine_x", "_mine_y", "_mine_on",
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


def var_at(sim, name, idx):
    addr = symbols[name] + idx * 2
    value = sim.m.memory[addr] | (sim.m.memory[addr + 1] << 8)
    return value - 0x10000 if value & 0x8000 else value


def poke_at(sim, name, idx, value):
    addr = symbols[name] + idx * 2
    sim.m.memory[addr] = value & 0xFF
    sim.m.memory[addr + 1] = (value >> 8) & 0xFF


def start_keyboard():
    sim = Sim()
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim


def aim_at_base0(sim):
    bx = var_at(sim, "_base_x", 0)
    by = var_at(sim, "_base_y", 0)
    return bx, by


# ---------- cenario 1: titulo, M comeca, rumos e tiro duplo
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
check("tela de titulo desenhada (espaco azul, base vermelha)",
      sim.colors()[2] > 12000 and sim.colors()[3] > 300
      and sim.colors()[1] > 300 and sim.colors()[0] > 200,
      str(sim.colors()))
save_images(sim, "/tmp/ruptus-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: 0 pts, 3 vidas, nivel 1, 4 bases",
      sim.var("_control_joystick_mode") == 0
      and sim.varu("_score") == 0 and sim.var("_lives") == 3
      and sim.var("_level_no") == 1 and sim.var("_bases_left") == 4,
      "pontos=%d vidas=%d bases=%d" % (sim.varu("_score"),
      sim.var("_lives"), sim.var("_bases_left")))
wy0 = sim.var("_ship_wy")
sim.run(0.6)
check("nave voa sempre (rumo inicial para cima)",
      sim.var("_heading") == 0 and sim.var("_ship_wy") < wy0 - 10,
      "ship_wy %d -> %d" % (wy0, sim.var("_ship_wy")))
wx0 = sim.var("_ship_wx")
sim.hold(0, 0x04, 0.7)                  # P: rumo direita
check("P muda o rumo para a direita e avanca",
      sim.var("_heading") == 2 and sim.var("_ship_wx") > wx0 + 10,
      "rumo=%d ship_wx %d -> %d" % (sim.var("_heading"), wx0,
      sim.var("_ship_wx")))
sim.pressed[1] = 0x04                   # Q (cima no teclado)
sim.pressed[0] = 0x04                   # P
sim.run(0.5)
sim.pressed[1] = 0
sim.pressed[0] = 0
check("Q+P voa na diagonal (rumo 1)", sim.var("_heading") == 1,
      "rumo=%d" % sim.var("_heading"))
max_bul = [0]
sim.pressed[5] = 0x02                   # M: fogo
sim.run(0.8, sample=lambda s: max_bul.__setitem__(
    0, max(max_bul[0], s.var("_bullets_on"))))
sim.pressed[5] = 0
check("fogo atira para a frente e para tras (>=2 tiros vivos)",
      max_bul[0] >= 2, "max tiros=%d" % max_bul[0])
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: nave encarando a base gigante
bx, by = aim_at_base0(sim)
poke_hold(sim, {"_ship_hx": bx * 2, "_ship_hy": (by + 58) * 2,
                "_heading": 0, "_invuln": 600}, 0.2)
sim.pressed[5] = 0x02
sim.run(0.35)
sim.pressed[5] = 0
best = (0, None)
for step_i in range(90):
    sim.run(0.003 + (step_i % 7) * 0.0013, sample=lambda s: (
        s.poke("_ship_hx", bx * 2), s.poke("_ship_hy", (by + 52) * 2),
        s.poke("_heading", 0), s.poke("_invuln", 0)))
    # conta verde na caixa da nave: evita capturar o meio do
    # quadro (entidades apagadas, ainda nao redesenhadas)
    score_img = sum(1 for yy in range(92, 122)
                    for xx in range(48, 82)
                    if sim.pixel(xx, yy) == 0)
    if score_img > best[0]:
        best = (score_img,
                bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: cacador abatido pelo tiro
sim2 = start_keyboard()
fx = sim2.var("_ship_wx")
fy = sim2.var("_ship_wy") - 36
poke_at(sim2, "_fighter_x", 0, fx)
poke_at(sim2, "_fighter_y", 0, fy)
poke_at(sim2, "_fighter_on", 0, 1)


def hold_fighter(s):
    poke_at(s, "_fighter_x", 0, fx)
    poke_at(s, "_fighter_y", 0, fy)
    s.poke("_invuln", 600)


sim2.pressed[5] = 0x02
sim2.run(1.0, sample=hold_fighter)
sim2.pressed[5] = 0
check("tiro derruba cacador (+100)",
      sim2.var("_kills_count") >= 1 and sim2.varu("_score") >= 100
      and var_at(sim2, "_fighter_on", 0) == 0,
      "abates=%d pontos=%d" % (sim2.var("_kills_count"),
      sim2.varu("_score")))

# ---------- cenario 3: canhao e nucleo da base destruidos
sim3 = start_keyboard()
bx, by = aim_at_base0(sim3)
poke_at(sim3, "_base_hp", 0, 1)


def hold_below_base(s):
    s.poke("_ship_hx", bx * 2)
    s.poke("_ship_hy", (by + 36) * 2)
    s.poke("_heading", 0)
    s.poke("_invuln", 600)


sim3.pressed[5] = 0x02
sim3.run(2.2, sample=hold_below_base)
sim3.pressed[5] = 0
check("tiro destroi canhao da base (+200)",
      sim3.var("_cannons_destroyed") >= 1,
      "canhoes=%d mascara=%s" % (sim3.var("_cannons_destroyed"),
      hex(var_at(sim3, "_cannon_mask", 0))))
check("nucleo destruido derruba a base (+1000 ou mais)",
      sim3.var("_bases_destroyed") >= 1
      and var_at(sim3, "_base_on", 0) == 0
      and sim3.varu("_score") >= 1200,
      "bases=%d pontos=%d restam=%d" % (sim3.var("_bases_destroyed"),
      sim3.varu("_score"), sim3.var("_bases_left")))

# ---------- cenario 4: destruir a ultima base vence o nivel
sim4 = start_keyboard()
bx, by = aim_at_base0(sim4)
for i in range(1, 6):
    poke_at(sim4, "_base_on", i, 0)
sim4.poke("_bases_left", 1)
poke_at(sim4, "_base_hp", 0, 1)
sim4.pressed[5] = 0x02
sim4.run(3.5, sample=lambda s: (
    s.poke("_ship_hx", bx * 2), s.poke("_ship_hy", (by + 36) * 2),
    s.poke("_heading", 0), s.poke("_invuln", 600))
    if s.var("_level_no") == 1 else None)
sim4.pressed[5] = 0
sim4.run(0.5)
check("ultima base destruida sobe para o nivel 2 (5 bases)",
      sim4.var("_level_no") == 2 and sim4.var("_bases_left") == 5,
      "nivel=%d bases=%d" % (sim4.var("_level_no"),
      sim4.var("_bases_left")))

# ---------- cenario 5: colisao com cacador mata e renasce
sim5 = start_keyboard()
poke_at(sim5, "_fighter_x", 0, sim5.var("_ship_wx"))
poke_at(sim5, "_fighter_y", 0, sim5.var("_ship_wy"))
poke_at(sim5, "_fighter_on", 0, 1)
poke_hold(sim5, {"_invuln": 0}, 0.3)
sim5.run(2.5)
check("colisao com cacador perde vida e renasce",
      sim5.var("_lives") == 2 and sim5.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim5.var("_lives"),
      sim5.var("_deaths_count")))

# ---------- cenario 6: mina mata
sim6 = start_keyboard()
poke_at(sim6, "_mine_x", 0, sim6.var("_ship_wx"))
poke_at(sim6, "_mine_y", 0, sim6.var("_ship_wy"))
poke_at(sim6, "_mine_on", 0, 1)
poke_hold(sim6, {"_invuln": 0}, 0.3)
sim6.run(2.5)
check("bater numa mina perde vida",
      sim6.var("_lives") == 2 and sim6.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim6.var("_lives"),
      sim6.var("_deaths_count")))

# ---------- cenario 7: espiao que escapa dispara o ALERTA
sim7 = start_keyboard()
sim7.poke("_spy_on", 1)
sim7.poke("_spy_seen", 1)
sim7.poke("_spy_vx", 2)
sim7.poke("_spy_x", (sim7.var("_ship_wx") + 235) % 640)
sim7.poke("_spy_y", sim7.var("_ship_wy"))
sim7.run(1.0)
check("espiao que escapa dispara o ALERTA",
      sim7.var("_alert_on") == 1 and sim7.var("_spy_on") == 0,
      "alerta=%d espiao=%d" % (sim7.var("_alert_on"),
      sim7.var("_spy_on")))

# ---------- cenario 8: game over e recomeco
sim8 = start_keyboard()
sim8.poke("_lives", 1)
poke_at(sim8, "_fighter_x", 0, sim8.var("_ship_wx"))
poke_at(sim8, "_fighter_y", 0, sim8.var("_ship_wy"))
poke_at(sim8, "_fighter_on", 0, 1)
poke_hold(sim8, {"_invuln": 0}, 0.3)
sim8.run(3)
check("perder a ultima vida encerra o jogo",
      sim8.var("_lives") == 0 and sim8.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim8.var("_lives"),
      sim8.var("_deaths_count")))
sim8.run(1.5)
sim8.press(5, 0x02)                     # M: volta ao titulo
sim8.run(1)
sim8.press(5, 0x02)                     # M: recomeca
sim8.run(1)
check("fogo apos o fim recomeca com 3 vidas",
      sim8.var("_lives") == 3 and sim8.varu("_score") == 0,
      "vidas=%d pontos=%d" % (sim8.var("_lives"),
      sim8.varu("_score")))

# ---------- cenario 9: fogo do joystick comeca (modo joystick)
sim9 = Sim()
sim9.run(2)
sim9.press(1, 0x20)                     # fogo / tecla 9
sim9.run(0.5)
check("fogo comeca no modo joystick",
      sim9.var("_control_joystick_mode") == 1
      and sim9.var("_lives") == 3)
wx0 = sim9.var("_ship_wx")
sim9.hold(1, 0x10, 0.7)                 # joystick direita
check("joystick direita muda o rumo e avanca",
      sim9.var("_heading") == 2 and sim9.var("_ship_wx") > wx0 + 10,
      "rumo=%d ship_wx %d -> %d" % (sim9.var("_heading"), wx0,
      sim9.var("_ship_wx")))
sim9.hold(1, 0x04, 0.5)                 # joystick baixo (bit Q)
check("joystick baixo desce no modo joystick (rumo 4)",
      sim9.var("_heading") == 4, "rumo=%d" % sim9.var("_heading"))
max_bul = [0]
sim9.pressed[1] = 0x20                  # fogo do joystick
sim9.run(0.8, sample=lambda s: max_bul.__setitem__(
    0, max(max_bul[0], s.var("_bullets_on"))))
sim9.pressed[1] = 0
check("fogo do joystick atira frente+tras", max_bul[0] >= 2,
      "max tiros=%d" % max_bul[0])
check("nao travou (halted=False)", not sim9.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
