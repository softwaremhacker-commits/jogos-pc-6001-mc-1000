# RUPTUS MC-1000 (PC-6001, homebrew Inufuto, 32 KB)

> **EXIGE ROM B + expansão PL48 (48 KB de RAM).** Não roda no
> MC-1000 base de 16 KB nem só com a ROM A: o binário passa de
> 16 KB de propósito, para caber o escopo maior. Conjunto
> **PC 6001 - PL48 + MC 1000**, pedido de Marcelo Coelho Silva
> em 2026-12-18. Não publicado ainda.

Conversão homebrew de **Ruptus** (homebrew de Inufuto para o
NEC PC-6001, 32 KB; tiro multidirecional no estilo das
descrições públicas do gênero: voo livre sobre um campo maior
que a tela destruindo bases gigantes), recriada do zero em C
para o **CCE MC-1000** (z88dk, alvo `+mc1000`). É uma
implementação **original** das regras publicamente descritas:
nenhuma ROM foi baixada e nenhum código, desenho ou som do
original foi copiado — mundo, sprites e sons são originais,
feitos para o hardware do MC-1000.

**Crédito: Preparado por Marcelo Coelho Silva.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Canyon Climber): modo de jogo do MC-1000, IRQ própria
de 368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental com save-under sem apagar a tela, temporização
compensada por dt, página de variáveis do modo de jogo
reinicializada com placar espelhado e serviços de IRQ da ROM
**não** encadeados. As funções quentes de mundo (delta,
relativo, abs, sinal, wrap) são assembly próprio: em C custavam
o quadro inteiro e como macros inchavam o código para dentro
da janela da VRAM.

## Memória (PL48)

RAM de `0x0000` a `0xBFFF`, mas `0x8000`–`0x9FFF` é a janela
comutada da VRAM (bit 0 da porta `0x80` = 0 mostra a VRAM).
Por isso código, dados e BSS ficam **abaixo de `0x8000`** e a
VRAM CG6 segue em `0x8000`: a principal (TLOAD) tem BSS até
`0x5A05` e a reserva BASIC até `0x5BE3`, conferidos no `.map`
do build. Tamanhos exatos na seção Arquivos.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 **CSS=0**, bit0=0 (acesso da
  CPU à VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): separar de relance nave, base, caçador, mina e tiro
  por cor vale mais que resolução num campo rolante. **CSS=0**
  (verde, amarelo, azul, vermelho): azul é o espaço (o CG6 não
  tem preto), verde é a nave e os canhões, amarelo são tiros,
  minas e o miolo do núcleo, vermelho são caçadores, núcleo e
  perigo. O CSS=1 (buff, ciano, magenta, laranja) foi
  descartado: o espaço ficaria magenta e não haveria verde nem
  vermelho.
- A nave fica fixa no centro e o **mundo de 640×480 rola** ao
  redor (com volta nas bordas). Desenho **incremental**: nada
  de apagar a tela por quadro — estrelas, caixas das bases,
  entidades (save-under: bytes da VRAM sob cada sprite
  guardados e restaurados), tiros e partículas são apagados e
  redesenhados só onde mudam; a nave é desenhada logo após as
  bases e apagada por último, para não piscar sumida. HUD com
  **radar** das bases (vermelho), caçadores (amarelo) e nave
  (verde) no canto superior direito.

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
  código e a mesma inicialização.

## O jogo

- **Voo livre em 8 direções** sobre um campo rolante de
  640×480 que dá a volta nas bordas: a nave voa sempre, o
  comando só muda o rumo (diagonais incluídas). O **radar**
  mostra onde estão as bases.
- Objetivo do nível: **destruir todas as bases gigantes**.
  Cada base é um **núcleo** cercado de **seis canhões** que
  atiram quando a nave chega perto. A base cai destruindo o
  núcleo (3 a 6 tiros conforme o nível; **1000 pontos + 100
  por canhão ainda vivo**) ou derrubando os seis canhões
  (**500 pontos**; cada canhão vale **200**). Nível 1 tem
  4 bases, e sobe uma por nível até 6, com núcleo mais duro,
  caçadores mais numerosos e rápidos. Limpar o nível paga
  **500 × nível**.
- **Tiro duplo**: cada disparo sai para a **frente e para
  trás ao mesmo tempo**, no rumo da nave.
- **Caçadores** surgem nas bordas e perseguem a nave atirando
  (**100 pontos**). **Minas** espalhadas pelo campo matam no
  contato e valem **50** abatidas. De tempos em tempos uma
  **nave espiã** cruza o campo: abatê-la vale **500**; se ela
  escapar depois de avistada, dispara o **ALERTA** (piscando
  no HUD) e os caçadores passam a surgir em dobro de
  frequência até o fim do nível.
