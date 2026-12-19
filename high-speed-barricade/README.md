# HIGH SPEED BARRICADE MC-1000

Conversão homebrew do duelo de rastros (High Speed Barricade,
AX-1, ASCII, PC-6001 Mode 1, 1982), recriada do zero em C
para o **CCE MC-1000** (z88dk, alvo `+mc1000`). Código, arena,
inteligência dos oponentes, desenhos e sons são originais —
nenhuma ROM foi baixada e nenhum código, gráfico ou som do
original foi copiado. Sequência 06 do conjunto
**Jogos PC 6001 - MC 1000**, pedido de Marcelo Coelho Silva
em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!, Turpin): modo de jogo do MC-1000, IRQ
própria de 368 Hz só contando ticks, leitura direta da matriz
pelo AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental sem apagar a tela, temporização compensada pelo
relógio, página de variáveis do modo de jogo reinicializada
com placar espelhado e serviços de IRQ da ROM **não**
encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: **azul é a arena**, **verde é o rastro do
  jogador**, **vermelho é o rastro do oponente principal** (a
  cor do perigo) e **amarelo são a moldura, a cabeça do
  jogador e o segundo oponente**. O terceiro oponente usa
  rastro xadrez vermelho/amarelo para se distinguir. O CSS=1
  (buff, ciano, magenta, laranja) foi descartado: a arena
  ficaria magenta e não haveria verde nem azul, as duas cores
  que sustentam a leitura do duelo.
- A arena é uma grade de **60×84 células de 2×2 px**. Ela é
  desenhada uma vez por rodada; a cada passo só a célula que
  vira rastro e a nova cabeça são desenhadas — nada de apagar
  a tela toda a cada quadro.

## Regra do projeto: modo de jogo do MC-1000

Pedido do Marcelo: **usar o modo de jogo (gaming mode) do
MC-1000 na implementação de jogos**. Como ficou usado aqui:

- A fita principal é compilada com `zcc +mc1000 -subtype=gaming`
  (startup=2): carregamento por **TLOAD**, origem `0x0100`,
  entrada em `0x0200`, página de variáveis de sistema do modo de
  jogo em `0x0100`–`0x01FF`.
- Na partida, o jogo **reinicializa essa página** nos valores
  seguros do cabeçalho do crt0: música/shape desligados com
  `0xFF`, ganchos `MC_JOB`/`MC_JOBM` como `RET`, `MC_KEY0` sem
  tecla pendente, placares zerados — e **espelha o placar** em
  `MC_SCOREA`/`MC_SCOREB` (pontos/10, atualizado de forma
  incremental a cada 10 pontos, sem divisão no passo do jogo).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **Duelo de rastros**: você (verde, à esquerda) e o(s)
  oponente(s) de computador avançam sem parar, frente a frente,
  deixando **rastros sólidos** atrás de si. Bater na **parede**
  da arena, em **qualquer rastro** (inclusive o seu) ou **de
  frente** com outro corredor (dois entrando na mesma célula)
  elimina o corredor. A ré não é aceita: pedir a direção oposta
  é ignorado.
- **Rodadas e placar de rodadas**: vence a rodada quem
  sobreviver por último; se todos baterem no mesmo passo, é
  **empate** e ninguém pontua na rodada. **Primeiro a vencer 5
  rodadas vence a partida.** O HUD mostra os quadradinhos das
  rodadas vencidas (verde × vermelho), o número da rodada, o
  nível de velocidade e os pontos.
- **Velocidade crescente**: cada rodada começa mais rápida que
  a anterior e, dentro da rodada, a velocidade sobe a cada
  6 segundos (com bipe e o nível no HUD). O período do passo
  vai de 31 ticks de 368 Hz na rodada 1 até o piso de 12 ticks.
- **Mais oponentes**: rodadas 1–2 têm **1 oponente** (vermelho),
  rodadas 3–4 têm **2** (entra o amarelo, de cima) e da rodada
  5 em diante são **3** (entra o xadrez, de baixo). A rodada só
  termina quando você bate ou quando todos os oponentes batem.
