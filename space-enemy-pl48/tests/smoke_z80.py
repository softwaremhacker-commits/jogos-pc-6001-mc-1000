#!/usr/bin/env python3
"""Smoke test do binario do SPACE ENEMY PL48 num emulador Z80 generico.

Nao usa a BIOS do MC-1000: carrega o binario em 0x0100, entra em
0x0200 (modo gaming/TLOAD do z88dk), simula as portas do
AY-3-8910 e a porta 0x80, dispara o interrupt de 368 Hz e confere
a VRAM (0x8000, CG6 128x192). Variaveis do jogo sao lidas da
memoria pelos enderecos do .map do build (-m); os arrays de
inimigos/cupulas/tiros sao bytes (poke/leitura de 1 byte).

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
  1. titulo -> M comeca (teclado): 18 inimigos, 3 vidas, base 12;
     P/O movem, Q sobe, A desce, M atira.
  2. mergulho natural: inimigo se desprende, mergulha e atira;
     previa de jogo capturada com mergulhador na tela.
  3. tiro derruba mergulhador (pontos dobrados do mergulho).
  4. kamikaze bate na cupula central e tira integridade da base.
  5. onda limpa: bonus, onda 2 com formacao nova.
  6. tiro inimigo mata a nave: perde vida e renasce.
  7. cupulas zeradas: base destruida (fim mesmo com vidas).
  8. fogo do joystick comeca (modo joystick): direita, baixo
     (bit Q) e fogo funcionam.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "space-enemy-pl48"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/space-enemy-pl48-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_ship_x", "_ship_y", "_score", "_lives", "_wave",
             "_enemies_alive", "_divers_count", "_kills",
             "_shots_fired", "_dives_count", "_enemy_shots_fired",
             "_base_hp_total", "_base_destroyed", "_en_state",
             "_en_x", "_en_y", "_en_kami", "_dome_hp", "_eb_on",
             "_eb_x", "_eb_y", "_control_joystick_mode", "_ticks",
             "_boss_on", "_boss_hp", "_boss_x", "_pu_on",
             "_pu_type", "_pu_x", "_pu_y", "_shield_timer",
             "_difficulty", "_formation"):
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
        self.m.sp = 0xBFFF  # PL48: pilha no topo dos 48 KB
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


def start_keyboard():
    sim = Sim()
    sim.run(3)  # titulo leva ~2 s para desenhar
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(0.5)
    return sim


# ---------- cenario 1: titulo, M comeca, mover/subir/descer/atirar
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
check("tela de titulo desenhada (espaco azul + cores)",
      sim.colors()[2] > 15000 and sim.colors()[1] > 300
      and sim.colors()[3] > 100 and sim.colors()[0] > 500,
      str(sim.colors()))
save_images(sim, "/tmp/space-enemy-pl48-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(0, 0x04)                      # P: dificuldade sobe
check("P no titulo sobe a dificuldade", sim.var("_difficulty") == 2,
      str(sim.var("_difficulty")))
sim.press(7, 0x02)                      # O: volta ao normal
check("O no titulo volta a dificuldade normal",
      sim.var("_difficulty") == 1, str(sim.var("_difficulty")))
sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(0.5)
check("M comeca no modo teclado: 28 inimigos, 3 vidas, base 20",
      sim.var("_control_joystick_mode") == 0
      and sim.varu("_score") == 0 and sim.var("_lives") == 3
      and sim.var("_wave") == 1 and sim.var("_enemies_alive") == 28
      and sim.var("_base_hp_total") == 20,
      "vidas=%d onda=%d inimigos=%d base=%d" % (sim.var("_lives"),
      sim.var("_wave"), sim.var("_enemies_alive"),
      sim.var("_base_hp_total")))
check("cena CG6 desenhada (azul + verde + amarelo + vermelho)",
      sim.colors()[2] > 12000 and sim.colors()[0] > 800
      and sim.colors()[1] > 500 and sim.colors()[3] > 100,
      str(sim.colors()))
x0 = sim.var("_ship_x")
sim.hold(0, 0x04, 0.6)                  # P direita
check("P move a nave para a direita", sim.var("_ship_x") >= x0 + 8,
      "ship_x %d -> %d" % (x0, sim.var("_ship_x")))
x0 = sim.var("_ship_x")
sim.hold(7, 0x02, 0.6)                  # O esquerda
check("O move a nave para a esquerda", sim.var("_ship_x") <= x0 - 8,
      "ship_x %d -> %d" % (x0, sim.var("_ship_x")))
y0 = sim.var("_ship_y")
sim.hold(1, 0x04, 0.5)                  # Q sobe (modo teclado)
check("Q sobe na faixa de defesa", sim.var("_ship_y") <= y0 - 6,
      "ship_y %d -> %d" % (y0, sim.var("_ship_y")))
y0 = sim.var("_ship_y")
sim.hold(1, 0x01, 0.5)                  # A desce
check("A desce de volta", sim.var("_ship_y") >= y0 + 6,
      "ship_y %d -> %d" % (y0, sim.var("_ship_y")))
shots0 = sim.var("_shots_fired")
sim.hold(5, 0x02, 0.8)                  # M atira
check("M atira (2 tiros simultaneos, cadencia)",
      sim.var("_shots_fired") >= shots0 + 2,
      "tiros %d -> %d" % (shots0, sim.var("_shots_fired")))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100,
      str(sim.reg7_writes))

# ---------- cenario 2: mergulho natural + previa de jogo
sim2 = start_keyboard()
best = (0, None)
for _ in range(240):                    # ate ~12 s esperando mergulho
    sim2.run(0.05)
    sx, sy = sim2.var("_ship_x"), sim2.var("_ship_y")
    ship_px = sum(1 for yy in range(sy, sy + 8)
                  for xx in range(sx, sx + 12)
                  if sim2.pixel(xx, yy) == 0)
    if sim2.var("_divers_count") > 0 and sim2.var("_lives") == 3 \
            and ship_px > 30:
        red = sim2.colors()[3]
        if red > best[0]:
            best = (red, bytes(sim2.m.memory[0x8000:0x8000 + 6144]))
    if sim2.var("_dives_count") > 0 and sim2.var("_enemy_shots_fired") > 0 \
            and best[1] is not None:
        break
check("inimigo se desprende e mergulha", sim2.var("_dives_count") > 0,
      "mergulhos=%d mergulhando=%d" % (sim2.var("_dives_count"),
      sim2.var("_divers_count")))
check("mergulhador atira durante a descida",
      sim2.var("_enemy_shots_fired") > 0,
      "tiros inimigos=%d" % sim2.var("_enemy_shots_fired"))
if best[1] is None:
    best = (0, bytes(sim2.m.memory[0x8000:0x8000 + 6144]))


class Snap:
    def pixel(self, x, y):
        b = best[1][y * 32 + (x >> 2)]
        return (b >> (6 - (x & 3) * 2)) & 3


save_images(Snap(), PPM)
print("preview.png atualizado")

# ---------- cenario 3: tiro derruba mergulhador
sim3 = start_keyboard()
sim3.run(3.5)                           # passa o PREPARE-SE


def hold_diver(s):
    s.poke_byte("_en_state", 12, 2)     # EN_DIVE
    s.poke_byte("_en_kami", 12, 0)
    s.poke_byte("_en_x", 12, s.var("_ship_x"))
    s.poke_byte("_en_y", 12, 90)


sim3.pressed[5] = 0x02                  # M atirando sem parar
sim3.run(1.5, sample=hold_diver)
sim3.pressed[5] = 0
check("tiro derruba o mergulhador e pontua dobrado",
      sim3.var("_kills") >= 1 and sim3.varu("_score") >= 60,
      "abates=%d pontos=%d" % (sim3.var("_kills"),
      sim3.varu("_score")))

# ---------- cenario 4: kamikaze bate na cupula central
sim4 = start_keyboard()
sim4.run(3.5)


def hold_kami(s):
    s.poke_byte("_ship_x", 0, 2)        # nave longe da cupula central
    s.poke_byte("_en_state", 1, 2)      # EN_DIVE
    s.poke_byte("_en_kami", 1, 1)
    s.poke_byte("_en_x", 1, 58)         # centro da cupula do meio
    s.poke_byte("_en_y", 1, 158)


sim4.run(0.3, sample=hold_kami)
sim4.run(1.0)
check("kamikaze bate na cupula e tira integridade da base",
      sim4.var("_base_hp_total") < 20 and sim4.byte("_dome_hp", 1) < 5,
      "base=%d cupula central=%d" % (sim4.var("_base_hp_total"),
      sim4.byte("_dome_hp", 1)))

# ---------- cenario 5: onda limpa -> bonus e onda 2
sim5 = start_keyboard()


def kill_all(s):
    for i in range(28):
        s.poke_byte("_en_state", i, 0)


sim5.run(3.0, sample=kill_all)
sim5.run(5.0)
check("onda limpa paga bonus e comeca a onda 2",
      sim5.var("_wave") == 2 and sim5.var("_enemies_alive") == 28
      and sim5.var("_formation") == 1
      and sim5.varu("_score") >= 1000,
      "onda=%d inimigos=%d pontos=%d" % (sim5.var("_wave"),
      sim5.var("_enemies_alive"), sim5.varu("_score")))

# ---------- cenario 6: tiro inimigo mata a nave
sim6 = start_keyboard()
sim6.run(3.5)


def hold_bullet(s):
    s.poke_byte("_eb_on", 0, 1)
    s.poke_byte("_eb_x", 0, s.var("_ship_x") + 5)
    s.poke_byte("_eb_y", 0, s.var("_ship_y"))


sim6.run(0.2, sample=hold_bullet)
sim6.run(2.5)
check("tiro inimigo mata a nave e ela renasce com uma vida a menos",
      sim6.var("_lives") == 2,
      "vidas=%d" % sim6.var("_lives"))

# ---------- cenario 7: cupulas zeradas -> base destruida
sim7 = start_keyboard()


def zero_domes(s):
    for d in range(4):
        s.poke_byte("_dome_hp", d, 0)


sim7.run(4.5, sample=zero_domes)
check("sem cupulas a base cai mesmo com vidas sobrando",
      sim7.var("_base_destroyed") == 1 and sim7.var("_lives") == 3,
      "base_destruida=%d vidas=%d" % (sim7.var("_base_destroyed"),
      sim7.var("_lives")))

# ---------- cenario 8: fogo do joystick comeca (modo joystick)
sim8 = Sim()
sim8.run(3)
sim8.press(1, 0x20)                     # fogo / tecla 9
sim8.run(0.5)
for _ in range(10):                     # nao amostrar no meio do recount
    if sim8.var("_enemies_alive") == 28:
        break
    sim8.run(0.1)
check("fogo comeca no modo joystick",
      sim8.var("_control_joystick_mode") == 1
      and sim8.var("_lives") == 3
      and sim8.var("_enemies_alive") == 28)
x0 = sim8.var("_ship_x")
sim8.hold(1, 0x10, 0.6)                 # joystick direita
check("joystick direita move a nave", sim8.var("_ship_x") >= x0 + 8,
      "ship_x %d -> %d" % (x0, sim8.var("_ship_x")))
y0 = sim8.var("_ship_y")
sim8.hold(1, 0x04, 0.4)                 # joystick baixo (bit Q)
check("joystick baixo desce no modo joystick",
      sim8.var("_ship_y") >= y0 + 4,
      "ship_y %d -> %d" % (y0, sim8.var("_ship_y")))
shots0 = sim8.var("_shots_fired")
sim8.hold(1, 0x20, 0.6)                 # fogo atira
check("fogo do joystick atira", sim8.var("_shots_fired") > shots0,
      "tiros %d -> %d" % (shots0, sim8.var("_shots_fired")))
check("nao travou (halted=False)", not sim8.m.halted)

# ---------- cenario 9: onda 5 = nave-mae + 14 escoltas, derrubar
sim9 = start_keyboard()
def to_boss(s):
    s.poke_byte("_wave", 0, 4)
    for i in range(28):
        s.poke_byte("_en_state", i, 0)
sim9.run(3.0, sample=to_boss)
sim9.run(5.0)
check("onda 5 traz nave-mae com 14 escoltas",
      sim9.var("_wave") == 5 and sim9.var("_boss_on") == 1
      and sim9.var("_enemies_alive") == 14
      and sim9.var("_boss_hp") == 34,
      "onda=%d boss=%d hp=%d escoltas=%d" % (sim9.var("_wave"),
      sim9.var("_boss_on"), sim9.var("_boss_hp"),
      sim9.var("_enemies_alive")))
def hold_boss(s):
    for i in range(28):                 # escoltas fora do caminho
        s.poke_byte("_en_state", i, 0)
    s.poke_byte("_boss_x", 0, 42)
    s.poke_byte("_ship_x", 0, 58)
sim9.poke_byte("_boss_hp", 0, 1)   # uma vez so: sample nao repoe
score0 = sim9.varu("_score")
sim9.pressed[5] = 0x02
sim9.run(2.0, sample=hold_boss)
sim9.pressed[5] = 0
check("tiro derruba a nave-mae e paga 1000",
      sim9.var("_boss_on") == 0 and sim9.varu("_score") >= score0 + 1000,
      "boss=%d pontos %d -> %d" % (sim9.var("_boss_on"), score0,
      sim9.varu("_score")))

# ---------- cenario 10: power-up de escudo absorve um tiro
simA = start_keyboard()
simA.run(3.5)
def drop_shield(s):
    s.poke_byte("_pu_on", 0, 1)
    s.poke_byte("_pu_type", 0, 1)
    s.poke_byte("_pu_x", 0, s.var("_ship_x") + 2)
    s.poke_byte("_pu_y", 0, s.var("_ship_y"))
simA.run(0.3, sample=drop_shield)
check("power-up E liga o escudo", simA.var("_shield_timer") > 0,
      str(simA.var("_shield_timer")))
simA.run(0.3, sample=hold_bullet)
simA.run(0.5)
check("escudo absorve o tiro sem perder vida",
      simA.var("_lives") == 3 and simA.var("_shield_timer") == 0,
      "vidas=%d escudo=%d" % (simA.var("_lives"),
      simA.var("_shield_timer")))

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
