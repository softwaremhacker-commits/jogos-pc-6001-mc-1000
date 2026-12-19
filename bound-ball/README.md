# BOUND BALL MC-1000

Conversão homebrew inspirada no clássico da bola quicando
(Bound Ball, Mycom BASIC 1988, PC-6001 Mode 1 Page 2), recriada
do zero em C para o **CCE MC-1000** (z88dk, alvo `+mc1000`).
Código, fases, desenhos e sons são originais — nenhum código,
gráfico ou fase do original foi copiado. Sequência 12 do
conjunto **Jogos PC 6001 - MC 1000**, pedido de Marcelo Coelho
Silva em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental sem apagar a tela, temporização compensada por dt,
página de variáveis do modo de jogo reinicializada com placar
espelhado e serviços de IRQ da ROM **não** encadeados. A física
roda em ponto fixo de 1/8 de pixel, com 2 subpassos por quadro.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a arena pede cor para distinguir de relance fundo,
  plataformas, itens e perigos. **CSS=0** (verde, amarelo, azul,
  vermelho) foi escolhido deliberadamente: azul é o fundo da
  arena, verde são as plataformas e as paredes, amarelo são as
  estrelas, a porta e os destaques, vermelho são a bola, os
  pinos e os espinhos. O CSS=1 (buff, ciano, magenta, laranja)
  foi descartado: o fundo ficaria magenta e não haveria nem o
  azul da arena nem o verde das plataformas.
- A cena é desenhada uma vez por fase, na transição. Dentro da
  fase, só a bola (com **save-under**: os bytes da VRAM sob ela
  são guardados antes de desenhar e restaurados ao apagar), as
  plataformas móveis e o que muda (estrela coletada, porta que
  abre, plataforma frágil) são apagados e redesenhados — nada
  de apagar a tela toda a cada quadro.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/100).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **A bola quica sem parar**: gravidade puxa para baixo e, ao
  tocar o topo de uma plataforma, ela rebate sozinha para cima
  (achata no impacto). Você só **guia a bola no ar** para os
  lados, **flutua** segurando cima/fogo (gravidade menor e
  rebote mais suave) ou **cai rápido** segurando baixo — e o
  rebote seguinte sai mais forte. Paredes laterais rebatem a
  bola; bater embaixo de uma plataforma corta a subida.
- **8 fases originais**, uma tela cada, com plataformas fixas,
  **móveis** (andam na horizontal), **frágeis** (racham, somem
  logo após o rebote e voltam em 5 segundos), **pinos** que
  dão impulso maior que o das plataformas e empurram para o
  lado do toque, **espinhos** sobre algumas plataformas e
  vãos para cair.
- Objetivo de cada fase: **coletar todas as estrelas**
  (100 pontos cada; a última vale mais 250 e abre a porta) e
  **entrar na porta de saída** — fechada ela é vermelha e não
  passa; aberta, verde. Passar de fase vale 500 pontos mais
  5 por segundo restante. O HUD mostra pontos, tempo, vidas,
  estrelas e fase.
- **3 vidas e 90 segundos por fase**: espinhos, queda no vazio
  e tempo esgotado custam uma vida; ao renascer na fase, as
  estrelas já coletadas continuam coletadas e a bola pisca
  invulnerável por alguns segundos. Vencer a fase 8 é vitória.
  Recorde guardado enquanto o programa estiver ligado; telas de
  título (com bola de demonstração quicando), fim de jogo e
  vitória.
- Som AY original: rebote, pino, estrela, porta abrindo, morte,
  passagem de fase e fanfarra da vitória.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Guiar esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Flutuar (segurar) | `Q` (ou `I`), `M` ou espaço | cima (ou `I`) ou botão de fogo |
| Cair rápido / rebote forte (segurar) | `A` | baixo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
flutua; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`bound-ball.wav`** (fita em áudio; o jogo
tem cerca de 13 KB, então o carregamento leva alguns minutos).

1. Copie `bound-ball.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `bound-ball.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `bound-ball-basic.wav`, monte
  do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/bound-ball.c` — código-fonte completo e original
  (~1.450 linhas, com o motor reaproveitado dos portes
  anteriores).
- `bound-ball.bin` / `bound-ball.cas` / `bound-ball.wav` —
  principal (modo de jogo/TLOAD, origem `0x0100`, 13.159 bytes;
  BSS termina em `0x3467`, folga de 2.969 bytes até `0x4000`
  nos 16 KB da máquina base).
- `bound-ball-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (12.912 bytes).
- `bound-ball.map` / `bound-ball-basic.map` — símbolos do build
  (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` / `preview-card.png` —
  telas do jogo e do título capturadas nesse teste.
- `bound-ball-v1.zip` — pacote com fontes, fitas e prévias.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o bound-ball src/bound-ball.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o bound-ball-basic src/bound-ball.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **31/31 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado na fase 1 com 3 vidas,
  bola quicando sozinha com gravidade e rebotes (8 rebotes em
  2 s, amplitude de 28 pixels), `P`/`O` guiando, `A` acelerando
  a queda, relógio andando, coleta de estrela pontuando, porta
  fechada não passando de fase, todas as estrelas abrindo a
  porta, entrada na porta passando para a fase 2, pino com
  impulso maior que o da plataforma, espinhos e queda no vazio
  custando vida com renascimento, plataforma móvel andando,
  plataforma frágil sumindo após o rebote, fogo começando no
  modo joystick com direita guiando e baixo acelerando a queda,
  vitória pela porta da fase 8 e volta ao título.
  `preview.png` e `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **8 fases originais** de uma tela; não são as fases do
  original nem há rolagem — a arena inteira cabe na tela CG6.
- A altura do rebote é fixa por tipo de toque (plataforma,
  flutuando, queda rápida, pino); não há rebote proporcional à
  velocidade da queda além desses casos, nem plataformas
  móveis na vertical.
- Plataformas móveis não carregam a bola (não há estado
  "em pé": a bola está sempre quicando) e a colisão lateral
  com plataformas é simplificada (vale o topo e a parte de
  baixo; pelos lados a bola atravessa a quina).
- Sem música de fundo; os efeitos são originais e simples, e o
  som do rebote não corta efeitos maiores em andamento.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: mais fases, ajuste fino de
  gravidade/rebote e da velocidade de guia depois do primeiro
  teste real.
