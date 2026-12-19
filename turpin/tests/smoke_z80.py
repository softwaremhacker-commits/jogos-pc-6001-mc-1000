#!/usr/bin/env python3
"""Smoke test do binario do TURPIN num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): fase 1, 3 vidas, 0/6
     filhotes; A desce e Q sobe no labirinto.
  2. pegar filhote: poke sobre o ovo -> carrega e pontua.
  3. entregar: carregando junto a casa -> resgata e pontua.
  4. bomba: fogo deixa a bomba, besouro no raio morre.
  5. morte: besouro encosta -> perde vida e renasce.
  6. troca de fase: entregar o 6o filhote -> fase 2, bonus
     de tempo, 3 besouros.
  7. fogo do joystick comeca (modo joystick): baixo move,
     fogo deixa bomba.
"""
import os
import re
import sys

sys.path.insert(0, os.path.expanduser(
    "~/.local/lib/python3.12/site-packages"))
import z80  # noqa: E402

BIN = sys.argv[1] if len(sys.argv) > 1 else "turpin"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/turpin-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_player_x", "_player_y", "_score", "_lives", "_level",
             "_babies_rescued", "_babies_total", "_carrying",
             "_beetles_alive", "_beetle_kills", "_deaths_count",
             "_rescued_count", "_pickups_count",
             "_explosions_count", "_time_sec", "_bomb_active",
             "_beetle_x", "_beetle_y", "_beetle_state",
             "_egg_state", "_bomb_state", "_carrying_egg",
             "_invuln", "_control_joystick_mode", "_ticks"):
    if name not in symbols:
        print("SMOKE TEST: FALHOU (sem simbolo", name,
              "no .map; rode ./build.sh)")
        sys.exit(1)


class Sim:
    def __init__(self):
        self.m = z80.Z80Machine()
        self.m.set_memory_block(0x0100, open(BIN, "rb").read())
        self.m.set_memory_block(0x0038,
                                bytes([0xC3, 0x3B, 0x00, 0xED, 0x4D]))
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

    def hold(self, line, mask, sec, sample=None):
        self.pressed[line] = mask
        self.run(sec, sample=sample)
        self.pressed[line] = 0

    def var(self, name, idx=0):
        addr = symbols[name] + idx * 2
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def varu(self, name, idx=0):
        addr = symbols[name] + idx * 2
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
    # CSS=0: verde, amarelo, azul, vermelho
    palette = [(0, 200, 0), (240, 220, 0), (0, 60, 220),
               (220, 30, 30)]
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


def freeze_beetles(s):
    for i in range(4):
        s.poke("_beetle_state", 0, i)


def start_keyboard():
    sim = Sim()
    sim.run(4)                          # desenho do titulo
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(2)                          # cena + faixa da fase
    return sim


# ---------- cenario 1: titulo, M comeca, mover no labirinto
sim = Sim()
sim.run(4)
check("video CG6 (porta 0x80=0x98, CSS=0)",
      sim.video_mode == 0x98, hex(sim.video_mode or 0))
