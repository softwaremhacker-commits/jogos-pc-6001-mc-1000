# TENNIS MC-1000

Conversão homebrew de **Tennis** (cartucho norte-americano
provável do NEC PC-6001, NEC EUA a confirmar, listado no manual
de *The Curse of Crowley Manor*; não confundir com *Love Match
Tennis*, fora do núcleo do catálogo) para o **CCE MC-1000**
(z88dk, alvo `+mc1000`). Implementação **original**, escrita do
zero a partir de descrições públicas — tênis contra a CPU, você
embaixo e a CPU em cima, quadra vista de cima com altura da bola
marcada pela sombra. Nenhuma ROM, código, arte ou som do
original foi copiado; quadra, desenhos, física, IA e sons são
originais, texto em inglês/ASCII. Sequência 14 do conjunto
**Jogos PC 6001 - MC 1000**, pedido de Marcelo Coelho Silva em
2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores do conjunto:
modo de jogo do MC-1000, IRQ própria de 368 Hz só contando
ticks, leitura direta da matriz pelo AY-3-8910 (reescrevendo o
registrador de direção a cada varredura), modo de entrada
escolhido por quem começa, desenho incremental com save-under
sem apagar a tela, temporização compensada por dt, página de
variáveis do modo de jogo reinicializada com placar espelhado e
serviços de IRQ da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CSS=0** (verde, amarelo, azul, vermelho): quadra verde,
  linhas amarelas, exterior azul, rede vermelha com topo
  amarelo, você de vermelho, CPU de azul/amarelo e bola amarela
  com centro vermelho — a sombra azul no chão marca onde a bola
  vai quicar, e a distância bola–sombra lê a altura.
- O **RG6/HGR 256×192** daria linhas mais finas, mas é
  monocromático: jogadores, bola, sombra e linhas teriam todos
  a mesma cor e o rally ficaria difícil de ler. A quadra
  vertical (linhas de simples/duplas, caixas de saque, rede)
  cabe legível nos 128 px do CG6, então a cor vence — sem
  dúvida real entre os modos neste título.
- A quadra é desenhada uma vez por partida. Jogadores, bola e
  sombra são apagados restaurando o fundo por faixas (azul
  fora, verde dentro, linhas e rede redesenhadas onde cruzam) e
  redesenhados só quando mudam de pixel — nada de apagar a tela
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
  `MC_SCOREA`/`MC_SCOREB` como `sets×10 + games` de cada lado.
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **Formato enxuto e jogável**: placar de tênis 15/30/40, deuce
  e vantagem (game com 4 pontos e 2 de diferença); **set =
  primeiro a 3 games**; **partida = melhor de 3 sets**. O saque
  alterna a cada game e o lado deuce/ad segue a paridade dos
  pontos do game.
- **Saque**: o sacador anda ao longo da linha de fundo, no seu
  lado, e saca com `M`/fogo mirando a caixa diagonal.
  Esquerda/direita miram dentro da caixa, **cima = saque forte**,
  **baixo = saque seguro** e **cima+lado = excesso, falta**.
  Segunda falta é dupla falta e ponto do recebedor. A CPU saca
  sozinha, às vezes falta no primeiro saque e o segundo é seguro
  e lento.
- **Rebatida**: chegue na bola e aperte `M`/fogo com ela ao
  alcance — vale voleio e depois do quique; bater no vazio tem
  um tempo de recuperação. **Ângulo**: esquerda/direita miram os
  cantos; sem direção, o ângulo sai do deslocamento da bola no
  corpo. **Força**: cima = pancada forte e funda (esticado, vai
  longo), baixo = lob alto e fundo, nada = bola normal. Batida
  de perto da rede sem altura pega na rede.
- **Ponto**: segundo quique no seu lado, bola fora no primeiro
  quique ou bola na rede perdem o ponto. A CPU lê o alvo do seu
  golpe com atraso e erro de leitura, mira longe de você, às
  vezes solta uma curtinha e erra mais quando esticada ou
  contra pancada forte; se você lidera em sets, ela aperta o
  passo.
