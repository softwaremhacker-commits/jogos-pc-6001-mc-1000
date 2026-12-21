#!/usr/bin/env python3
"""Smoke test do binario do BOXING num emulador Z80 generico.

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

Cenarios: titulo, M comeca, mover, jab, gancho, bloqueio,
knockdown, TKO e proximo adversario, levantar da contagem,
decisao, derrota e recomeco, fogo do joystick.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "boxing"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/boxing-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_player_x", "_cpu_x", "_player_hp", "_cpu_hp",
             "_round_no", "_opp_no", "_game_state", "_time_left",
             "_score", "_wins", "_losses", "_punches_landed",
             "_hooks_landed", "_blocks_count", "_knockdowns_cpu",
             "_knockdowns_player", "_player_kd_round",
             "_cpu_kd_round", "_cpu_state", "_cpu_timer",
             "_cpu_punch_t", "_cpu_punch_kind", "_match_result",
             "_down_who", "_count_num", "_match_points", "_cpu_blocking",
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
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(6)                          # intro ROUND 1 / LUTEM
    return sim


def freeze_cpu(sim, dist=30):
    poke_hold(sim, {"_cpu_timer": 9999, "_cpu_state": 0, "_cpu_blocking": 0,
                    "_cpu_x": sim.var("_player_x") + dist}, 0.1)


# ---------- cenario 1: titulo, M comeca, mover, jab, gancho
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
check("titulo desenhado (arena azul, tablado verde, luvas)",
      sim.colors()[2] > 5000 and sim.colors()[0] > 1500
      and sim.colors()[3] > 300 and sim.colors()[1] > 500,
      str(sim.colors()))
save_images(sim, "/tmp/boxing-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(6)
check("M comeca no modo teclado: adv 1, round 1, lutando",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_opp_no") == 1 and sim.var("_round_no") == 1
      and sim.var("_game_state") == 1
      and sim.var("_player_hp") == 100 and sim.var("_cpu_hp") == 80,
      "estado=%d hp=%d/%d" % (sim.var("_game_state"),
      sim.var("_player_hp"), sim.var("_cpu_hp")))
check("ringue CG6 desenhado (4 cores presentes)",
      sim.colors()[0] > 1500 and sim.colors()[1] > 500
      and sim.colors()[2] > 5000 and sim.colors()[3] > 300,
      str(sim.colors()))
x0 = sim.var("_player_x")
sim.hold(0, 0x04, 0.7)                  # P direita
check("P avanca para o adversario", sim.var("_player_x") >= x0 + 6,
      "player_x %d -> %d" % (x0, sim.var("_player_x")))
sim.run(0.3)
freeze_cpu(sim)
hp0 = sim.var("_cpu_hp")
sim.press(5, 0x02, 0.25)                # M = jab
sim.run(0.6)
check("jab acerta, tira vida e pontua",
      sim.var("_punches_landed") >= 1 and sim.var("_cpu_hp") < hp0
      and sim.varu("_score") >= 10,
      "acertos=%d cpu_hp %d->%d pts=%d" % (
      sim.var("_punches_landed"), hp0, sim.var("_cpu_hp"),
      sim.varu("_score")))
freeze_cpu(sim, 28)
hp0 = sim.var("_cpu_hp")
sim.pressed[1] = 0x04                   # Q (cima) +
sim.pressed[5] = 0x02                   # M (fogo) = gancho
sim.run(0.4)
sim.pressed[1] = 0
sim.pressed[5] = 0
sim.run(0.8)
check("Q+fogo e gancho e tira mais vida que o jab",
      sim.var("_hooks_landed") >= 1 and hp0 - sim.var("_cpu_hp") >= 9,
      "ganchos=%d cpu_hp %d->%d" % (sim.var("_hooks_landed"), hp0,
      sim.var("_cpu_hp")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: os dois frente a frente, jogador de jab
poke_hold(sim, {"_player_x": 46, "_cpu_x": 76, "_cpu_timer": 9999,
                "_cpu_state": 0}, 0.15)
sim.press(5, 0x02, 0.12)
best = (0, None)
for _ in range(30):
    sim.run(0.02)
    score_px = sum(1 for yy in range(70, 160) for xx in range(128)
                   if sim.pixel(xx, yy) != 2)
    if score_px > best[0]:
        best = (score_px, bytes(sim.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 2: bloqueio reduz o dano a 1
sim2 = start_keyboard()
freeze_cpu(sim2)
hp0 = sim2.var("_player_hp")
sim2.pressed[1] = 0x01                  # A = baixo = bloqueio
poke_hold(sim2, {"_cpu_punch_t": 8, "_cpu_punch_kind": 1,
                 "_cpu_state": 4,
                 "_cpu_x": sim2.var("_player_x") + 30}, 0.15)
sim2.run(0.6)
sim2.pressed[1] = 0
check("bloqueio segura o jab (dano 1)",
      sim2.var("_blocks_count") >= 1
      and hp0 - sim2.var("_player_hp") == 1,
      "bloqueios=%d hp %d->%d" % (sim2.var("_blocks_count"), hp0,
      sim2.var("_player_hp")))

# ---------- cenario 3: knockdown do cpu e contagem
sim3 = start_keyboard()
freeze_cpu(sim3)
sim3.poke("_cpu_hp", 3)
sim3.press(5, 0x02, 0.25)
sim3.run(0.8)
check("jab com cpu fraco derruba: contagem aberta",
      sim3.var("_knockdowns_cpu") == 1
      and sim3.var("_game_state") in (2, 1, 4),
      "kd=%d estado=%d contagem=%d" % (sim3.var("_knockdowns_cpu"),
      sim3.var("_game_state"), sim3.var("_count_num")))

# ---------- cenario 4: 3o knockdown no round = TKO, proximo adv
sim4 = start_keyboard()
freeze_cpu(sim4)
sim4.poke("_cpu_hp", 3)
sim4.poke("_cpu_kd_round", 2)
sim4.press(5, 0x02, 0.25)
sim4.run(14)
check("TKO vence e chama o proximo adversario",
      sim4.var("_wins") == 1 and sim4.var("_opp_no") == 2
      and sim4.var("_round_no") == 1,
      "vitorias=%d adv=%d round=%d" % (sim4.var("_wins"),
      sim4.var("_opp_no"), sim4.var("_round_no")))

# ---------- cenario 5: jogador cai e levanta apertando o fogo
sim5 = start_keyboard()
freeze_cpu(sim5)
sim5.poke("_player_hp", 2)
poke_hold(sim5, {"_cpu_punch_t": 8, "_cpu_punch_kind": 1,
                 "_cpu_state": 4,
                 "_cpu_x": sim5.var("_player_x") + 30}, 0.15)
sim5.run(0.8)
down = sim5.var("_knockdowns_player") == 1
for _ in range(8):
    sim5.press(5, 0x02, 0.12)
    sim5.run(0.1)
sim5.run(1)
check("jogador cai e levanta na contagem apertando o fogo",
      down and sim5.var("_game_state") == 1
      and sim5.var("_player_hp") > 0,
      "kd=%d estado=%d hp=%d contagem=%d" % (
      sim5.var("_knockdowns_player"), sim5.var("_game_state"),
      sim5.var("_player_hp"), sim5.var("_count_num")))

# ---------- cenario 6: fim do round 3 com pontos = decisao
sim6 = start_keyboard()
sim6.poke("_round_no", 3)
sim6.poke("_match_points", 500)
poke_hold(sim6, {"_time_left": 5}, 0.2)
sim6.run(14)
check("decisao dos juizes vence e avanca na escada",
      sim6.var("_wins") == 1 and sim6.var("_opp_no") == 2,
      "vitorias=%d adv=%d resultado=%d" % (sim6.var("_wins"),
      sim6.var("_opp_no"), sim6.var("_match_result")))

# ---------- cenario 7: fim do round 1 vai ao descanso e round 2
sim7 = start_keyboard()
poke_hold(sim7, {"_time_left": 5}, 0.2)
sim7.run(12)
check("fim do round 1: descanso e round 2 lutando",
      sim7.var("_round_no") == 2 and sim7.var("_game_state") == 1,
      "round=%d estado=%d" % (sim7.var("_round_no"),
      sim7.var("_game_state")))

# ---------- cenario 8: TKO sofrido encerra e fogo recomeca
sim8 = start_keyboard()
freeze_cpu(sim8)
sim8.poke("_player_hp", 2)
sim8.poke("_player_kd_round", 2)
poke_hold(sim8, {"_cpu_punch_t": 8, "_cpu_punch_kind": 1,
                 "_cpu_state": 4,
                 "_cpu_x": sim8.var("_player_x") + 30}, 0.15)
sim8.run(14)
check("TKO sofrido encerra a escada",
      sim8.var("_losses") == 1 and sim8.var("_match_result") == 2,
      "derrotas=%d resultado=%d" % (sim8.var("_losses"),
      sim8.var("_match_result")))
sim8.press(5, 0x02)                     # M: volta ao titulo
sim8.run(0.5)
sim8.press(5, 0x02)                     # M: recomeca
sim8.run(6)
check("fogo apos o fim recomeca no adversario 1",
      sim8.var("_opp_no") == 1 and sim8.var("_player_hp") == 100
      and sim8.var("_game_state") == 1,
      "adv=%d hp=%d estado=%d" % (sim8.var("_opp_no"),
      sim8.var("_player_hp"), sim8.var("_game_state")))

# ---------- cenario 9: fogo do joystick comeca (modo joystick)
sim9 = Sim()
sim9.run(2)
sim9.press(1, 0x20)                     # fogo / tecla 9
sim9.run(6)
check("fogo comeca no modo joystick",
      sim9.var("_control_joystick_mode") == 1
      and sim9.var("_game_state") == 1)
x0 = sim9.var("_player_x")
sim9.hold(1, 0x10, 0.7)                 # joystick direita
check("joystick direita avanca", sim9.var("_player_x") >= x0 + 6,
      "player_x %d -> %d" % (x0, sim9.var("_player_x")))
sim9.run(0.3)
freeze_cpu(sim9)
sim9.press(1, 0x20, 0.25)               # fogo = jab
sim9.run(0.6)
check("fogo do joystick e jab e acerta",
      sim9.var("_punches_landed") >= 1,
      "acertos=%d" % sim9.var("_punches_landed"))
check("nao travou (halted=False)", not sim9.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
