# PRO RACER MC-1000

Conversão homebrew do clássico de corrida do NEC PC-6001
(Pro Racer, Hudson Soft, Mode 1), **recriada do zero** em C para
o **CCE MC-1000** (z88dk, alvo `+mc1000`) a partir de descrições
públicas do gênero: corrida vertical com rolagem, acelerar e
frear, trocar de faixa, desviar de carros rivais e obstáculos,
ultrapassagens valendo pontos e trechos contra o tempo.
Nenhuma ROM foi baixada e nenhum código, gráfico ou som do
original foi copiado — carros, pista e sons são originais.
Sequência 01 do conjunto **Jogos PC 6001 - MC 1000**, pedido de
Marcelo em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental sem apagar a tela e temporização compensada por dt.
A rolagem da pista, a cópia de save-under e o blit alinhado dos
carros são rotinas em assembly próprias deste porte.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a corrida pede cor para ler a cena de relance.
  **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: verde é a grama, azul é a pista e o HUD,
  amarelo são as faixas tracejadas, as zebras e os rivais,
  vermelho é o carro do jogador, as zebras alternadas e os
  cones. O CSS=1 (buff, ciano, magenta, laranja) tiraria o
  verde da grama e o vermelho do carro.
- Desenho **incremental**: a cena é montada uma vez; a rolagem
  redesenha só as colunas de bytes das faixas, zebras e postes
  (assembly escrevendo direto na VRAM, uma vez por quadro) e
  cada carro/obstáculo é apagado por **save-under** (bytes sob
  o sprite guardados e restaurados) e redesenhado na posição
  nova. Nada de apagar a tela toda a cada quadro.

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

- **Pista vertical de 4 faixas com rolagem** proporcional à
  velocidade: faixas tracejadas, zebras vermelhas/amarelas e
  postes na grama passando. HUD com **pontos, tempo, vidas,
  velocidade (km/h), distância (m) e trecho**.
- **Acelerar/frear e trocar de faixa** (a troca é suave, o carro
  desliza para a faixa vizinha). Sem acelerar, o carro perde
  velocidade aos poucos.
- **Carros rivais** (amarelos e verdes) andam mais devagar que o
  seu teto: **ultrapassar vale 100 + 10×trecho pontos** e toca
  um apito. Se você andar devagar, eles se afastam para cima.
- **Obstáculos**: cone, barreira e mancha de óleo. Bater perde
  velocidade (cai a um terço) e 50 pontos; o óleo ainda joga o
  carro para a faixa vizinha. **Colidir com um rival perde uma
  vida** e derruba a velocidade, com piscada de invulnerabilidade
  ao renascer no ritmo. São **3 vidas**.
- **Trechos de 1000 m contra o tempo**: começa com **60 s**;
  completar um trecho dá **+20 s e +500 pontos**, sobe a
  velocidade máxima (198 km/h no trecho 1 até 288 km/h) e
  adensa o tráfego (mais rivais ao mesmo tempo, nascimentos
  mais frequentes, rivais um pouco mais rápidos nos trechos
  avançados). Pontos também por distância (1 a cada 10 m).
  A corrida termina ao acabar o tempo ou as vidas; recorde
  guardado enquanto o programa estiver ligado.
- Som AY original: ronco do motor subindo com a velocidade,
  apito de ultrapassagem, batida, obstáculo e fanfarra de trecho.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Acelerar | `Q` (ou `I`), `M` ou espaço | cima (ou `I`) ou botão de fogo |
| Frear | `A` | baixo |
| Trocar de faixa | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
acelera; no modo joystick, o mesmo ponto elétrico é o "baixo"
(freio).

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`pro-racer.wav`** (fita em áudio; o jogo tem
cerca de 14 KB, então o carregamento leva alguns minutos).

1. Copie `pro-racer.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `pro-racer.wav`. (Só
   estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `pro-racer-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no prompt
  `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/pro-racer.c` — código-fonte completo e original
  (~1640 linhas, com o motor reaproveitado dos portes anteriores
  e as rotinas de pista/sprite em assembly).
- `pro-racer.bin` / `pro-racer.cas` / `pro-racer.wav` — principal
  (modo de jogo/TLOAD, origem `0x0100`, 14.426 bytes; BSS termina
  em `0x395A`, folga de 1.702 bytes até `0x3FFF` nos 16 KB da
  máquina base).
- `pro-racer-basic.bin` / `.cas` / `pro-racer-basic.wav` — reserva
  `LOAD` + `RUN` (14.179 bytes; BSS até `0x3B38`).
- `pro-racer.map` / `pro-racer-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do título
  capturadas nesse teste, da VRAM.
- `pro-racer-v1.zip` — pacote com fontes, fitas, prévias e este
  README.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o pro-racer src/pro-racer.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o pro-racer-basic src/pro-racer.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos e BSS conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **24/24 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título desenhado, `M` começando no modo teclado (trecho 1,
  3 vidas, 60 s, parado), pista CG6, `Q` acelerando com a
  distância andando, `A` freando, `P`/`O` trocando de faixa,
  ultrapassagem pontuando, colisão com rival perdendo vida e
  velocidade, obstáculo perdendo só velocidade, completar o
  trecho avançando para o trecho 2 com bônus de tempo, e fogo
  começando no modo joystick com cima acelerando, direita
  trocando de faixa e baixo freando. `preview.png` e
  `preview-title.png` saíram daí (melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **Pista reta**: sem curvas, sem cenário variando por trecho e
  sem carros rivais trocando de faixa — a dificuldade sobe por
  velocidade máxima, densidade de tráfego e velocidade dos
  rivais.
- Trechos são de distância fixa (1000 m) com bônus de tempo;
  não há voltas, classificação nem tela de chegada — a corrida
  é de sobrevivência contra o relógio e as batidas.
- O desenho roda com dt compensado (passos de lógica por quadro
  conforme os ticks decorridos), então o ritmo do jogo se mantém
  mesmo com muitos carros na tela; a taxa de quadros desenhados
  pode cair nos trechos densos.
- Sem música de abertura; ronco do motor e efeitos são originais
  e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: curvas com deslocamento da pista,
  rivais trocando de faixa e ajuste fino de aceleração/densidade
  depois do primeiro teste real.
