# BACKGAMMON MC-1000 (PC-6001, 32 KB)

> **EXIGE ROM B + expansão PL48 (48 KB de RAM).** Não roda no
> MC-1000 base de 16 KB nem só com a ROM A: o binário principal
> tem 20.480 bytes, acima dos 16 KB de propósito, para caber a
> busca da IA e o tabuleiro completo. Conjunto
> **PC 6001 - PL48 + MC 1000**, pedido de Marcelo Coelho Silva
> em 2026-12-18. Não publicado ainda.

Conversão homebrew do **Backgammon de 32 KB do NEC PC-6001**,
recriada do zero em C para o **CCE MC-1000** (z88dk, alvo
`+mc1000`). É uma implementação **original** das regras
clássicas do gamão: nenhuma ROM foi baixada e nenhum código,
desenho ou som do original foi copiado — tabuleiro, peças, IA
e sons são originais, feitos para o hardware do MC-1000.

**Crédito: Preparado por Marcelo Coelho Silva.**

## Memória (PL48)

RAM de `0x0000` a `0xBFFF`, mas `0x8000`–`0x9FFF` é a janela
comutada da VRAM (bit 0 da porta `0x80` = 0 mostra a VRAM).
Por isso código, dados e BSS ficam **abaixo de `0x8000`**: a
principal (TLOAD, origem `0x0100`) termina o BSS em `0x5100`
e a reserva BASIC em `0x52DE`, conferidos nos `.map` do build.
A VRAM CG6 segue em `0x8000` (6 KB).

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), **bit1 CSS=0**, bit0=0 (CPU acessa
  a VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): o tabuleiro pede cor para separar de relance o
  feltro, os triângulos alternados e as peças dos dois lados.
  **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: verde é o feltro, amarelo/azul são os
  triângulos alternados, as peças do jogador são amarelas de
  borda azul e as da CPU vermelhas de borda amarela. O CSS=1
  (buff, ciano, magenta, laranja) daria feltro ciano/magenta
  e tiraria o verde do feltro e o vermelho das peças da CPU.
  Sem dúvida real entre os modos: não houve preview mock.
- Desenho **incremental**: o tabuleiro inteiro só é desenhado
  nas transições (título, início de jogo, fim, dobra aceita);
  durante a partida só as casas de origem/destino, a barra, a
  bandeja de retiradas, os dados, os valores do HUD, os
  marcadores de destino e o cursor são redesenhados. Nada de
  apagar a tela toda a cada quadro.

## Regra do projeto: modo de jogo do MC-1000

- Fita principal com `zcc +mc1000 -subtype=gaming`:
  carregamento por **TLOAD**, origem `0x0100`, entrada
  `0x0200`, página de variáveis do modo de jogo em
  `0x0100`–`0x01FF`, **reinicializada** na partida (música/
  shape desligados com `0xFF`, ganchos `MC_JOB`/`MC_JOBM`
  como `RET`, placares zerados) e placar da partida
  **espelhado** em `MC_SCOREA`/`MC_SCOREB`.
- IRQ de 368 Hz **própria** (só conta ticks); serviços da IRQ
  da ROM (música, shape, teclado) **não encadeados**. Entrada,
  som e desenho diretos no hardware.
- Leitura direta da matriz pelo AY-3-8910, reescrevendo o
  registrador de direção (reg7=`0x5C`: tom A, ruído no C, IOA
  saída, IOB entrada) a cada varredura.
- A versão BASIC (`LOAD` + `RUN`) é só reserva e **também
  exige PL48 + ROM B** (20.233 bytes, passa de 16 KB igual).

## O jogo

Gamão completo contra a CPU, partida até **5 pontos**:

- Posição inicial clássica, 15 peças por lado, 24 casas,
  barra central e bandeja de retiradas à direita. O jogador
  (amarelo) move das casas altas para a sua casa interna
  (canto inferior direito) e retira por ali; a CPU (vermelho)
  faz o caminho inverso. Quem começa alterna a cada jogo.
