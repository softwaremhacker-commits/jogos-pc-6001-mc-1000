# POLICE & GANG MC-1000

Conversão homebrew do clássico de perseguição urbana
(Police & Gang, ASCII, PC-6001 1983, cartucho AX-7, Mode 1)
para o **CCE MC-1000** (z88dk, alvo `+mc1000`). Implementação
**original**, escrita do zero em C recriando as regras a
partir da descrição do pedido — nenhuma ROM foi baixada e
nenhum código, desenho ou som do original foi copiado;
quarteirões, sprites e sons são originais.
Sequência 10 do conjunto **Jogos PC 6001 - MC 1000**, pedido
de Marcelo Coelho Silva em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!, Turpin): modo de jogo do MC-1000, IRQ
própria de 368 Hz só contando ticks, leitura direta da
matriz pelo AY-3-8910 (reescrevendo o registrador de direção
a cada varredura), modo de entrada escolhido por quem
começa, desenho incremental com save-under sem apagar a
tela, temporização compensada por dt (com resto guardado,
para a velocidade seguir o relógio mesmo se o quadro
demorar), página de variáveis do modo de jogo reinicializada
com placar espelhado e serviços de IRQ da ROM **não**
encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU
  à VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a perseguição pede cor para distinguir de relance
  rua, prédio, viatura, gangue e dinheiro. **CSS=0** (verde,
  amarelo, azul, vermelho) foi escolhido deliberadamente:
  azul é o asfalto das ruas à noite, amarelo são os prédios
  iluminados (com janelinhas) e os sacos de dinheiro,
  vermelho é a viatura, a luz da sirene e o perigo, verde é
  o dinheiro (cifrão dos sacos), a roupa da gangue e as
  paredes da delegacia no centro. O CSS=1 (buff, ciano,
  magenta, laranja) foi descartado: tiraria o azul do asfalto
  e o verde do dinheiro, e daria prédios magenta.
- O quarteirão (16×22 casas de 8×8) é desenhado uma vez por
  fase, por sequências da mesma cor; dentro da fase, só as
  entidades que mudam são apagadas e redesenhadas, com
  **save-under** (os bytes da VRAM sob cada sprite são
  guardados antes de desenhar e restaurados ao apagar) —
  nada de apagar a tela toda a cada quadro.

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
  tecla pendente, placares zerados — e **espelha o placar**
  em `MC_SCOREA`/`MC_SCOREB` (pontos/10, saturado em 255).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio
  do quadro. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **Quarteirão urbano** de prédios amarelos e ruas azuis, com
  a **delegacia no centro** e **6 sacos de dinheiro**
  espalhados pelas ruas. A viatura sai ao lado da delegacia
  e **prende cada integrante da gangue encostando nele**
  (**+300 pontos**); o HUD mostra pontos, fase, tempo,
  vidas, presos/total e sacos roubados/apreendidos (`$`).
- **A gangue foge da viatura e coleta os sacos**: a IA usa
  busca em largura a partir da viatura — cada integrante
  sobe o gradiente de distância (foge) e ao mesmo tempo é
  atraído pelo saco mais próximo, com um pouco de acaso para
  não andarem em fila; fugir pesa mais que o saco, então
  encurralado ele larga o dinheiro. **Saco roubado tira 100
  pontos** e, **se roubarem 4 sacos, escapam com o lucro**:
  perde uma vida e a fase recomeça.
- A viatura também pode **apreender os sacos** passando por
  cima deles antes (**+100 pontos**), tirando o dinheiro do
  alcance da gangue — às vezes vale mais correr para o saco
  que para o ladrão.
- **Sirene/turbo**: segurar o fogo liga a sirene (dois tons
  alternados no AY, luz piscando na viatura) e a viatura
  anda bem mais rápido (2,15 px/passo contra 1,5). É o jeito
  de encurralar quem está fugindo pelo outro lado do
  quarteirão.
- **Prender toda a gangue avança a fase**: são 3 desenhos de
  quarteirão que se repetem, com **mais integrantes** (2 na
  fase 1, 3 na fase 2, 4 da fase 3 em diante) e **mais
  velocidade** a cada fase.
- **Relógio de 99 segundos por fase**: ao completar, o tempo
  restante vira **bônus de 10 pontos por segundo**; se o
  tempo acabar, a gangue escapa e perde uma vida. Começa com
  **3 vidas** e ganha **vida extra a cada 5000 pontos**
  (máximo 5). Recorde guardado enquanto o programa estiver
  ligado; telas de título e de fim de jogo.
