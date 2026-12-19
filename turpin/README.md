# TURPIN MC-1000

Conversão homebrew do clássico labirinto da tartaruga
(Turpin, Konami, PC-6001 1982, versão de Turtles) para o
**CCE MC-1000** (z88dk, alvo `+mc1000`). Implementação
**original**, escrita do zero em C recriando as regras e as
telas a partir de descrições públicas — nenhuma ROM foi
baixada e nenhum código, desenho ou som do original foi
copiado; labirintos, sprites e sons são originais.
Sequência 01 do conjunto **Jogos PC 6001 - MC 1000**, pedido
de Marcelo Coelho Silva em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa,
desenho incremental com save-under sem apagar a tela,
temporização compensada por dt (com resto guardado, para a
velocidade seguir o relógio mesmo se o quadro demorar),
página de variáveis do modo de jogo reinicializada com
placar espelhado e serviços de IRQ da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU
  à VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): o labirinto pede cor para distinguir de relance
  cerca, corredor, casa, ovos e perigo. **CSS=0** (verde,
  amarelo, azul, vermelho) foi escolhido deliberadamente:
  verde é a tartaruga-mãe e as cercas do labirinto, azul é a
  água dos corredores, amarelo são os ovos com "?", a casa e
  os detalhes, vermelho são os besouros, a bomba, o telhado
  e os avisos. O CSS=1 (buff, ciano, magenta, laranja) foi
  descartado: tiraria o verde da tartaruga e daria água
  magenta.
- O labirinto (16×22 casas de 8×8) é desenhado uma vez por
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

- **Labirinto** de cercas verdes e corredores de água, com a
  **casa no centro** e **6 ovos/pontos de interrogação**
  espalhados. A tartaruga-mãe encosta num ovo, o filhote
  nasce e sobe nas costas dela (**+50 pontos**); levando-o
  até junto da casa, ele é entregue (**+300 pontos**), um de
  cada vez. O HUD mostra pontos, fase, tempo, vidas e
  filhotes entregues.
- **Besouros perseguem a mãe** pelo labirinto (descem o
  gradiente de distância até ela, com um pouco de acaso para
  não andarem em fila). **Contato perde uma vida**; a mãe
  renasce ao lado da casa, piscando invulnerável por alguns
  segundos, e o filhote que ela carregava volta ao ovo.
- **Bombas**: o fogo deixa uma bomba no caminho (máximo 2
  ativas). O pavio dura ~2,7 s, piscando no fim, e a
  explosão atinge a casa da bomba e as vizinhas em cruz:
  **besouro no raio morre (+100 pontos)** e renasce num canto
  depois de ~6 s — **e a mãe também morre se ficar no raio**,
  então deixe a bomba e saia de perto.
- **Completar os 6 filhotes avança a fase**: são 3 desenhos
  de labirinto que se repetem, com **mais besouros**
  (2 na fase 1, 3 na fase 2, 4 da fase 3 em diante) e **mais
  velocidade** a cada fase; carregando um filhote, os
  besouros farejam e andam um pouco mais rápido.
- **Relógio de 99 segundos por fase**: ao completar, o tempo
  restante vira **bônus de 10 pontos por segundo**; se o
  tempo acabar, perde uma vida. Começa com **3 vidas** e
  ganha **vida extra a cada 5000 pontos** (máximo 5).
  Recorde guardado enquanto o programa estiver ligado;
  telas de título e de fim de jogo.
- Som AY original: pegar filhote, entregar, deixar bomba,
  explosão (ruído), morte, fase completa e vida extra.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1,
fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover a mãe | `Q`/`A` cima/baixo, `O`/`P` lados (ou `I`/`Y`/`1`) | direções (ou `I`/`Y`/`1`) |
| Deixar bomba | `M` ou espaço | botão de fogo (ou `9`) |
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

Arquivo principal: **`turpin.wav`** (fita em áudio; o jogo
tem quase 16 KB, então o carregamento leva alguns minutos).

1. Copie `turpin.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina
   rodando) → **File Manager → Cassette** → selecione
   `turpin.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `turpin-basic.wav`, monte
  do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/turpin.c` — código-fonte completo e original (1.880
  linhas, com o motor reaproveitado dos portes anteriores).
- `turpin.bin` / `turpin.cas` / `turpin.wav` — principal
  (modo de jogo/TLOAD, origem `0x0100`, 15.893 bytes; BSS
  termina em `0x3F15`, folga de 235 bytes até `0x3FFF` nos
  16 KB da máquina base).
- `turpin-basic.bin` / `.cas` / `.wav` — reserva `LOAD` +
  `RUN` (15.646 bytes; como nos portes anteriores, a reserva
  BASIC termina acima de `0x3FFF` — a versão de referência
  para a máquina base de 16 KB é a gaming/TLOAD).
- `turpin.map` / `turpin-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local
  do projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `turpin-v1.zip` — pacote com todos os arquivos acima.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o turpin src/turpin.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o turpin-basic src/turpin.c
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
  teclado com fase 1/3 vidas/0 de 6 filhotes/2 besouros,
  labirinto desenhado nas 4 cores, `A` descendo e `Q`
  subindo sem cancelar, pegar o filhote do ovo (+50),
  entregar na casa (+300), fogo deixando bomba, explosão
  matando o besouro (+100) sem ferir a mãe longe do raio,
  contato com besouro perdendo vida e renascendo, entregar
  o 6º filhote avançando para a fase 2 com bônus de tempo e
  3 besouros, e fogo começando no modo joystick com baixo
  movendo e fogo deixando bomba. `preview.png` e
  `preview-title.png` saíram daí.
- Os 3 desenhos de labirinto foram conferidos fora do jogo
  por busca em largura: todos os corredores, ovos e cantos
  de nascimento são alcançáveis a partir da casa.
- **Não provado pelo smoke test:** carregamento da fita,
  cores exatas, ritmo/velocidade e leitura de
  teclado/joystick de tela no MAME4droid de verdade — é o
  teste do Marcelo. Se algo parecer errado, uma foto da tela
  ajuda a diagnosticar.

## Limitações declaradas

- **3 desenhos de labirinto** originais que se repetem nas
  fases seguintes (a dificuldade sobe por número e
  velocidade dos besouros); o original varia mais as salas.
- A mãe carrega **um filhote de cada vez** e a entrega é por
  encostar na vizinhança da casa; não há a animação de o
  filhote entrar andando.
- A explosão é em cruz de 1 casa e também mata a mãe no
  raio; besouros mortos renascem sempre nos mesmos cantos.
- Os besouros perseguem pelo gradiente de distância com
  acaso; não há os padrões de personalidade distintos de
  outros jogos de labirinto, nem itens bônus além dos ovos.
- Sem música de fundo; os efeitos são originais e simples.
  O desenho da cena entre fases leva cerca de um segundo.
- O WAV usa `--fast` (pensado para emulador); para um
  MC-1000 real, gerar sem `--fast`.
- Próximos passos naturais: mais desenhos de labirinto,
  ajuste fino de velocidade dos besouros e do pavio depois
  do primeiro teste real.
