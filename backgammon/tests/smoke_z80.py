#!/usr/bin/env python3
"""Smoke test do binario do BACKGAMMON num emulador Z80 generico.

Nao usa a BIOS do MC-1000: carrega o binario em 0x0100, entra em
0x0200 (modo gaming/TLOAD do z88dk), simula as portas do
AY-3-8910 e a porta 0x80, dispara o interrupt de 368 Hz e confere
a VRAM (0x8000, CG6 128x192). Variaveis do jogo sao lidas da
memoria pelos enderecos do .map do build (-m). A pilha fica em
0xBFFF, como na PL48 (48 KB).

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

Cenarios, cada um numa maquina fresca (dados forcados pelo
gancho force_dice1/2 do proprio jogo):
  1. titulo -> M comeca (teclado): posicao inicial, rolar 3-1,
     mover uma peca da casa 5, cursor O/P e fileira Q/A.
  2. bater peca solta manda a CPU para a barra.
  3. reentrada obrigatoria da barra.
  4. duplos jogam quatro vezes.
  5. sem lance possivel passa a vez (entrada bloqueada).
  6. retirar a ultima peca vence com gamao (2x cubo).
  7. turno da CPU: rola, move e devolve a vez; bate se puder.
  8. cubo: jogador dobra e CPU aceita; CPU muito atras recusa.
  9. fogo do joystick comeca (modo joystick): rola, cursor e
     selecao pelo joystick.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "backgammon"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/backgammon-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_board", "_bar_h", "_bar_c", "_off_h", "_off_c",
             "_dice1", "_dice2", "_nrem", "_phase", "_turn_side",
             "_cursor", "_selected", "_score_h", "_score_c",
             "_cube", "_cube_owner", "_difficulty", "_winner",
             "_win_points", "_moves_made", "_cpu_moves_made",
             "_hits_count", "_cpu_hits_count", "_passes_count",
             "_games_played", "_doubles_count", "_pip_h", "_pip_c",
             "_force_dice1", "_force_dice2",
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
        self.m.sp = 0xBFFF          # pilha no topo da PL48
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

    def poke(self, name, value):
        addr = symbols[name]
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def board(self):
        base = symbols["_board"]
        out = []
        for p in range(24):
            v = self.m.memory[base + p * 2] | \
                (self.m.memory[base + p * 2 + 1] << 8)
            out.append(v - 0x10000 if v & 0x8000 else v)
        return out

    def set_board(self, values):
        base = symbols["_board"]
        for p in range(24):
            v = values.get(p, 0)
            self.m.memory[base + p * 2] = v & 0xFF
            self.m.memory[base + p * 2 + 1] = (v >> 8) & 0xFF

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


def start_keyboard(d1=3, d2=1):
    sim = Sim()
    sim.run(3)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    sim.poke("_force_dice1", d1)
    sim.poke("_force_dice2", d2)
    return sim


# ---------- cenario 1: titulo, M comeca, rolar e mover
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
check("titulo desenhado (feltro verde + faixa azul + amarelo)",
      sim.colors()[0] > 3000 and sim.colors()[2] > 2000
      and sim.colors()[1] > 800 and sim.colors()[3] > 300,
      str(sim.colors()))
save_images(sim, "/tmp/backgammon-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
b = sim.board()
check("M comeca no modo teclado: posicao inicial 15x15, pips 167",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_phase") == 1 and b[23] == 2 and b[12] == 5
      and b[7] == 3 and b[5] == 5 and b[0] == -2 and b[11] == -5
      and b[16] == -3 and b[18] == -5
      and sim.var("_pip_h") == 167 and sim.var("_pip_c") == 167,
      "pips %d/%d" % (sim.var("_pip_h"), sim.var("_pip_c")))
sim.poke("_force_dice1", 3)
sim.poke("_force_dice2", 1)
sim.press(5, 0x02)                      # M rola 3-1
sim.run(0.5)
check("rolou 3-1 e entrou na fase de mover (2 dados)",
      sim.var("_dice1") == 3 and sim.var("_dice2") == 1
      and sim.var("_nrem") == 2 and sim.var("_phase") == 2,
      "dados %d-%d nrem=%d" % (sim.var("_dice1"), sim.var("_dice2"),
                               sim.var("_nrem")))
# cursor comeca na casa 5; P move para a direita visual (casa 4)
sim.press(0, 0x04)                      # P direita
check("P move o cursor para a casa 4", sim.var("_cursor") == 4,
      "cursor=%d" % sim.var("_cursor"))
sim.press(7, 0x02)                      # O esquerda
check("O volta o cursor para a casa 5", sim.var("_cursor") == 5,
      "cursor=%d" % sim.var("_cursor"))
sim.press(1, 0x04)                      # Q sobe de fileira (casa 18)
check("Q sobe o cursor para a fileira de cima (casa 18)",
      sim.var("_cursor") == 18, "cursor=%d" % sim.var("_cursor"))
sim.press(1, 0x01)                      # A desce (casa 5)
check("A desce o cursor de volta (casa 5)",
      sim.var("_cursor") == 5, "cursor=%d" % sim.var("_cursor"))
sim.press(5, 0x02)                      # M seleciona a casa 5
check("M seleciona a peca da casa 5 e aponta um destino",
      sim.var("_selected") == 5 and sim.var("_cursor") in (2, 4),
      "sel=%d cursor=%d" % (sim.var("_selected"), sim.var("_cursor")))
sim.press(5, 0x02)                      # M confirma o lance
sim.run(0.5)
b = sim.board()
check("lance feito: saiu da casa 5, restou 1 dado",
      sim.var("_moves_made") == 1 and b[5] == 4
      and (b[2] == 1 or b[4] == 1) and sim.var("_nrem") == 1
      and sim.var("_phase") == 2,
      "casa5=%d casa2=%d casa4=%d nrem=%d" % (b[5], b[2], b[4],
                                              sim.var("_nrem")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa: tabuleiro apos o primeiro lance (dados 3-1 na mesa)
sim.run(0.5)
save_images(sim, PPM)
print("preview.png atualizado")

# ---------- cenario 2: bater peca solta
sim2 = start_keyboard(3, 1)
sim2.set_board({10: 1, 7: -1, 5: 5, 18: -5})
sim2.poke("_cursor", 10)
sim2.press(5, 0x02)                     # rola 3-1
sim2.run(0.5)
sim2.poke("_cursor", 10)
sim2.press(5, 0x02)                     # seleciona casa 10
# destinos: 7 (dado 3, bate) ou 9 (dado 1); alterna ate o 7
for _ in range(3):
    if sim2.var("_cursor") == 7:
        break
    sim2.press(0, 0x04)                 # P alterna destino
sim2.press(5, 0x02)                     # confirma
sim2.run(0.5)
b = sim2.board()
check("bater peca solta manda a CPU para a barra",
      sim2.var("_hits_count") == 1 and sim2.var("_bar_c") == 1
      and b[7] == 1 and b[10] == 0,
      "hits=%d bar_c=%d casa7=%d" % (sim2.var("_hits_count"),
                                     sim2.var("_bar_c"), b[7]))

# ---------- cenario 3: reentrada obrigatoria da barra
sim3 = start_keyboard(2, 5)
sim3.set_board({5: 5, 18: -5, 22: -1})
sim3.poke("_bar_h", 1)
sim3.press(5, 0x02)                     # rola 2-5
sim3.run(0.5)
check("com peca na barra o cursor comeca na barra",
      sim3.var("_cursor") == 24 and sim3.var("_phase") == 2,
      "cursor=%d" % sim3.var("_cursor"))
sim3.press(5, 0x02)                     # seleciona a barra
# destinos: 22 (dado 2, bate) ou 19 (dado 5)
for _ in range(3):
    if sim3.var("_cursor") == 22:
        break
    sim3.press(0, 0x04)
sim3.press(5, 0x02)                     # confirma reentrada
sim3.run(0.5)
b = sim3.board()
check("reentrou da barra batendo na casa 22",
      sim3.var("_bar_h") == 0 and b[22] == 1
      and sim3.var("_bar_c") == 1 and sim3.var("_hits_count") == 1,
      "bar_h=%d casa22=%d bar_c=%d" % (sim3.var("_bar_h"), b[22],
                                       sim3.var("_bar_c")))

# ---------- cenario 4: duplos jogam quatro vezes
sim4 = start_keyboard(2, 2)
sim4.press(5, 0x02)                     # rola 2-2
sim4.run(0.5)
check("duplos: 4 dados para usar",
      sim4.var("_nrem") == 4 and sim4.var("_doubles_count") == 1
      and sim4.var("_phase") == 2,
      "nrem=%d" % sim4.var("_nrem"))

# ---------- cenario 5: sem lance, passa a vez
sim5 = start_keyboard(1, 2)
sim5.set_board({5: 5, 23: -2, 22: -2, 18: -5})
sim5.poke("_bar_h", 1)                  # entrada 23/22 bloqueada
sim5.poke("_cube_owner", 0)             # sem oferta de dobra da CPU
sim5.press(5, 0x02)                     # rola 1-2: sem lance
sim5.run(9)                             # passa + turno da CPU
check("entrada bloqueada: passou a vez e a CPU jogou",
      sim5.var("_passes_count") >= 1
      and sim5.var("_cpu_moves_made") >= 1,
      "passes=%d cpu_lances=%d fase=%d" % (
          sim5.var("_passes_count"), sim5.var("_cpu_moves_made"),
          sim5.var("_phase")))

# ---------- cenario 6: retirar a ultima peca = gamao
sim6 = start_keyboard(3, 1)
sim6.set_board({2: 1, 0: 1, 18: -5, 11: -5, 16: -3, 20: -2})
sim6.poke("_off_h", 13)
sim6.poke("_off_c", 0)
sim6.press(5, 0x02)                     # rola 3-1
sim6.run(0.5)
sim6.poke("_cursor", 2)
sim6.press(5, 0x02)                     # seleciona casa 2
# destino retirar (25) com dado 3; dado 1 iria para a casa 1
for _ in range(3):
    if sim6.var("_cursor") == 25:
        break
    sim6.press(0, 0x04)
sim6.press(5, 0x02)                     # retira a da casa 2
sim6.run(0.5)
sim6.poke("_cursor", 0)
sim6.press(5, 0x02)                     # seleciona casa 0
for _ in range(3):
    if sim6.var("_cursor") == 25:
        break
    sim6.press(0, 0x04)
sim6.press(5, 0x02)                     # retira a ultima
sim6.run(1)
check("retirar a ultima peca vence com gamao (2 pts, cubo 1)",
      sim6.var("_off_h") == 15 and sim6.var("_winner") == 0
      and sim6.var("_win_points") == 2 and sim6.var("_score_h") == 2
      and sim6.var("_phase") == 4 and sim6.var("_games_played") == 1,
      "off=%d vencedor=%d pts=%d placar=%d" % (
          sim6.var("_off_h"), sim6.var("_winner"),
          sim6.var("_win_points"), sim6.var("_score_h")))

# ---------- cenario 7: turno da CPU bate e devolve a vez
sim7 = start_keyboard(3, 4)
sim7.set_board({5: 5, 12: 5, 9: 1, 6: -1, 18: -5, 11: -5})
# peca solta do jogador na casa 9, CPU na casa 6 com dado 3 bate
sim7.poke("_phase", 3)                  # vez da CPU
sim7.run(10)
check("CPU rolou, moveu (batendo a solta) e devolveu a vez",
      sim7.var("_cpu_moves_made") >= 2
      and sim7.var("_cpu_hits_count") >= 1
      and sim7.var("_bar_h") == 1
      and sim7.var("_phase") == 1 and sim7.var("_turn_side") == 0,
      "cpu_lances=%d cpu_hits=%d bar_h=%d fase=%d" % (
          sim7.var("_cpu_moves_made"), sim7.var("_cpu_hits_count"),
          sim7.var("_bar_h"), sim7.var("_phase")))

# ---------- cenario 8: cubo de dobra
sim8 = start_keyboard(3, 1)
sim8.press(1, 0x04)                     # Q dobra antes de rolar
sim8.run(5)
check("jogador dobra e a CPU aceita (cubo 2, dono CPU)",
      sim8.var("_cube") == 2 and sim8.var("_cube_owner") == 1
      and sim8.var("_phase") == 1,
      "cubo=%d dono=%d" % (sim8.var("_cube"),
                           sim8.var("_cube_owner")))
sim8b = start_keyboard(3, 1)
# CPU muito atras: pecas longe + barra cheia
sim8b.set_board({5: 5, 4: 5, 3: 5, 0: -2, 11: -5, 16: -3, 18: -2})
sim8b.poke("_bar_c", 3)
sim8b.press(1, 0x04)                    # Q dobra
sim8b.run(5)
check("CPU muito atras recusa a dobra e o jogador pontua",
      sim8b.var("_winner") == 0 and sim8b.var("_score_h") == 1
      and sim8b.var("_phase") == 4,
      "vencedor=%d placar=%d" % (sim8b.var("_winner"),
                                 sim8b.var("_score_h")))

# ---------- cenario 9: fogo do joystick comeca (modo joystick)
sim9 = Sim()
sim9.run(3)
sim9.press(1, 0x20)                     # fogo / tecla 9
sim9.run(0.5)
check("fogo comeca no modo joystick",
      sim9.var("_control_joystick_mode") == 1
      and sim9.var("_phase") == 1)
sim9.poke("_force_dice1", 6)
sim9.poke("_force_dice2", 1)
sim9.press(1, 0x20)                     # fogo rola 6-1
sim9.run(0.5)
check("joystick: fogo rolou e entrou na fase de mover",
      sim9.var("_phase") == 2 and sim9.var("_nrem") == 2,
      "fase=%d" % sim9.var("_phase"))
sim9.press(1, 0x10)                     # joystick direita
check("joystick direita move o cursor (casa 5 -> 4)",
      sim9.var("_cursor") == 4, "cursor=%d" % sim9.var("_cursor"))
sim9.press(1, 0x08)                     # joystick esquerda
sim9.press(1, 0x20)                     # fogo seleciona casa 5
check("joystick: fogo seleciona a peca",
      sim9.var("_selected") == 5,
      "sel=%d cursor=%d" % (sim9.var("_selected"),
                            sim9.var("_cursor")))
sim9.press(1, 0x04)                     # joystick baixo cancela
check("joystick baixo cancela a selecao (Q nao mistura)",
      sim9.var("_selected") == -1 and sim9.var("_cursor") == 5,
      "sel=%d cursor=%d" % (sim9.var("_selected"),
                            sim9.var("_cursor")))
check("nao travou (halted=False)", not sim9.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
