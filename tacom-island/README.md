# TACOM ISLAND MC-1000

Conversão homebrew do jogo de ação em ilha **Tacom Island**
(ONION software, PC-6001 RAM16K Page1, 1982, primeiro da
"Island series"), recriada do zero em C para o **CCE MC-1000**
(z88dk, alvo `+mc1000`) a partir apenas da descrição pública
do jogo: atravessar a ilha coletando itens, desviando de
inimigos e obstáculos, e avançar para as fases seguintes.
Nenhuma ROM, código, arte ou som do original foi copiado ou
consultado; desenhos, fases, regras detalhadas e sons são
originais. Sequência 05 do conjunto **Jogos PC 6001 - MC 1000**,
pedido de Marcelo Coelho Silva em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall! MC-1000): modo de jogo do MC-1000, IRQ
própria de 368 Hz só contando ticks, leitura direta da matriz
pelo AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental sem apagar a tela, temporização compensada por dt,
página de variáveis do modo de jogo reinicializada com placar
espelhado e serviços de IRQ da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a ilha vista de cima pede cor para se ler de
  relance. **CSS=0** (verde, amarelo, azul, vermelho) foi
  escolhido deliberadamente: azul é o mar ao redor e as pedras,
  amarelo é a areia, verde é a mata e as palmeiras, vermelho
  são os caranguejos, a jangada e os baús do tesouro. O CSS=1
  (buff, ciano, magenta, laranja) foi descartado: o mar ficaria
  magenta e não haveria verde, as duas cores que definem a cena.
- A ilha (mar, areia, mata, palmeiras, pedras, tesouros e
  jangada) é desenhada uma vez por fase. Dentro da fase, só as
  entidades que se movem (explorador, inimigos e pedra
  arremessada) são apagadas e redesenhadas, com **save-under**
  (os bytes da VRAM sob cada sprite são guardados antes de
  desenhar e restaurados ao apagar) — nada de apagar a tela
  toda a cada quadro.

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

- **5 ilhas de tela única**, cada uma com seu arranjo de
  palmeiras e pedras sólidas. Em cada ilha, **coletar todos os
  tesouros** (6 na primeira, até 10 na quinta, **100 pontos**
  cada) e **alcançar a jangada no topo** antes de o tempo
  acabar (90 s na primeira ilha, 5 s a menos por ilha). A
  jangada só recebe com todos os tesouros — a bandeira fica
  verde quando liberada.
- **Inimigos em patrulha**: caranguejos na horizontal, cobras
  na vertical e morcegos em diagonal (3 na primeira ilha, até
  6 na quinta, mais rápidos a partir da terceira). Encostar
  num inimigo acordado perde uma vida (3 no total, vida extra
  ao chegar à 4ª ilha) e renasce na praia, mantendo os
  tesouros já coletados; deixar o tempo acabar também perde
  vida e reinicia o relógio.
- **Fogo arremessa uma pedra** na direção em que o explorador
  olha: acertar um inimigo o **atordoa por 5 segundos**
  (**+50 pontos**), com estrelinhas sobre a cabeça. A pedra
  para em palmeiras e pedras.
- Fechar a ilha dá bônus de **250 × número da ilha + 5 por
  segundo restante**. Fechar a 5ª ilha é vitória. Recorde
  guardado enquanto o programa estiver ligado; telas de
  título, fim de jogo e vitória.
- Som AY original: arremesso, tesouro, atordoamento, batida,
  fase completa, vitória e passos.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover | `O`/`P` lados, `Q` sobe, `A` desce | direções do joystick |
| Arremessar pedra | `M` ou espaço | botão de fogo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`tacom-island.wav`** (fita em áudio; o jogo
tem cerca de 15,5 KB, então o carregamento leva alguns minutos).

1. Copie `tacom-island.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `tacom-island.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `tacom-island-basic.wav`, monte
  do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/tacom-island.c` — código-fonte completo e original
  (1.446 linhas, com o motor reaproveitado dos portes
  anteriores).
- `tacom-island.bin` / `tacom-island.cas` / `tacom-island.wav` —
  principal (modo de jogo/TLOAD, origem `0x0100`, 15.545 bytes;
  BSS termina em `0x3DB9`, folga de 583 bytes até `0x3FFF` nos
  16 KB da máquina base).
- `tacom-island-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (15.298 bytes; BSS até `0x3F97`).
- `tacom-island.map` / `tacom-island-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `tacom-island-v1.zip` — pacote com fitas, README, prévias,
  fonte, build e teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o tacom-island src/tacom-island.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o tacom-island-basic src/tacom-island.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos e fim do BSS
  conferidos contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **30/30 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com 3 vidas/ilha 1/6
  tesouros/3 inimigos, `O`/`P`/`Q`/`A` movendo nos quatro
  sentidos, jangada bloqueada sem todos os tesouros, coleta de
  tesouro pontuando com placar espelhado, pedra do `M`
  atordoando inimigo (+50), fechar a ilha avançando para a
  ilha 2 com bônus, encostar em inimigo perdendo vida e
  renascendo na praia, tempo acabando perdendo vida e
  reiniciando o relógio, fogo começando no modo joystick com
  os quatro sentidos funcionando, fechar a ilha 5 como vitória
  e fogo voltando ao título. `preview.png` e
  `preview-title.png` saíram daí (a prévia do jogo guarda o
  melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- Recriação livre a partir da descrição pública (ação em ilha,
  coletar itens desviando de inimigos e obstáculos, fases
  seguintes): as regras detalhadas — 5 ilhas de tela única,
  tesouros, jangada, relógio, pedra que atordoa — são desenho
  original desta conversão, não reprodução de fases ou
  mecânicas internas do original, que não foram consultadas.
- Os inimigos patrulham em linhas fixas e atravessam mata,
  palmeiras e pedras; não perseguem o explorador.
- Quando sprites se sobrepõem por alguns quadros, o save-under
  pode deixar um resíduo passageiro do sprite de baixo.
- Sem música de fundo; os efeitos são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ilhas com rolagem, inimigos que
  perseguem e ajuste fino de velocidade/tempo depois do
  primeiro teste real.
