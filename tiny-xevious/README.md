# TINY XEVIOUS MC-1000 (PL48)

Conversão homebrew de **Tiny Xevious** (Dempa Micomsoft, 1983;
versão NEC PC-6001 em Mode 4/32 KB do clássico Xevious), recriada
do zero em C para o **CCE MC-1000** (z88dk, alvo `+mc1000`). É uma
implementação **original** das regras publicamente descritas do
jogo — shoot'em up vertical com rolagem sobre floresta, rio e
estradas, com duas armas independentes: o **zapper** (tiro para a
frente, contra alvos aéreos) e o **blaster** (bomba lançada na
mira à frente da nave, contra instalações no solo), formações
aéreas, torres que atiram, estrutura escondida no solo e a
nave-mãe ao fim de cada área. Nenhuma ROM foi baixada e nenhum
código, desenho ou som do original foi copiado: terreno, sprites
e sons são originais, feitos para o hardware do MC-1000.
Conjunto **PC 6001 - PL48 + MC 1000**, pedido de Marcelo Coelho
Silva em 2026-12-18.

**Crédito: Preparado por Marcelo Coelho Silva.**

## Requisito: ROM B + PL48 (48 KB)

**Este jogo exige a ROM B e a expansão PL48 (48 KB)** — como o
original exigia 32 KB/Mode 4 no PC-6001, ele não cabe nos 16 KB
da máquina base: o binário principal tem 20.533 bytes e a BSS
termina em `0x5135`. Com a PL48, sobra folga ampla até a VRAM em
`0x8000`. Não tente carregar na máquina de 16 KB sem a expansão.

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Canyon Climber): modo de jogo do MC-1000, IRQ própria
de 368 Hz só contando ticks, leitura direta da matriz pelo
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
  2 cores): sem cor não se separa de relance rio, estrada, alvo
  terrestre e alvo aéreo — a leitura instantânea das duas
  camadas é o coração do Xevious. **CSS=0** (verde, amarelo,
  azul, vermelho) foi escolhido deliberadamente: verde é a
  terra/floresta, azul é o rio, amarelo são as estradas, o
  desenho no solo e a nave, vermelho são os inimigos e as
  instalações. O CSS=1 (buff, ciano, magenta, laranja) tiraria o
  verde da floresta e o azul do rio, as duas referências do
  cenário.
- A rolagem é **incremental**: a faixa de jogo da VRAM desce em
  blocos de 4 pixels a cada 4 quadros com `LDDR` e só as linhas
  novas do topo são calculadas (terreno procedural: rio
  meandrante, estradas com pontes, mata pontilhada e desenho
  geométrico no solo a cada 512 pixels). As entidades apagam
  restaurando o fundo salvo sob elas (**save-under**, na ordem
  inversa do desenho) antes do deslocamento — nada de apagar a
  tela toda a cada quadro.

## Regra do projeto: modo de jogo do MC-1000

Pedido do Marcelo: **usar o modo de jogo (gaming mode) do MC-1000
na implementação de jogos**. Como ficou usado aqui:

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

- A nave voa livre pela metade inferior da tela sobre o terreno
  que rola. A **mira da bomba** fica sempre à frente da nave e
  **pisca em vermelho** quando um alvo terrestre (ou a estrutura
  escondida) está dentro do raio da explosão.
- **Zapper** (tiro): só acerta alvos **aéreos** — discos em
  formação (100 pontos), dardos diagonais (150) e giradores que
  balançam de um lado para o outro (200).
- **Blaster** (bomba): voa da nave até a mira e explode lá,
  acompanhando a rolagem — o alvo que estava na mira no
  lançamento continua nela na explosão. Só destrói alvos
  **terrestres**: cúpulas (200), tanques (250) e torres que
  atiram na nave (300).
- **Sol escondido:** uma vez por área, uma estrutura enterrada
  passa sob o terreno; a mira pisca sobre ela mesmo invisível.
  Bombardear o ponto revela a torre e vale **1.000 pontos**.
- **Áreas:** cada área tem 1.800 pixels de rolagem (cerca de um
  minuto). No fim, a rolagem pausa e surge a **nave-mãe** (48×24),
  que atravessa o topo atirando em leque e soltando discos; só o
  **núcleo pulsante** recebe dano do zapper. Derrubá-la vale
  **2.000 pontos** e abre a área seguinte, com formações e
  instalações mais frequentes e torres atirando mais rápido.
- **3 vidas**, vida extra a cada 10.000 pontos (máximo de 5).
  Perde vida ao colidir com inimigo aéreo, tiro inimigo ou a
  nave-mãe; renasce embaixo com invulnerabilidade piscando.
  Recorde guardado enquanto o programa estiver ligado; telas de
  título e fim de jogo. O HUD mostra pontos, área e vidas.
