# CAR RACE MC-1000

Conversão homebrew do clássico de corrida do NEC PC-6001
(Car Race, ASCII, AX-4, Mode 1, 1982), **recriada do zero** em C
para o **CCE MC-1000** (z88dk, alvo `+mc1000`) a partir de
descrições públicas do gênero: circuito com curvas, marchas
manuais e ultrapassagem de rivais em voltas contra o tempo.
Nenhuma ROM foi baixada e nenhum código, gráfico ou som do
original foi copiado — carros, pista e sons são originais.
Sequência 09 do conjunto **Jogos PC 6001 - MC 1000**, pedido de
Marcelo em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266**

Diferente do Pro Racer (reta de 4 faixas com troca de faixa):
aqui a **pista curva**, o **volante é contínuo**, as **marchas
1–4 são manuais** e a corrida é em **circuito de 3 voltas com
posição de largada**. Reaproveita o motor provado dos portes
anteriores (Freeway, H.E.R.O., Pitfall!, Pro Racer): modo de
jogo do MC-1000, IRQ própria de 368 Hz só contando ticks,
leitura direta da matriz pelo AY-3-8910 (reescrevendo o
registrador de direção a cada varredura), modo de entrada
escolhido por quem começa, desenho incremental sem apagar a
tela e temporização compensada por dt. A pista curva é
desenhada por rotina em assembly própria, linha a linha na
VRAM, com cache por linha (só redesenha a linha cuja borda ou
fase de zebra/faixa mudou).

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a corrida pede cor para ler curva, grama e rivais
  de relance. **CSS=0** (verde, amarelo, azul, vermelho) foi
  escolhido deliberadamente: verde é a grama, azul é o asfalto
  e o HUD, amarelo são as zebras, a faixa central, os postes e
  rivais, vermelho é o carro do jogador, as zebras alternadas
  e os cones. O CSS=1 (buff, ciano, magenta, laranja) tiraria o
  verde da grama e o vermelho do carro.
- Desenho **incremental**: a cena é montada uma vez; a pista
  redesenha em quadros alternados só as linhas que mudaram
  (cache de borda/fase por linha, assembly direto na VRAM) e
  cada carro/obstáculo é apagado por **save-under** (bytes sob
  o sprite guardados e restaurados) e redesenhado na posição
  nova, quantizada em 4 px para usar o blit alinhado rápido
  (a lógica do volante é contínua). Nada de apagar a tela toda
  a cada quadro.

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

- **Circuito com curvas em S**: o centro da pista desloca até
  24 px para cada lado conforme a rolagem (tabela original de
  64 pontos); zebras vermelhas/amarelas, faixa central
  tracejada e postes na grama passam com a velocidade. O HUD
  mostra **pontos, tempo, volta, velocidade (km/h), marcha,
  posição, direção da curva (`<`/`>`), vidas, distância e
  ultrapassagens**.
- **Deriva da curva**: em velocidade, o carro tende a sair
  para fora da curva — é preciso virar o volante para seguir a
  pista (o indicador CURVA avisa o lado). **Sair para a grama
  segura o carro**: teto de velocidade cai e a velocidade
  despenca até voltar ao asfalto; na grama não pontua distância.
- **Marchas manuais 1–4**: cada marcha tem teto de velocidade
  (72/144/216/288 km/h). **Fogo sobe a marcha, toque no freio
  desce** (segurar o freio continua freando). Marcha alta
  demais em baixa velocidade "engasga" (sobe devagar) e
  descer marcha em velocidade alta usa freio-motor. O ronco do
  motor sobe com a rotação dentro da marcha.
- **Ultrapassagem em circuito**: larga em **12º**; cada rival
  ultrapassado sobe uma posição e vale **150 + 25×volta
  pontos**. Rivais seguem a curva da pista. **Colidir com um
  rival perde uma vida**, zera a velocidade, volta para a 1ª
  marcha e cai uma posição. Obstáculos (cone, barreira, óleo)
  derrubam a velocidade a um terço e tiram 50 pontos; o óleo
  ainda joga o carro para o lado. São **3 vidas**.
