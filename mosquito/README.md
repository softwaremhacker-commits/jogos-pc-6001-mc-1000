# MOSQUITO — MC-1000

Conversão homebrew para o **CCE MC-1000** (z88dk, alvo `+mc1000`),
sequência 12 do conjunto **Jogos PC 6001 - MC 1000**, a partir da
descrição catalogada do jogo publicado na revista japonesa Micom
Basic (jan/1985) para o NEC PC-6001 (Mode 1, Page 2): mover a lata
de spray e borrifar mosquitos, com 20 tiros, fases sucessivas e
obstáculos que bloqueiam o spray.

**Implementação original**: nenhum código, gráfico, texto ou som do
original foi copiado. Sala, desenhos, regras de apoio (cota por
fase, picadas, bônus) e sons foram criados do zero para o hardware
do MC-1000.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: azul é a parede da noite e o vidro da janela,
  amarelo é o assoalho, a lua e o corpo dos mosquitos, vermelho é
  a lata de spray e o quadro, verde são o abajur, as prateleiras,
  o tapete e o HUD. O CSS=1 (buff, ciano, magenta, laranja)
  tiraria o azul da noite e o verde dos móveis. O CG6 (e não o
  RG6/HGR de 256×192 em 2 cores) é o modo certo aqui porque a
  sala pede cor para distinguir lata, mosquitos e obstáculos de
  relance.
- Desenho **incremental**: a sala é desenhada uma vez por fase;
  lata e mosquitos usam **save-under** (bytes da VRAM sob o sprite
  guardados antes de desenhar e restaurados ao apagar) e as
  partículas do spray são apagadas repintando a cor do fundo.
  Nada de apagar a tela toda a cada quadro.

## Modo de jogo do MC-1000

- Fita principal com `zcc +mc1000 -subtype=gaming` (startup=2):
  carregamento por **TLOAD**, origem `0x0100`, entrada em
  `0x0200`, página de variáveis do modo de jogo em
  `0x0100`–`0x01FF`.
- Na partida, a página é **reinicializada** nos valores seguros
  do cabeçalho do crt0 (música/shape desligados com `0xFF`,
  ganchos `MC_JOB`/`MC_JOBM` como `RET`, `MC_KEY0` sem tecla
  pendente, placares zerados) e o **placar é espelhado** em
  `MC_SCOREA`/`MC_SCOREB` (pontos/10, teto 255).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**. A IRQ de 368 Hz é própria (só conta ticks), o
  movimento é compensado por dt e entrada/som/desenho são diretos
  no hardware: matriz do teclado lida pelo AY-3-8910, reescrevendo
  o registrador de direção (reg7) a cada varredura.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- A **lata de spray** move-se em 4 direções pela parte baixa da
  sala e borrifa **para cima**, num cone de partículas. Cada
  aperto do fogo gasta **1 dos 20 tiros da fase** e a borrifada
  dura cerca de meio segundo.
- **Mosquitos** entram pela janela e pela esquerda, voam em onda
  senoidal batendo as asas e, depois de alguns segundos, mergulham
  na lata. Mosquito dentro do cone cai: **100 pontos**. Se um
  **obstáculo** (abajur pendurado, prateleira ou quadro) estiver
  entre o bico da lata e o mosquito, o spray é **bloqueado** — as
  partículas também morrem ao bater no obstáculo. Posicionar a
  lata para ter linha livre é o coração do jogo.
- Cada fase tem uma **cota** de mosquitos (7 na fase 1, +1 por
  fase, teto 12). Cumprir a cota avança de fase com **bônus de
  50 pontos por tiro restante** e 20 tiros novos. São 4 arranjos
  de obstáculos que se repetem, com mosquitos mais numerosos,
  mais rápidos e mergulhando mais cedo a cada fase.
- **3 corações**: mosquito que encosta na lata ou escapa pelo
  assoalho pica e tira um coração (com breve invulnerabilidade
  piscando); a cada 3 fases um coração é recuperado, até o teto
  de 3. A partida termina com 3 picadas ou ao **acabar os 20
  tiros sem cumprir a cota**. Recorde guardado enquanto o
  programa estiver ligado; telas de título e fim de jogo.
- HUD com pontos, fase, corações, tiros restantes (número e
  barrinha de 20) e alvo (mortos/cota). Som AY original: ruído
  do spray, queda do mosquito, picada, bloqueio, fanfarra de
  fase e fim de jogo.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover a lata | `O`/`P` lados, `Q` sobe, `A` desce | direções (ou `Y`/`1`/`I`) |
| Borrifar | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`mosquito.wav`** (fita em áudio; o jogo tem
cerca de 15 KB, então o carregamento leva alguns minutos).

1. Copie `mosquito.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `mosquito.wav`. (Só
   estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `mosquito-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no prompt
  `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/mosquito.c` — código-fonte completo e original (1.620
  linhas, com o motor reaproveitado dos portes anteriores).
- `mosquito.bin` / `mosquito.cas` / `mosquito.wav` — principal
  (modo de jogo/TLOAD, origem `0x0100`, 15.439 bytes; BSS
  termina em `0x3D4F`, folga de 689 bytes até `0x3FFF` nos
  16 KB da máquina base).
- `mosquito-basic.bin` / `.cas` / `.wav` — reserva `LOAD` + `RUN`
  (15.192 bytes).
- `mosquito.map` / `mosquito-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `mosquito-v1.zip` — pacote com fontes, testes, prévias e as
  duas fitas (principal e BASIC).

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o mosquito src/mosquito.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o mosquito-basic src/mosquito.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **29/29 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com fase 1/20 tiros/
  cota 7/3 corações, sala nas 4 cores, `P`/`O`/`Q`/`A` movendo a
  lata nas 4 direções, nascimento de mosquitos, `M` borrifando e
  gastando tiro, cone livre matando (+100) com placar espelhado
  em `MC_SCOREA`, obstáculo bloqueando o spray com o mosquito
  sobrevivendo atrás do abajur, cota cumprida avançando para a
  fase 2 com 20 tiros novos, último tiro sem cota encerrando o
  jogo, picada tirando coração, fogo começando no modo joystick
  com direita/cima/baixo e borrifada funcionando.
  `preview.png` e `preview-title.png` saíram daí (a prévia do
  jogo guarda o melhor quadro de uma janela durante a borrifada).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- Recriação a partir da **descrição catalogada** do jogo de
  revista (mover a lata, borrifar, 20 tiros, fases, obstáculos);
  o original não foi consultado em código, arte ou listagem. A
  cota por fase, os 3 corações, o mergulho dos mosquitos, o bônus
  por tiro restante e os 4 arranjos de obstáculos são regras de
  apoio criadas para esta versão.
- A lata borrifa **só para cima** (o cone não inclina); a mira é
  o posicionamento da lata em 4 direções.
- O bloqueio é calculado por amostragem do segmento bico→
  mosquito contra os retângulos dos obstáculos; nas bordas, um
  mosquito colado ao obstáculo pode cair ou escapar por um pixel.
- Mosquitos sobrepostos podem deixar um rastro de um quadro ao
  se cruzarem (save-under clássico); some no quadro seguinte.
- Sem música de fundo; os efeitos são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: cone inclinável, mosquito dourado de
  bônus e ajuste fino de velocidade/cota depois do primeiro
  teste real.
