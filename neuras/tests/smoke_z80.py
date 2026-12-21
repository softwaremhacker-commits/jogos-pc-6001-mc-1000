#!/usr/bin/env python3
"""Smoke test do binario do NEURAS num emulador Z80 generico.

Nao usa a BIOS do MC-1000: carrega o binario em 0x0100, entra em
0x0200 (modo gaming/TLOAD do z88dk), simula as portas do
AY-3-8910 e a porta 0x80, dispara o interrupt de 368 Hz e confere
a VRAM (0x8000, CG6 128x192). Variaveis do jogo sao lidas da
memoria pelos enderecos do .map do build (-m); arrays de cartas e
inimigos sao bytes. Pilha em 0xBFFF (topo dos 48 KB da PL48).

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
  1. titulo (dificuldade O/P) -> M comeca (teclado): rodada 1,
     4 pares/8 cartas, 3 inimigos, Q sobe, pegar carta,
     arremessar na igual (par), arremessar na diferente (volta
     para a mao, combo zera), atordoar inimigo com a carta.
  2. inimigo encosta: perde vida e renasce no nascimento.
  3. ultimo par limpa a rodada: bonus e rodada 2.
  4. game over com 1 vida e recomeco pelo titulo.
  5. fogo do joystick comeca (modo joystick): direita, baixo
     (bit Q) e fogo arremessa e faz par.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "neuras"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/neuras-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_hero_x", "_hero_y", "_hero_dir", "_score", "_lives",
             "_round_no", "_pairs_left", "_carrying",
             "_matches_count", "_throws_count", "_deaths_count",
             "_stuns_count", "_combo", "_enemies_active",
             "_enemy_speed", "_game_state", "_difficulty",
             "_time_left", "_cards_on_floor", "_card_tx",
             "_card_ty", "_card_letter", "_card_on", "_en_x",
             "_en_y", "_en_on", "_en_type", "_throw_on",
             "_invuln", "_control_joystick_mode", "_ticks", "_card_grid"):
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
        self.m.sp = 0xBFFF        # PL48: topo dos 48 KB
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


def poke_hold(sim, values, sec=0.25):
    def sample(s):
        for name, value in values.items():
            s.poke(name, value)
    sim.run(sec, sample=sample)


def start_keyboard():
    sim = Sim()
    sim.run(4)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(4.2)                        # passa a intro da rodada
    return sim


def setup_throw(sim, letter, target_letter):
    """Heroi no nascimento (7,10), carta-alvo na casa (8,10),
    carregando `letter`, virado para a direita, invulneravel."""
    poke_hold(sim, {"_hero_x": 56, "_hero_y": 16 + 80,
                    "_hero_dir": 0, "_carrying": letter,
                    "_invuln": 200}, 0.2)
    # garante uma carta-alvo conhecida no indice 0 (grade inclusa)
    if sim.byte("_card_on", 0):
        sim.poke_byte("_card_grid",
                      sim.byte("_card_ty", 0) * 16 +
                      sim.byte("_card_tx", 0), 0)
    sim.poke_byte("_card_grid", 10 * 16 + 8, 1)
    sim.poke_byte("_card_on", 0, 1)
    sim.poke_byte("_card_tx", 0, 8)
    sim.poke_byte("_card_ty", 0, 10)
    sim.poke_byte("_card_letter", 0, target_letter)
    # afasta os inimigos para nao interferirem
    for i in range(6):
        sim.poke_byte("_en_x", i, 8)
        sim.poke_byte("_en_y", i, 24)


# ---------- cenario 1: titulo, M comeca, pegar/arremessar
sim = Sim()
sim.run(4)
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
check("tela de titulo desenhada (piso azul, parede vermelha, cartas)",
      sim.colors()[2] > 8000 and sim.colors()[3] > 2500
      and sim.colors()[1] > 800 and sim.colors()[0] > 200,
      str(sim.colors()))
save_images(sim, "/tmp/neuras-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(0, 0x04)                      # P: dificuldade sobe
check("P no titulo sobe a dificuldade", sim.var("_difficulty") == 2,
      str(sim.var("_difficulty")))
sim.press(7, 0x02)                      # O: volta ao normal
check("O no titulo desce a dificuldade", sim.var("_difficulty") == 1,
      str(sim.var("_difficulty")))

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(4.2)
check("M comeca no modo teclado: rodada 1, 4 pares, 8 cartas, "
      "3 inimigos, 3 vidas",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_round_no") == 1 and sim.var("_pairs_left") == 4
      and sim.var("_cards_on_floor") == 8
      and sim.var("_enemies_active") == 3
      and sim.var("_lives") == 3 and sim.varu("_score") == 0
      and sim.var("_game_state") == 1,
      "pares=%d cartas=%d inimigos=%d estado=%d" % (
          sim.var("_pairs_left"), sim.var("_cards_on_floor"),
          sim.var("_enemies_active"), sim.var("_game_state")))
sim.run(1)
check("labirinto CG6 desenhado (4 cores presentes)",
      sim.colors()[0] > 50 and sim.colors()[1] > 800
      and sim.colors()[2] > 6000 and sim.colors()[3] > 2000,
      str(sim.colors()))
y0 = sim.var("_hero_y")
sim.hold(1, 0x04, 1.2)                  # Q sobe (modo teclado)
check("Q sobe no modo teclado", sim.var("_hero_y") <= y0 - 8,
      "hero_y %d -> %d" % (y0, sim.var("_hero_y")))
sim.run(0.3)

# previa de jogo: melhor quadro de uma janela curta
poke_hold(sim, {"_invuln": 300}, 0.1)
best = (0, None)
for _ in range(24):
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

# pegar uma carta: teletransporta para cima de uma carta do chao
ci = next(i for i in range(16) if sim.byte("_card_on", i))
letter = sim.byte("_card_letter", ci)
sim.poke("_carrying", -1)
poke_hold(sim, {"_hero_x": sim.byte("_card_tx", ci) * 8,
                "_hero_y": 16 + sim.byte("_card_ty", ci) * 8,
                "_invuln": 300}, 0.3)
sim.run(0.3)
check("encostar pega a carta (letra na mao, sai do chao)",
      sim.var("_carrying") == letter
      and sim.var("_cards_on_floor") == 7,
      "carregando=%d carta=%d no chao=%d" % (
          sim.var("_carrying"), letter,
          sim.var("_cards_on_floor")))

# arremessar na igual: par
setup_throw(sim, 2, 2)
sim.press(5, 0x02, 0.8)                 # M arremessa
sim.run(0.8)
check("arremesso na igual faz par (+200, pares 4->3)",
      sim.var("_matches_count") == 1
      and sim.var("_pairs_left") == 3
      and sim.varu("_score") >= 200
      and sim.var("_carrying") == -1
      and sim.var("_throws_count") == 1,
      "pares=%d pontos=%d arremessos=%d" % (
          sim.var("_pairs_left"), sim.varu("_score"),
          sim.var("_throws_count")))

# arremessar na diferente: volta para a mao e zera o combo
setup_throw(sim, 1, 3)
sim.poke("_combo", 3)
sim.press(5, 0x02, 0.8)
sim.run(0.8)
check("arremesso na diferente volta para a mao, combo zera",
      sim.var("_carrying") == 1 and sim.var("_combo") == 1
      and sim.var("_pairs_left") == 3
      and sim.var("_throws_count") == 2,
      "carregando=%d combo=%d" % (sim.var("_carrying"),
                                  sim.var("_combo")))

# atordoar inimigo com a carta
setup_throw(sim, 0, 5)
sim.poke_byte("_card_on", 0, 0)         # sem carta no caminho
sim.poke_byte("_card_grid", 10 * 16 + 8, 0)
score0 = sim.varu("_score")

def hold_enemy(s):
    s.poke_byte("_en_x", 0, 72)
    s.poke_byte("_en_y", 0, 96)
    s.poke("_invuln", 200)

sim.pressed[5] = 0x02                   # M arremessa
sim.run(0.25, sample=hold_enemy)
sim.pressed[5] = 0
sim.run(0.8, sample=hold_enemy)
check("carta arremessada atordoa inimigo (+50)",
      sim.var("_stuns_count") >= 1
      and sim.varu("_score") >= score0 + 50,
      "atordoados=%d pontos %d -> %d" % (
          sim.var("_stuns_count"), score0, sim.varu("_score")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: inimigo encosta, perde vida e renasce
sim2 = start_keyboard()
poke_hold(sim2, {"_invuln": 0}, 0.1)

def enemy_on_hero(s):
    s.poke_byte("_en_x", 0, s.var("_hero_x"))
    s.poke_byte("_en_y", 0, s.var("_hero_y"))
    s.poke("_invuln", 0)

sim2.run(0.6, sample=enemy_on_hero)
sim2.run(9)
check("inimigo encostando perde vida e renasce no nascimento",
      sim2.var("_lives") == 2 and sim2.var("_deaths_count") == 1
      and sim2.var("_hero_x") == 56 and sim2.var("_hero_y") == 96
      and sim2.var("_game_state") == 1,
      "vidas=%d mortes=%d pos=(%d,%d) estado=%d" % (
          sim2.var("_lives"), sim2.var("_deaths_count"),
          sim2.var("_hero_x"), sim2.var("_hero_y"),
          sim2.var("_game_state")))

# ---------- cenario 3: ultimo par limpa a rodada
sim3 = start_keyboard()
setup_throw(sim3, 4, 4)
sim3.poke("_pairs_left", 1)
score0 = sim3.varu("_score")
sim3.press(5, 0x02, 0.8)
sim3.run(1.5)
check("ultimo par limpa a rodada com bonus",
      sim3.var("_game_state") == 3
      and sim3.varu("_score") >= score0 + 700,
      "estado=%d pontos %d -> %d" % (
          sim3.var("_game_state"), score0, sim3.varu("_score")))
sim3.run(8)
check("rodada 2 comeca (4 pares, labirinto novo)",
      sim3.var("_round_no") == 2 and sim3.var("_pairs_left") == 4
      and sim3.var("_game_state") == 1,
      "rodada=%d pares=%d estado=%d" % (
          sim3.var("_round_no"), sim3.var("_pairs_left"),
          sim3.var("_game_state")))

# ---------- cenario 4: game over e recomeco
sim4 = start_keyboard()
sim4.poke("_lives", 1)
sim4.run(0.6, sample=enemy_on_hero)
sim4.run(9)
check("perder a ultima vida encerra o jogo",
      sim4.var("_lives") == 0 and sim4.var("_game_state") == 4,
      "vidas=%d estado=%d" % (sim4.var("_lives"),
                              sim4.var("_game_state")))
sim4.press(5, 0x02)                     # M: volta ao titulo
sim4.run(3)
sim4.press(5, 0x02)                     # M: recomeca
sim4.run(4.2)
check("recomeco pelo titulo com 3 vidas e 0 pontos",
      sim4.var("_lives") == 3 and sim4.varu("_score") == 0
      and sim4.var("_round_no") == 1,
      "vidas=%d pontos=%d" % (sim4.var("_lives"),
                              sim4.varu("_score")))

# ---------- cenario 5: fogo do joystick comeca (modo joystick)
sim5 = Sim()
sim5.run(4)
sim5.press(1, 0x20)                     # fogo / tecla 9
sim5.run(4.2)
check("fogo comeca no modo joystick",
      sim5.var("_control_joystick_mode") == 1
      and sim5.var("_lives") == 3
      and sim5.var("_game_state") == 1)
x0 = sim5.var("_hero_x")
sim5.hold(1, 0x10, 1.0)                 # joystick direita
check("joystick direita anda", sim5.var("_hero_x") > x0,
      "hero_x %d -> %d" % (x0, sim5.var("_hero_x")))
poke_hold(sim5, {"_hero_x": 56, "_hero_y": 96, "_invuln": 200}, 0.2)
y0 = sim5.var("_hero_y")
sim5.hold(1, 0x04, 0.7)                 # joystick baixo (bit Q)
check("joystick baixo desce no modo joystick",
      sim5.var("_hero_y") >= y0 + 8,
      "hero_y %d -> %d" % (y0, sim5.var("_hero_y")))
setup_throw(sim5, 6, 6)
sim5.press(1, 0x20, 0.8)                # fogo arremessa
sim5.run(0.8)
check("fogo do joystick arremessa e faz par",
      sim5.var("_matches_count") == 1
      and sim5.var("_pairs_left") == 3,
      "pares feitos=%d restantes=%d" % (
          sim5.var("_matches_count"), sim5.var("_pairs_left")))
check("nao travou (halted=False)", not sim5.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
