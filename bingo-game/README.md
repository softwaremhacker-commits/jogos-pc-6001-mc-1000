# BINGO GAME MC-1000

Conversão homebrew inspirada no bingo de cartelas do
**Bingo Game** (Hudson/Dempa DP-1000, PC-6001 Mode 1), recriada
do zero em C para o **CCE MC-1000** (z88dk, alvo `+mc1000`).
Implementação **original** a partir de descrições públicas do
gênero: nenhuma ROM foi baixada e nenhum código, gráfico ou som
original foi copiado — cartelas, globo, bolas e sons são
originais. Sequência 04 do conjunto **Jogos PC 6001 - MC 1000**,
pedido de Marcelo em 2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!, Pro Racer): modo de jogo do MC-1000, IRQ
própria de 368 Hz só contando ticks, leitura direta da matriz
pelo AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental (a cada bola só mudam a bola chamada, as casas
marcadas, o quadro de sorteadas, o histórico e os valores do
HUD), página de variáveis do modo de jogo reinicializada com
placar espelhado e serviços de IRQ da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): o bingo se lê pela cor — casa marcada ou não, bola
  chamada, linha premiada. **CSS=0** (verde, amarelo, azul,
  vermelho) foi escolhido deliberadamente: verde é o feltro da
  mesa, amarelo são as cartelas e a bola chamada, azul é o
  fundo/HUD e os números, vermelho são as casas marcadas e os
  destaques. O CSS=1 (buff, ciano, magenta, laranja) foi
  descartado: tiraria o verde do feltro e o vermelho da
  marcação, as duas cores que o jogador lê de relance.
- A mesa (sua cartela grande à esquerda, duas cartelas da CPU
  à direita, quadro de sorteadas e globo) é desenhada uma vez
  por rodada, pintando progressivamente em cerca de 2 segundos;
  durante o sorteio o desenho é incremental, sem apagar a tela.

## Regra do projeto: modo de jogo do MC-1000

Pedido do Marcelo: **usar o modo de jogo (gaming mode) do
MC-1000 na implementação de jogos**. Como ficou usado aqui:

- A fita principal é compilada com `zcc +mc1000 -subtype=gaming`
  (startup=2): carregamento por **TLOAD**, origem `0x0100`,
  entrada em `0x0200`, página de variáveis de sistema do modo
  de jogo em `0x0100`–`0x01FF`.
- Na partida, o jogo **reinicializa essa página** nos valores
  seguros do cabeçalho do crt0: música/shape desligados com
  `0xFF`, ganchos `MC_JOB`/`MC_JOBM` como `RET`, `MC_KEY0` sem
  tecla pendente, placares zerados — e **espelha o placar** em
  `MC_SCOREA`/`MC_SCOREB` (pontos/10 do jogador e da CPU).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **Sua cartela 5×5 contra duas cartelas do computador**, no
  formato clássico: colunas **B** (1–15), **I** (16–30),
  **N** (31–45), **G** (46–60) e **O** (61–75), cinco números
  distintos por coluna e **centro livre** marcado com `*`.
  Cartelas novas a cada rodada, geradas na hora.
- **Você começa com 100 pontos; a CPU, com 200.** A cada rodada
  você escolhe a **aposta: 10, 20 ou 50** (limitada aos seus
  pontos), vendo sua cartela antes de apostar. Confirmada a
  aposta, ela sai dos seus pontos, cada cartela da CPU entra
  com o mesmo valor e o **pote** mostra 3× a aposta.
- **Sorteio de bolas 1–75 sem repetição, com chamada**: o fogo
  gira o globo (a bola pisca números sorteados com clique) e
  revela a bola com letra e número grandes (**B-4**, **O-70**…);
  se você não chamar, a bola vem sozinha após ~3,5 s. Apertar o
  fogo durante o giro enfileira a próxima chamada. O quadro
  **SORTEADAS** acende cada número chamado e **ULTIMAS** guarda
  as cinco bolas mais recentes.
- **Marcação automática** nas três cartelas: casa marcada fica
  vermelha, com som diferente para você e para a CPU.
