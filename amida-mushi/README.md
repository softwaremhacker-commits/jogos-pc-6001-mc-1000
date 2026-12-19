# AMIDA MUSHI MC-1000

Conversão homebrew da ideia clássica da **escada de Amida**
(ghost leg — referência: *Amida Mushi*, Mycom BASIC 1988,
PC-6001 Mode 1 Page 2), recriada do zero em C para o **CCE
MC-1000** (z88dk, alvo `+mc1000`). Sequência 12 do conjunto
**Jogos PC 6001 - MC 1000**, pedido de Marcelo Coelho Silva
em 2026-12-18. Código, desenhos e sons são originais — nenhum
código, gráfico ou som do original foi copiado.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa,
desenho incremental sem apagar a tela, página de variáveis do
modo de jogo reinicializada com placar espelhado e serviços de
IRQ da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a leitura central do jogo é distinguir prêmio de
  armadilha de relance no pé da escada, e isso pede cor.
  **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: verde é o fundo de mata/folhagem onde o
  inseto vive, amarelo são os trilhos, os degraus, a flor e o
  mel, vermelho é o corpo do inseto e as armadilhas (espinho
  e os olhos da aranha), azul são patas/antenas, a folha e a
  aranha. O CSS=1 (buff, ciano, magenta, laranja) foi
  descartado: tiraria o verde do fundo e o vermelho do
  inseto/perigo, as duas cores principais da cena.
- A escada é desenhada uma vez por rodada; durante a descida
  só o inseto muda de lugar (apagando e redesenhando o trecho
  de trilho/degrau sob ele), mais HUD e linha de status quando
  mudam — nada de apagar a tela toda a cada quadro.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/10 e recorde/10, pois o
  placar passa de 255).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não**
  são encadeados: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **Seis trilhos verticais e 11 níveis de degraus horizontais**
  sorteados a cada rodada (degraus do mesmo nível nunca se
  tocam, como na escada de Amida clássica). O inseto desce
  sozinho e **cada degrau o obriga a trocar de trilho** com o
  vizinho — o destino é o resultado dessa troca em cadeia.
- Embaixo de cada trilho espera um resultado, embaralhado a
  cada rodada: **flor +100**, **mel +50**, **folha +20**,
  **nada 0**, **espinho −50** e **aranha −100** (o total nunca
  fica negativo). Dá para ler a escada inteira antes de soltar
  o inseto e planejar a rota.
- O jogador **escolhe o trilho de partida** e, durante a
  descida, tem **3 pulos laterais por rodada** para desviar de
  um degrau indesejado ou corrigir a rota rumo ao prêmio —
  o pulo troca de trilho na hora, mas o degrau seguinte ainda
  manda no caminho.
- **Partida de 5 rodadas**: a cada rodada a escada fica mais
  densa (mais degraus) e, da rodada 3 em diante, a descida
  acelera. Recorde da sessão guardado enquanto o programa
  estiver ligado; telas de título e de fim de partida com
  pontos, prêmios e armadilhas.
- Som AY original: clique de escolha, soltura, troca de
  degrau, pulo lateral, fanfarra do prêmio, tombo da
  armadilha e fim de partida.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Escolher o trilho | `O` / `P` | esquerda/direita |
| Soltar o inseto | `M` ou espaço | botão de fogo |
| Pular de trilho na descida | `O` / `P` | esquerda/direita |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida.

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping"
= On**: sem ela o joystick 1 não entra na matriz e nenhum
código do jogo consegue ligá-la de dentro. O teclado virtual
funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`amida-mushi.wav`** (fita em áudio).

1. Copie `amida-mushi.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando)
   → **File Manager → Cassette** → selecione
   `amida-mushi.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `amida-mushi-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play
  e, no prompt `OK`, digite **`RUN`**. Rebobine antes de
  qualquer nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/amida-mushi.c` — código-fonte completo e original
  (~1200 linhas, com o motor reaproveitado dos portes
  anteriores).
- `amida-mushi.bin` / `amida-mushi.cas` / `amida-mushi.wav` —
  principal (modo de jogo/TLOAD, origem `0x0100`, 10.602
  bytes; BSS termina em `0x2A6A`, folga de ~5,4 KB até
  `0x3FFF` nos 16 KB da máquina base).
- `amida-mushi-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (10.355 bytes).
- `amida-mushi.map` / `amida-mushi-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `amida-mushi-v1.zip` — pacote com fontes, fitas, previews e
  este README.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o amida-mushi src/amida-mushi.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o amida-mushi-basic src/amida-mushi.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **32/32 verificações** — vídeo CG6
  (porta `0x80=0x98`), reg7 no título e reescrito nas
  varreduras, linhas Y0/Y1/Y4/Y5/Y7, variáveis do modo de
  jogo, vetor IM1 próprio, título, `M` começando no modo
  teclado, escolha de trilho com `O`/`P`, soltura, degrau
  obrigando a troca de trilho, pulo lateral gastando um dos
  3 pulos, prêmio (folha +20) com placar espelhado, rodada 2
  com escada sorteada válida (degraus sem se tocar, resultados
  permutados), fogo começando no modo joystick com escolha e
  pulo pelo joystick, armadilha (espinho −50) sem total
  negativo, rodada 5 encerrando a partida com recorde
  espelhado e volta ao título. `preview.png` (descida na
  rodada 2) e `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de
  tela no MAME4droid de verdade — é o teste do Marcelo. Se
  algo parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- Recriação da **ideia** da escada de Amida com regras
  próprias (6 trilhos, 11 níveis, 3 pulos laterais, prêmios e
  armadilhas pontuados, 5 rodadas): não é tradução do BASIC
  original de 1988, cujas regras exatas, desenhos e sons não
  foram copiados nem reproduzidos.
- A escada inteira fica visível antes da descida (dá para
  planejar a rota); não há degraus ocultos nem que aparecem
  no meio do caminho.
- O pulo lateral é o desvio do jogador; não há como apagar,
  criar ou bloquear um degrau.
- Sem música de fundo; os efeitos são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade e do
  número de pulos depois do primeiro teste real.
