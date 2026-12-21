# 3D ASTEROID FIRE MC-1000

> **EXIGE ROM B + expansão PL48 (48 KB).** Conjunto
> **“PC 6001 - PL48 + MC 1000”** de Marcelo Coelho Silva. Não é
> versão para a máquina base de 16 KB nem para a ROM A sozinha:
> usar com a PL48 conectada e a ROM B.

Conversão homebrew de **3D Asteroid Fire** (T&E Soft, 1982; NEC
PC-6001, Mode 2/Page 4 = 32 KB), recriada do zero em C para o
**CCE MC-1000** (z88dk, alvo `+mc1000`). É uma implementação
**original** a partir das descrições públicas escassas do jogo —
tiro em **primeira pessoa** contra asteroides que se aproximam
em 3D, **crescendo na tela** até passar pela nave ou bater nela.
Nenhuma ROM foi baixada e nenhum código, desenho ou som do
original foi copiado: projeção, asteroides (discos com crateras),
cabine e sons são originais, feitos para o hardware do MC-1000.

**Crédito: Preparado por Marcelo Coelho Silva.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Canyon Climber): modo de jogo do MC-1000, IRQ própria
de 368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental sem apagar a tela e temporização compensada pelo
período real do quadro.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 **CSS=0**, bit0=0 (acesso da CPU
  à VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a cor codifica a **distância** do asteroide —
  **verde longe, amarelo perto, vermelho em rota de impacto** —
  que é a leitura 3D central do jogo, de relance. O RG6 daria
  mira mais fina, mas perderia esse código. **CSS=0** (verde,
  amarelo, azul, vermelho) foi escolhido deliberadamente: azul é
  o espaço, verde é a mira e a cabine, amarelo são os tiros e o
  asteroide próximo, vermelho é o perigo. O CSS=1 (buff, ciano,
  magenta, laranja) foi descartado: o fundo ficaria magenta ou
  buff claro, sem o azul do espaço nem o verde da mira.
- A cabine e o HUD são desenhados uma vez. Por quadro, só as
  entidades dinâmicas (asteroides, drone, projétil, partículas,
  mira, traçantes) são apagadas no lugar anterior e redesenhadas,
  com as estrelas redesenhadas sob o que foi apagado — nada de
  apagar a tela toda. Asteroides são desenhados do longe para o
  perto, para o próximo cobrir o distante.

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

- Você está na cabine, com **mira móvel** e campo de estrelas
  fluindo para fora do centro. Asteroides surgem ao longe,
  pequenos e verdes, e **crescem ao se aproximar**, mudando para
  amarelo e depois vermelho. Até 10 ao mesmo tempo.
- **Atire com a mira sobre o asteroide** (vale o mais próximo sob
  a mira). Asteroide **grande** destruído **se parte em dois
  fragmentos** que continuam vindo; fragmento destruído some.
  Pontos: grande 100, fragmento 150, mais bônus de distância
  (10 a cada 20 de profundidade) — acertar longe, pequeno, vale
  mais. Asteroide que **passa raspando** sem bater vale 10.
- Se o asteroide chega **no centro da cabine**, bate no
  **escudo**: grande tira 25, fragmento tira 15. Escudo zerado
  perde uma das **3 vidas** e restaura o escudo; sem vidas, fim
  de jogo. Vida extra a cada 10.000 pontos.
- **Ondas:** cada onda pede uma cota de abates (10 na primeira,
  +2 por onda). Cumprir a cota dá bônus de 250 + 50×onda,
  repara 20 de escudo e sobe a onda — asteroides mais rápidos e
  surgindo com mais frequência.
- De tempos em tempos um **drone** atravessa ao fundo atirando
  um projétil que cresce em direção à cabine (−10 de escudo se
  chegar). Derrubar o drone vale 300; interceptar o projétil
  com a mira vale 50.
- Painel da cabine com **barra de escudo** (verde/amarelo/
  vermelho) e **radar** com a posição dos asteroides. HUD com
  pontos, vidas, onda e quantos faltam para a cota. Recorde
  guardado enquanto o programa estiver ligado; telas de título
  e fim de jogo.
- Som AY original: tiro, explosão, impacto no escudo, passagem
  raspando, drone, onda vencida e nave destruída.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover a mira | `O`/`P` lados, `Q` sobe, `A` desce | direções do joystick |
| Atirar | `M` ou espaço | botão de fogo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe a mira; no modo joystick, o mesmo ponto elétrico é o
"baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar

Arquivo principal: **`3d-asteroid-fire.wav`** (fita em áudio),
com a **PL48 conectada e a ROM B** (48 KB).

1. Copie `3d-asteroid-fire.wav` para a pasta de fitas do
   emulador/máquina (nome exato, sem sufixo `(1)`).
2. Inicie o MC-1000 com PL48 + ROM B até o prompt `OK` do BASIC.
3. Monte `3d-asteroid-fire.wav` como fita cassete. (Só estar na
   pasta não monta a fita.)
4. Rebobine a fita.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Dê **Play** na fita e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `3d-asteroid-fire-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e,
  no prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/3d-asteroid-fire.c` — código-fonte completo e original
  (1.537 linhas, com o motor reaproveitado dos portes
  anteriores).
- `3d-asteroid-fire.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`): binário de **16.803 bytes**,
  `.cas` de 16.814 bytes, `.wav` de 7.206.648 bytes; BSS termina
  em `0x42A3`. Dentro do orçamento de 48 KB da PL48 + ROM B
  exigida pelo conjunto.