- Dois dados por turno; **duplos jogam quatro vezes**. Bater
  peça solta manda para a barra, e quem tem peça na barra só
  pode reentrar pela casa interna do adversário. Casa com 2+
  peças adversárias é bloqueada. Retirar (bear off) só com
  todas as peças em casa, com dado exato ou maior quando não
  há peça em casa mais alta.
- **Regra de usar os dados** vale para os dois lados: é
  obrigatório usar o máximo de dados possível e, quando só
  um dado cabe, tem de ser o maior. O jogo simplesmente não
  oferece o lance que violaria isso; sem lance nenhum, a vez
  passa com aviso na tela.
- **Cubo de dobra** (1, 2, 4, … até 64): antes de rolar, o
  jogador pode dobrar com `Q`/cima se o cubo estiver no
  centro ou com ele; a CPU aceita ou recusa pela contagem de
  pips. A CPU também oferece dobra quando está bem na frente:
  fogo aceita, baixo recusa e ela pontua o valor do cubo.
- Vitória simples vale o cubo; **gamão** (perdedor sem
  retirar nenhuma) vale 2× o cubo; **backgamão** (perdedor
  sem retirar e com peça na barra ou na casa interna do
  vencedor) vale 3×. HUD com placar, cubo, pips dos dois
  lados e dificuldade; mensagens de orientação a cada passo.
- **IA original em 3 dificuldades** (O/P no título): no
  *fácil* a CPU joga lance a lance com ruído; no *normal* e
  no *difícil* enumera todas as sequências legais dos dados
  (nas duas ordens, duplos até 4 lances, com teto de nós de
  busca) e avalia a posição final por pips, peças na
  barra/fora, casas fechadas, prime, peças soltas expostas e
  casa interna — no difícil, penalidade maior por peça solta
  e sem o ruído de variação do normal.
- Som AY original: dados rolando, escolher, mover, bater,
  retirar, cubo, erro, vitória e derrota.

## Controles

Quem começa escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1**
(linha Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1,
fogo=9). **Não misture os modos no meio da partida**: no modo
teclado `Q` sobe/dobra; no modo joystick o mesmo ponto é o
"baixo" (cancela seleção/recusa dobra).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Título: dificuldade | `O`/`P` (fácil/normal/difícil) | esquerda/direita |
| Começar | `M` ou espaço | botão de fogo |
| Rolar os dados | `M` ou espaço | botão de fogo |
| Oferecer dobra (antes de rolar) | `Q` (ou `I`) | cima |
| Mover o cursor | `O`/`P` e `Q`/`A` (fileira) | esquerda/direita/cima/baixo |
| Selecionar a peça / confirmar destino | `M` ou espaço | botão de fogo |
| Alternar entre destinos legais | `O`/`P` | esquerda/direita |
| Cancelar a seleção | `A` | baixo |
| Aceitar / recusar dobra da CPU | `M` / `A` | fogo / baixo |
| Fim de jogo: continuar | `M` ou espaço | botão de fogo |

Com a peça selecionada, os destinos legais aparecem marcados
em vermelho e a mensagem mostra com qual dado cada destino é
jogado (importa ao retirar com dado maior que o necessário).

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping"
= On**: sem ela o joystick 1 não entra na matriz e nenhum
código do jogo consegue ligá-la de dentro. O teclado virtual
funciona independentemente.

## Como carregar (MAME4droid / emulador com PL48 + ROM B)

Arquivo principal: **`backgammon.wav`** (fita em áudio; são
20 KB, o carregamento leva alguns minutos). A máquina precisa
estar configurada com **48 KB (PL48) e a ROM B** — na máquina
base de 16 KB a fita não cabe.

