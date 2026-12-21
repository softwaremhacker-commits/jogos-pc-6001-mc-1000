# SLENDER ISLAND MC-1000

> **EXIGE ROM B + expansão PL48 (48 KB).** Conjunto
> **“PC 6001 - PL48 + MC 1000”** de Marcelo Coelho Silva. Não é
> versão para a máquina base de 16 KB nem para a ROM A sozinha:
> usar com a PL48 conectada e a ROM B.

Conversão homebrew de **Slender Island** (ONION software /
Pax Softonica, 1983; NEC PC-6001, RAM32K), recriada do zero em
C para o **CCE MC-1000** (z88dk, alvo `+mc1000`). É uma
implementação **original** a partir da descrição pública
escassa do jogo — **derrubar esquadrões sobre a ilha, com
inércia difícil**. Nenhuma ROM foi baixada e nenhum código,
desenho ou som do original foi copiado: cena, sprites e sons
são originais, feitos para o hardware do MC-1000.

**Crédito: Preparado por Marcelo Coelho Silva.**

A mecânica concreta é interpretação nossa dessa descrição,
declarada aqui: um caça defensor voa sobre uma **ilha estreita**
(“slender”) no meio do mar, com **empuxo e inércia forte** — a
direção acelera, a velocidade persiste ao soltar a tecla, o
atrito é pequeno e frear exige empuxo contrário — atirando para
cima contra **esquadrões inimigos em formação** (V, linha e
losango) que descem serpenteando sobre a ilha. Quem atravessa
a tela **bombardeia a ilha**; seis bombardeios a destroem.

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!, Canyon Climber, Runner): modo de jogo do
MC-1000, IRQ própria de 368 Hz só contando ticks, leitura
direta da matriz pelo AY-3-8910 (reescrevendo o registrador de
direção a cada varredura), modo de entrada escolhido por quem
começa, desenho incremental com save-under sem apagar a tela,
temporização compensada por dt, página de variáveis do modo de
jogo reinicializada com placar espelhado e serviços de IRQ da
ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui, sem dúvida real contra o RG6**
  (256×192 em 2 cores): a cena pede cor para separar de relance
  mar, areia, vegetação, pista, caça e inimigos. **CSS=0**
  (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: azul é o mar, amarelo são a areia, a pista e
  o caça defensor, verde são a vegetação e a faixa do líder de
  esquadrão, vermelho são os inimigos, as casas e o perigo. O
  CSS=1 (buff, ciano, magenta, laranja) foi descartado: o mar
  ficaria magenta e não haveria o azul do mar nem o verde da
  vegetação.
- A cena (mar, ilha, pista, palmeiras, casas, crateras) é
  desenhada uma vez por onda/renascimento, na transição. Dentro
  da onda, só as entidades que mudam (caça, inimigos, tiros dos
  dois lados) são apagadas e redesenhadas, com **save-under**
  (os bytes da VRAM sob cada sprite são guardados antes de
  desenhar e restaurados ao apagar) — nada de apagar a tela
  toda a cada quadro.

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

- O caça **não tem velocidade própria de cruzeiro**: as direções
  aplicam **empuxo** (aceleração) nos dois eixos, a velocidade
  **persiste** ao soltar (inércia difícil, como na descrição) e
  o atrito é pequeno; parar ou inverter exige **empuxo
  contrário**. Nas bordas do mar, rebate perdendo metade da
  velocidade.
- **Fogo atira para cima** (segurar repete com cadência).
  Derrubar um avião inimigo vale **100 pontos**; o **líder** de
  cada esquadrão (faixa verde) vale **200** e, da onda 2 em
  diante, **atira de volta** para baixo.
- **Esquadrões em formação:** V, linha e losango se alternam,
  descendo e serpenteando sobre a ilha. **Ondas:** a onda 1 tem
  cota de **12 aviões** (esquadrões de 4); cada onda soma 4 à
  cota, os inimigos descem mais rápido e surgem com mais
  frequência; da onda 3, esquadrões de 5. Vencer a onda (cota
  inteira derrubada ou atravessada) ganha **250 + 50×onda**
  pontos e **repara 1 ponto da ilha**.
- **A ilha tem 6 pontos** (barra “ILHA” no HUD): cada inimigo
  que atravessa o fundo da tela bombardeia a ilha e tira 1
  ponto; com **0, a ilha cai e o jogo acaba**, mesmo com vidas
  restantes. Crateras aparecem na cena a cada transição.
- **3 vidas** (vida extra a cada 5.000 pontos, até 5). Colisão
  com inimigo ou tiro inimigo perde vida; renasce parado sobre
  a ponta sul da ilha, com invulnerabilidade breve piscando (os
  inimigos em voo continuam). Recorde guardado enquanto o
  programa estiver ligado; telas de título e fim de jogo (com
  aviso “A ILHA CAIU” quando for o caso).
- Som AY original: tiro, explosão, bombardeio, morte, vida
  extra e fanfarra da onda vencida.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do “baixo” do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Empuxo esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Empuxo para cima | `Q` (ou `I`) | cima |
| Empuxo para baixo | `A` | baixo |
| Atirar para cima | `M` ou espaço | botão de fogo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
empurra para cima; no modo joystick, o mesmo ponto elétrico é o
“baixo” e empurra para baixo.

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **“JOYSTICK A (P1) keyboard mapping” = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar

Arquivo principal: **`slender-island.wav`** (fita em áudio), com
a **PL48 conectada e a ROM B** (48 KB).

1. Copie `slender-island.wav` para a pasta de fitas do
   emulador/máquina (nome exato, sem sufixo `(1)`).
2. Inicie o MC-1000 com PL48 + ROM B até o prompt `OK` do BASIC.
3. Monte `slender-island.wav` como fita cassete. (Só estar na
   pasta não monta a fita.)
4. Rebobine a fita.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Dê **Play** na fita e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `slender-island-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e,
  no prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`. Os WAV usam **`--fast`** (declarado: pensado para
emulador); para um MC-1000 real, gerar sem `--fast`.

## Arquivos e tamanhos

- `src/slender-island.c` — código-fonte completo e original
  (1.589 linhas, com o motor reaproveitado dos portes
  anteriores).
- `slender-island.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`): binário de **13.629 bytes**,
  `.cas` de 13.640 bytes, `.wav` de 5.860.432 bytes; BSS
  termina em `0x363D`. Dentro do orçamento de 48 KB da
  PL48 + ROM B exigida pelo conjunto.