check("reg7 configurado no titulo (IOA saida, IOB entrada)",
      (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
check("sem violacao de direcao do AY",
      sim.direction_violations == 0,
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
check("tela de titulo desenhada (cerca verde + agua azul)",
      sim.colors()[0] > 3000 and sim.colors()[2] > 3000,
      str(sim.colors()))
save_images(sim, "/tmp/turpin-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(2)
check("M comeca no modo teclado: fase 1, 3 vidas, 0/6 filhotes",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_level") == 1 and sim.var("_lives") == 3
      and sim.var("_babies_rescued") == 0
      and sim.var("_babies_total") == 6
      and sim.var("_beetles_alive") == 2
      and 90 <= sim.var("_time_sec") <= 99,
      "fase=%d vidas=%d filhotes=%d/%d tempo=%d" % (
          sim.var("_level"), sim.var("_lives"),
          sim.var("_babies_rescued"), sim.var("_babies_total"),
          sim.var("_time_sec")))
check("labirinto CG6 desenhado (verde+azul+amarelo+vermelho)",
      sim.colors()[0] > 4000 and sim.colors()[2] > 4000
      and sim.colors()[1] > 300 and sim.colors()[3] > 50,
      str(sim.colors()))
save_images(sim, PPM)
print("preview.png atualizado")
x0, y0 = sim.var("_player_x"), sim.var("_player_y")
sim.hold(1, 0x01, 0.8, sample=freeze_beetles)   # A desce
check("A desce pelo corredor",
      sim.var("_player_y") >= y0 + 8,
      "player_y %d -> %d" % (y0, sim.var("_player_y")))
y1 = sim.var("_player_y")
sim.hold(1, 0x04, 1.4, sample=freeze_beetles)   # Q sobe (teclado)
check("Q sobe sem cancelar no modo teclado",
      sim.var("_player_y") <= y1 - 8,
      "player_y %d -> %d" % (y1, sim.var("_player_y")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0,
      str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: pegar o filhote do ovo
sim2 = start_keyboard()
poke_hold(sim2, {"_player_x": 16, "_player_y": 22}, 0.4)  # ovo (2,1)
sim2.run(0.3)
check("pega o filhote do ovo e pontua (+50)",
      sim2.var("_carrying") == 1 and sim2.var("_pickups_count") == 1
      and sim2.varu("_score") >= 50,
      "carregando=%d pegos=%d pontos=%d" % (
          sim2.var("_carrying"), sim2.var("_pickups_count"),
          sim2.varu("_score")))

# ---------- cenario 3: entregar na casa do centro
sim3 = start_keyboard()

def carry_at_home(s):
    if s.var("_rescued_count") == 0:
        s.poke("_carrying", 1)
        s.poke("_carrying_egg", 0)
        s.poke("_egg_state", 1, 0)
        s.poke("_player_x", 48)         # casa (6,10), vizinha
        s.poke("_player_y", 94)
    freeze_beetles(s)

sim3.run(0.5, sample=carry_at_home)
check("entrega o filhote na casa e pontua (+300)",
      sim3.var("_carrying") == 0
      and sim3.var("_babies_rescued") == 1
      and sim3.var("_rescued_count") == 1
      and sim3.varu("_score") >= 300,
      "resgatados=%d pontos=%d" % (sim3.var("_babies_rescued"),
                                   sim3.varu("_score")))

# ---------- cenario 4: bomba mata besouro
sim4 = start_keyboard()
sim4.press(5, 0x02, 0.2)                # M deixa a bomba
check("fogo deixa bomba com pavio aceso",
      sim4.var("_bomb_active") >= 1,
      "bombas=%d" % sim4.var("_bomb_active"))

def beetle_on_bomb(s):
    s.poke("_player_x", 48)             # mae longe: casa (6,13)
    s.poke("_player_y", 118)
    s.poke("_invuln", 90)
    s.poke("_beetle_x", 48, 0)          # besouro sobre a bomba
    s.poke("_beetle_y", 94, 0)
    s.poke("_beetle_state", 1, 0)
    s.poke("_beetle_state", 0, 1)

sim4.run(3.5, sample=beetle_on_bomb)
check("bomba explode e mata o besouro (+100)",
      sim4.var("_explosions_count") >= 1
      and sim4.var("_beetle_kills") >= 1
      and sim4.varu("_score") >= 100
      and sim4.var("_lives") == 3,
      "explosoes=%d besouros=%d pontos=%d vidas=%d" % (
          sim4.var("_explosions_count"), sim4.var("_beetle_kills"),
          sim4.varu("_score"), sim4.var("_lives")))

# ---------- cenario 5: besouro encosta, mae perde vida
sim5 = start_keyboard()

def beetle_on_mother(s):
    s.poke("_beetle_x", s.var("_player_x"), 0)
    s.poke("_beetle_y", s.var("_player_y"), 0)
    s.poke("_beetle_state", 1, 0)
    s.poke("_beetle_state", 0, 1)

sim5.run(4.5, sample=beetle_on_mother)
check("contato com besouro perde vida e renasce",
      sim5.var("_lives") == 2 and sim5.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim5.var("_lives"),
                              sim5.var("_deaths_count")))

# ---------- cenario 6: entregar o 6o filhote troca de fase
sim6 = start_keyboard()
sim6.poke("_babies_rescued", 5)
sim6.run(0.5, sample=carry_at_home)
sim6.run(6)                             # bonus + faixa da fase 2
check("completar os filhotes avanca a fase (bonus de tempo)",
      sim6.var("_level") == 2
      and sim6.var("_babies_rescued") == 0
      and sim6.var("_beetles_alive") == 3
      and sim6.varu("_score") > 300,
      "fase=%d resgatados=%d besouros=%d pontos=%d" % (
          sim6.var("_level"), sim6.var("_babies_rescued"),
          sim6.var("_beetles_alive"), sim6.varu("_score")))

# ---------- cenario 7: fogo do joystick comeca (modo joystick)
sim7 = Sim()
sim7.run(4)
sim7.press(1, 0x20)                     # fogo / tecla 9
sim7.run(2)
check("fogo comeca no modo joystick",
      sim7.var("_control_joystick_mode") == 1
      and sim7.var("_lives") == 3 and sim7.var("_level") == 1)
y0 = sim7.var("_player_y")
sim7.hold(1, 0x04, 0.8, sample=freeze_beetles)  # joystick baixo
check("joystick baixo desce pelo corredor",
      sim7.var("_player_y") >= y0 + 8,
      "player_y %d -> %d" % (y0, sim7.var("_player_y")))
sim7.press(1, 0x20, 0.2)                # fogo deixa bomba
check("fogo do joystick deixa bomba",
      sim7.var("_bomb_active") >= 1,
      "bombas=%d" % sim7.var("_bomb_active"))
check("nao travou (halted=False)", not sim7.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
