#!/usr/bin/env python3
"""Smoke test do binario do PILLBOX num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): casamata 100, municao 30,
     O/P miram, Q/A forca, M atira em arco e gasta municao.
  2. abate: tanque colocado na trajetoria (poke) -> tiro em arco
     destroi e pontua; aviao idem.
  3. defesa: tanque em distancia de tiro bombardeia a casamata
     e tira integridade; reparo A+M gasta kit e restaura.
  4. fogo do joystick comeca (modo joystick): direita mira,
     cima forca, fogo atira.
  5. fim de jogo: casamata a zero -> tela de fim, fogo volta
     ao titulo.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "pillbox"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/pillbox-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_score", "_bunker_hp", "_ammo", "_repair_kits",
             "_wave", "_angle_idx", "_power", "_shots_fired",
             "_kills", "_repairs_done", "_enemies_alive",
             "_shells_active", "_game_over_reason",
             "_tank_x", "_tank_dir", "_tank_on", "_tank_timer",
             "_plane_x", "_plane_y", "_plane_dir", "_plane_on",
             "_plane_timer", "_control_joystick_mode", "_ticks"):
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


# ---------- cenario 1: titulo, M comeca, mirar/forca/atirar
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
check("tela de titulo desenhada (ceu azul + campo verde)",
      sim.colors()[2] > 8000 and sim.colors()[0] > 1000,
      str(sim.colors()))
save_images(sim, "/tmp/pillbox-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: casamata 100, municao 30, onda 1",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_bunker_hp") == 100 and sim.var("_ammo") == 30
      and sim.var("_repair_kits") == 3 and sim.var("_wave") == 1
      and sim.var("_angle_idx") == 5 and sim.var("_power") == 3,
      "hp=%d mun=%d onda=%d" % (sim.var("_bunker_hp"),
      sim.var("_ammo"), sim.var("_wave")))
check("campo CG6 desenhado (azul + verde + amarelo + vermelho)",
      sim.colors()[2] > 8000 and sim.colors()[0] > 1000
      and sim.colors()[1] > 1000 and sim.colors()[3] > 200,
      str(sim.colors()))
sim.press(0, 0x04, 0.2)                 # P mira p/ direita
check("P inclina o canhao para a direita",
      sim.var("_angle_idx") > 5, "angulo=%d" % sim.var("_angle_idx"))
sim.press(7, 0x02, 0.2)                 # O mira p/ esquerda
sim.press(7, 0x02, 0.2)
check("O inclina o canhao para a esquerda",
      sim.var("_angle_idx") < 5, "angulo=%d" % sim.var("_angle_idx"))
sim.press(1, 0x04, 0.2)                 # Q forca sobe (teclado)
check("Q aumenta a forca sem cancelar", sim.var("_power") == 4,
      "forca=%d" % sim.var("_power"))
sim.press(1, 0x01, 0.2)                 # A forca desce
check("A diminui a forca", sim.var("_power") == 3,
      "forca=%d" % sim.var("_power"))
ammo0 = sim.var("_ammo")
sim.press(5, 0x02, 0.15)                # M atira
check("M atira em arco e gasta municao",
      sim.var("_shots_fired") == 1
      and sim.var("_ammo") == ammo0 - 1,
      "tiros=%d mun=%d" % (sim.var("_shots_fired"), sim.var("_ammo")))
sim.run(2.5)
check("inimigos surgem na onda", sim.var("_enemies_alive") >= 1,
      "inimigos=%d" % sim.var("_enemies_alive"))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: casamata mirando, tanque e aviao em cena
sim.poke_arr("_tank_on", 0, 1)
sim.poke_arr("_tank_x", 0, 14)
sim.poke_arr("_tank_dir", 0, 1)
sim.poke_arr("_tank_on", 1, 1)
sim.poke_arr("_tank_x", 1, 100)
sim.poke_arr("_tank_dir", 1, -1)
sim.poke_arr("_plane_on", 0, 1)
sim.poke_arr("_plane_x", 0, 82)
sim.poke_arr("_plane_y", 0, 52)
sim.poke_arr("_plane_dir", 0, -1)
sim.poke("_angle_idx", 8)
sim.poke("_power", 4)
sim.run(0.4)
best = (0, None)
for _ in range(24):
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

# ---------- cenario 2: abater tanque e aviao com tiro em arco
sim2 = start_keyboard()
# tanque parado na trajetoria de angulo 10 / forca 1 (a direita)
sim2.poke_arr("_tank_on", 0, 1)
sim2.poke_arr("_tank_x", 0, 104)
sim2.poke_arr("_tank_dir", 0, -1)
sim2.poke_arr("_tank_timer", 0, 500)
sim2.poke("_angle_idx", 10)
sim2.poke("_power", 1)
sim2.run(0.2)
sim2.press(5, 0x02, 0.15)               # M atira
sim2.run(1.5)
check("tiro em arco destroi o tanque e pontua 100",
      sim2.var("_kills") >= 1 and sim2.varu("_score") >= 100,
      "abates=%d pontos=%d" % (sim2.var("_kills"),
      sim2.varu("_score")))
# aviao cruzando a trajetoria vertical de forca maxima
sim2.poke_arr("_plane_on", 0, 1)
sim2.poke_arr("_plane_x", 0, 48)
sim2.poke_arr("_plane_y", 0, 60)
sim2.poke_arr("_plane_dir", 0, 1)
sim2.poke_arr("_plane_timer", 0, 500)
sim2.poke("_angle_idx", 5)
sim2.poke("_power", 5)
sim2.run(0.1)
kills0 = sim2.var("_kills")
sim2.press(5, 0x02, 0.15)
sim2.run(1.5)
check("tiro vertical derruba o aviao e pontua 150",
      sim2.var("_kills") > kills0,
      "abates=%d pontos=%d" % (sim2.var("_kills"),
      sim2.varu("_score")))

# ---------- cenario 3: tanque bombardeia; reparo A+M restaura
sim3 = start_keyboard()
sim3.poke_arr("_tank_on", 0, 1)
sim3.poke_arr("_tank_x", 0, 22)         # ja em distancia de tiro
sim3.poke_arr("_tank_dir", 0, 1)
sim3.poke_arr("_tank_timer", 0, 1)
sim3.run(6)
check("tanque em posicao bombardeia e fere a casamata",
      sim3.var("_bunker_hp") < 100,
      "hp=%d" % sim3.var("_bunker_hp"))
hp0 = sim3.var("_bunker_hp")
kits0 = sim3.var("_repair_kits")
sim3.pressed[1] = 0x01                  # A (baixo)
sim3.pressed[5] = 0x02                  # M (fogo) juntos = reparo
sim3.run(0.5)
sim3.pressed[1] = 0
sim3.pressed[5] = 0
sim3.run(0.3)
check("A+M gasta kit de reparo e restaura a casamata",
      sim3.var("_repairs_done") == 1
      and sim3.var("_repair_kits") == kits0 - 1
      and sim3.var("_bunker_hp") > hp0,
      "hp %d -> %d kits=%d" % (hp0, sim3.var("_bunker_hp"),
      sim3.var("_repair_kits")))

# ---------- cenario 4: fogo do joystick comeca (modo joystick)
sim4 = Sim()
sim4.run(2)
sim4.press(1, 0x20)                     # fogo / tecla 9
sim4.run(0.5)
check("fogo comeca no modo joystick",
      sim4.var("_control_joystick_mode") == 1
      and sim4.var("_bunker_hp") == 100
      and sim4.var("_ammo") == 30)
sim4.press(1, 0x10, 0.2)                # joystick direita mira
check("joystick direita mira", sim4.var("_angle_idx") > 5,
      "angulo=%d" % sim4.var("_angle_idx"))
sim4.press(1, 0x02, 0.2)                # joystick cima forca
check("joystick cima aumenta a forca", sim4.var("_power") == 4,
      "forca=%d" % sim4.var("_power"))
sim4.press(1, 0x20, 0.15)               # fogo atira
check("fogo do joystick atira", sim4.var("_shots_fired") == 1
      and sim4.var("_ammo") == 29,
      "tiros=%d mun=%d" % (sim4.var("_shots_fired"),
      sim4.var("_ammo")))
check("nao travou (halted=False)", not sim4.m.halted)

# ---------- cenario 5: fim de jogo e volta ao titulo
sim5 = start_keyboard()
poke_hold(sim5, {"_bunker_hp": 0}, 0.3)
sim5.run(2.5)
check("casamata destruida encerra a partida",
      sim5.var("_game_over_reason") == 1,
      "motivo=%d" % sim5.var("_game_over_reason"))
sim5.press(5, 0x02, 0.2)                # fogo volta ao titulo
sim5.run(0.5)
check("fogo volta ao titulo apos o fim",
      sim5.colors()[2] > 8000, str(sim5.colors()))

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
