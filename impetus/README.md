# IMPETUS MC-1000 (PC-6001 homebrew, 32 KB)

> **EXIGE ROM B + expansão PL48 (48 KB de RAM).** Não roda no
> MC-1000 base de 16 KB nem só com a ROM A: o binário passa de
> 16 KB de propósito, para caber as 8 áreas com terreno próprio,
> a fortaleza de fim de área, 5 tipos aéreos e 6 de solo.
> Conjunto **PC 6001 - PL48 + MC 1000**, pedido de Marcelo
> Coelho Silva em 2026-12-18. Não publicado ainda.

Conversão homebrew do **Impetus** (homebrew de Inufuto para o
NEC PC-6001, 32 KB), recriada do zero em C para o **CCE
MC-1000** (z88dk, alvo `+mc1000`). É uma implementação
**original** das regras publicamente descritas — tiro vertical
de rolagem contínua no molde clássico de duas armas: **tiro
para frente contra alvos aéreos** e **bomba com mira à frente
da nave contra instalações de solo**, sobre paisagens que
rolam. Nenhuma ROM foi baixada e nenhum código, desenho ou som
do original foi copiado: áreas, sprites, sons e regras de
detalhe são originais, feitos para o hardware do MC-1000.

**Crédito: Preparado por Marcelo Coelho Silva.**

Reaproveita o motor provado dos portes anteriores: modo de jogo
do MC-1000, IRQ própria de 368 Hz só contando ticks (preservando
AF e HL), leitura direta da matriz pelo AY-3-8910 (reescrevendo
o registrador de direção a cada varredura), modo de entrada
escolhido por quem começa, desenho incremental com save-under,
temporização compensada por dt, página de variáveis do modo de
jogo reinicializada com placar espelhado e serviços de IRQ da
ROM **não** encadeados.

## Memória (PL48)

RAM de `0x0000` a `0xBFFF`, mas `0x8000`–`0x9FFF` é a janela
comutada da VRAM (bit 0 da porta `0x80` = 0 mostra a VRAM).
Por isso código, dados e BSS ficam **abaixo de `0x8000`**
(conferido no `.map` do build: BSS termina em `0x49A9` na
principal e `0x4B87` na reserva) e a VRAM CG6 segue em
`0x8000`. Tamanhos exatos na seção Arquivos.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 **CSS=0**, bit0=0 (acesso da
  CPU à VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a cena pede cor para separar de relance campo, rio,
  estrada, instalação e perigo. **CSS=0** (verde, amarelo, azul,
  vermelho) foi escolhido deliberadamente: verde é o campo e a
  floresta, azul é o rio e o mar, amarelo são estrada, areia,
  nave e tiros, vermelho é perigo, cânion e instalações.
  O CSS=1 (buff, ciano, magenta, laranja) tiraria o verde do
  campo e o azul do rio.
- **Desenho incremental:** o terreno rola por cópia de linhas
  da VRAM (2 px a cada 3 quadros, ~20 px/s) com a faixa nova
  desenhada no topo em assembly direto na VRAM; nave, mira,
  inimigos aéreos, alvos de solo, tiros, bomba e power-up são
  desenhados com **save-under** (guardam e restauram os bytes
  sob si) — nada de apagar a tela toda a cada quadro. Crateras
  de bomba ficam gravadas no terreno e rolam com ele.

## Regra do projeto: modo de jogo do MC-1000

- A fita principal é compilada com `zcc +mc1000 -subtype=gaming`
  (startup=2): carregamento por **TLOAD**, origem `0x0100`,
  entrada em `0x0200`, página de variáveis de sistema do modo de
  jogo em `0x0100`–`0x01FF`, **reinicializada** na partida
  (música/shape desligados com `0xFF`, ganchos `MC_JOB`/`MC_JOBM`
  como `RET`, `MC_KEY0` sem tecla pendente, placares zerados) e
  placar **espelhado** em `MC_SCOREA`/`MC_SCOREB` (pontos/10).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**. A IRQ de 368 Hz é própria (só conta ticks,
  preservando AF/HL) e entrada, som e desenho são diretos no
  hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva, roda o mesmo
  código e **também exige PL48 + ROM B** (passa de 16 KB igual).

## O jogo

- **8 áreas** com terreno próprio, em ciclo, cada uma mais
  densa e rápida: Vale Verde (rio e estrada), Deserto, Costa
  Azul (mar à direita), Floresta, Cânion (paredes), Planalto,
  Vulcão (rio de lava) e Fortaleza. No fim de cada área surge a
  **fortaleza**: muros, 2 torres, 2 bunkers e o **núcleo**
  (só a bomba o atinge; HP cresce com a área). Destruir o
  núcleo vence a área (+1.000 e o valor do núcleo); se a
  fortaleza passar pela tela, a área avança sem o bônus.
- **Duas armas, como no molde clássico:**
  - **Tiro aéreo** para frente: derruba inimigos aéreos e
    **não** atinge o solo.
  - **Bomba de solo**: a **mira piscante** fica à frente da
    nave; a bomba voa até a mira e explode num raio que
    destrói instalações (e deixa cratera). Não atinge o ar.
- **Inimigos aéreos** (5 tipos, 2 quadros de animação, em
  formações — linha, V, mergulho, escolta): drone 100, tecelão
  em S 150, mergulhador que mira na nave 200, canhoneira que
  atira 400 (8 HP) e **cargueiro** 500 (6 HP), que solta o
  power-up **P**.
- **Alvos de solo** (6 tipos, só com bomba): tanque 150, torre
  que atira 200 (2 HP), bunker 300 (3 HP), radar 250 (2 HP),
  depósito 200 com **cadeia** (depósitos seguidos valem
  200, 400, 600…; deixar um passar zera a cadeia) e ponte
  sobre o rio 100. Núcleo da fortaleza: 1.000.
- **Power-up P** sobe o nível da arma (HUD "ARMA" 1–4): tiro
  simples → duplo → triplo em leque → bomba de raio maior.
  Morrer perde um nível. No nível máximo, o P vale 500.
- **3 vidas**, vida extra a cada 10.000 pontos, renascimento
  com invulnerabilidade piscando, recorde enquanto o programa
  estiver ligado, telas de título e fim de jogo com estatísticas
  (pontos, área, abates aéreos, alvos de solo, recorde).
- Som AY original: tiro, bomba caindo, explosões, impacto,
  power-up, vida extra, área vencida, alarme da fortaleza e
  linha de baixo durante a partida.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).
