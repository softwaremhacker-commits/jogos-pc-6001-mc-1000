#!/usr/bin/env python3
"""Smoke test do binario do 3D FLIGHT SIMULATOR num emulador Z80.

EXIGE ROM B + PL48: binario de ~19 KB carregado em 0x0100
(modo gaming/TLOAD, entrada 0x0200), pilha no topo dos 48 KB.
Nao usa a BIOS: simula AY-3-8910 e porta 0x80, dispara a IRQ
de 368 Hz e confere a VRAM CG6 em 0x8000. Variaveis lidas
pelos enderecos do .map.

AY com direcao imposta (comeca reg7=0xFF de proposito): latch
de linha so com IOA saida, leitura so com IOB entrada.

Matriz (bits ativos em 0):
  Y1 (0xFD): A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
             1/joy-dir=10 9/fogo=20
  Y0 (0xFE): P=04  Y7 (0x7F): O=02  Y5 (0xDF): M=02
  Y4 (0xEF): espaco=08  Y2 (0xFB): B=01 (manete -/freio)

Cenarios: titulo/selecao de missao, M comeca (teclado),
manete/decolagem/curva/freio de manete, portao, stall,
pouso que completa a missao e avanca, queda/game over/
recomeco, fogo comeca (joystick) com pitch e curva.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "3d-flight-simulator"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/flight-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_score", "_lives", "_mission_no", "_altitude",
             "_airspeed", "_heading", "_throttle", "_pitch",
             "_bank", "_vspeed", "_fuel", "_gate_no",
             "_gates_passed", "_takeoffs_count",
             "_landings_count", "_crashes_count",
             "_missions_done", "_flight_state", "_pos_x",
             "_pos_y", "_stall_flag", "_objective",
             "_control_joystick_mode", "_ticks"):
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
        self.m.sp = 0xBFFF          # PL48: topo dos 48 KB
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

    def hold(self, pairs, sec):
        for line, mask in pairs:
            self.pressed[line] = mask
        self.run(sec)
        for line, mask in pairs:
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


def start_keyboard():
    sim = Sim()
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim


# ---------- cenario 1: titulo, missao, M comeca, decolagem
sim = Sim()
sim.run(2)
check("video CG6 (porta 0x80=0x98)", sim.video_mode == 0x98,
      hex(sim.video_mode or 0))
check("reg7 configurado no titulo (IOA saida, IOB entrada)",
      (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
check("sem violacao de direcao do AY",
      sim.direction_violations == 0,
      str(sim.direction_violations))
check("linhas varridas Y0/Y1/Y2/Y4/Y5/Y7",
      {0xFE, 0xFD, 0xFB, 0xEF, 0xDF, 0x7F} <= sim.latches_seen,
      str(sorted(hex(x) for x in sim.latches_seen)))
mem = sim.m.memory
check("modo de jogo: variaveis 0x0100 inicializadas",
      mem[0x103] == 0xFF and mem[0x104] == 0x01
      and mem[0x106] == 0x00 and mem[0x11B] == 0xFF
      and mem[0x120] == 0xC9 and mem[0x125] == 0xFF
      and mem[0x130] == 0xC9 and mem[0x163] == 0x00
      and mem[0x164] == 0x80 and mem[0x165] == 0x00
      and mem[0x166] == 0x82)
check("vetor IM1 aponta para a IRQ propria",
      mem[0x38] == 0xC3
      and (mem[0x39] | (mem[0x3A] << 8)) != 0x003B,
      hex(mem[0x39] | (mem[0x3A] << 8)))
check("titulo desenhado (ceu azul, solo verde, pista vermelha)",
      sim.colors()[2] > 5000 and sim.colors()[0] > 4000
      and sim.colors()[3] > 1500 and sim.colors()[1] > 500,
      str(sim.colors()))
save_images(sim, "/tmp/flight-title.ppm", "preview-title.png")
print("preview-title.png atualizado")
sim.press(0, 0x04)                      # P: missao 2
check("P no titulo seleciona a missao 2",
      sim.var("_mission_no") == 2, str(sim.var("_mission_no")))
sim.press(7, 0x02)                      # O: volta a missao 1
check("O no titulo volta a missao 1",
      sim.var("_mission_no") == 1, str(sim.var("_mission_no")))

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(1.5)
check("M comeca no modo teclado: solo, 3 vidas, objetivo decolar",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_lives") == 3
      and sim.var("_flight_state") == 0
      and sim.var("_objective") == 0
      and sim.var("_throttle") == 0,
      "vidas=%d estado=%d" % (sim.var("_lives"),
      sim.var("_flight_state")))
check("cabine CG6 desenhada (ceu/solo/pista/painel)",
      sim.colors()[2] > 4000 and sim.colors()[0] > 2000
      and sim.colors()[3] > 800 and sim.colors()[1] > 500,
      str(sim.colors()))
sim.hold([(5, 0x02)], 2.0)             # manete cheia
sim.hold([(5, 0x02), (1, 0x04)], 2.0)   # + Q cabra: decola   # M manete + Q cabra
sim.run(0.5)
check("manete sobe, aviao acelera e decola da pista",
      sim.var("_throttle") >= 60 and sim.var("_airspeed") >= 55
      and sim.var("_flight_state") == 1
      and sim.var("_takeoffs_count") == 1
      and sim.varu("_score") >= 200,
      "thr=%d spd=%d alt=%d pontos=%d" % (sim.var("_throttle"),
      sim.var("_airspeed"), sim.var("_altitude"),
      sim.varu("_score")))
h0 = sim.var("_heading")
sim.hold([(0, 0x04)], 2.5)              # P inclina a direita
check("P inclina (bank) e o rumo curva a direita",
      sim.var("_bank") > 10
      and (sim.var("_heading") - h0) % 360 >= 3,
      "bank=%d rumo %d -> %d" % (sim.var("_bank"), h0,
      sim.var("_heading")))
thr0 = sim.var("_throttle")
sim.hold([(2, 0x01)], 1.5)              # B reduz a manete
check("B reduz a manete", sim.var("_throttle") < thr0 - 5,
      "thr %d -> %d" % (thr0, sim.var("_throttle")))
check("sem violacao de direcao do AY no voo",
      sim.direction_violations == 0,
      str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: aproximacao com pista e portao a frente
poke_hold(sim, {"_flight_state": 1, "_altitude": 500,
                "_pos_x": 0, "_pos_y": -2200, "_heading": 0,
                "_airspeed": 85, "_throttle": 60, "_pitch": 2,
                "_bank": 0, "_gate_no": 0, "_objective": 1,
                "_vspeed": 0}, 0.3)
sim.run(0.4)
best = (0, None)
for _ in range(16):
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

# ---------- cenario 2: portao
sim2 = start_keyboard()
poke_hold(sim2, {"_flight_state": 1, "_altitude": 800,
                 "_pos_x": 0, "_pos_y": 2250, "_heading": 0,
                 "_airspeed": 90, "_throttle": 65, "_pitch": 2,
                 "_gate_no": 0, "_objective": 1}, 0.25)
sim2.run(1.5)
check("passar pelo portao pontua e avanca o objetivo",
      sim2.var("_gates_passed") >= 1
      and sim2.var("_gate_no") >= 1
      and sim2.varu("_score") >= 300,
      "portoes=%d pontos=%d" % (sim2.var("_gates_passed"),
      sim2.varu("_score")))

# ---------- cenario 3: stall
sim3 = start_keyboard()
sim3.poke("_altitude", 1200)
poke_hold(sim3, {"_flight_state": 1,
                 "_pos_x": 0, "_pos_y": 3000, "_heading": 0,
                 "_airspeed": 35, "_throttle": 0, "_pitch": 8,
                 "_objective": 1}, 0.8)
alt0 = 1200
stall_seen = sim3.var("_stall_flag")
sim3.run(0.8)
check("velocidade baixa gera stall e perda de altitude",
      stall_seen == 1
      and sim3.var("_altitude") < alt0
      and sim3.var("_vspeed") < -300,
      "stall=%d alt %d -> %d vsi=%d" % (stall_seen,
      alt0, sim3.var("_altitude"), sim3.var("_vspeed")))

# ---------- cenario 4: pouso completa a missao e avanca
sim4 = start_keyboard()
poke_hold(sim4, {"_flight_state": 1, "_altitude": 6,
                 "_pos_x": 0, "_pos_y": -500, "_heading": 0,
                 "_airspeed": 65, "_throttle": 45, "_pitch": 0,
                 "_bank": 0, "_vspeed": -400, "_gate_no": 3,
                 "_objective": 2}, 0.25)
sim4.run(9)
check("pouso suave na pista completa a missao e vai a proxima",
      sim4.var("_landings_count") == 1
      and sim4.var("_missions_done") == 1
      and sim4.var("_mission_no") == 2
      and sim4.var("_flight_state") == 0
      and sim4.varu("_score") >= 400,
      "pousos=%d missoes=%d missao=%d pontos=%d" % (
      sim4.var("_landings_count"), sim4.var("_missions_done"),
      sim4.var("_mission_no"), sim4.varu("_score")))

# ---------- cenario 5: queda, game over e recomeco
sim5 = start_keyboard()
sim5.poke("_lives", 1)
poke_hold(sim5, {"_flight_state": 1, "_altitude": 5,
                 "_pos_x": 2500, "_pos_y": 2500, "_heading": 0,
                 "_airspeed": 95, "_throttle": 70, "_pitch": -10,
                 "_vspeed": -800, "_objective": 1}, 0.25)
sim5.run(6)
check("bater no terreno perde a ultima vida e encerra",
      sim5.var("_crashes_count") == 1 and sim5.var("_lives") == 0,
      "quedas=%d vidas=%d" % (sim5.var("_crashes_count"),
      sim5.var("_lives")))
sim5.press(5, 0x02)                     # M: fim de jogo -> titulo
sim5.run(2.5)                           # titulo redesenha
sim5.press(5, 0x02)                     # M: titulo -> recomeca
sim5.run(2)
check("recomeco apos o fim com 3 vidas na pista",
      sim5.var("_lives") == 3 and sim5.var("_flight_state") == 0
      and sim5.varu("_score") == 0,
      "vidas=%d pontos=%d" % (sim5.var("_lives"),
      sim5.varu("_score")))

# ---------- cenario 6: fogo do joystick comeca (modo joystick)
sim6 = Sim()
sim6.run(2)
sim6.press(1, 0x20)                     # fogo / tecla 9
sim6.run(0.5)
check("fogo comeca no modo joystick",
      sim6.var("_control_joystick_mode") == 1
      and sim6.var("_lives") == 3)
sim6.hold([(1, 0x02)], 0.8)             # joystick cima: cabra
check("joystick cima cabra (pitch sobe)",
      sim6.var("_pitch") >= 4, "pitch=%d" % sim6.var("_pitch"))
sim6.hold([(1, 0x04)], 1.2)             # joystick baixo (bit Q)
check("joystick baixo pica no modo joystick (Q nao cancela)",
      sim6.var("_pitch") <= -4, "pitch=%d" % sim6.var("_pitch"))
poke_hold(sim6, {"_flight_state": 1, "_altitude": 900,
                 "_airspeed": 90, "_throttle": 65, "_pitch": 2,
                 "_heading": 0, "_objective": 1}, 0.25)
sim6.hold([(1, 0x10)], 2.5)             # joystick direita
check("joystick direita inclina e curva",
      sim6.var("_bank") > 10 and sim6.var("_heading") >= 3,
      "bank=%d rumo=%d" % (sim6.var("_bank"),
      sim6.var("_heading")))
check("nao travou (halted=False)", not sim6.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
