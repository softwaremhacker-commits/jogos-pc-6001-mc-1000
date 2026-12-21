# AERIAL MC-1000 (PC-6001, homebrew Inufuto, 32 KB)

> **EXIGE ROM B + expansão PL48 (48 KB de RAM).** Não roda no
> MC-1000 base de 16 KB nem só com a ROM A: o binário principal
> tem 22.212 bytes, acima dos 16 KB de propósito, no escopo do
> original de 32 KB. Conjunto **PC 6001 - PL48 + MC 1000**,
> pedido de Marcelo Coelho Silva em 2026-12-18. Não publicado.

Conversão homebrew de **Aerial** (Inufuto, homebrew para o NEC
PC-6001), recriada do zero em C para o **CCE MC-1000** (z88dk,
alvo `+mc1000`). É uma implementação **original** das regras
publicamente descritas — tiro lateral de biplano no estilo
Scramble, sem bombas e sem tiro para trás: o avião **inclina ao
subir/descer e o tiro sai em três direções** conforme a
inclinação (para cima, reto, para baixo). Aviões inimigos vêm
**da frente e de trás** atirando, **canhões e tanques** atiram
do solo, **silos lançam mísseis teleguiados** e depósitos são
alvos; de vez em quando um abate solta **vida extra**. Ao fim
de cada nível surge um **dirigível-chefe** grande que atira;
do **nível 3 em diante são dois ao mesmo tempo**. Níveis
seguintes têm mais aviões, atirando com mais frequência. O
avião **não colide com o solo** (raspa o terreno). Nenhuma ROM
foi baixada e nenhum código, desenho ou som do original foi
copiado: sprites, paisagem, música e sons são originais, feitos
para o hardware do MC-1000.

**Crédito: Preparado por Marcelo Coelho Silva.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!, Canyon Climber): modo de jogo do MC-1000,
IRQ própria de 368 Hz só contando ticks, leitura direta da
matriz pelo AY-3-8910 (reescrevendo o registrador de direção a
cada varredura), modo de entrada escolhido por quem começa,
desenho incremental sem apagar a tela, temporização compensada
por dt, página de variáveis do modo de jogo reinicializada com
placar espelhado e serviços de IRQ da ROM **não** encadeados.

## Memória (PL48)

