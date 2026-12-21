#!/usr/bin/env python3
"""Smoke test do MOON RAIDERS MC-1000 (ROM B + PL48) em Z80 generico.
Sem BIOS: binario em 0x0100, entrada 0x0200 (gaming/TLOAD), AY e
porta 0x80 simulados, IRQ 368 Hz, VRAM CG6 em 0x8000, pilha em
0xBFFF (topo dos 48 KB). AY com reg7 errado de proposito: latch
so com IOA saida, leitura so com IOB entrada.
Matriz: Y1 A=01 I=02 Q=04 Y=08 1=10 9/fogo=20; Y0 P=04;
Y5 M=02; Y7 O=02; Y4 espaco=08.
Cenarios: titulo/dificuldade/M, mover/subir/descer/atirar,
saqueador natural + previa, ladrao com raio rouba cristal,
tiro derruba ladrao e cristal cai/aparado, onda limpa,
tiro inimigo mata e renasce, sem cristais colonia cai,
joystick (fogo/direita/baixo/atira), nave-mae onda 4,
power-up escudo absorve tiro, bomba limpa saqueadores.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "moon-raiders"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/moon-raiders-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_ship_x", "_ship_y", "_score", "_lives", "_wave",
             "_enemies_alive", "_kills", "_shots_fired",
             "_enemy_shots_fired", "_crystals_left",
             "_crystals_lost", "_rescued", "_raiders_left",
             "_base_destroyed", "_carrying", "_en_state",
             "_en_x", "_en_y", "_en_type", "_cr_state",
             "_cr_x", "_cr_y", "_eb_on", "_eb_x", "_eb_y",
             "_control_joystick_mode", "_ticks", "_boss_on",
             "_boss_hp", "_boss_x", "_pu_on", "_pu_type",
             "_pu_x", "_pu_y", "_shield_timer", "_difficulty",
             "_sector", "_en_target", "_en_timer", "_cr_holder",
             "_spawn_index", "_resolved", "_pu_timer"):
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
        self.m.sp = 0xBFFF  # PL48: pilha no topo dos 48 KB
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

    def byte(self, name, idx=0):
        return self.m.memory[symbols[name] + idx]

    def poke_byte(self, name, idx, value):
        self.m.memory[symbols[name] + idx] = value & 0xFF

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
    sim.run(3)  # titulo leva ~2 s para desenhar
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim



# ---------- cenario 1: titulo, dificuldade, M comeca, controles
sim = Sim()
sim.run(3)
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
check("titulo desenhado (ceu azul + cores)",
      sim.colors()[2] > 10000 and sim.colors()[1] > 500
      and sim.colors()[3] > 100 and sim.colors()[0] > 500,
      str(sim.colors()))
for _ in range(60):
    sim.run(0.05)
    _yel = sum(1 for _x in range(128) if sim.pixel(_x, 164) == 1)
    if _yel > 42:
        break
save_images(sim, "/tmp/moon-raiders-title.ppm", "preview-title.png")
print("preview-title.png atualizado")
sim.hold(0, 0x04, 1.0)
sim.run(1.0)
check("P no titulo sobe a dificuldade", sim.var("_difficulty") == 2,
      str(sim.var("_difficulty")))
sim.hold(7, 0x02, 1.0)
sim.run(1.0)
check("O no titulo volta a dificuldade normal",
      sim.var("_difficulty") == 1, str(sim.var("_difficulty")))
sim.press(5, 0x02)
sim.run(0.5)
check("M comeca teclado: 3 vidas, onda 1, 6 cristais, 10 saqueadores",
      sim.var("_control_joystick_mode") == 0
      and sim.varu("_score") == 0 and sim.var("_lives") == 3
      and sim.var("_wave") == 1 and sim.var("_crystals_left") == 6
      and sim.var("_raiders_left") == 10,
      "vidas=%d onda=%d cristais=%d saq=%d" % (sim.var("_lives"),
      sim.var("_wave"), sim.var("_crystals_left"),
      sim.var("_raiders_left")))
check("cena CG6 desenhada (azul+verde+amarelo+vermelho)",
      sim.colors()[2] > 8000 and sim.colors()[0] > 500
      and sim.colors()[1] > 800 and sim.colors()[3] > 100,
      str(sim.colors()))
x0 = sim.var("_ship_x")
sim.hold(0, 0x04, 0.6)
check("P move a nave para a direita", sim.var("_ship_x") >= x0 + 8,
      "ship_x %d -> %d" % (x0, sim.var("_ship_x")))
x0 = sim.var("_ship_x")
sim.hold(7, 0x02, 0.6)
check("O move a nave para a esquerda", sim.var("_ship_x") <= x0 - 8,
      "ship_x %d -> %d" % (x0, sim.var("_ship_x")))
y0 = sim.var("_ship_y")
sim.hold(1, 0x04, 0.5)
check("Q sobe no modo teclado", sim.var("_ship_y") <= y0 - 6,
      "ship_y %d -> %d" % (y0, sim.var("_ship_y")))
y0 = sim.var("_ship_y")
sim.hold(1, 0x01, 0.5)
check("A desce de volta", sim.var("_ship_y") >= y0 + 6,
      "ship_y %d -> %d" % (y0, sim.var("_ship_y")))
shots0 = sim.var("_shots_fired")
sim.hold(5, 0x02, 0.8)
check("M atira (2 tiros, cadencia)",
      sim.var("_shots_fired") >= shots0 + 2,
      "tiros %d -> %d" % (shots0, sim.var("_shots_fired")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: saqueadores surgem + previa de jogo
sim2 = start_keyboard()
best = (0, None)
for _try in range(300):
    sim2.run(0.05)
    if _try > 40 and sim2.var("_enemies_alive") >= 2 and sim2.var("_lives") == 3 and sum(1 for _x in range(128) if sim2.pixel(_x, 13) == 0) > 80 and sum(1 for _x in range(128) if sim2.pixel(_x, 0) == 2) > 60 and sum(1 for _x in range(128) for _y in range(20, 130) if sim2.pixel(_x, _y) == 3) > 25:
        red = sim2.colors()[3]
        if red > best[0]:
            best = (red, bytes(sim2.m.memory[0x8000:0x8000 + 6144]))
    if sim2.var("_enemies_alive") >= 3 and best[1] is not None:
        break
check("saqueadores surgem na onda", sim2.var("_enemies_alive") >= 2,
      "vivos=%d" % sim2.var("_enemies_alive"))
# quadro de previa com saqueadores e nave em posicao legivel
def pose_preview(s):
    s.poke_byte("_en_state", 0, 5); s.poke_byte("_en_type", 0, 1)
    s.poke_byte("_en_x", 0, 28); s.poke_byte("_en_y", 0, 48)
    s.poke_byte("_en_state", 1, 5); s.poke_byte("_en_type", 1, 2)
    s.poke_byte("_en_x", 1, 84); s.poke_byte("_en_y", 1, 76)
    s.poke_byte("_ship_x", 0, 58); s.poke_byte("_ship_y", 0, 112)
sim2.run(0.6, sample=pose_preview)
best = (0, bytes(sim2.m.memory[0x8000:0x8000 + 6144]))

class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3

save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 3: ladrao usa o raio e rouba o cristal
sim3 = start_keyboard()
sim3.run(8)
def hold_thief(s):
    # forca o saqueador 0 como ladrao sobre o cristal 2, em raio
    s.poke_byte("_en_state", 0, 3)      # EN_BEAM
    s.poke_byte("_en_type", 0, 1)       # TP_THIEF
    s.poke_byte("_cr_state", 2, 1)      # CR_GROUND
    cx = s.byte("_cr_x", 2)
    if cx > 120: cx -= 256
    s.poke_byte("_en_x", 0, cx)
    s.poke_byte("_en_y", 0, 120)
    s.poke_byte("_ship_x", 0, 2)
    s.poke_byte("_en_target", 0, 2)
    s.poke_byte("_en_timer", 0, 1)
sim3.run(4.0, sample=hold_thief)
# solta: ele ja deve estar carregando; deixa escapar pelo topo
def lift_thief(s):
    if s.byte("_cr_state", 2) == 2:     # CR_LIFTED
        s.poke_byte("_en_y", 0, 16)
sim3.run(1.5, sample=lift_thief)
check("ladrao rouba cristal com o raio e escapa",
      sim3.var("_crystals_lost") >= 1,
      "perdidos=%d restantes=%d" % (sim3.var("_crystals_lost"),
      sim3.var("_crystals_left")))

# ---------- cenario 4: tiro derruba ladrao, cristal cai e e aparado
sim4 = start_keyboard()
sim4.run(8)
def hold_carrier_thief(s):
    s.poke_byte("_en_state", 0, 4)      # EN_CARRY
    s.poke_byte("_en_type", 0, 1)
    s.poke_byte("_en_x", 0, s.var("_ship_x"))
    s.poke_byte("_en_y", 0, 80)
    s.poke_byte("_cr_state", 2, 2)      # CR_LIFTED
    s.poke_byte("_cr_x", 2, s.var("_ship_x"))
    s.poke_byte("_cr_y", 2, 92)
    s.poke_byte("_en_target", 0, 2)
    s.poke_byte("_cr_holder", 2, 0)
sim4.pressed[5] = 0x02
sim4.run(3.0, sample=hold_carrier_thief)
sim4.pressed[5] = 0
check("tiro derruba ladrao carregando cristal",
      sim4.var("_kills") >= 1 and sim4.varu("_score") >= 150,
      "abates=%d pontos=%d" % (sim4.var("_kills"),
      sim4.varu("_score")))
# cristal em queda sobre a nave: apara
def drop_crystal(s):
    s.poke_byte("_cr_state", 2, 3)      # CR_FALLING
    s.poke_byte("_cr_x", 2, s.var("_ship_x"))
    s.poke_byte("_cr_y", 2, s.var("_ship_y") - 4)
sim4.run(0.4, sample=drop_crystal)
check("nave apara o cristal em queda",
      sim4.var("_rescued") >= 1 or sim4.var("_carrying") == 1,
      "rescates=%d carregando=%d" % (sim4.var("_rescued"),
      sim4.var("_carrying")))

# ---------- cenario 5: onda limpa -> bonus e onda 2, setor novo
sim5 = start_keyboard()
def clear_wave(s):
    for i in range(12):
        s.poke_byte("_en_state", i, 0)
    s.poke_byte("_spawn_index", 0, 10)
    s.poke_byte("_resolved", 0, 10)
    # resolved via raiders: mata a cota forcando estado? usa kills
sim5.run(3.0, sample=clear_wave)
# forca fim da cota zerando saqueadores restantes pelo resolved:
# caminho real: espera spawns e limpa ate a onda virar
for _ in range(40):
    sim5.run(0.5, sample=clear_wave)
    if sim5.var("_wave") == 2:
        break
check("onda limpa paga bonus e comeca a onda 2 em setor novo",
      sim5.var("_wave") == 2 and sim5.var("_sector") == 1
      and sim5.varu("_score") >= 1000,
      "onda=%d setor=%d pontos=%d" % (sim5.var("_wave"),
      sim5.var("_sector"), sim5.varu("_score")))

# ---------- cenario 6: tiro inimigo mata a nave e renasce
sim6 = start_keyboard()
sim6.run(8)
def hold_bullet(s):
    s.poke_byte("_eb_on", 0, 1)
    s.poke_byte("_eb_x", 0, s.var("_ship_x") + 5)
    s.poke_byte("_eb_y", 0, s.var("_ship_y"))
sim6.run(2.0, sample=hold_bullet)
sim6.run(3.0)
check("tiro inimigo mata a nave e ela renasce com uma vida a menos",
      sim6.var("_lives") == 2, "vidas=%d" % sim6.var("_lives"))

# ---------- cenario 7: sem cristais a colonia cai
sim7 = start_keyboard()
def zero_crystals(s):
    for i in range(6):
        s.poke_byte("_cr_state", i, 0)
sim7.run(4.5, sample=zero_crystals)
check("sem cristais a colonia cai mesmo com vidas sobrando",
      sim7.var("_base_destroyed") == 1 and sim7.var("_lives") == 3,
      "colonia_caiu=%d vidas=%d" % (sim7.var("_base_destroyed"),
      sim7.var("_lives")))

# ---------- cenario 8: fogo do joystick comeca (modo joystick)
sim8 = Sim()
sim8.run(3)
sim8.press(1, 0x20)
sim8.run(0.5)
check("fogo comeca no modo joystick",
      sim8.var("_control_joystick_mode") == 1
      and sim8.var("_lives") == 3
      and sim8.var("_crystals_left") == 6)
x0 = sim8.var("_ship_x")
sim8.hold(1, 0x10, 0.6)
check("joystick direita move a nave", sim8.var("_ship_x") >= x0 + 8,
      "ship_x %d -> %d" % (x0, sim8.var("_ship_x")))
y0 = sim8.var("_ship_y")
sim8.hold(1, 0x04, 0.4)
check("joystick baixo desce no modo joystick",
      sim8.var("_ship_y") >= y0 + 4,
      "ship_y %d -> %d" % (y0, sim8.var("_ship_y")))
shots0 = sim8.var("_shots_fired")
sim8.hold(1, 0x20, 0.6)
check("fogo do joystick atira", sim8.var("_shots_fired") > shots0,
      "tiros %d -> %d" % (shots0, sim8.var("_shots_fired")))
check("nao travou (halted=False)", not sim8.m.halted)

# ---------- cenario 9: onda 4 = nave-mae, derrubar
sim9 = start_keyboard()
def to_boss(s):
    s.poke_byte("_wave", 0, 3)
    for i in range(12):
        s.poke_byte("_en_state", i, 0)
    s.poke_byte("_spawn_index", 0, 99)
    s.poke_byte("_resolved", 0, 99)
sim9.run(3.0, sample=to_boss)
def clear_only(s):
    for i in range(12):
        s.poke_byte("_en_state", i, 0)
    s.poke_byte("_spawn_index", 0, 99)
    s.poke_byte("_resolved", 0, 99)
for _ in range(40):
    sim9.run(0.5, sample=clear_only)
    if sim9.var("_wave") == 4:
        break
sim9.run(1.0)
check("onda 4 traz a nave-mae",
      sim9.var("_wave") == 4 and sim9.var("_boss_on") == 1
      and sim9.var("_boss_hp") > 0,
      "onda=%d boss=%d hp=%d" % (sim9.var("_wave"),
      sim9.var("_boss_on"), sim9.var("_boss_hp")))
sim9.poke_byte("_boss_hp", 0, 1)
def hold_boss(s):
    s.poke_byte("_boss_x", 0, 46)
    s.poke_byte("_ship_x", 0, 58)
    s.poke_byte("_ship_y", 0, 60)
score0 = sim9.varu("_score")
sim9.pressed[5] = 0x02
sim9.run(5.0, sample=hold_boss)
sim9.pressed[5] = 0
check("tiro derruba a nave-mae e paga 1500",
      sim9.var("_boss_on") == 0 and sim9.varu("_score") >= score0 + 1500,
      "boss=%d pontos %d -> %d" % (sim9.var("_boss_on"), score0,
      sim9.varu("_score")))

# ---------- cenario 10: power-up escudo absorve um tiro
simA = start_keyboard()
simA.run(8)
def drop_shield(s):
    s.poke_byte("_pu_on", 0, 1)
    s.poke_byte("_pu_type", 0, 1)
    s.poke_byte("_pu_x", 0, s.var("_ship_x") + 2)
    s.poke_byte("_pu_y", 0, s.var("_ship_y"))
    s.poke_byte("_pu_timer", 0, 200)
simA.run(0.3, sample=drop_shield)
check("power-up E liga o escudo", simA.var("_shield_timer") > 0,
      str(simA.var("_shield_timer")))
simA.poke_byte("_pu_on", 0, 0)
simA.run(0.5)
simA.run(2.0, sample=hold_bullet)
simA.run(0.5)
check("escudo absorve o tiro sem perder vida",
      simA.var("_lives") == 3 and simA.var("_shield_timer") == 0,
      "vidas=%d escudo=%d" % (simA.var("_lives"),
      simA.var("_shield_timer")))

# ---------- cenario 11: power-up bomba limpa saqueadores
simB = start_keyboard()
simB.run(10.0)
def drop_bomb(s):
    s.poke_byte("_pu_on", 0, 1)
    s.poke_byte("_pu_type", 0, 3)
    s.poke_byte("_pu_x", 0, s.var("_ship_x") + 2)
    s.poke_byte("_pu_y", 0, s.var("_ship_y"))
    s.poke_byte("_pu_timer", 0, 200)
kills0 = simB.var("_kills")
simB.run(0.4, sample=drop_bomb)
simB.run(0.5)
check("bomba B derruba os saqueadores na tela",
      simB.var("_kills") > kills0,
      "abates %d -> %d" % (kills0, simB.var("_kills")))

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
