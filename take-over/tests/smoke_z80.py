#!/usr/bin/env python3
"""Smoke test do TAKE OVER num emulador Z80 generico (sem BIOS).
Carrega o binario gaming em 0x0100, entra em 0x0200, simula AY
(reg7 comecando errado de proposito) e porta 0x80, IRQ 368 Hz,
confere VRAM CG6. Variaveis lidas pelo .map.
Matriz: Y1: A=01 I/cima=02 Q/baixo=04 Y/esq=08 1/dir=10 9/fogo=20
Y0: P=04  Y5: M=02  Y7: O=02  Y4: espaco=08
"""
import re, sys
import z80

BIN = sys.argv[1] if len(sys.argv) > 1 else "take-over"
PPM = sys.argv[2] if len(sys.argv) > 2 else "/tmp/takeover-screen.ppm"
symbols = {}
try:
    for line in open(BIN + ".map"):
        mm = re.match(r"(_\w+)\s+=\s+\$([0-9A-Fa-f]+)", line)
        if mm:
            symbols[mm.group(1)] = int(mm.group(2), 16)
except OSError:
    pass
for name in ("_hero_x","_hero_y","_room_no","_level_no","_score",
             "_lives","_energy","_keys_found","_has_diamond",
             "_kills_count","_deaths_count","_shots_fired",
             "_gems_found","_wins_count","_guard_x","_guard_y",
             "_guard_on","_bullet_on","_invuln",
             "_control_joystick_mode","_ticks"):
    if name not in symbols:
        print("SMOKE TEST: FALHOU (sem simbolo", name, ")")
        sys.exit(1)

class Sim:
    def __init__(self):
        self.m = z80.Z80Machine()
        self.m.set_memory_block(0x0100, open(BIN,"rb").read())
        self.m.set_memory_block(0x0038, bytes([0xC3,0x3B,0x00,0xED,0x4D]))
        self.m.pc = 0x0200
        self.m.sp = 0x7FFF
        self.ay_reg = 0
        self.ay_regs = [0]*16
        self.ay_regs[7] = 0xFF
        self.keylatch = 0xFF
        self.video_mode = None
        self.pressed = {line:0 for line in range(8)}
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
        steps = int(sec*368)
        for i in range(steps):
            self.m.ticks_to_stop = 3579545//368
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
    def var(self, name, idx=0):
        addr = symbols[name] + idx*2
        v = self.m.memory[addr] | (self.m.memory[addr+1] << 8)
        return v - 0x10000 if v & 0x8000 else v
    def varu(self, name):
        addr = symbols[name]
        return self.m.memory[addr] | (self.m.memory[addr+1] << 8)
    def poke(self, name, value, idx=0):
        addr = symbols[name] + idx*2
        self.m.memory[addr] = value & 0xFF
        self.m.memory[addr+1] = (value >> 8) & 0xFF
    def colors(self):
        counts = [0,0,0,0]
        for i in range(0x8000, 0x8000+6144):
            b = self.m.memory[i]
            for shift in (6,4,2,0):
                counts[(b >> shift) & 3] += 1
        return counts
    def pixel(self, x, y):
        b = self.m.memory[0x8000 + y*32 + (x >> 2)]
        return (b >> (6 - (x & 3)*2)) & 3

def save_images(sim, ppm_path, png="preview.png"):
    palette = [(0,200,0),(240,220,0),(0,60,220),(220,30,30)]
    with open(ppm_path,"wb") as f:
        f.write(b"P6\n128 192\n255\n")
        for y in range(192):
            for x in range(128):
                f.write(bytes(palette[sim.pixel(x,y)]))
    try:
        from PIL import Image
    except ImportError:
        return False
    img = Image.new("RGB",(128,192))
    img.putdata([palette[sim.pixel(x,y)] for y in range(192) for x in range(128)])
    img = img.resize((512,768), Image.NEAREST)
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
    sim = Sim(); sim.run(2)
    sim.press(5, 0x02)
    sim.run(0.5)
    return sim

# 1 titulo + teclado
sim = Sim(); sim.run(2)
check("video CG6 (porta 0x80=0x98)", sim.video_mode == 0x98, hex(sim.video_mode or 0))
check("reg7 no titulo (IOA saida, IOB entrada)", (sim.ay_regs[7] & 0xC0) == 0x40, hex(sim.ay_regs[7]))
check("sem violacao de direcao do AY", sim.direction_violations == 0, str(sim.direction_violations))
check("linhas varridas Y0/Y1/Y4/Y5/Y7", {0xFE,0xFD,0xEF,0xDF,0x7F} <= sim.latches_seen,
      str(sorted(hex(x) for x in sim.latches_seen)))
