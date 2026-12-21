#!/usr/bin/env python3
"""Smoke test do binario do LIFT (ROM B + PL48) num emulador Z80 generico.

Sem BIOS: binario em 0x0100, entrada 0x0200 (gaming/TLOAD), AY e
porta 0x80 simulados, IRQ de 368 Hz, VRAM CG6 em 0x8000, pilha em
0xBFFF (48 KB da PL48). A simulacao do AY impoe a direcao do reg7
(comeca 0xFF de proposito): latch so com IOA saida, leitura so com
IOB entrada; sem reescrever o reg7 a cada varredura, nada aparece.
Matriz: Y1 A=01 I=02 Q=04 Y=08 1=10 fogo=20; Y0 P=04; Y5 M=02;
Y7 O=02; Y4 espaco=08.

Cenarios (maquina fresca cada um):
 1. titulo -> M comeca (teclado), P corre, O volta; sem pulo (Q nao sobe).
 2. queda por vao/poco ate andar inferior.
 3. elevador recolhe no terreo e sobe com o heroi; sair no andar.
 4. bandeira pontua; par do mesmo tipo em seguida da bonus.
 5. perseguidor encostando mata e refaz a fase.
 6. tempo acabando mata.
 7. ultima bandeira vence a fase com bonus de tempo, vai a fase 2.
 8. fase 10 vencida volta a fase 1 com volta 2.
 9. game over e recomeco.
10. fogo do joystick comeca (modo joystick): direita/esquerda.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "lift"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/lift-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_hero_x", "_hero_y", "_level_no", "_loop_no",
             "_score", "_lives", "_flags_left", "_flags_got",
             "_pair_bonuses", "_time_left", "_deaths_count",
             "_levels_cleared", "_hero_riding", "_enemy_x",
             "_enemy_y", "_enemy_on", "_elev_x", "_elev_y",
             "_elev_on", "_invuln",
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
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(2.2)                        # intro da fase
    return sim


# ---------- cenario 1: titulo, M comeca, correr, sem pulo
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
check("titulo desenhado (predio azul, andares amarelos, poco verde)",
      sim.colors()[2] > 5000 and sim.colors()[1] > 800
      and sim.colors()[0] > 300 and sim.colors()[3] > 300,
      str(sim.colors()))
save_images(sim, "/tmp/lift-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(2.2)
check("M comeca no modo teclado: fase 1, 3 vidas, 8 bandeiras, tempo",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_level_no") == 1 and sim.var("_lives") == 3
      and sim.var("_flags_left") == 8 and sim.var("_time_left") > 60,
      "fase=%d vidas=%d bandeiras=%d tempo=%d" % (
          sim.var("_level_no"), sim.var("_lives"),
          sim.var("_flags_left"), sim.var("_time_left")))
x0 = sim.var("_hero_x")
sim.hold(0, 0x04, 0.6)                  # P direita
check("P corre para a direita", sim.var("_hero_x") >= x0 + 8,
      "hero_x %d -> %d" % (x0, sim.var("_hero_x")))
sim.run(0.2)
x1 = sim.var("_hero_x")
sim.hold(7, 0x02, 0.6)                  # O esquerda
check("O corre para a esquerda", sim.var("_hero_x") <= x1 - 8,
      "hero_x %d -> %d" % (x1, sim.var("_hero_x")))
y0 = sim.var("_hero_y")
sim.hold(1, 0x04, 0.5)                  # Q: nao ha pulo
check("sem pulo: Q nao tira o heroi do chao",
      sim.var("_hero_y") == y0, "hero_y=%d" % sim.var("_hero_y"))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 50,
      str(sim.reg7_writes))

# previa de jogo: fase 6, 3 perseguidores, elevadores a meio caminho
poke_hold(sim, {"_level_no": 6, "_hero_x": 36, "_hero_y": 136,
                "_invuln": 0}, 0.3)
sim.run(0.5)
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

# ---------- cenario 2: queda pelo poco ate o terreo
sim2 = start_keyboard()
poke_hold(sim2, {"_hero_x": 28, "_hero_y": 68, "_invuln": 500}, 0.15)
poke_hold(sim2, {"_elev_y": 60}, 1.2)   # elevador longe do poco
sim2.run(0.6)
check("queda pelo poco pousa no terreo",
      sim2.var("_hero_y") == 170 and sim2.var("_lives") == 3,
      "hero_y=%d vidas=%d" % (sim2.var("_hero_y"), sim2.var("_lives")))

# ---------- cenario 3: elevador recolhe, sobe, heroi sai no andar
sim3 = start_keyboard()
poke_hold(sim3, {"_hero_x": 28, "_hero_y": 170, "_invuln": 500}, 0.15)
sim3.poke("_elev_y", 186)
min_y = [170]
sim3.run(2.4, sample=lambda s: min_y.__setitem__(
    0, min(min_y[0], s.var("_hero_y"))))
check("elevador recolhe no terreo e sobe com o heroi",
      min_y[0] <= 148, "hero_y min=%d riding=%d" % (
          min_y[0], sim3.var("_hero_riding")))
sim3.hold(0, 0x04, 0.9)                 # P: sai da cabine
sim3.run(0.8)
check("sair da cabine andando pousa num andar",
      sim3.var("_hero_riding") == -1
      and sim3.var("_hero_y") in (34, 68, 102, 136, 170),
      "hero=(%d,%d) riding=%d" % (sim3.var("_hero_x"),
      sim3.var("_hero_y"), sim3.var("_hero_riding")))

# ---------- cenario 4: bandeira e bonus do par em seguida
sim4 = start_keyboard()
poke_hold(sim4, {"_hero_x": 3, "_hero_y": 34, "_invuln": 900}, 0.2)
sim4.run(0.4)
check("primeira bandeira do par pontua +100",
      sim4.var("_flags_got") == 1 and sim4.varu("_score") >= 100
      and sim4.var("_pair_bonuses") == 0,
      "pontos=%d bandeiras=%d" % (sim4.varu("_score"),
      sim4.var("_flags_got")))
poke_hold(sim4, {"_hero_x": 67, "_hero_y": 68, "_invuln": 900}, 0.2)
sim4.run(0.4)
check("segunda do mesmo tipo em seguida paga bonus do par",
      sim4.var("_flags_got") == 2 and sim4.var("_pair_bonuses") == 1
      and sim4.varu("_score") >= 400,
      "pontos=%d pares=%d" % (sim4.varu("_score"),
      sim4.var("_pair_bonuses")))

# ---------- cenario 5: perseguidor encostando mata
sim5 = start_keyboard()
poke_hold(sim5, {"_hero_x": 40, "_hero_y": 170, "_enemy_x": 42,
                 "_enemy_y": 172, "_invuln": 0}, 0.25)
sim5.run(7)
check("perseguidor encostando perde vida e refaz a fase",
      sim5.var("_lives") == 2 and sim5.var("_deaths_count") == 1
      and sim5.var("_flags_left") == 8,
      "vidas=%d mortes=%d bandeiras=%d" % (sim5.var("_lives"),
      sim5.var("_deaths_count"), sim5.var("_flags_left")))

# ---------- cenario 6: tempo acabando mata
sim6 = start_keyboard()
sim6.poke("_time_left", 1)
sim6.run(4)
check("tempo acabando perde vida",
      sim6.var("_lives") == 2 and sim6.var("_deaths_count") == 1,
      "vidas=%d tempo=%d" % (sim6.var("_lives"),
      sim6.var("_time_left")))

# ---------- cenario 7: ultima bandeira vence com bonus de tempo
sim7 = start_keyboard()
sim7.poke("_flags_left", 1)
poke_hold(sim7, {"_hero_x": 3, "_hero_y": 34, "_invuln": 900}, 0.2)
sim7.run(5)
check("ultima bandeira vence a fase (bonus) e vai a fase 2",
      sim7.var("_level_no") == 2 and sim7.var("_levels_cleared") == 1
      and sim7.varu("_score") >= 500,
      "fase=%d vencidas=%d pontos=%d" % (sim7.var("_level_no"),
      sim7.var("_levels_cleared"), sim7.varu("_score")))

# ---------- cenario 8: fase 10 vencida volta a 1, volta 2
sim8 = start_keyboard()
poke_hold(sim8, {"_level_no": 10, "_invuln": 900}, 0.2)
sim8.run(0.4)
sim8.poke("_flags_left", 1)
poke_hold(sim8, {"_hero_x": 3, "_hero_y": 34, "_invuln": 900}, 0.2)
sim8.run(9)
check("vencer a fase 10 volta a fase 1 na volta 2",
      sim8.var("_level_no") == 1 and sim8.var("_loop_no") == 2
      and sim8.var("_levels_cleared") == 1,
      "fase=%d volta=%d" % (sim8.var("_level_no"),
      sim8.var("_loop_no")))

# ---------- cenario 9: game over e recomeco
sim9 = start_keyboard()
sim9.poke("_lives", 1)
poke_hold(sim9, {"_hero_x": 40, "_hero_y": 170, "_enemy_x": 42,
                 "_enemy_y": 172, "_invuln": 0, "_lives": 1}, 0.25)
sim9.run(3.5)
check("perder a ultima vida encerra o jogo",
      sim9.var("_lives") == 0 and sim9.var("_deaths_count") == 1,
      "vidas=%d" % sim9.var("_lives"))
sim9.run(1.5)
sim9.press(5, 0x02)                     # M: volta ao titulo
sim9.run(0.8)
sim9.press(5, 0x02)                     # M: recomeca
sim9.run(3.5)
check("fogo apos o fim recomeca com 3 vidas na fase 1",
      sim9.var("_lives") == 3 and sim9.var("_level_no") == 1
      and sim9.varu("_score") == 0,
      "vidas=%d fase=%d" % (sim9.var("_lives"),
      sim9.var("_level_no")))

# ---------- cenario 10: fogo do joystick comeca (modo joystick)
sim10 = Sim()
sim10.run(2)
sim10.press(1, 0x20)                    # fogo / tecla 9
sim10.run(2.2)
check("fogo comeca no modo joystick",
      sim10.var("_control_joystick_mode") == 1
      and sim10.var("_lives") == 3)
x0 = sim10.var("_hero_x")
sim10.hold(1, 0x10, 0.6)                # joystick direita
check("joystick direita corre", sim10.var("_hero_x") >= x0 + 8,
      "hero_x %d -> %d" % (x0, sim10.var("_hero_x")))
x1 = sim10.var("_hero_x")
sim10.hold(1, 0x08, 0.6)                # joystick esquerda
check("joystick esquerda corre", sim10.var("_hero_x") <= x1 - 8,
      "hero_x %d -> %d" % (x1, sim10.var("_hero_x")))
check("sem violacao de direcao do AY (joystick)",
      sim10.direction_violations == 0,
      str(sim10.direction_violations))
check("nao travou (halted=False)", not sim10.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
