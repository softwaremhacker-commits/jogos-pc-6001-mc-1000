# BLACK HOLE MC-1000

Conversão homebrew inspirada no clássico de ação espacial
Black Hole (ASCII, 1982, NEC PC-6001, Mode 1, série AX-4),
recriada do zero em C para o **CCE MC-1000** (z88dk, alvo
`+mc1000`). Código, desenhos, regras e sons são originais —
nenhuma ROM, código, arte ou som do original foi copiado.
Sequência 08 do conjunto **Jogos PC 6001 - MC 1000**, pedido de
Marcelo Coelho Silva em 2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!, Asteroid Express): modo de jogo do MC-1000,
IRQ própria de 368 Hz só contando ticks, leitura direta da
matriz pelo AY-3-8910 (reescrevendo o registrador de direção a
cada varredura), modo de entrada escolhido por quem começa,
desenho incremental com save-under, temporização compensada
por dt, página de variáveis do modo de jogo reinicializada com
placar espelhado e serviços de IRQ da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): nave, inimigos, cápsula e anel de acreção precisam
  se distinguir de relance pela cor. **CSS=0** (verde, amarelo,
  azul, vermelho) foi escolhido deliberadamente: azul é o
  espaço e o núcleo vazio do buraco (um vazio cercado pelos
  anéis), vermelho é o anel de acreção externo e os drones,
  amarelo é o anel interno, a nave e as cápsulas, verde é o
  HUD e os caçadores. O CSS=1 (buff, ciano, magenta, laranja)
  foi descartado: tiraria o azul do espaço e o verde.
- O fundo (espaço, estrelas e o disco do buraco) é desenhado
  uma vez; a cada quadro só as fagulhas em órbita e as
  entidades que mudam são apagadas e redesenhadas, com
  **save-under** (os bytes da VRAM sob cada sprite são
  guardados antes de desenhar e restaurados ao apagar, na
  ordem inversa) — nada de apagar a tela toda a cada quadro.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/100).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio
  do quadro. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **Arena única com um buraco negro no centro** (anel de
  acreção vermelho/amarelo com fagulhas em órbita e núcleo
  vazio). A **gravidade atrai tudo** — nave, inimigos,
  cápsulas e tiros — e fica mais forte perto do centro: a
  40 px puxa menos que a propulsão, a 15 px puxa mais que ela,
  então perto demais só o embalo (órbita) salva. Cair no
  horizonte perde uma vida; um bipe avisa a proximidade.
- **A nave voa com inércia** (física subpixel de 1/256 px):
  as direções são propulsão que acelera, não movimento direto;
  soltou, ela guarda o embalo e orbita. O tiro sai na direção
  da última propulsão (o ponto vermelho é o nariz), somado ao
  embalo da nave, e também é curvado pela gravidade.
- **Inimigos**: drones vermelhos nascem nos cantos com embalo
  tangencial, são puxados pelo buraco e perseguem a nave de
  leve; do nível 2 surgem **caçadores** verdes, mais rápidos e
  com 2 pontos de vida. Drone vale **150**, caçador **250**
  (acerto que não destrói, **25**). Inimigo que o buraco
  devora dá **100** de bônus — atrair o inimigo para o
  horizonte também é estratégia. Encostar num inimigo perde
  vida.
- **Cápsulas de resgate** surgem longe do buraco com embalo
  tangencial e vão espiralando para o centro: resgatar
  (encostar) vale **300** pontos e **+500 de energia**; se
  cair no buraco, é perdida. A cada **4 cápsulas resgatadas o
  nível sobe** (+500, gravidade mais forte, mais inimigos e
  nascimento mais rápido, até 6 de cada vez).
- **Energia**: a propulsão e o tempo consomem; sem energia
  não há propulsão (a nave fica à deriva, só com o embalo e a
  gravidade — atirar continua possível). Resgatar cápsula é o
  reabastecimento. Começa com **3 vidas**, vida extra a cada
  **8000** pontos, renasce no canto com embalo tangencial e
  invulnerabilidade temporária piscando. Recorde guardado
  enquanto o programa estiver ligado; telas de título e fim
  de jogo.
