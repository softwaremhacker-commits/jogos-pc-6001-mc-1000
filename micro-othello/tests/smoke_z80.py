#!/usr/bin/env python3
"""Smoke test do binario do MICRO OTHELLO num emulador Z80 generico.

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
  1. titulo -> P sobe o nivel p/ 3, M comeca (teclado): posicao
     inicial 2x2, 4 jogadas validas, Q/A movem o cursor, jogada
     invalida recusada, jogada valida vira peca e a CPU
     (nivel 3) responde.
  2. passar a vez + fim: tabuleiro montado por poke sem jogada
     para o jogador; ele passa, a CPU joga, enche e vence.
  3. vitoria do jogador: poke de reta final, coloca a ultima
     peca, vira e vence por 64x0.
  4. fogo do joystick comeca (modo joystick, nivel 2): cursor
     anda com o joystick e o fogo coloca a peca.
  5. nivel 1: O no titulo baixa o nivel, CPU facil responde.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "micro-othello"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/micro-othello.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_board", "_cursor_x", "_cursor_y", "_player_count",
             "_cpu_count", "_level", "_turn", "_game_state",
             "_moves_made", "_passes_count", "_invalid_count",
             "_valid_count", "_last_x", "_last_y", "_winner",
             "_cpu_moves", "_control_joystick_mode", "_ticks"):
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
        for _ in range(steps):
            self.m.ticks_to_stop = 3579545 // 368
            self.m.run()
            self.m.on_handle_active_int()

    def press(self, line, mask, sec=0.25):
        self.pressed[line] = mask
        self.run(sec)
        self.pressed[line] = 0
        self.run(0.25)

    def var(self, name):
        addr = symbols[name]
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

    def poke(self, name, value):
        addr = symbols[name]
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def cell(self, x, y):
        return self.m.memory[symbols["_board"] + y * 8 + x]

    def set_board(self, cells):
        base = symbols["_board"]
        for i, v in enumerate(cells):
            self.m.memory[base + i] = v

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


def save_images(sim, ppm_path, png):
    palette = [(0, 200, 0), (240, 220, 0), (0, 60, 220),
               (220, 30, 30)]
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
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(1.5)
    return sim


# ---------- cenario 1: titulo, nivel 3, jogada e resposta da CPU
sim = Sim()
sim.run(2)
check("video CG6 (porta 0x80=0x98, CSS=0)", sim.video_mode == 0x98,
      hex(sim.video_mode or 0))
check("reg7 configurado no titulo (IOA saida, IOB entrada)",
      (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
check("sem violacao de direcao do AY",
      sim.direction_violations == 0, str(sim.direction_violations))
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
check("titulo desenhado (fundo azul, tabuleiro verde, amarelo)",
      sim.colors()[2] > 8000 and sim.colors()[0] > 2000
      and sim.colors()[1] > 500, str(sim.colors()))
check("nivel padrao 2 no titulo", sim.var("_level") == 2,
      str(sim.var("_level")))
save_images(sim, "/tmp/micro-othello-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(0, 0x04)                      # P: nivel 2 -> 3
check("P no titulo sobe o nivel para 3 (dificil)",
      sim.var("_level") == 3, str(sim.var("_level")))
sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(1.5)
check("M comeca no modo teclado: 2x2, sua vez, 4 validas",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_game_state") == 1 and sim.var("_turn") == 1
      and sim.var("_player_count") == 2
      and sim.var("_cpu_count") == 2
      and sim.var("_valid_count") == 4,
      "voce=%d cpu=%d validas=%d" % (sim.var("_player_count"),
      sim.var("_cpu_count"), sim.var("_valid_count")))
check("pecas centrais e cursor numa casa valida (2,4)",
      sim.cell(3, 3) == 1 and sim.cell(4, 4) == 1
      and sim.cell(4, 3) == 2 and sim.cell(3, 4) == 2
      and sim.var("_cursor_x") == 2 and sim.var("_cursor_y") == 4)
check("placar espelhado MC_SCOREA/B = 2/2",
      mem[0x123] == 2 and mem[0x124] == 2,
      "%d/%d" % (mem[0x123], mem[0x124]))
check("tabuleiro verde classico domina a tela",
      sim.colors()[0] > 8000, str(sim.colors()))

sim.press(1, 0x04)                      # Q sobe p/ (2,3) invalida
check("Q move o cursor para cima", sim.var("_cursor_y") == 3,
      "cursor=(%d,%d)" % (sim.var("_cursor_x"), sim.var("_cursor_y")))
sim.press(5, 0x02)                      # M tenta colocar
check("jogada invalida recusada, contagem intacta",
      sim.var("_invalid_count") == 1
      and sim.var("_player_count") == 2
      and sim.var("_moves_made") == 0
      and sim.var("_turn") == 1)
sim.press(1, 0x01)                      # A desce p/ (2,4)
sim.press(7, 0x02)                      # O esquerda (1,4)
sim.press(0, 0x04)                      # P direita (2,4)
check("A/O/P movem o cursor de volta a (2,4)",
      sim.var("_cursor_x") == 2 and sim.var("_cursor_y") == 4,
      "cursor=(%d,%d)" % (sim.var("_cursor_x"), sim.var("_cursor_y")))
sim.press(5, 0x02)                      # M coloca em (2,4)
sim.run(7)                              # vira + CPU responde
check("coloca e vira: jogador fez 1, CPU (nivel 3) respondeu",
      sim.var("_moves_made") == 1 and sim.var("_cpu_moves") == 1
      and sim.cell(2, 4) == 1
      and sim.var("_player_count") + sim.var("_cpu_count") == 6
      and sim.var("_turn") == 1
      and sim.var("_valid_count") > 0,
      "voce=%d cpu=%d validas=%d" % (sim.var("_player_count"),
      sim.var("_cpu_count"), sim.var("_valid_count")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))
sim.press(7, 0x02)                      # O: cursor visivel na previa
save_images(sim, PPM, "preview.png")
print("preview.png atualizado")

# ---------- cenario 2: sem jogada, passa; CPU enche e vence
sim2 = start_keyboard()
cells = [2] * 64
cells[0] = 0                            # unica casa vazia
cells[1] = 1                            # so a CPU cerca aqui
sim2.set_board(cells)
sim2.run(12)                             # aviso, CPU joga, fim
check("sem jogada valida o jogador passa a vez",
      sim2.var("_passes_count") >= 1,
      "passadas=%d" % sim2.var("_passes_count"))
check("CPU joga a ultima casa e vence o fim de jogo",
      sim2.var("_game_state") == 2 and sim2.var("_winner") == 2
      and sim2.var("_cpu_count") == 64
      and sim2.var("_player_count") == 0
      and sim2.var("_turn") == 0,
      "voce=%d cpu=%d vencedor=%d" % (sim2.var("_player_count"),
      sim2.var("_cpu_count"), sim2.var("_winner")))

# ---------- cenario 3: jogador coloca a ultima e vence
sim3 = start_keyboard()
cells = [1] * 64
cells[0] = 0
cells[1] = 2                            # jogador cerca em (0,0)
sim3.set_board(cells)
sim3.poke("_cursor_x", 0)
sim3.poke("_cursor_y", 0)
sim3.run(1.5)
check("reta final: 1 jogada valida para o jogador",
      sim3.var("_valid_count") == 1, str(sim3.var("_valid_count")))
sim3.press(5, 0x02)                     # M coloca em (0,0)
sim3.run(6)
check("ultima peca vira e o jogador vence por 64x0",
      sim3.var("_game_state") == 2 and sim3.var("_winner") == 1
      and sim3.var("_player_count") == 64
      and sim3.var("_cpu_count") == 0,
      "voce=%d cpu=%d vencedor=%d" % (sim3.var("_player_count"),
      sim3.var("_cpu_count"), sim3.var("_winner")))
sim3.press(5, 0x02)                     # M volta ao titulo
sim3.run(0.5)
check("fogo no fim de jogo volta ao titulo",
      sim3.var("_game_state") == 0, str(sim3.var("_game_state")))

# ---------- cenario 4: joystick comeca (nivel 2)
sim4 = Sim()
sim4.run(2)
sim4.press(1, 0x20)                     # fogo do joystick
sim4.run(1.5)
check("fogo comeca no modo joystick, nivel 2",
      sim4.var("_control_joystick_mode") == 1
      and sim4.var("_level") == 2
      and sim4.var("_game_state") == 1
      and sim4.var("_player_count") == 2)
sim4.press(1, 0x10)                     # joystick direita
check("joystick direita move o cursor",
      sim4.var("_cursor_x") == 3, str(sim4.var("_cursor_x")))
sim4.press(1, 0x08)                     # joystick esquerda
sim4.press(1, 0x02)                     # joystick cima
check("joystick esquerda/cima movem o cursor",
      sim4.var("_cursor_x") == 2 and sim4.var("_cursor_y") == 3,
      "cursor=(%d,%d)" % (sim4.var("_cursor_x"),
      sim4.var("_cursor_y")))
sim4.press(1, 0x04)                     # joystick baixo (bit Q)
check("joystick baixo desce no modo joystick",
      sim4.var("_cursor_y") == 4, str(sim4.var("_cursor_y")))
sim4.press(1, 0x20)                     # fogo coloca em (2,4)
sim4.run(7)
check("fogo coloca a peca e a CPU (nivel 2) responde",
      sim4.var("_moves_made") == 1 and sim4.var("_cpu_moves") == 1
      and sim4.var("_player_count") + sim4.var("_cpu_count") == 6
      and sim4.var("_turn") == 1)
check("nao travou (halted=False)", not sim4.m.halted)

# ---------- cenario 5: nivel 1 (facil)
sim5 = Sim()
sim5.run(2)
sim5.press(7, 0x02)                     # O: nivel 2 -> 1
check("O no titulo baixa o nivel para 1 (facil)",
      sim5.var("_level") == 1, str(sim5.var("_level")))
sim5.press(5, 0x02)                     # M comeca
sim5.run(1.5)
sim5.press(5, 0x02)                     # M coloca em (2,4)
sim5.run(7)
check("CPU facil (nivel 1) responde com jogada valida",
      sim5.var("_cpu_moves") == 1
      and sim5.var("_player_count") + sim5.var("_cpu_count") == 6
      and sim5.var("_turn") == 1
      and sim5.var("_valid_count") > 0,
      "voce=%d cpu=%d" % (sim5.var("_player_count"),
      sim5.var("_cpu_count")))

passed = 0
for ok in checks:
    if ok:
        passed += 1
print("SMOKE TEST:", "OK" if passed == len(checks) else "FALHOU",
      "(%d/%d verificacoes)" % (passed, len(checks)))
sys.exit(0 if passed == len(checks) else 1)
