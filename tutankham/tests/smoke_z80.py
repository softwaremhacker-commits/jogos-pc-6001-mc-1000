#!/usr/bin/env python3
"""Smoke test do binario do TUTANKHAM num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): 3 vidas/fase 1/camara 0,
     P anda, Q sobe, A desce, O volta, M atira na horizontal.
  2. chave + porta divisoria: pega a chave, abre a porta,
     atravessa para o lado direito da camara.
  3. tesouro + saida: coleta tesouro e sai para a camara 1.
  4. tiro mata monstro que persegue (poke na frente do heroi).
  5. fogo do joystick comeca (modo joystick): direita, cima,
     baixo (bit Q) e fogo atira.
  6. contato com monstro perde vida e renasce; completar a
     camara 8 avanca para a fase 2 (mais rapida).
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "tutankham"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/tutankham-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_hero_x", "_hero_y", "_score", "_lives", "_chamber_no",
             "_fase", "_keys_held", "_treasures_found", "_kills",
             "_shots_fired", "_doors_opened", "_monsters_alive",
             "_bullet_active", "_invuln", "_key_x", "_key_y",
             "_door_x", "_door_y", "_tre_x", "_tre_y",
             "_mon_x", "_mon_y", "_mon_type",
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


def start_keyboard():
    sim = Sim()
    sim.run(3.5)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    sim.poke("_invuln", 30000)          # monstros nao atrapalham
    return sim


# ---------- cenario 1: titulo, M comeca, andar nos 4 sentidos, atirar
sim = Sim()
sim.run(3.5)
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
check("tela de titulo desenhada (pedra amarela + escuro azul)",
      sim.colors()[1] > 3000 and sim.colors()[2] > 8000,
      str(sim.colors()))
save_images(sim, "/tmp/tutankham-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
sim.poke("_invuln", 30000)
check("M comeca no modo teclado: 3 vidas, fase 1, camara 0",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_lives") == 3 and sim.var("_fase") == 1
      and sim.var("_chamber_no") == 0 and sim.var("_keys_held") == 0,
      "vidas=%d fase=%d camara=%d" % (sim.var("_lives"),
      sim.var("_fase"), sim.var("_chamber_no")))
check("camara CG6 desenhada (amarelo + azul + vermelho + verde)",
      sim.colors()[1] > 3000 and sim.colors()[2] > 5000
      and sim.colors()[3] > 300 and sim.colors()[0] > 50,
      str(sim.colors()))
x0, y0 = sim.var("_hero_x"), sim.var("_hero_y")
sim.hold(0, 0x04, 0.7)                  # P direita
check("P anda para a direita no corredor", sim.var("_hero_x") >= x0 + 8,
      "hero_x %d -> %d" % (x0, sim.var("_hero_x")))
sim.run(0.2)
y1 = sim.var("_hero_y")
sim.hold(1, 0x04, 0.7)                  # Q sobe (modo teclado)
check("Q sobe pelo corredor (sem cancelar)", sim.var("_hero_y") <= y1 - 8,
      "hero_y %d -> %d" % (y1, sim.var("_hero_y")))
sim.run(0.2)
y2 = sim.var("_hero_y")
sim.hold(1, 0x01, 0.7)                  # A desce
check("A desce pelo corredor", sim.var("_hero_y") >= y2 + 8,
      "hero_y %d -> %d" % (y2, sim.var("_hero_y")))
sim.run(0.2)
x1 = sim.var("_hero_x")
sim.hold(7, 0x02, 0.7)                  # O esquerda
check("O anda para a esquerda", sim.var("_hero_x") <= x1 - 8,
      "hero_x %d -> %d" % (x1, sim.var("_hero_x")))
shots0 = sim.var("_shots_fired")
sim.press(5, 0x02, 0.15)                # M atira
check("M atira (somente horizontal)", sim.var("_shots_fired") > shots0,
      "tiros=%d" % sim.var("_shots_fired"))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: camara 0 com heroi e monstros perseguindo
sim.poke("_invuln", 30000)
sim.run(3.5)
sim.poke("_hero_x", 24)
sim.poke("_hero_y", 93)
if sim.var("_monsters_alive") >= 1:
    sim.poke("_mon_x", 88)
    sim.poke("_mon_y", 93)
sim.run(0.3)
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
print("preview.png atualizado (monstros=%d)" % sim.var("_monsters_alive"))
check("monstros surgem e perseguem na camara",
      sim.var("_monsters_alive") >= 1,
      "monstros=%d" % sim.var("_monsters_alive"))

# ---------- cenario 2: chave, porta divisoria, atravessar
sim2 = start_keyboard()
sim2.poke("_hero_x", sim2.var("_key_x"))
sim2.poke("_hero_y", sim2.var("_key_y"))
sim2.run(0.5)
check("pega a chave da camara", sim2.var("_keys_held") == 1,
      "chaves=%d pontos=%d" % (sim2.var("_keys_held"),
      sim2.varu("_score")))
sim2.poke("_hero_x", sim2.var("_door_x") - 12)
sim2.poke("_hero_y", sim2.var("_door_y"))
sim2.run(0.5)
check("encostar com chave abre a porta divisoria",
      sim2.var("_doors_opened") == 1 and sim2.var("_keys_held") == 0,
      "portas=%d chaves=%d" % (sim2.var("_doors_opened"),
      sim2.var("_keys_held")))
sim2.hold(0, 0x04, 0.6)                 # P atravessa a divisoria
check("atravessa a porta para o lado direito",
      sim2.var("_hero_x") > sim2.var("_door_x") + 8,
      "hero_x=%d porta_x=%d" % (sim2.var("_hero_x"),
      sim2.var("_door_x")))

# ---------- cenario 3: tesouro e saida para a camara seguinte
sim3 = start_keyboard()
sim3.poke("_hero_x", sim3.var("_tre_x"))
sim3.poke("_hero_y", sim3.var("_tre_y"))
sim3.run(0.5)
check("coleta tesouro e pontua (gema = +500)",
      sim3.var("_treasures_found") == 1 and sim3.varu("_score") >= 500,
      "tesouros=%d pontos=%d" % (sim3.var("_treasures_found"),
      sim3.varu("_score")))
sim3.poke("_hero_x", 110)
sim3.poke("_hero_y", 93)
sim3.hold(0, 0x04, 0.8)                 # sai pela borda direita
check("sair pela direita leva a camara seguinte",
      sim3.var("_chamber_no") == 1 and sim3.var("_hero_x") < 40,
      "camara=%d hero_x=%d" % (sim3.var("_chamber_no"),
      sim3.var("_hero_x")))

# ---------- cenario 4: tiro horizontal mata monstro
sim4 = start_keyboard()
sim4.run(2.5)                           # espera surgir monstro
check("monstro surgiu para o teste de tiro",
      sim4.var("_monsters_alive") >= 1,
      "monstros=%d tipo=%d" % (sim4.var("_monsters_alive"),
      sim4.var("_mon_type")))
sim4.poke("_hero_x", 20)
sim4.poke("_hero_y", 93)
sim4.poke("_mon_x", 52)
sim4.poke("_mon_y", 93)
sim4.run(0.1)
sim4.hold(0, 0x04, 0.15)                # vira para a direita
sim4.run(0.2)
sim4.poke("_mon_x", sim4.var("_hero_x") + 34)
sim4.poke("_mon_y", sim4.var("_hero_y"))
sim4.press(5, 0x02, 0.12)               # M atira
sim4.run(1.0)
check("tiro horizontal mata o monstro e pontua",
      sim4.var("_kills") >= 1 and sim4.varu("_score") >= 100,
      "mortes=%d pontos=%d" % (sim4.var("_kills"),
      sim4.varu("_score")))

# ---------- cenario 5: fogo do joystick comeca (modo joystick)
sim5 = Sim()
sim5.run(3.5)
sim5.press(1, 0x20)                     # fogo / tecla 9
sim5.run(0.5)
sim5.poke("_invuln", 30000)
check("fogo comeca no modo joystick",
      sim5.var("_control_joystick_mode") == 1
      and sim5.var("_lives") == 3 and sim5.var("_fase") == 1)
x0 = sim5.var("_hero_x")
sim5.hold(1, 0x10, 0.7)                 # joystick direita
check("joystick direita anda", sim5.var("_hero_x") >= x0 + 8,
      "hero_x %d -> %d" % (x0, sim5.var("_hero_x")))
sim5.run(0.2)
y1 = sim5.var("_hero_y")
sim5.hold(1, 0x02, 0.7)                 # joystick cima
check("joystick cima sobe", sim5.var("_hero_y") <= y1 - 8,
      "hero_y %d -> %d" % (y1, sim5.var("_hero_y")))
sim5.run(0.2)
y2 = sim5.var("_hero_y")
sim5.hold(1, 0x04, 0.7)                 # joystick baixo (bit Q)
check("joystick baixo desce no modo joystick",
      sim5.var("_hero_y") >= y2 + 8,
      "hero_y %d -> %d" % (y2, sim5.var("_hero_y")))
shots0 = sim5.var("_shots_fired")
sim5.press(1, 0x20, 0.15)               # fogo atira
check("fogo do joystick atira", sim5.var("_shots_fired") > shots0,
      "tiros=%d" % sim5.var("_shots_fired"))
check("nao travou (halted=False)", not sim5.m.halted)

# ---------- cenario 6: morte por contato e avanco de fase
sim6 = start_keyboard()
sim6.run(2.5)
sim6.poke("_invuln", 0)
sim6.poke("_mon_x", sim6.var("_hero_x"))
sim6.poke("_mon_y", sim6.var("_hero_y"))
sim6.run(1.0)
check("contato com monstro perde vida e renasce na entrada",
      sim6.var("_lives") == 2 and sim6.var("_hero_x") < 40,
      "vidas=%d hero_x=%d" % (sim6.var("_lives"),
      sim6.var("_hero_x")))
sim6.poke("_invuln", 30000)
sim6.poke("_chamber_no", 7)             # ultima camara (saida trancada)
sim6.poke("_keys_held", 1)
sim6.poke("_hero_x", 104)
sim6.poke("_hero_y", 93)
sim6.run(0.3)
sim6.hold(0, 0x04, 1.5)                 # abre a saida e atravessa
check("completar a camara 8 avanca para a fase 2",
      sim6.var("_fase") == 2 and sim6.var("_chamber_no") == 0,
      "fase=%d camara=%d portas=%d" % (sim6.var("_fase"),
      sim6.var("_chamber_no"), sim6.var("_doors_opened")))

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
