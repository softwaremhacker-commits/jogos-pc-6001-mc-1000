# STAR COMMAND SIGMA MC-1000

Conversão homebrew inspirada no jogo espacial do NEC PC-6000
Note No.1 (Star Command Sigma, ASCII, 1983, Mode 1), recriada
do zero em C para o **CCE MC-1000** (z88dk, alvo `+mc1000`).
Código, desenhos, regras e sons são originais — nenhuma ROM,
código, arte ou som do original foi copiado. Sequência 11 do
conjunto **Jogos PC 6001 - MC 1000**, pedido de Marcelo Coelho
Silva em 2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental com save-under sem apagar a tela, temporização
compensada por dt, página de variáveis do modo de jogo
reinicializada com placar espelhado e serviços de IRQ da ROM
**não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a cena pede leitura por cor — bases, invasores,
  mira e interceptadores precisam se distinguir de relance.
  **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: azul é o espaço (fundo), verde é o terreno,
  o HUD e as torres, amarelo são as cúpulas, a mira e os
  interceptadores, vermelho são os invasores e os avisos.
  O CSS=1 (buff, ciano, magenta, laranja) foi descartado: o
  espaço ficaria magenta ou buff e não haveria azul nem verde,
  as duas cores principais da cena. Não houve dúvida real
  entre CG6 e RG6, então não foi gerada segunda imagem.
- O fundo (espaço, estrelas, divisas pontilhadas dos setores,
  terreno e as quatro bases) é desenhado uma vez. A cada quadro
  só as entidades são apagadas e redesenhadas, com
  **save-under** (os bytes da VRAM sob cada sprite são
  guardados antes de desenhar qualquer um e restaurados na
  ordem inversa ao apagar) — nada de apagar a tela toda a cada
  quadro. Bases só são redesenhadas quando o HP muda, e o
  banner de onda guarda e restaura a região sob ele.

## Regra do projeto: modo de jogo do MC-1000

Pedido do Marcelo: **usar o modo de jogo (gaming mode) do
MC-1000 na implementação de jogos**. Como ficou usado aqui:

- A fita principal é compilada com `zcc +mc1000
  -subtype=gaming` (startup=2): carregamento por **TLOAD**,
  origem `0x0100`, entrada em `0x0200`, página de variáveis de
  sistema do modo de jogo em `0x0100`–`0x01FF`.
- Na partida, o jogo **reinicializa essa página** nos valores
  seguros do cabeçalho do crt0: música/shape desligados com
  `0xFF`, ganchos `MC_JOB`/`MC_JOBM` como `RET`, `MC_KEY0` sem
  tecla pendente, placares zerados — e **espelha o placar** em
  `MC_SCOREA`/`MC_SCOREB` (pontos/100).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio
  do quadro. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **Comando de frota/base defendendo setores**: quatro bases
  de setor (**A, B, C e D**, 3 HP cada) ocupam o rodapé, com
  divisas pontilhadas marcando cada setor. O HUD mostra
  pontos, onda, bases vivas e alvos restantes da onda.
- **Mirar e atirar**: a mira se move livre pelo céu. Atirar
  lança um **interceptador da base viva mais perto da mira**,
  que voa até o ponto mirado e **explode com raio de dano** —
  antecipe a descida do invasor, porque o interceptador leva
  tempo para chegar. Até 3 interceptadores no ar, com breve
  recarga entre lançamentos (a mira fica verde recarregando).
- **Invasores** nascem no topo mirando uma base viva e descem
  em linha reta rumo a ela; ao alcançar o solo causam dano
  (1 HP; o cruzador causa 2) e a cúpula muda de cor conforme
  o HP (amarela → verde → vermelha). Se uma base cai, os
  invasores que a miravam escolhem outro setor. Perder as
  quatro bases encerra a partida.
- **Tipos**: invasor padrão (100 pontos); **dardo** rápido a
  partir da onda 2 (150); **cruzador** blindado a partir da
  onda 3 (300, 2 HP — 3 HP da onda 6; o tiro que só fere vale
  50).
