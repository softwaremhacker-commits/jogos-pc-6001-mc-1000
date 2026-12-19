# GALAXY FIGHT MC-1000

Conversão homebrew inspirada na ideia geral do clássico de
combate espacial **Galaxy Fight** (AX-7, ASCII, 1983, PC-6001
Mode 1), recriada do zero em C para o **CCE MC-1000** (z88dk,
alvo `+mc1000`). Implementação **original**: nenhuma ROM,
código, desenho ou som do original foi copiado — regras,
naves, arena, formações e sons são novos. Sequência 10 do
conjunto **Jogos PC 6001 - MC 1000**, pedido de Marcelo
Coelho Silva em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Pitfall!,
Freeway, H.E.R.O.): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa,
desenho incremental com save-under, temporização compensada
por dt, página de variáveis do modo de jogo reinicializada
com placar espelhado e serviços de IRQ da ROM **não**
encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU
  à VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): o combate pede cor para distinguir de relance
  nave do jogador, caças do esquadrão, chefe, tiros de cada
  lado e escudo. **CSS=0** (verde, amarelo, azul, vermelho)
  foi escolhido deliberadamente: azul é o fundo da arena (o
  CG6 não tem preto), amarelo é a nave do jogador e os tiros
  dela, verde são os caças do esquadrão, o escudo e o planeta
  do cenário, vermelho são a nave-chefe, os tiros inimigos e
  a nebulosa. O CSS=1 (buff, ciano, magenta, laranja) foi
  descartado: não tem azul nem verde — o fundo ficaria
  magenta e sumiria o contraste nave/tiro/escudo.
- A arena (estrelas, nebulosa pontilhada, planeta no canto e
  moldura) é desenhada uma vez por onda. Naves e tiros são
  desenhados de forma incremental com **save-under** (os
  bytes da VRAM sob cada entidade são guardados antes de
  desenhar e restaurados ao apagar) — nada de apagar a tela
  toda a cada quadro.

## Regra do projeto: modo de jogo do MC-1000

Pedido do Marcelo: **usar o modo de jogo (gaming mode) do
MC-1000 na implementação de jogos**. Como ficou usado aqui:

- A fita principal é compilada com `zcc +mc1000
  -subtype=gaming` (startup=2): carregamento por **TLOAD**,
  origem `0x0100`, entrada em `0x0200`, página de variáveis
  de sistema do modo de jogo em `0x0100`–`0x01FF`.
- Na partida, o jogo **reinicializa essa página** nos valores
  seguros do cabeçalho do crt0: música/shape desligados com
  `0xFF`, ganchos `MC_JOB`/`MC_JOBM` como `RET`, `MC_KEY0`
  sem tecla pendente, placares zerados — e **espelha o
  placar** em `MC_SCOREA`/`MC_SCOREB` (pontos/100 e
  recorde/100).
- Os serviços da **IRQ da ROM** (música, shape, teclado)
  **não são encadeados**: eles mexem no AY-3-8910 e na tela
  no meio do quadro. A IRQ de 368 Hz é própria (só conta
  ticks) e entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

Combate espacial numa arena fechada, com física de inércia:

- **Esquadrões em formação em V**: os caças inimigos voam em
  formação (líder na frente), com a âncora da formação
  oscilando pela metade de cima da arena. Eles miram em você
  e atiram de vez em quando quando bem alinhados. De tempos
  em tempos um esquadrante **sai da formação e mergulha**
  sobre você acelerando e atirando; depois do mergulho ele
  volta ao posto no V. Os mergulhos ficam mais frequentes a
  cada onda.
- **Ondas**: onda 1 traz 3 caças, onda 2 traz 4, da onda 3
  em diante são 5 (exceto nas ondas de chefe). A cada onda
  os caças têm mais casco e atiram mais rápido. Vencer a
  onda repara 30 de casco e enche a energia.
- **Chefe a cada 4 ondas**: uma nave-chefe vermelha maior,
  com anel de energia, patrulha o topo da arena atirando
  **leques de 3 tiros**, escoltada por 2 caças em formação
  (nessas ondas não há mergulhos). O casco do chefe é
  16 + número da onda e aparece numa barra própria no HUD
  ("CHEFE"). Abater o chefe rende **1000 pontos** (acerto
  nele, 50; caça abatido, 150 + 10×onda; acerto em caça, 25).
- **Piloto**: girar (16 rumos), acelerar com propulsão,
  atirar e levantar o **escudo**. Não há freio: a nave
  mantém a velocidade (com arrasto moderado) e a moldura da
  arena rebate sem dano.