- Som AY original: zapper, bomba caindo, explosões aérea e no
  solo, tiro inimigo, morte e fanfarra da nave-mãe/estrutura.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover | `O`/`P` lados (ou `Y`/`1`), `Q` sobe, `A` desce | direções (ou `Y`/`1` nos lados) |
| Zapper (aéreos) | `M` (segurar repete) | botão de fogo |
| Blaster (solo) | espaço | botão de fogo (junto com o zapper) |
| Título/fim: começar/voltar | `M` | botão de fogo (ou `9`) |

O joystick tem um botão só, então o fogo dispara zapper e bomba
juntos (a bomba tem recarga própria, mais longa); no teclado as
duas armas são independentes, como no original. Não misture os
modos no meio da partida: no modo teclado, `Q` sobe; no modo
joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`tiny-xevious.wav`** (fita em áudio; o jogo
tem 20,5 KB, então o carregamento leva alguns minutos). Lembre:
**exige a configuração com ROM B + PL48 (48 KB)**.

1. Copie `tiny-xevious.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 com a PL48/ROM B** até
   o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `tiny-xevious.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `tiny-xevious-basic.wav`, monte
  do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/tiny-xevious.c` — código-fonte completo e original
  (1.897 linhas, com o motor reaproveitado dos portes
  anteriores).
- `tiny-xevious.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, **20.533 bytes**; BSS termina em
  `0x5135`, dentro dos 48 KB da PL48 e abaixo da VRAM).
- `tiny-xevious-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (**20.286 bytes**; BSS até `0x5313`, também
  exige a PL48).
- `tiny-xevious-v1.zip` — pacote v1 com as duas fitas WAV, este
  README e as prévias.
- `tiny-xevious.map` / `tiny-xevious-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo (nave, mira
  sobre a cúpula, disco aéreo e instalações) e do título
  capturadas nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o tiny-xevious src/tiny-xevious.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o tiny-xevious-basic src/tiny-xevious.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 48 KB da PL48 (principal 20.533 bytes, BSS até
  `0x5135`).
- Smoke test em emulador Z80 genérico (sem BIOS, pilha em
  `0x7FFF`), matriz do AY simulada impondo a direção do reg7
  (começando com a direção errada de propósito): **30/30
  verificações** — vídeo CG6 CSS=0, reg7 no título e reescrito
  nas varreduras, linhas Y0/Y1/Y4/Y5/Y7, variáveis do modo de
  jogo, vetor IM1 próprio, título, `M` começando no modo teclado
  com 0 pontos/3 vidas/área 1, cenário nas 4 cores, movimento
  nos quatro sentidos (`P`/`O`/`Q`/`A`), rolagem avançando,
  zapper derrubando alvo aéreo e pontuando, mira travando no
  alvo terrestre, bomba explodindo na mira e destruindo a
  instalação do solo, colisão aérea perdendo vida e renascendo,
  fim da área chamando a nave-mãe, tiro no núcleo derrubando-a
  e avançando para a área 2 com 2.000 pontos, game over e
  recomeço, fogo começando no modo joystick com
  direita/cima/baixo e fogo disparando zapper e bomba juntos.
  `preview.png` e `preview-title.png` saíram daí (a prévia do
  jogo guarda o melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita na
  configuração ROM B + PL48, cores exatas, ritmo/velocidade e
  leitura de teclado/joystick de tela no MAME4droid de verdade
  — é o teste do Marcelo. Se algo parecer errado, uma foto da
  tela ajuda a diagnosticar.

## Limitações declaradas

- O terreno é **procedural e original** (rio, estradas, pontes,
  desenho geométrico), não o mapa de 16 áreas do original; as
  áreas se repetem com dificuldade crescente em vez de terem
  traçados próprios.
- Três tipos aéreos e três terrestres, com padrões próprios; não
  há os demais inimigos do clássico (mísseis teleguiados,
  espelhos, etc.) nem a música de fundo — só efeitos AY.
- A rolagem anda em blocos de 4 pixels a cada 4 quadros (o
  `LDDR` da faixa inteira a cada pixel comeria o quadro), e o
  desenho das entidades leva uma fração visível do quadro: o
  ritmo é compensado por dt, mas a imagem pode cintilar um
  pouco, como no Tiny Xevious do PC-6001.
- No joystick, um botão só dispara as duas armas juntas; a
  independência zapper/blaster completa é do teclado (`M` e
  espaço).
- A nave-mãe só recebe dano no núcleo e a rolagem pausa durante
  o confronto; morrer nela mantém o confronto (HP preservado).
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade das
  formações e da recarga da bomba depois do primeiro teste real,
  e música de fundo no canal B do AY se o Marcelo quiser.