- **3 vidas**, vida extra a cada 10.000 pontos. Perde vida
  batendo em caçador, mina, canhão, núcleo ou tiro inimigo;
  renasce no centro do campo com invulnerabilidade piscando.
  Recorde guardado enquanto o programa estiver ligado; telas
  de título e fim de jogo.
- Som AY original: tiro, canhão, explosões, espiã abatida,
  sirene do alerta, morte e fanfarra do nível vencido.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Rumo (8 direções) | `O`/`P`/`Q`/`A` e combinações (ou `Y`/`1`/`I`) | direções do joystick (diagonais incluídas) |
| Atirar (frente+trás) | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
é cima; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping"
= On**: sem ela o joystick 1 não entra na matriz e nenhum
código do jogo consegue ligá-la de dentro. O teclado virtual
funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`ruptus.wav`** (fita em áudio; o jogo tem
quase 23 KB, então o carregamento leva alguns minutos).
**Requer a configuração com ROM B + PL48 (48 KB)** — no
MC-1000 base de 16 KB ele não cabe.

1. Copie `ruptus.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 com a PL48/ROM B**
   até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando)
   → **File Manager → Cassette** → selecione `ruptus.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `ruptus-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/ruptus.c` — código-fonte completo e original
  (2048 linhas, com o motor reaproveitado dos portes
  anteriores e as funções quentes de mundo em assembly).
- `ruptus.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, **22.789 bytes**; BSS até
  `0x5A05`, abaixo da janela da VRAM; exige os 48 KB da PL48).
- `ruptus-basic.bin` / `.cas` / `.wav` — reserva `LOAD` +
  `RUN` (**22.542 bytes**; BSS até `0x5BE3`).
- `ruptus-v1.zip` — pacote com o WAV principal
  (`ruptus.wav`).
- `ruptus.map` / `ruptus-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo (nave
  encarando uma base) e do título capturadas nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o ruptus src/ruptus.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o ruptus-basic src/ruptus.c
```

## O que foi testado

- Compilação limpa das duas variantes; BSS das duas conferida
  abaixo de `0x8000` (janela da VRAM) e tamanhos declarados
  acima — o jogo passa dos 16 KB da máquina base de propósito
  e exige ROM B + PL48.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **28/28 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1
  próprio, título, `M` começando no modo teclado com
  0 pontos/3 vidas/4 bases, voo contínuo, `P` mudando o rumo,
  diagonal `Q+P`, tiro frente+trás, caçador abatido, canhão e
  núcleo destruídos derrubando a base, última base subindo o
  nível (5 bases), colisão com caçador e com mina perdendo
  vida e renascendo, espiã escapando disparando o ALERTA,
  game over e recomeço, fogo começando no modo joystick com
  direita/baixo/fogo funcionando. `preview.png` e
  `preview-title.png` saíram daí (a prévia do jogo guarda o
  melhor quadro de uma janela).
- Ritmo medido nesse emulador: cerca de 13 quadros/s perto de
  uma base e 20 quadros/s em voo livre, com a compensação por
  dt mantendo a velocidade do mundo.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de
  tela no MAME4droid de verdade (com a PL48/ROM B) — é o teste
  do Marcelo. Se algo parecer errado, uma foto da tela ajuda a
  diagnosticar.

## Limitações declaradas

- Recriação **inspirada nas descrições públicas** do gênero
  (bases com núcleo e seis canhões, tiro frente+trás, espiã e
  alerta, radar): o traçado do campo, a posição das bases e
  os números de pontos são próprios, não cópia do PC-6001.
- O campo é um toro de 640×480 com volta nas bordas e as bases
  ficam em posições fixas por nível (deslocadas a cada nível);
  não há o mapa maior com condição de alerta em estágios nem
  formações de caçadores em esquadrilha — eles perseguem um a
  um.
- Os tiros inimigos saem em 8 direções aproximadas rumo à
  nave, sem mira fina; os canhões atiram um de cada vez por
  base.
- A espiã cruza sempre da esquerda para a direita e o ALERTA
  só dobra a frequência dos caçadores; não há perseguição
  reforçada nem bônus por limpar o nível sem alerta.
- Ritmo de quadros abaixo dos 30 fps dos portes de tela fixa
  (ver medição acima): é o preço do mundo rolante com dezenas
  de entidades em C no sccz80; a compensação por dt mantém a
  velocidade, mas o movimento é menos suave perto das bases.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade da nave
  e dos caçadores depois do primeiro teste real, e esquadrilha
  de caçadores em formação se o Marcelo quiser.
