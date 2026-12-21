# BOOTSKELL MC-1000 (PC-6001, homebrew Inufuto, 32 KB)

> **EXIGE ROM B + expansão PL48 (48 KB de RAM).** Não roda no
> MC-1000 base de 16 KB nem só com a ROM A: o binário passa de
> 16 KB de propósito (32 labirintos, sprites e música), dentro
> dos 48 KB da PL48 e abaixo da janela da VRAM. Conjunto
> **PC 6001 - PL48 + MC 1000**, pedido de Marcelo Coelho Silva
> em 2026-12-18. Não publicado ainda.

Conversão homebrew de **Bootskell** (Inufuto; versão NEC
PC-6001 de 32 KB), recriada do zero em C para o **CCE MC-1000**
(z88dk, alvo `+mc1000`). É uma implementação **original** das
regras publicamente descritas — clone de Pengo em labirinto de
blocos de gelo: chutar blocos para esmagar os fantasmas roxos,
que também empurram e quebram blocos, com limite de tempo por
nível e muitos níveis. Nenhuma ROM foi baixada e nenhum código,
desenho ou som do original foi copiado: labirintos, sprites,
música e sons são originais, feitos para o hardware do MC-1000.

**Crédito: Preparado por Marcelo Coelho Silva.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Canyon Climber): modo de jogo do MC-1000, IRQ própria
de 368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental (cena só na transição; entidade apagada por
retângulo + células não vazias redesenhadas) e temporização
compensada por dt.

## Memória (PL48)

RAM de `0x0000` a `0xBFFF`, mas `0x8000`–`0x9FFF` é a janela
comutada da VRAM (bit 0 da porta `0x80` = 0 mostra a VRAM).
Código, dados e BSS ficam **abaixo de `0x8000`**: a principal
(TLOAD, origem `0x0100`) termina o BSS em `0x6CEC` e a reserva
BASIC em `0x6ECA` (conferido nos `.map`). Tamanhos exatos na
seção Arquivos.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x9A`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), **bit1 CSS=1**, bit0=0 (acesso da
  CPU à VRAM).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): bloco, fantasma, gema, ovo e herói precisam se
  separar de relance pela cor. **CSS=1** (buff, ciano, magenta,
  laranja) foi escolhido deliberadamente: ciano é o gelo e o
  chão, buff são os blocos e o esqueleto, magenta são os
  fantasmas roxos e as paredes, laranja são as botas, as gemas
  e o perigo. O CSS=0 (verde, amarelo, azul, vermelho) não tem
  o roxo dos fantasmas nem o buff do esqueleto.
- Sem dúvida real de modo: CG6/CSS=1 é claramente o certo para
  esta cena, então não foi feito preview mock de RG6.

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
  são encadeados**. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização. Também exige PL48.

## O jogo

- **32 labirintos** originais (grade 12×16) que se repetem em
  ciclo, cada volta mais rápida e com mais fantasmas de
  reserva. Cartão de abertura de cada nível com nome próprio.
- **Chutar bloco:** andar contra um bloco de gelo (ou apertar
  fogo virado para ele) o faz **deslizar** até bater em parede
  ou outro bloco, **esmagando fantasmas** no caminho (100
  pontos, o segundo no mesmo deslize 200, o terceiro 300...).
  Se o bloco já estiver encostado em algo, ele **quebra**
  (10 pontos).
- **Fantasmas** (3 tipos: roxo perseguidor, laranja quebrador,
  buff empurrador) perseguem, vagueiam, **quebram blocos**
  (tremendo antes) e **empurram blocos que deslizam e podem
  esmagar você**. Encostar num fantasma perde vida.
- **Ovos** dentro de alguns blocos: a reserva de fantasmas
  nasce deles (quebrar um ovo também faz nascer um). O nível
  só termina quando vivos + reserva acabam. HUD mostra pontos,
  nível, **tempo (99 s)**, fantasmas restantes e vidas.
- **3 gemas laranja** por nível: são indestrutíveis, deslizam
  como bloco e, **alinhadas as três** em linha ou coluna, dão
  **bônus de 1000 pontos** (uma vez por nível).
- **Empurrar a parede** atordoa por alguns segundos os
  fantasmas encostados nela (+50). Fantasma atordoado não mata.
- **3 vidas**, vida extra a cada 10000 pontos. Perde vida por
  contato, por bloco empurrado por fantasma ou por **tempo
  esgotado**. Vencer o nível paga 200 + 10 por segundo restante.
  Recorde guardado enquanto o programa estiver ligado.
- Som AY original: efeitos no canal A, ruído no C e **música
  original no canal B** (melodia de 64 passos).

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover | `O`/`P` lados, `Q` cima, `A` baixo | direções |
| Chutar bloco | andar contra ele, ou `M`/espaço virado para ele | andar contra ele, ou fogo virado para ele |
| Empurrar parede | andar contra ela / `M` virado para ela | idem com fogo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar (ROM B + PL48)

Arquivo principal: **`bootskell.wav`** (fita em áudio, gerada
com **`--fast`**, declarado: carga rápida em emulador; para
hardware real, recompilar sem `-Cz--fast`). Com a PL48 conectada
e a ROM B ativa:

1. Copie `bootskell.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `bootskell.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar
   (o jogo tem ~27 KB, leva alguns minutos).
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `bootskell-basic.wav`, monte
  do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/bootskell.c` — código-fonte completo e original
  (~2.700 linhas, com o motor reaproveitado dos portes
  anteriores e os 32 labirintos).
- `bootskell.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`): **27.628 / 27.639 /
  11.653.972 bytes**; BSS termina em `0x6CEC` (abaixo da VRAM,
  acima dos 16 KB da máquina base: exige PL48).
- `bootskell-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN`: **27.381 / 27.392 / 11.555.848 bytes**;
  BSS termina em `0x6ECA`.
- `bootskell-v1.zip` — pacote v1 com as duas fitas WAV/CAS,
  fonte, README, previews e smoke test.
- `bootskell.map` / `bootskell-basic.map` — símbolos do build
  (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o bootskell src/bootskell.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o bootskell-basic src/bootskell.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 48 KB da PL48 e BSS abaixo de `0x8000`.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada com direção imposta: **29/29 verificações** — vídeo
  CG6/CSS=1, reg7 reescrito, página do modo de jogo, título,
  início por `M` e por fogo, movimento nas 4 direções nos dois
  modos, chute que desliza e esmaga (+100) e para antes da
  parede, quebra de bloco encostado (+10), gema que não quebra,
  bônus de 3 gemas (+1000), fantasma quebrador, parede que
  atordoa (+50), morte por contato e por tempo, vitória de
  nível com bônus, game over e recomeço.

## Limites conhecidos

- Não testado ainda no MAME4droid nem em hardware real com
  PL48: carga da fita `--fast`, cores exatas, ritmo e leitura
  do teclado/joystick só se confirmam no aparelho.
- O desenho roda a ~12 quadros/s no emulador genérico; o
  movimento é compensado por dt, então a velocidade é a certa,
  mas a animação anda aos saltos. A cena de transição (título,
  abertura de nível) leva cerca de um segundo para desenhar.
- Os 32 labirintos são originais, não os do original; depois
  deles o ciclo repete mais rápido. Não há 2 jogadores nem
  placar salvo em disco/SD.