- `slender-island-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN`: binário de **13.382 bytes**, `.cas` de
  13.393 bytes, `.wav` de 5.770.524 bytes; BSS termina em
  `0x381B`.
- `slender-island-v1.zip` — pacote v1 com fontes, README,
  prévias, build, smoke test e as fitas WAV/CAS das duas
  variantes.
- `slender-island.map` / `slender-island-basic.map` — símbolos
  do build (o smoke test lê as variáveis por eles).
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
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o slender-island src/slender-island.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o slender-island-basic src/slender-island.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra o orçamento de 48 KB (PL48 + ROM B).
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **29/29 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com 3 vidas/onda 1/
  ilha 6/cota 12, cena CG6 nas 4 cores, esquadrão surgindo em
  formação, empuxo `P` acelerando com **inércia mantendo o
  deslize sem tecla**, empuxo contrário `O` freando e
  invertendo, `Q` empurrando para cima sem cancelar, `A` para
  baixo, `M` atirando, tiro derrubando inimigo, inimigo
  atravessando bombardeando a ilha, colisão matando com
  renascimento, ilha destruída encerrando o jogo, derrubar a
  cota vencendo a onda e subindo a seguinte, game over e
  recomeço, fogo começando no modo joystick com direita/cima/
  baixo empurrando nos sentidos certos. `preview.png` e
  `preview-title.png` saíram daí (guardando o melhor quadro
  completo de uma janela).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e a sensação da inércia, leitura de
  teclado/joystick de tela e o comportamento com a PL48 + ROM B
  de verdade — é o teste do Marcelo. Se algo parecer errado,
  uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- A descrição pública de Slender Island é escassa (derrubar
  esquadrões sobre a ilha, com inércia difícil). Caça com
  empuxo/inércia atirando para cima, ilha estreita com pista,
  formações em V/linha/losango, líder que atira, ilha com 6
  pontos e ondas com cota são **interpretação nossa**, não fato
  do original de 1983.
- O caça só atira para cima; não há tiro lateral, bomba,
  escudo nem item. Inimigos serpenteiam em fase fixa, sem
  mergulho nem perseguição ao caça.
- As crateras dos bombardeios só aparecem na cena na próxima
  transição (onda/renascimento); na hora, quem avisa é o som e
  a barra “ILHA” do HUD.
- Sem bônus de tempo nem de precisão; o placar é abates +
  ondas vencidas.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino da força do empuxo e do
  atrito (a “inércia difícil”) depois do primeiro teste real, e
  eventual mergulho dos líderes se o Marcelo quiser mais
  pressão sobre a ilha.
