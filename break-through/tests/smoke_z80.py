#!/usr/bin/env python3
"""Smoke test do binario do BREAK THROUGH num emulador Z80 generico.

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
  Y1 (0xFD): Y/joy-esq=08 1/joy-dir=10 9/fogo=20
  Y0 (0xFE): P=04   Y5 (0xDF): M=02   Y7 (0x7F): O=02
  Y4 (0xEF): espaco=08

Cenarios, cada um numa maquina fresca:
  1. titulo -> M comeca (teclado): 3 vidas, fase 1, 96 blocos,
     O/P movem a raquete, M lanca a bola para cima.
  2. bloco: bola posta sob a fileira de baixo subindo quebra
     bloco e pontua; com 5 ja quebrados, o 6o acelera a bola.
  3. angulo da raquete: impacto no centro sai quase reto;
     impacto na borda esquerda sai inclinado para a esquerda.
  4. perder a bola tira vida e volta ao saque; perder a ultima
     mostra o fim de jogo e o fogo volta ao titulo.
  5. limpar o ultimo bloco avanca para a fase 2 (xadrez).
  6. fogo do joystick comeca (modo joystick): direita move a
     raquete e o fogo lanca a bola.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "break-through"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/break-through-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_paddle_x", "_ball_x", "_ball_y", "_ball_vx",
             "_ball_vy", "_ball_state", "_score", "_lives",
             "_phase", "_bricks_left", "_bricks_broken",
             "_speed_level", "_paddle_hits", "_wall_hits",
             "_control_joystick_mode", "_ticks", "_n_balls",
             "_combo", "_difficulty", "_cap_active", "_cap_type",
             "_laser_timer", "_wide_timer", "_catch_timer",
             "_barrier_on", "_capsules_caught", "_total_broken",
             "_bx", "_by", "_bvx", "_bvy", "_cap_x", "_cap_y"):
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

    def poke_addr(self, addr, value):
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr + 1] = (value >> 8) & 0xFF

    def var_addr(self, addr):
        value = self.m.memory[addr] | (self.m.memory[addr + 1] << 8)
        return value - 0x10000 if value & 0x8000 else value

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
    sim.run(4)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(6)                          # banner da fase + saque
    return sim


def place_ball(sim, x, y, vx, vy):
    sim.poke_addr(symbols["_bx"], x)
    sim.poke_addr(symbols["_by"], y)
    sim.poke_addr(symbols["_bvx"], vx)
    sim.poke_addr(symbols["_bvy"], vy)
    sim.poke("_ball_state", 1)


# ---------- cenario 1: titulo, dificuldade, M comeca
sim = Sim()
sim.run(4)
check("video CG6 (porta 0x80=0x98)", sim.video_mode == 0x98,
      hex(sim.video_mode or 0))
check("reg7 configurado no titulo (IOA saida, IOB entrada)",
      (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
check("sem violacao de direcao do AY",
      sim.direction_violations == 0,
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
check("tela de titulo desenhada (fundo azul + blocos coloridos)",
      sim.colors()[2] > 8000 and sim.colors()[3] > 800
      and sim.colors()[1] > 800 and sim.colors()[0] > 800,
      str(sim.colors()))
check("binario passa de 16 KB (exige PL48) e BSS abaixo de 0x8000",
      len(open(BIN, "rb").read()) > 16384
      and symbols.get("__BSS_END_head", 0xFFFF) < 0x8000,
      "%d bytes, BSS_END=%s" % (len(open(BIN, "rb").read()),
      hex(symbols.get("__BSS_END_head", 0))))
save_images(sim, "/tmp/break-through-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(0, 0x04)                      # P: dificuldade sobe
check("P no titulo sobe a dificuldade para dificil",
      sim.var("_difficulty") == 3, str(sim.var("_difficulty")))
sim.press(7, 0x02)                      # O: volta ao normal
check("O no titulo volta a dificuldade ao normal",
      sim.var("_difficulty") == 2, str(sim.var("_difficulty")))

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(6)                              # banner + saque
check("M comeca no modo teclado: 3 vidas, fase 1, 96 blocos, saque",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_lives") == 3 and sim.var("_phase") == 1
      and sim.var("_bricks_left") == 96
      and sim.var("_ball_state") == 0
      and sim.var("_n_balls") == 1
      and sim.varu("_score") == 0,
      "vidas=%d fase=%d blocos=%d" % (sim.var("_lives"),
      sim.var("_phase"), sim.var("_bricks_left")))
x0 = sim.var("_paddle_x")
sim.hold(0, 0x04, 0.5)                  # P direita
check("P move a raquete para a direita",
      sim.var("_paddle_x") >= x0 + 10,
      "paddle_x %d -> %d" % (x0, sim.var("_paddle_x")))
x1 = sim.var("_paddle_x")
sim.hold(7, 0x02, 0.5)                  # O esquerda
check("O move a raquete para a esquerda",
      sim.var("_paddle_x") <= x1 - 10,
      "paddle_x %d -> %d" % (x1, sim.var("_paddle_x")))
sim.run(0.4)
check("bola acompanha a raquete no saque",
      abs(sim.var("_ball_x") - (sim.var("_paddle_x") + 9)) <= 1,
      "bola=%d raquete=%d" % (sim.var("_ball_x"),
      sim.var("_paddle_x")))
sim.press(5, 0x02, 0.2)                 # M lanca
sim.run(0.3)
check("M lanca a bola para cima",
      sim.var("_ball_state") == 1 and sim.var("_ball_vy") < 0,
      "estado=%d vy=%d" % (sim.var("_ball_state"),
      sim.var("_ball_vy")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0,
      str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: raquete acompanha a bola por alguns segundos
sim2 = start_keyboard()
sim2.press(5, 0x02, 0.2)                # lanca
_prev_paddle = [54]

def track(s):
    bx = s.var("_ball_x")
    nx = max(4, min(104, bx - 9))
    if _prev_paddle[0] is not None and _prev_paddle[0] != nx:
        for y in range(173, 180):
            for x in range(_prev_paddle[0], _prev_paddle[0] + 20):
                addr = 0x8000 + y * 32 + (x >> 2)
                shift = 6 - (x & 3) * 2
                s.m.memory[addr] = (s.m.memory[addr]
                                    & ~(3 << shift)) | (2 << shift)
    _prev_paddle[0] = nx
    s.poke("_paddle_x", nx)

sim2.run(7, sample=track)
check("bola quebra blocos sozinha em 7 s de jogo",
      sim2.var("_bricks_broken") >= 1 and sim2.varu("_score") > 0,
      "quebrados=%d pontos=%d vidas=%d" % (
          sim2.var("_bricks_broken"), sim2.varu("_score"),
          sim2.var("_lives")))
# redesenha a raquete na VRAM para a previa (o track mexeu por poke)
for yy in range(176, 180):
    for xx in range(sim2.var("_paddle_x"),
                    sim2.var("_paddle_x") + 20):
        addr = 0x8000 + yy * 32 + (xx >> 2)
        shift = 6 - (xx & 3) * 2
        col = 1 if yy == 176 else 0
        sim2.m.memory[addr] = (sim2.m.memory[addr]
                               & ~(3 << shift)) | (col << shift)
save_images(sim2, PPM)
print("preview.png atualizado")

# ---------- cenario 2: bloco, combo e aceleracao no 10o
sim3 = start_keyboard()
# fileira de baixo (r=7): y=59..62, col 0: x=4..12
place_ball(sim3, 8, 66, 0, -16)
sim3.run(1.2)
check("bola subindo quebra o bloco, pontua com combo e quica",
      sim3.var("_bricks_broken") == 1
      and sim3.var("_bricks_left") == 95
      and sim3.varu("_score") == 15
      and sim3.var("_combo") == 1
      and sim3.var("_ball_vy") > 0,
      "quebrados=%d pontos=%d combo=%d vy=%d" % (
          sim3.var("_bricks_broken"), sim3.varu("_score"),
          sim3.var("_combo"), sim3.var("_ball_vy")))
sim3.poke("_bricks_broken", 9)
place_ball(sim3, 18, 66, 0, -16)        # sob a coluna 1
sim3.run(0.6)
check("10o bloco quebrado acelera a bola (speed_level sobe)",
      sim3.var("_bricks_broken") == 10
      and sim3.var("_speed_level") == 1,
      "quebrados=%d nivel=%d" % (sim3.var("_bricks_broken"),
      sim3.var("_speed_level")))

# ---------- cenario 3: angulo conforme o impacto na raquete
sim4 = start_keyboard()
px = sim4.var("_paddle_x")              # 54, centro 64
place_ball(sim4, px + 9, 168, 0, 16)
sim4.run(0.5)
check("impacto no centro: quica quase reto e zera o combo",
      sim4.var("_paddle_hits") >= 1 and sim4.var("_ball_vy") < 0
      and abs(sim4.var("_ball_vx")) <= 2
      and sim4.var("_combo") == 0,
      "vx=%d vy=%d" % (sim4.var("_ball_vx"), sim4.var("_ball_vy")))
place_ball(sim4, px, 168, 0, 16)
sim4.run(0.5)
check("impacto na borda esquerda: sai inclinado p/ esquerda",
      sim4.var("_ball_vy") < 0 and sim4.var("_ball_vx") <= -8,
      "vx=%d vy=%d" % (sim4.var("_ball_vx"), sim4.var("_ball_vy")))
place_ball(sim4, px + 17, 168, 0, 16)
sim4.run(0.5)
check("impacto na borda direita: sai inclinado p/ direita",
      sim4.var("_ball_vy") < 0 and sim4.var("_ball_vx") >= 8,
      "vx=%d vy=%d" % (sim4.var("_ball_vx"), sim4.var("_ball_vy")))

# ---------- cenario 4: capsulas (multibola, larga, muro)
sim8 = start_keyboard()
sim8.press(5, 0x02, 0.2)                # lanca
sim8.run(0.3)
def drop_capsule(s, tipo):
    s.poke("_cap_type", tipo)
    s.poke("_cap_x", s.var("_paddle_x") + 5)
    s.poke("_cap_y", 168)
    s.poke("_cap_active", 1)
    s.run(0.8)
drop_capsule(sim8, 1)                   # M multibola
check("capsula M pega: vira multibola de 3",
      sim8.var("_capsules_caught") >= 1
      and sim8.var("_n_balls") == 3,
      "pegas=%d bolas=%d" % (sim8.var("_capsules_caught"),
      sim8.var("_n_balls")))
drop_capsule(sim8, 0)                   # W larga
check("capsula W pega: raquete larga temporizada",
      sim8.var("_wide_timer") > 0, str(sim8.var("_wide_timer")))
drop_capsule(sim8, 6)                   # B muro
check("capsula B pega: muro do fundo ligado",
      sim8.var("_barrier_on") == 1)
# bola caindo longe da raquete quica no muro, sem perder vida
lives0 = sim8.var("_lives")
place_ball(sim8, 10, 178, 0, 16)
sim8.run(0.8)
check("muro salva a bola uma vez e se consome",
      sim8.var("_barrier_on") == 0
      and sim8.var("_lives") == lives0
      and sim8.var("_ball_vy") < 0,
      "muro=%d vidas=%d vy=%d" % (sim8.var("_barrier_on"),
      sim8.var("_lives"), sim8.var("_ball_vy")))

# ---------- cenario 5: laser atira e quebra bloco
sim9 = start_keyboard()
sim9.poke("_laser_timer", 900)
place_ball(sim9, 10, 120, 0, -8)        # bola voando longe
sim9.press(5, 0x02, 0.2)                # M atira o laser
sim9.run(3.5)
check("laser da raquete quebra bloco da muralha",
      sim9.var("_bricks_broken") >= 1,
      "quebrados=%d" % sim9.var("_bricks_broken"))

# ---------- cenario 6: perder bola, vida e fim de jogo
sim5 = start_keyboard()
place_ball(sim5, 10, 184, 0, 16)
sim5.run(4)
check("bola no fundo perde vida e volta ao saque",
      sim5.var("_lives") == 2 and sim5.var("_ball_state") == 0
      and sim5.var("_n_balls") == 1,
      "vidas=%d estado=%d" % (sim5.var("_lives"),
      sim5.var("_ball_state")))
sim5.poke("_lives", 1)
place_ball(sim5, 10, 184, 0, 16)
sim5.run(5)
check("perder a ultima vida encerra a partida",
      sim5.var("_lives") == 0, "vidas=%d" % sim5.var("_lives"))
sim5.press(5, 0x02, 0.2)
sim5.run(0.5)
check("fogo/M no fim de jogo volta ao titulo (96 blocos)",
      sim5.var("_bricks_left") == 96 and sim5.var("_lives") == 3,
      "blocos=%d vidas=%d" % (sim5.var("_bricks_left"),
      sim5.var("_lives")))

# ---------- cenario 7: limpar a muralha avanca de fase
sim6 = start_keyboard()
sim6.poke("_bricks_left", 1)
place_ball(sim6, 8, 66, 0, -16)
sim6.run(7)
check("quebrar o ultimo bloco avanca para a fase 2 (xadrez)",
      sim6.var("_phase") == 2 and sim6.var("_bricks_left") == 49
      and sim6.var("_ball_state") == 0,
      "fase=%d blocos=%d" % (sim6.var("_phase"),
      sim6.var("_bricks_left")))

# ---------- cenario 8: fogo do joystick comeca e joga
sim7 = Sim()
sim7.run(4)
sim7.press(1, 0x20)                     # fogo / tecla 9
sim7.run(6)
check("fogo comeca no modo joystick",
      sim7.var("_control_joystick_mode") == 1
      and sim7.var("_lives") == 3
      and sim7.var("_bricks_left") == 96)
x0 = sim7.var("_paddle_x")
sim7.hold(1, 0x10, 0.5)                 # joystick direita
check("joystick direita move a raquete",
      sim7.var("_paddle_x") >= x0 + 10,
      "paddle_x %d -> %d" % (x0, sim7.var("_paddle_x")))
sim7.press(1, 0x20, 0.2)                # fogo lanca
sim7.run(0.3)
check("fogo do joystick lanca a bola",
      sim7.var("_ball_state") == 1 and sim7.var("_ball_vy") < 0,
      "estado=%d vy=%d" % (sim7.var("_ball_state"),
      sim7.var("_ball_vy")))
check("nao travou (halted=False)", not sim7.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
