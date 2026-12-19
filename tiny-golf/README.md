# TINY GOLF MC-1000

Conversão homebrew de **Tiny Golf** (Program Pochette, 1987, NEC
PC-6001 Mode 1 Page 2) para o **CCE MC-1000** (z88dk, alvo
`+mc1000`). Implementação **original**, escrita do zero a partir
de descrições públicas do jogo — minigolfe de 9 buracos, par 4 em
todos, força da tacada nas teclas 0–9, já em inglês no original.
Nenhuma ROM, código, arte ou som do original foi copiado; campo,
desenhos, física e sons são originais, texto em inglês/ASCII.
Sequência 05 do conjunto **Jogos PC 6001 - MC 1000**, pedido de
Marcelo Coelho Silva em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo AY-3-8910
(reescrevendo o registrador de direção a cada varredura), modo de
entrada escolhido por quem começa, desenho incremental sem apagar
a tela, temporização compensada por dt, página de variáveis do
modo de jogo reinicializada com placar espelhado e serviços de IRQ
da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: verde é o gramado, azul é a água (e o fundo do
  buraco), amarelo é a areia, a bola e o anel do buraco, vermelho
  são muros, árvores e a bandeira. O CSS=1 (buff, ciano, magenta,
  laranja) tiraria justamente o verde do gramado e o azul da
  água, as duas cores que definem a cena de golfe.
- O campo é desenhado uma vez por buraco, na transição. Bola e
  seta de mira são apagadas restaurando a cor do terreno
  (`terrain_at`, fonte única do fundo estático) e redesenhadas só
  quando mudam de pixel — nada de apagar a tela toda a cada
  quadro.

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
  `MC_SCOREA` (tacadas totais da volta) e `MC_SCOREB` (par total,
  36).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **9 buracos originais, um por tela, par 4 em todos** (par total
  36): abertura franca com areia no green, lago para contornar,
  zig-zag de muros, lago central, escada de muros, corredor
  estreito, green em ilha com entrada por baixo, muro longo com
  passagem e um final com rio e ponte.
- **Mirar e bater**: a mira começa apontada para o buraco e gira
  em 64 rumos (passos de 5,6°), com seta de pontos. Confirmada a
  mira, a **tecla 0–9 bate com essa força** — 0 é o toque curto
  (alcance ~10 px no gramado) e 9 a tacada cheia (~124 px), como
  no original. A escala de força aparece no HUD.
- **Física da bola**: atrito no gramado, areia freando muito mais,
  green freando um pouco mais que o gramado, rebotes em muros,
  árvores e bordas (restituição de 3/4). Em **alta velocidade a
  bola quica sobre a água**; devagar, afunda: **+1 de penalidade
  e a bola volta à posição anterior** à tacada. O buraco captura
  em baixa velocidade; rápido demais, passa por cima.
- **Tacadas e cartão**: HUD com buraco, par, tacadas do buraco e
  total contra o par (`EVEN`, `+n`, `-n`); mensagem de resultado
  por buraco (HOLE IN ONE, EAGLE, BIRDIE, PAR, BOGEY...); máximo
  de **10 tacadas por buraco** (depois recolhe e marca 10). No
  fim dos 9, **cartão de pontos** completo, buraco a buraco,
  contra o par 36.
- Som AY original: tacada, rebote, respingo, bola no buraco e
  fanfarra do cartão.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9). A
**força é sempre nas teclas 0–9 do teclado**, como no original —
inclusive no modo joystick (dígitos 0–7 na coluna 4 da matriz,
linhas 0–7; 8/9 na coluna 5, linhas 0/1). Como `1` é a direita
do joystick e `9` é o fogo, a fase de força só aceita o dígito
depois que todas as teclas forem soltas, para o confirmar não
virar tacada sem querer.

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Girar a mira | `O` / `P` | esquerda/direita |
| Confirmar a mira | `M` ou espaço | botão de fogo |
| Bater com força | teclas `0`–`9` | teclas `0`–`9` |
| Cancelar e voltar a mirar | `A` | baixo (ou `A`) |
| Título/cartão: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida. Se o joystick de tela do
MAME4droid não responder mesmo começando pelo fogo, confira nas
configurações da máquina/DIP switches do MAME a opção
**"JOYSTICK A (P1) keyboard mapping" = On**: sem ela o joystick 1
não entra na matriz e nenhum código do jogo consegue ligá-la de
dentro. O teclado virtual funciona independentemente — e é ele
que tem as teclas 0–9 da força.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`tiny-golf.wav`** (fita em áudio; o jogo tem
cerca de 13 KB, então o carregamento leva alguns minutos).

1. Copie `tiny-golf.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `tiny-golf.wav`. (Só
   estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick). Mire com `O`/`P`, confirme
   com `M` e bata com uma tecla de `0` a `9`.

### Se não carregar

- **Versão alternativa (BASIC):** `tiny-golf-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no prompt
  `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/tiny-golf.c` — código-fonte completo e original (~1400
  linhas, com o motor reaproveitado dos portes anteriores).
- `tiny-golf.bin` / `tiny-golf.cas` / `tiny-golf.wav` — principal
  (modo de jogo/TLOAD, origem `0x0100`, 13.222 bytes; BSS termina
  em `0x34A6`, folga de 2.905 bytes até `0x3FFF` nos 16 KB da
  máquina base).
- `tiny-golf-basic.bin` / `.cas` / `.wav` — reserva `LOAD` +
  `RUN` (12.975 bytes).
- `tiny-golf.map` / `tiny-golf-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` / `preview-card.png` —
  buraco 1 mirando, título e cartão de pontos capturados nesse
  teste.
- `tiny-golf-v1.zip` — pacote com fontes, fitas, previews e este
  README.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o tiny-golf src/tiny-golf.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o tiny-golf-basic src/tiny-golf.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **29/29 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, variáveis do modo de
  jogo, vetor IM1 próprio, título, `M` começando no modo teclado
  no tee do buraco 1, campo CG6 nas 4 cores, `O`/`P` girando a
  mira, confirmar pedindo a força com as 8 linhas dos dígitos
  varridas, `A` cancelando, dígito 5 batendo e a bola rolando
  com atrito até parar, força 9 rebatendo na borda e voltando,
  areia freando muito mais que o gramado (18 px contra 44 px na
  mesma força 3), água devolvendo a bola com +1, putt de força 1
  embocando e avançando ao buraco 2 com cartão/total/espelho
  atualizados, fogo começando no modo joystick com mira pelo
  joystick, confirmar com fogo **não** virando tacada de força 9
  (guarda de soltar as teclas), dígito 0 batendo, embocar o 9
  fechando a volta no cartão (total 36) e `M` voltando ao título.
  `preview.png`, `preview-title.png` e `preview-card.png` saíram
  daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- Os 9 buracos são **originais**, desenhados para esta conversão
  a partir das regras públicas (9 buracos, par 4, força 0–9); não
  reproduzem o traçado do campo do PC-6001, que não foi copiado.
- Um jogador só; sem recorde persistente entre partidas (o cartão
  é da volta atual).
- A bola é um ponto com desenho 3×3: colisões usam o centro, sem
  raio, e os obstáculos são retângulos (muros/árvores quadradas).
- Quicar sobre a água em alta velocidade é regra desta conversão,
  declarada na tela de título como penalidade da água.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de força/atrito depois do
  primeiro teste real e, se ele pedir, um segundo jogador
  alternando tacadas.
