#!/usr/bin/env python3
"""Smoke test do Shut the Box num emulador Z80 generico (sem BIOS):
binario em 0x0100, entrada 0x0200 (gaming/TLOAD), AY e porta 0x80
simulados, IRQ de 368 Hz, VRAM RG6 256x192 em 0x8000. O AY comeca
com reg7=0xFF de proposito: se o jogo nao reescrever o reg7 a cada
varredura, nenhuma tecla aparece. Matriz: Y1(0xFD) A=01 I=02 Q=04
Y=08 1=10 9/fogo=20; Y0(0xFE) P=04; Y5(0xDF) M=02; Y7(0x7F) O=02;
Y4(0xEF) espaco=08. Cenarios: titulo/teclado/rolar/marcar/fechar;
joystick/invalido/limpar; um dado + shut the box; sem jogada na
rodada 5 -> fim da partida -> titulo. force_dice_total e o gancho
que fixa a soma dos dados para o teste ser deterministico.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "shut-the-box"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/shut-the-box-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_score", "_best_score", "_round_no", "_open_mask",
             "_selected_mask", "_dice1", "_dice2", "_dice_total",
             "_one_die", "_phase", "_cursor", "_round_points",
             "_shut_count", "_rolls", "_force_dice_total",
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

    def poke(self, name, value):
        addr = symbols[name]
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def ammo_total(self):
        addr = symbols["_ammo"]
        return sum(self.m.memory[addr + 2 * i] for i in range(3))

    def white(self, y0=0, y1=192):
        n = 0
        for y in range(y0, y1):
            for i in range(0x8000 + y * 32, 0x8000 + y * 32 + 32):
                n += bin(self.m.memory[i]).count("1")
        return n

    def pixel(self, x, y):
        b = self.m.memory[0x8000 + y * 32 + (x >> 3)]
        return (b >> (7 - (x & 7))) & 1


def save_images(sim, ppm_path, png="preview.png"):
    palette = [(0, 0, 0), (255, 255, 255)]   # RG6 CSS=1
    with open(ppm_path, "wb") as f:
        f.write(b"P6\n256 192\n255\n")
        for y in range(192):
            for x in range(256):
                f.write(bytes(palette[sim.pixel(x, y)]))
    try:
        from PIL import Image
    except ImportError:
        return False
    img = Image.new("RGB", (256, 192))
    img.putdata([palette[sim.pixel(x, y)]
                 for y in range(192) for x in range(256)])
    img = img.resize((768, 576), Image.NEAREST)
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



# fases: 0 espera rolar, 1 rolando, 2 selecionando, 3 fim rodada, 4 fim partida
# ---------- cenario 1: titulo, teclado, rolar, marcar e fechar
sim = Sim()
sim.run(2)
check("video RG6 (porta 0x80=0x9E)", sim.video_mode == 0x9E,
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
check("tela de titulo desenhada", sim.white() > 3000, str(sim.white()))
save_images(sim, "/tmp/shut-the-box-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                  # M comeca (teclado)
sim.run(1.5)  # desenho inicial da caixa
check("M comeca: rodada 1, 9 pecas abertas, espera rolar",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_round_no") == 1
      and sim.var("_open_mask") == 0x1FF
      and sim.var("_phase") == 0 and sim.var("_score") == 0,
      "rodada=%d abertas=%03x fase=%d" % (sim.var("_round_no"),
      sim.var("_open_mask"), sim.var("_phase")))
sim.press(0, 0x04)                  # P cursor direita
check("P move o cursor", sim.var("_cursor") == 5, str(sim.var("_cursor")))
sim.press(7, 0x02)                  # O cursor esquerda
check("O move o cursor de volta", sim.var("_cursor") == 4,
      str(sim.var("_cursor")))

sim.poke("_force_dice_total", 9)
sim.press(4, 0x08, 0.15)            # ESPACO rola
sim.run(2.5)
check("rolagem: dois dados somando 9, fase de selecao",
      sim.var("_phase") == 2 and sim.var("_dice_total") == 9
      and sim.var("_one_die") == 0
      and sim.var("_dice1") + sim.var("_dice2") == 9
      and sim.var("_rolls") == 1,
      "dados=%d+%d fase=%d" % (sim.var("_dice1"), sim.var("_dice2"),
      sim.var("_phase")))
# marca a peca 9 (cursor 4 -> 8 com quatro P) e fecha so com ela
for _ in range(4):
    sim.press(0, 0x04, 0.2)
check("cursor na peca 9", sim.var("_cursor") == 8, str(sim.var("_cursor")))
sim.press(5, 0x02, 0.15)            # M marca
check("M marca a peca 9", sim.var("_selected_mask") == 0x100,
      hex(sim.var("_selected_mask")))
save_images(sim, PPM, "preview.png")
print("preview.png atualizado")
sim.press(4, 0x08, 0.3)             # ESPACO confirma
sim.run(1)
check("confirmar fecha a peca 9 e volta a esperar rolagem",
      sim.var("_open_mask") == 0x0FF and sim.var("_selected_mask") == 0
      and sim.var("_phase") == 0,
      "abertas=%03x fase=%d" % (sim.var("_open_mask"), sim.var("_phase")))
check("placar espelhado (SCOREA=total, SCOREB=melhor)",
      mem[0x123] == sim.var("_score") and mem[0x124] == sim.var("_best_score"))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: joystick, soma invalida, limpar selecao
sim2 = Sim()
sim2.run(2)
sim2.press(1, 0x20)                 # fogo comeca
sim2.run(1.5)
check("fogo comeca no modo joystick",
      sim2.var("_control_joystick_mode") == 1
      and sim2.var("_open_mask") == 0x1FF)
sim2.press(1, 0x10, 0.2)           # joystick direita
check("joystick direita move o cursor", sim2.var("_cursor") == 5,
      str(sim2.var("_cursor")))
sim2.poke("_force_dice_total", 7)
sim2.press(1, 0x02, 0.15)           # joystick cima rola
sim2.run(2.5)
check("cima rola os dados (soma 7)",
      sim2.var("_phase") == 2 and sim2.var("_dice_total") == 7,
      "fase=%d soma=%d" % (sim2.var("_phase"), sim2.var("_dice_total")))
sim2.press(1, 0x20, 0.15)           # fogo marca peca 6
check("fogo marca a peca do cursor",
      sim2.var("_selected_mask") == 0x20, hex(sim2.var("_selected_mask")))
sim2.press(1, 0x02, 0.15)           # cima confirma: 6 != 7 invalido
sim2.run(0.4)
check("soma errada nao fecha nada",
      sim2.var("_phase") == 2 and sim2.var("_open_mask") == 0x1FF
      and sim2.var("_selected_mask") == 0x20)
sim2.press(1, 0x04, 0.15)           # joystick baixo (Q) limpa
check("baixo limpa a selecao", sim2.var("_selected_mask") == 0)
check("nao travou (halted=False)", not sim2.m.halted)

# ---------- cenario 3: um dado com soma baixa + shut the box
sim3 = Sim()
sim3.run(2)
sim3.press(5, 0x02)
sim3.run(1.5)
poke_hold(sim3, {"_open_mask": 0x002, "_cursor": 1,
                 "_force_dice_total": 2}, 0.2)
sim3.press(4, 0x08, 0.15)           # ESPACO rola
sim3.run(2.5)
check("soma aberta baixa rola um dado so",
      sim3.var("_one_die") == 1 and sim3.var("_dice1") == 2
      and sim3.var("_dice2") == 0 and sim3.var("_phase") == 2,
      "dado=%d fase=%d" % (sim3.var("_dice1"), sim3.var("_phase")))
sim3.press(5, 0x02, 0.3)            # marca a peca 2
sim3.run(0.5)
sim3.press(4, 0x08, 0.3)            # fecha a ultima
sim3.run(1)
check("shut the box: zero ponto na rodada",
      sim3.var("_open_mask") == 0 and sim3.var("_round_points") == 0
      and sim3.var("_shut_count") == 1 and sim3.var("_phase") == 3,
      "abertas=%03x pontos_rodada=%d" % (sim3.var("_open_mask"),
      sim3.var("_round_points")))
sim3.run(5)
check("rodada seguinte comeca com a caixa aberta",
      sim3.var("_round_no") == 2 and sim3.var("_open_mask") == 0x1FF
      and sim3.var("_phase") == 0 and sim3.var("_score") == 0,
      "rodada=%d fase=%d" % (sim3.var("_round_no"), sim3.var("_phase")))

# ---------- cenario 4: sem jogada na rodada 5 -> fim da partida
sim4 = Sim()
sim4.run(2)
sim4.press(5, 0x02)
sim4.run(1.5)
poke_hold(sim4, {"_round_no": 5, "_open_mask": 0x100,
                 "_force_dice_total": 2}, 0.2)
sim4.press(4, 0x08, 0.15)           # rola 2 com so a peca 9 aberta
sim4.run(2.5)
check("sem combinacao encerra a rodada com a soma aberta",
      sim4.var("_phase") == 3 and sim4.var("_round_points") == 9
      and sim4.var("_score") == 9,
      "fase=%d pontos=%d total=%d" % (sim4.var("_phase"),
      sim4.var("_round_points"), sim4.var("_score")))
sim4.run(4)
check("fim da partida apos 5 rodadas, melhor registrado",
      sim4.var("_phase") == 4 and sim4.var("_best_score") == 9,
      "fase=%d melhor=%d" % (sim4.var("_phase"),
      sim4.var("_best_score")))
sim4.press(4, 0x08, 0.3)            # ESPACO volta ao titulo
sim4.run(2.5)
check("espaco volta ao titulo", sim4.white(8, 30) > 400,
      str(sim4.white(8, 30)))

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