- `3d-asteroid-fire-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN`: binário de **16.556 bytes**, `.cas` de 16.567
  bytes, `.wav` de 7.148.096 bytes; BSS termina em `0x4481`
  (acima dos 16 KB da máquina base — a PL48 é exigida também
  para a reserva).
- `3d-asteroid-fire-v1.zip` — pacote v1 com fontes, README,
  prévias, build, smoke test e as fitas WAV/CAS das duas
  variantes.
- `3d-asteroid-fire.map` / `3d-asteroid-fire-basic.map` —
  símbolos do build (o smoke test lê as variáveis por eles).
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
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o 3d-asteroid-fire src/3d-asteroid-fire.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o 3d-asteroid-fire-basic src/3d-asteroid-fire.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra o orçamento de 48 KB (PL48 + ROM B).
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito) e pilha no topo da RAM da PL48:
  **30/30 verificações** — vídeo CG6, reg7 no título e reescrito
  nas varreduras, linhas Y0/Y1/Y4/Y5/Y7, variáveis do modo de
  jogo, vetor IM1 próprio, título, `M` começando no modo teclado
  com 3 vidas/onda 1/escudo 100/cota 10, cabine desenhada,
  asteroide se aproximando (z caindo), mira andando nos quatro
  sentidos com `O`/`P`/`Q`/`A` sem cancelar, `M` atirando, tiro
  destruindo fragmento e pontuando, grande virando fragmentos,
  impacto no centro tirando escudo, passagem raspando pontuando,
  cota cumprida vencendo a onda e subindo a seguinte, escudo
  zerado com 1 vida encerrando e recomeco com 3 vidas, fogo
  começando no modo joystick com direita/cima/baixo (bit Q) e
  fogo atirando. `preview.png` e `preview-title.png` saíram daí
  (a prévia do jogo guarda o melhor quadro de uma janela com
  asteroides forçados em várias distâncias).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **Exige ROM B + PL48 (48 KB)**, como todo o conjunto
  “PC 6001 - PL48 + MC 1000” (o original de PC-6001 é de 32 KB);
  não é versão para a máquina base de 16 KB nem para a ROM A
  sozinha. A variante BASIC tem BSS até `0x4481`, acima dos
  16 KB da base.
- A descrição pública localizada do original é escassa (título,
  editora, ano e o conceito de tiro 3D contra asteroides); as
  regras finas — cota por onda, escudo de 100, fragmentação em
  dois, drone que atira, radar e os valores de pontos — são
  **recriação genérica do gênero**, não regras conferidas do
  original. Se o Marcelo tiver o manual ou uma descrição mais
  detalhada, dá para ajustar placar e estrutura.
- Asteroides são discos com crateras desenhados por tabela, não
  polígonos rotativos; a trajetória é retilínea em profundidade
  com deriva lateral lenta, sem rotação do campo.
- O ritmo medido no emulador genérico é de cerca de 13 quadros
  desenhados por segundo com compensação de dt (passos de jogo
  próximos dos 30/s do projeto); com muitos asteroides grandes
  na tela o desenho pesa mais e a compensação é parcial.
- Sem mira automática nem tiro contínuo: cada disparo é um toque
  (com recarga curta entre tiros).
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade de
  aproximação e da mira depois do primeiro teste real, e
  conferir as regras contra o original se surgir descrição
  detalhada.
