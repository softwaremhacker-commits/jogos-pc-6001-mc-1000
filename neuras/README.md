# NEURAS MC-1000 (PC-6001 homebrew, 32 KB)

> **EXIGE ROM B + expansão PL48 (48 KB de RAM).** Não roda no
> MC-1000 base de 16 KB nem só com a ROM A: o binário passa de
> 16 KB de propósito, para caber o escopo maior (8 labirintos,
> busca de caminho BFS dos inimigos com cache, 6 comportamentos,
> partículas, música). Conjunto **PC 6001 - PL48 + MC 1000**,
> pedido de Marcelo Coelho Silva em 2026-12-18. Não publicado
> ainda.

Conversão homebrew do **Neuras** (homebrew de Inufuto para o NEC
PC-6001, versão de 32 KB), recriada do zero em C para o
**CCE MC-1000** (z88dk, alvo `+mc1000`). É uma implementação
**original** das regras publicamente descritas do jogo — uma
mistura de labirinto com jogo da memória/concentração: pegar uma
carta com uma letra e arremessá-la na carta da mesma letra,
enquanto inimigos tentam impedir. Nenhuma ROM foi baixada e
nenhum código, desenho ou som do original foi copiado:
labirintos, sprites, sons e regras de detalhe são originais,
feitos para o hardware do MC-1000.

**Crédito: Preparado por Marcelo Coelho Silva.**

## Memória (PL48)

RAM de `0x0000` a `0xBFFF`, mas `0x8000`–`0x9FFF` é a janela
comutada da VRAM (bit 0 da porta `0x80` = 0 mostra a VRAM). Por
isso código, dados e BSS ficam **abaixo de `0x8000`** (conferido
no `.map` do build: BSS termina em `0x671A` na principal e em
`0x68F8` na reserva BASIC) e a VRAM CG6 segue em `0x8000`.
Tamanhos exatos na seção Arquivos.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), **bit1 CSS=0**, bit0=0 (acesso da CPU
  à VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a cena pede cor para separar de relance piso,
  parede, carta e perigo, e as letras das cartas precisam ser
  legíveis em 8×8. **CSS=0** (verde, amarelo, azul, vermelho)
  foi escolhido deliberadamente: azul é o piso do labirinto,
  vermelho são as paredes, amarelo são as cartas e verde é o
  herói. O CSS=1 (buff, ciano, magenta, laranja) foi descartado:
  o piso ficaria magenta e não haveria o verde do herói nem o
  vermelho das paredes.
- A cena é desenhada uma vez por rodada/transição. Dentro da
  rodada, só as entidades que mudam (herói, inimigos, carta
  voando, estrela) são apagadas e redesenhadas, com
  **save-under** em assembly (os bytes da VRAM sob cada sprite
  são guardados antes de desenhar e restaurados ao apagar) e
  sprites 8×8 com blit em assembly — nada de apagar a tela toda
  a cada quadro. HUD e linha de status só redesenham quando
  mudam.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/10, teto de 255 dezenas).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks), a
  temporização é compensada por dt e entrada, som e desenho são
  diretos no hardware.
- A leitura de controles é direta da **matriz pelo AY-3-8910**,
  reescrevendo o registrador de direção (reg7=`0x5A`: tom A+B,
  ruído no C, IOA saída, IOB entrada) a cada varredura.
- A versão BASIC (`LOAD` + `RUN`) é só reserva, roda o mesmo
  código e **também exige PL48 + ROM B** (passa de 16 KB igual).

## O jogo

- **8 labirintos originais** de 16×21 casas que se repetem em
  ciclo; a cada rodada os pares e os inimigos aumentam:
  **pares de cartas** de 4 (rodada 1) até 8, letras de A a H,
  espalhadas em casas abertas longe do nascimento; **inimigos**
  de 2+dificuldade até 6, mais rápidos a cada três rodadas, e
  o **tempo** da rodada encurta (99 s no normal, mínimo 45 s).
- **Pegue uma carta** encostando nela (a letra aparece sobre o
  herói e na linha de status) e **arremesse com o fogo** na
  direção para onde está virado. Se a carta voando acertar a
  **carta da mesma letra**, as duas somem: **200 pontos ×
  combo** (o combo sobe a cada par seguido, até ×5, e zera ao
  errar ou morrer). Se acertar uma carta de **outra letra**, a
  arremessada pousa na casa anterior — ou volta para a mão, se
  você arremessou colado nela. Bater na **parede** também faz a
  carta pousar, o que permite reposicionar cartas pelo
  labirinto. Com as mãos ocupadas, as cartas do chão são
  sólidas: é preciso alinhar o arremesso.
- Acertar um **inimigo** com a carta o **atordoa** por alguns
  segundos (+50 pontos) — a defesa de emergência. Encostar num
  inimigo acordado, ou o tempo acabar, perde uma das **3
  vidas**; a carta na mão ou voando volta ao chão perto de onde
  foi pega, e o herói renasce no centro com invulnerabilidade
  breve (os inimigos também saem aos poucos do centro).
- **6 comportamentos de inimigo**, um por tipo, com busca de
  caminho BFS pelo labirinto (com cache por alvo): **caçador**
  (vai direto ao herói), **emboscador** (mira 4 casas à frente
  do herói), **patrulheiro** (ronda os cantos), **vagante**
  (anda ao acaso), **guardião** (fica perto das cartas) e
  **veloz** (caçador rápido, com pausas). Cartas no chão
  bloqueiam o caminho deles também.