**Não misture os modos no meio da partida.**

| Ação | Teclado (começar por `M`/espaço*) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover | `O`/`P` esquerda/direita, `Q`/`A` cima/baixo (ou `Y`/`1`, `I`/`A`) | direções (ou `Y`/`1`) |
| Tiro aéreo | `M` | botão de fogo (ou `9`) |
| Bomba de solo | **espaço** | o mesmo fogo solta a bomba junto (um botão só) |
| Título/fim: começar/voltar | `M` | botão de fogo (ou `9`) |

\* No título, quem começa é o `M` (teclado) ou o fogo
(joystick); o espaço é a bomba durante a partida.

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`impetus.wav`** (fita em áudio; o jogo tem
mais de 18 KB, então o carregamento leva alguns minutos).
**Exige a PL48 com a ROM B** — numa máquina/emulador sem os
48 KB ele não cabe.

1. Copie `impetus.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `impetus.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado: `M` atira,
   espaço bombardeia) ou com o **fogo do joystick** (atira e
   bombardeia juntos).

### Se não carregar

- **Versão alternativa (BASIC):** `impetus-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no prompt
  `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`. Também exige
  PL48 + ROM B.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/impetus.c` — código-fonte completo e original
  (2.176 linhas, com o motor reaproveitado dos portes
  anteriores).
- `impetus.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, **18.601 bytes**; BSS termina em
  `0x49A9`, abaixo da janela da VRAM em `0x8000`; acima dos
  16 KB da máquina base de propósito — PL48).
- `impetus-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (**18.354 bytes**; BSS até `0x4B87`; também
  PL48).
- `impetus-v1.zip` — pacote v1 com as duas fitas WAV/CAS,
  README, prévias, fonte, `build.sh` e smoke test.
- `impetus.map` / `impetus-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo (Vale
  Verde, com mira, drones e alvos de solo) e do título
  capturadas nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O2 -Cz--audio -Cz--fast -o impetus src/impetus.c
zcc +mc1000 -create-app -m -O2 -Cz--audio -Cz--fast -o impetus-basic src/impetus.c
```

**`-O2`, não `-O3`:** com `-O3` o sccz80 funde rótulos de
laços neste fonte (o `while` de busca do glifo e o fim do
`logic_step` nunca saíam) e o jogo trava; conferido no
assembly gerado. O WAV usa **`--fast`** (pensado para
emulador); para um MC-1000 real com PL48, gerar sem `--fast`.

## O que foi testado

- Compilação limpa das duas variantes; tamanhos e BSS
  conferidos contra os 48 KB da PL48 e a janela da VRAM.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **32/32 verificações** — vídeo CG6
  CSS=0, reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com 3 vidas na área 1,
  mira à frente da nave, terreno rolando, `P`/`Q`/`A` movendo
  sem cancelar, tiro derrubando drone e pontuando, tiro **não**
  destruindo alvo de solo, bomba de espaço caindo na mira e
  destruindo o tanque, fortaleza surgindo no fim da área,
  núcleo bombardeado vencendo a área e avançando para o
  Deserto, colisão perdendo vida com renascimento, game over e
  recomeço, fogo começando no modo joystick com
  direita/cima/baixo e fogo atirando **e** soltando bomba.
  `preview.png` e `preview-title.png` saíram daí (a prévia do
  jogo guarda o melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade (e na PL48 real) — é o teste do
  Marcelo. Se algo parecer errado, uma foto da tela ajuda a
  diagnosticar.

## Limitações declaradas

- As 8 áreas, formações e a fortaleza são **recriações
  originais inspiradas** na descrição pública do Impetus (tiro
  vertical, duas armas, paisagens rolando), não cópias dos
  mapas, desenhos ou sons do PC-6001.
- No joystick, um botão só dispara tiro e bomba juntos (a bomba
  tem cadência própria); no teclado são teclas separadas
  (`M` e espaço), como no molde de dois botões.
- A mira fica sempre à frente da nave, a distância fixa; a
  bomba voa até o ponto da mira no instante do lançamento e o
  alvo de solo continua rolando durante a queda — antecipe.
- Alvos de solo não se movem na horizontal (tanques são
  posições fixas no terreno); torres atiram mirando na nave.
- A fortaleza que passar pela tela avança a área sem bônus;
  não há chefe aéreo nem segunda volta com nome próprio — as
  8 áreas ciclam mais densas.
- O título leva alguns segundos para desenhar (terreno +
  tabela de pontos em C) antes de aceitar o começo.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de cadência de
  surgimento e da velocidade de rolagem depois do primeiro
  teste real, e tanques se movendo na horizontal se o Marcelo
  quiser.
