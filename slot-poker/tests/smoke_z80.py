#!/usr/bin/env python3
"""Smoke test do binario do SLOT POKER num emulador Z80 generico.

Nao usa a BIOS do MC-1000: carrega o binario em 0x0100, entra em
0x0200 (modo gaming/TLOAD do z88dk), simula as portas do
AY-3-8910 e a porta 0x80, dispara o interrupt de 368 Hz e confere
a VRAM (0x8000, CG6 128x192). Variaveis lidas pelos enderecos do
.map do build (-m).

A simulacao do AY impoe a direcao do registrador 7, comecando de
proposito com reg7=0xFF: o latch de linha (reg 14) so e aceito
com IOA saida e a leitura da matriz (reg 15) so devolve dados com
IOB entrada. Se o jogo nao reescrever o reg7 a cada varredura,
nenhuma tecla aparece.

Matriz simulada (bits ativos em 0):
  Y1 (0xFD): A=01 I/joy-sobe=02 Q/joy-desce=04 Y/joy-esq=08
             1/joy-dir=10 9/fogo=20
  Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
  Y4 (0xEF): espaco=08

Cenarios, cada um numa maquina fresca:
  1. titulo -> M comeca (teclado): 100 creditos, P sobe a
     aposta, espaco da 5 cartas distintas e desconta a aposta,
     O/P move o cursor, M segurar/soltar, royal flush forcado
     com as 5 seguradas paga 250x a aposta e acumula.
  2. fogo do joystick comeca: direita aposta, fogo da as cartas,
     cima segurar, fogo troca e o premio bate com a tabela.
  3. mao perdedora forcada zera os creditos, tela SEM CREDITOS
     e recomeco com 100.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "slot-poker"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/slot-poker-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_credits", "_hi_credits", "_bet", "_game_state",
             "_cursor", "_held_mask", "_last_hand", "_last_payout",
             "_hands_played", "_hand_cards",
             "_control_joystick_mode", "_ticks"):
    if name not in symbols:
        print("SMOKE TEST: FALHOU (sem simbolo", name,
              "no .map; rode ./build.sh)")
        sys.exit(1)

PAY = [0, 1, 2, 3, 4, 6, 9, 25, 50, 250]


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

    def var(self, name):
        addr = symbols[name]
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def poke(self, name, value):
        addr = symbols[name]
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def cards(self):
        addr = symbols["_hand_cards"]
        return [self.m.memory[addr + i] for i in range(5)]

    def poke_cards(self, cards):
        addr = symbols["_hand_cards"]
        for i, c in enumerate(cards):
            self.m.memory[addr + i] = c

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
    sim.run(3)                          # titulo pinta em ~1,7 s
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(2.5)                        # mesa/tabela pintando
    return sim


# ---------- cenario 1: titulo, aposta, dar, segurar, royal
sim = Sim()
sim.run(3)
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
check("titulo desenhado (feltro verde + cartas amarelas)",
      sim.colors()[0] > 6000 and sim.colors()[1] > 3000,
      str(sim.colors()))
save_images(sim, "/tmp/slot-poker-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(2.5)
check("M comeca no teclado: 100 creditos, aposta 1, tela de aposta",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_credits") == 100 and sim.var("_bet") == 1
      and sim.var("_game_state") == 1,
      "creditos=%d aposta=%d estado=%d" % (sim.var("_credits"),
      sim.var("_bet"), sim.var("_game_state")))
save_images(sim, "/tmp/slot-poker-bet.ppm", "preview-bet.png")
print("preview-bet.png atualizado")
for _ in range(6):
    sim.press(0, 0x04, 0.15)            # P sobe a aposta (teto 5)
check("P sobe a aposta ate o teto de 5", sim.var("_bet") == 5,
      "aposta=%d" % sim.var("_bet"))
for _ in range(3):
    sim.press(7, 0x02, 0.15)            # O desce a aposta
check("O desce a aposta para 2", sim.var("_bet") == 2,
      "aposta=%d" % sim.var("_bet"))
sim.press(4, 0x08)                      # espaco da as cartas
sim.run(3)
cards = sim.cards()
check("espaco da 5 cartas distintas e desconta a aposta",
      sim.var("_game_state") == 2 and sim.var("_credits") == 98
      and sim.var("_hands_played") == 1
      and len(set(cards)) == 5 and max(cards) < 52,
      "cartas=%s creditos=%d" % (cards, sim.var("_credits")))
check("mesa CG6 desenhada (verde+amarelo+azul+vermelho)",
      sim.colors()[0] > 4000 and sim.colors()[1] > 2000
      and sim.colors()[2] > 1000 and sim.colors()[3] > 200,
      str(sim.colors()))
save_images(sim, PPM)
print("preview.png atualizado")
sim.press(0, 0x04, 0.15)                # P: cursor ->
check("P move o cursor para a carta 2", sim.var("_cursor") == 1,
      "cursor=%d" % sim.var("_cursor"))
sim.press(5, 0x02, 0.15)                # M segurar
check("M segura a carta do cursor", sim.var("_held_mask") == 2,
      "held=%d" % sim.var("_held_mask"))
sim.press(5, 0x02, 0.15)                # M soltar
check("M de novo solta a carta", sim.var("_held_mask") == 0,
      "held=%d" % sim.var("_held_mask"))
# royal flush de copas forcado, as 5 seguradas: paga 250 x 2
sim.poke_cards([8, 9, 10, 11, 12])
poke_hold(sim, {"_held_mask": 31}, 0.2)
sim.press(4, 0x08)                      # espaco troca (nenhuma)
sim.run(6)
check("royal flush paga 250x e creditos acumulam",
      sim.var("_game_state") == 3 and sim.var("_last_hand") == 9
      and sim.var("_last_payout") == 500
      and sim.var("_credits") == 598
      and sim.var("_hi_credits") == 598,
      "mao=%d premio=%d creditos=%d" % (sim.var("_last_hand"),
      sim.var("_last_payout"), sim.var("_credits")))
check("placar espelhado no modo de jogo (teto 255)",
      sim.m.memory[0x123] == 255 and sim.m.memory[0x124] == 255,
      "%d/%d" % (sim.m.memory[0x123], sim.m.memory[0x124]))
sim.press(4, 0x08)                      # espaco: nova mao
sim.run(0.5)
check("espaco volta para a aposta com os creditos guardados",
      sim.var("_game_state") == 1 and sim.var("_credits") == 598
      and sim.var("_bet") == 2,
      "estado=%d creditos=%d" % (sim.var("_game_state"),
      sim.var("_credits")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: joystick
sim2 = Sim()
sim2.run(3)
sim2.press(1, 0x20)                     # fogo comeca
sim2.run(2.5)
check("fogo comeca no modo joystick",
      sim2.var("_control_joystick_mode") == 1
      and sim2.var("_credits") == 100
      and sim2.var("_game_state") == 1)
sim2.press(1, 0x10, 0.15)               # joystick direita: aposta 2
check("joystick direita sobe a aposta", sim2.var("_bet") == 2,
      "aposta=%d" % sim2.var("_bet"))
sim2.press(1, 0x20)                     # fogo da as cartas
sim2.run(3)
check("fogo da as cartas e desconta 2",
      sim2.var("_game_state") == 2 and sim2.var("_credits") == 98
      and len(set(sim2.cards())) == 5,
      "cartas=%s creditos=%d" % (sim2.cards(), sim2.var("_credits")))
sim2.press(1, 0x02, 0.15)               # joystick cima: segurar
check("joystick cima segura a carta 1", sim2.var("_held_mask") == 1,
      "held=%d" % sim2.var("_held_mask"))
kept = sim2.cards()[0]
sim2.press(1, 0x20)                     # fogo troca as outras
sim2.run(7)
expected = PAY[sim2.var("_last_hand")] * 2
check("fogo troca, mantem a segurada e premio bate com a tabela",
      sim2.var("_game_state") == 3 and sim2.cards()[0] == kept
      and len(set(sim2.cards())) == 5
      and sim2.var("_last_payout") == expected
      and sim2.var("_credits") == 98 + expected,
      "mao=%d premio=%d creditos=%d" % (sim2.var("_last_hand"),
      sim2.var("_last_payout"), sim2.var("_credits")))
check("nao travou (halted=False)", not sim2.m.halted)

# ---------- cenario 3: quebrar e recomecar
sim3 = start_keyboard()
poke_hold(sim3, {"_credits": 1, "_bet": 1}, 0.3)
sim3.press(4, 0x08)                     # espaco da (aposta o ultimo)
sim3.run(3)
check("apostar o ultimo credito zera o saldo na mao",
      sim3.var("_game_state") == 2 and sim3.var("_credits") == 0,
      "creditos=%d" % sim3.var("_credits"))
# mao sem premio: 2c 5o 8e Jp 3c (valores 2,5,8,11,3)
sim3.poke_cards([0, 16, 32, 48, 1])
poke_hold(sim3, {"_held_mask": 31}, 0.2)
sim3.press(4, 0x08)
sim3.run(4)
check("mao sem premio paga 0",
      sim3.var("_game_state") == 3 and sim3.var("_last_hand") == 0
      and sim3.var("_last_payout") == 0
      and sim3.var("_credits") == 0,
      "mao=%d premio=%d" % (sim3.var("_last_hand"),
      sim3.var("_last_payout")))
sim3.press(4, 0x08)
sim3.run(0.5)
check("sem creditos cai na tela de quebra",
      sim3.var("_game_state") == 4,
      "estado=%d" % sim3.var("_game_state"))
sim3.press(4, 0x08)
sim3.run(2.5)                           # mesa repintando
check("espaco recomeca com 100 creditos",
      sim3.var("_game_state") == 1 and sim3.var("_credits") == 100
      and sim3.var("_bet") == 1,
      "estado=%d creditos=%d" % (sim3.var("_game_state"),
      sim3.var("_credits")))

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
