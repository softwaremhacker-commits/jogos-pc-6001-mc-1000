# JINTORI GAME MC-1000

Conversão homebrew do **Jintori Game** (Hudson, NEC PC-6001
Mode 1), recriada do zero em C para o **CCE MC-1000** (z88dk,
alvo `+mc1000`). É uma implementação **original** das regras
publicamente descritas do jogo — conquista de território estilo
light-cycle: jogador e oponente(s) de computador correm sem
parar deixando rastro fora do próprio território; voltar ao
território fecha a área cercada, que é pintada da cor de quem
cercou e pontua; bater em parede, rastro ou território do
oponente perde vida; o percentual do campo pintado decide a
fase. Nenhuma ROM foi baixada e nenhum código, desenho ou som
do original foi copiado: campo, cores e sons são originais,
feitos para o hardware do MC-1000. Sequência 04 do conjunto
**Jogos PC 6001 - MC 1000**, pedido de Marcelo Coelho Silva em
2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!, Canyon Climber): modo de jogo do MC-1000,
IRQ própria de 368 Hz só contando ticks, leitura direta da
matriz pelo AY-3-8910 (reescrevendo o registrador de direção a
cada varredura), modo de entrada escolhido por quem começa,
desenho incremental (só as células que mudam são redesenhadas),
temporização compensada por dt, página de variáveis do modo de
jogo reinicializada com placar espelhado e serviços de IRQ da
ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a leitura central do jogo é distinguir de relance
  os dois territórios, os rastros e o campo livre. **CSS=0**
  (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: verde é o seu território, vermelho o da
  CPU, azul o campo livre, amarelo a parede e as cabeças. O
  CSS=1 (buff, ciano, magenta, laranja) tiraria justamente o
  verde/vermelho que separam os dois lados. O rastro é a cor
  do dono com miolo azul, para não confundir rastro (perigoso
  de encostar) com área já pintada (segura).
- O campo é uma grade de **32×40 células de 4×4 px**; cada
  célula é exatamente 1 byte CG6, escrita direto na VRAM. O
  campo inteiro é desenhado uma vez por fase; dentro da fase
  só cabeças, rastro novo e área capturada são redesenhados,
  célula a célula — nada de apagar a tela toda a cada quadro.
- A captura usa flood-fill em assembly (fila circular) sobre a
  grade: em C, varrer as ~900 células livres pausava o jogo
  por segundos no sccz80.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/100, pois o placar passa de
  255 dezenas).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio
  do quadro. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **O campo:** parede amarela na borda; seu território começa
  na faixa verde da esquerda (3 colunas, 10% do campo) e o da
  CPU na faixa vermelha da direita (10%). Você sai da base
  correndo **sem parar** e não pode inverter o sentido de uma
  vez — vire para cima/baixo/esquerda/direita com antecedência.
- **Cercar e pintar:** fora do seu território você deixa
  rastro (verde com miolo azul). Ao **voltar ao seu
  território**, o rastro vira território e toda área livre
  cercada por ele é pintada de verde: **10 pontos por célula**
  pintada (rastro + interior). Vale o lado menor do cerco —
  feche áreas menores que o resto do campo; se a cabeça da CPU
  estiver dentro da área cercada, ela não é pintada (o rastro
  ainda vira território). A CPU faz o mesmo do lado dela, com
  planos retangulares de profundidade e altura sorteadas.
- **Bater perde vida:** parede, rastro próprio ou da CPU,
  território da CPU ou a cabeça da CPU. Ao morrer, seu rastro
  some (o território pintado fica) e você renasce na base.
  **3 vidas.** Se a CPU ficar encurralada sem saída, ela morre,
  o rastro dela some, ela renasce em ~2 s e você ganha
  **200 pontos**.
- **A meta decide a fase:** o rodapé mostra `VOCE x%`, `CPU y%`
  e a `META`, com barra verde/vermelha e marcas amarelas da
  meta. Quem alcançar a meta primeiro vence a fase: você ganha
  **500 pontos** (+100 por fase acima da primeira) e avança; se
  for a CPU, você perde uma vida e repete a fase. A meta sobe
  de **40%** na fase 1 até **60%** (+5% por fase).
