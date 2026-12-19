# HAMBURGER SHOP MC-1000

Conversão homebrew inspirada no clássico de gestão de lanchonete
do NEC PC-6001 (Micom Basic, 1983, Mode 1 Page 2, já traduzido
para inglês na fonte), recriada do zero em C para o **CCE
MC-1000** (z88dk, alvo `+mc1000`), a partir de descrições
públicas do jogo. Nenhuma ROM, código, arte ou som do original
foi copiado: desenhos, regras detalhadas e sons são originais, e
todo o texto do jogo é em inglês/ASCII. Sequência 05 do conjunto
**Jogos PC 6001 - MC 1000**.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental sem apagar a tela, temporização compensada por dt,
página de variáveis do modo de jogo reinicializada com placar
espelhado e serviços de IRQ da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a lanchonete pede cor para distinguir os
  ingredientes de relance. **CSS=0** (verde, amarelo, azul,
  vermelho) foi escolhido deliberadamente: verde é a alface,
  amarelo é o pão e o queijo, vermelho é o tomate e a carne,
  azul é a parede e o papel dos pedidos. O CSS=1 (buff, ciano,
  magenta, laranja) foi descartado: tiraria o verde e o
  vermelho, justamente as cores que separam alface/tomate dos
  demais ingredientes.
- O cenário é desenhado uma vez (título, início de cada dia).
  Depois, só o que muda é redesenhado: cliente que chega ou
  sai, barra de paciência, ticket do pedido, camada nova do
  hambúrguer, destaque da estação e o cozinheiro — nada de
  apagar a tela toda a cada quadro.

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

- **Até 3 clientes** no balcão, cada um com um **ticket de
  pedido**: a lista de ingredientes, de cima para baixo, na
  ordem em que devem ser postos (ícone + letra: `B` pão de
  baixo, `M` carne, `C` queijo, `L` alface, `T` tomate, `U`
  pão de cima). A seta pisca no próximo ingrediente esperado do
  cliente escolhido e o painel **NEXT** mostra o mesmo em
  tamanho grande.
- **7 estações** na parte de baixo: `BUN`, `MET` (carne), `CHS`
  (queijo), `LET` (alface), `TOM` (tomate), `TOP` (pão de cima)
  e `BIN` (lixo). O cozinheiro anda até a estação escolhida;
  apertar fogo põe aquele ingrediente na bandeja — **só entra
  se for o próximo do pedido** do cliente escolhido. Ingrediente
  errado é recusado, custa 10 pontos e um pedaço da paciência
  do cliente. Se a bandeja não serve para o cliente escolhido
  (por exemplo, trocou de cliente no meio), o painel avisa
  `WRONG / USE BIN`: jogue fora na estação `BIN` e recomece.
- **Paciência**: a barra sob cada cliente encolhe e muda de cor
  (verde → amarelo → vermelho, com a boca virando zangada). Se
  zerar, o cliente vai embora zangado e você perde uma das
  **3 vidas**.
- **Pontos**: 10 por camada certa; ao completar o pedido,
  100 + bônus pela paciência restante + 20 por dia. Servir
  rápido rende mais.
- **Dias seguintes mais corridos**: cumprir a cota de clientes
  do dia (dia 1: 5; +1 por dia, até 12) abre o dia seguinte,
  com **pedidos mais longos** (4 camadas no dia 1, até 7, sempre
  começando no pão de baixo, terminando no de cima e com pelo
  menos uma carne — repetições como queijo duplo aparecem) e
  **menos paciência** (960 quadros no dia 1, −90 por dia, mínimo
  450) e clientes chegando mais depressa.
- Recorde guardado enquanto o programa estiver ligado; telas de
  título, virada de dia e fim de jogo (`SHOP CLOSED`).
- Som AY original: camada posta, erro, cliente servido,
  cliente zangado, virada de dia e lixo.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Escolher estação | `O` / `P` (ou `Y`/`1`), segurar repete | esquerda/direita (ou `Y`/`1`) |
| Escolher cliente | `Q` (cima) / `A` (baixo) | cima / baixo |
| Pôr ingrediente (ou usar o lixo) | `M` ou espaço | botão de fogo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe de cliente; no modo joystick, o mesmo ponto elétrico é o
"baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`hamburger-shop.wav`** (fita em áudio; o
jogo tem quase 14 KB, então o carregamento leva alguns minutos).

1. Copie `hamburger-shop.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione
   `hamburger-shop.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `hamburger-shop-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e,
  no prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/hamburger-shop.c` — código-fonte completo e original
  (~1460 linhas, com o motor reaproveitado dos portes
  anteriores).
- `hamburger-shop.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, 13.839 bytes; BSS termina em
  `0x370F`, folga de 2.288 bytes até `0x3FFF` nos 16 KB da
  máquina base).
- `hamburger-shop-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (13.592 bytes).
- `hamburger-shop.map` / `hamburger-shop-basic.map` — símbolos
  do build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `hamburger-shop-v1.zip` — pacote com todos os arquivos acima.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o hamburger-shop src/hamburger-shop.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o hamburger-shop-basic src/hamburger-shop.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **30/30 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com dia 1/3 vidas/cota
  5, cliente esperando com pedido de 4 camadas `BUN..TOP` com
  carne, paciência andando, `P`/`O` trocando de estação, `A`/`Q`
  trocando de cliente sem cancelar, ingrediente errado recusado
  custando paciência, montar o pedido na ordem servindo e
  pontuando, placar espelhado em `MC_SCOREA`, estação `BIN`
  esvaziando a bandeja, cota cumprida avançando para o dia 2
  mais corrido (cota 6, paciência máxima 870), paciência zerada
  tirando vida, e fogo começando no modo joystick com
  esquerda/direita/cima/baixo/fogo funcionando.
  `preview.png` e `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **3 clientes** por vez e uma bandeja só; não há bebidas,
  fritas, acompanhamentos nem caixa/estoque — o foco é montar
  na ordem contra a paciência, como descrito nas fontes
  públicas do original.
- Ingrediente errado é **recusado** (não entra na pilha), em vez
  de estragar o hambúrguer; o castigo é pontos e paciência. A
  estação `BIN` existe para quando a bandeja não combina com o
  cliente escolhido.
- Pedidos têm de 4 a 7 camadas, sempre com pão embaixo e em
  cima e pelo menos uma carne; os recheios são sorteados entre
  carne/queijo/alface/tomate, com repetição possível.
- O desenho inicial do cenário (título e abertura de cada dia)
  leva cerca de um segundo; durante o jogo o redesenho é
  incremental e só do que muda.
- Sem música de fundo; os efeitos são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de paciência/cotas
  depois do primeiro teste real e, se fizer sentido, bebidas ou
  fritas como estações extras.
