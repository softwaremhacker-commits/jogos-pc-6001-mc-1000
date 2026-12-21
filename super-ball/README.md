# SUPER BALL MC-1000

Implementação **original** de ação com bola para o **CCE
MC-1000** (z88dk, alvo `+mc1000`), feita para o conjunto
**PC 6001 - PL48 + MC 1000**, pedido de Marcelo Coelho Silva
em 2026-12-18.

**Crédito: Preparado por Marcelo Coelho Silva.**

## Limitação de origem (importante)

Do **Super Ball do NEC PC-6001** só foi localizado o registro
público de catálogo: homebrew, **Mode 2/Page 2 (32 KB)**, e a
descrição do catálogo do conjunto resume o gênero apenas como
“ação com bola, pelo título”. **Não foram localizadas regras,
telas, sons ou manual do original**, e nenhuma ROM foi baixada.
Portanto esta não é uma reprodução de regras conhecidas: arena,
fases, física, sprites, músicas e sons são **criação nova**,
coerente com o título e com o requisito de 32 KB do registro.
Nenhum código, desenho ou som de terceiros foi copiado. Se
Marcelo tiver uma descrição, foto ou manual do original, as
regras podem ser ajustadas numa v2.

## Exige ROM B + expansão PL48 (48 KB)

Este jogo **não roda na máquina base de 16 KB**: o binário
principal tem **19.293 bytes** (motor + 36 fases tabeladas +
temas + músicas) e o BSS termina em **`0x4C5D`**, acima dos
16 KB e dentro da RAM da **PL48** (`0x4000`–`0xBFFF`), mas
abaixo da janela de VRAM (`0x8000`). É para usar com a **ROM B
incorporada na PL48 conectada** (sempre 48 KB, sem guarda de
16 KB); a variante BASIC de reserva também exige a PL48
(19.046 bytes, BSS até `0x4E3B`). Sobram cerca de 13 KB até a
janela de VRAM e toda a RAM da PL48 acima dela para pilha e
sistema.

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!, Canyon Climber): modo de jogo do MC-1000,
IRQ própria de 368 Hz só contando ticks, leitura direta da
matriz pelo AY-3-8910 (reescrevendo o registrador de direção a
cada varredura), modo de entrada escolhido por quem começa,
desenho incremental com save-under sem apagar a tela,
temporização compensada por dt, página de variáveis do modo
de jogo reinicializada com placar espelhado e serviços de IRQ
da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a arena pede cor para separar de relance fundo,
  parede, estrela-alvo, pino, espinho, raquete e bola — e os
  seis temas das fases trocam as combinações das 4 cores.
  **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: azul é o fundo da primeira fase, verde são
  as paredes e a raquete, amarelo são as estrelas e a bola,
  vermelho são os espinhos, a estrela dourada e os detalhes de
  perigo. O CSS=1 (buff, ciano, magenta, laranja) foi
  descartado: o fundo ficaria magenta ou buff claro e o
  vermelho do perigo sumiria. Não houve dúvida real CG6×RG6:
  sem cor, espinho e pino se confundiriam em 2 cores.
- A cena é desenhada uma vez por fase, na transição (alvos
  estáticos fazem parte dela). Dentro da fase, só bola,
  raquete, faísca e alvos móveis são apagados e redesenhados,
  com **save-under** (os bytes da VRAM sob cada entidade são
  guardados antes de desenhar e restaurados ao apagar; todos
  os fundos são guardados antes de qualquer desenho, para a
  bola não capturar a raquete e deixá-la como rastro) — nada
  de apagar a tela toda a cada quadro.

## Regra do projeto: modo de jogo do MC-1000

Pedido do Marcelo: **usar o modo de jogo (gaming mode) do
MC-1000 na implementação de jogos**. Como ficou usado aqui:

- A fita principal é compilada com `zcc +mc1000
  -subtype=gaming` (startup=2): carregamento por **TLOAD**,
  origem `0x0100`, entrada em `0x0200`, página de variáveis de
  sistema do modo de jogo em `0x0100`–`0x01FF`.
- Na partida, o jogo **reinicializa essa página** nos valores
  seguros do cabeçalho do crt0: música/shape desligados com
  `0xFF`, ganchos `MC_JOB`/`MC_JOBM` como `RET`, `MC_KEY0` sem
  tecla pendente, placares zerados — e **espelha o placar** em
  `MC_SCOREA`/`MC_SCOREB` (pontos/100, pois o placar passa de
  255 dezenas).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio
  do quadro. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **36 fases originais nomeadas** em 6 temas de cor, cada uma
  com **10 estrelas-alvo**, **6 pinos** que desviam a bola e
  **2 a 4 espinhos**. Apagar todas as estrelas completa a
  fase; completar a fase 36 dá o título de **campeão** (+2.000
  pontos) e recomeça o ciclo mais rápido.
- A **raquete se move nos dois eixos** na parte de baixo da
  arena. A bola nasce presa nela: o fogo lança. O ângulo de
  saída depende do ponto de impacto e da velocidade da
  raquete; subir a raquete no impacto joga a bola mais alto.
- **Combo:** estrelas apagadas em sequência sem tocar a
  raquete valem 100 × multiplicador (até **5×**). A **estrela
  vermelha** de cada fase vale o dobro. Pinos valem 10 pontos.
