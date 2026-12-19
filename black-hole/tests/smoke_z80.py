#!/usr/bin/env python3
"""Smoke test do binario do BLACK HOLE num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): 3 vidas/energia cheia/nivel 1,
     gravidade puxa p/ o buraco, propulsao Q/A/O/P com inercia,
     M atira, inimigos nascem.
  2. tiro destroi drone; resgate de capsula da energia/bonus e
     a 4a sobe o nivel; buraco devora inimigo (bonus) e capsula
     (perdida); sem energia nao ha propulsao.
  3. cair no buraco perde vida e renasce; colisao idem.
  4. fogo do joystick comeca (modo joystick): direcoes e tiro.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "black-hole"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/black-hole-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_ship_x", "_ship_y", "_ship_sx", "_ship_sy",
             "_ship_vx", "_ship_vy", "_score", "_lives", "_level",
             "_energy", "_kills_count", "_hole_kills",
             "_deaths_count", "_shots_fired", "_capsules_got",
             "_capsules_lost", "_enemy_alive", "_capsule_on",
             "_capsule_x", "_capsule_y", "_enemy_x", "_enemy_y",
             "_enemy_on", "_control_joystick_mode", "_ticks"):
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
    def sample(s):
        for name, value in values.items():
            if isinstance(value, tuple):
                s.poke(name, value[0], value[1])
            else:
                s.poke(name, value)
    sim.run(sec, sample=sample)


def start_keyboard():
    sim = Sim()
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim


def ship_to(sim, x, y):
    """Teleporta a nave (centro em x,y) parada, via subpixel."""
    sim.poke("_ship_sx", (x - 64) * 256)
    sim.poke("_ship_sy", (y - 104) * 256)
    sim.poke("_ship_vx", 0)
    sim.poke("_ship_vy", 0)


# ---------- cenario 1: titulo, M comeca, inercia e gravidade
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
check("titulo desenhado (espaco azul, anel vermelho, amarelo)",
      sim.colors()[2] > 12000 and sim.colors()[3] > 300
      and sim.colors()[1] > 500,
      str(sim.colors()))
check("nucleo do buraco e vazio azul cercado de aneis",
      sim.pixel(64, 104) == 2 and sim.pixel(64, 104 - 13) == 3
      and sim.pixel(64, 104 - 10) == 1,
      "centro=%d anel_ext=%d anel_int=%d" % (
          sim.pixel(64, 104), sim.pixel(64, 91), sim.pixel(64, 94)))
save_images(sim, "/tmp/black-hole-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: 3 vidas, energia cheia, nivel 1",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_lives") == 3 and sim.var("_level") == 1
      and sim.var("_energy") > 1400,
      "vidas=%d energia=%d nivel=%d" % (sim.var("_lives"),
      sim.var("_energy"), sim.var("_level")))
check("arena CG6 desenhada (azul dominante + HUD verde + anel)",
      sim.colors()[2] > 15000 and sim.colors()[0] > 1000
      and sim.colors()[3] > 200,
      str(sim.colors()))
# gravidade pura: nave parada a esquerda do buraco e puxada p/ ele
ship_to(sim, 20, 104)
sim.poke("_invuln", 300)
sim.run(1.0)
check("gravidade puxa a nave para o buraco",
      sim.var("_ship_vx") > 100 and sim.var("_ship_x") > 16,
      "vx=%d ship_x=%d" % (sim.var("_ship_vx"), sim.var("_ship_x")))
# propulsao + inercia: acelera p/ cima, solta e continua subindo
ship_to(sim, 20, 40)
sim.poke("_invuln", 300)
sim.hold(1, 0x04, 0.5)                  # Q propulsao p/ cima
vy_after = sim.var("_ship_vy")
y_after = sim.var("_ship_y")
sim.run(0.5)                            # sem tecla: inercia
check("Q acelera e a inercia mantem o embalo ao soltar",
      vy_after < -150 and sim.var("_ship_y") < y_after - 2,
      "vy=%d ship_y %d -> %d" % (vy_after, y_after,
      sim.var("_ship_y")))
# propulsao nas outras direcoes
ship_to(sim, 100, 40)
sim.poke("_invuln", 300)
sim.hold(1, 0x01, 0.5)                  # A desce
check("A acelera para baixo", sim.var("_ship_vy") > 150,
      "vy=%d" % sim.var("_ship_vy"))
ship_to(sim, 100, 40)
sim.poke("_invuln", 300)
sim.hold(7, 0x02, 0.5)                  # O esquerda
check("O acelera para a esquerda", sim.var("_ship_vx") < -150,
      "vx=%d" % sim.var("_ship_vx"))
ship_to(sim, 28, 40)
sim.poke("_invuln", 300)
sim.hold(0, 0x04, 0.5)                  # P direita
check("P acelera para a direita", sim.var("_ship_vx") > 150,
      "vx=%d" % sim.var("_ship_vx"))
shots0 = sim.var("_shots_fired")
sim.hold(5, 0x02, 0.6)                  # M atira
check("M atira na direcao da propulsao",
      sim.var("_shots_fired") > shots0,
      "tiros=%d" % sim.var("_shots_fired"))
max_en = [0]
sim.poke("_invuln", 900)
sim.run(3, sample=lambda s: max_en.__setitem__(
    0, max(max_en[0], s.var("_enemy_alive"))))
check("inimigos nascem na arena", max_en[0] >= 1,
      "max vivos=%d" % max_en[0])
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: melhor quadro de uma janela (com capsula forcada)
ship_to(sim, 24, 52)
sim.poke("_ship_vx", 260)
sim.poke("_capsule_on", 1)
sim.poke("_capsule_sx", (100 - 64) * 256)
sim.poke("_capsule_sy", (150 - 104) * 256)
sim.poke("_capsule_vx", -120)
sim.poke("_capsule_vy", -160)
best = (0, None)
for _ in range(40):
    sim.poke("_invuln", 900)
    if not sim.var("_capsule_on"):
        sim.poke("_capsule_on", 1)
        sim.poke("_capsule_sx", (100 - 64) * 256)
        sim.poke("_capsule_sy", (150 - 104) * 256)
        sim.poke("_capsule_vx", -120)
        sim.poke("_capsule_vy", -160)
    sim.run(0.1)
    if sim.var("_lives") < 3:
        break
    # so quadros com a nave visivel (fora do pisca da invulnerab.)
    if sim.pixel(sim.var("_ship_x") + 6,
                 sim.var("_ship_y") + 4) not in (0, 1):
        continue
    score_frame = (sim.var("_enemy_alive") * 1000
                   + sim.colors()[3] * 2 + sim.colors()[1])
    if score_frame > best[0]:
        best = (score_frame, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: tiro, resgate, nivel, buraco devora
sim2 = start_keyboard()
ship_to(sim2, 24, 40)
sim2.poke("_face_x", 1)
sim2.poke("_face_y", 0)
kills0 = sim2.var("_kills_count")
score0 = sim2.varu("_score")


def hold_enemy(s):
    ship_to(s, 24, 40)
    s.poke("_face_x", 1)
    s.poke("_face_y", 0)
    s.poke("_invuln", 300)
    s.poke("_enemy_on", 1, 0)
    s.poke("_enemy_hp", 1, 0)
    s.poke("_enemy_hunter", 0, 0)
    s.poke("_enemy_sx", (62 - 64) * 256, 0)
    s.poke("_enemy_sy", (40 - 104) * 256, 0)
    s.poke("_enemy_vx", 0, 0)
    s.poke("_enemy_vy", 0, 0)


sim2.pressed[5] = 0x02                  # M atirando p/ direita
sim2.run(1.2, sample=hold_enemy)
sim2.pressed[5] = 0
sim2.run(0.3)
check("tiro destroi drone e pontua",
      sim2.var("_kills_count") > kills0
      and sim2.varu("_score") >= score0 + 150,
      "destruidos=%d pontos %d->%d" % (sim2.var("_kills_count"),
      score0, sim2.varu("_score")))
# resgate de capsula: energia e bonus; 4a capsula sobe o nivel
ship_to(sim2, 24, 40)
sim2.poke("_energy", 500)
sim2.poke("_capsules_got", 3)
def hold_capsule(s):
    ship_to(s, 24, 40)
    s.poke("_invuln", 300)
    if s.var("_capsules_got") == 3:
        s.poke("_capsule_on", 1)
        s.poke("_capsule_sx", (24 - 64) * 256)
        s.poke("_capsule_sy", (40 - 104) * 256)
        s.poke("_capsule_vx", 0)
        s.poke("_capsule_vy", 0)


sim2.run(0.4, sample=hold_capsule)
sim2.run(0.3)
check("resgatar capsula da energia, bonus e sobe o nivel",
      sim2.var("_capsules_got") == 4 and sim2.var("_energy") > 800
      and sim2.var("_level") == 2,
      "caps=%d energia=%d nivel=%d" % (sim2.var("_capsules_got"),
      sim2.var("_energy"), sim2.var("_level")))
# inimigo jogado no buraco: devorado com bonus
score0 = sim2.varu("_score")
hole0 = sim2.var("_hole_kills")


def hold_doomed(s):
    s.poke("_invuln", 300)
    if s.var("_hole_kills") == hole0:
        s.poke("_enemy_on", 1, 0)
        s.poke("_enemy_sx", 0, 0)
        s.poke("_enemy_sy", 0, 0)
        s.poke("_enemy_vx", 0, 0)
        s.poke("_enemy_vy", 0, 0)


sim2.run(0.4, sample=hold_doomed)
check("buraco devora inimigo e da bonus",
      sim2.var("_hole_kills") >= 1
      and sim2.varu("_score") >= score0 + 100,
      "devorados=%d pontos %d->%d" % (sim2.var("_hole_kills"),
      score0, sim2.varu("_score")))
# capsula perdida no buraco
lost0 = sim2.var("_capsules_lost")


def hold_lost(s):
    s.poke("_invuln", 300)
    if s.var("_capsules_lost") == lost0:
        s.poke("_capsule_on", 1)
        s.poke("_capsule_sx", 0)
        s.poke("_capsule_sy", 0)
        s.poke("_capsule_vx", 0)
        s.poke("_capsule_vy", 0)


sim2.run(0.4, sample=hold_lost)
check("capsula que cai no buraco e perdida",
      sim2.var("_capsules_lost") >= 1,
      "perdidas=%d" % sim2.var("_capsules_lost"))
# energia zerada: sem propulsao (so a gravidade age)
ship_to(sim2, 12, 28)
sim2.poke("_energy", 0)
sim2.poke("_invuln", 300)
sim2.hold(0, 0x04, 0.5)                 # P sem energia
check("sem energia nao ha propulsao",
      sim2.var("_energy") == 0 and abs(sim2.var("_ship_vx")) < 200,
      "energia=%d vx=%d" % (sim2.var("_energy"),
      sim2.var("_ship_vx")))

# ---------- cenario 3: cair no buraco e colisao perdem vida
sim3 = start_keyboard()
ship_to(sim3, 64, 104)                  # direto no horizonte
sim3.poke("_invuln", 0)
sim3.run(2.5)
check("cair no buraco perde vida e renasce em orbita",
      sim3.var("_deaths_count") >= 1 and sim3.var("_lives") == 2
      and sim3.var("_ship_x") < 40,
      "mortes=%d vidas=%d pos=(%d,%d)" % (sim3.var("_deaths_count"),
      sim3.var("_lives"), sim3.var("_ship_x"), sim3.var("_ship_y")))


def hold_crash(s):
    ship_to(s, 24, 40)
    s.poke("_invuln", 0)
    s.poke("_enemy_on", 1, 0)
    s.poke("_enemy_sx", (24 - 64) * 256, 0)
    s.poke("_enemy_sy", (40 - 104) * 256, 0)
    s.poke("_enemy_vx", 0, 0)
    s.poke("_enemy_vy", 0, 0)


sim3.run(0.5, sample=hold_crash)
sim3.run(3)
check("colisao com inimigo perde vida",
      sim3.var("_deaths_count") >= 2 and sim3.var("_lives") == 1,
      "mortes=%d vidas=%d" % (sim3.var("_deaths_count"),
      sim3.var("_lives")))

# ---------- cenario 4: fogo do joystick comeca (modo joystick)
sim4 = Sim()
sim4.run(2)
sim4.press(1, 0x20)                     # fogo / tecla 9
sim4.run(0.5)
check("fogo comeca no modo joystick",
      sim4.var("_control_joystick_mode") == 1
      and sim4.var("_lives") == 3 and sim4.var("_energy") > 1400)
ship_to(sim4, 28, 40)
sim4.poke("_invuln", 300)
sim4.hold(1, 0x10, 0.5)                 # joystick direita
check("joystick direita acelera", sim4.var("_ship_vx") > 150,
      "vx=%d" % sim4.var("_ship_vx"))
ship_to(sim4, 28, 40)
sim4.poke("_invuln", 300)
sim4.hold(1, 0x02, 0.5)                 # joystick cima
check("joystick cima acelera p/ cima", sim4.var("_ship_vy") < -150,
      "vy=%d" % sim4.var("_ship_vy"))
ship_to(sim4, 28, 40)
sim4.poke("_invuln", 300)
sim4.hold(1, 0x04, 0.5)                 # joystick baixo (bit Q)
check("joystick baixo acelera p/ baixo no modo joystick",
      sim4.var("_ship_vy") > 150,
      "vy=%d" % sim4.var("_ship_vy"))
shots0 = sim4.var("_shots_fired")
sim4.hold(1, 0x20, 0.6)                 # fogo atira
check("fogo do joystick atira", sim4.var("_shots_fired") > shots0,
      "tiros=%d" % sim4.var("_shots_fired"))
check("nao travou (halted=False)", not sim4.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
