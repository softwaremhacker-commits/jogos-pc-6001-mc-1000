# IN THE WOODS MC-1000

Conversão homebrew inspirada em **In the Woods** (AX-2, ASCII,
1982, NEC PC-6001 Mode 1: coletar diamantes antes da meia-noite
evitando árvores mortais), recriada do zero em C para o **CCE
MC-1000** (z88dk, alvo `+mc1000`). Implementação **original**:
nenhuma ROM, código, desenho ou som do original foi copiado —
floresta, sprites, regras de detalhe e sons são novos.
Sequência 07 do conjunto **Jogos PC 6001 - MC 1000**, pedido de
Marcelo Coelho Silva em 2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental com save-under, placar espelhado nas variáveis do
modo de jogo e serviços de IRQ da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 com CSS=0 é a escolha certa aqui**: verde é a floresta,
  azul é a noite, amarelo são os diamantes, a lua e a janela da
  cabana, e vermelho são as árvores mortais e o herói. O CSS=1
  (buff, ciano, magenta, laranja) não tem verde nem azul — a
  floresta noturna sumiria. O PC-6001 Mode 1 também é colorido
  de baixa resolução, então o CG6 é o parente natural no
  MC-1000.
- A cena (floresta, diamantes, cabana, estrelas) é desenhada
  uma vez por noite. Dentro da noite, só herói e coruja são
  apagados e redesenhados, com **save-under** (os bytes da VRAM
  sob cada sprite são guardados antes de desenhar e restaurados
  ao apagar); diamante coletado é apagado no lugar e o HUD só
  repinta quando muda — nada de apagar a tela toda a cada quadro.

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
  `MC_SCOREA` (pontos/100) e `MC_SCOREB` (diamantes coletados).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- A noite começa às **18:00** e a **meia-noite encerra a
  partida**. O relógio anda 2 minutos de jogo por segundo real
  na noite 1 (3 minutos reais por noite) e acelera nas
  seguintes; a lua no HUD caminha conforme a hora avança.
- **Colete todos os diamantes** da floresta (8 na noite 1, +2
  por noite, até 20; **100 pontos** cada) e **chegue à cabana**
  no canto superior direito antes das 00:00. Completar a noite
  rende bônus de **2 pontos por minuto** que faltava para a
  meia-noite e abre a noite seguinte, com floresta nova.
- **Árvores verdes bloqueiam** o caminho. **Árvores vermelhas
  são mortais**: encostar perde uma vida (5 na noite 1, +2 por
  noite, até 14). A floresta é gerada por sorteio determinístico
  de cada noite, com corredores livres a cada 4 colunas/linhas
  garantindo caminho até todos os diamantes e à cabana.
- Uma **coruja** patrulha o corredor central e também mata ao
  toque. **3 vidas**; ao morrer, renasce na largada (canto
  inferior esquerdo) piscando invulnerável por alguns segundos,
  mantendo os diamantes já coletados e o relógio correndo.
  Recorde guardado enquanto o programa estiver ligado; telas de
  título, noite completa e fim de jogo (com aviso de
  meia-noite).
- Som AY original: diamante, morte e fanfarra da noite completa.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Andar | `O`/`P` lados, `Q` (ou `I`) sobe, `A` desce | direções (ou `Y`/`1`/`I`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`in-the-woods.wav`** (fita em áudio).

1. Copie `in-the-woods.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `in-the-woods.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `in-the-woods-basic.wav`, monte
  do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/in-the-woods.c` — código-fonte completo e original
  (~1380 linhas, com o motor reaproveitado dos portes
  anteriores).
- `in-the-woods.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, 11.254 bytes; BSS termina em
  `0x2CF6`, folga de 4.873 bytes até `0x3FFF` nos 16 KB da
  máquina base).
- `in-the-woods-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (11.007 bytes).
- `in-the-woods.map` / `in-the-woods-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `in-the-woods-v1.zip` — pacote com todos os arquivos acima.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o in-the-woods src/in-the-woods.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o in-the-woods-basic src/in-the-woods.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **27/27 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado (noite 1, 3 vidas,
  18:00, 8 diamantes), `P`/`Q`/`A` andando nos corredores sem
  cancelar, árvore verde bloqueando, relógio andando, coleta de
  diamante pontuando 100 e espelhando em `MC_SCOREB`, árvore
  mortal matando com renascimento na largada, coruja matando,
  cabana com todos os diamantes completando a noite (bônus,
  noite 2 com 10 diamantes e relógio de volta às 18:00),
  meia-noite encerrando a partida e fogo começando no modo
  joystick com direita/baixo/cima funcionando.
  `preview.png` e `preview-title.png` saíram daí (a prévia do
  jogo guarda o melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- Recriação a partir da mecânica documentada (diamantes antes
  da meia-noite, árvores mortais); detalhes do original que não
  constam da documentação consultada — layout exato da floresta,
  pontuação, duração da noite — são escolhas desta versão: uma
  floresta por noite gerada por sorteio determinístico, cabana
  como saída depois de coletar tudo e coruja patrulheira são
  acréscimos declarados.
- A floresta tem corredores regulares a cada 4 colunas/linhas
  (garantia de caminho); é menos "mata fechada" que um labirinto
  livre.
- Uma coruja só, patrulhando um corredor horizontal; sem outros
  animais.
- Desenhar a floresta de cada noite leva cerca de 2 segundos,
  com a cena aparecendo progressivamente.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: mais animais nas noites avançadas,
  floresta mais densa e ajuste fino de velocidade/relógio depois
  do primeiro teste real.