- Som AY original: apreender saco, prender, sirene de dois
  tons, roubo, fuga, fase completa e vida extra.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1,
fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Dirigir a viatura | `Q`/`A` cima/baixo, `O`/`P` lados (ou `I`/`Y`/`1`) | direções (ou `I`/`Y`/`1`) |
| Sirene/turbo (segurar) | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

A direção pedida fica guardada e a curva é feita ao chegar
no cruzamento, como nos clássicos de labirinto. Não misture
os modos no meio da partida: no modo teclado, `Q` sobe; no
modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da
máquina/DIP switches do MAME a opção **"JOYSTICK A (P1)
keyboard mapping" = On**: sem ela o joystick 1 não entra na
matriz e nenhum código do jogo consegue ligá-la de dentro. O
teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`police-gang.wav`** (fita em áudio; o
jogo tem quase 15 KB, então o carregamento leva alguns
minutos).

1. Copie `police-gang.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina
   rodando) → **File Manager → Cassette** → selecione
   `police-gang.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `police-gang-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play
  e, no prompt `OK`, digite **`RUN`**. Rebobine antes de
  qualquer nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/police-gang.c` — código-fonte completo e original
  (1.768 linhas, com o motor reaproveitado dos portes
  anteriores).
- `police-gang.bin` / `police-gang.cas` / `police-gang.wav` —
  principal (modo de jogo/TLOAD, origem `0x0100`, 14.490
  bytes; BSS termina em `0x399A`, folga de 1.637 bytes até
  `0x3FFF` nos 16 KB da máquina base).
- `police-gang-basic.bin` / `.cas` / `.wav` — reserva `LOAD`
  + `RUN` (14.243 bytes).
- `police-gang.map` / `police-gang-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local
  do projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `police-gang-v1.zip` — pacote com todos os arquivos acima.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o police-gang src/police-gang.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o police-gang-basic src/police-gang.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do
  AY simulada impondo a direção do reg7 (começando com a
  direção errada de propósito): **23/23 verificações** —
  vídeo CG6 com CSS=0, reg7 no título e reescrito nas
  varreduras, linhas Y0/Y1/Y4/Y5/Y7, variáveis do modo de
  jogo, vetor IM1 próprio, título, `M` começando no modo
  teclado com fase 1/3 vidas/2 integrantes soltos, quarteirão
  desenhado nas 4 cores, `A` descendo e `Q` subindo sem
  cancelar, sirene/turbo acelerando a viatura (30 px contra
  13 px no mesmo tempo), apreender o saco (+100), prender
  encostando (+300), gangue roubando o saco (−100), o 4º
  saco roubado custando uma vida e reiniciando a fase,
  prender o último avançando para a fase 2 com bônus de
  tempo e 3 integrantes, e fogo começando no modo joystick
  com baixo movendo e fogo ligando a sirene/turbo.
  `preview.png` e `preview-title.png` saíram daí.
- Os 3 desenhos de quarteirão foram conferidos fora do jogo
  por busca em largura: todas as ruas, sacos e esconderijos
  são alcançáveis a partir da delegacia.
- **Não provado pelo smoke test:** carregamento da fita,
  cores exatas, ritmo/velocidade e leitura de
  teclado/joystick de tela no MAME4droid de verdade — é o
  teste do Marcelo. Se algo parecer errado, uma foto da tela
  ajuda a diagnosticar.

## Limitações declaradas

- **3 desenhos de quarteirão** originais que se repetem nas
  fases seguintes (a dificuldade sobe por número e
  velocidade da gangue); o original varia mais as telas.
- A prisão é por contato direto, sem animação de algemas nem
  de levar o preso à delegacia; integrante preso some da
  fase. Não há tiros, barreiras nem segundo jogador/viatura.
- A gangue foge pelo gradiente de distância com atração
  pelos sacos e um pouco de acaso; não há rotas de fuga
  planejadas nem esconderijos que a protejam da viatura.
- A sirene/turbo não tem limite de uso nem custo — segurar o
  fogo o tempo todo é viável, só deixa a perseguição mais
  difícil de controlar nas curvas.
- Sem música de fundo; os efeitos são originais e simples.
  O desenho da cena entre fases leva cerca de um segundo.
- O WAV usa `--fast` (pensado para emulador); para um
  MC-1000 real, gerar sem `--fast`.
- Próximos passos naturais: mais desenhos de quarteirão,
  ajuste fino de velocidade da gangue e do turbo depois do
  primeiro teste real.
