#!/usr/bin/env python3
"""Smoke test do binario do SHAMUS num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): sala 1, mover O/P/Q/A, atirar.
  2. porta leste cruza para a sala seguinte.
  3. chave da sala 3: coleta e pontua.
  4. tiro destroi robo.
  5. grade do cofre barra sem chave e abre com chave.
  6. trofeu do cofre avanca de nivel.
  7. sombra aparece se demorar na sala.
  8. robo encostando tira vida.
  9. fogo do joystick comeca (modo joystick): mover e atirar.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "shamus"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/shamus-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_hero_x", "_hero_y", "_room_no", "_score", "_lives",
             "_keys_held", "_keys_found", "_robots_killed",
             "_shots_fired", "_shadow_on", "_level", "_bullet_on",
             "_facing", "_linger_frames", "_robot_x", "_robot_y",
             "_robot_alive", "_control_joystick_mode", "_ticks"):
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
    sim.run(0.5)
    return sim


# ---------- cenario 1: titulo, M comeca, mover nas 4 direcoes, atirar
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
check("tela de titulo desenhada (piso azul + paredes verdes)",
      sim.colors()[2] > 8000 and sim.colors()[0] > 1500,
      str(sim.colors()))
save_images(sim, "/tmp/shamus-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: sala 1, 3 vidas, nivel 1",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_room_no") == 0 and sim.var("_lives") == 3
      and sim.var("_level") == 1 and sim.var("_keys_held") == 0,
      "sala=%d vidas=%d nivel=%d" % (sim.var("_room_no"),
      sim.var("_lives"), sim.var("_level")))
check("sala CG6 desenhada (azul + verde + amarelo + vermelho)",
      sim.colors()[2] > 8000 and sim.colors()[0] > 1000
      and sim.colors()[1] > 200 and sim.colors()[3] > 300,
      str(sim.colors()))
x0, y0 = sim.var("_hero_x"), sim.var("_hero_y")
sim.hold(0, 0x04, 0.6)                  # P direita
check("P move para a direita e vira p/ direita",
      sim.var("_hero_x") >= x0 + 8 and sim.var("_facing") == 1,
      "hero_x %d -> %d" % (x0, sim.var("_hero_x")))
sim.hold(1, 0x04, 0.6)                  # Q sobe (modo teclado)
check("Q sobe sem cancelar (modo teclado)",
      sim.var("_hero_y") <= y0 - 8 and sim.var("_facing") == 0,
      "hero_y %d -> %d" % (y0, sim.var("_hero_y")))
sim.hold(1, 0x01, 0.6)                  # A desce
check("A desce de volta", sim.var("_hero_y") >= y0 - 10,
      "hero_y=%d" % sim.var("_hero_y"))
x1 = sim.var("_hero_x")
sim.hold(7, 0x02, 0.6)                  # O esquerda
check("O move para a esquerda", sim.var("_hero_x") <= x1 - 8,
      "hero_x %d -> %d" % (x1, sim.var("_hero_x")))
shots0 = sim.var("_shots_fired")
sim.press(5, 0x02, 0.2)                 # M atira
sim.run(0.3)
check("M atira na direcao encarada",
      sim.var("_shots_fired") > shots0,
      "tiros=%d" % sim.var("_shots_fired"))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: sala 6 (indice 5) com robos e a sombra
poke_hold(sim, {"_room_no": 5, "_hero_x": 24, "_hero_y": 98}, 0.2)
poke_hold(sim, {"_linger_frames": 10000}, 0.3)
sim.run(0.4)
best = (0, None)
for _ in range(20):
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

# ---------- cenario 2: porta entre salas (leste da sala 1 -> sala 2)
sim2 = start_keyboard()
poke_hold(sim2, {"_hero_x": 110, "_hero_y": 98}, 0.2)
sim2.hold(0, 0x04, 0.8)                 # P pela porta leste
check("cruza a porta leste para a sala seguinte",
      sim2.var("_room_no") == 1 and sim2.var("_hero_x") < 40,
      "sala=%d hero_x=%d" % (sim2.var("_room_no"),
      sim2.var("_hero_x")))

# ---------- cenario 3: chave da sala 3 (indice 2)
sim3 = start_keyboard()
poke_hold(sim3, {"_room_no": 2, "_hero_x": 60, "_hero_y": 98}, 0.3)
sim3.run(0.4)
check("pega a chave e pontua 250",
      sim3.var("_keys_held") == 1 and sim3.var("_keys_found") == 1
      and sim3.varu("_score") == 250,
      "chaves=%d pontos=%d" % (sim3.var("_keys_held"),
      sim3.varu("_score")))

# ---------- cenario 4: atirar e destruir um robo
sim4 = start_keyboard()
poke_hold(sim4, {"_hero_x": 20, "_hero_y": 98, "_facing": 1}, 0.2)

def hold_robot(s):
    poke_arr(s, "_robot_x", 0, 44)
    poke_arr(s, "_robot_y", 0, 96)

sim4.run(0.2, sample=hold_robot)
sim4.pressed[5] = 0x02                  # M atira p/ direita
sim4.run(0.25, sample=hold_robot)
sim4.pressed[5] = 0
sim4.run(0.8, sample=hold_robot)
check("tiro destroi o robo (+100)",
      sim4.var("_robots_killed") >= 1
      and var_arr(sim4, "_robot_alive", 0) == 0,
      "robos=%d pontos=%d" % (sim4.var("_robots_killed"),
      sim4.varu("_score")))

# ---------- cenario 5: porta gradeada do cofre (14 -> 15)
sim5 = start_keyboard()
poke_hold(sim5, {"_room_no": 14, "_hero_x": 110, "_hero_y": 98,
                 "_keys_held": 0}, 0.2)
sim5.hold(0, 0x04, 0.8)
check("sem chave a grade do cofre barra",
      sim5.var("_room_no") == 14,
      "sala=%d hero_x=%d" % (sim5.var("_room_no"),
      sim5.var("_hero_x")))
poke_hold(sim5, {"_keys_held": 1}, 0.15)
sim5.hold(0, 0x04, 0.8)
check("com chave abre o cofre e consome a chave",
      sim5.var("_room_no") == 15 and sim5.var("_keys_held") == 0,
      "sala=%d chaves=%d" % (sim5.var("_room_no"),
      sim5.var("_keys_held")))

# ---------- cenario 6: trofeu do cofre avanca de nivel
sim6 = start_keyboard()
poke_hold(sim6, {"_room_no": 15, "_hero_x": 60, "_hero_y": 98}, 0.1)
sim6.poke("_room_no", 0)                # desfaz o poke durante o banner
sim6.poke("_hero_x", 16)
sim6.run(3.5)
check("trofeu completa o nivel e volta a sala 1",
      sim6.var("_level") == 2 and sim6.var("_room_no") == 0
      and sim6.varu("_score") >= 1000,
      "nivel=%d sala=%d pontos=%d" % (sim6.var("_level"),
      sim6.var("_room_no"), sim6.varu("_score")))

# ---------- cenario 7: a sombra aparece se demorar na sala
sim7 = start_keyboard()
poke_hold(sim7, {"_linger_frames": 10000}, 0.4)
sim7.run(0.3)
check("sombra perseguidora aparece apos demorar",
      sim7.var("_shadow_on") == 1,
      "sombra=%d" % sim7.var("_shadow_on"))

# ---------- cenario 8: robo encostando tira vida
sim8 = start_keyboard()
sim8.run(2.5)                           # passa a invulnerabilidade

def hold_robot_on_hero(s):
    poke_arr(s, "_robot_x", 0, s.var("_hero_x"))
    poke_arr(s, "_robot_y", 0, s.var("_hero_y"))
    poke_arr(s, "_robot_alive", 0, 1)

sim8.run(0.6, sample=hold_robot_on_hero)
sim8.run(3)
check("robo encostando perde vida e renasce na sala 1",
      sim8.var("_lives") == 2 and sim8.var("_room_no") == 0,
      "vidas=%d sala=%d" % (sim8.var("_lives"),
      sim8.var("_room_no")))

# ---------- cenario 9: fogo do joystick comeca (modo joystick)
sim9 = Sim()
sim9.run(2)
sim9.press(1, 0x20)                     # fogo / tecla 9
sim9.run(0.5)
check("fogo comeca no modo joystick",
      sim9.var("_control_joystick_mode") == 1
      and sim9.var("_lives") == 3 and sim9.var("_room_no") == 0)
x0 = sim9.var("_hero_x")
sim9.hold(1, 0x10, 0.6)                 # joystick direita
check("joystick direita move", sim9.var("_hero_x") >= x0 + 8,
      "hero_x %d -> %d" % (x0, sim9.var("_hero_x")))
y0 = sim9.var("_hero_y")
sim9.hold(1, 0x04, 0.6)                 # joystick baixo (bit Q)
check("joystick baixo desce no modo joystick",
      sim9.var("_hero_y") >= y0 + 8,
      "hero_y %d -> %d" % (y0, sim9.var("_hero_y")))
shots0 = sim9.var("_shots_fired")
sim9.press(1, 0x20, 0.2)                # fogo atira
sim9.run(0.3)
check("fogo do joystick atira", sim9.var("_shots_fired") > shots0,
      "tiros=%d" % sim9.var("_shots_fired"))
check("nao travou (halted=False)", not sim9.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
