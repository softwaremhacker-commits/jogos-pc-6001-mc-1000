#!/usr/bin/env python3
"""Smoke test do binario do TINY GOLF num emulador Z80 generico.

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
  Y1 (0xFD): A=01 I/joy-up=02 Q/joy-down=04 Y/joy-left=08
             1/joy-right=10 9/fire=20
  Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
  Y4 (0xEF): space=08
  Digitos 0-7: linha = digito, bit 0x10. 8: linha 0 bit 0x20.
  9: linha 1 bit 0x20.

Cenarios, cada um numa maquina fresca:
  1. titulo -> M comeca (teclado): buraco 1, mirar O/P,
     confirmar, cancelar com A, tacada de forca 5 rola e para.
  2. rebote na borda com forca 9 mirando para oeste.
  3. areia freia muito mais que o gramado (mesma forca).
  4. agua (buraco 2 via poke): +1 e bola volta a posicao.
  5. embocar: cartao/total atualizam e avanca ao buraco 2.
  6. fogo comeca no modo joystick; confirmar com fogo nao vira
     tacada de forca 9 (guarda de soltar teclas); digito 0 bate.
  7. buraco 9 embocado -> cartao de pontos -> M volta ao titulo.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "tiny-golf"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/tiny-golf-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_hole_no", "_strokes", "_total_strokes", "_ball_x",
             "_ball_y", "_game_state", "_aim_dir", "_power_sel",
             "_shots_count", "_holed_count", "_water_count",
             "_card", "_card_total", "_control_joystick_mode",
             "_ticks", "_bx", "_by"):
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


def start_keyboard():
    sim = Sim()
    sim.run(3)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(1.5)
    return sim


def press_digit(sim, d, sec=0.3):
    if d < 8:
        sim.press(d, 0x10, sec)
    elif d == 8:
        sim.press(0, 0x20, sec)
    else:
        sim.press(1, 0x20, sec)


def poke_ball(sim, x, y, aim):
    sim.poke("_bx", x * 128)
    sim.poke("_by", y * 128)
    sim.poke("_ball_x", x)
    sim.poke("_ball_y", y)
    sim.poke("_aim_dir", aim)
    sim.run(0.2)


def shoot(sim, power):
    sim.press(5, 0x02, 0.25)            # M confirma a mira
    sim.run(0.3)
    press_digit(sim, power, 0.25)       # digito bate
    sim.run(0.2)


def wait_state(sim, state, max_sec=10.0):
    t = 0.0
    while sim.var("_game_state") != state and t < max_sec:
        sim.run(0.25)
        t += 0.25
    return sim.var("_game_state") == state


# ---------- cenario 1: titulo, M comeca, mira, cancela, tacada
sim = Sim()
sim.run(3)
check("video CG6 (porta 0x80=0x98)", sim.video_mode == 0x98,
      hex(sim.video_mode or 0))
check("reg7 configurado no titulo (IOA saida, IOB entrada)",
      (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
check("sem violacao de direcao do AY", sim.direction_violations == 0,
      str(sim.direction_violations))
mem = sim.m.memory
check("modo de jogo: variaveis 0x0100 inicializadas",
      mem[0x103] == 0xFF and mem[0x104] == 0x01 and mem[0x106] == 0x00
      and mem[0x11B] == 0xFF and mem[0x120] == 0xC9
      and mem[0x124] == 36 and mem[0x125] == 0xFF
      and mem[0x130] == 0xC9
      and mem[0x163] == 0x00 and mem[0x164] == 0x80
      and mem[0x165] == 0x00 and mem[0x166] == 0x82)
check("vetor IM1 aponta para a IRQ propria",
      mem[0x38] == 0xC3 and (mem[0x39] | (mem[0x3A] << 8)) != 0x003B,
      hex(mem[0x39] | (mem[0x3A] << 8)))
check("titulo desenhado (gramado verde + caixas azuis)",
      sim.colors()[0] > 3000 and sim.colors()[2] > 3000,
      str(sim.colors()))
save_images(sim, "/tmp/tiny-golf-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: buraco 1, mirando, no tee",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_hole_no") == 1 and sim.var("_strokes") == 0
      and sim.var("_game_state") == 1
      and sim.var("_ball_x") == 14 and sim.var("_ball_y") == 170,
      "buraco=%d estado=%d bola=(%d,%d)" % (
          sim.var("_hole_no"), sim.var("_game_state"),
          sim.var("_ball_x"), sim.var("_ball_y")))
check("campo CG6 desenhado (verde/amarelo/azul/vermelho)",
      sim.colors()[0] > 8000 and sim.colors()[1] > 300
      and sim.colors()[2] > 500 and sim.colors()[3] > 500,
      str(sim.colors()))
save_images(sim, PPM, "preview.png")
print("preview.png atualizado")

aim0 = sim.var("_aim_dir")
sim.hold(7, 0x02, 0.6)                  # O gira a mira
aim1 = sim.var("_aim_dir")
sim.run(0.3)
check("O gira a mira", aim1 != aim0, "mira %d -> %d" % (aim0, aim1))
sim.hold(0, 0x04, 0.6)                  # P gira de volta
sim.run(0.3)
check("P gira a mira de volta", sim.var("_aim_dir") != aim1,
      "mira %d -> %d" % (aim1, sim.var("_aim_dir")))

sim.press(5, 0x02, 0.25)                # M confirma
sim.run(0.3)
check("M confirma e pede a forca (estado POWER)",
      sim.var("_game_state") == 2,
      "estado=%d" % sim.var("_game_state"))
check("linhas dos digitos varridas na fase de forca",
      {0xFE, 0xFD, 0xFB, 0xF7, 0xEF, 0xDF, 0xBF, 0x7F}
      <= sim.latches_seen,
      str(sorted(hex(x) for x in sim.latches_seen)))
sim.press(1, 0x01, 0.25)                # A cancela
sim.run(0.3)
check("A cancela e volta a mirar sem tacada",
      sim.var("_game_state") == 1 and sim.var("_strokes") == 0,
      "estado=%d tacadas=%d" % (sim.var("_game_state"),
                                sim.var("_strokes")))

x0, y0 = sim.var("_ball_x"), sim.var("_ball_y")
shoot(sim, 5)
check("digito 5 bate: 1 tacada, forca registrada, bola rolando",
      sim.var("_strokes") == 1 and sim.var("_power_sel") == 5
      and sim.var("_shots_count") == 1,
      "tacadas=%d forca=%d estado=%d" % (
          sim.var("_strokes"), sim.var("_power_sel"),
          sim.var("_game_state")))
stopped = wait_state(sim, 1, 12)
dist = abs(sim.var("_ball_x") - x0) + abs(sim.var("_ball_y") - y0)
check("bola rola com atrito, para e volta a mirar",
      stopped and dist >= 25,
      "bola (%d,%d) -> (%d,%d) dist=%d" % (
          x0, y0, sim.var("_ball_x"), sim.var("_ball_y"), dist))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: rebote na borda
sim2 = start_keyboard()
poke_ball(sim2, 30, 150, 32)            # mirando p/ oeste
sim2.press(5, 0x02, 0.25)               # M confirma
sim2.run(0.3)
min_x = [30]
sim2.pressed[1] = 0x20                  # digito 9 bate
t = 0.0
while t < 12:
    sim2.run(0.02)
    if sim2.var("_ball_x") < min_x[0]:
        min_x[0] = sim2.var("_ball_x")
    t += 0.02
    if t > 0.4:
        sim2.pressed[1] = 0
    if t > 0.5 and sim2.var("_game_state") == 1:
        break
check("forca 9 rebate na borda e volta",
      min_x[0] <= 6 and sim2.var("_ball_x") >= min_x[0] + 8
      and sim2.var("_game_state") == 1,
      "min_x=%d fim_x=%d estado=%d" % (
          min_x[0], sim2.var("_ball_x"), sim2.var("_game_state")))

# ---------- cenario 3: areia x gramado
sim3 = start_keyboard()
poke_ball(sim3, 114, 62, 32)            # dentro da areia do bur. 1
shoot(sim3, 3)
wait_state(sim3, 1, 12)
sand_dist = 114 - sim3.var("_ball_x")
sim3b = start_keyboard()
poke_ball(sim3b, 114, 150, 32)          # gramado livre
shoot(sim3b, 3)
wait_state(sim3b, 1, 12)
grass_dist = 114 - sim3b.var("_ball_x")
check("areia freia muito mais que o gramado",
      grass_dist >= 30 and sand_dist < grass_dist // 2,
      "areia=%dpx gramado=%dpx" % (sand_dist, grass_dist))

# ---------- cenario 4: agua devolve com +1 (buraco 2)
sim4 = start_keyboard()
sim4.poke("_hole_no", 2)
poke_ball(sim4, 20, 98, 0)              # a oeste do lago
shoot(sim4, 3)
wait_state(sim4, 1, 12)
check("agua: +1 de penalidade e bola volta a posicao anterior",
      sim4.var("_water_count") == 1 and sim4.var("_strokes") == 2
      and abs(sim4.var("_ball_x") - 20) <= 1
      and abs(sim4.var("_ball_y") - 98) <= 1,
      "agua=%d tacadas=%d bola=(%d,%d)" % (
          sim4.var("_water_count"), sim4.var("_strokes"),
          sim4.var("_ball_x"), sim4.var("_ball_y")))

# ---------- cenario 5: embocar avanca de buraco
sim5 = start_keyboard()
poke_ball(sim5, 92, 42, 0)              # 16px a oeste do buraco
shoot(sim5, 1)
holed = wait_state(sim5, 4, 12)
check("putt de forca 1 emboca (captura em baixa velocidade)",
      holed, "estado=%d bola=(%d,%d)" % (
          sim5.var("_game_state"), sim5.var("_ball_x"),
          sim5.var("_ball_y")))
wait_state(sim5, 1, 8)
card_addr = symbols["_card"]
check("cartao/total atualizam e avanca ao buraco 2",
      sim5.var("_hole_no") == 2 and sim5.var("_holed_count") == 1
      and sim5.var("_total_strokes") == 1
      and sim5.m.memory[card_addr] == 1
      and sim5.m.memory[0x123] == 1 and sim5.m.memory[0x124] == 36,
      "buraco=%d total=%d cartao[0]=%d espelho=%d/%d" % (
          sim5.var("_hole_no"), sim5.var("_total_strokes"),
          sim5.m.memory[card_addr], sim5.m.memory[0x123],
          sim5.m.memory[0x124]))

# ---------- cenario 6: joystick comeca, guarda do digito 9
sim6 = Sim()
sim6.run(3)
sim6.press(1, 0x20)                     # fogo comeca
sim6.run(0.5)
check("fogo comeca no modo joystick",
      sim6.var("_control_joystick_mode") == 1
      and sim6.var("_hole_no") == 1 and sim6.var("_game_state") == 1)
aim0 = sim6.var("_aim_dir")
sim6.hold(1, 0x10, 0.6)                 # joystick direita gira
sim6.run(0.3)
check("joystick direita gira a mira",
      sim6.var("_aim_dir") != aim0,
      "mira %d -> %d" % (aim0, sim6.var("_aim_dir")))
sim6.pressed[1] = 0x20                  # fogo confirma e segura
sim6.run(0.8)
check("confirmar com fogo nao vira tacada de forca 9",
      sim6.var("_game_state") == 2 and sim6.var("_strokes") == 0,
      "estado=%d tacadas=%d" % (sim6.var("_game_state"),
                                sim6.var("_strokes")))
sim6.pressed[1] = 0
sim6.run(0.4)
press_digit(sim6, 0, 0.25)              # forca 0 bate
sim6.run(0.3)
check("digito 0 bate com forca minima",
      sim6.var("_strokes") == 1 and sim6.var("_power_sel") == 0,
      "tacadas=%d forca=%d" % (sim6.var("_strokes"),
                               sim6.var("_power_sel")))
wait_state(sim6, 1, 12)

# ---------- cenario 7: buraco 9 -> cartao -> titulo
sim7 = start_keyboard()
for i, v in enumerate((4, 3, 5, 4, 4, 3, 5, 4)):
    addr = symbols["_card"] + i * 2
    sim7.m.memory[addr] = v
    sim7.m.memory[addr + 1] = 0
sim7.poke("_hole_no", 9)
sim7.poke("_total_strokes", 32)
sim7.poke("_strokes", 3)
poke_ball(sim7, 48, 34, 0)              # a oeste do buraco 9
shoot(sim7, 1)
card = wait_state(sim7, 5, 16)
check("embocar o 9 fecha a volta no cartao de pontos",
      card and sim7.var("_card_total") == 36
      and sim7.m.memory[symbols["_card"] + 16] == 4,
      "estado=%d total=%d cartao[8]=%d" % (
          sim7.var("_game_state"), sim7.var("_card_total"),
          sim7.m.memory[symbols["_card"] + 16]))
sim7.run(2.0)                           # cartao termina de desenhar
save_images(sim7, "/tmp/tiny-golf-card.ppm", "preview-card.png")
print("preview-card.png atualizado")
sim7.press(5, 0x02, 0.25)               # M volta ao titulo
sim7.run(1.0)
check("M no cartao volta ao titulo",
      sim7.var("_game_state") == 0,
      "estado=%d" % sim7.var("_game_state"))
check("nao travou (halted=False)", not sim7.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