1. Copie `backgammon.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Inicie o MC-1000 com PL48 + ROM B até o prompt `OK`.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando)
   → **File Manager → Cassette** → selecione
   `backgammon.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, escolha a dificuldade com `O`/`P` e
   comece com **`M`** (teclado) ou com o **fogo do joystick**
   (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `backgammon-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play
  e, no prompt `OK`, digite **`RUN`**. Rebobine antes de
  qualquer nova tentativa e dê Play depois do `TLOAD`/`LOAD`.
  Também exige PL48 + ROM B.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`. Os WAV usam `--fast` (pensado para emulador); para um
MC-1000 real com PL48, gerar sem `--fast`.

## Arquivos

- `src/backgammon.c` — código-fonte completo e original
  (2.199 linhas, com o motor reaproveitado dos portes
  anteriores).
- `backgammon.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, **20.480 bytes**; BSS termina
  em `0x5100`, abaixo da janela de VRAM).
- `backgammon-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (**20.233 bytes**, BSS até `0x52DE`; também
  exige PL48 + ROM B).
- `backgammon-v1.zip` — pacote com as fitas (principal e
  reserva, WAV/CAS), este README e as prévias.
- `backgammon.map` / `backgammon-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — tabuleiro após o
  primeiro lance e tela de título, capturados nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o backgammon src/backgammon.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o backgammon-basic src/backgammon.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 48 KB da PL48 e BSS abaixo de `0x8000`.
- Smoke test em emulador Z80 genérico (sem BIOS, pilha em
  `0xBFFF` como na PL48), matriz do AY simulada impondo a
  direção do reg7 (começando com a direção errada de
  propósito) e dados forçados pelo gancho `force_dice1/2` do
  próprio jogo: **32/32 verificações** — vídeo CG6, reg7 no
  título e reescrito nas varreduras, linhas Y0/Y1/Y4/Y5/Y7,
  variáveis do modo de jogo, vetor IM1 próprio, título, `M`
  começando no modo teclado com posição inicial 15×15 e pips
  167×167, rolar 3-1, cursor com `O`/`P`/`Q`/`A`, selecionar
  e mover, bater peça solta para a barra, reentrada
  obrigatória da barra batendo, duplos com 4 dados, entrada
  bloqueada passando a vez com a CPU jogando em seguida,
  retirar as últimas peças vencendo com gamão (2 pontos),
  turno da CPU batendo a peça solta e devolvendo a vez, cubo
  aceito pela CPU (cubo 2, dono CPU) e recusado com ela muito
  atrás (jogador pontua), fogo começando no modo joystick
  com rolar/cursor/selecionar/cancelar pelo joystick.
  `preview.png` e `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita,
  cores exatas, ritmo e leitura de teclado/joystick de tela
  no MAME4droid com PL48/ROM B de verdade — é o teste do
  Marcelo. Se algo parecer errado, uma foto da tela ajuda a
  diagnosticar.

## Limitações declaradas

- Sem regra de Crawford nem Jacoby na partida a 5: o cubo
  pode ser oferecido em qualquer jogo, inclusive com um lado
  a 1 ponto do título.
- A decisão de aceitar/recusar dobra (dos dois lados, a da
  CPU por heurística de pips) é simplificada; não há cálculo
  de equity nem de chances de gamão.
- A busca da IA tem teto de nós (12.000): em duplos com
  muitas peças soltas ela pode truncar os últimos ramos em
  vez de avaliar todas as sequências. Não há tabela de
  aberturas nem avaliação de corrida pura separada.
- Desenhar o tabuleiro inteiro nas transições leva cerca de
  1,5–2 s (texto e peças em CG6 por software); durante a
  partida o desenho é incremental e imediato.
- Quem começa cada jogo alterna (jogador, CPU, jogador…),
  em vez de rolar um dado cada um para decidir a abertura.
- Sem modo dois jogadores humanos e sem desfazer lance
  (a seleção pode ser cancelada antes de confirmar).
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste da força da IA e da
  heurística do cubo depois do primeiro teste real, e regra
  de Crawford se o Marcelo quiser a partida mais fiel.
