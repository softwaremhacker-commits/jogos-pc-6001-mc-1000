#!/usr/bin/env python3
"""Smoke test do AMERICAN FOOTBALL num emulador Z80 generico.

Sem BIOS: carrega o binario em 0x0100, entra em 0x0200 (gaming/
TLOAD), simula AY-3-8910 (impondo a direcao do reg7, comecando
com a direcao errada de proposito) e a porta 0x80, dispara a
IRQ de 368 Hz e confere a VRAM CG6. Variaveis lidas pelo .map.

Matriz: Y1: A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
1/joy-dir=10 9/fogo=20; Y0: P=04; Y5: M=02; Y7: O=02;
Y4: espaco=08.

Cenarios: titulo/M comeca/menu RUN/Q corre; touchdown e posse
da CPU com defensor controlado; passe (lancamento e recepcao
ou incompleto); field goal; turnover on downs; first down;
relogio virando o quarto; fogo do joystick comeca e sobe.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "american-football"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/af-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_score_you", "_score_cpu", "_quarter", "_clock_sec",
             "_down_no", "_to_go", "_ball_yard", "_possession",
             "_phase", "_play_type", "_menu_sel", "_carrier_idx",
             "_px", "_py", "_rng_state", "_touchdowns",
             "_control_joystick_mode", "_ticks"):
    if name not in symbols:
        print("SMOKE TEST: FALHOU (sem simbolo", name, "no .map)")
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
        self.ay_regs[7] = 0xFF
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

    def poke(self, name, value):
        addr = symbols[name]
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def px(self, i):
        addr = symbols["_px"] + 2 * i
        v = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return v - 0x10000 if v & 0x8000 else v

    def py(self, i):
        addr = symbols["_py"] + 2 * i
        v = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return v - 0x10000 if v & 0x8000 else v

    def poke_px(self, i, v):
        addr = symbols["_px"] + 2 * i
        self.m.memory[addr] = v & 0xFF
        self.m.memory[addr + 1] = (v >> 8) & 0xFF

    def poke_py(self, i, v):
        addr = symbols["_py"] + 2 * i
        self.m.memory[addr] = v & 0xFF
        self.m.memory[addr + 1] = (v >> 8) & 0xFF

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


def start_keyboard():
    sim = Sim()
    sim.run(3)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim


def far_defense(sim):
    for i in range(5, 11):
        sim.poke_px(i, 20)
        sim.poke_py(i, 150)


# ---------- cenario 1: titulo, M comeca, RUN, Q corre
sim = Sim()
sim.run(3)
check("video CG6 (porta 0x80=0x98)", sim.video_mode == 0x98,
      hex(sim.video_mode or 0))
check("reg7 no titulo (IOA saida, IOB entrada)",
      (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
check("sem violacao de direcao do AY",
      sim.direction_violations == 0, str(sim.direction_violations))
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
check("titulo sobre o campo verde (verde+azul+vermelho)",
      sim.colors()[0] > 4000 and sim.colors()[2] > 2000
      and sim.colors()[3] > 500, str(sim.colors()))
save_images(sim, "/tmp/af-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca
sim.run(0.5)
check("M comeca: sua bola na 25, 1a p/ 10, Q1 2:00, menu RUN",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_phase") == 1 and sim.var("_possession") == 0
      and sim.var("_ball_yard") == 25 and sim.var("_down_no") == 1
      and sim.var("_to_go") == 10 and sim.var("_quarter") == 1
      and sim.var("_clock_sec") == 120 and sim.var("_menu_sel") == 0,
      "fase=%d bola=%d relogio=%d" % (sim.var("_phase"),
      sim.var("_ball_yard"), sim.var("_clock_sec")))
check("campo CG6 desenhado (verde domina)",
      sim.colors()[0] > 8000, str(sim.colors()))
sim.press(5, 0x02)                      # M confirma RUN (snap)
check("snap da corrida: fase de jogo, huddle -12s",
      sim.var("_phase") == 2 and sim.var("_play_type") == 0
      and sim.var("_clock_sec") == 108,
      "fase=%d relogio=%d" % (sim.var("_phase"),
      sim.var("_clock_sec")))
y0 = sim.py(0)
sim.hold(1, 0x04, 0.5)                  # Q sobe (modo teclado)
check("Q corre campo acima com a bola",
      sim.py(0) <= y0 - 8, "py %d -> %d" % (y0, sim.py(0)))
best = (0, None)
for _ in range(30):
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
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))

# ---------- cenario 2: touchdown, posse da CPU, seu defensor
sim2 = start_keyboard()
sim2.press(5, 0x02)                     # RUN
sim2.run(0.2, sample=lambda s: (far_defense(s),
                                s.poke_px(0, 61), s.poke_py(0, 44)))
sim2.hold(1, 0x04, 1.0)                 # Q ate a end zone
check("touchdown vale 7 pontos",
      sim2.var("_score_you") == 7 and sim2.var("_touchdowns") == 1,
      "YOU=%d fase=%d" % (sim2.var("_score_you"), sim2.var("_phase")))
check("placar espelhado no modo de jogo (0x0123)",
      sim2.m.memory[0x0123] == 7, str(sim2.m.memory[0x0123]))
sim2.poke("_rng_state", 3)              # CPU escolhe corrida
sim2.run(4.5)                           # mensagem + call + snap
check("posse passa p/ a CPU na 25 dela e ela joga",
      sim2.var("_possession") == 1 and sim2.var("_phase") in (2, 3)
      and sim2.var("_ball_yard") == 75,
      "posse=%d fase=%d bola=%d tipo=%d" % (sim2.var("_possession"),
      sim2.var("_phase"), sim2.var("_ball_yard"),
      sim2.var("_play_type")))
if sim2.var("_phase") == 2:
    dx0 = sim2.px(5)
    cy0 = sim2.py(0)
    sim2.hold(0, 0x04, 0.6)             # P move seu defensor
    check("P move o defensor azul; corredor da CPU desce",
          sim2.px(5) >= dx0 + 6 and sim2.py(0) > cy0,
          "def px %d->%d, cpu py %d->%d" % (dx0, sim2.px(5),
          cy0, sim2.py(0)))
else:
    check("P move o defensor azul; corredor da CPU desce", False,
          "fase inesperada %d" % sim2.var("_phase"))

# ---------- cenario 3: passe (menu, rota, lancamento)
sim3 = start_keyboard()
sim3.press(1, 0x01)                     # A desce no menu
check("A escolhe PASS no menu", sim3.var("_menu_sel") == 1,
      "menu=%d" % sim3.var("_menu_sel"))
sim3.press(5, 0x02)                     # snap do passe
check("fase de passe esperando o lancamento",
      sim3.var("_phase") == 3 and sim3.var("_play_type") == 1,
      "fase=%d" % sim3.var("_phase"))
ry0 = sim3.py(1)
sim3.run(1.2)
check("recebedor corre a rota campo acima",
      sim3.py(1) <= ry0 - 6, "py %d -> %d" % (ry0, sim3.py(1)))
phases = set()
sim3.pressed[5] = 0x02                  # M lanca
sim3.run(0.25, sample=lambda s: phases.add(s.var("_phase")))
sim3.pressed[5] = 0
sim3.run(2.5, sample=lambda s: phases.add(s.var("_phase")))
check("lancamento resolve a jogada (recepcao ou incompleto)",
      sim3.var("_phase") in (2, 6, 1)
      and (sim3.var("_down_no") == 2 or sim3.var("_carrier_idx") == 1
           or sim3.var("_possession") == 1),
      "fases=%s fase=%d carregador=%d descida=%d" %
      (sorted(phases), sim3.var("_phase"), sim3.var("_carrier_idx"),
      sim3.var("_down_no")))

# ---------- cenario 4: field goal
sim4 = start_keyboard()
sim4.poke("_ball_yard", 80)
sim4.press(1, 0x01)                     # PASS
sim4.press(1, 0x01)                     # KICK
check("menu chega em KICK", sim4.var("_menu_sel") == 2,
      "menu=%d" % sim4.var("_menu_sel"))
sim4.poke("_rng_state", 5)              # chute bom (33 < 78)
sim4.press(5, 0x02)                     # snap do chute
sim4.run(3)
check("field goal vale 3 e a bola vai p/ a CPU",
      sim4.var("_score_you") == 3 and sim4.var("_possession") == 1,
      "YOU=%d posse=%d fase=%d" % (sim4.var("_score_you"),
      sim4.var("_possession"), sim4.var("_phase")))

# ---------- cenario 5: turnover on downs
sim5 = start_keyboard()
sim5.poke("_ball_yard", 50)
sim5.poke("_down_no", 4)
sim5.poke("_to_go", 10)
sim5.press(5, 0x02)                     # RUN
sim5.run(2.4, sample=lambda s: (s.poke_px(0, 61), s.poke_py(0, 96),
                                s.poke_px(5, 61), s.poke_py(5, 96)))
sim5.run(0.5)
check("tackle na 4a descida: turnover on downs p/ a CPU",
      sim5.var("_possession") == 1 and sim5.var("_ball_yard") == 50,
      "posse=%d bola=%d fase=%d" % (sim5.var("_possession"),
      sim5.var("_ball_yard"), sim5.var("_phase")))

# ---------- cenario 6: first down
sim6 = start_keyboard()
sim6.poke("_ball_yard", 50)
sim6.poke("_to_go", 5)
sim6.press(5, 0x02)                     # RUN
sim6.run(2.4, sample=lambda s: (s.poke_px(0, 61), s.poke_py(0, 88),
                                s.poke_px(5, 61), s.poke_py(5, 88)))
sim6.run(0.5)
check("ganho alem do necessario: first down, bola avanca",
      sim6.var("_possession") == 0 and sim6.var("_down_no") == 1
      and sim6.var("_ball_yard") > 50,
      "descida=%d bola=%d" % (sim6.var("_down_no"),
      sim6.var("_ball_yard")))

# ---------- cenario 7: relogio vira o quarto
sim7 = start_keyboard()
sim7.press(5, 0x02)                     # RUN
sim7.poke("_clock_sec", 1)
sim7.run(1.8, sample=lambda s: far_defense(s))
check("relogio zerando vira p/ o 2o quarto",
      sim7.var("_quarter") == 2 and sim7.var("_clock_sec") > 100,
      "qtr=%d relogio=%d fase=%d" % (sim7.var("_quarter"),
      sim7.var("_clock_sec"), sim7.var("_phase")))

# ---------- cenario 8: fogo do joystick comeca e sobe
sim8 = Sim()
sim8.run(3)
sim8.press(1, 0x20)                     # fogo comeca
sim8.run(0.5)
check("fogo comeca no modo joystick",
      sim8.var("_control_joystick_mode") == 1
      and sim8.var("_phase") == 1)
sim8.press(1, 0x20)                     # fogo confirma RUN
y0 = sim8.py(0)
sim8.hold(1, 0x02, 0.5)                 # joystick sobe
check("joystick sobe com a bola",
      sim8.var("_phase") == 2 and sim8.py(0) <= y0 - 8,
      "fase=%d py %d->%d" % (sim8.var("_phase"), y0, sim8.py(0)))
check("nao travou (halted=False)", not sim8.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