mem = sim.m.memory
check("modo de jogo: variaveis 0x0100 inicializadas",
      mem[0x103]==0xFF and mem[0x104]==0x01 and mem[0x106]==0x00 and mem[0x11B]==0xFF
      and mem[0x120]==0xC9 and mem[0x125]==0xFF and mem[0x130]==0xC9
      and mem[0x163]==0x00 and mem[0x164]==0x80 and mem[0x165]==0x00 and mem[0x166]==0x82)
check("vetor IM1 aponta para a IRQ propria",
      mem[0x38]==0xC3 and (mem[0x39]|(mem[0x3A]<<8)) != 0x003B, hex(mem[0x39]|(mem[0x3A]<<8)))
check("titulo desenhado (azul+vermelho+amarelo)",
      sim.colors()[2]>8000 and sim.colors()[3]>800 and sim.colors()[1]>800, str(sim.colors()))
save_images(sim, "/tmp/takeover-title.ppm", "preview-title.png")
print("preview-title.png atualizado")
sim.press(5, 0x02); sim.run(0.5)
check("M comeca teclado: sala1, 3 vidas, energia 100, 0 chaves",
      sim.var("_control_joystick_mode")==0 and sim.var("_room_no")==0
      and sim.var("_lives")==3 and sim.var("_energy")==100
      and sim.var("_keys_found")==0 and sim.varu("_score")==0,
      "sala=%d vidas=%d energia=%d" % (sim.var("_room_no"), sim.var("_lives"), sim.var("_energy")))
check("sala CG6 desenhada (4 cores)", all(c>200 for c in sim.colors()), str(sim.colors()))
x0 = sim.var("_hero_x")
sim.hold(0, 0x04, 0.5)   # P
check("P move para a direita", sim.var("_hero_x") >= x0+10, "%d->%d" % (x0, sim.var("_hero_x")))
poke_hold(sim, {"_hero_x":24, "_hero_y":92, "_invuln":999}, 0.2)
y0 = sim.var("_hero_y")
sim.hold(1, 0x04, 0.5)   # Q sobe (teclado)
check("Q sobe no modo teclado", sim.var("_hero_y") <= y0-10, "%d->%d" % (y0, sim.var("_hero_y")))
sim.hold(1, 0x01, 0.5)   # A desce
check("A desce", sim.var("_hero_y") >= y0-4, "y=%d" % sim.var("_hero_y"))
poke_hold(sim, {"_hero_x":60, "_hero_y":92, "_invuln":999}, 0.2)
x1 = sim.var("_hero_x")
sim.hold(7, 0x02, 0.4)   # O
check("O move para a esquerda", sim.var("_hero_x") <= x1-8, "%d->%d" % (x1, sim.var("_hero_x")))
check("reg7 reescrito nas varreduras", sim.reg7_writes > 100, str(sim.reg7_writes))

# previa: cofre com diamante
poke_hold(sim, {"_room_no":7, "_keys_found":3, "_hero_x":24, "_hero_y":92, "_invuln":999}, 0.3)
sim.run(0.4)
best = (0, None)
for _ in range(20):
    sim.run(0.02)
    y_ = sim.colors()[1]
    if y_ > best[0]:
        best = (y_, bytes(sim.m.memory[0x8000:0x8000+6144]))
class Snap:
    def pixel(self, x, y):
        b = best[1][y*32+(x>>2)]
        return (b >> (6-(x&3)*2)) & 3
save_images(Snap(), PPM)
print("preview.png atualizado")

# 2 tiro destroi guarda (2 tiros)
sim2 = start_keyboard()
poke_hold(sim2, {"_hero_x":40, "_hero_y":92, "_invuln":999}, 0.2)
sim2.hold(0, 0x04, 0.1)  # encara direita
def pin_guard(s):
    s.poke("_guard_x", 72); s.poke("_guard_y", 92)
    s.poke("_hero_x", 40); s.poke("_hero_y", 92); s.poke("_invuln", 999)
sim2.pressed[5] = 0x02; sim2.run(0.15, sample=pin_guard); sim2.pressed[5] = 0
sim2.run(0.6, sample=pin_guard)
sim2.pressed[5] = 0x02; sim2.run(0.15, sample=pin_guard); sim2.pressed[5] = 0
sim2.run(0.8, sample=pin_guard)
check("M atira e 2 tiros destroem o guarda (+150)",
      sim2.var("_shots_fired")>=2 and sim2.var("_kills_count")>=1
      and sim2.varu("_score")>=150,
      "tiros=%d mortes_guarda=%d pontos=%d" % (sim2.var("_shots_fired"),
      sim2.var("_kills_count"), sim2.varu("_score")))

# 3 chave estrela
sim3 = start_keyboard()
poke_hold(sim3, {"_room_no":3, "_hero_x":60, "_hero_y":32, "_invuln":999}, 0.3)
sim3.run(1.5)
check("chave estrela recolhida (+250)",
      sim3.var("_keys_found")==1 and sim3.varu("_score")>=250,
      "chaves=%d pontos=%d" % (sim3.var("_keys_found"), sim3.varu("_score")))

