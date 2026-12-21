# MOON RAIDERS MC-1000 (PC-6001, 32 KB)

> **EXIGE ROM B + expansão PL48 (48 KB de RAM).** Não roda no
> MC-1000 base de 16 KB nem só com a ROM A: o binário passa de
> 16 KB de propósito, para caber o escopo maior. Conjunto
> **PC 6001 - PL48 + MC 1000**, pedido de Marcelo Coelho Silva
> em 2026-12-18. Não publicado ainda.

Conversão homebrew do **Moon Raiders do NEC PC-6001** (homebrew
de 2010 em cartucho, RAM=32k na fonte de colecionadores da linha
PC-6001A), recriada do zero em C para o **CCE MC-1000** (z88dk,
alvo `+mc1000`). É uma implementação **original**: nenhuma ROM
foi baixada e nenhum código, desenho ou som do original foi
copiado — sprites, sons, setores e regras de detalhe são
originais, feitos para o hardware do MC-1000.

**Crédito: Preparado por Marcelo Coelho Silva.**

**Ressalva de fonte:** das descrições públicas localizadas só
constam o título, o gênero (ação espacial), o ano/formato
(homebrew de 2010 em cartucho) e a RAM de 32 KB; nenhuma
descrição pública das regras detalhadas foi localizada. As
regras abaixo são, portanto, uma criação original para o
título — defender os cristais de minério da colônia lunar dos
saqueadores que descem com raio trator para roubá-los — e não
uma reprodução documentada do original. Se o Marcelo tiver
material do original (manual, vídeo, relato), as regras podem
ser ajustadas numa v2.

Reaproveita o motor provado dos portes anteriores: modo de
jogo do MC-1000, IRQ própria de 368 Hz só contando ticks,
leitura direta da matriz pelo AY-3-8910 (reescrevendo o
registrador de direção a cada varredura), modo de entrada
escolhido por quem começa, desenho incremental com save-under
sem apagar a tela, temporização compensada por dt, página de
variáveis do modo de jogo reinicializada com placar espelhado
e serviços de IRQ da ROM **não** encadeados.

## Memória (PL48)

RAM de `0x0000` a `0xBFFF`, mas `0x8000`–`0x9FFF` é a janela
comutada da VRAM (bit 0 da porta `0x80` = 0 mostra a VRAM).
Por isso código, dados e BSS ficam **abaixo de `0x8000`**
(BSS termina em `0x6465`, conferido no `.map` do build) e a
VRAM CG6 segue em `0x8000`. Tamanhos exatos na seção Arquivos.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a cena pede cor para separar de relance céu, solo,
  cristal, colônia e perigo. **CSS=0** (verde, amarelo, azul,
  vermelho) foi escolhido deliberadamente: azul é o céu lunar
  (o CG6 não tem preto), amarelo são o solo e os cristais,
  verde são a nave, a cúpula e a vegetação do HUD, vermelho
  são os saqueadores, as montanhas e o perigo. O CSS=1 (buff,
  ciano, magenta, laranja) foi descartado: o céu ficaria
  magenta e não haveria verde nem vermelho.
- A cena é desenhada uma vez por onda/transição. Dentro da
  onda, só as entidades que mudam (nave, saqueadores, cristais
  em movimento, power-up, nave-mãe) são apagadas e
  redesenhadas, com **save-under** (os bytes da VRAM sob cada
  sprite são guardados antes de desenhar e restaurados ao
  apagar; cristal parado no chão nem é redesenhado) — nada de
  apagar a tela toda a cada quadro.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/10, teto de 255).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio
  do quadro. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização — e também exige a PL48,
  porque também passa de 16 KB.

## O jogo

Você pilota o módulo de defesa da colônia lunar. No solo há
**6 cristais de minério**; os saqueadores descem em ondas
para roubá-los. **Se todos os cristais se perderem, a colônia
cai e é fim de jogo, mesmo com vidas sobrando.**

- **Ondas e setores:** cada onda é um dos **8 setores** da Lua
  (Mare da Tranquilidade, Cratera Tycho, Oceano das
  Tempestades, Mare da Serenidade, Cratera Copérnico, Mare
  das Chuvas, Planalto de Aristarco, Lado Oculto), com relevo,
  posição da Terra, cúpula e torre próprios e briefing na
  tela. A cota de saqueadores cresce de 10 a 28 nas 16 ondas
  tabeladas e depois repete o ciclo mais rápido. Onda limpa
  paga **200 por cristal restante + 100 por onda** e uma nova
  carga repõe **1 cristal** entre ondas.
- **Saqueadores (6 tipos, 2 quadros de animação):**
  - **Batedor** (50) — cruza a tela em zigue-zague atirando.
  - **Ladrão do raio** (150, +100 se derrubado carregando) —
    paira sobre um cristal, liga o **raio trator**, levanta o
    cristal e foge pelo topo. Se escapar, o cristal se perde.
  - **Caçador** (100) — patrulha e atira mirando na nave.
  - **Porta-drones** (200, 2 HP) — solta **drones** (80) que
    mergulham na nave.
  - **Blindado** (250, 3 HP) — como o ladrão, mas lento e
    resistente ao raio.
  - **Nave-mãe** (1500) a cada 4 ondas, com escolta reduzida,
    leque de 3 tiros e muito HP.
- **Resgate:** derrubar o ladrão no ar faz o cristal **cair**.
  Apare-o com a nave (+300), carregue-o (a nave fica mais
  lenta) e desça até o solo para depositá-lo (+200). Se cair
  de pouca altura, o cristal pousa intacto (+100); de muito
  alto, **estilhaça** e se perde. Se a nave for atingida
  carregando, o cristal cai de novo.
