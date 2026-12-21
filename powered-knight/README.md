# POWERED KNIGHT MC-1000 — PL48

Conversão homebrew do **Powered Knight** (ASCII, 1982), sub-jogo
do **AX-6** do NEC PC-6001 (Mode 2, 32 KB; autoria de Junpei
Ryotsu nas fontes públicas), recriada do zero em C para o
**CCE MC-1000** (z88dk, alvo `+mc1000`). Conjunto
**“PC 6001 - PL48 + MC 1000”**, pedido de Marcelo Coelho Silva
em 2026-12-18.

> ## ⚠️ EXIGE ROM B + PL48 (48 KB)
>
> **Este título exige a expansão PL48 conectada, com a ROM B
> incorporada (48 KB).** Como o original é Mode 2/32 KB, ele
> pertence ao conjunto PL48 e **não é título da máquina base de
> 16 KB** — mesmo o binário cabendo nela, o carregamento e o
> teste devem ser feitos na configuração ROM B + PL48.

**Crédito: Preparado por Marcelo Coelho Silva.**

É uma implementação **original** a partir das descrições
públicas localizadas, que são escassas: título, ano, editora,
autoria, o fato de ser o sub-jogo de ação/aventura do AX-6 e o
Mode 2/32 KB. Salas, regras, sprites e sons são, portanto,
**interpretação original** para o hardware do MC-1000: um
cavaleiro atravessa salas de um castelo com a espada, pegando a
chave de cada sala, recolhendo gemas de poder e saindo pela
porta do topo, entre gosmas, morcegos e esqueletos. Nenhuma ROM
foi baixada e nenhum código, desenho ou som do original foi
copiado.

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Canyon Climber): modo de jogo do MC-1000, IRQ própria
de 368 Hz só contando ticks, leitura direta da matriz pelo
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
- **CG6 é o modo certo aqui, sem dúvida real contra o RG6/HGR**
  (256×192, 2 cores): a aventura pede cor para separar de
  relance parede, porta, chave, gema, cavaleiro e monstro; em
  2 cores tudo viraria silhueta e a chave sumiria no cenário.
  Por isso não há preview mock de RG6: a escolha não é duvidosa.
- **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: azul é o chão de pedra e o HUD, vermelho são
  as paredes, os blocos e o perigo, amarelo são o cavaleiro, a
  chave, as gemas e os esqueletos, verde são as gosmas, a
  armadura e os detalhes do chão. O CSS=1 (buff, ciano,
  magenta, laranja) foi descartado: o chão ficaria magenta e
  não haveria o azul da pedra nem o verde dos monstros.
- A cena é desenhada uma vez por sala, na transição. Dentro da
  sala, só as entidades que mudam (cavaleiro, monstros, espada)
  são apagadas e redesenhadas, com **save-under** (os bytes da
  VRAM sob cada sprite são guardados antes de desenhar e
  restaurados ao apagar); gema e chave pegas são apagadas no
  lugar, sem repintar a cena.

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
  código e a mesma inicialização — e também exige ROM B + PL48.

## O jogo

- **Quatro salas do castelo** que se repetem em ciclo, cada
  volta um **nível** mais rápido (monstros mais ágeis; esqueletos
  mais resistentes a partir do nível 3). Cada sala tem traçado
  próprio de blocos internos.
- Em cada sala: pegue a **chave** (150 pontos) e saia pela
  **porta do topo** (500 pontos + 100 por nível acima do
  primeiro). Sem a chave, a porta fica trancada.
- **Gemas de poder** (três por sala, 200 pontos cada): a cada
  três gemas recolhidas, o **poder da espada** sobe um nível
  (até 5, mostrado como `P` no HUD) — monstros resistentes
  caem com menos golpes.
- **Monstros:** a **gosma** patrulha na horizontal; o
  **morcego** persegue rápido; o **esqueleto** persegue e aguenta
  dois golpes de poder 1 (três do nível 3 em diante). Matar
  vale **100 pontos**; golpe que não mata empurra o monstro.
- **Energia e vidas:** encostar num monstro tira 1 de energia
  (5 no total, corações no HUD), com invulnerabilidade breve
  piscando. Sem energia, perde uma das **3 vidas** e renasce na
  entrada da sala com a energia cheia. Recorde guardado
  enquanto o programa estiver ligado; telas de título e fim de
  jogo.