- HUD com pontos (0/15/30/40/AD), games e sets dos dois lados,
  ponto vermelho marcando quem saca e mensagens (FAULT, OUT!,
  INTO THE NET, GAME/SET/MATCH). Som AY original: raquetada,
  quique, rede/falta, ponto e fanfarra da partida.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover | `O`/`P` lados, `Q` cima, `A` baixo | direções |
| Sacar / rebater | `M` ou espaço | botão de fogo |
| Ângulo / mira do saque | segurar `O` ou `P` ao bater | segurar esquerda/direita |
| Forte / lob (saque forte/seguro) | segurar `Q` / `A` ao bater | segurar cima/baixo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida. Se o joystick de tela do
MAME4droid não responder mesmo começando pelo fogo, confira nas
configurações da máquina/DIP switches do MAME a opção
**"JOYSTICK A (P1) keyboard mapping" = On**: sem ela o joystick 1
não entra na matriz e nenhum código do jogo consegue ligá-la de
dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`tennis.wav`** (fita em áudio; o jogo tem
cerca de 14 KB, então o carregamento leva alguns minutos).

1. Copie `tennis.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `tennis.wav`. (Só
   estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick). Você saca primeiro: ande com
   `O`/`P` e saque com `M`.

### Se não carregar

- **Versão alternativa (BASIC):** `tennis-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no prompt
  `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/tennis.c` — código-fonte completo e original (~1.550
  linhas, com o motor reaproveitado dos portes anteriores).
- `tennis.bin` / `tennis.cas` / `tennis.wav` — principal (modo
  de jogo/TLOAD, origem `0x0100`, 14.497 bytes; BSS termina em
  `0x39A1`, folga de 1.630 bytes até `0x3FFF` nos 16 KB da
  máquina base).
- `tennis-basic.bin` / `.cas` / `.wav` — reserva `LOAD` + `RUN`
  (14.250 bytes).
- `tennis.map` / `tennis-basic.map` — símbolos do build (o smoke
  test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — saque em voo (bola e
  sombra visíveis) e título capturados nesse teste.
- `tennis-v1.zip` — pacote com fontes, fitas, previews e este
  README.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o tennis src/tennis.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o tennis-basic src/tennis.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **30/30 verificações** — vídeo CG6
  CSS=0, reg7 no título e reescrito nas varreduras, variáveis do
  modo de jogo, vetor IM1 próprio, título, `M` começando no modo
  teclado no saque deuce, quadra CG6 nas 4 cores, `O`/`P`
  andando na linha de fundo, saque com a bola em voo, CPU
  alcançando e devolvendo o saque, rebatida do jogador com
  ângulo, segundo quique valendo ponto e placar 15, próximo
  saque no lado ad, falta por excesso e dupla falta, bola fora
  e bola na rede perdendo o ponto, deuce/vantagem, game+set+
  partida fechando no fim com espelho atualizado, `M` voltando
  ao título e fogo começando no modo joystick com movimento nas
  quatro direções e saque pelo fogo. `preview.png` e
  `preview-title.png` saíram daí e foram conferidos visualmente.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- É uma **implementação original de tênis contra a CPU** a partir
  das regras públicas do esporte e da descrição do título no
  catálogo; não reproduz telas, controles ou formato do
  cartucho do PC-6001, que não foram copiados nem baixados.
- Formato curto declarado: set de 3 games sem tiebreak (2×2
  decide no game seguinte) e melhor de 3 sets; um jogador só,
  sem duplas e sem recorde entre partidas.
- A falta do saque é determinística pela combinação cima+lado
  (excesso), sem sorteio; a CPU falta no primeiro saque com
  probabilidade fixa. Volear bola que iria fora mantém o ponto
  vivo, como no tênis; se ela quica fora, o ponto acaba no
  quique.
- A altura da bola é só visual/física simplificada (arco até o
  ponto de quique, rede como altura mínima ao cruzar); não há
  efeito (spin) nem vento.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade da bola e
  da CPU depois do primeiro teste real e, se ele pedir, um
  segundo jogador no joystick 2/teclado.
