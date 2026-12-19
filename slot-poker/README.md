# SLOT POKER MC-1000

Conversão homebrew inspirada no video poker **Slot Poker**
(ASCII, 1982, PC-6001 Mode 1), recriada do zero em C para o
**CCE MC-1000** (z88dk, alvo `+mc1000`). Implementação
**original** a partir das regras públicas do gênero: nenhuma
ROM foi baixada e nenhum código, gráfico ou som original foi
copiado — cartas, naipes, mesa, tabela e sons são originais.
Sequência 08 do conjunto **Jogos PC 6001 - MC 1000**, pedido
de Marcelo em 2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa,
desenho incremental (só mudam a carta virada, o cursor, o
rótulo SEGURA, a linha premiada, a coluna de prêmios e os
números do HUD), página de variáveis do modo de jogo
reinicializada com placar espelhado e serviços de IRQ da ROM
**não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU
  à VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): o video poker se lê pela cor — naipe vermelho ou
  preto, carta segurada, linha premiada. **CSS=0** (verde,
  amarelo, azul, vermelho) foi escolhido deliberadamente:
  verde é o feltro da mesa, amarelo é a face das cartas e as
  moedas, azul é o verso das cartas, o HUD e os naipes pretos
  (espadas/paus, sem preto no CG6), vermelho são os naipes
  vermelhos (copas/ouros), o rótulo SEGURA e os destaques.
  O CSS=1 (buff, ciano, magenta, laranja) foi descartado:
  tiraria o verde do feltro e o vermelho dos naipes, as duas
  cores que o jogador lê de relance.
- Título e mesa pintam progressivamente em cerca de 2
  segundos; durante a partida o desenho é incremental, sem
  apagar a tela.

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
  placar** em `MC_SCOREA`/`MC_SCOREB` (créditos e recorde,
  com teto de 255 por serem bytes).
- Os serviços da **IRQ da ROM** (música, shape, teclado)
  **não são encadeados**; o vetor IM1 aponta para a IRQ
  própria do jogo, que só conta ticks a 368 Hz.
- A variante BASIC (`slot-poker-basic.wav`, sem
  `-subtype=gaming`) é o caminho reserva `LOAD` + `RUN` com
  o mesmo código.

## Como jogar

Video poker clássico (par de valetes ou melhor paga):

1. Você começa com **100 créditos**. **Aposte de 1 a 5** por
   mão; a coluna da direita da tabela mostra o prêmio de
   cada mão para a aposta atual.
2. Recebe **5 cartas**. Mova o cursor e **segure** as que
   quiser (rótulo vermelho SEGURA); as demais são **trocadas
   uma única vez** por cartas novas do mesmo baralho
   embaralhado (sem reposição dentro da mão).
3. A mão final paga pela tabela: par de J ou mais ×1, dois
   pares ×2, trinca ×3, straight ×4, flush ×6, full house
   ×9, quadra ×25, straight flush ×50, **royal flush ×250**
   (sempre multiplicado pela aposta). A linha premiada acende
   em vermelho e os créditos sobem contando, moeda a moeda.
4. Os **créditos acumulam** entre as mãos e o recorde fica no
   HUD. Zerou o saldo, a banca oferece novos 100 créditos.

Controles — quem aperta primeiro na tela de título escolhe o
modo, sem misturar os dois no meio da partida (o joystick 1
divide linhas da matriz com as teclas I/Q/Y/1/9):

- **Teclado** (começa com M ou espaço): **O/P** mudam a
  aposta e movem o cursor; **espaço** dá as cartas, troca e
  confirma a nova mão; **M** segura/solta a carta do cursor.
- **Joystick** (começa com fogo): **esquerda/direita** mudam
  a aposta e movem o cursor; **cima/baixo** segura/solta;
  **fogo** dá as cartas, troca e confirma.

## Arquivos

| Arquivo | O que é |
|---|---|
| `slot-poker.wav` / `.cas` | Fita principal, modo de jogo (**TLOAD**) |
| `slot-poker-basic.wav` / `.cas` | Fita reserva BASIC (**LOAD** + **RUN**) |
| `slot-poker.bin` | Binário gaming (11.040 bytes, origem 0x0100) |
| `slot-poker-basic.bin` | Binário BASIC (10.793 bytes) |
| `src/slot-poker.c` | Fonte completo, original |
| `build.sh` | Recompila as duas fitas (z88dk local do Freeway) |
| `tests/smoke_z80.py` | Smoke test em emulador Z80 genérico |
| `preview.png` | Mão em jogo (segurar/trocar) |
| `preview-bet.png` | Tela de aposta com a tabela |
| `preview-title.png` | Tela de título |
| `slot-poker-v1.zip` | Pacote completo desta versão |

## Como carregar (MAME4droid)

1. Copie `slot-poker.wav` para a pasta `roms`, ao lado do
   `mc1000.zip`, mantendo o nome exato (sem sufixo `(1)`).
2. Inicie o MC-1000 vazio até o prompt do BASIC (`OK`).
3. No menu da máquina aberta (START+COIN), Gerenciador de
   Arquivos → Cassette: monte o `slot-poker.wav` e rebobine.
   O arquivo na pasta **não** monta a fita sozinho.
4. Digite `TLOAD` e aperte Enter. A tela fica parada
   ouvindo — é o esperado.
5. Controle da Fita → Play, e aguarde o carregamento.

Reserva: monte `slot-poker-basic.wav`, rebobine, digite
`LOAD`, Play, e ao voltar o prompt digite `RUN`. Rebobine
antes de qualquer nova tentativa.

## Teste

`python3 tests/smoke_z80.py slot-poker` — emulador Z80
genérico (sem BIOS), AY simulado com direção imposta pelo
registrador 7 começando errada de propósito, IRQ de 368 Hz,
conferindo a VRAM CG6: **30/30 verificações** — vídeo
`0x98`, página do modo de jogo, título, aposta com teto de
5, 5 cartas distintas com desconto da aposta, cursor,
segurar/soltar, royal flush forçado pagando 250× com
acúmulo e espelho do placar, modo joystick completo
(apostar, dar, segurar, trocar mantendo a segurada, prêmio
conferido contra a tabela), mão sem prêmio pagando 0,
quebra e recomeço com 100 créditos.

O que o smoke **não** prova: carregamento da fita, cores
exatas, ritmo e leitura do teclado/joystick no aparelho —
isso só o teste do Marcelo no MAME4droid confirma. Se algo
parecer errado, uma foto da tela resolve.

## Limites desta versão

- Aposta máxima de 5 sem bônus especial de royal com aposta
  máxima (paga 250× em qualquer aposta; com 5, são 1.250).
- Sem dobra (double-up) nem cartas curingas (wild): é o
  video poker clássico de baralho limpo, 52 cartas.
- Créditos e recorde vivem só na sessão; o espelho
  `MC_SCOREA/B` satura em 255 (bytes do modo de jogo).
- Naipes pretos são azuis (não há preto no CG6/CSS=0).
- As fitas usam `-Cz--fast` (carga rápida de emulador); para
  hardware real, recompilar sem esse flag pelo `build.sh`.
