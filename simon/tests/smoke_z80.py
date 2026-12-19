#!/usr/bin/env python3
"""Smoke test do binario do SIMON num emulador Z80 generico.

Nao usa a BIOS do MC-1000: carrega o binario em 0x0100, entra em
0x0200 (modo gaming/TLOAD do z88dk), simula as portas do
AY-3-8910 e a porta 0x80, dispara o interrupt de 368 Hz e confere
a VRAM (0x8000, CG6 128x192). Variaveis do jogo (inclusive a
sequencia seq[]) sao lidas da memoria pelos enderecos do .map.

A simulacao do AY impoe a direcao do registrador 7, comecando de
proposito com reg7=0xFF (IOA entrada, IOB saida): o latch de
linha (reg 14) so e aceito com IOA saida e a leitura da matriz
(reg 15) so devolve dados com IOB entrada. Se o jogo nao
reescrever o reg7 a cada varredura, nenhuma tecla aparece.

Matriz simulada (bits ativos em 0):
  Y1 (0xFD): A=01 I/joy-cima=02 Q/joy-baixo=04 Y/joy-esq=08
             1/joy-dir=10 9/fogo=20
  Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y4 (0xEF): espaco=08
Paineis: 0=verde(Q/cima) 1=amarelo(P/direita) 2=azul(A/esquerda)
         3=vermelho(M/baixo).

Cenarios, cada um numa maquina fresca:
  1. titulo -> M comeca (teclado): mostra, repete certo 3
     rodadas (sequencia cresce, velocidade aumenta, placar
     espelhado), depois erra de proposito: fim de jogo, recorde.
  2. fogo comeca (joystick): repete certo com as setas.
  3. tempo de resposta estoura: fim de jogo por timeout.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "simon"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/simon-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_game_state", "_round_no", "_seq_len", "_seq_pos",
             "_score", "_hi_score", "_lit_panel", "_last_panel",
             "_errors_count", "_show_lit_frames", "_timeout_frames",
             "_seq", "_control_joystick_mode", "_ticks"):
    if name not in symbols:
        print("SMOKE TEST: FALHOU (sem simbolo", name,
              "no .map; rode ./build.sh)")
        sys.exit(1)

# painel -> (linha, mascara) no teclado e no joystick
KEY_PANEL = [(1, 0x04), (0, 0x04), (1, 0x01), (5, 0x02)]   # Q P A M
JOY_PANEL = [(1, 0x02), (1, 0x10), (1, 0x08), (1, 0x04)]   # cima dir esq baixo
PANEL_PERIOD = [214, 170, 143, 107]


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

    def press(self, line, mask, sec=0.25):
        self.pressed[line] = mask
        self.run(sec)
        self.pressed[line] = 0
        self.run(0.35)

    def var(self, name):
        addr = symbols[name]
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def seq(self, n):
        addr = symbols["_seq"]
        return [self.m.memory[addr + i] & 3 for i in range(n)]

    def tone_period(self):
        return self.ay_regs[0] | ((self.ay_regs[1] & 0x0F) << 8)

    def wait_state(self, state, max_sec=20):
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


def repeat_sequence(sim, table):
    """Espera a vez de repetir e aperta a sequencia inteira."""
    if not sim.wait_state(2):
        return False
    n = sim.var("_seq_len")
    for p in sim.seq(n):
        line, mask = table[p]
        sim.press(line, mask)
    return True


# ---------- cenario 1: titulo, M comeca, 3 rodadas certas, erro
sim = Sim()
sim.run(2)
check("video CG6 (porta 0x80=0x98, CSS=0)", sim.video_mode == 0x98,
      hex(sim.video_mode or 0))
check("reg7 configurado no titulo (IOA saida, IOB entrada)",
      (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
check("sem violacao de direcao do AY", sim.direction_violations == 0,
      str(sim.direction_violations))
check("linhas varridas Y0/Y1/Y4/Y5",
      {0xFE, 0xFD, 0xEF, 0xDF} <= sim.latches_seen,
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
check("titulo com os 4 paineis (verde/amarelo/azul/vermelho)",
      sim.colors()[0] > 800 and sim.colors()[1] > 800
      and sim.colors()[2] > 8000 and sim.colors()[3] > 800,
      str(sim.colors()))
check("estado titulo", sim.var("_game_state") == 0)
# previa do titulo com um painel aceso na vitrine
for _ in range(40):
    sim.run(0.05)
    if sim.var("_lit_panel") >= 0:
        break
sim.run(0.15)                           # termina de desenhar o painel
save_images(sim, "/tmp/simon-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.wait_state(1)
check("M comeca no modo teclado mostrando a rodada 1",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_seq_len") == 1 and sim.var("_round_no") == 1
      and sim.var("_score") == 0,
      "modo=%d seq=%d" % (sim.var("_control_joystick_mode"),
      sim.var("_seq_len")))
lit_frames_1 = sim.var("_show_lit_frames")
# durante a mostra, o tom AY e o do painel aceso
tone_ok = [False]
def sample_tone(s):
    p = s.var("_lit_panel")
    if p >= 0 and s.tone_period() == PANEL_PERIOD[p] \
            and s.ay_regs[8] >= 10:
        tone_ok[0] = True
sim.run(1.5, sample=sample_tone)
check("tom AY do painel durante a mostra", tone_ok[0],
      "periodo=%d vol=%d" % (sim.tone_period(), sim.ay_regs[8]))

ok_rounds = True
for rodada in (1, 2, 3):
    if not repeat_sequence(sim, KEY_PANEL):
        ok_rounds = False
        break
    for _ in range(40):                 # fanfarra + proxima rodada
        if sim.var("_seq_len") == rodada + 1:
            break
        sim.run(0.1)
check("repete certo 3 rodadas: sequencia cresce e pontua",
      ok_rounds and sim.var("_score") == 3
      and sim.var("_seq_len") == 4,
      "pontos=%d seq=%d" % (sim.var("_score"), sim.var("_seq_len")))
check("velocidade aumenta (aceso encurta)",
      sim.var("_show_lit_frames") < lit_frames_1,
      "aceso %d -> %d quadros" % (lit_frames_1,
      sim.var("_show_lit_frames")))
check("placar espelhado no modo de jogo (MC_SCOREA/B)",
      mem[0x123] == 3 and mem[0x124] == 3,
      "%d/%d" % (mem[0x123], mem[0x124]))
check("recorde atualizado", sim.var("_hi_score") == 3)

# previa de jogo: painel aceso durante a mostra da rodada 4
for _ in range(60):
    sim.run(0.05)
    if sim.var("_game_state") == 1 and sim.var("_lit_panel") >= 0:
        break
sim.run(0.15)                           # termina de desenhar o painel
save_images(sim, PPM, "preview.png")
print("preview.png atualizado")

# erra de proposito na rodada 4
sim.wait_state(2)
wrong = (sim.seq(1)[0] + 1) & 3
line, mask = KEY_PANEL[wrong]
sim.press(line, mask)
sim.run(2.5)
check("erro encerra a partida (fim de jogo + recorde mantido)",
      sim.var("_game_state") == 3 and sim.var("_errors_count") == 1
      and sim.var("_score") == 3 and sim.var("_hi_score") == 3,
      "estado=%d erros=%d" % (sim.var("_game_state"),
      sim.var("_errors_count")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))
sim.press(5, 0x02)                      # M volta ao titulo
sim.wait_state(0, 5)
check("M volta ao titulo apos o fim", sim.var("_game_state") == 0)

# ---------- cenario 2: fogo comeca (joystick), setas repetem
sim2 = Sim()
sim2.run(2)
sim2.press(1, 0x20)                     # fogo / tecla 9
sim2.wait_state(1)
check("fogo comeca no modo joystick",
      sim2.var("_control_joystick_mode") == 1
      and sim2.var("_seq_len") == 1)
ok2 = repeat_sequence(sim2, JOY_PANEL)
for _ in range(40):
    if sim2.var("_seq_len") == 2:
        break
    sim2.run(0.1)
ok2 = ok2 and repeat_sequence(sim2, JOY_PANEL)
for _ in range(40):
    if sim2.var("_seq_len") == 3:
        break
    sim2.run(0.1)
check("setas do joystick repetem 2 rodadas",
      ok2 and sim2.var("_score") == 2 and sim2.var("_seq_len") == 3,
      "pontos=%d seq=%d" % (sim2.var("_score"), sim2.var("_seq_len")))
check("nao travou (halted=False)", not sim2.m.halted)

# ---------- cenario 3: timeout encerra
sim3 = Sim()
sim3.run(2)
sim3.press(4, 0x08)                     # espaco comeca (teclado)
sim3.wait_state(1)
check("espaco comeca no modo teclado",
      sim3.var("_control_joystick_mode") == 0)
sim3.wait_state(2)
t0 = sim3.var("_timeout_frames")
sim3.run(9)                             # nao aperta nada
check("tempo de resposta estoura e encerra",
      sim3.var("_game_state") == 3 and sim3.var("_errors_count") == 1
      and sim3.var("_score") == 0,
      "timeout inicial=%d estado=%d" % (t0, sim3.var("_game_state")))

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
