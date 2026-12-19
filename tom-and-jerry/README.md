# TOM AND JERRY — MC-1000

Conversão homebrew para o **CCE MC-1000** (z88dk, alvo `+mc1000`),
sequência 11 do conjunto **Jogos PC 6001 - MC 1000**, a partir da
descrição do jogo publicado na revista japonesa Micom Basic
(dez/1984) para o NEC PC-6001 (Mode 1 Page 2): Tom move-se em
8 direções, come os ratos, arma ratoeiras com o espaço e perde
se 5 ratos aparecerem juntos.

**Implementação original**: nenhum código, gráfico, texto ou som
do original foi copiado. Sala, desenhos, regras de apoio
(queijo-isca, níveis, móveis) e sons foram criados do zero para
o hardware do MC-1000.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: azul é o Tom e as paredes, amarelo é o
  assoalho e o queijo, vermelho é o tapete, as ratoeiras e os
  ratos, verde são a mesa, a estante e o HUD. O CSS=1 (buff,
  ciano, magenta, laranja) tiraria o azul do gato e o verde
  dos móveis. O CG6 (e não o RG6/HGR de 256×192 em 2 cores) é
  o modo certo aqui porque a sala pede cor para distinguir
  gato, ratos, armadilhas e móveis de relance.
- Desenho **incremental**: a sala é desenhada uma vez; Tom e
  ratos usam **save-under** (bytes da VRAM sob o sprite
  guardados antes de desenhar e restaurados ao apagar);
  ratoeiras e queijo são redesenhados/repintados só nas suas
  caixas. Nada de apagar a tela toda a cada quadro.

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
  são encadeados**. A IRQ de 368 Hz é própria (só conta ticks),
  o movimento é compensado por dt e entrada/som/desenho são
  diretos no hardware: matriz do teclado lida pelo AY-3-8910,
  reescrevendo o registrador de direção (reg7) a cada
  varredura.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- Tom está numa sala com 4 tocas nos cantos, mesa, sofá,
  estante (bloqueiam a passagem) e tapete. Os ratos saem das
  tocas um a um — o primeiro já está na sala — e fogem do Tom
  quando ele se aproxima.
- **Comer um rato encostando nele: 100 pontos.** **Ratoeira
  que pega um rato: 150 pontos** (a armadilha é consumida).
  Até **3 ratoeiras** armadas ao mesmo tempo; a ratoeira é
  colocada à frente do Tom, na direção em que ele olha (vale
  para as 8 direções), leva um instante para armar (arco azul)
  e fica pronta com o arco vermelho. **Pisar numa ratoeira
  armada atordoa o Tom** por ~1,5 s — e os ratos aproveitam.
- **Se 5 ratos estiverem juntos na sala, a partida acaba.**
  O HUD mostra `RATOS n/5` (vermelho a partir de 4). Os ratos
  novos chegam cada vez mais rápido: a cada **8 ratos comidos**
  sobe o nível e o intervalo entre chegadas diminui (de ~6 s
  até ~2,5 s); nos níveis altos os ratos também correm mais.
- De tempos em tempos aparece um **queijo**: os ratos vão
  atrás dele (ótimo para atraí-los para uma ratoeira). Se o
  Tom pegar o queijo, são **50 pontos**; se um rato comer
  primeiro, ele fica **veloz** por alguns segundos.
- Recorde guardado enquanto o programa estiver ligado; telas
  de título e de fim de jogo. Som AY original: nhac ao comer,
  estalo da ratoeira, guincho do rato novo, atordoamento,
  queijo, nível novo e fim de jogo.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover (8 direções) | `Q` sobe, `A` desce, `O`/`P` lados; combine p/ diagonais | direcional, incl. diagonais |
| Armar ratoeira | espaço ou `M` | botão de fogo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping"
= On**: sem ela o joystick 1 não entra na matriz e nenhum
código do jogo consegue ligá-la de dentro. O teclado virtual
funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`tom-and-jerry.wav`** (fita em áudio; o
jogo tem ~14,6 KB, então o carregamento leva alguns minutos).

1. Copie `tom-and-jerry.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando)
   → **File Manager → Cassette** → selecione
   `tom-and-jerry.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `tom-and-jerry-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play
  e, no prompt, **`RUN`**. Rebobine antes de qualquer nova
  tentativa.

## Arquivos

| Arquivo | O que é |
|---|---|
| `tom-and-jerry.wav` / `.cas` | fita principal (modo de jogo, `TLOAD`) |
| `tom-and-jerry-basic.wav` / `.cas` | fita reserva (`LOAD` + `RUN`) |
| `tom-and-jerry.bin`, `tom-and-jerry-basic.bin` | binários crus das duas versões |
| `src/tom-and-jerry.c` | código-fonte completo (original) |
| `build.sh` | recompila as duas fitas (z88dk local do Freeway ou do PATH) |
| `tests/smoke_z80.py` | smoke test em emulador Z80 genérico |
| `preview.png`, `preview-title.png` | prévias geradas pelo smoke test |
| `tom-and-jerry-v1.zip` | pacote v1 com todos os arquivos acima |

Tamanhos: binário principal **14.643 bytes** (origem `0x0100`),
versão BASIC **14.396 bytes**; fitas WAV geradas com
`-Cz--audio -Cz--fast` (ritmo rápido, para emulador; para
hardware real, recompilar sem `-Cz--fast`).

## Testes e limites

- Smoke test (`python3 tests/smoke_z80.py tom-and-jerry`)
  **25/25 verificações**: vídeo CG6 (porta `0x80=0x98`), reg7
  do AY reescrito a cada varredura sem violação de direção,
  página do modo de jogo inicializada, vetor IM1 próprio,
  título e sala desenhados nas 4 cores, começo por `M`
  (teclado) e pelo fogo (joystick), movimento cardinal e
  diagonal nos dois modos (8 direções), espaço/fogo armando
  ratoeira, ratoeira pegando rato (+150), Tom comendo rato
  (+100), placar espelhado em `MC_SCOREA` e o 5º rato junto
  encerrando a partida.
- O que o smoke test **não** prova: carregamento da fita,
  cores exatas, ritmo e leitura do teclado/joystick no
  aparelho — isso só o teste no MAME4droid confirma. Se algo
  parecer errado na tela, uma foto ajuda a diagnosticar.
- Interpretação adotada da regra original: perde-se quando
  **5 ratos estão simultaneamente** na sala (o HUD conta
  `n/5`). Queijo-isca, níveis, móveis, atordoamento e
  pontuações são acréscimos originais desta conversão, não
  necessariamente do jogo de revista.
- Um jogador; sem pausa. Os nomes Tom and Jerry são dos seus
  respectivos detentores; esta é uma conversão homebrew sem
  afiliação, feita a partir da descrição das regras.
