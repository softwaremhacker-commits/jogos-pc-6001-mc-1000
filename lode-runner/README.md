# LODE RUNNER MC-1000

Conversão homebrew do clássico **Lode Runner** (Broderbund,
1983; versão NEC PC-6001 em Mode 2/32 KB), recriada do zero em
C para o **CCE MC-1000** (z88dk, alvo `+mc1000`). É uma
implementação **original** das regras publicamente descritas
do jogo — pegar todo o ouro da tela fugindo dos guardas,
cavando buracos nos tijolos para aprisioná-los, subindo
escadas e atravessando cordas, até aparecer a escada de saída
para o topo. Nenhuma ROM foi baixada e nenhum código, desenho,
som ou fase do original foi copiado: as **16 fases**, os
sprites e os sons são originais, feitos para o hardware do
MC-1000. Conjunto **PC 6001 - PL48 + MC 1000**, pedido de
Marcelo Coelho Silva em 2026-12-18.

**Crédito: Preparado por Marcelo Coelho Silva.**

## Requisito: PL48 (48 KB) + ROM B

**Este jogo exige a expansão PL48 com a ROM B (MC-1000B).**
Não é defeito nem descuido: é o requisito do conjunto, como o
original de PC-6001 pedia o Mode 2 com 32 KB. O binário
principal tem **24.899 bytes** (origem `0x0100`, BSS até
`0x6243`), bem acima dos 16 KB da máquina base — são 16 fases,
sprites pré-deslocados nos 4 deslocamentos do CG6 (normal e
espelhado) e tabelas de linha. Com a PL48, a RAM é contígua de
`0x0000` a `0xBFFF`; o crt0 do z88dk detecta os 48 KB e põe a
pilha em `0xBFFF`, e o código fica abaixo de `0x8000`, fora da
janela da VRAM. Sem a PL48, não carrega direito.

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!, Canyon Climber): modo de jogo do MC-1000,
IRQ própria de 368 Hz só contando ticks, leitura direta da
matriz pelo AY-3-8910 (reescrevendo o registrador de direção a
cada varredura), modo de entrada escolhido por quem começa,
desenho incremental com save-under sem apagar a tela,
temporização compensada por dt, página de variáveis do modo
de jogo reinicializada com placar espelhado e serviços de IRQ
da ROM **não** encadeados. Sprites 8×11 pré-deslocados e
blit/cópia de bloco em assembly, porque o laço em C do sccz80
derrubava o quadro para ~7 fps; com isso o jogo roda a ~25 fps
no emulador genérico do smoke test.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- Grade de **16×14 blocos de 8×12** sob o HUD de 16 px.
- **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: azul é o fundo da mina, vermelho é o tijolo
  cavável (e o guarda, de chapéu verde), verde é o bloco
  sólido e o herói, amarelo é o ouro, as escadas, as cordas e
  a porta de saída. O CSS=1 (buff, ciano, magenta, laranja)
  foi descartado: o fundo ficaria magenta e sumiriam o verde e
  o azul que separam herói, fundo e perigo de relance.
- **Decisão CG6 × RG6 (Marcelo, 2026-12-18): ficam as duas.**
  O clássico usa grade larga (28×16); o CG6 limita a 16
  colunas, mas dá cor para separar ouro, tijolo, guarda e
  escada. A variante **RG6/HGR de grade larga 32×14**
  monocromática foi construída e é publicada ao lado desta,
  na pasta `lode-runner-rg6/` do conjunto, com 16 fases
  próprias. `preview-rg6-mock.png` foi o **mock** que embasou
  a decisão (não é build nem captura) e fica no pacote como
  registro; nos anexos da Release ele foi substituído pelos
  previews reais da variante RG6.
- A cena é desenhada uma vez por fase, na transição (blocos
  por padrão de bytes direto na VRAM). Dentro da fase, só as
  entidades que mudam (herói e guardas) são apagadas e
  redesenhadas, com **save-under**; buraco cavado/fechado,
  ouro recolhido e escada de saída redesenham só o bloco
  afetado — nada de apagar a tela toda a cada quadro.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/100).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio
  do quadro. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização, também exigindo a PL48.

## O jogo

- **16 fases originais** em grade 16×14, validadas por BFS de
  alcançabilidade (`tests/validate_levels.py`, 16/16: todo o
  ouro e a saída alcançáveis a partir do início, coluna da
  saída livre). Depois da fase 16 o ciclo recomeça na fase 1
  com guardas mais rápidos.
- Objetivo: recolher **todo o ouro** (3 a 5 por fase); então
  aparece a **escada de saída** até a porta no topo — subir
  até o topo vence a fase (**500 pontos** e **vida extra**,
  até 9).
- **Cavar:** fogo cava o tijolo diagonal-abaixo (no sentido
  segurado, ou no sentido do olhar). O buraco fica aberto
  ~5,7 s, pisca antes de fechar e fecha sozinho. Guarda que
  cai fica **preso ~3,2 s** (**50 pontos**), larga o ouro que
  carregava, depois sobe; se o buraco fechar com ele dentro,
  ele **morre (150 pontos)** e renasce caindo do topo. Herói
  que cair no próprio buraco sai na diagonal; se fechar com
  ele dentro, perde vida. Dá para andar sobre a cabeça de
  guarda preso.
- **Guardas** (3 ou 4 por fase) perseguem o herói: correm,
  sobem e descem escadas procurando a mais perto, atravessam
  cordas, largam da corda sobre o herói, caem em buracos e
  **pegam ouro** (o ouro volta quando ficam presos ou morrem).
  Encostar num guarda ativo perde vida. A velocidade deles
  sobe com a fase e com o ciclo.
