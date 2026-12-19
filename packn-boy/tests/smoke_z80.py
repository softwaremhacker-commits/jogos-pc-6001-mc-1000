#!/usr/bin/env python3
"""Smoke test do binario do PACK'N BOY num emulador Z80 generico.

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
  1. titulo -> M comeca (teclado): 3 vidas, nivel 1, 131
     pastilhas, PRONTO, heroi anda e come pastilha, fantasma
     sai da casa.
  2. movimento nos 4 sentidos pelo teclado (P/O/Q/A) a partir
     de um cruzamento, com fantasmas presos na casa via poke.
  3. pastilha de poder inverte os fantasmas; comer fantasma
     assustado pontua 200 e os olhos voltam para a casa.
  4. fruta bonus aparece nas 50 pastilhas e e comida.
  5. tunel lateral atravessa para o outro lado.
  6. ultima pastilha fecha a fase e abre o nivel 2.
  7. fantasma encostando mata: perde vida e renasce.
  8. fogo do joystick comeca (modo joystick): 4 direcoes.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "packn-boy"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/packn-boy-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_player_x", "_player_y", "_player_dir", "_score",
             "_lives", "_level", "_dots_left", "_dots_eaten",
             "_fright_timer", "_chain", "_game_state", "_fruit_on",
             "_deaths", "_ghosts_eaten", "_ghost_x", "_ghost_y",
             "_ghost_dir", "_ghost_state", "_ghost_scared",
             "_ghost_timer", "_control_joystick_mode", "_ticks"):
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

    def var(self, name, idx=0):
        addr = symbols[name] + idx * 2
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def varu(self, name):
        addr = symbols[name]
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


def keep_ghosts_home(sim):
    """Prende os 4 fantasmas na casa (teste de movimento)."""
    for i in range(4):
        sim.poke("_ghost_state", 0, i)
        sim.poke("_ghost_timer", 9999, i)


def run_safe(sim, sec):
    sim.run(sec, sample=keep_ghosts_home)


def hold_safe(sim, line, mask, sec):
    sim.pressed[line] = mask
    sim.run(sec, sample=keep_ghosts_home)
    sim.pressed[line] = 0


def start_keyboard():
    sim = Sim()
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim


def wait_state(sim, state, timeout=8.0):
    t = 0.0
    while sim.var("_game_state") != state and t < timeout:
        sim.run(0.25)
        t += 0.25
    return sim.var("_game_state") == state


def wait_play(sim):
    wait_state(sim, 2)                  # desenha fase + PRONTO


# ---------- cenario 1: titulo, M comeca, come pastilha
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
check("tela de titulo desenhada (fundo azul, amarelo, vermelho, verde)",
      sim.colors()[2] > 15000 and sim.colors()[1] > 500
      and sim.colors()[3] > 200 and sim.colors()[0] > 500,
      str(sim.colors()))
save_images(sim, "/tmp/packn-boy-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
wait_state(sim, 1)
check("M comeca no modo teclado: PRONTO, 3 vidas, nivel 1, 131 pastilhas",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_game_state") == 1
      and sim.var("_lives") == 3 and sim.var("_level") == 1
      and sim.var("_dots_left") == 131 and sim.varu("_score") == 0,
      "estado=%d vidas=%d nivel=%d pastilhas=%d" % (
          sim.var("_game_state"), sim.var("_lives"),
          sim.var("_level"), sim.var("_dots_left")))
for _ in range(20):
    if sim.colors()[0] > 3000:
        break
    sim.run(0.25)
check("labirinto CG6 desenhado (azul, verde, amarelo, vermelho)",
      sim.colors()[2] > 12000 and sim.colors()[0] > 3000
      and sim.colors()[1] > 500 and sim.colors()[3] > 50,
      str(sim.colors()))
wait_play(sim)
sim.run(1.5)
check("heroi anda sozinho e come pastilha (pontos sobem)",
      sim.var("_game_state") == 2 and sim.varu("_score") >= 10
      and sim.var("_dots_left") < 131,
      "pontos=%d pastilhas=%d pos=(%d,%d)" % (
          sim.varu("_score"), sim.var("_dots_left"),
          sim.var("_player_x"), sim.var("_player_y")))
for _ in range(24):
    if sim.var("_ghost_state", 1) != 0:
        break
    sim.run(0.25)
check("fantasma sai da casa depois da largada",
      sim.var("_ghost_state", 1) != 0 or sim.var("_ghost_state", 2) != 0,
      "estados=%s" % [sim.var("_ghost_state", i) for i in range(4)])
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: melhor quadro de uma janela curta
best = (0, None)
for _ in range(30):
    sim.run(0.05)
    score_px = sim.colors()[1] + sim.colors()[3]
    if score_px > best[0]:
        best = (score_px, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: 4 sentidos pelo teclado
sim2 = start_keyboard()
wait_play(sim2)
# cruzamento em (6,15): x=48, y=16+15*8=136
for name, line, mask, axis, delta in (
        ("P vai para a direita", 0, 0x04, "_player_x", 1),
        ("O vai para a esquerda", 7, 0x02, "_player_x", -1),
        ("Q sobe (modo teclado)", 1, 0x04, "_player_y", -1),
        ("A desce", 1, 0x01, "_player_y", 1)):
    def place(s):
        keep_ghosts_home(s)
        s.poke("_player_x", 48)
        s.poke("_player_y", 136)
    sim2.run(0.15, sample=place)
    before = sim2.var(axis)
    hold_safe(sim2, line, mask, 0.6)
    after = sim2.var(axis)
    check(name, (after - before) * delta >= 8,
          "%s %d -> %d" % (axis, before, after))

# ---------- cenario 3: poder inverte, come fantasma, olhos voltam
sim3 = start_keyboard()
wait_play(sim3)


def place_power(s):
    keep_ghosts_home(s)
    s.poke("_player_x", 8)              # tile (1,3): poder
    s.poke("_player_y", 40)
    s.poke("_player_dir", 0)


sim3.run(0.2, sample=place_power)
run_safe(sim3, 0.4)
check("pastilha de poder inverte os fantasmas (50 pts)",
      sim3.var("_fright_timer") > 0
      and sim3.var("_ghost_scared", 0) == 1
      and sim3.varu("_score") >= 50,
      "poder=%d assustado=%d pontos=%d" % (
          sim3.var("_fright_timer"), sim3.var("_ghost_scared", 0),
          sim3.varu("_score")))
score_before = sim3.varu("_score")
px, py = sim3.var("_player_x"), sim3.var("_player_y")
sim3.poke("_ghost_x", px, 0)
sim3.poke("_ghost_y", py, 0)
sim3.poke("_ghost_state", 2, 0)         # ativo
sim3.poke("_ghost_scared", 1, 0)
sim3.poke("_fright_timer", 300)
sim3.run(0.6)
check("comer fantasma assustado pontua 200 e vira olhos",
      sim3.var("_ghosts_eaten") >= 1
      and sim3.varu("_score") >= score_before + 200
      and sim3.var("_ghost_state", 0) in (3, 4, 1, 2),
      "comidos=%d pontos=%d estado0=%d" % (
          sim3.var("_ghosts_eaten"), sim3.varu("_score"),
          sim3.var("_ghost_state", 0)))
seen_states = set()
for _ in range(80):
    sim3.run(0.1, sample=lambda s: [s.poke("_ghost_state", 0, i)
                                    for i in (1, 2, 3)])
    seen_states.add(sim3.var("_ghost_state", 0))
check("olhos voltam para a casa e o fantasma renasce",
      4 in seen_states or 1 in seen_states,
      "estados vistos=%s" % sorted(seen_states))

# ---------- cenario 4: fruta bonus
sim4 = start_keyboard()
wait_play(sim4)
sim4.poke("_dots_eaten", 49)


def place_dot(s):
    keep_ghosts_home(s)
    s.poke("_player_x", 48)             # tile (6,15) com pastilha
    s.poke("_player_y", 136)
    s.poke("_player_dir", 0)


sim4.run(0.2, sample=place_dot)
run_safe(sim4, 0.4)
check("fruta bonus aparece ao comer 50 pastilhas",
      sim4.var("_fruit_on") == 1,
      "fruta=%d comidas=%d" % (sim4.var("_fruit_on"),
                               sim4.var("_dots_eaten")))
score_before = sim4.varu("_score")


def place_fruit(s):
    keep_ghosts_home(s)
    s.poke("_player_x", 56)             # tile da fruta (7,15)
    s.poke("_player_y", 136)
    s.poke("_player_dir", 0)


sim4.run(0.2, sample=place_fruit)
run_safe(sim4, 0.4)
check("comer a fruta pontua o bonus",
      sim4.var("_fruit_on") == 0
      and sim4.varu("_score") >= score_before + 100,
      "fruta=%d pontos %d -> %d" % (sim4.var("_fruit_on"),
                                    score_before, sim4.varu("_score")))

# ---------- cenario 5: tunel lateral
sim5 = start_keyboard()
wait_play(sim5)


def place_tunnel(s):
    keep_ghosts_home(s)
    s.poke("_player_x", 8)              # tile (1,10), boca do tunel
    s.poke("_player_y", 96)
    s.poke("_player_dir", 1)


sim5.run(0.15, sample=place_tunnel)
max_x = [0]
sim5.pressed[7] = 0x02                  # O: esquerda
sim5.run(1.2, sample=lambda s: (keep_ghosts_home(s),
                                max_x.__setitem__(
                                    0, max(max_x[0],
                                           s.var("_player_x")))))
sim5.pressed[7] = 0
check("tunel lateral atravessa para o outro lado",
      max_x[0] > 110, "player_x maximo=%d" % max_x[0])

# ---------- cenario 6: fim de fase
sim6 = start_keyboard()
wait_play(sim6)
sim6.poke("_dots_left", 1)
sim6.run(0.2, sample=place_dot)
run_safe(sim6, 0.4)
check("ultima pastilha fecha a fase",
      sim6.var("_game_state") == 4,
      "estado=%d pastilhas=%d" % (sim6.var("_game_state"),
                                  sim6.var("_dots_left")))
for _ in range(32):
    if sim6.var("_level") == 2 and sim6.var("_dots_left") > 120:
        break
    run_safe(sim6, 0.25)
check("nivel 2 abre com o labirinto cheio de novo",
      sim6.var("_level") == 2 and sim6.var("_dots_left") > 120,
      "nivel=%d pastilhas=%d estado=%d" % (
          sim6.var("_level"), sim6.var("_dots_left"),
          sim6.var("_game_state")))

# ---------- cenario 7: morte
sim7 = start_keyboard()
wait_play(sim7)
px, py = sim7.var("_player_x"), sim7.var("_player_y")
sim7.poke("_ghost_x", px, 0)
sim7.poke("_ghost_y", py, 0)
sim7.poke("_ghost_state", 2, 0)
sim7.poke("_ghost_scared", 0, 0)
sim7.poke("_fright_timer", 0)
for _ in range(32):
    if sim7.var("_lives") == 2 and sim7.var("_game_state") in (1, 2):
        break
    sim7.run(0.25)
check("fantasma encostando mata: perde vida e renasce",
      sim7.var("_deaths") >= 1 and sim7.var("_lives") == 2
      and sim7.var("_game_state") in (1, 2),
      "mortes=%d vidas=%d estado=%d" % (sim7.var("_deaths"),
                                        sim7.var("_lives"),
                                        sim7.var("_game_state")))

# ---------- cenario 8: fogo do joystick comeca, 4 direcoes
sim8 = Sim()
sim8.run(2)
sim8.press(1, 0x20)                     # fogo / tecla 9
wait_state(sim8, 1)
check("fogo comeca no modo joystick",
      sim8.var("_control_joystick_mode") == 1
      and sim8.var("_lives") == 3
      and sim8.var("_dots_left") == 131)
wait_play(sim8)
for name, mask, axis, delta in (
        ("joystick direita", 0x10, "_player_x", 1),
        ("joystick esquerda", 0x08, "_player_x", -1),
        ("joystick cima", 0x02, "_player_y", -1),
        ("joystick baixo (bit Q)", 0x04, "_player_y", 1)):
    def place8(s):
        keep_ghosts_home(s)
        s.poke("_player_x", 48)
        s.poke("_player_y", 136)
    sim8.run(0.15, sample=place8)
    before = sim8.var(axis)
    hold_safe(sim8, 1, mask, 0.6)
    after = sim8.var(axis)
    check(name, (after - before) * delta >= 8,
          "%s %d -> %d" % (axis, before, after))
check("nao travou (halted=False)", not sim8.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
