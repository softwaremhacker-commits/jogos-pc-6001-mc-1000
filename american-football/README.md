# AMERICAN FOOTBALL MC-1000

Sequência 09 do conjunto **Jogos PC 6001 - MC 1000**, inspirada no
*American Football* (AX-4, ASCII, 1982, PC-6001 Mode 1), recriada
para o **CCE MC-1000** em C (z88dk, alvo `+mc1000`).
**Implementação original, escrita do zero**: nenhum código, gráfico
ou som do original foi copiado; regras simplificadas, desenhos e
sons são novos, feitos para o hardware do MC-1000. Texto do jogo em
inglês/ASCII.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de 368 Hz
só contando ticks com compensação por `dt`, leitura direta da
matriz pelo AY-3-8910 (registrador de direção reescrito a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental com save-under, página de variáveis do modo de jogo
reinicializada com placar espelhado e serviços de IRQ da ROM **não**
encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui**: o campo é vertical (128×192 casa com
  as 100 jardas mais as duas end zones) e pede cor para separar
  gramado, linhas e times de relance. **CSS=0** (verde, amarelo,
  azul, vermelho) foi escolhido deliberadamente: verde é o
  gramado, amarelo são linhas de jarda, hash marks, traves e
  capacetes, azul é o seu time e a sua end zone, vermelho é a CPU,
  a end zone dela e a linha de first down. O CSS=1 (buff, ciano,
  magenta, laranja) foi descartado: tiraria o verde do gramado, a
  cor principal da cena.
- O campo é desenhado uma vez por fase (escolha de jogada, snap,
  mensagem). Durante a jogada, só jogadores e bola são apagados e
  redesenhados, com **save-under** (bytes da VRAM sob cada sprite
  guardados antes de desenhar e restaurados ao apagar) — nada de
  apagar a tela toda a cada quadro. Como desenhar 11 jogadores é
  lento, a lógica roda vários passos por quadro desenhado
  (compensação por `dt`, até 5), mantendo a velocidade do jogo.

## Regra do projeto: modo de jogo do MC-1000

- A fita principal é compilada com `zcc +mc1000 -subtype=gaming`
  (startup=2): carregamento por **TLOAD**, origem `0x0100`,
  entrada em `0x0200`, página de variáveis de sistema do modo de
  jogo em `0x0100`–`0x01FF`.
- Na partida, o jogo **reinicializa essa página** nos valores
  seguros (música/shape desligados com `0xFF`, ganchos
  `MC_JOB`/`MC_JOBM` como `RET`, `MC_KEY0` sem tecla pendente) e
  **espelha o placar** em `MC_SCOREA`/`MC_SCOREB` (pontos de YOU e
  da CPU).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não são
  encadeados**. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo (regras simplificadas)

Você é o time **azul** e ataca para cima, rumo à end zone vermelha
da CPU. O HUD mostra placar, quarto, relógio, posse, descida,
jardas para o first down (`TO GO`) e jardas até o gol (`GOAL`). A
linha amarela grossa é a linha de scrimmage; a vermelha, a do
first down.

- **Escolha a jogada** no menu: `RUN` (corrida), `PASS` (passe) ou
  `KICK` (chute). Avance **10 jardas em 4 descidas** para renovar
  as descidas; não conseguiu, é **turnover on downs** e a bola
  passa para a CPU no mesmo ponto.
- **RUN**: você controla o corredor e desvia dos 6 defensores
  vermelhos. Ser derrubado (tackle), sair pela lateral ou chegar à
  end zone encerra a jogada.
- **PASS**: o quarterback pode se mover no pocket; aperte a ação
  para lançar para o recebedor aberto, que corre a rota campo
  acima. Recepção vira corrida com o recebedor; passe incompleto
  não ganha jardas; defensor colado no ponto da recepção pode
  **interceptar**. Demorar para lançar rende sack (perda de
  jardas).
- **KICK**: dentro do alcance (a partir da jarda 58) é tentativa
  de **field goal** — a chance cai com a distância; fora dele, é
  **punt** de 42 jardas (touchback se passar da end zone).
- **Pontos**: **touchdown 7** (ponto extra automático), **field
  goal 3**, **safety 2** (derrubado na própria end zone). Depois
  de pontuar, a bola vai para o outro time na jarda 25 dele.
- **Defesa**: na posse da CPU, ela escolhe corrida, passe ou chute
  (na 4ª descida chuta, salvo 2 jardas ou menos no meio-campo) e
  você controla o defensor azul marcado com a faixa amarela no
  capacete — encoste no corredor para o tackle. Os outros 5
  defensores perseguem sozinhos.
- **Relógio e quartos**: 4 quartos de **2:00**; o relógio corre
  durante a jogada e cada huddle consome **12 segundos** no snap.
  No intervalo, o kickoff é da CPU. Empate no fim do 4º quarto vai
  para **prorrogação de morte súbita** (1:00, primeiro que pontua
  vence; se ninguém pontuar, empate).
- Sons AY originais: snap/lançamento, pontos, tackle, turnover,
  chute, torcida e vitória.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Menu: escolher jogada | `Q`/`A` | cima/baixo |
| Menu: confirmar (snap) | `M` ou espaço | botão de fogo |
| Correr / mover defensor | `O`/`P` lados, `Q` cima, `A` baixo | direções |
| Lançar o passe | `M` ou espaço | botão de fogo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**. O teclado
virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`american-football.wav`** (fita em áudio; o
jogo tem quase 16 KB, então o carregamento leva alguns minutos).

1. Copie `american-football.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione
   `american-football.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica parada
   enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar. A
   tela de título leva um ou dois segundos para se desenhar.
7. Na tela de título, comece com **`M`** (teclado) ou com o **fogo
   do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `american-football-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/american-football.c` — código-fonte completo e original
  (~1725 linhas, com o motor reaproveitado dos portes anteriores).
- `american-football.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, **15.990 bytes**; BSS termina em
  `0x3F76`, folga de 138 bytes até `0x3FFF` nos 16 KB da máquina
  base).
- `american-football-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (**15.743 bytes**).
- `american-football.map` / `american-football-basic.map` —
  símbolos do build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se existir;
  senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do título
  capturadas nesse teste.
- `american-football-v1.zip` — pacote com fontes, fitas, prévias e
  este README.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o american-football src/american-football.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o american-football-basic src/american-football.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos contra
  os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **29/29 verificações** — vídeo CG6, reg7
  no título e reescrito nas varreduras, linhas Y0/Y1/Y4/Y5/Y7,
  variáveis do modo de jogo, vetor IM1 próprio, título sobre o
  campo, `M` começando com sua bola na 25 (1ª para 10, Q1 2:00),
  snap da corrida consumindo o huddle, `Q` correndo campo acima,
  touchdown valendo 7 com placar espelhado, posse passando para a
  CPU com seu defensor controlável e o corredor dela descendo,
  menu escolhendo `PASS`, rota do recebedor, lançamento resolvendo
  a jogada, menu chegando em `KICK`, field goal valendo 3,
  turnover on downs na 4ª descida, first down avançando a bola,
  relógio virando o quarto e fogo do joystick começando e subindo.
  `preview.png` (melhor quadro de uma janela) e
  `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo parecer
  errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **Times reduzidos**: 5 no ataque (corredor/QB, recebedor e 3
  bloqueadores) contra 6 na defesa; sem formações variadas,
  audibles, fumbles, faltas, timeouts nem chute de ponto extra
  (automático no touchdown).
- Um único recebedor por passe, rota fixa campo acima; a
  interceptação é probabilística quando há defensor colado no
  ponto da recepção.
- A CPU escolhe a jogada por regra simples e o corredor dela desvia
  do defensor mais próximo; não há leitura de defesa nem relógio
  de 2 minutos administrado pela CPU.
- Os lados não trocam nos quartos 2 e 4 (você sempre ataca para
  cima); só o intervalo tem kickoff para a CPU.
- Quartos de 2:00 com huddle de 12 s deixam a partida curta de
  propósito; o relógio não para em passe incompleto nem ao sair
  pela lateral.
- Desenhar o campo nas trocas de fase leva cerca de um segundo e a
  taxa de quadros desenhados durante a jogada é baixa (a lógica é
  compensada por `dt`, então a velocidade do jogo se mantém).
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
