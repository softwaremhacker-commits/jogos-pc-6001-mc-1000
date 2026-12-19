# NOSTROMO MC-1000

Conversão homebrew inspirada no clássico de furtividade a bordo
de uma nave (Nostromo, AX-2, ASCII, 1982, PC-6001 Mode 1),
recriada do zero em C para o **CCE MC-1000** (z88dk, alvo
`+mc1000`). Implementação **original**: nenhuma ROM, código,
mapa ou arte do original foi copiado — mapas, desenhos e sons
são originais. Sequência 06 do conjunto **Jogos PC 6001 -
MC 1000**, pedido de Marcelo Coelho Silva em 2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental com save-under, temporização compensada por dt,
página de variáveis do modo de jogo reinicializada com placar
espelhado e serviços de IRQ da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a nave é vista de cima em salas e corredores de
  16×20 tiles de 8×8, e a leitura rápida pede cor — piso,
  parede, item, tripulante e alienígena precisam se distinguir
  de relance, sobretudo quando ele se revela. **CSS=0** (verde,
  amarelo, azul, vermelho) foi escolhido deliberadamente: azul
  é o piso/casco escuro, verde são paredes, portas e itens,
  amarelo é o tripulante e a luz do sensor, vermelho é o
  alienígena, a escotilha trancada e o alerta do sensor. O
  CSS=1 (buff, ciano, magenta, laranja) foi descartado: tiraria
  o azul escuro do piso e o verde dos terminais, as duas cores
  principais da cena.
- O mapa é desenhado uma vez por fase (padrões de tile diretos
  na VRAM). Dentro da fase, só tripulante e alienígena — quando
  visível — são apagados e redesenhados, com **save-under**
  (os bytes da VRAM sob cada sprite são guardados antes de
  desenhar e restaurados ao apagar). O alienígena invisível
  simplesmente não é desenhado.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/10).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **3 mapas originais de nave** (salas e corredores com portas,
  16×20 tiles), reciclados nas fases seguintes com mais itens,
  detecção mais sensível e alienígena mais rápido na caça.
- **Objetivo de cada fase:** coletar os itens necessários
  (fase 1: 3; sobe 1 por fase, até 6) e alcançar a
  **escotilha de saída**, que fica trancada (vermelha e sólida)
  até o último item — aí abre (amarela). Item vale **200**;
  sair vale **1000 + 2 por segundo de oxigênio** restante.
  Oxigênio de **3:00** por fase; acabar custa uma vida.
  **3 vidas**; recorde guardado enquanto o programa estiver
  ligado.
- **O alienígena é invisível** enquanto ronda a nave. Ele se
  **revela ao detectar** o tripulante: quem se move faz ruído e
  é detectado de longe (~46 px na fase 1, mais nas seguintes);
  **parado, o tripulante é furtivo** e só é detectado de muito
  perto (~18 px). Caçando, ele aparece em vermelho e persegue;
  se perder o rastro por alguns segundos, some de novo. Se
  encostar, perde uma vida e ele some pelos dutos, reaparecendo
  longe.
- **Sensor de movimento limitado:** o bip e a barra SENSOR do
  HUD aceleram/enchem com a proximidade, sem dizer a direção.
  O **pulso do sensor** (fogo) revela o alienígena por ~1,5 s
  se ele estiver no raio (~72 px), mas consome **25 de bateria**
  (recarga lenta, +4/s) — não dá para viver de pulso.
- Som AY original: bip do sensor (ritmo pela proximidade),
  pulso/contato, item, alerta de detecção, captura e fanfarra
  de saída da fase.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Andar | `O`/`P` lados, `Q` cima, `A` baixo | direções (ou `Y`/`1`/`I`) |
| Pulso do sensor | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".
Ficar parado é furtivo — às vezes a melhor jogada é não andar.

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`nostromo.wav`** (fita em áudio; o jogo tem
quase 15 KB, então o carregamento leva alguns minutos).

1. Copie `nostromo.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `nostromo.wav`. (Só
   estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `nostromo-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no prompt
  `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/nostromo.c` — código-fonte completo e original (~1730
  linhas, com o motor reaproveitado dos portes anteriores).
- `nostromo.bin` / `nostromo.cas` / `nostromo.wav` — principal
  (modo de jogo/TLOAD, origem `0x0100`, 14.974 bytes; BSS
  termina em `0x3B7E`, folga de 1.153 bytes até `0x3FFF` nos
  16 KB da máquina base).
- `nostromo-basic.bin` / `.cas` / `.wav` — reserva `LOAD` +
  `RUN` (14.727 bytes).
- `nostromo.map` / `nostromo-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo (com o
  alienígena revelado pelo pulso do sensor) e do título,
  capturadas nesse teste.
- `nostromo-v1.zip` — pacote com fontes, fitas, prévias e este
  README.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o nostromo src/nostromo.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o nostromo-basic src/nostromo.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base. Os 3 mapas foram conferidos
  por busca de conectividade (salas, itens, alienígena e
  escotilha alcançáveis a partir da entrada).
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **30/30 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado (fase 1, 3 itens, 3
  vidas, bateria cheia), alienígena invisível na ronda, andar
  nas 4 direções (`P`/`A`/`Q`/`O`), oxigênio andando, coleta de
  item pontuando, pulso do sensor revelando o invisível e
  consumindo bateria, detecção de quem se move perto com caça
  visível, captura perdendo vida e renascendo longe, escotilha
  trancada sem os itens e aberta levando à fase 2 (4 itens),
  fogo começando no modo joystick com direita/baixo/cima
  andando. `preview.png` e `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade, equilíbrio da detecção e leitura de
  teclado/joystick de tela no MAME4droid de verdade — é o teste
  do Marcelo. Se algo parecer errado, uma foto da tela ajuda a
  diagnosticar.

## Limitações declaradas

- **3 mapas** originais reciclados nas fases seguintes (o
  original tem a nave inteira de uma vez); a dificuldade sobe
  por itens, raio de detecção e velocidade da caça, não por
  mapas novos.
- O alienígena persegue por eixo maior com desvio simples e,
  se ficar preso rondando, some pelos dutos e reaparece longe —
  não há busca de caminho completa (pathfinding) pelos
  corredores.
- Não há lanterna com cone de luz: a "luz" é o pulso do sensor
  com bateria limitada e o bip/barra de proximidade. A nave
  inteira fica visível; a furtividade está no alienígena
  invisível e no ruído de andar, não na escuridão.
- Um alienígena só, sem tripulantes NPC, sem armas e sem os
  sons/ambiente do original; os efeitos são originais e simples.
- Título e troca de fase levam ~1–2 s pintando a tela (desenho
  em C), como nos portes anteriores.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: mais mapas, cone de lanterna com
  escurecimento por tile e ajuste fino de detecção/velocidade
  depois do primeiro teste real.
