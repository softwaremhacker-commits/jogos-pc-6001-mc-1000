# GALAXY MISSION MC-1000

> **EXIGE ROM B + PL48 (48 KB).** Conjunto **PC 6001 - PL48 +
> MC 1000**: o original rodava no PC-6001 em Mode 2 (32 KB) e
> esta conversão mira a máquina expandida — **não cabe nos
> 16 KB da máquina base** (binário principal de 23.635 bytes,
> BSS até `0x5D53`). Sem a PL48 conectada, não carregue.

Conversão homebrew de **Galaxy Mission** (AX-8, ASCII, 1984,
NEC PC-6001 Mode 2/32 KB), recriada do zero em C para o
**CCE MC-1000** (z88dk, alvo `+mc1000`). Implementação
**original** a partir das descrições públicas do jogo: um
shooter espacial de arena no espírito de *Space Fury*, com
inércia simulada mas **controle direto de 8 direções** — segurar
a direção move a nave para lá, sem a divisão clássica entre
giro e propulsão. Nenhuma ROM foi baixada e nenhum código,
desenho ou som do original foi copiado: arena, naves, setores
e sons são originais, feitos para o hardware do MC-1000.
Pedido de Marcelo Coelho Silva em 2026-12-18.

**Crédito: Preparado por Marcelo Coelho Silva.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!, Canyon Climber): modo de jogo do MC-1000,
IRQ própria de 368 Hz só contando ticks, leitura direta da
matriz pelo AY-3-8910 (reescrevendo o registrador de direção a
cada varredura), modo de entrada escolhido por quem começa,
desenho incremental com save-under sem apagar a tela,
temporização compensada por dt, página de variáveis do modo de
jogo reinicializada com placar espelhado e serviços de IRQ da
ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0.
- **CG6 é o modo certo aqui, sem dúvida real contra o RG6**
  (256×192, 2 cores): a arena pede cor para distinguir de
  relance nave, caças, fortaleza, escudo e tiros de cada lado;
  resolução extra não separaria os lados. **CSS=0** (verde,
  amarelo, azul, vermelho) foi escolhido deliberadamente: azul
  é o fundo da arena (o CG6 não tem preto), amarelo é a nave e
  os tiros dela, verde são os caças, o escudo e o planeta,
  vermelho são a fortaleza, os módulos e os tiros inimigos. O
  CSS=1 (buff, ciano, magenta, laranja) foi descartado: fundo
  magenta e sem o azul/verde que separa nave, inimigo e escudo.
- A arena (estrelas por setor, nebulosa, planeta, moldura e
  fortaleza) é desenhada uma vez por setor. Nave, caças,
  construtor, módulos, asteroides e tiros são desenhados de
  forma incremental com **save-under** — nada de apagar a tela
  toda a cada quadro.

## Regra do projeto: modo de jogo do MC-1000

- A fita principal é compilada com `zcc +mc1000 -subtype=gaming`
  (startup=2): carregamento por **TLOAD**, origem `0x0100`,
  entrada em `0x0200`, página de variáveis de sistema do modo de
  jogo em `0x0100`–`0x01FF`.
- Na partida, o jogo **reinicializa essa página** nos valores
  seguros do cabeçalho do crt0 e **espelha o placar** em
  `MC_SCOREA`/`MC_SCOREB` (pontos/100).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e **também exige a PL48** (BSS até `0x5F31`).

## O jogo

- **Missão por setor:** no centro da arena fica a **fortaleza**
  com um **escudo** ligado. O escudo só cai quando não restar
  nenhum **caça** da cota do setor **nem módulo acoplado** —
  aí é atacar o **núcleo** até destruí-lo para vencer o setor.
  Com o escudo ligado, tiro no núcleo só faz faísca.
- **Caças** entram pelas bordas, perseguem a nave com inércia
  própria, orbitam de perto e atiram mirando (8 direções).
  **Construtores** cruzam a arena de tempos em tempos para
  **acoplar módulos** (até 3: topo e laterais da fortaleza);
  módulo acoplado atira e **religa o escudo** — destrua o
  construtor no caminho (150 pts) ou o módulo (200 pts).
  **Asteroides** à deriva cruzam a arena (50 pts, dois tiros).
- **8 setores** com nome e briefing próprio (Orion, Vega, Lyra,
  Cygnus, Aquila, Perseus, Draco e Galaxia): cota de caças de
  6 a 18, núcleo de 8 a 24 pontos de vida, caças mais rápidos
  e atirando mais, mais construtores e asteroides; do setor 5,
  metade dos caças aguenta dois tiros; do setor 6, a fortaleza
  atira mesmo com o escudo ligado. Depois do setor 8, o ciclo
  recomeça mais difícil (nível +1).