# 4 cofre trancado e destrancado
sim4 = start_keyboard()
poke_hold(sim4, {"_room_no":6, "_hero_x":110, "_hero_y":92, "_keys_found":0, "_invuln":999}, 0.3)
sim4.hold(0, 0x04, 0.8)
check("cofre trancado sem 3 chaves (fica na sala 7)",
      sim4.var("_room_no")==6, "sala=%d" % sim4.var("_room_no"))
sim4.poke("_keys_found", 3)
sim4.hold(0, 0x04, 0.8)
check("com 3 chaves entra no cofre (sala 8)",
      sim4.var("_room_no")==7, "sala=%d" % sim4.var("_room_no"))

# 5 diamante + saida = vitoria e nivel 2
sim5 = start_keyboard()
poke_hold(sim5, {"_room_no":7, "_keys_found":3, "_hero_x":60, "_hero_y":84, "_invuln":999}, 0.3)
sim5.run(0.4)
check("Dark Star Diamond recolhido (+1000)",
      sim5.var("_has_diamond")==1 and sim5.varu("_score")>=1000,
      "diamante=%d pontos=%d" % (sim5.var("_has_diamond"), sim5.varu("_score")))
poke_hold(sim5, {"_room_no":0, "_hero_x":12, "_hero_y":154, "_invuln":999}, 0.3)
sim5.run(4)
check("sair com o diamante toma a fortaleza: nivel 2, chaves zeradas",
      sim5.var("_wins_count")==1 and sim5.var("_level_no")==2
      and sim5.var("_room_no")==0 and sim5.var("_keys_found")==0
      and sim5.var("_has_diamond")==0,
      "vitorias=%d nivel=%d pontos=%d" % (sim5.var("_wins_count"),
      sim5.var("_level_no"), sim5.varu("_score")))

# 6 morte por energia e renascimento
sim6 = start_keyboard()
poke_hold(sim6, {"_hero_x":64, "_hero_y":92, "_energy":10, "_invuln":0}, 0.2)
sim6.run(3)
check("energia zerada perde vida e renasce na entrada",
      sim6.var("_lives")==2 and sim6.var("_deaths_count")==1
      and sim6.var("_room_no")==0 and sim6.var("_energy")==100,
      "vidas=%d mortes=%d energia=%d" % (sim6.var("_lives"),
      sim6.var("_deaths_count"), sim6.var("_energy")))

# 7 game over e recomeco
sim7 = start_keyboard()
sim7.poke("_lives", 1)
poke_hold(sim7, {"_hero_x":64, "_hero_y":92, "_energy":10, "_invuln":0}, 0.2)
sim7.run(5)
check("perder a ultima vida encerra", sim7.var("_lives")==0,
      "vidas=%d" % sim7.var("_lives"))
sim7.press(5, 0x02, 1.2); sim7.run(1)
sim7.press(5, 0x02, 1.2); sim7.run(1.5)
check("M apos o fim recomeca com 3 vidas",
      sim7.var("_lives")==3 and sim7.varu("_score")==0,
      "vidas=%d pontos=%d" % (sim7.var("_lives"), sim7.varu("_score")))

# 8 joystick
sim8 = Sim(); sim8.run(2)
sim8.press(1, 0x20); sim8.run(0.5)
check("fogo comeca no modo joystick",
      sim8.var("_control_joystick_mode")==1 and sim8.var("_lives")==3)
x0 = sim8.var("_hero_x")
sim8.hold(1, 0x10, 0.5)
check("joystick direita move", sim8.var("_hero_x") >= x0+10,
      "%d->%d" % (x0, sim8.var("_hero_x")))
poke_hold(sim8, {"_hero_x":24, "_hero_y":92, "_invuln":999}, 0.2)
y0 = sim8.var("_hero_y")
sim8.hold(1, 0x02, 0.5)
check("joystick cima move", sim8.var("_hero_y") <= y0-10,
      "%d->%d" % (y0, sim8.var("_hero_y")))
sim8.hold(1, 0x04, 0.5)
check("joystick baixo (bit Q) move no modo joystick",
      sim8.var("_hero_y") >= y0-4, "y=%d" % sim8.var("_hero_y"))
shots0 = sim8.var("_shots_fired")
sim8.press(1, 0x20, 0.15)
check("fogo do joystick atira", sim8.var("_shots_fired") > shots0,
      "tiros=%d" % sim8.var("_shots_fired"))
check("nao travou (halted=False)", not sim8.m.halted)

ok = all(checks)
print("SMOKE TEST:", "OK" if ok else "FALHOU",
      "(%d/%d verificacoes)" % (sum(checks), len(checks)))
sys.exit(0 if ok else 1)
