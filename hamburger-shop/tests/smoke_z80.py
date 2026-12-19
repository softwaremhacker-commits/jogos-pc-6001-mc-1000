#!/usr/bin/env python3
"""Smoke test do binario do HAMBURGER SHOP num emulador Z80 generico.

Nao usa a BIOS do MC-1000: carrega o binario em 0x0100, entra em
0x0200 (modo gaming/TLOAD do z88dk), simula as portas do
AY-3-8910 e a porta 0x80, dispara o interrupt de 368 Hz e confere
a VRAM (0x8000, CG6 128x192). Variaveis do jogo sao lidas da
memoria pelos enderecos do .map do build (-m), inclusive o pedido
de cada cliente (order_ing), para montar o hamburguer na ordem.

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
  1. titulo -> M comeca (teclado): dia 1, 3 vidas, cota 5,
     cliente 1 esperando com pedido BUN..TOP; P/O trocam de
     estacao, Q/A trocam de cliente.
  2. ingrediente errado e recusado e custa paciencia; montar o
     pedido na ordem serve o cliente e pontua; BIN esvazia a
     bandeja; completar a cota avanca para o dia 2 mais corrido.
  3. paciencia zerada: cliente sai zangado e perde vida.
  4. fogo do joystick comeca (modo joystick): lados trocam de
     estacao, cima/baixo de cliente, fogo poe o ingrediente.
"""
import re
import sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "hamburger-shop"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/hamburger-shop-screen.ppm"

symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_score", "_day", "_lives", "_served_day", "_quota",
             "_station", "_selected", "_stack_len", "_stack_ing",
             "_cust_state", "_cust_len", "_order_ing", "_patience",
             "_patience_max", "_added_count", "_wrong_count",
             "_served_total", "_angry_total", "_chef_x",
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


def arr(sim, name, idx):
    addr = symbols[name] + idx * 2
    value = sim.m.memory[addr] | (sim.m.memory[addr + 1] << 8)
    return value - 0x10000 if value & 0x8000 else value


def poke_arr(sim, name, idx, value):
    addr = symbols[name] + idx * 2
    sim.m.memory[addr] = value & 0xFF
    sim.m.memory[addr + 1] = (value >> 8) & 0xFF


def start_keyboard():
    sim = Sim()
    sim.run(2)
    sim.press(5, 0x02)                  # M comeca (teclado)
    sim.run(2.5)                        # desenho inicial do cenario
    return sim


def wait_customer(sim):
    for _ in range(40):
        if arr(sim, "_cust_state", sim.var("_selected")) != 0:
            return True
        # escolhe um cliente esperando, se houver
        for slot in range(3):
            if arr(sim, "_cust_state", slot) != 0:
                sim.poke("_selected", slot)
                sim.run(0.2)
                return True
        sim.run(0.5)
    return False


def build_order(sim, fire_line=5, fire_mask=0x02):
    """Monta o pedido do cliente escolhido, na ordem, via estacoes."""
    for _ in range(10):
        if sim.var("_stack_len") == 0 and sim.var("_served_total") > 0:
            pass
        if not wait_customer(sim):
            return False
        sel = sim.var("_selected")
        pos = sim.var("_stack_len")
        if pos >= arr(sim, "_cust_len", sel):
            return True
        need = arr(sim, "_order_ing", sel * 7 + pos)
        sim.poke("_station", need)
        sim.run(0.1)
        before = sim.var("_served_total")
        sim.press(fire_line, fire_mask, 0.4)
        if sim.var("_served_total") > before:
            return True
    return False


# ---------- cenario 1: titulo, M comeca, estacoes e clientes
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
check("tela de titulo desenhada (azul + amarelo + vermelho)",
      sim.colors()[2] > 8000 and sim.colors()[1] > 500
      and sim.colors()[3] > 200, str(sim.colors()))
save_images(sim, "/tmp/hamburger-shop-title.ppm", "preview-title.png")
print("preview-title.png atualizado")