- **Pontos:** caça 100, construtor 150, módulo 200, asteroide
  50, acerto no núcleo 25, setor vencido 1.000 + 250×setor.
  **3 vidas**, vida extra a cada 8.000 pontos (máx. 5);
  renasce embaixo com invulnerabilidade piscando. Recorde
  guardado enquanto o programa estiver ligado.
- **Inércia:** segurar a direção acelera a nave para lá (a proa
  vira na hora, 8 direções); soltar faz a nave **deslizar**
  até parar. O tiro sai na direção da proa.
- Som AY original: tiro, explosão, acoplagem, acerto no
  núcleo/escudo, queda do escudo, morte e fanfarra do setor.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover (8 direções) | `O`/`P` lados, `Q` cima, `A` baixo (combine p/ diagonais) | direções (inclusive diagonais) |
| Atirar | `M` ou espaço | botão de fogo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz. O teclado virtual funciona
independentemente.

## Como carregar (com a PL48 conectada)

Arquivo principal: **`galaxy-mission.wav`** (fita em áudio; o
jogo tem ~23 KB, então o carregamento leva alguns minutos).

1. Copie `galaxy-mission.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip` — ou para o cartão SD da PL48, conforme o meio.
2. Inicie o **MC-1000 com a ROM B + PL48** (48 KB), até o prompt
   `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, máquina rodando) →
   **File Manager → Cassette** → selecione `galaxy-mission.wav`.
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `galaxy-mission-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e,
  no prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa. **Também exige a PL48.**

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`. As fitas usam `--fast` (pensado para emulador); para um
MC-1000 real com PL48, gerar sem `--fast`.

## Arquivos

- `src/galaxy-mission.c` — código-fonte completo e original
  (2.039 linhas, com o motor reaproveitado dos portes
  anteriores e sprites originais nas 8 direções).
- `galaxy-mission.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, **23.635 bytes**; BSS termina em
  `0x5D53`, abaixo da VRAM em `0x8000` e bem acima dos 16 KB da
  máquina base — **exige ROM B + PL48**).
- `galaxy-mission-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (**23.388 bytes**, BSS até `0x5F31`, também
  exige a PL48).
- `galaxy-mission-v1.zip` — pacote v1 (fontes, README, fitas
  WAV/CAS das duas versões, binários e prévias).
- `galaxy-mission.map` / `galaxy-mission-basic.map` — símbolos
  do build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico
  (pilha em `0x7FFF`, abaixo da VRAM, como na máquina com PL48).
- `preview.png` / `preview-title.png` — arena e título
  capturados nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o galaxy-mission src/galaxy-mission.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o galaxy-mission-basic src/galaxy-mission.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 48 KB da PL48 (código+BSS abaixo da VRAM `0x8000`).
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **26/26 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado (setor 1, 3 vidas,
  escudo ligado), `P` movendo **com deslize ao soltar**
  (inércia), diagonal `Q+P`, tiro destruindo caça e baixando a
  cota, escudo protegendo o núcleo, escudo caindo sem caças nem
  módulos, núcleo destruído vencendo o setor e avançando ao
  setor 2, construtor acoplando módulo, colisão destruindo a
  nave com renascimento, game over e recomeco, fogo começando
  no modo joystick com direita/baixo/atirar funcionando.
  `preview.png` e `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita na
  PL48/ROM B de verdade, cores exatas, ritmo/velocidade e
  leitura de teclado/joystick de tela no MAME4droid — é o teste
  do Marcelo. Se algo parecer errado, uma foto da tela ajuda.

## Limitações declaradas

- As descrições públicas do original são escassas (shooter de
  arena tipo *Space Fury*, 8 direções diretas com inércia);
  setores, fortaleza com escudo/módulos/construtores, cotas e
  pontuações são **recriação original** a partir dessa ideia,
  não cópia das regras finas do AX-8.
- A arena é fixa (sem rolagem) e a fortaleza fica sempre no
  centro; os caças perseguem com mira quantizada em 8 direções
  e orbitam de perto, sem formações nem esquivas.
- Tiros inimigos miram na posição atual da nave (sem prever o
  deslize); a dificuldade vem da velocidade e da cadência.
- Entidades que se sobrepõem podem deixar resíduo de um quadro
  no save-under (como nos portes anteriores); some no quadro
  seguinte.
- O WAV usa `--fast` (emulador); para hardware real com PL48,
  gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de inércia/cadência
  depois do primeiro teste real e, se o Marcelo quiser, caças
  em formação nos setores altos.
