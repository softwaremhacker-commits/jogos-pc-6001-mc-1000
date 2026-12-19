# ROBOT BOMBER MC-1000

Conversão homebrew da arena do **RB-1710 / Robot Bomber**
(ONION software, PC-6001 RAM16K Page1, 1982, inspirado em
Robotron: 2084) para o **CCE MC-1000** (z88dk, alvo `+mc1000`).
Implementação **original**, escrita do zero em C recriando a
mecânica a partir de descrições públicas — nenhuma ROM foi
baixada e nenhum código, desenho ou som do original foi
copiado; sprites, sons e pontuações são originais.
Sequência 05 do conjunto **Jogos PC 6001 - MC 1000**, pedido
de Marcelo Coelho Silva em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!, Berzerk): modo de jogo do MC-1000, IRQ
própria de 368 Hz só contando ticks, leitura direta da matriz
pelo AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa,
desenho incremental com save-under sem apagar a tela,
temporização compensada por dt, página de variáveis do modo
de jogo reinicializada com placar espelhado e serviços de IRQ
da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU
  à VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): numa arena cheia a cor é a leitura do jogo de
  relance — o que salvar, do que fugir e onde não encostar.
  **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: verde é o jogador, amarelo são os humanos
  a resgatar e os eletrodos, vermelho são os robôs e os tiros
  inimigos, azul é o fundo da arena. O CSS=1 (buff, ciano,
  magenta, laranja) foi descartado: o fundo viraria magenta e
  humanos e robôs perderiam o contraste "salvar × fugir".
- A arena é desenhada uma vez por onda; dentro da onda, só as
  entidades são apagadas e redesenhadas, com **save-under**
  (os bytes da VRAM sob cada sprite são guardados antes de
  desenhar e restaurados ao apagar) — nada de apagar a tela
  toda a cada quadro.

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
  tecla pendente, placares zerados — e **espelha o placar**
  em `MC_SCOREA`/`MC_SCOREB` (pontos/10, saturado em 255).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio
  do quadro. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **Arena de tela única**: o jogador nasce no centro, os
  robôs nas bordas e **4 humanos** vagam pela arena.
  Encostar num humano **resgata**: 1000, 2000, 3000... em
  cadeia dentro da onda (teto 5000); a cadeia zera a cada
  onda e a cada morte.
- **Robôs perseguem** o jogador sem parar, em três tipos:
  perseguidor (100 pontos), **atirador** a partir da onda 2
  (150, dispara na direção do jogador) e **pesado** a partir
  da onda 3 (300, aguenta 3 tiros, mais lento). Robô que
  encosta num humano mata o humano; tiro inimigo também pode
  matar outro robô (sem pontos).
- **Eletrodos** amarelos espalhados (5 por onda, 4 padrões):
  encostar mata o jogador — e também mata robô que passar
  por cima, sem pontos. Tiros param nos eletrodos e na borda.
- **Ondas seguintes**: limpar todos os robôs paga bônus de
  500 + 100 por humano vivo e avança — mais robôs (6 na
  onda 1 até 10), mais rápidos e com mais atiradores/pesados.
  Morrer reinicia a mesma onda; 3 vidas, vida extra a cada
  10000 pontos. Ao nascer, breve invulnerabilidade piscando.
- O HUD mostra pontos, onda, robôs restantes, vidas e
  humanos vivos.

## Controles (um controle só)

Adaptação do twin-stick a um joystick: **a direção move em
8 direções e também mira**. Segurando o fogo, o jogador
**atira na direção apontada** (ou na última direção, se
soltar a direção) **e continua andando**, mais devagar —
mover e atirar ao mesmo tempo, sem segundo joystick. O
preço da adaptação: não dá para andar para um lado atirando
para o outro.

Quem começa escolhe o modo de entrada (não misture no meio
do jogo):

- **Joystick**: comece pelo **fogo**. Direções e fogo do
  joystick 1. No MAME4droid, a opção de mapeamento
  JOYSTICK A precisa estar ligada nas configurações da
  máquina, senão o joystick não entra na matriz.
- **Teclado**: comece por **M** (ou espaço). **Q** sobe,
  **A** desce, **O/P** lados, **M/espaço** atira (com a
  direção para mirar).

Isso é necessário porque o joystick 1 divide linhas da
matriz com as teclas I/Q/Y/1/9: no modo teclado, Q é
"subir"; no modo joystick, o mesmo bit é "descer".

## Como carregar (MAME4droid)

1. Copie `robot-bomber.wav` para a pasta `roms`, ao lado do
   `mc1000.zip`, mantendo o nome exato (sem sufixo `(1)`).
2. Inicie a máquina vazia até o prompt do BASIC (`OK`).
3. Abra o menu (START + COIN), Gerenciador de Arquivos →
   Cassette, monte o `robot-bomber.wav` e rebobine. Só estar
   na pasta não monta a fita.
4. Digite `TLOAD`, depois Controle da Fita → Play, e espere.
   A tela fica parada depois do `TLOAD` enquanto a máquina
   escuta — isso é o esperado antes do Play.
5. Na tela de título, comece pelo fogo (joystick) ou por M
   (teclado).

Reserva, se o `TLOAD` não entrar: monte
`robot-bomber-basic.wav`, rebobine, digite `LOAD`, Play,
espere carregar e digite `RUN`. Antes de qualquer nova
tentativa, rebobine a fita.

As fitas foram geradas com `-Cz--fast` (timing rápido, bom
para emulador); para hardware real, recompilar sem esse
flag pelo `build.sh`.

## Arquivos

- `robot-bomber.wav` / `.cas` / `.bin` — versão principal,
  modo de jogo (`TLOAD`).
- `robot-bomber-basic.wav` / `.cas` / `.bin` — reserva
  BASIC (`LOAD` + `RUN`).
- `src/robot-bomber.c` — fonte único do jogo.
- `build.sh` — recompila as duas versões com o z88dk local
  do projeto do Freeway (`../freeway-mc1000/tools/z88dk`),
  se existir, senão o `zcc` do PATH.
- `tests/smoke_z80.py` — smoke test do binário num emulador
  Z80 genérico; gera `preview.png` e `preview-title.png`.
- `preview.png` / `preview-title.png` — telas do smoke test.
- `robot-bomber-v1.zip` — pacote completo da v1.

## Teste

`python3 tests/smoke_z80.py robot-bomber` (depois do
`./build.sh`): carrega o binário em `0x0100`, entra em
`0x0200`, simula AY e porta `0x80`, dispara a IRQ de 368 Hz
e confere título, início por teclado e por joystick,
movimento nas 4 direções e diagonal, fogo+direção atirando
e andando, tiro matando robô, resgate de humano, morte por
robô e por eletrodo, bônus e avanço de onda, atirador
disparando e dificuldade da onda 5.

O smoke test **não prova** carregamento por fita, cores
exatas, ritmo nem leitura de teclado/joystick no aparelho —
isso só o teste no MAME4droid confirma. Se algo parecer
errado, uma foto da tela resolve.

## Limites conhecidos

- Um controle só: mira e movimento dividem a direção (ver
  Controles). Sem segundo joystick, sem 2 jogadores.
- Arena de 128×192 com sprites 8×12: no máximo 10 robôs e
  4 humanos por onda; a dificuldade depois disso sobe só
  pela velocidade e pela mistura de tipos.
- Humanos vagam ao acaso (não fogem dos robôs) e o tiro do
  jogador atravessa humanos sem feri-los — escolha de
  jogabilidade desta conversão.
- Sons são efeitos simples de AY (tiro, explosão, resgate,
  morte), sem música de fundo.