- **Energia única** (0–100): propulsão gasta devagar, cada
  tiro custa 4, o escudo drena enquanto estiver levantado e
  absorve tiros inimigos ao custo de 8 de energia por
  impacto. Sem usar nada, a energia recarrega. Com o escudo
  levantado não dá para atirar nem acelerar.
- **Casco** (0–100): tiro inimigo tira 20, batida em nave
  inimiga 15. Casco zerado perde uma das **3 vidas** e
  renasce no centro-baixo da arena, com invulnerabilidade
  breve. Recorde guardado enquanto o programa estiver
  ligado.
- Som AY original: tiro, acerto, explosão, zumbido do escudo
  e do mergulho, fanfarra de onda vencida.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1**
(linha Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1,
fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Girar esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Acelerar (propulsão) | `Q` (ou `I`) | cima (ou `I`) |
| Escudo | `A` | baixo |
| Atirar | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado,
`Q` acelera; no modo joystick, o mesmo ponto elétrico é o
"baixo" (escudo).

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da
máquina/DIP switches do MAME a opção **"JOYSTICK A (P1)
keyboard mapping" = On**: sem ela o joystick 1 não entra na
matriz e nenhum código do jogo consegue ligá-la de dentro.
O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`galaxy-fight.wav`** (fita em áudio).

1. Copie `galaxy-fight.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina
   rodando) → **File Manager → Cassette** → selecione
   `galaxy-fight.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é
   esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `galaxy-fight-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play
  e, no prompt `OK`, digite **`RUN`**. Rebobine antes de
  qualquer nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/galaxy-fight.c` — código-fonte completo e original,
  com o motor reaproveitado dos portes anteriores.
- `galaxy-fight.bin` / `galaxy-fight.cas` / `galaxy-fight.wav`
  — principal (modo de jogo/TLOAD, origem `0x0100`,
  15.883 bytes; BSS termina em `0x3F0D`, dentro dos 16 KB da
  máquina base).
- `galaxy-fight-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (15.636 bytes).
- `galaxy-fight.map` / `galaxy-fight-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local
  do projeto do Freeway (`../freeway-mc1000/tools/z88dk`),
  se existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `galaxy-fight-v1.zip` — pacote da versão 1 (fontes, fitas,
  prévias e este README).

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o galaxy-fight src/galaxy-fight.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o galaxy-fight-basic src/galaxy-fight.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do
  AY simulada impondo a direção do reg7 (começando com a
  direção errada de propósito): **25/25 verificações** —
  vídeo CG6, reg7 no título e reescrito nas varreduras,
  linhas Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor
  IM1 próprio, título, `M` começando no modo teclado (onda
  1, esquadrão de 3, 3 vidas, sem chefe), arena desenhada,
  formação oscilando (líder se desloca), `P` girando, `Q`
  acelerando com gasto de energia, `M` atirando, `A`
  levantando o escudo com drenagem de energia, tiros
  abatendo o esquadrão inteiro com placar espelhado em
  `MC_SCOREA`, avanço para a onda 4 de chefe (chefe vivo,
  casco 20, 2 escoltas), abate do chefe rendendo 1000
  pontos e fogo começando no modo joystick com
  direita/cima/baixo funcionando. `preview.png` e
  `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita,
  cores exatas, ritmo/velocidade e leitura de
  teclado/joystick de tela no MAME4droid de verdade — é o
  teste do Marcelo. Se algo parecer errado, uma foto da
  tela ajuda a diagnosticar.

## Limitações declaradas

- Recriação da **ideia** do combate contra esquadrões, não
  do programa original: arena, formação em V, mergulhos,
  escudo/energia, ondas e chefe são desenho novo desta
  conversão; não há modo de 2 jogadores humanos (os
  oponentes são controlados pelo computador), nem as
  telas/regras exatas do Galaxy Fight de 1983.
- O fundo do espaço é azul, não preto: o CG6 do MC6847 não
  tem preto na paleta de 4 cores. O planeta e a nebulosa
  são cenário, sem colisão.
- Sem freio nem marcha à ré: parar exige girar e acelerar
  contra a velocidade.
- Máximo de 5 inimigos e 8 tiros simultâneos; o chefe é
  simples (patrulha o topo e atira leques, sem fases nem
  pontos fracos) e as escoltas não mergulham na onda dele.
- O WAV usa `--fast` (pensado para emulador); para um
  MC-1000 real, gerar sem `--fast`.
- Próximos passos naturais: 2 jogadores no mesmo teclado,
  chefe com fases e ajuste fino de velocidade/energia
  depois do primeiro teste real.
