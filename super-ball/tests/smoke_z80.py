"""Smoke test do binario do SUPER BALL num emulador Z80 generico.

Nao usa a BIOS do MC-1000: carrega o binario em 0x0100, entra em
0x0200 (modo gaming/TLOAD do z88dk), simula as portas do
AY-3-8910 e a porta 0x80, dispara o interrupt de 368 Hz e confere
a VRAM (0x8000, CG6 128x192). Variaveis do jogo sao lidas da
memoria pelos enderecos do .map do build (-m). A pilha fica em
0x7FFF: o jogo exige ROM B + PL48 (48 KB), o BSS passa de
0x3FFF mas fica abaixo da janela de VRAM (0x8000).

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
  1. titulo -> M comeca (teclado): raquete nos dois eixos,
     M lanca a bola.
  2. estrela-alvo apaga e o combo multiplica.
  3. raquete rebate e zera o combo.
  4. pino desvia a bola.
  5. espinho estoura a bola.
  6. SUPER ativado pelo fogo quebra espinho.
  7. ultimo alvo completa a fase e avanca.
  8. ralo com 1 vida: fim de jogo e recomeco.
  9. tempo esgotado perde a bola.
 10. fogo do joystick comeca (modo joystick): lados, cima,
     baixo e lancamento pelo fogo.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "super-ball"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/superball-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_paddle_x", "_paddle_y", "_ball_x", "_ball_y",
             "_ball_vx8", "_ball_vy8", "_ball_state", "_level_no",
             "_score", "_lives", "_targets_left", "_targets_hit",
             "_combo", "_super_meter", "_super_on",
             "_bounces_count", "_launches_count", "_peg_hits",
             "_spikes_smashed", "_deaths_count", "_levels_cleared",
             "_time_left", "_target_x", "_target_y", "_target_on",
             "_peg_x", "_peg_y", "_spike_x", "_spike_y",
             "_ball_bx8", "_ball_by8",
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
        self.m.sp = 0x7FFF          # PL48: RAM acima dos 16 KB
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


def poke_idx(sim, name, idx, value):
    addr = symbols[name] + idx * 2
    sim.m.memory[addr] = value & 0xFF
    sim.m.memory[addr + 1] = (value >> 8) & 0xFF


def var_idx(sim, name, idx):
    addr = symbols[name] + idx * 2
    value = sim.m.memory[addr] | (sim.m.memory[addr + 1] << 8)
    return value - 0x10000 if value & 0x8000 else value


def put_ball(sim, x, y, vx8=0, vy8=0):
    sim.poke("_ball_state", 1)
    sim.poke("_ball_bx8", x * 8)
    sim.poke("_ball_by8", y * 8)
    sim.poke("_ball_x", x)
    sim.poke("_ball_y", y)
    sim.poke("_ball_vx8", vx8)
    sim.poke("_ball_vy8", vy8)


def start_keyboard():
    sim = Sim()
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(2.2)                        # introducao da fase 1
    sim.run(0.5)                        # quadros ociosos (borda)
    return sim


# ---------- cenario 1: titulo, M comeca, raquete e lancamento
sim = Sim()
sim.run(2)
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
import os
bin_size = os.path.getsize(BIN)
check("binario exige PL48 (passa de 16 KB, BSS acima de 0x3FFF)",
      bin_size > 16384
      and symbols.get("__BSS_END_head", 0) > 0x3FFF
      and symbols.get("__BSS_END_head", 0xFFFF) < 0x8000,
      "%d bytes, BSS ate %s" % (bin_size,
      hex(symbols.get("__BSS_END_head", 0))))
check("tela de titulo desenhada (azul + amarelo + verde)",
      sim.colors()[2] > 8000 and sim.colors()[1] > 800
      and sim.colors()[0] > 300,
      str(sim.colors()))
save_images(sim, "/tmp/superball-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(2.2)
check("M comeca no modo teclado: fase 1, 3 vidas, 10 alvos, bola presa",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_level_no") == 1 and sim.var("_lives") == 3
      and sim.var("_targets_left") == 10
      and sim.var("_ball_state") == 0
      and sim.varu("_score") == 0,
      "fase=%d vidas=%d alvos=%d" % (sim.var("_level_no"),
      sim.var("_lives"), sim.var("_targets_left")))
check("arena CG6 desenhada (4 cores presentes)",
      sim.colors()[0] > 300 and sim.colors()[1] > 200
      and sim.colors()[2] > 5000 and sim.colors()[3] > 100,
      str(sim.colors()))
x0 = sim.var("_paddle_x")
sim.hold(0, 0x04, 0.8)                  # P direita
check("P move a raquete para a direita",
      sim.var("_paddle_x") >= x0 + 10,
      "paddle_x %d -> %d" % (x0, sim.var("_paddle_x")))
sim.run(0.3)
y0 = sim.var("_paddle_y")
sim.hold(1, 0x04, 0.6)                  # Q sobe (modo teclado)
check("Q sobe a raquete no modo teclado",
      sim.var("_paddle_y") <= y0 - 6,
      "paddle_y %d -> %d" % (y0, sim.var("_paddle_y")))
sim.hold(1, 0x01, 0.6)                  # A desce
check("A desce a raquete de volta",
      sim.var("_paddle_y") >= y0 - 2,
      "paddle_y -> %d" % sim.var("_paddle_y"))
sim.poke("_paddle_x", 16)
sim.run(0.3)
sim.press(5, 0x02)                      # M lanca a bola
sim.run(0.4)
check("M lanca a bola presa",
      sim.var("_ball_state") == 1 and sim.var("_launches_count") == 1,
      "estado=%d lances=%d" % (sim.var("_ball_state"),
      sim.var("_launches_count")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# previa de jogo: bola em voo sobre a raquete, alvos e pinos
put_ball(sim, 58, 96, 16, -30)
sim.run(0.3)
save_images(sim, PPM)
print("preview.png atualizado")

# ---------- cenario 2: alvo apaga, combo multiplica
sim2 = start_keyboard()
tx = var_idx(sim2, "_target_x", 0)
ty = var_idx(sim2, "_target_y", 0)
put_ball(sim2, tx + 1, ty + 1, 0, -8)
sim2.run(0.4)
check("bola apaga a estrela-alvo e pontua",
      sim2.var("_targets_hit") == 1
      and sim2.var("_targets_left") == 9
      and sim2.varu("_score") >= 100 and sim2.var("_combo") == 1,
      "alvos=%d pontos=%d combo=%d" % (sim2.var("_targets_hit"),
      sim2.varu("_score"), sim2.var("_combo")))
tx = var_idx(sim2, "_target_x", 1)
ty = var_idx(sim2, "_target_y", 1)
put_ball(sim2, tx + 1, ty + 1, 0, -8)
sim2.run(0.4)
check("segundo alvo sem raquete vale combo 2x",
      sim2.var("_targets_hit") == 2 and sim2.var("_combo") == 2
      and sim2.varu("_score") >= 300,
      "pontos=%d combo=%d" % (sim2.varu("_score"),
      sim2.var("_combo")))

# ---------- cenario 3: raquete rebate e zera o combo
sim3 = start_keyboard()
sim3.poke("_combo", 3)
put_ball(sim3, sim3.var("_paddle_x") + 11,
         sim3.var("_paddle_y") - 16, 0, 40)
sim3.run(0.6)
check("raquete rebate a bola e zera o combo",
      sim3.var("_bounces_count") >= 1 and sim3.var("_combo") == 0
      and sim3.var("_ball_vy8") < 0,
      "rebatidas=%d combo=%d vy=%d" % (sim3.var("_bounces_count"),
      sim3.var("_combo"), sim3.var("_ball_vy8")))

# ---------- cenario 4: pino desvia a bola
sim4 = start_keyboard()
put_ball(sim4, var_idx(sim4, "_peg_x", 0),
         var_idx(sim4, "_peg_y", 0) - 10, 0, 40)
sim4.run(0.6)
check("pino desvia a bola e pontua",
      sim4.var("_peg_hits") >= 1 and sim4.varu("_score") >= 10,
      "pinos=%d pontos=%d" % (sim4.var("_peg_hits"),
      sim4.varu("_score")))

# ---------- cenario 5: espinho estoura a bola
sim5 = start_keyboard()
put_ball(sim5, var_idx(sim5, "_spike_x", 0) + 2,
         var_idx(sim5, "_spike_y", 0), 0, 8)
sim5.run(3)
check("espinho estoura a bola e perde vida",
      sim5.var("_lives") == 2 and sim5.var("_deaths_count") == 1
      and sim5.var("_ball_state") == 0,
      "vidas=%d mortes=%d" % (sim5.var("_lives"),
      sim5.var("_deaths_count")))

# ---------- cenario 6: SUPER quebra espinho
sim6 = start_keyboard()
sim6.press(5, 0x02)
sim6.run(0.3)
sim6.poke("_super_meter", 8)
sim6.press(5, 0x02)                     # M ativa o SUPER
sim6.run(0.3)
check("fogo com medidor cheio ativa o SUPER",
      sim6.var("_super_on") > 0 and sim6.var("_super_meter") < 8,
      "super=%d medidor=%d" % (sim6.var("_super_on"),
      sim6.var("_super_meter")))
put_ball(sim6, var_idx(sim6, "_spike_x", 0) + 2,
         var_idx(sim6, "_spike_y", 0), 0, 8)
sim6.run(0.5)
check("bola SUPER quebra o espinho sem perder vida",
      sim6.var("_spikes_smashed") == 1 and sim6.var("_lives") == 3,
      "quebrados=%d vidas=%d" % (sim6.var("_spikes_smashed"),
      sim6.var("_lives")))

# ---------- cenario 7: ultimo alvo completa a fase
sim7 = start_keyboard()
for i in range(1, 10):
    poke_idx(sim7, "_target_on", i, 0)
sim7.poke("_targets_left", 1)
put_ball(sim7, var_idx(sim7, "_target_x", 0) + 1,
         var_idx(sim7, "_target_y", 0) + 1, 0, -8)
sim7.run(5)
check("apagar o ultimo alvo avanca para a fase 2",
      sim7.var("_level_no") == 2
      and sim7.var("_levels_cleared") == 1
      and sim7.var("_targets_left") == 10,
      "fase=%d completas=%d pontos=%d" % (sim7.var("_level_no"),
      sim7.var("_levels_cleared"), sim7.varu("_score")))

# ---------- cenario 8: ralo, fim de jogo e recomeco
sim8 = start_keyboard()
sim8.poke("_lives", 1)
put_ball(sim8, 60, 182, 0, 40)
sim8.run(3)
check("cair no ralo com 1 vida encerra o jogo",
      sim8.var("_lives") == 0 and sim8.var("_deaths_count") == 1,
      "vidas=%d mortes=%d" % (sim8.var("_lives"),
      sim8.var("_deaths_count")))
sim8.press(5, 0x02)                     # M: volta ao titulo
sim8.run(0.5)
sim8.press(5, 0x02)                     # M: recomeca
sim8.run(2.2)
check("fogo apos o fim recomeca com 3 vidas na fase 1",
      sim8.var("_lives") == 3 and sim8.var("_level_no") == 1
      and sim8.varu("_score") == 0,
      "vidas=%d fase=%d" % (sim8.var("_lives"),
      sim8.var("_level_no")))

# ---------- cenario 9: tempo esgotado perde a bola
sim9 = start_keyboard()
poke_hold(sim9, {"_time_left": 1, "_ball_state": 1,
                 "_ball_bx8": 20 * 8, "_ball_by8": 90 * 8,
                 "_ball_vx8": 0, "_ball_vy8": 0}, 2.0)
sim9.run(3)
check("tempo esgotado perde a bola e vida",
      sim9.var("_lives") == 2 and sim9.var("_deaths_count") == 1,
      "vidas=%d mortes=%d tempo=%d" % (sim9.var("_lives"),
      sim9.var("_deaths_count"), sim9.var("_time_left")))

# ---------- cenario 10: fogo do joystick comeca (modo joystick)
sim10 = Sim()
sim10.run(2)
sim10.press(1, 0x20)                    # fogo / tecla 9
sim10.run(2.2)
check("fogo comeca no modo joystick",
      sim10.var("_control_joystick_mode") == 1
      and sim10.var("_lives") == 3
      and sim10.var("_ball_state") == 0)
x0 = sim10.var("_paddle_x")
sim10.hold(1, 0x10, 0.8)                # joystick direita
check("joystick direita move a raquete",
      sim10.var("_paddle_x") >= x0 + 10,
      "paddle_x %d -> %d" % (x0, sim10.var("_paddle_x")))
y0 = sim10.var("_paddle_y")
sim10.hold(1, 0x02, 0.6)                # joystick cima
check("joystick cima sobe a raquete",
      sim10.var("_paddle_y") <= y0 - 6,
      "paddle_y %d -> %d" % (y0, sim10.var("_paddle_y")))
sim10.hold(1, 0x04, 0.6)                # joystick baixo (bit Q)
check("joystick baixo desce a raquete no modo joystick",
      sim10.var("_paddle_y") >= y0 - 2,
      "paddle_y -> %d" % sim10.var("_paddle_y"))
sim10.press(1, 0x20)                    # fogo lanca
sim10.run(0.4)
check("fogo do joystick lanca a bola",
      sim10.var("_ball_state") == 1
      and sim10.var("_launches_count") == 1)
check("nao travou (halted=False)", not sim10.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