sim.press(5, 0x02)                      # M comeca (teclado)
sim.run(2.5)                            # desenho inicial do cenario
check("M comeca no modo teclado: dia 1, 3 vidas, cota 5",
      sim.var("_control_joystick_mode") == 0
      and sim.var("_day") == 1 and sim.var("_lives") == 3
      and sim.var("_quota") == 5 and sim.varu("_score") == 0,
      "dia=%d vidas=%d cota=%d" % (sim.var("_day"),
      sim.var("_lives"), sim.var("_quota")))
check("cliente 1 esperando, pedido de 4 com BUN..TOP e carne",
      arr(sim, "_cust_state", 0) == 1
      and arr(sim, "_cust_len", 0) == 4
      and arr(sim, "_order_ing", 0) == 0
      and arr(sim, "_order_ing", 3) == 5
      and 1 in (arr(sim, "_order_ing", 1), arr(sim, "_order_ing", 2)),
      "pedido=%s" % [arr(sim, "_order_ing", i) for i in range(4)])
check("paciencia do dia 1 andando (max 960 quadros)",
      sim.var("_patience_max") == 960
      and 650 < arr(sim, "_patience", 0) <= 960,
      "paciencia=%d" % arr(sim, "_patience", 0))
check("lanchonete CG6 desenhada (4 cores presentes)",
      all(c > 300 for c in sim.colors()), str(sim.colors()))
st0 = sim.var("_station")
sim.press(0, 0x04, 0.4)                # P: estacao seguinte
check("P troca para a estacao seguinte",
      sim.var("_station") == st0 + 1,
      "estacao %d -> %d" % (st0, sim.var("_station")))
sim.press(7, 0x02, 0.4)                # O: estacao anterior
check("O volta a estacao", sim.var("_station") == st0,
      "estacao=%d" % sim.var("_station"))
sel0 = sim.var("_selected")
sim.press(1, 0x01, 0.4)                # A: cliente seguinte
check("A troca de cliente (baixo)",
      sim.var("_selected") == (sel0 + 1) % 3,
      "cliente %d -> %d" % (sel0, sim.var("_selected")))
sim.press(1, 0x04, 0.4)                # Q: cliente anterior
check("Q volta o cliente sem cancelar (cima)",
      sim.var("_selected") == sel0,
      "cliente=%d" % sim.var("_selected"))
check("sem violacao de direcao do AY no jogo",
      sim.direction_violations == 0, str(sim.direction_violations))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 50,
      str(sim.reg7_writes))

# previa de jogo: dois clientes, bandeja com 2 camadas
sim.run(5)
wait_customer(sim)
sel = sim.var("_selected")
for pos in range(2):
    sim.poke("_station", arr(sim, "_order_ing", sel * 7 + pos))
    sim.run(0.1)
    sim.press(5, 0x02, 0.4)
sim.press(0, 0x04, 0.4)                # P: destaque acompanha
sim.run(0.8)
save_images(sim, PPM)
print("preview.png atualizado")

# ---------- cenario 2: erro, montar na ordem, BIN, dia seguinte
sim2 = start_keyboard()
wait_customer(sim2)
sel = sim2.var("_selected")
need = arr(sim2, "_order_ing", sel * 7)
sim2.poke("_station", (need + 1) % 6)
pat0 = arr(sim2, "_patience", sel)
sim2.press(5, 0x02, 0.4)               # ingrediente errado
check("ingrediente errado recusado e custa paciencia",
      sim2.var("_wrong_count") == 1 and sim2.var("_stack_len") == 0
      and arr(sim2, "_patience", sel) < pat0 - 60,
      "errados=%d pilha=%d paciencia %d -> %d"
      % (sim2.var("_wrong_count"), sim2.var("_stack_len"), pat0,
         arr(sim2, "_patience", sel)))
ok_build = build_order(sim2)
check("montar na ordem do pedido serve o cliente e pontua",
      ok_build and sim2.var("_served_total") == 1
      and sim2.var("_served_day") == 1
      and sim2.var("_stack_len") == 0 and sim2.varu("_score") > 100,
      "servidos=%d pontos=%d" % (sim2.var("_served_total"),
      sim2.varu("_score")))
