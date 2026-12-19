#!/usr/bin/env python3
"""Smoke test do Amida Mushi num emulador Z80 generico (sem BIOS):
binario em 0x0100, entrada 0x0200 (gaming/TLOAD), AY e porta 0x80
simulados, IRQ de 368 Hz, VRAM CG6 128x192 em 0x8000. O AY comeca
com reg7=0xFF de proposito: se o jogo nao reescrever o reg7 a cada
varredura, nenhuma tecla aparece. Matriz: Y1(0xFD) A=01 I=02 Q=04
Y=08 1=10 9/fogo=20; Y0(0xFE) P=04; Y5(0xDF) M=02; Y7(0x7F) O=02;
Y4(0xEF) espaco=08. Cenarios: titulo/teclado/escolher trilho/
degrau troca de trilho/pulo lateral/premio; joystick/armadilha;
rodada 5 -> fim da partida -> titulo. force_layout e o gancho que
fixa a escada (so o degrau entre os trilhos 0-1 no nivel 0) e os
resultados em ordem (flor, mel, folha, nada, espinho, aranha)
para o teste ser deterministico.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "amida-mushi"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/amida-mushi-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_score", "_best_score", "_round_no", "_phase",
             "_start_rail", "_insect_rail", "_insect_y",
             "_hops_left", "_swaps", "_prizes", "_traps",
             "_last_points", "_last_outcome", "_rung_mask",
             "_outcome", "_force_layout", "_control_joystick_mode",
             "_ticks"):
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

    def var(self, name):
        addr = symbols[name]
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def poke(self, name, value):
        addr = symbols[name]
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def arr(self, name, i):
        addr = symbols[name] + 2 * i
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def pixel(self, x, y):
        b = self.m.memory[0x8000 + y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3

    def non_green(self, y0=0, y1=192):
        return sum(1 for y in range(y0, y1) for x in range(128)
                   if self.pixel(x, y) != 0)

    def wait_phase(self, phase, timeout=12.0):
        waited = 0.0
        while self.var("_phase") != phase and waited < timeout:
            self.run(0.25)
            waited += 0.25
        return self.var("_phase") == phase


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


# fases: 0 escolher trilho, 1 descendo, 2 resultado, 3 fim da partida
# ---------- cenario 1: titulo, teclado, degrau, pulo, premio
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
check("tela de titulo desenhada", sim.non_green() > 1500,
      str(sim.non_green()))
save_images(sim, "/tmp/amida-mushi-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.poke("_force_layout", 1)
sim.press(5, 0x02)                  # M comeca (teclado)
sim.run(1.5)
check("M comeca: rodada 1, escolhendo trilho, 3 pulos",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_round_no") == 1 and sim.var("_phase") == 0
      and sim.var("_start_rail") == 2 and sim.var("_hops_left") == 3
      and sim.var("_score") == 0,
      "rodada=%d fase=%d trilho=%d" % (sim.var("_round_no"),
      sim.var("_phase"), sim.var("_start_rail")))
check("layout forcado: so o degrau 0-1 e resultados em ordem",
      sim.arr("_rung_mask", 0) == 1
      and all(sim.arr("_rung_mask", i) == 0 for i in range(1, 11))
      and [sim.arr("_outcome", i) for i in range(6)] == list(range(6)))
sim.press(7, 0x02, 0.2)             # O
sim.press(7, 0x02, 0.2)             # O -> trilho 0
check("O escolhe o trilho 0", sim.var("_start_rail") == 0,
      str(sim.var("_start_rail")))
sim.press(0, 0x04, 0.2)             # P -> 1
check("P escolhe o trilho 1", sim.var("_start_rail") == 1)
sim.press(7, 0x02, 0.2)             # O -> 0 de novo
sim.press(5, 0x02, 0.15)            # M solta o inseto
check("M solta o inseto (descendo)", sim.var("_phase") == 1,
      str(sim.var("_phase")))
sim.run(0.9)
save_images(sim, PPM, "preview.png")
print("preview.png atualizado")
sim.run(1.55)
check("degrau obriga a trocar do trilho 0 para o 1",
      sim.var("_swaps") == 1 and sim.var("_insect_rail") == 1
      and sim.var("_phase") == 1,
      "trocas=%d trilho=%d y=%d" % (sim.var("_swaps"),
      sim.var("_insect_rail"), sim.var("_insect_y")))
sim.press(0, 0x04, 0.15)            # P pula para o trilho 2
sim.run(0.8)
check("pulo lateral gasta 1 pulo e muda de trilho",
      sim.var("_hops_left") == 2 and sim.var("_insect_rail") == 2,
      "pulos=%d trilho=%d" % (sim.var("_hops_left"),
      sim.var("_insect_rail")))
check("chega ao resultado", sim.wait_phase(2))
check("folha no trilho 2: +20 pontos, 1 premio",
      sim.var("_last_points") == 20 and sim.var("_score") == 20
      and sim.var("_prizes") == 1 and sim.var("_traps") == 0,
      "pontos=%d total=%d" % (sim.var("_last_points"),
      sim.var("_score")))
check("placar espelhado (SCOREA=pontos/10)",
      mem[0x123] == 2 and mem[0x124] == sim.var("_best_score") // 10)
check("rodada 2 comeca escolhendo trilho",
      sim.wait_phase(0) and sim.var("_round_no") == 2
      and sim.var("_hops_left") == 3)
check("escada sorteada: degraus nao se tocam, resultados permutados",
      all(not (sim.arr("_rung_mask", lv) & (sim.arr("_rung_mask", lv) << 1))
          for lv in range(11))
      and sorted(sim.arr("_outcome", i) for i in range(6)) == list(range(6)))
sim.run(1.5)                        # espera o desenho do tabuleiro
sim.press(5, 0x02, 0.15)            # solta na rodada 2 (escada cheia)
sim.run(1.55)
save_images(sim, PPM, "preview.png")
print("preview.png atualizado (rodada 2)")
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: joystick, pulo e armadilha
sim2 = Sim()
sim2.run(2)
sim2.poke("_force_layout", 1)
sim2.press(1, 0x20)                 # fogo comeca
sim2.run(1.5)
check("fogo comeca no modo joystick",
      sim2.var("_control_joystick_mode") == 1
      and sim2.var("_phase") == 0 and sim2.var("_start_rail") == 2)
for _ in range(3):
    sim2.press(1, 0x10, 0.2)        # joystick direita -> trilho 5
check("joystick direita escolhe o trilho 5",
      sim2.var("_start_rail") == 5, str(sim2.var("_start_rail")))
sim2.press(1, 0x20, 0.15)           # fogo solta
sim2.run(0.6)
sim2.press(1, 0x08, 0.15)           # joystick esquerda: pula p/ 4
sim2.run(0.8)
check("joystick esquerda pula de trilho na descida",
      sim2.var("_hops_left") == 2 and sim2.var("_insect_rail") == 4,
      "pulos=%d trilho=%d" % (sim2.var("_hops_left"),
      sim2.var("_insect_rail")))
check("chega ao resultado (joystick)", sim2.wait_phase(2))
check("espinho no trilho 4: -50, total nao fica negativo",
      sim2.var("_last_points") == -50 and sim2.var("_score") == 0
      and sim2.var("_traps") == 1,
      "pontos=%d total=%d" % (sim2.var("_last_points"),
      sim2.var("_score")))
check("nao travou (halted=False)", not sim2.m.halted)

# ---------- cenario 3: rodada 5 -> fim da partida -> titulo
sim3 = Sim()
sim3.run(2)
sim3.poke("_force_layout", 1)
sim3.press(5, 0x02)
sim3.run(1.5)
poke_hold(sim3, {"_round_no": 5, "_score": 200}, 0.2)
sim3.press(7, 0x02, 0.2)            # O
sim3.press(7, 0x02, 0.2)            # O -> trilho 0
sim3.press(5, 0x02, 0.15)           # solta; degrau leva ao 1 (mel)
check("chega ao resultado da rodada 5", sim3.wait_phase(2))
check("mel no trilho 1: +50 sobre os 200",
      sim3.var("_last_points") == 50 and sim3.var("_score") == 250,
      "pontos=%d total=%d" % (sim3.var("_last_points"),
      sim3.var("_score")))
check("fim da partida apos 5 rodadas, melhor registrado",
      sim3.wait_phase(3) and sim3.var("_best_score") == 250,
      "fase=%d melhor=%d" % (sim3.var("_phase"),
      sim3.var("_best_score")))
check("recorde espelhado (SCOREB=melhor/10)",
      sim3.m.memory[0x124] == 25, str(sim3.m.memory[0x124]))
sim3.press(4, 0x08, 0.3)            # ESPACO volta ao titulo
sim3.run(2.5)
check("espaco volta ao titulo", sim3.non_green(0, 14) > 200,
      str(sim3.non_green(0, 14)))

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