- **Prêmios pagos na hora**, uma vez por linha de cada cartela:
  **linha ou coluna completa = 2× a aposta**, **diagonal = 3×**
  e **cartela cheia = 10×**, encerrando a rodada (a casa da
  linha premiada fica verde). Se mais de uma linha fecha na
  mesma bola, todas pagam; a mensagem mostra a última. Em caso
  de cheia simultânea, a sua cartela tem prioridade.
- **Pontos acumulados entre rodadas**: chegue a **1000 pontos**
  para ser o campeão do bingo; se ficar com menos de 10, não
  há aposta possível e é fim de jogo. Recorde guardado enquanto
  o programa estiver ligado; telas de título e de fim de jogo
  com pontos, rodadas e linhas vencidas.
- Som AY original: clique do globo, marcação sua e da CPU,
  fanfarra de linha, cartela cheia sua e da CPU e confirmação
  da aposta.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mudar a aposta | `O` / `P` | esquerda / direita |
| Confirmar aposta / chamar bola / nova rodada | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, quem
chama a bola é o `M`; no modo joystick, o botão de fogo.

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`bingo-game.wav`** (fita em áudio; o jogo
tem cerca de 14 KB, então o carregamento leva alguns minutos).

1. Copie `bingo-game.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `bingo-game.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick). Escolha a aposta com
   `O`/`P` (ou esquerda/direita) e confirme com o fogo.

### Se não carregar

- **Versão alternativa (BASIC):** `bingo-game-basic.wav`, monte
  do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/bingo-game.c` — código-fonte completo e original
  (~1400 linhas, com o motor reaproveitado dos portes
  anteriores).
- `bingo-game.bin` / `bingo-game.cas` / `bingo-game.wav` —
  principal (modo de jogo/TLOAD, origem `0x0100`, 14.208 bytes;
  BSS termina em `0x3880`, folga de 1.919 bytes até `0x3FFF`
  nos 16 KB da máquina base).
- `bingo-game-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (13.961 bytes).
- `bingo-game.map` / `bingo-game-basic.map` — símbolos do build
  (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-bet.png` / `preview-title.png` —
  mesa em sorteio, fase da aposta e título, capturados nesse
  teste.
- `bingo-game-v1.zip` — pacote com README, fonte, build, teste,
  prévias e fitas (principal e BASIC).

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o bingo-game src/bingo-game.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o bingo-game-basic src/bingo-game.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **30/30 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado na fase de aposta com
  100 pontos, cartelas com centro livre e colunas B/I/N/G/O,
  `P`/`O` mudando a aposta, confirmação descontando a aposta e
  montando o pote de 3×, chamada de 8 bolas 1–75 sem repetição,
  marcação automática conferindo com as bolas, placar espelhado
  (pontos/10), linha forçada pagando 2×, cartela cheia forçada
  pagando 10× e encerrando a rodada, nova rodada com cartelas
  novas e pontos acumulados, segunda cheia, fim de jogo sem
  pontos para apostar, volta ao título, fogo começando no modo
  joystick com direita mudando a aposta e fogo confirmando e
  chamando bola. `preview.png`, `preview-bet.png` e
  `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo e leitura de teclado/joystick de tela no
  MAME4droid de verdade — é o teste do Marcelo. Se algo parecer
  errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **Marcação automática**: não há cursor para marcar a casa na
  mão nem grito de "BINGO!" para reivindicar o prêmio — linha,
  diagonal e cheia são detectadas e pagas pelo programa.
- **Duas cartelas da CPU** (não um salão inteiro) e prêmios
  pagos pela "banca" além do pote exibido: o pote é a soma dos
  antes (3× a aposta), mas linha/diagonal/cheia pagam 2×/3×/10×
  a aposta independentemente dele, para a rodada render pontos.
- A chamada é visual (letra + número grandes, quadro de
  sorteadas e histórico) com sons originais; não há voz
  sintetizada anunciando a bola.
- A mesa pinta progressivamente em cerca de 2 segundos a cada
  rodada (75 números em fonte 3×5 via `plot`) e a bola leva
  cerca de 0,8 s entre o fogo e a revelação, com o giro do
  globo; apertar o fogo durante o giro enfileira a próxima.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: marcação manual com cursor e
  reivindicação de prêmio, mais cartelas da CPU e ajuste fino
  do ritmo depois do primeiro teste real.