check("placar espelhado no modo de jogo (MC_SCOREA)",
      sim2.m.memory[0x0123] == min(255, sim2.varu("_score") // 100),
      "MC_SCOREA=%d pontos=%d" % (sim2.m.memory[0x0123],
      sim2.varu("_score")))
# BIN esvazia a bandeja
wait_customer(sim2)
sel = sim2.var("_selected")
sim2.poke("_station", arr(sim2, "_order_ing", sel * 7))
sim2.press(5, 0x02, 0.4)
stack_before = sim2.var("_stack_len")
sim2.poke("_station", 6)                # BIN
sim2.press(5, 0x02, 0.4)
check("estacao BIN joga o hamburguer fora",
      stack_before == 1 and sim2.var("_stack_len") == 0,
      "pilha %d -> %d" % (stack_before, sim2.var("_stack_len")))
# completar a cota avanca o dia
sim2.poke("_served_day", sim2.var("_quota") - 1)
ok_build = build_order(sim2)
sim2.run(4)                             # banner do dia + novo dia
check("completar a cota avanca para o dia 2, mais corrido",
      ok_build and sim2.var("_day") == 2
      and sim2.var("_quota") == 6
      and sim2.var("_patience_max") == 870
      and sim2.var("_served_day") == 0,
      "dia=%d cota=%d paciencia_max=%d"
      % (sim2.var("_day"), sim2.var("_quota"),
         sim2.var("_patience_max")))

# ---------- cenario 3: paciencia zerada perde vida
sim3 = start_keyboard()
wait_customer(sim3)
sel = sim3.var("_selected")
poke_arr(sim3, "_patience", sel, 5)
sim3.run(1.5)
check("paciencia zerada: cliente sai zangado e perde vida",
      sim3.var("_angry_total") == 1 and sim3.var("_lives") == 2,
      "zangados=%d vidas=%d" % (sim3.var("_angry_total"),
      sim3.var("_lives")))

# ---------- cenario 4: fogo do joystick comeca (modo joystick)
sim4 = Sim()
sim4.run(2)
sim4.press(1, 0x20)                     # fogo / tecla 9
sim4.run(2.5)
check("fogo comeca no modo joystick",
      sim4.var("_control_joystick_mode") == 1
      and sim4.var("_day") == 1 and sim4.var("_lives") == 3)
st0 = sim4.var("_station")
sim4.press(1, 0x10, 0.4)               # joystick direita
check("joystick direita troca de estacao",
      sim4.var("_station") == st0 + 1,
      "estacao %d -> %d" % (st0, sim4.var("_station")))
sim4.press(1, 0x08, 0.4)               # joystick esquerda
check("joystick esquerda volta a estacao",
      sim4.var("_station") == st0, "estacao=%d" % sim4.var("_station"))
sel0 = sim4.var("_selected")
sim4.press(1, 0x04, 0.4)               # joystick baixo (bit Q)
check("joystick baixo troca de cliente",
      sim4.var("_selected") == (sel0 + 1) % 3,
      "cliente %d -> %d" % (sel0, sim4.var("_selected")))
sim4.press(1, 0x02, 0.4)               # joystick cima
check("joystick cima volta o cliente",
      sim4.var("_selected") == sel0,
      "cliente=%d" % sim4.var("_selected"))
wait_customer(sim4)
sel = sim4.var("_selected")
sim4.poke("_station", arr(sim4, "_order_ing", sel * 7))
added0 = sim4.var("_added_count")
sim4.press(1, 0x20, 0.4)               # fogo poe o ingrediente
check("fogo do joystick poe o ingrediente certo",
      sim4.var("_added_count") == added0 + 1
      and sim4.var("_stack_len") == 1,
      "postos=%d pilha=%d" % (sim4.var("_added_count"),
      sim4.var("_stack_len")))
check("nao travou (halted=False)", not sim4.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
