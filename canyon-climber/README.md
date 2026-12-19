# CANYON CLIMBER MC-1000

Conversão homebrew do clássico de plataformas **Canyon Climber**
(Datasoft, 1982; versão NEC PC-6001), recriada do zero em C para o
**CCE MC-1000** (z88dk, alvo `+mc1000`). É uma implementação
**original** das regras publicamente descritas do jogo — escalar
plataformas e escadas de um cânion até o topo de cada tela,
desviando de cabras que empurram, pedras que caem e flechas, com
pontes sobre o rio na segunda tela. Nenhuma ROM foi baixada e
nenhum código, desenho ou som do original foi copiado: telas,
sprites e sons são originais, feitos para o hardware do MC-1000.
Sequência 01 do conjunto **Jogos PC 6001 - MC 1000**, pedido de
Marcelo Coelho Silva em 2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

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
  2 cores): a cena pede cor para separar de relance céu, rocha,
  plataforma, escada, água e perigo. **CSS=0** (verde, amarelo,
  azul, vermelho) foi escolhido deliberadamente: azul é o céu e
  o rio, vermelho é a rocha do cânion, amarelo são as
  plataformas, as pontes e os tesouros, verde são as escadas e a
  vegetação. O CSS=1 (buff, ciano, magenta, laranja) foi
  descartado: o céu ficaria magenta e não haveria o azul do rio
  nem o verde das escadas.
- A cena é desenhada uma vez por tela, na transição. Dentro da
  tela, só as entidades que mudam (herói, cabras, pedras,
  flechas) são apagadas e redesenhadas, com **save-under** (os
  bytes da VRAM sob cada sprite são guardados antes de desenhar
  e restaurados ao apagar) — nada de apagar a tela toda a cada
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
  `MC_SCOREA`/`MC_SCOREB` (pontos/100, pois o placar passa de
  255 dezenas).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **Três telas fixas** que se repetem em ciclo, cada volta um
  **nível** mais rápido (cabras, pedras e flechas aceleram e
  surgem com mais frequência):
  1. **O cânion** — plataformas em zigue-zague ligadas por
     escadas, duas cabras patrulhando patamares.
  2. **O rio** — margens e duas **pontes** sobre a água (cair
     no rio perde vida; pule os vãos entre as pontes), depois a
     subida pelas plataformas.
  3. **O pico** — plataformas mais estreitas e três cabras,
     inclusive no chão.
- O objetivo de cada tela é chegar à **bandeira e ao baú no
  topo**: vence a tela e ganha **500 pontos** (+100 por nível
  acima do primeiro).
- **Pontos por altura:** cada patamar novo alcançado na tela
  vale **50 pontos** (não repete ao morrer e subir de novo).
  **Tesouros** no caminho (dois por tela) valem **200 pontos**
  cada. O HUD mostra pontos, vidas, tela (1 a 3) e nível.
- **3 vidas.** Perde vida ao ser atingido por **pedra que cai**
  do topo do cânion ou por **flecha** disparada das margens na
  altura de um patamar, ou ao **cair no rio**. Ao perder vida,
  renasce no início da mesma tela, com alguns segundos de
  invulnerabilidade piscando. Recorde guardado enquanto o
  programa estiver ligado; telas de título e fim de jogo.
- **Cabras empurram, não matam direto:** encostar numa cabra
  joga o escalador para o lado — o perigo é ser empurrado para
  fora da plataforma, para o rio ou para a trajetória de uma
  pedra ou flecha. Pule por cima delas ou espere passarem.
- O escalador corre, pula (inclusive os vãos das pontes), sobe
  e desce escadas e pode pular da escada com o fogo. Cair de um
  patamar para outro mais baixo não machuca.
- Som AY original: pulo, tesouro, empurrão da cabra, pedra
  quebrando, flecha, morte e fanfarra da tela vencida.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Correr esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Subir escada | `Q` (ou `I`) sobre a escada | cima sobre a escada |
| Descer escada | `A` sobre a escada | baixo sobre a escada |
| Pular | `Q`/`I` fora da escada, `M` ou espaço | cima fora da escada ou botão de fogo |
| Pular da escada | `M` ou espaço na escada | botão de fogo na escada |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe/pula; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`canyon-climber.wav`** (fita em áudio; o
jogo tem quase 16 KB, então o carregamento leva alguns minutos).

1. Copie `canyon-climber.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `canyon-climber.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `canyon-climber-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e,
  no prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/canyon-climber.c` — código-fonte completo e original
  (~1876 linhas, com o motor reaproveitado dos portes
  anteriores).
- `canyon-climber.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, 15.994 bytes; BSS termina em
  `0x3F7A`, folga de 134 bytes até `0x3FFF` nos 16 KB da
  máquina base).
- `canyon-climber-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (15.747 bytes).
- `canyon-climber-v1.zip` — pacote com o WAV principal
  (`canyon-climber.wav`).
- `canyon-climber.map` / `canyon-climber-basic.map` — símbolos
  do build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo (tela do
  rio) e do título capturadas nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o canyon-climber src/canyon-climber.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o canyon-climber-basic src/canyon-climber.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanho da principal
  conferido contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **29/29 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com 0 pontos/3 vidas,
  `P` correndo, `Q` pulando sem cancelar e voltando ao chão,
  escada subindo ao patamar e pontuando por altura, cabra
  empurrando sem tirar vida, pedra e flecha matando com
  renascimento, tesouro pontuando, bandeira vencendo as três
  telas e subindo o nível com perigos mais rápidos, queda no
  rio perdendo vida, game over e recomeco, fogo começando no
  modo joystick com direita/cima/baixo funcionando.
  `preview.png` e `preview-title.png` saíram daí (a prévia do
  jogo guarda o melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- As três telas são **recriações originais inspiradas** nas
  descrições do clássico (cânion, rio com pontes, pico), não
  cópias dos desenhos do PC-6001; os traçados de plataformas e
  escadas são próprios.
- Cabras só patrulham o patamar em linha reta e empurram uma
  vez por contato (com invulnerabilidade breve em seguida); não
  há a cabra que desce escadas nem empurrões em cadeia.
- Pedras caem na vertical em posições sorteadas e flechas voam
  na altura de um patamar sorteado; não há aviso sonoro/visual
  antes de surgirem, além do som da flecha ao ser disparada.
- Cair de qualquer altura para um patamar mais baixo não
  machuca; só o rio e os projéteis tiram vida.
- Sem vida extra por pontos e sem bônus de tempo; o placar é
  altura + tesouros + telas vencidas.
- A variante BASIC (`LOAD` + `RUN`) tem BSS até `0x4158`, acima
  dos 16 KB da máquina base — a principal (TLOAD) é a que cabe
  nos 16 KB, como nos portes anteriores; a BASIC é reserva para
  máquina/emulador com mais RAM.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade das
  cabras/pedras/flechas e do empurrão depois do primeiro teste
  real, e vida extra a cada 5.000 pontos se o Marcelo quiser.
