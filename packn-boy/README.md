# PACK'N BOY MC-1000

Conversão homebrew inspirada em Pack'n Boy (Compac, PC-6001,
1982, clone de Pac-Man lançado originalmente como “Pac-Man”),
recriada do zero em C para o **CCE MC-1000** (z88dk, alvo
`+mc1000`). Sequência 01 do conjunto **Jogos PC 6001 - MC 1000**,
pedido de Marcelo Coelho Silva em 2026-12-18.

**Implementação original:** nenhuma ROM foi baixada e nenhum
código, arte ou labirinto do original foi copiado. O labirinto
(16×21), os desenhos e os sons são próprios, recriando as regras
clássicas do gênero.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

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
- **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: azul é o fundo escuro dos corredores, verde
  são as paredes do labirinto, amarelo o herói e as pastilhas,
  vermelho os fantasmas, a porta da casa e a fruta. O CSS=1
  (buff, ciano, magenta, laranja) não tem fundo escuro nem o
  amarelo do herói, e o RG6/HGR (256×192, 2 cores) não
  distinguiria herói, fantasmas e pastilhas. Em 128 de largura,
  o labirinto de 16 colunas × 21 linhas com tiles de 8×8 é o
  que se lê bem: corredor de 1 tile, sprites de 8×8.
- O labirinto é desenhado uma vez por fase. A cada quadro, só
  os bytes da VRAM sob os 5 sprites são restaurados e
  regravados (**save-under**, com as gravações feitas com a
  tela limpa de sprites para sobreposições não deixarem
  rastro), mais os tiles que mudaram (pastilha comida, poder
  piscando, fruta). Nada de apagar a tela toda a cada quadro.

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

- **Labirinto original de 16×21** com **127 pastilhas** (10
  pontos) e **4 pastilhas de poder** (50 pontos, piscando nos
  cantos), **túneis laterais** na linha do meio (fantasmas
  ficam lentos no túnel) e a **casa dos fantasmas** no centro,
  com porta vermelha que só eles atravessam. Comer tudo fecha a
  fase (paredes piscam) e abre a próxima, mais rápida.
- **4 fantasmas com comportamentos distintos**, saindo da casa
  em tempos escalonados:
  - **vermelho, o caçador** — persegue o tile do herói;
  - **verde, a emboscada** — mira 4 tiles à frente do herói;
  - **amarelo, a patrulha** — ronda os quatro cantos em ciclo;
  - **vermelho/verde, o maluco** — escolhe ao acaso nas esquinas.
- **Pastilha de poder inverte os fantasmas** por tempo limitado
  (cerca de 7 s na fase 1, menos a cada fase; piscam no fim):
  eles fogem ao acaso e podem ser comidos em cadeia por
  **200, 400, 800 e 1600** pontos. Comido, o fantasma vira
  **olhos** e volta para a casa pela rota mais curta (direção
  pré-calculada por busca em largura sobre o labirinto,
  empacotada a 2 bits por tile), renasce e sai de novo.
- **Fruta bônus** aparece no centro inferior ao comer 50 e 100
  pastilhas, por cerca de 9 s: vale 100, 300, 500, 700, 1000 ou
  2000 pontos conforme a fase.
- **3 vidas**, vida extra aos **10000** pontos, recorde guardado
  enquanto o programa estiver ligado. A cada fase os fantasmas
  andam mais rápido, saem mais cedo da casa e o poder dura
  menos. HUD com pontos, nível, vidas e fruta da fase; telas de
  título, PRONTO! e fim de jogo.
- A direção apertada fica **na fila** e vira na primeira esquina
  possível; apertar o sentido contrário inverte na hora.
  Velocidades em ponto fixo por entidade (herói um pouco mais
  rápido que os fantasmas na fase 1; assustados, bem mais
  lentos; olhos, bem mais rápidos).
- Som AY original: “uaca” alternado ao comer, sirene do poder,
  subida ao comer fantasma, arpejo da fruta, descida da morte,
  frase do PRONTO!, fanfarra da fase e vida extra.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Subir | `Q` (ou `I`) | cima (ou `I`) |
| Descer | `A` | baixo |
| Esquerda | `O` (ou `Y`) | esquerda (ou `Y`) |
| Direita | `P` (ou `1`) | direita (ou `1`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`packn-boy.wav`** (fita em áudio; o jogo tem
quase 16 KB, então o carregamento leva alguns minutos).

1. Copie `packn-boy.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `packn-boy.wav`. (Só
   estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `packn-boy-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no prompt
  `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/packn-boy.c` — código-fonte completo e original (com o
  motor reaproveitado dos portes anteriores).
- `packn-boy.bin` / `packn-boy.cas` / `packn-boy.wav` — principal
  (modo de jogo/TLOAD, origem `0x0100`, 15.948 bytes; BSS
  termina em `0x3F4C`, folga de 179 bytes até `0x3FFF` nos
  16 KB da máquina base).
- `packn-boy-basic.bin` / `.cas` / `.wav` — reserva `LOAD` +
  `RUN` (15.701 bytes).
- `packn-boy.map` / `packn-boy-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `packn-boy-v1.zip` — pacote com fontes, fitas, prévias e este
  README.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o packn-boy src/packn-boy.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o packn-boy-basic src/packn-boy.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanho da principal
  conferido contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **32/32 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com PRONTO/3 vidas/
  nível 1/131 pastilhas, labirinto desenhado, herói comendo
  pastilha, fantasma saindo da casa, movimento nos 4 sentidos
  pelo teclado (`P`/`O`/`Q`/`A`), poder invertendo os
  fantasmas, comer fantasma assustado por 200 com olhos
  voltando à casa e renascendo, fruta aparecendo nas 50
  pastilhas e sendo comida, túnel lateral atravessando para o
  outro lado, última pastilha fechando a fase e abrindo o
  nível 2 cheio, morte perdendo vida e renascendo, e fogo
  começando no modo joystick com as 4 direções.
  `preview.png` e `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- Labirinto **menor que o clássico** (16×21, 131 pastilhas):
  é o que cabe legível nos 128 px do CG6 com sprites de 8×8.
  Paredes são blocos verdes arredondados, sem o contorno duplo
  do fliperama.
- Personalidades **simples e constantes**: sem ondas de
  dispersão/perseguição alternadas, sem o comportamento fino de
  cada fantasma do original e com escolha de esquina por
  distância de Manhattan ao alvo. A patrulha ronda os cantos e
  o maluco é aleatório, como declarado no título.
- A fruta tem **um desenho só** (o valor muda por fase); a boca
  do herói anima na horizontal (cima/baixo têm um quadro) e as
  pernas dos fantasmas animam por balanço de 1 px — economia
  para caber nos 16 KB junto com o resto.
- Sem intermissões, sem música de abertura e sem sirene de
  fundo contínua; os efeitos são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade e tempos
  de saída/poder depois do primeiro teste real, e ondas de
  dispersão se houver folga de memória.
