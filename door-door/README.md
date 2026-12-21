# DOOR DOOR MC-1000

Conversão homebrew do clássico de quebra-cabeça e plataformas
**Door Door** (Enix, 1983; versão NEC PC-6001 Mode 2/32 KB),
recriada do zero em C para o **CCE MC-1000** (z88dk, alvo
`+mc1000`). É uma implementação **original** das regras
publicamente descritas do jogo — Chun corre pelas plataformas
e escadas de uma tela e prende os alienígenas atrás de portas
de correr: abre a porta passando pelo lado da maçaneta, atrai
os bichos para dentro e fecha antes que saiam. Nenhuma ROM foi
baixada e nenhum código, desenho ou som do original foi
copiado: as 40 fases, os sprites e os sons são originais,
feitos para o hardware do MC-1000. Conjunto
**PC 6001 - PL48 + MC 1000**, pedido de Marcelo Coelho Silva
em 2026-12-18.

**Crédito: Preparado por Marcelo Coelho Silva.**

## Exige ROM B + expansão PL48 (48 KB)

Este jogo **não roda na máquina base de 16 KB**: o binário
principal tem **22.386 bytes** (código + tabelas das 40 fases)
e o BSS termina em **`0x5872`**, acima dos 16 KB e dentro da
RAM da **PL48** (`0x4000`–`0xBFFF`), mas abaixo da janela de
VRAM (`0x8000`). É para usar com a **ROM B incorporada na
PL48 conectada** (sempre 48 KB, sem guarda de 16 KB); a
variante BASIC de reserva também exige a PL48 (22.139 bytes,
BSS até `0x5A50`). Sobram cerca de 10 KB até a janela de VRAM
e toda a RAM da PL48 acima dela para pilha e sistema.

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
  2 cores): a cena pede cor para separar de relance parede,
  plataforma, escada, porta e alienígena. **CSS=0** (verde,
  amarelo, azul, vermelho) foi escolhido deliberadamente: azul
  é a parede de fundo, amarelo são as plataformas e os
  batentes das portas, vermelho são as folhas das portas e
  dois dos alienígenas, verde são as escadas, as maçanetas e
  outro alienígena (o quarto é amarelo). O CSS=1 (buff, ciano,
  magenta, laranja) foi descartado: a parede ficaria magenta e
  não haveria o verde das escadas nem o azul do fundo. Não
  houve dúvida real CG6×RG6: sem cor, porta aberta, maçaneta e
  escada se confundiriam em 2 cores.
- A cena é desenhada uma vez por fase, na transição. Dentro da
  fase, só as entidades que mudam (herói, alienígenas, doce)
  são apagadas e redesenhadas, com **save-under** (os bytes da
  VRAM sob cada sprite são guardados antes de desenhar e
  restaurados ao apagar), e a porta só é repintada quando a
  folha corre ou o estado muda — nada de apagar a tela toda a
  cada quadro.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/100, pois o placar passa de
  255 dezenas).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio
  do quadro. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização, e também exige a PL48.

## O jogo

- **40 fases originais** de tela única (5 andares de
  plataformas ligados por escadas, 2 a 5 portas por fase),
  que se repetem em ciclo, cada volta um **nível** mais
  rápido. O número de alienígenas sobe de 2 a 6 ao longo das
  fases, e bombas/pregos aparecem da fase 5 em diante.
- **A porta é a arma:** passe por ela **pelo lado da maçaneta
  verde** para abrir (maçaneta à esquerda = abre andando para
  a direita; à direita = abre andando para a esquerda; dos
  dois lados = abre dos dois, e vira de um lado só depois da
  primeira abertura). Os alienígenas só **entram** na porta
  bem aberta andando no **sentido contrário ao da abertura**;
  lá dentro ficam alguns segundos (olhos amarelos na porta) e
  saem pelo outro lado se você não fechar. Passe de volta no
  sentido contrário para **fechar**: com bicho dentro, a porta
  fica **selada para sempre** (X verde) e os presos contam
  para vencer a fase; vazia, ela volta a poder abrir. Prender
  todos os alienígenas da fase avança para a próxima — gaste
  as portas com juízo, porque porta selada não reabre.
- **Quatro tipos de alienígena**, com perseguição
  determinística: dois **diretos** (vermelho dentuço e verde
  alto) pegam o caminho mais curto até você, inclusive pelas
  escadas; o **amarelo de orelhas** prefere a escada longe de
  você (caminho torto); o **vermelho saltador** **pula junto
  quando você pula** — não tente pular por cima dele. Os
  outros três dá para pular por cima. Encostar em qualquer um
  mata. O **último alienígena da fase acelera**.
- **Pontos:** prender 1/2/3/4/5/6 de uma vez numa porta vale
  **100/500/1.000/3.000/5.000/10.000** — juntar vários na
  mesma porta é o caminho dos recordes. **Doces** aparecem e
  somem na tela valendo os mesmos valores (o de 10.000 é
  raro). **Vida extra aos 10.000 pontos** e a cada 20.000
  depois disso.
- **3 vidas.** Perde vida ao encostar num alienígena, numa
  **bomba** ou num **prego**, ou ao **cair num vão** do andar
  de baixo (fases com plataforma inferior curta). Ao morrer, a
  fase recomeça do zero: os já presos voltam e as portas
  seladas reabrem, como no original. Recorde guardado
  enquanto o programa estiver ligado; telas de título e fim
  de jogo. O HUD mostra pontos, vidas, fase, quantos restam e
  nível.
