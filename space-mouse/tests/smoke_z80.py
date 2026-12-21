#!/usr/bin/env python3
"""Smoke test do binario do SPACE MOUSE MC-1000 (PL48) num emulador
Z80 generico.

Nao usa a BIOS do MC-1000: carrega o binario em 0x0100, entra em
0x0200 (modo gaming/TLOAD do z88dk), pilha em 0xBFFF (topo dos
48 KB da PL48), simula as portas do AY-3-8910 e a porta 0x80,
dispara o interrupt de 368 Hz e confere a VRAM (0x8000, CG6
128x192). Variaveis do jogo sao lidas/pocadas pelos enderecos do
.map do build (-m).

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
  1. titulo (previa) -> M comeca no modo teclado: torre 1,
     5 vidas, andar 0, oxigenio cheio; P/O correm; Q sobe pelo
     primeiro vao e pontua; ratos surgem e descem a torre.
  2. rato cai pelo vao do proprio piso e vira na parede.
  3. moeda de poder: pegar da poder; soco mata rato e pontua;
     com poder, cima quebra o teto e sobe.
  4. porta trancada barra sem chave e abre com chave.
  5. rato pega Alice sem poder: perde vida e renasce.
  6. oxigenio zerado com 1 vida: fim de jogo.
  7. topo da torre: vence, bonus e torre 2 com portas.
  8. fogo do joystick comeca no modo joystick: direita e
     cima (bit I) sobem; previa de jogo capturada com ratos.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "space-mouse"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/space-mouse-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_alice_x", "_alice_floor", "_score", "_lives",
             "_stage", "_tower_height", "_cam_floor", "_oxygen",
             "_power_timer", "_keys_held", "_kills", "_mice_on",
             "_coin_on", "_coin_x", "_coin_floor",
             "_invuln_timer", "_difficulty", "_game_state",
             "_gap1_x", "_door_on", "_broken_x", "_mouse_on",
             "_mouse_x", "_mouse_floor", "_mouse_dir",
             "_mouse_type", "_mouse_fall",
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

    def run(self, sec):
        steps = int(sec * 368)
        for _ in range(steps):
            self.m.ticks_to_stop = 3579545 // 368
            self.m.run()
            self.m.on_handle_active_int()

    def press(self, line, mask, sec=0.6):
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
    sim.run(4)                          # desenho do titulo
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(4)                          # cena + banner da torre
    return sim


# 1. titulo + teclado
sim = Sim()
sim.run(4)
check("video CG6 CSS=0 (porta 0x80 = 0x98)", sim.video_mode == 0x98,
      hex(sim.video_mode or 0))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 10,
      str(sim.reg7_writes))
check("linhas Y0/Y1/Y4/Y5/Y7 varridas",
      {0xFE, 0xFD, 0xEF, 0xDF, 0x7F} <= sim.latches_seen,
      str(sorted(hex(x) for x in sim.latches_seen)))
check("sem violacao de direcao do AY",
      sim.direction_violations == 0, str(sim.direction_violations))
check("titulo com as 4 cores", all(c > 100 for c in sim.colors()),
      str(sim.colors()))
save_images(sim, PPM, "preview-title.png")
sim.press(5, 0x02)                      # M
sim.run(4)
check("M comeca no modo teclado",
      sim.var("_control_joystick_mode") == 0 and
      sim.var("_stage") == 1 and sim.var("_lives") == 5 and
      sim.var("_alice_floor") == 0 and sim.var("_oxygen") > 1000,
      "torre=%d vidas=%d andar=%d o2=%d" % (
          sim.var("_stage"), sim.var("_lives"),
          sim.var("_alice_floor"), sim.var("_oxygen")))
check("pagina do modo de jogo reinicializada",
      sim.m.memory[0x0120] == 0xC9 and sim.m.memory[0x0130] == 0xC9)
x0 = sim.var("_alice_x")
sim.hold(0, 0x04, 0.5)                  # P direita
check("P corre para a direita", sim.var("_alice_x") > x0 + 8,
      "%d -> %d" % (x0, sim.var("_alice_x")))
sim.hold(7, 0x02, 0.5)                  # O esquerda
check("O corre para a esquerda", sim.var("_alice_x") < x0 + 8,
      str(sim.var("_alice_x")))
sim.poke("_alice_x", 58)
sim.press(1, 0x04)                      # Q sobe (teclado)
sim.run(1)
check("Q sobe pelo primeiro vao e pontua",
      sim.var("_alice_floor") == 1 and sim.var("_score") >= 10,
      "andar=%d pts=%d" % (sim.var("_alice_floor"),
                           sim.var("_score")))
sim.run(8)
check("ratos surgem e descem a torre", sim.var("_mice_on") > 0,
      "ratos=%d" % sim.var("_mice_on"))

# 2. rato cai pelo vao e vira na parede
sim = start_keyboard()
sim.poke("_invuln_timer", 10000)        # rato do teste nao mata
gap2 = sim.byte("_gap1_x", 2)
sim.poke_byte("_mouse_on", 0, 1)
sim.poke_byte("_mouse_type", 0, 0)
sim.poke_byte("_mouse_floor", 0, 2)
sim.poke_byte("_mouse_x", 0, gap2 + 2)  # centro sobre o vao
sim.poke_byte("_mouse_dir", 0, 1)
sim.run(1.5)
check("rato cai pelo vao do piso",
      sim.byte("_mouse_floor", 0) < 2,
      "piso=%d" % sim.byte("_mouse_floor", 0))
for i in range(14):
    sim.poke_byte("_mouse_on", i, 0)
sim.poke_byte("_mouse_on", 1, 1)
sim.poke_byte("_mouse_type", 1, 0)
sim.poke_byte("_mouse_floor", 1, 0)   # chao solido, sem vao
sim.poke_byte("_mouse_x", 1, 110)
sim.poke_byte("_mouse_dir", 1, 1)
sim.poke_byte("_mouse_fall", 1, 0)
sim.run(0.6)
d = sim.byte("_mouse_dir", 1)
check("rato vira na parede", d == 0xFF, "dir=%d" % d)

# 3. moeda de poder, soco e quebra de teto
sim = start_keyboard()
sim.poke("_coin_on", 1)
sim.poke("_coin_x", sim.var("_alice_x"))
sim.poke("_coin_floor", 0)
sim.run(0.5)
check("pegar a moeda da poder", sim.var("_power_timer") > 100,
      "poder=%d" % sim.var("_power_timer"))
sim.poke_byte("_mouse_on", 0, 1)
sim.poke_byte("_mouse_type", 0, 0)
sim.poke_byte("_mouse_floor", 0, 0)
sim.poke_byte("_mouse_x", 0, sim.var("_alice_x"))
sim.poke_byte("_mouse_dir", 0, 1)
score0 = sim.var("_score")
sim.run(0.5)
check("com poder, soco mata o rato e pontua",
      sim.var("_kills") >= 1 and sim.var("_score") > score0,
      "abates=%d pts=%d" % (sim.var("_kills"), sim.var("_score")))
# longe do vao do piso 1 (vao em 56..71): poder quebra o teto
sim.poke("_alice_x", 100)
sim.press(1, 0x04)                      # Q
sim.run(1)
check("com poder, cima quebra o teto e sobe",
      sim.var("_alice_floor") == 1 and
      sim.byte("_broken_x", 1) < 200,
      "andar=%d quebrado=%d" % (sim.var("_alice_floor"),
                                sim.byte("_broken_x", 1)))

# 4. porta trancada
sim = start_keyboard()
sim.poke_byte("_door_on", 1, 1)         # porta no vao do piso 1
sim.poke("_keys_held", 0)
sim.poke("_alice_x", 58)
sim.press(1, 0x04)
sim.run(0.8)
check("porta trancada barra sem chave",
      sim.var("_alice_floor") == 0, str(sim.var("_alice_floor")))
sim.poke("_keys_held", 1)
sim.press(1, 0x04)
sim.run(1)
check("chave abre a porta e sobe",
      sim.var("_alice_floor") == 1 and sim.var("_keys_held") == 0 and
      sim.byte("_door_on", 1) == 0,
      "andar=%d chaves=%d" % (sim.var("_alice_floor"),
                              sim.var("_keys_held")))

# 5. rato pega Alice
sim = start_keyboard()
sim.poke("_invuln_timer", 0)
sim.poke("_power_timer", 0)
sim.poke_byte("_mouse_on", 0, 1)
sim.poke_byte("_mouse_floor", 0, 0)
sim.poke_byte("_mouse_x", 0, sim.var("_alice_x"))
sim.poke_byte("_mouse_dir", 0, 1)
sim.run(0.5)
check("rato pega Alice: perde vida",
      sim.var("_lives") == 4, str(sim.var("_lives")))
sim.run(3)
check("Alice renasce e o jogo continua",
      sim.var("_game_state") == 1 and sim.var("_lives") == 4,
      "estado=%d" % sim.var("_game_state"))

# 6. oxigenio zerado com 1 vida
sim = start_keyboard()
sim.poke("_lives", 1)
sim.poke("_oxygen", 5)
sim.run(4)
check("sem oxigenio e sem vidas: fim de jogo",
      sim.var("_lives") == 0 and sim.var("_game_state") == 4,
      "vidas=%d estado=%d" % (sim.var("_lives"),
                              sim.var("_game_state")))

# 7. topo da torre
sim = start_keyboard()
h = sim.var("_tower_height")
sim.poke("_alice_floor", h - 1)
sim.poke("_cam_floor", h - 9)
gap_top = sim.byte("_gap1_x", h)
sim.poke("_alice_x", gap_top + 2)
score0 = sim.var("_score")
sim.hold(1, 0x04, 0.8)                  # Q sobe ao telhado
sim.run(1)
check("chegar ao telhado vence a torre com bonus",
      sim.var("_score") >= score0 + 1000,
      "pts=%d" % sim.var("_score"))
sim.run(9)
check("torre 2 comeca (com portas)",
      sim.var("_stage") == 2 and sim.var("_alice_floor") == 0,
      "torre=%d andar=%d" % (sim.var("_stage"),
                             sim.var("_alice_floor")))

# 8. joystick + previa de jogo
sim = Sim()
sim.run(4)
sim.press(1, 0x20)                      # fogo comeca (joystick)
sim.run(4)
check("fogo comeca no modo joystick",
      sim.var("_control_joystick_mode") == 1 and
      sim.var("_stage") == 1)
x0 = sim.var("_alice_x")
sim.hold(1, 0x10, 0.5)                  # direita do joystick
check("joystick direita corre", sim.var("_alice_x") > x0 + 8,
      "%d -> %d" % (x0, sim.var("_alice_x")))
sim.poke("_alice_x", 58)
sim.press(1, 0x02)                      # cima do joystick (bit I)
sim.run(1)
check("joystick cima sobe pelo vao",
      sim.var("_alice_floor") == 1, str(sim.var("_alice_floor")))
sim.run(9)
check("previa com ratos na tela", sim.var("_mice_on") > 0 and
      all(c > 100 for c in sim.colors()),
      "ratos=%d cores=%s" % (sim.var("_mice_on"), sim.colors()))
# captura num quadro completo (Alice desenhada), nao no meio do
# erase/draw incremental
for _ in range(40):
    sim.run(0.05)
    ax, af = sim.var("_alice_x"), sim.var("_alice_floor")
    ay = 182 - (af - sim.var("_cam_floor")) * 17 - 8
    lit = sum(1 for yy in range(ay, ay + 8)
              for xx in range(ax, ax + 12)
              if sim.pixel(xx, yy) != 2)
    if lit > 42 and sim.var("_mice_on") > 0:
        break
save_images(sim, PPM, "preview.png")

print()
if all(checks):
    print("SMOKE TEST: OK (%d/%d verificacoes)" %
          (len(checks), len(checks)))
else:
    print("SMOKE TEST: FALHOU (%d/%d)" %
          (sum(1 for c in checks if c), len(checks)))
    sys.exit(1)