- **A nave** voa em todas as direções sobre o relevo, com
  gravidade lunar leve puxando para baixo; pousar no solo é
  seguro. Atira 2 tiros simultâneos (3 em leque com power-up).
- **Power-ups** caem de saqueadores derrubados: **T** tiro
  triplo, **E** escudo (absorve 1 tiro), **R** tiro rápido,
  **B** bomba (limpa a tela; nave-mãe só sofre dano) e **+**
  nova carga de cristal. **3 vidas**, vida extra a cada
  10.000 pontos, recorde enquanto o programa estiver ligado,
  telas de título e fim de jogo com estatísticas (pontos,
  onda, abates, rescates, recorde).
- **3 dificuldades** (O/P no título): mudam ritmo de surgimento,
  cadência de tiro inimigo, velocidade e HP da nave-mãe.
- Som AY original: tiro, explosão, sirene do raio trator,
  impacto, resgate, onda completa, vida extra, power-up,
  nave-mãe e linha de baixo no canal B durante a partida.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Voar esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Subir | `Q` (ou `I`) | cima |
| Descer | `A` | baixo |
| Atirar | `M` ou espaço | botão de fogo |
| Título: dificuldade | `O` / `P` | esquerda/direita |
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

Arquivo principal: **`moon-raiders.wav`** (fita em áudio com
`--fast`, pensado para emulador; o jogo tem ~25 KB, então o
carregamento leva alguns minutos). **Pré-requisito: máquina
com ROM B + PL48 (48 KB)** — no emulador, a configuração
equivalente (ROM B e 48 KB de RAM); no MC-1000 base de 16 KB
ele não carrega.

1. Copie `moon-raiders.wav` para a pasta de fitas do emulador
   (no MAME4droid, **`MAME4droid/roms`**, nome exato, sem
   sufixo `(1)`), ao lado do `mc1000.zip`.
2. Inicie o **MC-1000 vazio** com a ROM B/PL48 configuradas,
   até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando)
   → **File Manager → Cassette** → selecione
   `moon-raiders.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `moon-raiders-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play
  e, no prompt `OK`, digite **`RUN`**. Rebobine antes de
  qualquer nova tentativa e dê Play depois do `TLOAD`/`LOAD`.
  Também exige ROM B + PL48.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`. Para um MC-1000 real com PL48, gerar o WAV sem
`--fast` (ver Limitações).

## Arquivos

- `src/moon-raiders.c` — código-fonte completo e original
  (2.651 linhas, com o motor reaproveitado dos portes
  anteriores).
- `moon-raiders.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, **25.445 bytes**; BSS termina
  em `0x6465`, abaixo da janela da VRAM em `0x8000`, dentro
  dos 48 KB da PL48).
- `moon-raiders-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (**25.198 bytes**, também PL48).
- `moon-raiders-v1.zip` — pacote v1 com README, fontes, teste,
  previews e as duas fitas (BIN/CAS/WAV/MAP).
- `moon-raiders.map` / `moon-raiders-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o moon-raiders src/moon-raiders.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o moon-raiders-basic src/moon-raiders.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 48 KB da PL48 e BSS abaixo de `0x8000`.
- Smoke test em emulador Z80 genérico (sem BIOS, pilha no
  topo dos 48 KB), matriz do AY simulada impondo a direção do
  reg7 (começando com a direção errada de propósito):
  **35/35 verificações** — vídeo CG6/CSS=0, reg7 no título e
  reescrito nas varreduras, linhas Y0/Y1/Y4/Y5/Y7, variáveis
  do modo de jogo, vetor IM1 próprio, título, dificuldade
  O/P, `M` começando no modo teclado com 3 vidas/6 cristais/
  10 saqueadores, cena CG6, `P`/`O`/`Q`/`A` movendo a nave,
  `M` atirando, saqueadores surgindo, ladrão roubando cristal
  com o raio e escapando, tiro derrubando ladrão carregando
  e cristal aparado no ar, onda limpa com bônus e setor novo,
  tiro inimigo matando com renascimento, colônia caindo sem
  cristais, fogo começando no modo joystick com
  direita/baixo/fogo funcionando, nave-mãe da onda 4
  derrubada por tiro, power-up de escudo absorvendo tiro e
  bomba limpando saqueadores. `preview.png` e
  `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de
  tela no emulador/hardware de verdade com ROM B + PL48 — é o
  teste do Marcelo. Se algo parecer errado, uma foto da tela
  ajuda a diagnosticar.

## Limitações declaradas

- **Fonte escassa:** só título, gênero, ano/formato e RAM do
  original são públicos nas fontes localizadas; as regras
  (cristais, raio trator, resgate, setores, power-ups) são
  criação original para o título, não reprodução documentada.
  Ajustável numa v2 se surgir material do original.
- O ritmo de quadro é o do motor dos portes anteriores
  (compensado por dt); a velocidade fina de saqueadores, raio
  e queda do cristal pede o primeiro teste real para ajuste.
- A nave-mãe é desenhada com três sprites lado a lado e corpo
  retangular; não há sprite grande dedicado.
- Cristal depositado fica onde pousou (não volta à posição
  inicial); entre ondas os cristais sobreviventes são
  reposicionados e 1 é reposto.
- Sem 2 jogadores e sem bônus de tempo; o placar é abates +
  rescates + bônus de onda.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade e da
  cadência de surgimento depois do primeiro teste real, e
  conferência das regras contra qualquer material do original
  que o Marcelo tenha.
