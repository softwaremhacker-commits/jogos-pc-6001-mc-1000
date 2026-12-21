#!/usr/bin/env python3
"""Smoke test do binario do POWERED KNIGHT num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): mover nas 4 direcoes.
  2. espada mata monstro e pontua.
  3. gema pontua; chave destranca e porta troca de sala.
  4. encostar em monstro tira energia; sem energia perde vida.
  5. sair das 4 salas sobe o nivel.
  6. game over e recomeco.
  7. fogo do joystick comeca (modo joystick): direita, baixo, espada.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "powered-knight"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/powered-knight-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_hero_x", "_hero_y", "_screen_no", "_level_no",
             "_score", "_lives", "_hero_state", "_swings_count",
             "_kills_count", "_deaths_count", "_screens_cleared",
             "_gems_found", "_keys_found", "_has_key",
             "_power_level", "_energy", "_hazard_speed",
             "_mon_x", "_mon_y", "_mon_on", "_mon_hp", "_invuln",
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

    def poke_arr(self, name, idx, value):
        addr = symbols[name] + idx * 2
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def var_arr(self, name, idx):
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


# ---------- cenario 1: titulo, M comeca, mover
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
check("tela de titulo desenhada (4 cores)",
      sim.colors()[0] > 200 and sim.colors()[1] > 800
      and sim.colors()[2] > 4000 and sim.colors()[3] > 800,
      str(sim.colors()))
save_images(sim, "/tmp/powered-knight-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: 0 pts, 3 vidas, sala 1, nivel 1",
      sim.var("_control_joystick_mode") == 0
      and sim.varu("_score") == 0 and sim.var("_lives") == 3
      and sim.var("_screen_no") == 0 and sim.var("_level_no") == 1
      and sim.var("_energy") == 5 and sim.var("_power_level") == 1,
      "pontos=%d vidas=%d" % (sim.varu("_score"), sim.var("_lives")))
check("sala CG6 desenhada (4 cores presentes)",
      sim.colors()[0] > 200 and sim.colors()[1] > 300
      and sim.colors()[2] > 4000 and sim.colors()[3] > 1500,
      str(sim.colors()))
poke_hold(sim, {"_invuln": 600}, 0.1)
x0, y0 = sim.var("_hero_x"), sim.var("_hero_y")
sim.hold(0, 0x04, 0.6)                  # P direita
check("P move para a direita", sim.var("_hero_x") >= x0 + 8,
      "hero_x %d -> %d" % (x0, sim.var("_hero_x")))
sim.run(0.2)
x1 = sim.var("_hero_x")
sim.hold(7, 0x02, 0.6)                  # O esquerda
check("O move para a esquerda", sim.var("_hero_x") <= x1 - 8,
      "hero_x %d -> %d" % (x1, sim.var("_hero_x")))
sim.run(0.2)
poke_hold(sim, {"_hero_x": 58, "_hero_y": 140, "_invuln": 600}, 0.1)
sim.hold(1, 0x04, 0.6)                  # Q sobe (teclado)
check("Q sobe no modo teclado sem cancelar",
      sim.var("_hero_y") <= 140 - 8, "hero_y=%d" % sim.var("_hero_y"))
sim.run(0.2)
y1 = sim.var("_hero_y")
sim.hold(1, 0x01, 0.6)                  # A desce
check("A desce no modo teclado", sim.var("_hero_y") >= y1 + 8,
      "hero_y %d -> %d" % (y1, sim.var("_hero_y")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: cavaleiro no meio da sala 1
poke_hold(sim, {"_hero_x": 58, "_hero_y": 100, "_invuln": 3}, 0.2)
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

# ---------- cenario 2: espada mata monstro
sim2 = start_keyboard()
poke_hold(sim2, {"_hero_x": 40, "_hero_y": 96, "_invuln": 600}, 0.1)
sim2.hold(0, 0x04, 0.15)                # olha para a direita
sim2.run(0.2)
hx, hy = sim2.var("_hero_x"), sim2.var("_hero_y")


def place_mon(s):
    s.poke_arr("_mon_x", 0, hx + 14)
    s.poke_arr("_mon_y", 0, hy)
    s.poke_arr("_mon_on", 0, 1)
    s.poke_arr("_mon_hp", 0, 1)
    s.poke("_invuln", 600)


sim2.run(0.15, sample=place_mon)
sim2.pressed[5] = 0x02                  # M: golpe de espada
sim2.run(0.3, sample=place_mon)
sim2.pressed[5] = 0
sim2.run(0.5)
check("espada mata o monstro e pontua (+100)",
      sim2.var("_swings_count") >= 1 and sim2.var("_kills_count") >= 1
      and sim2.varu("_score") >= 100,
      "golpes=%d mortes=%d pontos=%d" % (sim2.var("_swings_count"),
      sim2.var("_kills_count"), sim2.varu("_score")))

# ---------- cenario 3: gema, chave e porta
sim3 = start_keyboard()
poke_hold(sim3, {"_hero_x": 12, "_hero_y": 24, "_invuln": 600}, 0.25)
sim3.run(0.5)
check("gema de poder pontua (+200)",
      sim3.var("_gems_found") == 1 and sim3.varu("_score") >= 200,
      "gemas=%d pontos=%d" % (sim3.var("_gems_found"),
      sim3.varu("_score")))
poke_hold(sim3, {"_hero_x": 58, "_hero_y": 24, "_invuln": 600}, 0.25)
sim3.run(0.5)
check("chave pega (+150) e destranca a porta",
      sim3.var("_keys_found") == 1 and sim3.var("_has_key") == 1,
      "chaves=%d tem=%d" % (sim3.var("_keys_found"),
      sim3.var("_has_key")))
poke_hold(sim3, {"_hero_x": 58, "_hero_y": 20, "_invuln": 600}, 0.1)
sim3.hold(1, 0x04, 0.8)                 # Q sobe pela porta
sim3.run(0.5)
check("porta com chave troca para a sala 2 (+500)",
      sim3.var("_screen_no") == 1
      and sim3.var("_screens_cleared") == 1
      and sim3.varu("_score") >= 850,
      "sala=%d vencidas=%d pontos=%d" % (sim3.var("_screen_no"),
      sim3.var("_screens_cleared"), sim3.varu("_score")))

# ---------- cenario 4: monstro tira energia e vida
sim4 = start_keyboard()
poke_hold(sim4, {"_hero_x": 58, "_hero_y": 96, "_invuln": 0,
                 "_energy": 5}, 0.1)


def touch_mon(s):
    s.poke_arr("_mon_x", 0, 58)
    s.poke_arr("_mon_y", 0, 96)
    s.poke_arr("_mon_on", 0, 1)


sim4.run(0.4, sample=touch_mon)
sim4.run(0.3)
check("encostar em monstro tira energia sem tirar vida",
      sim4.var("_energy") == 4 and sim4.var("_lives") == 3,
      "energia=%d vidas=%d" % (sim4.var("_energy"),
      sim4.var("_lives")))
sim4.poke("_energy", 1)
sim4.poke("_invuln", 0)
sim4.run(0.6, sample=touch_mon)
sim4.run(0.5)
check("sem energia perde vida e renasce na sala",
      sim4.var("_lives") == 2 and sim4.var("_deaths_count") == 1
      and sim4.var("_energy") == 5,
      "vidas=%d mortes=%d energia=%d" % (sim4.var("_lives"),
      sim4.var("_deaths_count"), sim4.var("_energy")))

# ---------- cenario 5: 4 salas sobem o nivel
sim5 = start_keyboard()
speed1 = sim5.var("_hazard_speed")
for room in range(4):
    poke_hold(sim5, {"_has_key": 1, "_hero_x": 58, "_hero_y": 20,
                     "_invuln": 600}, 0.1)
    sim5.hold(1, 0x04, 0.8)
    sim5.run(0.5)
check("sair das 4 salas volta a sala 1 no nivel 2, mais rapido",
      sim5.var("_screen_no") == 0 and sim5.var("_level_no") == 2
      and sim5.var("_screens_cleared") == 4
      and sim5.var("_hazard_speed") > speed1,
      "sala=%d nivel=%d velocidade %d -> %d" % (sim5.var("_screen_no"),
      sim5.var("_level_no"), speed1, sim5.var("_hazard_speed")))

# ---------- cenario 6: game over e recomeco
sim6 = start_keyboard()
poke_hold(sim6, {"_lives": 1, "_energy": 1, "_invuln": 0,
                 "_hero_x": 58, "_hero_y": 96}, 0.1)
sim6.run(0.8, sample=touch_mon)
sim6.run(1)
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
sim7.run(2)
sim7.press(1, 0x20)                     # fogo / tecla 9
sim7.run(0.5)
check("fogo comeca no modo joystick",
      sim7.var("_control_joystick_mode") == 1
      and sim7.var("_lives") == 3)
poke_hold(sim7, {"_invuln": 600}, 0.1)
x0 = sim7.var("_hero_x")
sim7.hold(1, 0x10, 0.6)                 # joystick direita
check("joystick direita move", sim7.var("_hero_x") >= x0 + 8,
      "hero_x %d -> %d" % (x0, sim7.var("_hero_x")))
sim7.run(0.2)
poke_hold(sim7, {"_hero_x": 58, "_hero_y": 96, "_invuln": 600}, 0.1)
sim7.hold(1, 0x04, 0.6)                 # joystick baixo (bit Q)
check("joystick baixo desce no modo joystick",
      sim7.var("_hero_y") >= 96 + 8, "hero_y=%d" % sim7.var("_hero_y"))
sim7.run(0.2)
swings0 = sim7.var("_swings_count")
sim7.press(1, 0x20, 0.2)                # fogo: espada
sim7.run(0.5)
check("fogo do joystick golpeia com a espada",
      sim7.var("_swings_count") > swings0,
      "golpes=%d" % sim7.var("_swings_count"))
check("nao travou (halted=False)", not sim7.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
