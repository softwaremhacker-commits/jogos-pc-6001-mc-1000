#!/usr/bin/env python3
"""Smoke test do BOOTSKELL num emulador Z80 generico (sem BIOS).

Carrega o binario gaming em 0x0100, entra em 0x0200, simula AY
(matriz direta, reg7 imposto) e porta 0x80, IRQ de 368 Hz, e
confere a VRAM CG6 em 0x8000. Variaveis lidas pelo .map.
Matriz: Y1(0xFD) A=01 I=02 Q=04 Y=08 1=10 9/fogo=20;
Y0(0xFE) P=04; Y5(0xDF) M=02; Y7(0x7F) O=02; Y4(0xEF) espaco=08.
Celula: px=4+gx*10-1, py=16+gy*11-1. Grade 12x16.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "bootskell"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/bootskell-screen.ppm"
symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
need = ("_hero_x", "_hero_y", "_hero_gx", "_hero_gy", "_level_no",
        "_score", "_lives", "_time_left", "_ghosts_alive",
        "_ghosts_reserve", "_ghosts_left", "_blocks_pushed",
        "_blocks_broken", "_ghost_blocks_broken", "_ghosts_crushed",
        "_deaths_count", "_levels_cleared", "_gem_bonus_count",
        "_wall_stuns", "_ghost_x", "_ghost_y", "_ghost_on",
        "_ghost_type", "_ghost_stun", "_slide_on", "_grid",
        "_gem_check_pending", "_invuln", "_rng_state",
        "_control_joystick_mode", "_ticks")
for name in need:
    if name not in symbols:
        print("SMOKE TEST: FALHOU (sem simbolo", name, "no .map)")
        sys.exit(1)


class Sim:
    def __init__(self):
        self.m = z80.Z80Machine()
        self.m.set_memory_block(0x0100, open(BIN, "rb").read())
        self.m.set_memory_block(0x0038, bytes([0xC3, 0x3B, 0x00, 0xED, 0x4D]))
        self.m.pc = 0x0200
        self.m.sp = 0x7FFF
        self.ay_reg = 0
        self.ay_regs = [0] * 16
        self.ay_regs[7] = 0xFF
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
        v = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return v - 0x10000 if v & 0x8000 else v

    def varu(self, name):
        addr = symbols[name]
        return self.m.memory[addr] | (self.m.memory[addr + 1] << 8)

    def poke(self, name, value, idx=0):
        addr = symbols[name] + idx * 2
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def grid(self, gx, gy):
        return self.m.memory[symbols["_grid"] + gy * 12 + gx]

    def set_grid(self, gx, gy, v):
        self.m.memory[symbols["_grid"] + gy * 12 + gx] = v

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
    palette = [(245, 235, 200), (0, 210, 220), (220, 40, 200), (245, 130, 0)]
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
    img.putdata([palette[sim.pixel(x, y)] for y in range(192) for x in range(128)])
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


def cell_px(gx):
    return 4 + gx * 10 - 1


def cell_py(gy):
    return 16 + gy * 11 - 1


def start_keyboard():
    sim = Sim()
    sim.run(4)                  # desenho do titulo
    sim.press(5, 0x02)          # M comeca (teclado)
    sim.run(4)                  # cena + intro do nivel
    return sim


def freeze_ghosts(sim, keep=0):
    for i in range(6):
        if i != keep:
            sim.poke("_ghost_on", 0, i)
    sim.poke("_invuln", 3000)
    sim.poke("_time_left", 99)


# 1 titulo
sim = Sim()
sim.run(4)
check("video CG6 CSS=1 (porta 0x80=0x9A)", sim.video_mode == 0x9A,
      hex(sim.video_mode or 0))
check("reg7 IOA saida/IOB entrada", (sim.ay_regs[7] & 0xC0) == 0x40,
      hex(sim.ay_regs[7]))
check("sem violacao de direcao AY", sim.direction_violations == 0)
check("linhas varridas", {0xFE, 0xFD, 0xEF, 0xDF, 0x7F} <= sim.latches_seen,
      str(sorted(hex(x) for x in sim.latches_seen)))
mem = sim.m.memory
check("modo de jogo pagina 0x0100 inicializada",
      mem[0x103] == 0xFF and mem[0x104] == 1 and mem[0x11B] == 0xFF
      and mem[0x120] == 0xC9 and mem[0x125] == 0xFF and mem[0x130] == 0xC9
      and mem[0x164] == 0x80 and mem[0x166] == 0x82)
check("titulo desenhado (ciano+magenta+buff)",
      sim.colors()[1] > 3000 and sim.colors()[2] > 1500 and sim.colors()[0] > 800,
      str(sim.colors()))
save_images(sim, "/tmp/bootskell-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)
sim.run(4)
check("M comeca teclado: nivel1, 3 vidas, tempo, fantasmas",
      sim.var("_control_joystick_mode") == 0 and sim.var("_level_no") == 1
      and sim.var("_lives") == 3 and sim.var("_time_left") >= 95
      and sim.var("_ghosts_alive") == 3 and sim.var("_ghosts_left") > 3,
      "vivos=%d total=%d tempo=%d" % (sim.var("_ghosts_alive"),
                                      sim.var("_ghosts_left"),
                                      sim.var("_time_left")))
check("labirinto CG6 4 cores", all(c > 200 for c in sim.colors()),
      str(sim.colors()))
freeze_ghosts(sim)
# movimento 4 direcoes a partir do nascimento (5,8)
x0, y0 = sim.var("_hero_x"), sim.var("_hero_y")
sim.hold(0, 0x04, 0.35)         # P direita (celula 6 vazia)
check("P move direita", sim.var("_hero_x") > x0,
      "%d->%d" % (x0, sim.var("_hero_x")))
sim.run(0.4)
sim.hold(7, 0x02, 0.35)         # O esquerda
sim.run(0.4)
check("O move esquerda de volta", sim.var("_hero_x") <= x0 + 2,
      "hero_x=%d" % sim.var("_hero_x"))
sim.hold(1, 0x04, 0.35)         # Q cima (teclado)
sim.run(0.4)
check("Q move cima no teclado", sim.var("_hero_y") < y0,
      "%d->%d" % (y0, sim.var("_hero_y")))
sim.hold(1, 0x01, 0.35)         # A baixo
sim.run(0.4)
check("A move baixo", sim.var("_hero_y") >= y0 - 2,
      "hero_y=%d" % sim.var("_hero_y"))

# previa de jogo (antes de mexer na grade)
best = (0, None)
for _ in range(10):
    sim.run(0.05)
    c = sim.colors()[0]
    if c > best[0]:
        best = (c, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# 2 chutar bloco desliza e esmaga fantasma
sim2 = start_keyboard()
freeze_ghosts(sim2)
# monta corredor na linha 8: heroi(4) gelo(5) vazio(6) fantasma(7) vazio(8) parede(9)
for gx in range(1, 11):
    sim2.set_grid(gx, 8, 0)
sim2.set_grid(5, 8, 1)
sim2.set_grid(9, 8, 4)
sim2.poke("_ghost_on", 1, 0)
sim2.poke("_ghost_x", cell_px(7), 0)
sim2.poke("_ghost_y", cell_py(8), 0)
sim2.poke("_ghost_stun", 3000, 0)   # parado no caminho
sim2.poke("_ghosts_alive", 1)
sim2.poke("_ghosts_reserve", 5)
sim2.poke("_ghosts_left", 6)
poke_hold(sim2, {"_hero_x": cell_px(4), "_hero_y": cell_py(8),
                 "_invuln": 3000}, 0.2)
sim2.hold(0, 0x04, 0.3)             # P contra o bloco: chuta
sim2.run(1.5)
check("chute desliza bloco e esmaga fantasma (+100)",
      sim2.var("_blocks_pushed") >= 1 and sim2.var("_ghosts_crushed") == 1
      and sim2.varu("_score") >= 100 and sim2.var("_ghost_on", 0) == 0,
      "empurrados=%d esmagados=%d pontos=%d" % (
          sim2.var("_blocks_pushed"), sim2.var("_ghosts_crushed"),
          sim2.varu("_score")))
check("bloco para antes da parede (celula 8)",
      sim2.grid(8, 8) == 1, "grid(8,8)=%d" % sim2.grid(8, 8))

# 3 quebrar bloco encostado + gema nao quebra
sim3 = start_keyboard()
freeze_ghosts(sim3)
for gx in range(1, 11):
    sim3.set_grid(gx, 8, 0)
sim3.set_grid(5, 8, 1)
sim3.set_grid(6, 8, 1)
poke_hold(sim3, {"_hero_x": cell_px(4), "_hero_y": cell_py(8),
                 "_invuln": 3000}, 0.2)
sim3.hold(0, 0x04, 0.3)
sim3.run(0.6)
check("bloco encostado quebra (+10)",
      sim3.var("_blocks_broken") == 1 and sim3.grid(5, 8) == 0
      and sim3.varu("_score") >= 10,
      "quebrados=%d pontos=%d" % (sim3.var("_blocks_broken"),
                                  sim3.varu("_score")))
sim3.set_grid(5, 8, 3)              # gema encostada em gelo
poke_hold(sim3, {"_hero_x": cell_px(4), "_hero_y": cell_py(8),
                 "_invuln": 3000}, 0.2)
sim3.hold(0, 0x04, 0.3)
sim3.run(0.6)
check("gema encostada nao quebra", sim3.grid(5, 8) == 3
      and sim3.var("_blocks_broken") == 1)

# 4 bonus de 3 gemas alinhadas
sim4 = start_keyboard()
freeze_ghosts(sim4)
sim4.set_grid(2, 2, 3); sim4.set_grid(3, 2, 3); sim4.set_grid(4, 2, 3)
sim4.poke("_gem_check_pending", 1)
sim4.run(0.6)
check("3 gemas alinhadas dao bonus (+1000)",
      sim4.var("_gem_bonus_count") == 1 and sim4.varu("_score") >= 1000,
      "bonus=%d pontos=%d" % (sim4.var("_gem_bonus_count"),
                              sim4.varu("_score")))

# 5 fantasma quebra bloco / empurra bloco
sim5 = start_keyboard()
freeze_ghosts(sim5)
for gx in range(1, 11):
    sim5.set_grid(gx, 4, 0)
    sim5.set_grid(gx, 5, 4)
    sim5.set_grid(gx, 3, 4)
sim5.set_grid(6, 4, 1)
sim5.poke("_ghost_on", 1, 0)
sim5.poke("_ghost_type", 1, 0)      # quebrador
sim5.poke("_ghost_x", cell_px(5), 0)
sim5.poke("_ghost_y", cell_py(4), 0)
sim5.poke("_ghost_stun", 0, 0)
sim5.poke("_rng_state", 12345)
poke_hold(sim5, {"_hero_x": cell_px(1), "_hero_y": cell_py(12),
                 "_invuln": 3000}, 0.2)
sim5.run(10)
check("fantasma quebrador quebra bloco",
      sim5.var("_ghost_blocks_broken") >= 1 or sim5.grid(6, 4) == 0,
      "quebrados_por_fantasma=%d grid=%d" % (
          sim5.var("_ghost_blocks_broken"), sim5.grid(6, 4)))

# 6 contato mata, parede atordoa
sim6 = start_keyboard()
freeze_ghosts(sim6)
sim6.poke("_ghost_on", 1, 0)
sim6.poke("_ghost_x", cell_px(1), 0)
sim6.poke("_ghost_y", cell_py(1), 0)
sim6.poke("_ghost_stun", 0, 0)
poke_hold(sim6, {"_hero_x": cell_px(1), "_hero_y": cell_py(2),
                 "_invuln": 3000}, 0.2)
sim6.hold(1, 0x04, 0.4)             # Q cima contra a parede
sim6.run(0.6)
check("empurrar parede atordoa fantasma encostado (+50)",
      sim6.var("_wall_stuns") >= 1 and sim6.var("_ghost_stun", 0) > 0,
      "atordoamentos=%d stun=%d" % (sim6.var("_wall_stuns"),
                                    sim6.var("_ghost_stun", 0)))
sim6.poke("_ghost_stun", 0, 0)
poke_hold(sim6, {"_hero_x": sim6.var("_ghost_x", 0),
                 "_hero_y": sim6.var("_ghost_y", 0), "_invuln": 0}, 0.3)
sim6.run(6)
check("contato com fantasma perde vida e renasce",
      sim6.var("_lives") == 2 and sim6.var("_deaths_count") == 1
      and sim6.var("_level_no") == 1,
      "vidas=%d mortes=%d" % (sim6.var("_lives"), sim6.var("_deaths_count")))

# 7 tempo esgota
sim7 = start_keyboard()
freeze_ghosts(sim7)
sim7.poke("_time_left", 1)
sim7.run(6)
check("tempo esgotado perde vida",
      sim7.var("_lives") == 2 and sim7.var("_deaths_count") == 1,
      "vidas=%d tempo=%d" % (sim7.var("_lives"), sim7.var("_time_left")))

# 8 vencer nivel avanca
sim8 = start_keyboard()
freeze_ghosts(sim8)
sim8.poke("_ghosts_alive", 0)
sim8.poke("_ghosts_reserve", 0)
sim8.poke("_ghosts_left", 0)
sim8.run(8)
check("eliminar todos vence nivel e avanca com bonus",
      sim8.var("_levels_cleared") == 1 and sim8.var("_level_no") == 2
      and sim8.varu("_score") >= 200,
      "nivel=%d pontos=%d" % (sim8.var("_level_no"), sim8.varu("_score")))

# 9 game over e recomeco
sim9 = start_keyboard()
freeze_ghosts(sim9)
sim9.poke("_lives", 1)
sim9.poke("_time_left", 1)
sim9.run(7)
check("ultima vida encerra", sim9.var("_lives") == 0)
sim9.press(5, 0x02)
sim9.run(4)
sim9.press(5, 0x02)
sim9.run(5)
check("fogo apos fim recomeca 3 vidas nivel1",
      sim9.var("_lives") == 3 and sim9.var("_level_no") == 1
      and sim9.varu("_score") == 0,
      "vidas=%d nivel=%d" % (sim9.var("_lives"), sim9.var("_level_no")))

# 10 joystick: fogo comeca, baixo (bit Q) desce, fogo chuta
sim10 = Sim()
sim10.run(4)
sim10.press(1, 0x20)
sim10.run(4)
check("fogo comeca no modo joystick",
      sim10.var("_control_joystick_mode") == 1 and sim10.var("_lives") == 3)
freeze_ghosts(sim10)
y0 = sim10.var("_hero_y")
sim10.hold(1, 0x04, 0.35)           # joystick baixo
sim10.run(0.4)
check("joystick baixo desce (bit Q)", sim10.var("_hero_y") > y0,
      "%d->%d" % (y0, sim10.var("_hero_y")))
x0 = sim10.var("_hero_x")
sim10.hold(1, 0x10, 0.35)           # joystick direita
sim10.run(0.4)
check("joystick direita move", sim10.var("_hero_x") > x0)
check("reg7 reescrito nas varreduras", sim10.reg7_writes > 100,
      str(sim10.reg7_writes))
check("nao travou", not sim10.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
