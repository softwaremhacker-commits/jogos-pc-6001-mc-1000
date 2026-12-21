#!/usr/bin/env python3
"""Smoke test do binario do GALAXY MISSION num emulador Z80 generico.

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

Cenarios, cada um numa maquina fresca:
  1. titulo -> M comeca (teclado): setor 1, escudo ligado,
     P move com inercia (continua deslizando ao soltar),
     diagonal Q+P, M atira e destroi caca a frente.
  2. tiro no nucleo com escudo nao fere; sem cacas/modulos o
     escudo cai e o nucleo apanha ate o setor ser vencido.
  3. construtor acopla modulo na fortaleza.
  4. colisao com caca destroi a nave e renasce.
  5. game over com 1 vida e recomeco.
  6. fogo do joystick comeca (modo joystick): move e atira.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "galaxy-mission"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/galaxy-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_ship_x", "_ship_y", "_ship_vx", "_ship_vy",
             "_facing_dir", "_sector_no", "_level_no", "_score",
             "_lives", "_quota_left", "_core_hp", "_shield_on",
             "_docked_count", "_shots_fired", "_kills_count",
             "_deaths_count", "_sectors_cleared", "_dockings_count",
             "_core_hits", "_shield_hits", "_enemy_on", "_enemy_x",
             "_enemy_y", "_builder_on", "_builder_x", "_builder_y",
             "_module_on", "_aster_on", "_invuln",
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
        self.m.sp = 0x7FFF  # PL48: pilha abaixo da VRAM (0x8000)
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

    def poke_at(self, name, idx, value):
        addr = symbols[name] + idx * 2
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def var_at(self, name, idx):
        addr = symbols[name] + idx * 2
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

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



def start_keyboard():
    sim = Sim()
    sim.run(2)
    sim.run(2)                          # titulo termina de desenhar
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(7)                          # briefing do setor
    return sim


def poke_enemy(s, idx, x, y, sec=0.2):
    def sample(sm):
        sm.poke_at("_enemy_on", idx, 1)
        sm.poke_at("_enemy_x", idx, x)
        sm.poke_at("_enemy_y", idx, y)
        if "_enemy_x8" in symbols:
            sm.poke_at("_enemy_x8", idx, x << 3)
            sm.poke_at("_enemy_y8", idx, y << 3)
    s.run(sec, sample=sample)


def poke_ship(s, x8, y8, sec=0.2):
    if "_ship_x8" in symbols and "_ship_y8" in symbols:
        def sample(sm):
            sm.poke("_ship_x8", x8)
            sm.poke("_ship_y8", y8)
            sm.poke("_ship_vx", 0)
            sm.poke("_ship_vy", 0)
            sm.poke("_facing_dir", 0)
            sm.poke("_invuln", 999)
        s.run(sec, sample=sample)
        return True
    return False


# ---------- cenario 1: titulo, M comeca, inercia, diagonal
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
check("tela de titulo desenhada (fundo azul + amarelo/vermelho)",
      sim.colors()[2] > 8000 and sim.colors()[1] > 500
      and sim.colors()[3] > 300,
      str(sim.colors()))
save_images(sim, "/tmp/galaxy-mission-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(7)
check("M comeca no modo teclado: setor 1, 3 vidas, escudo ligado",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_sector_no") == 1 and sim.var("_lives") == 3
      and sim.var("_shield_on") == 1 and sim.var("_quota_left") > 0
      and sim.varu("_score") == 0,
      "setor=%d vidas=%d restam=%d nucleo=%d" %
      (sim.var("_sector_no"), sim.var("_lives"),
       sim.var("_quota_left"), sim.var("_core_hp")))
check("arena CG6 desenhada (4 cores presentes)",
      sim.colors()[0] > 200 and sim.colors()[1] > 100
      and sim.colors()[2] > 8000 and sim.colors()[3] > 300,
      str(sim.colors()))
x0 = sim.var("_ship_x")
sim.hold(0, 0x04, 0.4)                  # P direita
x_rel = sim.var("_ship_x")
vx_rel = sim.var("_ship_vx")
sim.run(0.4)                            # soltou: desliza (inercia)
check("P move para a direita e a nave desliza ao soltar",
      x_rel >= x0 + 8 and vx_rel > 0
      and sim.var("_ship_x") > x_rel,
      "ship_x %d -> %d (vx=%d) -> %d" %
      (x0, x_rel, vx_rel, sim.var("_ship_x")))
sim.run(0.8)
y0 = sim.var("_ship_y")
sim.pressed[1] = 0x04                   # Q (cima no teclado)
sim.pressed[0] = 0x04                   # P (direita): diagonal
sim.run(0.5)
sim.pressed[1] = 0
sim.pressed[0] = 0
check("diagonal Q+P: direcao 1 e sobe",
      sim.var("_facing_dir") == 1 and sim.var("_ship_y") < y0,
      "dir=%d ship_y %d -> %d" %
      (sim.var("_facing_dir"), y0, sim.var("_ship_y")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: cacas e modulos acoplados
sim.poke("_quota_left", 4)
for idx, (ex, ey) in enumerate([(20, 40), (96, 44), (30, 140)]):
    sim.poke_at("_enemy_on", idx, 1)
    sim.poke_at("_enemy_x", idx, ex)
    sim.poke_at("_enemy_y", idx, ey)
    if "_enemy_x8" in symbols:
        sim.poke_at("_enemy_x8", idx, ex << 3)
        sim.poke_at("_enemy_y8", idx, ey << 3)
poke_ship(sim, 58 << 3, 150 << 3)
sim.poke("_invuln", 0)
sim.poke_at("_module_on", 0, 1)
sim.poke_at("_module_on", 1, 1)
sim.run(0.3)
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

# ---------- cenario 2: tiro destroi caca a frente
sim2 = start_keyboard()
poke_enemy(sim2, 0, 58, 132)
quota0 = sim2.var("_quota_left")
sim2.hold(5, 0x02, 0.8)                 # M atira para cima
sim2.run(0.5)
check("tiro destroi caca, pontua e baixa a cota",
      sim2.var("_kills_count") >= 1 and sim2.varu("_score") >= 100
      and sim2.var("_quota_left") < quota0
      and sim2.var("_shots_fired") >= 1,
      "abates=%d pontos=%d restam %d->%d tiros=%d" %
      (sim2.var("_kills_count"), sim2.varu("_score"), quota0,
       sim2.var("_quota_left"), sim2.var("_shots_fired")))

# ---------- cenario 3: escudo protege; sem escudo, setor vencido
sim3 = start_keyboard()
core0 = sim3.var("_core_hp")
moved = poke_ship(sim3, 58 << 3, 130 << 3)
sim3.hold(5, 0x02, 1.0)
sim3.run(0.4)
check("com escudo, tiro no nucleo nao fere a fortaleza",
      moved and sim3.var("_core_hp") == core0
      and sim3.var("_shield_hits") >= 1,
      "nucleo %d->%d acertos no escudo=%d" %
      (core0, sim3.var("_core_hp"), sim3.var("_shield_hits")))
sim3.poke("_quota_left", 0)
for i in range(3):
    sim3.poke_at("_module_on", i, 0)
sim3.run(0.4)
check("sem cacas nem modulos, o escudo cai",
      sim3.var("_shield_on") == 0,
      "escudo=%d" % sim3.var("_shield_on"))
sim3.poke("_core_hp", 2)
poke_ship(sim3, 58 << 3, 130 << 3)
sim3.hold(5, 0x02, 1.2)
sim3.run(8)                           # explosao + briefing setor 2
check("nucleo destruido vence o setor e avanca para o setor 2",
      sim3.var("_sectors_cleared") == 1
      and sim3.var("_sector_no") == 2
      and sim3.var("_core_hits") >= 2
      and sim3.varu("_score") >= 1000,
      "setores=%d setor=%d acertos=%d pontos=%d" %
      (sim3.var("_sectors_cleared"), sim3.var("_sector_no"),
       sim3.var("_core_hits"), sim3.varu("_score")))

# ---------- cenario 4: construtor acopla modulo
sim4 = start_keyboard()
if "_builder_x8" in symbols:
    def sample4(sm):
        sm.poke("_builder_on", 1)
        sm.poke("_builder_x8", 58 << 3)
        sm.poke("_builder_y8", 90 << 3)
    sim4.run(0.2, sample=sample4)
sim4.run(1.5)
check("construtor acopla modulo na fortaleza",
      sim4.var("_dockings_count") >= 1
      and sim4.var("_docked_count") >= 1,
      "acoplagens=%d modulos=%d" %
      (sim4.var("_dockings_count"), sim4.var("_docked_count")))

# ---------- cenario 5: colisao destroi a nave e renasce
sim5 = start_keyboard()
sim5.poke("_invuln", 0)
poke_enemy(sim5, 0, 58, 168, sec=0.4)
sim5.run(3)
check("colisao com caca destroi a nave e renasce com 2 vidas",
      sim5.var("_lives") == 2 and sim5.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" %
      (sim5.var("_lives"), sim5.var("_deaths_count")))

# ---------- cenario 6: game over e recomeco
sim6 = start_keyboard()
sim6.poke("_lives", 1)
sim6.poke("_invuln", 0)
poke_enemy(sim6, 0, 58, 168, sec=0.4)
sim6.run(3)
check("perder a ultima vida encerra o jogo",
      sim6.var("_lives") == 0 and sim6.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" %
      (sim6.var("_lives"), sim6.var("_deaths_count")))
sim6.press(5, 0x02)                     # M: volta ao titulo
sim6.run(3)                            # titulo redesenha
sim6.press(5, 0x02)                     # M: recomeca
sim6.run(7)
check("fogo apos o fim recomeca com 3 vidas no setor 1",
      sim6.var("_lives") == 3 and sim6.varu("_score") == 0
      and sim6.var("_sector_no") == 1,
      "vidas=%d pontos=%d setor=%d" %
      (sim6.var("_lives"), sim6.varu("_score"),
       sim6.var("_sector_no")))

# ---------- cenario 7: fogo do joystick comeca (modo joystick)
sim7 = Sim()
sim7.run(4)
sim7.press(1, 0x20)                     # fogo / tecla 9
sim7.run(7)
check("fogo comeca no modo joystick",
      sim7.var("_control_joystick_mode") == 1
      and sim7.var("_lives") == 3)
x0 = sim7.var("_ship_x")
sim7.hold(1, 0x10, 0.5)                 # joystick direita
check("joystick direita move a nave",
      sim7.var("_ship_x") >= x0 + 6,
      "ship_x %d -> %d" % (x0, sim7.var("_ship_x")))
sim7.run(0.8)
y0 = sim7.var("_ship_y")
sim7.hold(1, 0x04, 0.5)                 # joystick baixo (bit Q)
check("joystick baixo desce no modo joystick (Q nao cancela)",
      sim7.var("_ship_y") > y0 and sim7.var("_facing_dir") == 4,
      "ship_y %d -> %d dir=%d" %
      (y0, sim7.var("_ship_y"), sim7.var("_facing_dir")))
shots0 = sim7.var("_shots_fired")
sim7.hold(1, 0x20, 0.5)                 # fogo atira
check("fogo do joystick atira",
      sim7.var("_shots_fired") > shots0,
      "tiros %d -> %d" % (shots0, sim7.var("_shots_fired")))
check("nao travou (halted=False)", not sim7.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
