#!/usr/bin/env python3
"""Smoke test do SUPER COBRA MC-1000 em emulador Z80 generico.

Carrega o binario gaming em 0x0100, entra em 0x0200, simula AY
(impondo direcao do reg7, comecando errada) e porta 0x80, IRQ
368 Hz, confere VRAM CG6 e variaveis pelo .map.
Matriz: Y1(0xFD) A=01 I/joy-cima=02 Q/joy-baixo=04 Y/joy-esq=08
1/joy-dir=10 9/fogo=20; Y0(0xFE) P=04; Y5(0xDF) M=02;
Y7(0x7F) O=02; Y4(0xEF) espaco=08.
Requer: pip install z80 pillow
"""
import re, sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "super-cobra"
symbols = {}
for line in open(BIN + ".map"):
    mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
    if mm:
        symbols[mm.group(1)] = int(mm.group(2), 16)
need = ("_ship_x","_ship_y","_score","_lives","_fuel","_lap",
        "_scroll_col","_shots_fired","_bombs_dropped","_kills",
        "_deaths","_base_hits","_treasure_hits","_game_state",
        "_control_joystick_mode","_ticks")
for n in need:
    if n not in symbols:
        print("SMOKE: FALHOU sem simbolo", n); sys.exit(1)

class Sim:
    def __init__(self):
        self.m = z80.Z80Machine()
        self.m.set_memory_block(0x0100, open(BIN,"rb").read())
        self.m.set_memory_block(0x0038, bytes([0xC3,0x3B,0x00,0xED,0x4D]))
        self.m.pc = 0x0200; self.m.sp = 0x3FFF
        self.ay_reg = 0; self.ay_regs = [0]*16
        self.ay_regs[7] = 0xFF
        self.keylatch = 0xFF; self.video_mode = None
        self.pressed = {i:0 for i in range(8)}
        self.reg7_writes = 0; self.latches = set(); self.viol = 0
        self.m.set_output_callback(self.on_out)
        self.m.set_input_callback(self.on_in)
    def on_out(self, port, value):
        port &= 0xFF
        if port == 0x80: self.video_mode = value
        elif port == 0x20: self.ay_reg = value & 0x0F
        elif port == 0x60:
            reg = self.ay_reg
            if reg == 7: self.reg7_writes += 1
            if reg == 14:
                if self.ay_regs[7] & 0x40:
                    self.keylatch = value; self.latches.add(value)
                else: self.viol += 1
            self.ay_regs[reg] = value
    def on_in(self, port):
        port &= 0xFF
        if port == 0x40:
            if self.ay_reg == 15:
                if self.ay_regs[7] & 0x80:
                    self.viol += 1; return self.ay_regs[15]
                data = 0xFF
                for line, mask in self.pressed.items():
                    if not (self.keylatch >> line) & 1:
                        data &= ~mask
                return data & 0xFF
            return self.ay_regs[self.ay_reg]
        return 0xFF
    def run(self, sec, sample=None):
        for i in range(int(sec*368)):
            self.m.ticks_to_stop = 3579545//368
            self.m.run(); self.m.on_handle_active_int()
            if sample is not None and i % 6 == 0: sample(self)
    def press(self, line, mask, sec=0.25):
        self.pressed[line] = mask; self.run(sec)
        self.pressed[line] = 0; self.run(0.3)
    def hold(self, line, mask, sec):
        self.pressed[line] = mask; self.run(sec); self.pressed[line] = 0
    def var(self, name):
        a = symbols[name]
        v = self.m.memory[a] | (self.m.memory[a+1] << 8)
        return v - 0x10000 if v & 0x8000 else v
    def varu(self, name):
        a = symbols[name]
        return self.m.memory[a] | (self.m.memory[a+1] << 8)
    def poke(self, name, value):
        a = symbols[name]
        self.m.memory[a] = value & 0xFF
        self.m.memory[a+1] = (value >> 8) & 0xFF
    def colors(self):
        c = [0,0,0,0]
        for i in range(0x8000, 0x8000+6144):
            b = self.m.memory[i]
            for s in (6,4,2,0): c[(b>>s)&3] += 1
        return c
    def pixel(self, x, y):
        b = self.m.memory[0x8000+y*32+(x>>2)]
        return (b >> (6-(x&3)*2)) & 3

def save_png(sim, png):
    from PIL import Image
    pal = [(0,200,0),(240,220,0),(0,60,220),(220,30,30)]
    img = Image.new("RGB",(128,192))
    img.putdata([pal[sim.pixel(x,y)] for y in range(192) for x in range(128)])
    img.resize((512,768), Image.NEAREST).save(png)

checks = []
def check(name, ok, detail=""):
    checks.append(bool(ok))
    print(("OK  " if ok else "FALHA"), name, detail)

def start_kb():
    s = Sim(); s.run(2); s.press(5,0x02); s.run(0.5); return s

# 1 titulo
sim = Sim(); sim.run(2)
check("video CG6 porta 0x80=0x98", sim.video_mode == 0x98, hex(sim.video_mode or 0))
check("reg7 IOA saida/IOB entrada", (sim.ay_regs[7]&0xC0)==0x40, hex(sim.ay_regs[7]))
check("sem violacao AY", sim.viol == 0, str(sim.viol))
check("linhas Y0/Y1/Y4/Y5/Y7", {0xFE,0xFD,0xEF,0xDF,0x7F} <= sim.latches,
      str(sorted(hex(x) for x in sim.latches)))
mem = sim.m.memory
check("modo de jogo inicializado",
      mem[0x104]==1 and mem[0x120]==0xC9 and mem[0x125]==0xFF
      and mem[0x130]==0xC9 and mem[0x164]==0x80)
