# SHAMUS MC-1000

Conversão homebrew inspirada no clássico detetive de salas
(Shamus, cartucho norte-americano de PC-6001A), recriada do zero
em C para o **CCE MC-1000** (z88dk, alvo `+mc1000`). Código,
salas, desenhos e sons são originais — nenhum código, gráfico,
mapa ou som do cartucho original foi copiado. Sequência 13 do
conjunto **Jogos PC 6001 - MC 1000**, pedido de Marcelo Coelho
Silva em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo AY-3-8910
(reescrevendo o registrador de direção a cada varredura), modo de
entrada escolhido por quem começa, desenho incremental com
save-under sem apagar a tela, temporização compensada por dt,
página de variáveis do modo de jogo reinicializada com placar
espelhado e serviços de IRQ da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a sala vista de cima pede cor para separar piso,
  paredes, móveis, robôs e itens de relance. **CSS=0** (verde,
  amarelo, azul, vermelho) foi escolhido deliberadamente: azul
  escuro é o piso, verde são as paredes e o sobretudo do
  detetive, amarelo é o rosto, as chaves, as gemas e o troféu,
  vermelho são os robôs, os móveis e as grades do cofre. O CSS=1
  (buff, ciano, magenta, laranja) foi descartado: tiraria o azul
  do piso e o verde das paredes, as duas cores que dão a leitura
  de "sala".
- A sala é desenhada uma vez na transição. Dentro dela, só as
  entidades que mudam são apagadas e redesenhadas, com
  **save-under** (os bytes da VRAM sob cada entidade são
  guardados antes de desenhar e restaurados ao apagar) — nada de
  apagar a tela toda a cada quadro.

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

- **16 salas interligadas em grade 4×4**, com portas nos quatro
  lados (batentes amarelos), móveis que bloqueiam a passagem e
  o tiro, e 3 robôs por sala: um patrulha na horizontal, um na
  vertical e um **caçador** (corpo amarelo) que persegue o
  detetive. Robô destruído vale **100 pontos**; encostar num
  robô perde uma vida.
- **Objetivo de cada nível**: recolher **chaves** (250 pontos,
  salas 3, 5, 8, 9 e 14), abrir com uma chave uma das **portas
  gradeadas do cofre** (sala 16, entradas pela sala 15 ou pela
  sala 12 — a chave é consumida e a grade fica aberta no nível)
  e pegar o **troféu** (1000 pontos). Completar o nível volta à
  sala 1 com itens e grades renovados e robôs mais rápidos a
  partir do nível 3.
- **Itens**: gemas valem **500 pontos** (salas 2, 7, 10 e 13) e
  o coração da sala 11 dá **vida extra** (até 5) e 500 pontos.
  O HUD mostra pontos, vidas, chaves na mão, sala, nível e robôs
  destruídos.
- **A sombra perseguidora**: demorar numa sala (cerca de 24 s no
  nível 1, menos nos seguintes) faz aparecer a sombra — vulto
  verde de olhos vermelhos, **indestrutível** (tiro não adianta),
  que atravessa os móveis e persegue o detetive. Encostar nela
  perde uma vida. Trocar de sala despista a sombra e zera o
  relógio da demora.
- Começa com **3 vidas**; ao perder uma, renasce na sala 1 com
  invulnerabilidade piscando por alguns segundos (chaves e itens
  já pegos são mantidos). Recorde guardado enquanto o programa
  estiver ligado; telas de título, fim de jogo e caso resolvido.
- Som AY original: tiro, explosão do robô, item, porta do cofre,
  chegada da sombra, morte e fanfarra do nível.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover (e virar) | `O`/`P` lados, `Q` sobe, `A` desce (ou `Y`/`1`/`I`) | direções (ou `Y`/`1`/`I`) |
| Atirar na direção encarada | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`shamus.wav`** (fita em áudio; o jogo tem
cerca de 15 KB, então o carregamento leva alguns minutos).

1. Copie `shamus.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `shamus.wav`. (Só
   estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `shamus-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no prompt
  `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/shamus.c` — código-fonte completo e original (1414
  linhas, com o motor reaproveitado dos portes anteriores).
- `shamus.bin` / `shamus.cas` / `shamus.wav` — principal (modo
  de jogo/TLOAD, origem `0x0100`, 15.246 bytes; BSS termina em
  `0x3C8E`, folga de 881 bytes até `0x3FFF` nos 16 KB da máquina
  base).
- `shamus-basic.bin` / `.cas` / `.wav` — reserva `LOAD` + `RUN`
  (14.999 bytes).
- `shamus.map` / `shamus-basic.map` — símbolos do build (o smoke
  test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `shamus-v1.zip` — pacote com todos os arquivos acima.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o shamus src/shamus.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o shamus-basic src/shamus.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **29/29 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado na sala 1 com 3 vidas,
  mover nas quatro direções (`O`/`P`/`Q`/`A`, com `Q` subindo
  sem cancelar), atirar com `M`, cruzar a porta leste para a
  sala seguinte, pegar a chave pontuando 250, tiro destruindo
  robô (+100), grade do cofre barrando sem chave e abrindo com
  chave (consumida), troféu completando o nível e voltando à
  sala 1, sombra aparecendo após demorar na sala, robô
  encostando tirando vida com renascimento, e fogo começando no
  modo joystick com direita/baixo/atirar funcionando.
  `preview.png` e `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **16 salas** numa grade 4×4 gerada por regra (móveis e robôs
  mudam de vaga por sala/nível); o original tem um labirinto
  maior, com mais tipos de robô e salas especiais.
- Só as duas portas do cofre são gradeadas; as demais portas
  estão sempre abertas, e há chaves de sobra (5 para 2 grades).
- A sombra aparece por tempo de permanência na sala e some ao
  trocar de sala; não há a escalada de perigo do original nem
  robôs atirando de volta.
- Um tiro por vez, sempre na direção encarada (sem diagonais);
  os robôs renascem ao reentrar na sala.
- Sem a voz digitalizada nem os sons do original; os efeitos são
  originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: mais salas/tipos de robô, robôs que
  atiram nos níveis altos e ajuste fino de velocidade depois do
  primeiro teste real.