- **Ondas** com cota crescente (8 + 3×onda), nascimento mais
  frequente e invasores mais rápidos. Limpar a onda paga
  **200 pontos por base viva** e **repara 1 HP** de cada base
  viva (base perdida não volta). Recorde guardado enquanto o
  programa estiver ligado; telas de título e fim de jogo.
- Som AY original: lançamento, impacto, explosão, base
  atingida/perdida e fanfarra de onda.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mira para a esquerda | `O` (ou `Y`) | esquerda (ou `Y`) |
| Mira para a direita | `P` (ou `1`) | direita (ou `1`) |
| Mira para cima | `Q` (ou `I`) | cima (ou `I`) |
| Mira para baixo | `A` | baixo |
| Atirar (interceptador) | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe a mira; no modo joystick, o mesmo ponto elétrico é o
"baixo" (desce a mira).

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping"
= On**: sem ela o joystick 1 não entra na matriz e nenhum
código do jogo consegue ligá-la de dentro. O teclado virtual
funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`star-command-sigma.wav`** (fita em
áudio; o jogo tem cerca de 16 KB, então o carregamento leva
alguns minutos).

1. Copie `star-command-sigma.wav` para a pasta
   **`MAME4droid/roms`** do celular (nome exato, sem sufixo
   `(1)`), ao lado do `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando)
   → **File Manager → Cassette** → selecione
   `star-command-sigma.wav`. (Só estar na pasta não monta a
   fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `star-command-sigma-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play
  e, no prompt `OK`, digite **`RUN`**. Rebobine antes de
  qualquer nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/star-command-sigma.c` — código-fonte completo e
  original (~1.380 linhas, com o motor reaproveitado dos
  portes anteriores).
- `star-command-sigma.bin` / `star-command-sigma.cas` /
  `star-command-sigma.wav` — principal (modo de jogo/TLOAD,
  origem `0x0100`, 15.844 bytes; BSS termina em `0x3EE4`,
  folga de 283 bytes até `0x3FFF` nos 16 KB da máquina base).
- `star-command-sigma-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (15.597 bytes).
- `star-command-sigma.map` / `star-command-sigma-basic.map` —
  símbolos do build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `star-command-sigma-v1.zip` — pacote completo da versão 1.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o star-command-sigma src/star-command-sigma.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o star-command-sigma-basic src/star-command-sigma.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **28/28 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1
  próprio, título, `M` começando no modo teclado com 4 bases/
  onda 1/mira no centro, invasores nascendo e descendo rumo
  ao solo, `O`/`P`/`Q`/`A` movendo a mira nos quatro sentidos,
  `M` lançando interceptador, explosão na mira destruindo
  invasor e pontuando, invasor que alcança o solo ferindo a
  base, limpar a onda avançando com bônus por base viva,
  perder as quatro bases encerrando a partida, fogo começando
  no modo joystick com mira nos sentidos e tiro funcionando.
  `preview.png` e `preview-title.png` saíram daí (a prévia do
  jogo guarda o melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de
  tela no MAME4droid de verdade — é o teste do Marcelo. Se
  algo parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- Os invasores descem em linha reta rumo à base alvo, sem
  desviar, atirar de volta nem mudar de alvo (exceto quando a
  base alvo cai); a dificuldade vem de quantidade, velocidade
  e dos tipos dardo/cruzador.
- O interceptador explode só no ponto mirado (raio fixo); não
  há tiro direto, míssil teleguiado nem escudo de setor.
- Base perdida não é reconstruída; o reparo entre ondas é de
  1 HP só nas bases vivas.
- A tela de título leva cerca de 2 segundos para desenhar por
  completo (desenho por plot/rect do motor); o jogo em si roda
  a ~30 quadros/s compensados por dt.
- Sem música de fundo; os efeitos são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade/cota
  depois do primeiro teste real e, se fizer sentido, invasor
  que atira na base ou evento de nave-mãe entre ondas.
