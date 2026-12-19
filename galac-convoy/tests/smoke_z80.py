#!/usr/bin/env python3
"""Smoke test do binario do GALAC CONVOY num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): onda 1, 5 cargueiros, comboio
     avanca, O/P/Q/A movem a escolta, M atira.
  2. tiro abate atacante posicionado acima da escolta (+100).
  3. atacante em mergulho sobre o cargueiro destroi a carga.
  4. comboio inteiro sai a salvo: bonus e onda 2.
  5. comboio inteiro perdido: perde vida e repete a onda.
  6. fogo do joystick comeca (modo joystick): move e atira.
  7. colisao destroi a escolta: perde vida e renasce.
  8. sem vidas: fim de jogo e volta ao titulo.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "galac-convoy"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/galac-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_player_x", "_player_y", "_score", "_lives",
             "_wave", "_cargo_alive", "_cargo_saved", "_kills",
             "_shots_fired", "_convoy_lead_x", "_cargo_x",
             "_cargo_state", "_atk_x", "_atk_y", "_atk_state",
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


def var8(sim, name, off=0):
    return sim.m.memory[symbols[name] + off]


def poke8(sim, name, off, value):
    sim.m.memory[symbols[name] + off] = value & 0xFF


def poke16(sim, name, off, value):
    addr = symbols[name] + off * 2
    sim.m.memory[addr] = value & 0xFF
    sim.m.memory[addr + 1] = (value >> 8) & 0xFF


def var16(sim, name, off=0):
    addr = symbols[name] + off * 2
    value = sim.m.memory[addr] | (sim.m.memory[addr + 1] << 8)
    return value - 0x10000 if value & 0x8000 else value


def start_keyboard():
    sim = Sim()
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(2.2)                        # faixa "ONDA 01"
    return sim


# ---------- cenario 1: titulo e partida no teclado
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
check("titulo desenhado (espaco azul + comboio amarelo)",
      sim.colors()[2] > 12000 and sim.colors()[1] > 400,
      str(sim.colors()))
save_images(sim, "/tmp/galac-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(2.2)
check("M comeca no modo teclado: onda 1, 3 vidas, 5 cargueiros",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_wave") == 1 and sim.var("_lives") == 3
      and sim.var("_cargo_alive") == 5
      and sim.varu("_score") == 0,
      "onda=%d vidas=%d carga=%d" % (sim.var("_wave"),
      sim.var("_lives"), sim.var("_cargo_alive")))
lead0 = sim.var("_convoy_lead_x")
sim.run(1.5)
check("comboio atravessa a tela (frente avanca)",
      sim.var("_convoy_lead_x") >= lead0 + 8,
      "lead %d -> %d" % (lead0, sim.var("_convoy_lead_x")))
x0, y0 = sim.var("_player_x"), sim.var("_player_y")
sim.hold(0, 0x04, 0.5)                  # P direita
check("P move a escolta p/ direita", sim.var("_player_x") >= x0 + 8,
      "x %d -> %d" % (x0, sim.var("_player_x")))
x1 = sim.var("_player_x")
sim.hold(7, 0x02, 0.5)                  # O esquerda
check("O move a escolta p/ esquerda", sim.var("_player_x") <= x1 - 8,
      "x %d -> %d" % (x1, sim.var("_player_x")))
sim.hold(1, 0x04, 0.4)                  # Q sobe (modo teclado)
check("Q sobe sem cancelar", sim.var("_player_y") <= y0 - 8,
      "y %d -> %d" % (y0, sim.var("_player_y")))
y1 = sim.var("_player_y")
sim.hold(1, 0x01, 0.4)                  # A desce
check("A desce a escolta", sim.var("_player_y") >= y1 + 4,
      "y %d -> %d" % (y1, sim.var("_player_y")))
shots0 = sim.var("_shots_fired")
sim.hold(5, 0x02, 0.8)                  # M atira
check("M atira (tiros disparados)", sim.var("_shots_fired") > shots0,
      "tiros=%d" % sim.var("_shots_fired"))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: comboio na tela com atacantes
sim.run(2.5)
best = (0, None)
for _ in range(30):
    sim.run(0.05)
    c = sim.colors()
    if c[1] + c[3] > best[0]:
        best = (c[1] + c[3], bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado (lead=%d carga=%d vidas=%d)"
      % (sim.var("_convoy_lead_x"), sim.var("_cargo_alive"),
         sim.var("_lives")))

# ---------- cenario 2: abater atacante pontua
sim2 = start_keyboard()
px, py = sim2.var("_player_x"), sim2.var("_player_y")


def hold_attacker_above(s):
    poke8(s, "_atk_state", 0, 2)
    poke8(s, "_atk_x", 0, px)
    poke8(s, "_atk_y", 0, py - 44)


sim2.pressed[5] = 0x02                  # M atirando
sim2.run(1.6, sample=hold_attacker_above)
sim2.pressed[5] = 0
sim2.run(0.3)
check("tiro abate atacante e pontua 100",
      sim2.var("_kills") >= 1 and sim2.varu("_score") >= 100,
      "abates=%d pontos=%d" % (sim2.var("_kills"),
      sim2.varu("_score")))

# ---------- cenario 3: atacante mergulha e destroi cargueiro
sim3 = start_keyboard()
poke16(sim3, "_cargo_x", 0, 60)
sim3.run(0.2)


def hold_attacker_on_cargo(s):
    poke8(s, "_atk_state", 0, 2)
    poke8(s, "_atk_x", 0, var16(s, "_cargo_x", 0))
    poke8(s, "_atk_y", 0, 54)


sim3.run(0.6, sample=hold_attacker_on_cargo)
sim3.run(0.3)
check("mergulho no cargueiro destroi a carga",
      var16(sim3, "_cargo_state", 0) == 2
      and sim3.var("_cargo_alive") == 4,
      "estado=%d carga=%d" % (var16(sim3, "_cargo_state", 0),
      sim3.var("_cargo_alive")))

# ---------- cenario 4: comboio sai a salvo, bonus e onda seguinte
sim4 = start_keyboard()
for i, cx in enumerate((127, 125, 123, 121, 119)):
    poke16(sim4, "_cargo_x", i, cx)


def suppress_attackers(s):
    for i in range(6):
        poke8(s, "_atk_state", i, 0)


sim4.run(4.0, sample=suppress_attackers)
check("cargas salvas pontuam, bonus de onda limpa, onda 2",
      sim4.var("_cargo_saved") == 5 and sim4.var("_wave") == 2
      and sim4.varu("_score") >= 1500
      and sim4.var("_cargo_alive") == 5,
      "salvas=%d onda=%d pontos=%d" % (sim4.var("_cargo_saved"),
      sim4.var("_wave"), sim4.varu("_score")))

# ---------- cenario 5: comboio inteiro perdido custa vida
sim5 = start_keyboard()
for i in range(5):
    poke16(sim5, "_cargo_state", i, 2)
sim5.run(3.5)
check("comboio perdido: perde vida e repete a onda",
      sim5.var("_lives") == 2 and sim5.var("_wave") == 1
      and sim5.var("_cargo_alive") == 5,
      "vidas=%d onda=%d carga=%d" % (sim5.var("_lives"),
      sim5.var("_wave"), sim5.var("_cargo_alive")))

# ---------- cenario 6: fogo do joystick comeca (modo joystick)
sim6 = Sim()
sim6.run(2)
sim6.press(1, 0x20)                     # fogo / tecla 9
sim6.run(2.2)
check("fogo comeca no modo joystick",
      sim6.var("_control_joystick_mode") == 1
      and sim6.var("_lives") == 3 and sim6.var("_wave") == 1)
x0, y0 = sim6.var("_player_x"), sim6.var("_player_y")
sim6.hold(1, 0x10, 0.5)                 # joystick direita
check("joystick direita move", sim6.var("_player_x") >= x0 + 8,
      "x %d -> %d" % (x0, sim6.var("_player_x")))
sim6.hold(1, 0x02, 0.4)                 # joystick cima
check("joystick cima sobe", sim6.var("_player_y") <= y0 - 8,
      "y %d -> %d" % (y0, sim6.var("_player_y")))
sim6.hold(1, 0x04, 0.4)                 # joystick baixo (bit Q)
check("joystick baixo desce no modo joystick",
      sim6.var("_player_y") >= y0 - 4,
      "y -> %d" % sim6.var("_player_y"))
shots0 = sim6.var("_shots_fired")
sim6.hold(1, 0x20, 0.6)                 # fogo atira
check("fogo do joystick atira", sim6.var("_shots_fired") > shots0,
      "tiros=%d" % sim6.var("_shots_fired"))

# ---------- cenario 7: escolta destruida perde vida e renasce
sim7 = start_keyboard()
sim7.run(2.6)                           # invulnerabilidade inicial acaba


def hold_attacker_on_player(s):
    poke8(s, "_atk_state", 0, 2)
    poke8(s, "_atk_x", 0, s.var("_player_x"))
    poke8(s, "_atk_y", 0, s.var("_player_y"))


sim7.run(0.5, sample=hold_attacker_on_player)
sim7.run(2.5)
check("colisao destroi a escolta, perde vida e renasce",
      sim7.var("_lives") == 2 and sim7.var("_player_x") == 58,
      "vidas=%d x=%d" % (sim7.var("_lives"), sim7.var("_player_x")))

# ---------- cenario 8: fim de jogo e volta ao titulo
sim8 = start_keyboard()
sim8.poke("_lives", 1)
sim8.run(2.6)
sim8.run(0.5, sample=hold_attacker_on_player)
sim8.run(5.0)                   # animacao de morte + fim de jogo
check("sem vidas: fim de jogo", sim8.var("_lives") == 0,
      "vidas=%d" % sim8.var("_lives"))
sim8.press(5, 0x02)                     # M volta ao titulo
sim8.run(1.0)
check("fogo volta ao titulo (estado reiniciado p/ exibicao)",
      sim8.var("_lives") == 3 and sim8.var("_wave") == 1,
      "vidas=%d onda=%d" % (sim8.var("_lives"), sim8.var("_wave")))
check("nao travou (halted=False)", not sim8.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
