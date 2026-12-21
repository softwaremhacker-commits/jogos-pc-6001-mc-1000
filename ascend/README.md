# ASCEND MC-1000 (PC-6001, homebrew Inufuto, 32K Page 2)

> **EXIGE ROM B + expansão PL48 (48 KB de RAM).** Não roda no
> MC-1000 base de 16 KB nem só com a ROM A: o binário passa de
> 16 KB de propósito, para caber as dez fases e o escopo
> maior. Conjunto **PC 6001 - PL48 + MC 1000**, pedido de
> Marcelo Coelho Silva em 2026-12-18. Não publicado ainda.

Conversão homebrew de **Ascend** (homebrew de Inufuto para o
NEC PC-6001, fita de 32K Page 2), recriada do zero em C para o
**CCE MC-1000** (z88dk, alvo `+mc1000`). É uma implementação
**original** das regras publicamente descritas — plataforma na
veia de Donkey Kong: subir pelas escadas até o topo de cada
fase, desviando de fantasmas que patrulham os andares e de
bolas de fogo que descem do topo usando as escadas, empurrando
blocos de baixo para barrar os fantasmas no andar acima, com
“!” de bônus/invencibilidade, limite de tempo por fase e dez
fases de traçado diferente que depois se repetem mais rápidas.
Nenhuma ROM foi baixada e nenhum código, desenho, traçado ou
som do original foi copiado: fases, sprites e sons são
originais, feitos para o hardware do MC-1000.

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

## Memória (PL48)

RAM de `0x0000` a `0xBFFF`, mas `0x8000`–`0x9FFF` é a janela
comutada da VRAM (bit 0 da porta `0x80` = 0 mostra a VRAM).
Por isso código, dados e BSS ficam **abaixo de `0x8000`**
(conferido no `.map` do build: BSS da principal termina em
`0x4D9E`, a da reserva BASIC em `0x4F7C`) e a VRAM CG6 segue
em `0x8000`. Tamanhos exatos na seção Arquivos.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a torre pede cor para separar de relance fundo,
  andares, escadas, blocos, fantasmas e fogo. **CSS=0** (verde,
  amarelo, azul, vermelho) foi escolhido deliberadamente: azul
  é o fundo da torre (o CG6 não tem preto), verde são as
  escadas e os fantasmas, amarelo são os blocos, o “!” e os
  detalhes, vermelho são os andares/paredes e o fogo. O CSS=1
  (buff, ciano, magenta, laranja) foi descartado: o fundo
  ficaria magenta e não haveria o verde das escadas nem o
  vermelho do fogo.
- A cena é desenhada uma vez por fase, na transição. Dentro da
  fase, só as entidades que mudam (herói, fantasmas, fogo,
  “!”) são apagadas e redesenhadas, com **save-under** (os
  bytes da VRAM sob cada sprite são guardados antes de desenhar
  e restaurados ao apagar); bloco empurrado redesenha só o
  bloco. Nada de apagar a tela toda a cada quadro.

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
  código e a mesma inicialização, também exigindo a PL48.

## O jogo

- **Dez fases originais** (Torre, Galeria, Arcos, Escadas,
  Abóbada, Mirante, Galeria Alta, Campanário, Torre Norte e
  Cume), cada uma com **seis andares**, duas escadas por
  interface entre andares, vãos nos andares intermediários,
  três blocos e a **porta no topo** (à direita nas fases
  ímpares, à esquerda nas pares). Vencer a fase 10 volta à
  fase 1 no **nível** seguinte, com perigos mais rápidos e
  menos tempo.
- **Fantasmas** patrulham um andar de um lado para o outro,
  virando na parede, na beira do vão e no bloco; não usam
  escadas. São 2 nas primeiras fases, até 4 nas últimas (e no
  nível 2 em diante). Toque mata.
- **Bolas de fogo vermelhas** nascem no topo (até 3 ao mesmo
  tempo) e descem **usando as escadas**, andar por andar, até
  sair pelo chão. Toque mata. Atravessam os blocos — quem é
  barrado por bloco é o fantasma.
- **Blocos:** pule **de baixo** de um bloco (cabeçada no andar
  onde ele está) e ele sobe para o andar acima, virando
  barreira para os fantasmas de lá — cuide para o fantasma
  estar do lado que você quer antes de empurrar. Vale **50
  pontos**. O bloco é sólido de lado e dá para pousar em cima
  dele e pular por cima. Se o andar acima tiver vão sob o
  bloco ou outro bloco no caminho, o empurrão não acontece.
- **“!” de bônus:** aparece de vez em quando num andar por
  cerca de 8 segundos; coletar vale **300 pontos** e dá cerca
  de **8 segundos de invencibilidade** (halo piscando) —
  encostar num fantasma ou no fogo nesse estado **bane** o
  inimigo por **200 pontos** (o fantasma volta depois de uns
  12 segundos).