- Som AY original: pulo, porta abrindo/fechando, alienígena
  entrando, prender, doce, morte e fanfarra da fase vencida.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Correr esquerda/direita (abre/fecha porta ao passar) | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Subir escada | `Q` (ou `I`) sobre a escada | cima sobre a escada |
| Descer escada | `A` sobre a escada | baixo sobre a escada |
| Pular | `Q`/`I` fora da escada, `M` ou espaço | cima fora da escada ou botão de fogo |
| Pular da escada | `M` ou espaço na escada | botão de fogo na escada |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe/pula; no modo joystick, o mesmo ponto elétrico é o
"baixo".

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping"
= On**: sem ela o joystick 1 não entra na matriz e nenhum
código do jogo consegue ligá-la de dentro. O teclado virtual
funciona independentemente.

## Como carregar

**Pré-requisito: ROM B + expansão PL48 (48 KB) conectada.**
Sem a PL48 o programa não cabe na memória.

Arquivo principal: **`door-door.wav`** (fita em áudio; o jogo
tem 22 KB, então o carregamento leva alguns minutos).

1. Copie `door-door.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip` — ou para a pasta de fitas do EMU1000 com a
   PL48 ligada e a ROM B selecionada.
2. Abra o emulador e inicie o **MC-1000 com PL48/ROM B** até o
   prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando)
   → **File Manager → Cassette** → selecione `door-door.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `door-door-basic.wav`, monte
  do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`. Também
  exige a PL48.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/door-door.c` — código-fonte completo e original
  (2.376 linhas, com o motor reaproveitado dos portes
  anteriores e as tabelas das 40 fases).
- `door-door.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, **22.386 bytes**; BSS termina
  em `0x5872` — **exige ROM B + PL48**, não cabe nos 16 KB da
  máquina base).
- `door-door-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (22.139 bytes, BSS até `0x5A50`; também
  exige a PL48).
- `door-door-v1.zip` — pacote com o WAV principal
  (`door-door.wav`).
- `door-door.map` / `door-door-basic.map` — símbolos do build
  (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico
  (precisa dos pacotes `z80` e `pillow` do Python).
- `preview.png` / `preview-title.png` — telas do jogo (fase 9,
  porta aberta com alienígena dentro) e do título capturadas
  nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o door-door src/door-door.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o door-door-basic src/door-door.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanho da principal
  conferido contra a PL48 (passa dos 16 KB, BSS `0x5872`
  abaixo da janela de VRAM `0x8000`).
- Smoke test em emulador Z80 genérico (sem BIOS, pilha na RAM
  da PL48), matriz do AY simulada impondo a direção do reg7
  (começando com a direção errada de propósito): **28/28
  verificações** — vídeo CG6, reg7 no título e reescrito nas
  varreduras, linhas Y0/Y1/Y4/Y5/Y7, variáveis do modo de
  jogo, vetor IM1 próprio, binário acima de 16 KB com BSS na
  faixa da PL48, título, `M` começando no modo teclado com
  0 pontos/3 vidas/fase 1, `P` correndo, `Q` pulando sem
  cancelar e voltando ao chão, escada subindo ao andar de
  cima, porta abrindo pelo lado da maçaneta, alienígena
  entrando no sentido contrário perseguindo o herói, fechar
  prendendo com pontos, porta selada e avanço de fase, doce
  pontuando e vida extra ao cruzar 10.000, alienígena e bomba
  matando com a fase recomeçando, game over e recomeço, fogo
  começando no modo joystick com direita/cima/baixo
  funcionando. `preview.png` e `preview-title.png` saíram
  daí (a prévia do jogo guarda o melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita,
  cores exatas, ritmo/velocidade e leitura de
  teclado/joystick de tela no MAME4droid/EMU1000 com a PL48
  de verdade — é o teste do Marcelo. Se algo parecer errado,
  uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- As 40 fases são **criações originais** no espírito do
  clássico (5 andares, escadas, 2–5 portas), não cópias dos
  traçados do PC-6001; a ordem de dificuldade é própria.
- A perseguição dos alienígenas é determinística e simplificada
  em relação ao original: os diretos escolhem a escada mais
  perto deles, o de caminho torto a mais longe do herói e o
  saltador pula quando o herói pula; não há o ajuste fino de
  rotas do original nem as colunas de teletransporte com
  setas de algumas fases clássicas.
- O alienígena fica cerca de 3,5 segundos dentro da porta
  antes de sair pelo outro lado; o último da fase acelera,
  mas sem passar da velocidade do herói.
- Cair de um andar para outro mais baixo não machuca; só o
  vão do andar de baixo, os alienígenas, as bombas e os
  pregos tiram vida. Alienígena que cai num vão reaparece no
  andar de cima.
- Sem bônus de tempo e sem dois jogadores; o placar é portas
  seladas + doces, com vida extra aos 10.000 e a cada 20.000.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade dos
  alienígenas e do tempo dentro da porta depois do primeiro
  teste real, e fases desenhadas à mão se o Marcelo quiser
  trocar alguma das geradas por tabela.