RAM de `0x0000` a `0xBFFF`, mas `0x8000`–`0x9FFF` é a janela
comutada da VRAM (bit 0 da porta `0x80` = 0 mostra a VRAM).
Por isso código, dados e BSS ficam **abaixo de `0x8000`**
(conferido no `.map`): a principal termina o BSS em `0x57C4` e
a reserva BASIC em `0x59A2`, com folga de sobra até a janela.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), **bit1 CSS=0**, bit0=0 (acesso da
  CPU à VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): sem cor não se separa de relance biplano amigo,
  avião inimigo, tiro, alvo de solo e dirigível. **CSS=0**
  (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: azul é o céu, verde é o solo, amarelo são o
  biplano, as nuvens e o cume do terreno, vermelho são as
  montanhas distantes, os inimigos e o perigo. O CSS=1 (buff,
  ciano, magenta, laranja) foi descartado: o céu ficaria
  magenta e não haveria o verde do solo nem o vermelho.
- Desenho **incremental**: a paisagem (céu, montanhas em
  paralaxe, solo ondulado, nuvens) rola com o voo; cada
  entidade é apagada repintando só o fundo sob ela
  (céu/montanha/solo) e redesenhada na nova posição — nada de
  apagar a tela toda a cada quadro. O HUD só redesenha o que
  muda (pontos, vidas, nível e a barra de progresso/HP do
  chefe).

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
  código e a mesma inicialização (também exige a PL48).

## O jogo

- Voo lateral contínuo sobre terreno ondulado com montanhas ao
  fundo e nuvens em paralaxe. A barra do HUD mostra o avanço
  do nível; no fim, a rolagem para e entra o **dirigível**.
- **Tiro mirado pela inclinação:** subir inclina o biplano
  para cima e o tiro sai diagonal para cima; descer inclina
  para baixo e o tiro sai diagonal para baixo; nivelado, tiro
  reto. Sem bombas, sem tiro para trás — para acertar alvo de
  solo é preciso descer inclinando, como no original.
- **Inimigos:** aviões de frente (da direita) e de trás (da
  esquerda, mais rápidos), ondulando e atirando mirado;
  canhões antiaéreos (2 HP) e tanques que andam atiram do
  solo; silos lançam **mísseis teleguiados** (derrubáveis a
  tiro); depósitos (3 HP) são alvos passivos.
- **Chefe:** dirigível grande que paira à direita balançando e
  dispara rajada de três tiros; pisca ao ser atingido. HP
  cresce por nível; **do nível 3 são dois dirigíveis ao mesmo
  tempo**, em alturas diferentes. Derrubar todos vence o
  nível, paga bônus e sobe a dificuldade (surgimento e tiro
  inimigos mais frequentes, aviões mais rápidos — tabela de
  8 níveis, depois repete a última linha).
- **Pontos:** avião 100, canhão 150, tanque 150, silo 200,
  depósito 100, míssil 50, acerto no dirigível 10, dirigível
  derrubado 1000, bônus de nível 250 + 50×nível.
- **3 vidas** (máx. 6). Perde vida ao ser atingido por tiro
  inimigo, colidir com avião/míssil/dirigível. Renasce com
  invulnerabilidade piscando; o chefe continua se a morte for
  na luta. **Estrela de vida extra** cai de vez em quando de
  um abate (com vidas cheias vale 500). Recorde guardado
  enquanto o programa estiver ligado.
- Som AY original: tiro, explosão, acerto no chefe, lançamento
  de míssil, vida extra, morte e fanfarra do nível, mais
  **linha de baixo** no canal B durante o voo e melodia no
  título (mixer `0x5A`: tons A+B, ruído no C).

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Voar esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Subir inclinando | `Q` (ou `I`) | cima |
| Descer inclinando | `A` | baixo |
| Atirar (na inclinação) | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping"
= On**: sem ela o joystick 1 não entra na matriz e nenhum
código do jogo consegue ligá-la de dentro. O teclado virtual
funciona independentemente.

## Como carregar (ROM B + PL48)

Arquivo principal: **`aerial.wav`** (fita em áudio, com
`--fast`, pensado para emulador; o jogo tem 22 KB, então o
carregamento leva alguns minutos). **Exige a ROM B com a PL48
conectada (48 KB)** — no MC-1000 base de 16 KB ele não cabe.

1. Copie `aerial.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando)
   → **File Manager → Cassette** → selecione `aerial.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `aerial-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/aerial.c` — código-fonte completo e original (1.975
  linhas, com o motor reaproveitado dos portes anteriores).
- `aerial.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, **22.212 bytes**; BSS termina
  em `0x57C4`, abaixo da janela da VRAM em `0x8000`).
- `aerial-basic.bin` / `.cas` / `.wav` — reserva `LOAD` +
  `RUN` (**21.965 bytes**; BSS até `0x59A2`).
- `aerial-v1.zip` — pacote com o WAV principal
  (`aerial.wav`).
- `aerial.map` / `aerial-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico
  (pilha em `0x7FFF`, acima do BSS e abaixo da VRAM, como na
  PL48).
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o aerial src/aerial.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o aerial-basic src/aerial.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos e fim do BSS
  conferidos contra a janela da VRAM da PL48 (`0x8000`).
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **31/31 verificações** — vídeo CG6
  CSS=0, reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1
  próprio, título, `M` começando no modo teclado (nível 1,
  3 vidas), `P` voando, `Q` subindo inclinando, `A` descendo
  inclinando, `M` atirando, raspar o solo sem morrer, tiro
  derrubando avião (+100) e silo com tiro inclinado (+200),
  míssil teleguiado matando com renascimento, estrela dando
  vida extra, fim do nível trazendo o dirigível, derrubar o
  dirigível vencendo o nível (+1000) e subindo ao nível 2,
  dois dirigíveis simultâneos no nível 3, game over e
  recomeço, fogo começando no modo joystick com
  direita/cima/baixo/fogo funcionando. `preview.png` e
  `preview-title.png` saíram daí (a prévia do jogo guarda o
  melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita na
  ROM B + PL48, cores exatas, ritmo/velocidade e leitura de
  teclado/joystick de tela no MAME4droid de verdade — é o
  teste do Marcelo. Se algo parecer errado, uma foto da tela
  ajuda a diagnosticar.

## Limitações declaradas

- Recriação **original inspirada** nas descrições públicas do
  Aerial do Inufuto (biplano, tiro em três direções pela
  inclinação, aviões dos dois lados, canhões e mísseis do
  solo, dirigível-chefe, dois chefes nos níveis avançados,
  vida extra ocasional); traçados, sprites, paisagem, música
  e números de balanceamento são próprios, não cópias do
  PC-6001.
- O terreno é ondulação procedural com montanhas em paralaxe
  (4 temas que alternam por nível), não um traçado fixo de
  fase; alvos de solo surgem em intervalos sorteados.
- Míssil teleguia de forma simples (corrige a vertical e o
  sentido horizontal depois da subida inicial) e tem vida
  útil limitada; aviões inimigos ondulam em senoide simples.
- Sem bônus de tempo nem vida extra por pontos (só a estrela);
  a tabela de dificuldade tem 8 linhas e depois repete a
  última, com HP do chefe crescendo até o nível 8.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade dos
  aviões/mísseis e da frequência de tiro depois do primeiro
  teste real, e formações de aviões em esquadrilha se o
  Marcelo quiser.