- **Pontos**: 2 por passo sobrevivido, **100** por oponente que
  bate e **250** por rodada vencida. Recorde guardado enquanto
  o programa estiver ligado.
- **Inteligência original dos oponentes**: a cada decisão o
  oponente pontua seguir reto, virar à esquerda e virar à
  direita pelo comprimento livre à frente, pelo espaço livre
  numa janela adiante (para não entrar em beco sem saída), por
  uma leve atração pelo jogador e por uma pitada de acaso — com
  erro ocasional nas primeiras rodadas e mão mais fria conforme
  as rodadas avançam. Com a reta livre ele segue o rumo e só
  reavalia com obstáculo perto ou a cada poucos passos, para o
  Z80 respirar com três oponentes na arena.
- Som AY original: bipe da contagem, largada, aceleração,
  explosão da batida, vitória e derrota da rodada.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Virar para cima | `Q` (ou `I`) | cima (ou `I`) |
| Virar para baixo | `A` | baixo |
| Virar à esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

A direção pedida fica guardada e vale no passo seguinte —
inclusive durante a contagem da largada, já dá para escolher o
primeiro rumo. Não misture os modos no meio da partida: no modo
teclado, `Q` sobe; no modo joystick, o mesmo ponto elétrico é o
"baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`high-speed-barricade.wav`** (fita em áudio).

1. Copie `high-speed-barricade.wav` para a pasta
   **`MAME4droid/roms`** do celular (nome exato, sem sufixo
   `(1)`), ao lado do `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione
   `high-speed-barricade.wav`. (Só estar na pasta não monta a
   fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `high-speed-barricade-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e,
  no prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/high-speed-barricade.c` — código-fonte completo e
  original (1.316 linhas, com o motor reaproveitado dos portes
  anteriores).
- `high-speed-barricade.bin` / `.cas` / `.wav` — principal
  (modo de jogo/TLOAD, origem `0x0100`, 11.898 bytes; BSS
  termina em `0x2F7A`, folga de 4.229 bytes até `0x3FFF` nos
  16 KB da máquina base).
- `high-speed-barricade-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (11.651 bytes).
- `high-speed-barricade.map` / `high-speed-barricade-basic.map`
  — símbolos do build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do duelo e do
  título capturadas nesse teste.
- `high-speed-barricade-v1.zip` — pacote com todos os arquivos
  acima.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o high-speed-barricade src/high-speed-barricade.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o high-speed-barricade-basic src/high-speed-barricade.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **20/20 verificações** — vídeo CG6
  (porta `0x80=0x98`, CSS=0), reg7 no título e reescrito nas
  varreduras, linhas Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo,
  vetor IM1 próprio, título desenhado, `M` começando no modo
  teclado (rodada 1, 1 oponente, velocidade 1), `A` descendo e
  deixando rastro verde com pontos por sobreviver, rastro
  vermelho do oponente na arena azul, `P` virando à direita no
  meio do duelo, oponente sem saída batendo e o jogador
  vencendo a rodada (+100 da batida, +250 da rodada), jogador
  batendo na parede e a CPU vencendo a rodada, todos batendo
  juntos em empate sem ponto, rodada 5 com 3 oponentes vivos e
  velocidade nível 5, quinta vitória encerrando a partida e
  fogo começando no modo joystick com `Q` descendo.
  `preview.png` e `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **Um jogador contra o computador**: não há modo de dois
  jogadores humanos no mesmo teclado/joystick.
- A inteligência dos oponentes é uma criação original e simples
  (reta livre + espaço adiante + acaso), não a do programa de
  1982; ela pode se encurralar sozinha em arena muito cheia,
  sobretudo nas primeiras rodadas, quando o erro ocasional é
  maior.
- Com **3 oponentes** o corpo do passo (IA + desenho) passa a
  ditar o ritmo: a velocidade continua subindo por nível, mas o
  ganho real satura perto do piso de 12 ticks por passo.
- Sem turbo, sem itens e sem obstáculos internos na arena: é o
  duelo puro de rastros, com a arena limpa a cada rodada.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: modo de dois jogadores, obstáculos
  internos nas rodadas altas e ajuste fino de velocidade/IA
  depois do primeiro teste real.