- A espada golpeia na **direção olhada** (última direção de
  movimento). Som AY original: golpe, gema, chave, dano, morte,
  monstro caindo e fanfarra da sala vencida.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Mover cima | `Q` (ou `I`) | cima |
| Mover baixo | `A` | baixo |
| Golpe de espada | `M` ou espaço | botão de fogo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar (ROM B + PL48)

Arquivo principal: **`powered-knight.wav`** (fita em áudio).
**Pré-requisito: PL48 conectada (ROM B, 48 KB).**

1. Copie `powered-knight.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`) na configuração com a **PL48/ROM B**, até
   o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `powered-knight.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `powered-knight-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e,
  no prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`. Também
  exige ROM B + PL48.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/powered-knight.c` — código-fonte completo e original
  (1.601 linhas, com o motor reaproveitado dos portes
  anteriores).
- `powered-knight.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, **13.959 bytes**; BSS termina em
  `0x3787`, bem dentro dos 48 KB da PL48).
- `powered-knight-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (**13.712 bytes**; BSS até `0x3965`).
- `powered-knight-v1.zip` — pacote com o WAV principal
  (`powered-knight.wav`).
- `powered-knight.map` / `powered-knight-basic.map` — símbolos
  do build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo (sala 1)
  e do título capturadas nesse teste.

Tamanhos declarados: binário principal de 13.959 bytes e
reserva BASIC de 13.712 bytes, ambos muito abaixo do teto de
48 KB do conjunto PL48; a exigência de ROM B + PL48 vem do
original Mode 2/32 KB, não do tamanho desta conversão.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o powered-knight src/powered-knight.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o powered-knight-basic src/powered-knight.c
```

As fitas usam **`--fast`** (declarado: pensado para emulador);
para um MC-1000 real com PL48, gerar sem `--fast`.

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 48 KB da PL48.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada com a direção do registrador 7 imposta (começando
  errada de propósito): **OK, 29/29 verificações** — porta de
  vídeo CG6 (`0x98`, CSS=0), reg7 configurado e reescrito nas
  varreduras sem violação de direção, linhas Y0/Y1/Y4/Y5/Y7
  varridas, página do modo de jogo inicializada, vetor IM1 na
  IRQ própria, título desenhado nas 4 cores, `M` começando no
  modo teclado com 0 pontos/3 vidas/sala 1/nível 1/energia 5,
  movimento nas quatro direções (`P`/`O`/`Q`/`A`, com `Q`
  subindo sem cancelar), espada matando monstro e pontuando,
  gema pontuando, chave destrancando e porta trocando de sala,
  contato tirando energia e, sem energia, vida com renascimento,
  sair das 4 salas subindo o nível com monstros mais rápidos,
  game over e recomeço, fogo começando no modo joystick com
  direita/baixo/espada funcionando e sem travamento.
  `preview.png` e `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade, na configuração ROM B + PL48 — é o
  teste do Marcelo. Se algo parecer errado, uma foto da tela
  ajuda a diagnosticar.

## Limitações declaradas

- **Descrições públicas escassas:** do original só se confirmou
  título, ano (1982), editora (ASCII), autoria (Junpei Ryotsu),
  ser o sub-jogo de ação/aventura do AX-6 e o Mode 2/32 KB.
  Salas, regras, monstros, chave/gemas/porta e sons são
  interpretação original plausível para um “cavaleiro poderoso”
  de 1982, **não** recriação fiel de telas ou mecânicas do
  PC-6001 — se surgirem descrições ou imagens públicas do
  original, a conversão pode ser ajustada a elas.
- Quatro salas fixas em ciclo; sem mapa maior, sem itens além
  de chave e gemas, sem chefão e sem vida extra por pontos.
- Monstros perseguem pelo eixo maior e podem ficar presos atrás
  de blocos (tentam o outro eixo uma vez); a gosma só patrulha
  na horizontal.
- A espada só golpeia na direção olhada, sem golpe diagonal; o
  poder sobe a cada três gemas e não desce ao morrer.
- O WAV usa `--fast` (pensado para emulador); para hardware
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade dos
  monstros e do alcance da espada depois do primeiro teste
  real, e mais salas/itens se o Marcelo quiser aproveitar os
  48 KB.