- Som AY original: tiro, resgate, alerta de proximidade,
  impacto, explosão, morte e fanfarra de nível.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Propulsão cima/baixo | `Q` / `A` | cima / baixo |
| Propulsão esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Atirar | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
é propulsão para cima; no modo joystick, o mesmo ponto
elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da
máquina/DIP switches do MAME a opção **"JOYSTICK A (P1)
keyboard mapping" = On**: sem ela o joystick 1 não entra na
matriz e nenhum código do jogo consegue ligá-la de dentro. O
teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`black-hole.wav`** (fita em áudio; o
jogo tem quase 16 KB, então o carregamento leva alguns
minutos).

1. Copie `black-hole.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina
   rodando) → **File Manager → Cassette** → selecione
   `black-hole.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `black-hole-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play
  e, no prompt `OK`, digite **`RUN`**. Rebobine antes de
  qualquer nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/black-hole.c` — código-fonte completo e original
  (~1710 linhas, com o motor reaproveitado dos portes
  anteriores).
- `black-hole.bin` / `black-hole.cas` / `black-hole.wav` —
  principal (modo de jogo/TLOAD, origem `0x0100`, 15.839
  bytes; BSS termina em `0x3EDF`, folga de 288 bytes até
  `0x3FFF` nos 16 KB da máquina base).
- `black-hole-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (15.592 bytes; o BSS passa de `0x3FFF`,
  como no Pitfall! — na máquina base de 16 KB prefira a
  principal).
- `black-hole.map` / `black-hole-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `black-hole-v1.zip` — pacote com fontes, fitas, prévias,
  README, build e teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o black-hole src/black-hole.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o black-hole-basic src/black-hole.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanho da principal
  conferido contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do
  AY simulada impondo a direção do reg7 (começando com a
  direção errada de propósito): **32/32 verificações** — vídeo
  CG6, reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1
  próprio, título com núcleo vazio cercado pelos anéis, `M`
  começando no modo teclado com 3 vidas/energia cheia/nível
  1, gravidade puxando a nave parada para o buraco,
  propulsão `Q`/`A`/`O`/`P` com inércia ao soltar, `M`
  atirando, inimigos nascendo, tiro destruindo drone e
  pontuando, resgate de cápsula dando energia/bônus e a 4ª
  subindo o nível, buraco devorando inimigo com bônus e
  cápsula perdida, sem energia sem propulsão, cair no buraco
  perdendo vida e renascendo, colisão perdendo vida, fogo
  começando no modo joystick com direções e tiro funcionando.
  `preview.png` e `preview-title.png` saíram daí (a prévia do
  jogo guarda o melhor quadro de uma janela, com a nave
  visível).
- **Não provado pelo smoke test:** carregamento da fita,
  cores exatas, ritmo/velocidade e leitura de
  teclado/joystick de tela no MAME4droid de verdade — é o
  teste do Marcelo. Se algo parecer errado, uma foto da tela
  ajuda a diagnosticar.

## Limitações declaradas

- Arena única e regras recriadas a partir de descrições
  públicas; não é uma cópia fiel de telas, inimigos ou
  pontuação do original de PC-6001, e não há rolagem nem
  fases com desenho próprio — a dificuldade sobe por nível
  (gravidade, quantidade e ritmo dos inimigos).
- A nave é um sprite simétrico com nariz indicando a direção
  do tiro; não há rotação do desenho da nave em 8 direções.
- A versão BASIC de reserva passa de `0x3FFF` no BSS (como a
  do Pitfall!); a principal (TLOAD) cabe nos 16 KB da máquina
  base com folga.
- Sem música de fundo; os efeitos são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de gravidade/
  propulsão/energia depois do primeiro teste real e, se
  quiser, nave girando em 8 direções.