- **Limite de tempo por fase** (80 s na fase 1, caindo até
  45 s): o HUD mostra os segundos e uma barra; aos 10 s soa o
  aviso. Tempo esgotado perde vida. Vencer a fase vale **500
  pontos + 10 por segundo restante** — chegar rápido rende
  mais. Cada andar novo alcançado na fase vale **50 pontos**
  (não repete ao morrer e subir de novo).
- **3 vidas**, vida extra a cada 10.000 pontos (até 6). Ao
  perder vida, a fase reinicia (blocos e fantasmas voltam ao
  lugar) com alguns segundos de invulnerabilidade piscando.
  Recorde guardado enquanto o programa estiver ligado; telas
  de título, apresentação de fase e fim de jogo.
- Som AY original: efeitos no canal A (pulo, bloco, bônus,
  banimento, fogo nascendo, aviso de tempo, morte, fanfarra
  da fase), **linha de baixo** no canal B e ruído no canal C.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do “baixo” do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Correr esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Subir escada | `Q` (ou `I`) sobre a escada | cima sobre a escada |
| Descer escada | `A` sobre a escada | baixo sobre a escada |
| Pular | `Q`/`I` fora da escada, `M` ou espaço | cima fora da escada ou botão de fogo |
| Pular da escada | `M` ou espaço na escada | botão de fogo na escada |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe/pula; no modo joystick, o mesmo ponto elétrico é o “baixo”.

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **“JOYSTICK A (P1) keyboard mapping” = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`ascend.wav`** (fita em áudio; o jogo tem
quase 20 KB, então o carregamento leva alguns minutos). Exige a
configuração com **ROM B + PL48 (48 KB)**.

1. Copie `ascend.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `ascend.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `ascend-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/ascend.c` — código-fonte completo e original
  (2.154 linhas, com o motor reaproveitado dos portes
  anteriores).
- `ascend.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, **19.614 bytes** o binário,
  19.625 o `.cas`, 8.386.016 o `.wav`; BSS termina em
  `0x4D9E`, abaixo da janela da VRAM, dentro dos 48 KB da
  PL48 e acima dos 16 KB da máquina base de propósito).
- `ascend-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (**19.367 bytes** o binário, 19.378 o
  `.cas`, 8.291.844 o `.wav`; BSS até `0x4F7C`). Também exige
  ROM B + PL48.
- `ascend-v1.zip` — pacote com o WAV principal
  (`ascend.wav`).
- `ascend.map` / `ascend-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo (fase 4)
  e do título capturadas nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o ascend src/ascend.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o ascend-basic src/ascend.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 48 KB da PL48 (código/dados/BSS abaixo de
  `0x8000`) e acima dos 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **31/31 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com 0 pontos/3
  vidas/fase 1/tempo, `P` correndo, `Q` pulando sem cancelar e
  voltando ao chão, escada subindo ao andar 1 e pontuando por
  altura, bloco empurrado de baixo ao andar acima pontuando,
  fantasma matando com renascimento, bola de fogo descendo do
  topo pelas escadas e matando, “!” coletado com
  invencibilidade banindo fantasma, porta vencendo a fase 1
  com bônus de tempo e a fase 10 voltando à fase 1 no nível 2
  mais rápido, tempo esgotado perdendo vida, game over e
  recomeço, fogo começando no modo joystick com
  direita/cima/baixo funcionando. `preview.png` e
  `preview-title.png` saíram daí (a prévia do jogo guarda o
  melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade (com ROM B + PL48) — é o teste do
  Marcelo. Se algo parecer errado, uma foto da tela ajuda a
  diagnosticar.

## Limitações declaradas

- As dez fases são **traçados originais inspirados** nas
  descrições públicas (andares, escadas, vãos, blocos), não
  cópias dos traçados do PC-6001; o número de andares (seis) e
  a porta no topo são a leitura desta conversão do “chegar ao
  andar mais alto”.
- Bloco só sobe: não há como descer um bloco já empurrado
  (ele volta ao lugar ao perder vida ou trocar de fase), e o
  empurrão é recusado se houver vão ou outro bloco no andar
  acima. Empurrar sem pensar pode fechar o caminho de um
  fantasma do lado errado — como no original descrito, faz
  parte do quebra-cabeça; o herói sempre pode pular por cima
  do bloco, então a fase não fica impossível.
- Fantasmas patrulham em linha reta e viram na parede, no vão
  e no bloco; não perseguem o herói nem usam escadas. O fogo
  desce sempre pela escada mais próxima e atravessa blocos.
- Cair de um andar para outro mais baixo (inclusive pelo vão)
  não machuca; só fantasma, fogo e tempo tiram vida.
- O “!” junta as duas descrições públicas (bônus e
  invencibilidade) num item só, e banir inimigo invencível
  vale 200 pontos — regra de detalhe desta conversão.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade dos
  fantasmas/fogo, do tempo por fase e do ritmo da linha de
  baixo depois do primeiro teste real.