- **Blocos:** tijolo vermelho cavável; **sólido** verde não
  cava; **tijolo falso** idêntico ao tijolo, mas cai
  atravessando; escadas amarelas; cordas amarelas para
  atravessar pendurado (baixo larga).
- **5 vidas.** Morrer recomeça a mesma fase com o ouro de
  volta (pontos ficam). Ouro vale **100**. HUD com pontos,
  fase (de 16), vidas e ouro restante. Recorde guardado
  enquanto o programa estiver ligado; telas de título e fim
  de jogo. Som AY original: cavar, ouro, guarda preso, morte,
  saída aberta e fanfarra da fase.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Correr esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Subir escada | `Q` (ou `I`) sobre a escada | cima sobre a escada |
| Descer escada / largar corda | `A` | baixo |
| Cavar buraco | `M` ou espaço (+ direção, opcional) | botão de fogo (+ direção) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping"
= On**: sem ela o joystick 1 não entra na matriz e nenhum
código do jogo consegue ligá-la de dentro. O teclado virtual
funciona independentemente.

## Como carregar

Arquivo principal: **`lode-runner.wav`** (fita em áudio; são
quase 25 KB, então o carregamento leva alguns minutos). Exige
**PL48 + ROM B** — numa máquina/emulador com essa configuração:

1. Copie `lode-runner.wav` para a pasta de fitas (nome exato,
   sem sufixo `(1)`).
2. Inicie o MC-1000 com PL48/ROM B até o prompt `OK` do BASIC.
3. Monte a fita no emulador e **rebobine**. (Só estar na pasta
   não monta a fita.)
4. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
5. Dê **Play** na fita e aguarde carregar.
6. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `lode-runner-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play
  e, no prompt `OK`, digite **`RUN`**. Rebobine antes de
  qualquer nova tentativa e dê Play depois do `TLOAD`/`LOAD`.
- Sem PL48 o programa não cabe nos 16 KB da máquina base —
  confira a expansão antes de culpar a fita.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`. Os WAV usam `--fast` (pensado para emulador); para um
MC-1000 real com PL48, gerar sem `--fast`.

## Arquivos

- `src/lode-runner.c` — código-fonte completo e original
  (2.523 linhas, com o motor reaproveitado dos portes
  anteriores e as 16 fases em texto).
- `lode-runner.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, **24.899 bytes**; BSS até
  `0x6243`, pilha em `0xBFFF` nos 48 KB da PL48).
- `lode-runner-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (**24.652 bytes**, BSS até `0x6421`).
- `lode-runner-v1.zip` — pacote v1 com as duas fitas WAV/CAS,
  README e previews.
- `lode-runner.map` / `lode-runner-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `tests/validate_levels.py` — BFS de alcançabilidade das
  16 fases a partir do fonte.
- `preview.png` / `preview-title.png` — fase 1 e título
  capturados no smoke test.
- `preview-rg6-mock.png` — mock RG6 monocromático da fase 1
  que embasou a decisão CG6 × RG6 (não é build; a variante
  real é a pasta `lode-runner-rg6/` do conjunto).

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o lode-runner src/lode-runner.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o lode-runner-basic src/lode-runner.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 48 KB da PL48 (principal termina em `0x6243`,
  abaixo da janela da VRAM em `0x8000`).
- Validador de fases por BFS: **16/16** fases com todo o ouro
  e a saída alcançáveis e coluna da saída livre.
- Smoke test em emulador Z80 genérico (sem BIOS, pilha em
  `0xBFFF` como na PL48), matriz do AY simulada impondo a
  direção do reg7 (começando com a direção errada de
  propósito): **32/32 verificações** — vídeo CG6, reg7 no
  título e reescrito nas varreduras, linhas Y0/Y1/Y4/Y5/Y7,
  variáveis do modo de jogo, vetor IM1 próprio, título, `M`
  começando no modo teclado com 5 vidas/fase 1/4 ouros, `P`
  correndo e pegando ouro (+100), escada subindo e descendo,
  cavar com `M`, cair no próprio buraco e sair na diagonal,
  guarda preso no buraco (+50) e morto ao fechar (+150),
  corda da fase 2 (agarrar caindo, atravessar, largar),
  saída revelada sem ouro e avanço para a fase 2 (+500, vida
  extra), guarda matando com renascimento na mesma fase, game
  over e recomeço, fogo começando no modo joystick com
  direita correndo, fogo cavando e cima subindo a escada.
  `preview.png` e `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita na
  PL48/ROM B de verdade, cores exatas, ritmo/velocidade e
  leitura de teclado/joystick de tela no aparelho/emulador do
  Marcelo — é o teste dele. Se algo parecer errado, uma foto
  da tela ajuda a diagnosticar.

## Limitações declaradas

- As 16 fases são **originais**, não cópias das do PC-6001; a
  grade 16×14 é mais estreita que a clássica 28×16 — quem
  quer grade larga tem a variante RG6 32×14 ao lado (decisão
  de 2026-12-18, ver acima).
- A IA dos guardas é perseguição direta com escada mais perto
  (decisão recalculada a cada 8 quadros, escalonada); eles não
  planejam rota nem evitam buracos de propósito — caem neles,
  como no clássico, mas sem a astúcia dos guardas originais.
- Sem editor de fases, sem modo de dois jogadores e sem
  salvar recorde; vida extra é por fase vencida, sem bônus de
  tempo.
- Cair de qualquer altura não machuca; só guarda ativo e
  buraco fechando com o herói dentro tiram vida.
- O WAV usa `--fast` (pensado para emulador); para hardware
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade dos
  guardas e do tempo de buraco depois do primeiro teste real,
  e mais fases se ele quiser (cabem muitas nos 48 KB).