- **3 voltas de 1800 m contra o tempo**: começa com **60 s**;
  completar uma volta dá **+35 s e +500 pontos** e adensa o
  tráfego (mais rivais ao mesmo tempo, nascimentos mais
  frequentes, rivais um pouco mais rápidos na última volta).
  Completar a 3ª volta **vence a corrida**, com bônus de
  20 pontos por segundo restante. A corrida também termina ao
  acabar o tempo ou as vidas. Recorde guardado enquanto o
  programa estiver ligado.
- Som AY original: ronco do motor por rotação/marcha, clique
  de troca de marcha, apito de ultrapassagem, batida,
  obstáculo, fanfarra de volta e de vitória.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Acelerar | `Q` (ou `I`) | cima (ou `I`) |
| Frear / descer marcha | `A` (toque desce, segurar freia) | baixo (idem) |
| Subir marcha | `M` ou espaço | botão de fogo |
| Volante | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
acelera; no modo joystick, o mesmo ponto elétrico é o "baixo"
(freio/redução).

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`car-race.wav`** (fita em áudio; o jogo tem
cerca de 15 KB, então o carregamento leva alguns minutos).

1. Copie `car-race.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `car-race.wav`. (Só
   estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `car-race-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no prompt
  `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/car-race.c` — código-fonte completo e original
  (~1660 linhas, com o motor reaproveitado dos portes anteriores
  e as rotinas de pista curva/sprite em assembly).
- `car-race.bin` / `car-race.cas` / `car-race.wav` — principal
  (modo de jogo/TLOAD, origem `0x0100`, 15.009 bytes; BSS termina
  em `0x3BA1`, folga de 1.118 bytes até `0x3FFF` nos 16 KB da
  máquina base).
- `car-race-basic.bin` / `.cas` / `car-race-basic.wav` — reserva
  `LOAD` + `RUN` (14.762 bytes; BSS até `0x3D7F`, folga de
  640 bytes).
- `car-race.map` / `car-race-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do título
  capturadas nesse teste, da VRAM.
- `car-race-v1.zip` — pacote com fontes, fitas, prévias e este
  README.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o car-race src/car-race.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o car-race-basic src/car-race.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos e BSS conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **31/31 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título desenhado, `M` começando no modo teclado (volta 1, 1ª
  marcha, posição 12, 3 vidas, 60 s, parado), pista curva CG6,
  `Q` acelerando limitado pela 1ª marcha, `M` subindo a marcha
  e liberando velocidade, `A` freando e descendo a marcha,
  `P`/`O` virando o volante contínuo, curva detectada derivando
  o carro para fora, grama segurando a velocidade,
  ultrapassagem pontuando e subindo posição, colisão com rival
  perdendo vida/velocidade/marcha, obstáculo perdendo só
  velocidade, completar volta dando tempo, completar a 3ª
  volta vencendo, e fogo começando no modo joystick com cima
  acelerando, fogo subindo marcha, direita virando o volante e
  baixo freando/descendo marcha. `preview.png` e
  `preview-title.png` saíram daí (melhor quadro de uma janela).
  Ritmo medido no simulador: ~17 quadros desenhados/s em
  velocidade, com a lógica compensada por dt.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **Circuito em S contínuo**: a curva é uma tabela senoidal de
  64 pontos que se repete; não há traçado fechado com retas e
  curvas nomeadas, boxes nem classificação completa — a posição
  é um contador de ultrapassagens (rivais que repassam o jogador
  parado não derrubam a posição, só a batida derruba).
- O desenho das entidades é quantizado em 4 px (blit alinhado)
  e a pista redesenha em quadros alternados; a lógica roda com
  dt compensado (até 6 passos por quadro), então o ritmo do
  jogo se mantém mesmo com muitos carros na tela, mas a taxa de
  quadros desenhados pode cair nas voltas densas.
- Rivais seguem a curva mas não trocam de linha nem freiam para
  a curva; a dificuldade sobe por densidade e velocidade deles.
- Sem música de abertura; ronco do motor e efeitos são originais
  e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: traçado com segmentos de reta/curva
  por volta, rivais mudando de linha e ajuste fino de
  deriva/densidade depois do primeiro teste real.