- Limpar todos os pares fecha a rodada: **500 pontos + 10 por
  segundo restante**. Depois do segundo par da rodada aparece
  uma **estrela bônus** (+300) por tempo limitado. Vida extra a
  cada 10.000 pontos. Recorde guardado enquanto o programa
  estiver ligado; telas de título (com **3 dificuldades**,
  O/P) e de fim de jogo com estatísticas.
- Som AY original: pegar, arremessar, par, erro, atordoar,
  morte, fanfarra da rodada, vida extra e estrela, com linha
  de baixo no canal B durante a partida.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Andar | `O`/`P` esquerda/direita, `Q` cima, `A` baixo (ou `Y`/`1`/`I`/`A`) | direções (ou `Y`/`1`/`I`/`A`) |
| Arremessar a carta | `M` ou espaço | botão de fogo (ou `9`) |
| Título: dificuldade | `O`/`P` (fácil/normal/difícil) | esquerda/direita |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo". A
direção do arremesso é a última direção para onde o herói
andou (ou tentou andar) — mire virando-se antes de arremessar.

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`neuras.wav`** (fita em áudio; o jogo tem
26 KB, então o carregamento leva alguns minutos). **Exige a
configuração com ROM B + PL48 (48 KB)** — na máquina base de
16 KB ele não cabe.

1. Copie `neuras.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 com a PL48/ROM B**
   até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `neuras.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `neuras-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`. Também exige
  PL48 + ROM B.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/neuras.c` — código-fonte completo e original
  (2.615 linhas, com o motor reaproveitado dos portes
  anteriores e blit/save-under/BFS otimizados para este jogo).
- `neuras.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, **26.138 bytes**; BSS termina em
  `0x671A`, abaixo da janela da VRAM em `0x8000`; WAV de
  11.287.108 bytes com `--fast`, ver Limitações).
- `neuras-basic.bin` / `.cas` / `.wav` — reserva `LOAD` + `RUN`
  (**25.891 bytes**; BSS até `0x68F8`; também exige PL48).
- `neuras-v1.zip` — pacote com o WAV principal (`neuras.wav`).
- `neuras.map` / `neuras-basic.map` — símbolos do build (o smoke
  test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo (rodada 1)
  e do título capturadas nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o neuras src/neuras.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o neuras-basic src/neuras.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos e fim do BSS
  conferidos contra os 48 KB da PL48 e a janela da VRAM
  (`0x8000`): código, dados e BSS abaixo de `0x8000` nas duas.
- Smoke test em emulador Z80 genérico (sem BIOS, pilha em
  `0xBFFF`), matriz do AY simulada impondo a direção do reg7
  (começando com a direção errada de propósito):
  **28/28 verificações** — vídeo CG6, reg7 no título e reescrito
  nas varreduras, linhas Y0/Y1/Y4/Y5/Y7, variáveis do modo de
  jogo, vetor IM1 próprio, título, dificuldade O/P, `M`
  começando no modo teclado (rodada 1, 4 pares/8 cartas,
  3 inimigos, 3 vidas), labirinto desenhado, `Q` subindo,
  pegar carta encostando, arremesso na igual fazendo par
  (+200), arremesso na diferente voltando para a mão e zerando
  o combo, carta atordoando inimigo (+50), inimigo encostando
  tirando vida com renascimento no centro, último par limpando
  a rodada com bônus e rodada 2 começando, game over e
  recomeço pelo título, fogo começando no modo joystick com
  direita/baixo funcionando e fogo arremessando e fazendo par.
  `preview.png` e `preview-title.png` saíram daí (a prévia do
  jogo guarda o melhor quadro de uma janela).
- Ritmo medido nesse emulador: cerca de **21–25 quadros por
  segundo** de loop de jogo na rodada 1 (alvo de 30 com
  compensação por dt) depois das otimizações de blit,
  save-under e cache de BFS.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de
  tela no MAME4droid de verdade (nem na PL48 real) — é o teste
  do Marcelo. Se algo parecer errado, uma foto da tela ajuda a
  diagnosticar.

## Limitações declaradas

- Os 8 labirintos são **recriações originais inspiradas** nas
  descrições públicas do Neuras (labirinto + cartas com letras
  + inimigos), não cópias dos desenhos do PC-6001; combo,
  estrela bônus, atordoamento, os 6 comportamentos nomeados e
  as 3 dificuldades são regras de detalhe originais desta
  conversão.
- As letras das cartas ficam **visíveis** o tempo todo (o
  desafio é o caminho e o alinhamento do arremesso, não
  memorizar posições viradas).
- Com as mãos ocupadas as cartas do chão são sólidas para o
  herói; em corredores estreitos pode ser preciso pousar a
  carta (arremessando numa parede) para passar — não há
  situação sem saída conhecida, pois a carta sempre pode ser
  arremessada e reposicionada.
- O BFS dos inimigos tem um componente de imperfeição
  (de vez em quando escolhem um caminho qualquer) e o guardião
  vagueia quando já está junto da carta que guarda.
- Sem dois jogadores e sem pausa; o recorde não persiste ao
  desligar.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade dos
  inimigos e do tempo por rodada depois do primeiro teste
  real, e cartas viradas (memória) como dificuldade extra se o
  Marcelo quiser.