check("vetor IM1 proprio", mem[0x38]==0xC3 and
      (mem[0x39]|(mem[0x3A]<<8)) != 0x003B)
check("titulo desenhado (ceu+terreno)", sim.colors()[2]>6000 and sim.colors()[0]>1500,
      str(sim.colors()))
save_png(sim, "preview-title.png"); print("preview-title.png")

# 2 comeca teclado, voa, rola, combustivel drena
sim.press(5,0x02); sim.run(0.5)
check("M comeca teclado: 3 vidas fuel 100 volta 1",
      sim.var("_control_joystick_mode")==0 and sim.var("_lives")==3
      and sim.var("_fuel")>=97 and sim.var("_lap")==1
      and sim.var("_game_state")==1,
      "fuel=%d" % sim.var("_fuel"))
sc0 = sim.var("_scroll_col"); fu0 = sim.var("_fuel")
y0 = sim.var("_ship_y")
sim.hold(1,0x04,0.7)   # Q sobe (teclado)
check("Q sobe", sim.var("_ship_y") <= y0-8,
      "y %d->%d" % (y0, sim.var("_ship_y")))
sim.hold(1,0x01,0.7)   # A desce
check("A desce", sim.var("_ship_y") >= y0-14,
      "y=%d" % sim.var("_ship_y"))
sim.run(2.5)
check("rolagem avanca", sim.var("_scroll_col") >= sc0+8,
      "col %d->%d" % (sc0, sim.var("_scroll_col")))
check("combustivel drena", sim.var("_fuel") < fu0,
      "fuel %d->%d" % (fu0, sim.var("_fuel")))
check("placar espelhado MC_SCOREA", sim.m.memory[0x123] == (sim.varu("_score")//10) % 256)

# 3 fogo = tiro + bomba
for _ in range(4):
    if sim.var("_shots_fired")>=1: break
    sim.press(5,0x02,0.2); sim.run(0.4)
check("fogo dispara tiro e bomba",
      sim.var("_shots_fired")>=1 and sim.var("_bombs_dropped")>=1,
      "tiros=%d bombas=%d" % (sim.var("_shots_fired"), sim.var("_bombs_dropped")))
for _ in range(60):
    sim.run(0.05)
    yel = sum(1 for yy in range(55,85) for xx in range(8,40)
              if sim.pixel(xx,yy)==1)
    if yel > 25: break
save_png(sim, "preview.png"); print("preview.png")

# 4 tanque: poke perto do tanque da col 18, bomba/tiro destroi e reabastece
s2 = start_kb()
def keep(s):
    s.poke("_scroll_col", 8); s.poke("_ship_x", 16)
    s.poke("_ship_y", 128)
s2.poke("_fuel", 50)
s2.run(0.3, sample=keep)
s2.pressed[5] = 0x02; s2.run(0.4, sample=keep); s2.pressed[5] = 0
s2.run(1.2, sample=lambda s: (s.poke("_scroll_col",8), s.poke("_ship_y",128)))
check("destroi tanque: pontos e reabastece",
      s2.varu("_score")>=150 and s2.var("_fuel")>55 and s2.var("_kills")>=1,
      "pts=%d fuel=%d kills=%d" % (s2.varu("_score"), s2.var("_fuel"), s2.var("_kills")))

# 5 morte no terreno e renascimento
s3 = start_kb()
s3.run(6.0, sample=lambda s: s.poke("_ship_y", 178))
s3.run(1.0)
check("bate no terreno: perde vida e renasce",
      s3.var("_deaths")>=1 and s3.var("_lives")==2 and s3.var("_game_state")==1,
      "mortes=%d vidas=%d" % (s3.var("_deaths"), s3.var("_lives")))

# 5b tesouro coletado voando baixo sobre o bau
s6 = start_kb()
s6.run(1.5, sample=lambda s: (s.poke("_scroll_col",224),
                              s.poke("_ship_x",40),
                              s.poke("_ship_y",162),
                              s.poke("_fuel",90)))
check("coleta o tesouro: 1000 pontos",
      s6.var("_treasure_hits")>=1 and s6.varu("_score")>=1000,
      "tesouros=%d pts=%d" % (s6.var("_treasure_hits"), s6.varu("_score")))

# 6 fim do trecho: volta 2
s4 = start_kb()
s4.run(0.3, sample=lambda s: (s.poke("_scroll_col", 215), s.poke("_ship_y", 60)))
s4.run(2.0, sample=lambda s: s.poke("_ship_y", 60))
check("fim do trecho vira volta 2", s4.var("_lap")>=2,
      "volta=%d col=%d" % (s4.var("_lap"), s4.var("_scroll_col")))

# 7 joystick comeca e controla
s5 = Sim(); s5.run(2); s5.press(1,0x20); s5.run(0.5)
check("fogo comeca modo joystick",
      s5.var("_control_joystick_mode")==1 and s5.var("_lives")==3)
y0 = s5.var("_ship_y")
s5.hold(1,0x02,0.7)  # cima
check("joystick cima sobe", s5.var("_ship_y") <= y0-8,
      "y %d->%d" % (y0, s5.var("_ship_y")))
s5.hold(1,0x04,0.7)  # baixo (bit Q)
check("joystick baixo desce", s5.var("_ship_y") >= y0-14,
      "y=%d" % s5.var("_ship_y"))
s5.press(1,0x20,0.4); s5.run(0.3)
check("joystick fogo atira", s5.var("_shots_fired")>=1)
check("sem violacao AY no jogo", s5.viol==0 and sim.viol==0)
check("reg7 reescrito", sim.reg7_writes>100, str(sim.reg7_writes))
check("nao travou", not s5.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
