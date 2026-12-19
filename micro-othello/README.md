# MICRO OTHELLO MC-1000

Conversão homebrew inspirada no Micro Othello (AX-3, ASCII,
1982, NEC PC-6001 Mode 1): Othello/Reversi 8×8 contra o
computador, recriado do zero em C para o **CCE MC-1000**
(z88dk, alvo `+mc1000`). Implementação **original** — nenhum
código, gráfico, som ou texto do original foi copiado;
tabuleiro, peças, cursor, inteligência artificial e sons são
novos. Sequência 07 do conjunto **Jogos PC 6001 - MC 1000**,
pedido de Marcelo Coelho Silva em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental sem apagar a tela, página de variáveis do modo de
jogo reinicializada com placar espelhado e serviços de IRQ da
ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: **verde é o feltro clássico do tabuleiro de
  Othello**, amarelo são as peças claras (você), azul as peças
  escuras (CPU) e vermelho marca o cursor, as casas válidas e a
  última jogada. O CSS=1 (buff, ciano, magenta, laranja) foi
  descartado: tiraria o verde, a cor que define o tabuleiro.
  Não há preto/branco no CG6, então as peças são amarelo × azul.
- O tabuleiro é desenhado uma vez no início da partida; depois
  só muda a casa que muda: cursor (moldura vermelha piscando),
  peça colocada, peças viradas uma a uma na animação, dicas de
  jogada e o HUD quando a contagem muda.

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
  tecla pendente, placares zerados — e **espelha a contagem de
  peças** em `MC_SCOREA` (você) e `MC_SCOREB` (CPU).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **Tabuleiro 8×8** com coordenadas A–H / 1–8, 4 peças centrais
  e você (amarelo) começando, como no Othello clássico.
- Mova o **cursor** (moldura vermelha piscando, com repetição
  ao segurar a direção) e coloque a peça cercando peças da CPU
  em linha reta — horizontal, vertical ou diagonal. As cercadas
  **viram uma a uma**, com som, na sua cor.
- **Jogadas válidas indicadas** com ponto vermelho no centro da
  casa, na sua vez. Tentar uma casa inválida dá aviso
  ("JOGADA INVALIDA") e som grave, sem perder a vez.
- A **última peça colocada** fica marcada com ponto vermelho.
- **Passar a vez**: sem jogada válida, o aviso aparece
  ("SEM JOGADA - VOCE PASSA" / "CPU PASSA") e a vez passa
  automaticamente, como manda a regra.
- **Contagem final**: quando ninguém mais pode jogar (tabuleiro
  cheio ou travado), vence quem tiver mais peças; a tela final
  mostra o placar (ex.: "VOCE 34 X 30 CPU") e empate é possível.
- HUD permanente com a contagem de peças dos dois lados e o
  nível; sons AY originais para cursor, colocar, virar, jogada
  inválida, passar a vez, vitória, derrota e empate.

### Inteligência artificial (3 níveis, escolhidos no título)

- **Nível 1 — Fácil:** gananciosa e distraída: prefere virar
  muitas peças de uma vez, com um componente aleatório e pouca
  noção de posição. Entrega cantos de vez em quando.
- **Nível 2 — Médio:** avaliação posicional clássica (cantos
  valem muito; casas ao lado do canto vazio, as C e X, valem
  pouco), um lance de profundidade.
- **Nível 3 — Difícil:** posicional + mobilidade (deixar você
  com poucas opções), olhando a sua melhor resposta (2 lances)
  e contando peças na reta final (12 casas vazias ou menos).

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Título: mudar o nível | `O` / `P` | esquerda/direita |
| Título: começar | `M` ou espaço | botão de fogo (ou `9`) |
| Mover o cursor | `O`/`P` lados, `Q` cima, `A` baixo | direções do joystick |
| Colocar a peça | `M` ou espaço | botão de fogo |
| Fim de jogo: voltar | `M` ou espaço | botão de fogo |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe o cursor; no modo joystick, o mesmo ponto elétrico é o
"baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`micro-othello.wav`** (fita em áudio).

1. Copie `micro-othello.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `micro-othello.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, escolha o nível com **`O`/`P`** e comece
   com **`M`** (teclado) ou com o **fogo do joystick**
   (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `micro-othello-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e,
  no prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/micro-othello.c` — código-fonte completo e original
  (~1.400 linhas, com o motor reaproveitado dos portes
  anteriores).
- `micro-othello.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, 12.473 bytes; BSS termina em
  `0x31B9`, folga de 3.654 bytes até `0x3FFF` nos 16 KB da
  máquina base).
- `micro-othello-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (12.226 bytes).
- `micro-othello.map` / `micro-othello-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `micro-othello-v1.zip` — pacote com fitas, fontes, README e
  prévias.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o micro-othello src/micro-othello.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o micro-othello-basic src/micro-othello.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **32/32 verificações** — vídeo CG6
  (porta `0x80=0x98`, CSS=0), reg7 no título e reescrito nas
  varreduras, linhas Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo,
  vetor IM1 próprio, título com tabuleiro verde, nível padrão 2,
  `P` subindo para o nível 3, `M` começando no modo teclado com
  posição inicial 2×2 e 4 jogadas válidas, peças centrais e
  cursor em casa válida, placar espelhado 2/2, tabuleiro verde
  dominante, cursor com `Q`/`A`/`O`/`P`, jogada inválida
  recusada sem perder a vez, colocação virando peça e resposta
  da CPU no nível 3, passar a vez sem jogada válida com a CPU
  enchendo o tabuleiro e vencendo, reta final do jogador
  vencendo por 64×0, volta ao título, fogo começando no modo
  joystick (nível 2) com cursor nas quatro direções e colocação
  pelo fogo, e CPU fácil (nível 1) respondendo com jogada
  válida. `preview.png` e `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo e leitura de teclado/joystick de tela no
  MAME4droid de verdade — é o teste do Marcelo. Se algo parecer
  errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- Peças amarelo × azul (não há preto/branco no CG6); o feltro
  verde clássico foi priorizado na escolha do CSS.
- A IA do nível 3 olha 2 lances (a jogada dela e a sua melhor
  resposta); não é um motor de Othello de torneio, e a reta
  final usa contagem de peças, sem busca exata até o fim.
- Sem modo 2 jogadores, sem desfazer jogada e sem trocar de
  nível no meio da partida (o nível é escolhido no título).
- O desenho inicial do tabuleiro leva cerca de 1 s e o cursor
  anda a ~16 quadros/s no emulador genérico; a CPU "pensa"
  ~0,9 s antes de jogar, de propósito, para a jogada ser legível.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: modo 2 jogadores, desfazer jogada e
  busca mais profunda no nível 3 depois do primeiro teste real.