- **Oponentes mais rápidos:** na fase 1 é **1 CPU** a 20
  passos/100 quadros (você corre a 25); da **fase 2 em diante
  são 2 CPUs**, e a velocidade delas sobe a cada fase (25 na
  fase 2, 33 da fase 3 em diante) — mais rápidas que você.
- Som AY original: captura, captura da CPU, CPU morrendo,
  batida e fanfarra da fase vencida. Recorde guardado enquanto
  o programa estiver ligado; telas de título e fim de jogo.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Virar esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Virar para cima | `Q` (ou `I`) | cima |
| Virar para baixo | `A` | baixo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
vira para cima; no modo joystick, o mesmo ponto elétrico é o
"baixo". Não há pausa nem parada: a cabeça corre sempre.

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping"
= On**: sem ela o joystick 1 não entra na matriz e nenhum
código do jogo consegue ligá-la de dentro. O teclado virtual
funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`jintori.wav`** (fita em áudio; o jogo tem
cerca de 15 KB, então o carregamento leva alguns minutos).

1. Copie `jintori.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando)
   → **File Manager → Cassette** → selecione `jintori.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `jintori-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/jintori.c` — código-fonte completo e original (~1622
  linhas, com o motor reaproveitado dos portes anteriores e o
  flood-fill de captura em assembly).
- `jintori.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, 15.255 bytes; BSS termina em
  `0x3C97`, folga de 873 bytes até `0x3FFF` nos 16 KB da
  máquina base).
- `jintori-basic.bin` / `.cas` / `.wav` — reserva `LOAD` +
  `RUN` (15.008 bytes; BSS até `0x3E75`, também dentro dos
  16 KB).
- `jintori-v1.zip` — pacote com o WAV principal
  (`jintori.wav`).
- `jintori.map` / `jintori-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo (rastro
  do jogador e área capturada pela CPU) e do título capturadas
  nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o jintori src/jintori.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o jintori-basic src/jintori.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanho da principal
  conferido contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **24/24 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1
  próprio, título, `M` começando no modo teclado com 0
  pontos/3 vidas/fase 1/1 CPU/meta 40%, percentuais iniciais
  10% × 10%, campo CG6, `Q` virando para cima deixando rastro,
  fechar retângulo pintando a área e pontuando (360 pontos,
  13%), bater no território da CPU perdendo vida e renascendo
  na base, CPU fechando área e subindo o percentual dela,
  meta alcançada vencendo a fase (fase 2, 2 CPUs, velocidade
  20 → 25, meta 45%), CPU encurralada morrendo com bônus de
  200, game over e recomeço, fogo começando no modo joystick
  com cima/direita virando. `preview.png` e
  `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de
  tela no MAME4droid de verdade — é o teste do Marcelo. Se
  algo parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- É uma **recriação original inspirada** nas descrições do
  clássico, não cópia do desenho do PC-6001: campo em grade
  32×40, territórios-base nas laterais e metas percentuais
  são o desenho desta conversão.
- A captura pinta o **lado menor** do cerco (e nunca uma área
  com a cabeça do oponente dentro); cercar mais da metade do
  campo livre de uma vez pinta o outro lado, se ele não tiver
  o oponente — feche áreas menores que o resto.
- A IA da CPU é um plano retangular sorteado (sai, sobe/desce,
  volta) com desvio local quando o caminho fecha; ela não
  caça o jogador nem tenta cortar o rastro dele de propósito.
- Sem modo de 2 jogadores humanos, sem pausa e sem vida extra
  por pontos; o placar é células pintadas + bônus de CPU
  encurralada + bônus de fase.
- O desenho do título/campo leva cerca de 2 s (texto e grade
  desenhados célula a célula) e a captura pausa o jogo por
  uma fração de segundo enquanto pinta a área.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade/meta
  depois do primeiro teste real e, se o Marcelo quiser, modo
  de 2 jogadores (segundo jogador nas teclas do joystick).