- **Medidor SUPER (S no HUD):** rebatidas, pinos e alvos
  carregam o medidor (0–8). Com pelo menos 4, o **fogo em
  jogo** ativa o **SUPER por 6 segundos** (custa 4): bola
  vermelha com rastro, **dobro de pontos** e **quebra
  espinhos** (+150) em vez de estourar neles.
- **Perde a bola** ao cair no ralo do fundo, ao tocar um
  espinho fora do SUPER ou ao **esgotar o tempo** da fase
  (105 s no início, menos nas fases avançadas; o relógio só
  anda com a bola em jogo). **3 vidas**, vida extra a cada
  5.000 pontos (máximo de 6). Ao perder a bola, os alvos já
  apagados continuam apagados.
- A dificuldade sobe a cada 6 fases: raquete mais estreita
  (30 → 20 px), bola rebatida mais rápida, menos tempo, mais
  espinhos e, de parte das fases em diante, **alvos móveis**
  oscilando na horizontal. Bônus de fase: 250 + 10 por
  segundo restante. Recorde guardado enquanto o programa
  estiver ligado; telas de título (com bola de demonstração e
  instruções rotativas) e de fim de jogo.
- Som AY original: efeitos no canal A (rebatida, alvo com
  altura subindo pelo combo, pino, parede, lançamento, SUPER,
  espinho quebrado, morte, fanfarra, vida extra), ruído no
  canal C e **4 músicas curtas originais** no canal B (título,
  introdução de fase, fase completa e fim de jogo).

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do “baixo” do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Raquete esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Raquete sobe/desce | `Q` (ou `I`) / `A` | cima / baixo |
| Lançar a bola presa | `M` ou espaço | botão de fogo |
| Ativar o SUPER em jogo | `M` ou espaço | botão de fogo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe a raquete; no modo joystick, o mesmo ponto elétrico é o
“baixo”.

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **“JOYSTICK A (P1) keyboard mapping”
= On**: sem ela o joystick 1 não entra na matriz e nenhum
código do jogo consegue ligá-la de dentro. O teclado virtual
funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`super-ball.wav`** (fita em áudio; o jogo
tem mais de 19 KB, então o carregamento leva alguns minutos).
**Exige a PL48 com a ROM B** — numa máquina/emulador de 16 KB
ele não cabe.

1. Copie `super-ball.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando)
   → **File Manager → Cassette** → selecione `super-ball.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `super-ball-basic.wav`, monte
  do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`. Também
  exige a PL48.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/super-ball.c` — código-fonte completo e original
  (2.104 linhas, com o motor reaproveitado dos portes
  anteriores e as 36 fases tabeladas).
- `super-ball.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, **19.293 bytes**; BSS termina
  em `0x4C5D` — exige PL48).
- `super-ball-basic.bin` / `.cas` / `.wav` — reserva `LOAD` +
  `RUN` (**19.046 bytes**, BSS até `0x4E3B` — também exige
  PL48).
- `super-ball-v1.zip` — pacote com o WAV principal
  (`super-ball.wav`).
- `super-ball.map` / `super-ball-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo (fase 1
  em voo) e do título capturadas nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o super-ball src/super-ball.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o super-ball-basic src/super-ball.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 48 KB da PL48 (ambas acima dos 16 KB da máquina
  base, BSS abaixo da janela de VRAM).
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **33/33 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1
  próprio, binário exigindo PL48, título, `M` começando no
  modo teclado com 3 vidas/10 alvos/bola presa, raquete nos
  dois eixos (`P`, `Q` sobe, `A` desce), lançamento pelo `M`,
  estrela apagando e pontuando, combo 2× no segundo alvo,
  raquete rebatendo e zerando o combo, pino desviando,
  espinho estourando a bola, SUPER ativado pelo fogo e
  quebrando espinho sem perder vida, último alvo avançando
  para a fase 2, ralo com 1 vida encerrando o jogo e
  recomeço, tempo esgotado perdendo a bola, fogo começando no
  modo joystick com direita/cima/baixo e lançamento pelo fogo.
  `preview.png` e `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade, leitura de teclado/joystick de
  tela e o comportamento com a PL48/ROM B no MAME4droid de
  verdade — é o teste do Marcelo. Se algo parecer errado, uma
  foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **As regras são originais, não as do PC-6001**: do original
  só há o registro de catálogo (homebrew, Mode 2/Page 2,
  32 KB, “ação com bola, pelo título”). Se surgirem descrição
  ou imagens do original, a v2 pode aproximar as regras.
- As 36 fases são tabelas originais geradas a partir de
  padrões (fileiras, arcos, anel, cruz, escadaria etc.) com
  variação por fase; não há editor de fases nem fases
  desenhadas à mão uma a uma.
- Uma bola por vez; sem multibola, sem itens caindo e sem
  segundo jogador.
- O relógio da fase só anda com a bola em jogo; com a bola
  presa o jogador pode pensar sem pressa.
- A música toca no título, na introdução e nos encerramentos;
  durante a fase, só efeitos sonoros.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de gravidade,
  velocidade da raquete e tempo das fases depois do primeiro
  teste real, e aproximar as regras do original se aparecer
  material dele.
