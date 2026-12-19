#!/usr/bin/env python3
"""Smoke test do binario do MASTERMIND num emulador Z80 generico.

Nao usa a BIOS do MC-1000: carrega o binario em 0x0100, entra em
0x0200 (modo gaming/TLOAD do z88dk), simula as portas do
AY-3-8910 e a porta 0x80, dispara o interrupt de 368 Hz e confere
a VRAM (0x8000, CG6 128x192). Variaveis do jogo (inclusive o
segredo secret[]) sao lidas da memoria pelos enderecos do .map.

A simulacao do AY impoe a direcao do registrador 7, comecando de
proposito com reg7=0xFF (IOA entrada, IOB saida): o latch de
linha (reg 14) so e aceito com IOA saida e a leitura da matriz
(reg 15) so devolve dados com IOB entrada. Se o jogo nao
reescrever o reg7 a cada varredura, nenhuma tecla aparece.

Matriz simulada (bits ativos em 0):
  Y1 (0xFD): A=01 I/joy-cima=02 Q/joy-baixo=04 Y/joy-esq=08
             1/joy-dir=10 9/fogo=20
  Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
  Y4 (0xEF): espaco=08

Cenarios, cada um numa maquina fresca:
  1. titulo: O/P escolhe nivel, M comeca (teclado) no nivel 1
     (4 tipos, segredo sem repeticao); enviar incompleto nao
     conta; tentativa repetida e rotacao do segredo conferem
     pretos/brancos; acerto pontua, revela e sobe para o nivel
     2 (6 tipos, com repeticao - armadilha da contagem dupla),
     depois nivel 3 (8 tipos) e nivel teto.
  2. fogo comeca (joystick) apos escolher nivel com a seta:
     monta e envia uma tentativa so com o joystick.
  3. dez tentativas erradas: fim de jogo, segredo revelado,
     volta ao titulo.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "mastermind"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/mastermind-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_game_state", "_level", "_selected_level",
             "_types_count", "_allow_repeat", "_attempts_used",
             "_attempts_max", "_cursor_pos", "_score", "_hi_score",
             "_round_no", "_won", "_last_black", "_last_white",
             "_last_points", "_secret", "_guess", "_hist",
             "_hist_black", "_hist_white",
             "_control_joystick_mode", "_ticks"):
    if name not in symbols:
        print("SMOKE TEST: FALHOU (sem simbolo", name,
              "no .map; rode ./build.sh)")
        sys.exit(1)

# teclas (linha, mascara)
KEY = {
    "O": (7, 0x02), "P": (0, 0x04), "Q": (1, 0x04), "A": (1, 0x01),
    "M": (5, 0x02), "SPACE": (4, 0x08),
    "JOY_UP": (1, 0x02), "JOY_DOWN": (1, 0x04),
    "JOY_LEFT": (1, 0x08), "JOY_RIGHT": (1, 0x10),
    "JOY_FIRE": (1, 0x20),
}
PIN_PERIOD = [214, 190, 170, 143, 128, 114, 101, 90]
PIN_BORDER = [1, 3, 1, 1, 3, 0, 1, 1]   # amarelo vermelho amarelo...


def expected_feedback(secret, guess):
    black = 0
    s_left = []
    g_left = []
    for i in range(4):
        if guess[i] == secret[i]:
            black += 1
        else:
            s_left.append(secret[i])
            g_left.append(guess[i])
    white = 0
    for g in g_left:
        if g in s_left:
            white += 1
            s_left.remove(g)
    return black, white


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

    def run(self, sec):
        steps = int(sec * 368)
        for i in range(steps):
            self.m.ticks_to_stop = 3579545 // 368
            self.m.run()
            self.m.on_handle_active_int()

    def press(self, key, sec=0.15):
        line, mask = KEY[key]
        self.pressed[line] = mask
        self.run(sec)
        self.pressed[line] = 0
        self.run(sec)

    def var(self, name):
        addr = symbols[name]
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def byte(self, name, off=0):
        return self.m.memory[symbols[name] + off]

    def sbyte(self, name, off=0):
        v = self.byte(name, off)
        return v - 256 if v & 0x80 else v

    def secret(self):
        return [self.byte("_secret", i) for i in range(4)]

    def guess(self):
        return [self.sbyte("_guess", i) for i in range(4)]

    def tone_period(self):
        return self.ay_regs[0] | ((self.ay_regs[1] & 0x0F) << 8)

    def wait_state(self, state, max_sec=10):
        t = 0.0
        while self.var("_game_state") != state and t < max_sec:
            self.run(0.1)
            t += 0.1
        return self.var("_game_state") == state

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


def cycle_to(sim, target, joy=False):
    """Da casa vazia ate o tipo alvo, pelo caminho mais curto."""
    types = sim.var("_types_count")
    fwd = target + 1            # Q/cima: vazio -> 0 -> 1 ...
    back = types - target       # A/baixo: vazio -> ultimo -> ...
    if fwd <= back:
        for _ in range(fwd):
            sim.press("JOY_UP" if joy else "Q")
    else:
        for _ in range(back):
            sim.press("JOY_DOWN" if joy else "A")


def fill_slots(sim, values, joy=False, first=0):
    for i, target in enumerate(values):
        cycle_to(sim, target, joy)
        if first + i < 3:
            sim.press("JOY_RIGHT" if joy else "P")


def enter_guess(sim, values, joy=False):
    fill_slots(sim, values, joy)
    sim.press("JOY_FIRE" if joy else "M")
    sim.run(0.4)


# ---------- cenario 1: titulo, nivel 1, deducao, sobe de nivel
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
check("titulo com as 4 cores e pinos padronizados",
      sim.colors()[0] > 300 and sim.colors()[1] > 300
      and sim.colors()[2] > 8000 and sim.colors()[3] > 300,
      str(sim.colors()))
check("estado titulo, nivel 1 selecionado",
      sim.var("_game_state") == 0 and sim.var("_selected_level") == 1)
sim.run(0.4)
save_images(sim, "/tmp/mastermind-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press("P")
check("P sobe o nivel selecionado", sim.var("_selected_level") == 2)
sim.press("O")
check("O desce o nivel selecionado", sim.var("_selected_level") == 1)

sim.press("M")
sim.wait_state(1)
sim.run(1)
sec = sim.secret()
check("M comeca no teclado, nivel 1: 4 tipos sem repeticao",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_level") == 1 and sim.var("_types_count") == 4
      and sim.var("_allow_repeat") == 0
      and sim.var("_attempts_used") == 0
      and sim.var("_attempts_max") == 10
      and len(set(sec)) == 4 and max(sec) < 4,
      "segredo=%s" % (sec,))
check("tabuleiro com as 4 cores (pinos, retorno, paleta)",
      sim.colors()[0] > 500 and sim.colors()[1] > 300
      and sim.colors()[3] > 300, str(sim.colors()))

sim.press("M")                          # enviar vazio
check("enviar tentativa incompleta nao conta",
      sim.var("_attempts_used") == 0 and sim.var("_game_state") == 1)

g1 = [sec[0]] * 4                       # repetido: 1 preto, 0 branco
line, mask = KEY["Q"]                   # monta a 1a casa ouvindo o tom
sim.pressed[line] = mask
sim.run(0.15)
check("tom AY do pino ao montar (tipo 1)",
      sim.tone_period() == PIN_PERIOD[0] and sim.ay_regs[8] >= 10,
      "periodo=%d vol=%d" % (sim.tone_period(), sim.ay_regs[8]))
sim.pressed[line] = 0
sim.run(0.15)
for _ in range(g1[0]):                  # da casa 0 ate o tipo alvo
    sim.press("Q")
sim.press("P")
fill_slots(sim, g1[1:], first=1)
sim.press("M")
sim.run(0.4)
eb, ew = expected_feedback(sec, g1)
check("tentativa repetida: pretos/brancos sem contar 2x",
      sim.var("_attempts_used") == 1
      and sim.var("_last_black") == eb == 1
      and sim.var("_last_white") == ew == 0
      and sim.sbyte("_hist_black", 0) == 1
      and sim.sbyte("_hist_white", 0) == 0,
      "%dP %dB" % (sim.var("_last_black"), sim.var("_last_white")))
g2 = [sec[1], sec[2], sec[3], sec[0]]   # rotacao: 0 preto, 4 brancos
enter_guess(sim, g2)
eb, ew = expected_feedback(sec, g2)
check("rotacao do segredo: 0 preto, 4 brancos",
      sim.var("_attempts_used") == 2
      and sim.var("_last_black") == eb == 0
      and sim.var("_last_white") == ew == 4,
      "%dP %dB" % (sim.var("_last_black"), sim.var("_last_white")))

# previa de jogo: historico + tentativa em montagem
fill_slots(sim, sec[:2])
sim.run(0.3)
save_images(sim, PPM, "preview.png")
print("preview.png atualizado")
fill_slots(sim, sec[2:], first=2)
sim.press("M")
sim.run(0.3)
check("acerto na 3a tentativa: vitoria, pontos e recorde",
      sim.var("_game_state") == 2 and sim.var("_won") == 1
      and sim.var("_attempts_used") == 3
      and sim.var("_last_black") == 4
      and sim.var("_last_points") == 180
      and sim.var("_score") == 180 and sim.var("_hi_score") == 180,
      "pontos=%d" % sim.var("_score"))
check("placar espelhado no modo de jogo (MC_SCOREA/B = pontos/10)",
      mem[0x123] == 18 and mem[0x124] == 18,
      "%d/%d" % (mem[0x123], mem[0x124]))
check("segredo revelado apos o acerto (moldura do 1o pino)",
      sim.pixel(21, 13) == PIN_BORDER[sec[0]],
      "pixel=%d esperado=%d" % (sim.pixel(21, 13), PIN_BORDER[sec[0]]))
check("fanfarra AY tocando no resultado",
      sim.tone_period() in (214, 170, 143, 107)
      and sim.ay_regs[8] >= 10,
      "periodo=%d vol=%d" % (sim.tone_period(), sim.ay_regs[8]))
save_images(sim, "/tmp/mastermind-result.ppm", "preview-result.png")
print("preview-result.png atualizado")

sim.press("M")                          # continua: nivel 2
sim.wait_state(1)
sim.run(1)
sec2 = sim.secret()
check("vencer sobe para o nivel 2: 6 tipos, com repeticao",
      sim.var("_level") == 2 and sim.var("_types_count") == 6
      and sim.var("_allow_repeat") == 1
      and sim.var("_round_no") == 2
      and sim.var("_attempts_used") == 0
      and sim.var("_score") == 180 and max(sec2) < 6,
      "segredo=%s" % (sec2,))

g3 = [sec2[0]] * 4                      # armadilha com repeticao
enter_guess(sim, g3)
eb, ew = expected_feedback(sec2, g3)
check("nivel 2: repetido conta so as ocorrencias do segredo",
      sim.var("_last_black") == eb and sim.var("_last_white") == ew == 0,
      "segredo=%s %dP %dB" % (sec2, sim.var("_last_black"),
                              sim.var("_last_white")))
enter_guess(sim, sec2)
check("acerto no nivel 2 pontua pelo nivel",
      sim.var("_won") == 1 and sim.var("_last_points") == 290
      and sim.var("_score") == 470,
      "pontos=%d total=%d" % (sim.var("_last_points"),
                              sim.var("_score")))

sim.press("M")                          # nivel 3
sim.wait_state(1)
sim.run(1)
sec3 = sim.secret()
check("vencer sobe para o nivel 3: 8 tipos, com repeticao",
      sim.var("_level") == 3 and sim.var("_types_count") == 8
      and sim.var("_allow_repeat") == 1 and max(sec3) < 8,
      "segredo=%s" % (sec3,))
enter_guess(sim, sec3)
check("acerto de primeira no nivel 3 vale 400",
      sim.var("_won") == 1 and sim.var("_last_points") == 400
      and sim.var("_score") == 870,
      "total=%d" % sim.var("_score"))
sim.press("M")
sim.wait_state(1)
sim.run(1)
check("nivel 3 e o teto (continua nele, codigo 4)",
      sim.var("_level") == 3 and sim.var("_round_no") == 4
      and sim.var("_attempts_used") == 0)
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: joystick escolhe nivel e joga
sim2 = Sim()
sim2.run(2)
sim2.press("JOY_RIGHT")
check("seta direita escolhe o nivel 2 no titulo",
      sim2.var("_selected_level") == 2)
sim2.press("JOY_FIRE")
sim2.wait_state(1)
sim2.run(1)
sec = sim2.secret()
check("fogo comeca no modo joystick, nivel 2",
      sim2.var("_control_joystick_mode") == 1
      and sim2.var("_level") == 2 and sim2.var("_types_count") == 6)
g = [sec[3], sec[2], sec[1], sec[0]]
enter_guess(sim2, g, joy=True)
eb, ew = expected_feedback(sec, g)
check("joystick monta e envia a tentativa",
      sim2.var("_attempts_used") == 1
      and sim2.var("_last_black") == eb
      and sim2.var("_last_white") == ew,
      "segredo=%s chute=%s %dP %dB" % (sec, g, sim2.var("_last_black"),
                                       sim2.var("_last_white")))
check("nao travou (halted=False)", not sim2.m.halted)

# ---------- cenario 3: dez erros encerram e revelam
sim3 = Sim()
sim3.run(2)
sim3.press("SPACE")
sim3.wait_state(1)
sim3.run(1)
sec = sim3.secret()
check("espaco comeca no modo teclado",
      sim3.var("_control_joystick_mode") == 0
      and sim3.var("_level") == 1)
for _ in range(10):
    enter_guess(sim3, [0, 0, 0, 0])
check("dez tentativas erradas encerram o codigo",
      sim3.var("_game_state") == 2 and sim3.var("_won") == 0
      and sim3.var("_attempts_used") == 10
      and sim3.var("_score") == 0,
      "tentativas=%d" % sim3.var("_attempts_used"))
check("segredo revelado na derrota (moldura do 1o pino)",
      sim3.pixel(21, 13) == PIN_BORDER[sec[0]],
      "pixel=%d esperado=%d" % (sim3.pixel(21, 13),
                                PIN_BORDER[sec[0]]))
sim3.press("M")
sim3.wait_state(0, 5)
check("M volta ao titulo apos a derrota",
      sim3.var("_game_state") == 0)

ok = True
passed = 0
for c in checks:
    if c:
        passed += 1
    else:
        ok = False
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (passed, len(checks)))
sys.exit(0 if ok else 1)
