# SIMON MC-1000

Conversão homebrew inspirada no clássico jogo de memória de
sequência de 4 painéis coloridos com som (Simon, AX-1, ASCII,
1982, NEC PC-6001 Mode 1), recriada do zero em C para o
**CCE MC-1000** (z88dk, alvo `+mc1000`). Implementação original:
nenhuma ROM, código, arte ou som do original foi copiado;
desenho, tons e regras de detalhe são originais. Sequência 06
do conjunto **Jogos PC 6001 - MC 1000**, pedido de Marcelo
Coelho Silva em 2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental sem apagar a tela, temporização compensada por dt,
página de variáveis do modo de jogo reinicializada com placar
espelhado e serviços de IRQ da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **Os 4 painéis usam as 4 cores do CSS escolhido.** CSS=0 dá
  **verde, amarelo, azul e vermelho** — exatamente as 4 cores
  clássicas do Simon: **1 = verde** (superior esquerdo),
  **2 = amarelo** (superior direito), **3 = azul** (inferior
  esquerdo) e **4 = vermelho** (inferior direito). O CSS=1
  (buff, ciano, magenta, laranja) foi descartado: não tem
  verde, vermelho nem azul, e o buff é claro demais para
  painel. Como o fundo é azul (a cor do painel 3), o sinal de
  "aceso" não depende só da cor: painel apagado é desenhado
  menor, com moldura fina contrastante e número pequeno;
  painel aceso cresce até a célula toda, com moldura grossa,
  número grande e o tom do painel.
- Desenho incremental: só o painel que acende/apaga, o campo
  do HUD que muda e a barra de tempo são redesenhados.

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
  `MC_SCOREA` (rodadas completas) e `MC_SCOREB` (recorde).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio
  do quadro. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- O jogo **mostra a sequência** acendendo os painéis um a um,
  cada um com seu **tom AY próprio** (períodos originais:
  verde 214, amarelo 170, azul 143, vermelho 107), com o aviso
  **"OUCA A SEQUENCIA"**. Depois é a vez do jogador
  (**"REPITA n/N"**): aperte os painéis na mesma ordem; cada
  acerto acende o painel com o tom dele.
- **A sequência cresce 1 a cada rodada** (rodada 1 tem 1
  painel, rodada 2 tem 2, e assim por diante, até o teto de
  **64** — completar a rodada 64 é o título de **CAMPEAO!**).
  A sequência inteira é sorteada no início da partida a partir
  do tempo de espera no título, então cada partida é diferente.
- **Velocidade crescente**: o aceso de cada painel na mostra
  encurta a cada rodada (20 quadros na rodada 1, ~0,67 s, até
  o mínimo de 8 quadros, ~0,27 s, da rodada 13 em diante), e o
  intervalo entre painéis acompanha (metade do aceso).
- **Erro encerra a partida**: apertar o painel errado toca um
  zumbido grave com ruído, pisca o painel certo (e deixa o
  apertado aceso) e mostra o fim de jogo com rodadas e
  recorde. **Demorar também encerra**: cada aperto tem tempo
  limite com barra na tela (7 s na rodada 1, caindo até o
  mínimo de 3 s), com bipes de aviso no fim do prazo.
- **Pontos = rodadas completas**; **recorde** guardado
  enquanto o programa estiver ligado, mostrado no título, no
  HUD e no fim de jogo ("NOVO RECORDE!" quando batido).
  Rodada completa toca uma fanfarra curta acendendo os 4
  painéis em ordem. Tela de título com vitrine dos painéis
  acendendo em ciclo, sem som.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: cima=I, baixo=Q, esquerda=Y, direita=1, fogo=9).

| Painel | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| 1 verde (sup. esq.) | `Q` | cima |
| 2 amarelo (sup. dir.) | `P` | direita |
| 3 azul (inf. esq.) | `A` | esquerda |
| 4 vermelho (inf. dir.) | `M` | baixo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

No teclado as teclas ficam nos quadrantes dos painéis
(Q/P em cima, A/M embaixo); no joystick as setas seguem o
sentido horário (cima/direita/baixo) com esquerda no painel 3.
A letra ou seta de cada painel aparece no canto dele e a
legenda embaixo da tela muda conforme o modo. Não misture os
modos no meio da partida.

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping"
= On**: sem ela o joystick 1 não entra na matriz e nenhum
código do jogo consegue ligá-la de dentro. O teclado virtual
funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`simon.wav`** (fita em áudio).

1. Copie `simon.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando)
   → **File Manager → Cassette** → selecione `simon.wav`. (Só
   estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `simon-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/simon.c` — código-fonte completo e original.
- `simon.bin` / `simon.cas` / `simon.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, 8.437 bytes; BSS termina em
  `0x21F5`, folga de ~7,5 KB até `0x3FFF` nos 16 KB da máquina
  base).
- `simon-basic.bin` / `.cas` / `.wav` — reserva `LOAD` + `RUN`
  (8.190 bytes).
- `simon.map` / `simon-basic.map` — símbolos do build (o smoke
  test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `simon-v1.zip` — pacote com todos os arquivos acima.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o simon src/simon.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o simon-basic src/simon.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **23/23 verificações** — vídeo CG6
  CSS=0, reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5, variáveis do modo de jogo, vetor IM1 próprio,
  título com os 4 painéis, `M` começando no modo teclado, tom
  AY do painel durante a mostra, repetição certa de 3 rodadas
  lendo a sequência da memória (sequência cresce, aceso
  encurta de 20 para 18 quadros, placar espelhado 3/3,
  recorde), erro encerrando com recorde mantido, `M` voltando
  ao título, fogo começando no modo joystick com as setas
  repetindo 2 rodadas, espaço começando no teclado e timeout
  de resposta encerrando a partida. `preview.png` e
  `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de
  tela no MAME4droid de verdade — é o teste do Marcelo. Se
  algo parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- Sem os modos de jogo extras do brinquedo clássico (duas
  sequências alternadas, estrito etc.): é o modo clássico de
  um jogador, erro encerra, com o tempo de resposta como
  pressão extra.
- A sequência é sorteada de uma vez no início (64 painéis) e
  pode repetir o mesmo painel várias vezes seguidas, como no
  clássico; não há filtro anti-repetição.
- No joystick, o mapeamento das setas é no sentido horário e
  não por quadrante diagonal (diagonal seria ambígua num
  apertar rápido); a seta de cada painel está desenhada nele.
- Apertar o próximo painel durante o clarão de acerto
  (~0,23 s) não fica enfileirado: vale a borda do aperto já
  na vez de repetir.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
