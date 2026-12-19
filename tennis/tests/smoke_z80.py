#!/usr/bin/env python3
"""Smoke test do binario do TENNIS num emulador Z80 generico.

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

Estados: 0 titulo, 1 saque, 2 rally, 3 pausa do ponto, 4 fim.
Cenarios, cada um numa maquina fresca:
  1. titulo -> M comeca (teclado): saque, andar na linha de
     fundo, sacar, CPU devolve, jogador rebate com M, ponto e
     placar 15, proximo saque no lado ad.
  2. falta por excesso (cima+lado) e dupla falta = ponto CPU.
  3. bola fora e bola na rede perdem o ponto.
  4. game/set/partida: vantagem, game, set e fim; M volta.
  5. fogo comeca no modo joystick: mover e sacar pelo joystick.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "tennis"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/tennis-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_game_state", "_player_x", "_player_y", "_cpu_x",
             "_cpu_y", "_ball_x", "_ball_y", "_ball_z", "_pts_p",
             "_pts_c", "_games_p", "_games_c", "_sets_p", "_sets_c",
             "_server", "_faults", "_last_hitter", "_hits_count",
             "_serves_count", "_points_p", "_points_c", "_bx",
             "_by", "_bz", "_vx", "_vy", "_vz", "_bounces",
             "_is_serve_shot", "_control_joystick_mode", "_ticks"):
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


def start_keyboard():
    sim = Sim()
    sim.run(3)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim


def wait_state(sim, state, max_sec=10.0):
    t = 0.0
    while sim.var("_game_state") != state and t < max_sec:
        sim.run(0.25)
        t += 0.25
    return sim.var("_game_state") == state


def poke_ball(sim, x, y, z, vx, vy, vz, bounces, hitter, serve=0):
    sim.poke("_bx", x * 64)
    sim.poke("_by", y * 64)
    sim.poke("_bz", z * 64)
    sim.poke("_vx", vx)
    sim.poke("_vy", vy)
    sim.poke("_vz", vz)
    sim.poke("_bounces", bounces)
    sim.poke("_last_hitter", hitter)
    sim.poke("_is_serve_shot", serve)
    sim.poke("_ball_x", x)
    sim.poke("_ball_y", y)
    sim.poke("_ball_z", z)


# ---------- cenario 1: titulo, M comeca, saque, rally, ponto
sim = Sim()
sim.run(2.6)
check("video CG6 (porta 0x80=0x98, CSS=0)", sim.video_mode == 0x98,
      hex(sim.video_mode or 0))
check("reg7 configurado no titulo (IOA saida, IOB entrada)",
      (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
check("sem violacao de direcao do AY", sim.direction_violations == 0,
      str(sim.direction_violations))
mem = sim.m.memory
check("modo de jogo: variaveis 0x0100 inicializadas",
      mem[0x103] == 0xFF and mem[0x104] == 0x01 and mem[0x106] == 0x00
      and mem[0x11B] == 0xFF and mem[0x120] == 0xC9
      and mem[0x123] == 0 and mem[0x124] == 0 and mem[0x125] == 0xFF
      and mem[0x130] == 0xC9
      and mem[0x163] == 0x00 and mem[0x164] == 0x80
      and mem[0x165] == 0x00 and mem[0x166] == 0x82)
check("vetor IM1 aponta para a IRQ propria",
      mem[0x38] == 0xC3 and (mem[0x39] | (mem[0x3A] << 8)) != 0x003B,
      hex(mem[0x39] | (mem[0x3A] << 8)))
check("titulo desenhado (quadra verde + caixas azuis)",
      sim.colors()[0] > 3000 and sim.colors()[2] > 3000,
      str(sim.colors()))
save_images(sim, "/tmp/tennis-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: seu saque, lado deuce",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_game_state") == 1 and sim.var("_server") == 0
      and sim.var("_player_x") == 78 and sim.var("_player_y") == 184,
      "estado=%d jogador=(%d,%d)" % (
          sim.var("_game_state"), sim.var("_player_x"),
          sim.var("_player_y")))
check("quadra CG6 desenhada (verde/amarelo/azul/vermelho)",
      sim.colors()[0] > 8000 and sim.colors()[1] > 300
      and sim.colors()[2] > 500 and sim.colors()[3] > 100,
      str(sim.colors()))

x0 = sim.var("_player_x")
sim.hold(7, 0x02, 0.4)                  # O anda p/ esquerda
sim.run(0.2)
check("O move o sacador na linha de fundo",
      sim.var("_player_x") < x0,
      "x %d -> %d" % (x0, sim.var("_player_x")))
sim.hold(0, 0x04, 0.4)                  # P volta p/ direita
sim.run(0.2)
check("P move de volta", sim.var("_player_x") > x0 - 8,
      "x -> %d" % sim.var("_player_x"))

sim.press(5, 0x02, 0.25)                # M saca
sim.run(0.22)
check("M saca: rally com a bola a caminho da caixa",
      sim.var("_game_state") == 2 and sim.var("_serves_count") == 1
      and sim.var("_last_hitter") == 0 and sim.var("_vy") < 0,
      "estado=%d bola=(%d,%d) z=%d" % (
          sim.var("_game_state"), sim.var("_ball_x"),
          sim.var("_ball_y"), sim.var("_ball_z")))
save_images(sim, PPM, "preview.png")
print("preview.png atualizado")

# CPU devolve o saque sozinha (IA alcanca a caixa)
t = 0.0
while sim.var("_last_hitter") != 1 and t < 6:
    sim.run(0.25)
    t += 0.25
check("CPU alcanca e devolve o saque",
      sim.var("_last_hitter") == 1 and sim.var("_hits_count") >= 2,
      "hits=%d estado=%d" % (sim.var("_hits_count"),
                             sim.var("_game_state")))

# jogador rebate: bola posta ao alcance, M bate com angulo
wait_state(sim, 2, 4)
poke_ball(sim, sim.var("_player_x"), sim.var("_player_y") - 6,
          8, 0, 40, 0, 1, 1)
sim.pressed[7] = 0x02                   # O segura: mira o canto
sim.press(5, 0.02, 0.25) if False else None
sim.pressed[5] = 0x02                   # M rebate
sim.run(0.3)
sim.pressed[5] = 0
sim.pressed[7] = 0
sim.run(0.2)
check("M rebate com angulo (bola volta p/ cima, p/ esquerda)",
      sim.var("_last_hitter") == 0 and sim.var("_vy") < 0
      and sim.var("_vx") < 0,
      "vx=%d vy=%d" % (sim.var("_vx"), sim.var("_vy")))

# ponto: segundo quique no lado da CPU
poke_ball(sim, 60, 50, 1, 0, -30, -80, 1, 0)
ok = wait_state(sim, 3, 4)
check("segundo quique: ponto seu, placar 15 (pts=1)",
      ok and sim.var("_pts_p") == 1 and sim.var("_points_p") == 1,
      "estado=%d pts=%d-%d" % (sim.var("_game_state"),
                               sim.var("_pts_p"), sim.var("_pts_c")))
ok = wait_state(sim, 1, 6)
check("proximo saque no lado ad (jogador a esquerda)",
      ok and sim.var("_server") == 0 and sim.var("_player_x") == 50,
      "estado=%d x=%d" % (sim.var("_game_state"),
                          sim.var("_player_x")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: falta por excesso e dupla falta
sim2 = start_keyboard()
sim2.pressed[1] = 0x04                  # Q (cima no teclado)
sim2.pressed[7] = 0x02                  # O (lado) = excesso
sim2.pressed[5] = 0x02                  # M saca forte p/ o lado
sim2.run(0.3)
sim2.pressed[1] = sim2.pressed[7] = sim2.pressed[5] = 0
ok = wait_state(sim2, 1, 8)             # falta -> 2o saque
check("saque forte com lado = falta, vai p/ o 2o saque",
      ok and sim2.var("_faults") == 1 and sim2.var("_pts_c") == 0,
      "faltas=%d estado=%d" % (sim2.var("_faults"),
                               sim2.var("_game_state")))
sim2.pressed[1] = 0x04
sim2.pressed[7] = 0x02
sim2.pressed[5] = 0x02
sim2.run(0.3)
sim2.pressed[1] = sim2.pressed[7] = sim2.pressed[5] = 0
ok = wait_state(sim2, 3, 8)
check("segunda falta = dupla falta, ponto da CPU",
      ok and sim2.var("_pts_c") == 1,
      "pts=%d-%d" % (sim2.var("_pts_p"), sim2.var("_pts_c")))

# ---------- cenario 3: fora e rede perdem o ponto
sim3 = start_keyboard()
sim3.press(5, 0x02, 0.25)               # saca p/ entrar no rally
sim3.run(0.4)
poke_ball(sim3, 18, 60, 1, 0, -30, -80, 0, 0)   # quica fora (x<24)
ok = wait_state(sim3, 3, 4)
check("bola fora no primeiro quique: ponto da CPU",
      ok and sim3.var("_pts_c") == 1,
      "pts=%d-%d" % (sim3.var("_pts_p"), sim3.var("_pts_c")))
wait_state(sim3, 1, 6)
sim3.press(5, 0x02, 0.25)
sim3.run(0.4)
poke_ball(sim3, 64, 104, 3, 0, -160, -20, 0, 0)  # cruza a rede baixa
ok = wait_state(sim3, 3, 4)
check("bola na rede: ponto da CPU",
      ok and sim3.var("_pts_c") == 2,
      "pts=%d-%d" % (sim3.var("_pts_p"), sim3.var("_pts_c")))

# ---------- cenario 4: vantagem, game, set, partida, titulo
sim4 = start_keyboard()
sim4.press(5, 0x02, 0.25)
sim4.run(0.4)
sim4.poke("_pts_p", 3)
sim4.poke("_pts_c", 3)                  # deuce
poke_ball(sim4, 60, 50, 1, 0, -30, -80, 1, 0)
wait_state(sim4, 3, 4)
check("deuce + ponto = vantagem (4-3, game segue)",
      sim4.var("_pts_p") == 4 and sim4.var("_games_p") == 0,
      "pts=%d-%d games=%d" % (sim4.var("_pts_p"), sim4.var("_pts_c"),
                              sim4.var("_games_p")))
wait_state(sim4, 1, 6)
sim4.poke("_games_p", 2)
sim4.poke("_sets_p", 1)
sim4.press(5, 0x02, 0.5)                # saca (vantagem: lado ad)
sim4.run(0.4)
poke_ball(sim4, 60, 50, 1, 0, -30, -80, 1, 0)
ok = wait_state(sim4, 4, 10)            # pausa -> fim de partida
check("game + set + partida (2 sets) fecham no fim",
      ok and sim4.var("_sets_p") == 2 and sim4.var("_games_p") == 0
      and sim4.m.memory[0x123] == 20,
      "estado=%d sets=%d-%d espelho=%d" % (
          sim4.var("_game_state"), sim4.var("_sets_p"),
          sim4.var("_sets_c"), sim4.m.memory[0x123]))
sim4.run(1.5)
sim4.press(5, 0x02, 0.25)               # M volta ao titulo
sim4.run(1.0)
check("M no fim volta ao titulo", sim4.var("_game_state") == 0,
      "estado=%d" % sim4.var("_game_state"))
check("nao travou (halted=False)", not sim4.m.halted)

# ---------- cenario 5: joystick comeca, move e saca
sim5 = Sim()
sim5.run(3)
sim5.press(1, 0x20)                     # fogo comeca
sim5.run(0.5)
check("fogo comeca no modo joystick, seu saque",
      sim5.var("_control_joystick_mode") == 1
      and sim5.var("_game_state") == 1 and sim5.var("_server") == 0)
x0 = sim5.var("_player_x")
sim5.hold(1, 0x08, 0.4)                 # joystick esquerda
sim5.run(0.2)
check("joystick esquerda move o sacador",
      sim5.var("_player_x") < x0,
      "x %d -> %d" % (x0, sim5.var("_player_x")))
sim5.press(1, 0x20, 0.25)               # fogo saca
sim5.run(0.4)
check("fogo saca pelo joystick",
      sim5.var("_game_state") == 2 and sim5.var("_serves_count") == 1,
      "estado=%d" % sim5.var("_game_state"))
y0 = sim5.var("_player_y")
sim5.hold(1, 0x02, 0.4)                 # joystick cima
sim5.run(0.2)
check("joystick cima avanca p/ a rede",
      sim5.var("_player_y") < y0,
      "y %d -> %d" % (y0, sim5.var("_player_y")))
sim5.hold(1, 0x04, 0.4)                 # joystick baixo
sim5.run(0.2)
check("joystick baixo recua",
      sim5.var("_player_y") > y0 - 12,
      "y -> %d" % sim5.var("_player_y"))

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
