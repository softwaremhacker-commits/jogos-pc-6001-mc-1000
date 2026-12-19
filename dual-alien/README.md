# DUAL ALIEN MC-1000

Conversão homebrew do clássico de labirinto **Dual Alien**
(AX-2, ASCII, 1982; NEC PC-6001 Mode 1), recriada do zero em C
para o **CCE MC-1000** (z88dk, alvo `+mc1000`). É uma
implementação **original** da mecânica publicamente descrita do
jogo — mistura de Pac-Man e puzzle em que a nave de **duas
faces** troca de cor para caçar ou fugir dos alienígenas.
Nenhuma ROM foi baixada e nenhum código, desenho ou som do
original foi copiado: labirintos, sprites e sons são originais,
feitos para o hardware do MC-1000. Sequência 07 do conjunto
**Jogos PC 6001 - MC 1000**, pedido de Marcelo Coelho Silva em
2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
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
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): o jogo inteiro gira em torno de ler cor de relance.
  **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: **verde × vermelho** são as duas faces da
  nave e os dois tipos de alienígena — o par que decide quem é
  caçador e quem é presa —, azul é o fundo espacial e os
  corredores, amarelo é a energia, o cristal e a faixa de
  tijolo das paredes verdes. O CSS=1 (buff, ciano, magenta,
  laranja) foi descartado: não tem verde nem vermelho, e
  magenta × laranja são próximos demais para distinguir
  caçador de presa no meio do labirinto.
- O labirinto (16×20 células de 8×8) é desenhado uma vez por
  nível. Dentro do nível, só as entidades que mudam (nave,
  alienígenas, cristal) são apagadas e redesenhadas, com
  **save-under** (os bytes da VRAM sob cada sprite são guardados
  antes de desenhar e restaurados ao apagar, em ordem inversa)
  — nada de apagar a tela toda a cada quadro. Os sprites 8×8
  são desenhados com o blit em assembly dos portes anteriores.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/10, teto de 255).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **A nave tem duas faces, verde e vermelha** (metade esquerda
  do sprite é a face ativa, a direita é a outra cor). O botão
  de fogo **troca a face**, com uma pequena espera entre trocas
  para não virar metralhadora de cor. A faixa inferior mostra a
  face ativa e a energia restante; o HUD mostra pontos, vidas,
  nível e recorde.
- **Alienígena da mesma cor da face ativa foge da nave** (olhos
  apertados, mais lento) e pode ser **caçado: +200** pontos
  (+50 por nível), renascendo na toca central depois de alguns
  segundos. **Alienígena da outra cor caça a nave** (olhos
  arregalados) e **mata no contato**. São 2 verdes e 2
  vermelhos, cada um com uma personalidade de perseguição
  (direto, mirando à frente da nave, mirando atrás), e a troca
  de face inverte na hora quem persegue quem — é o coração do
  puzzle: trocar na hora certa transforma presa em caçador.
- **Coma toda a energia do labirinto** (pontos amarelos, **+10**
  cada; 157 no nível 1) para passar de nível (**+1000**). A
  cada 40 energias aparece um **cristal** no centro por 10
  segundos (**+500**). São **3 labirintos originais** de 16×20
  células em rotação, todos com corredores conectados; a cada
  nível os alienígenas ficam mais rápidos.
- **3 vidas**, vida extra aos **10000** pontos, renascimento na
  base com invulnerabilidade piscando (a energia já comida
  fica), recorde guardado enquanto o programa estiver ligado,
  telas de título (a nave troca a face na vitrine) e de fim de
  jogo.
- Som AY original: troca de face (sobe para verde, desce para
  vermelha), energia, caça, cristal, morte, nível e vida extra.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover no labirinto | `O`/`P` lados, `Q` sobe, `A` desce (ou `Y`/`1`/`I`) | direções (ou `Y`/`1`/`I`) |
| Trocar a face | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

A nave anda sem parar na direção escolhida, como no Pac-Man:
aperte a direção um pouco antes da esquina que ela vira ao
alinhar. Não misture os modos no meio da partida: no modo
teclado, `Q` sobe; no modo joystick, o mesmo ponto elétrico é o
"baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`dual-alien.wav`** (fita em áudio; o jogo
tem cerca de 13 KB, então o carregamento leva alguns minutos).

1. Copie `dual-alien.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `dual-alien.wav`. (Só
   estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `dual-alien-basic.wav`, monte
  do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/dual-alien.c` — código-fonte completo e original (~1690
  linhas, com o motor reaproveitado dos portes anteriores).
- `dual-alien.bin` / `dual-alien.cas` / `dual-alien.wav` —
  principal (modo de jogo/TLOAD, origem `0x0100`, 13.510 bytes;
  BSS termina em `0x35C6`, folga de 2.617 bytes até `0x3FFF`
  nos 16 KB da máquina base).
- `dual-alien-basic.bin` / `.cas` / `.wav` — reserva `LOAD` +
  `RUN` (13.263 bytes).
- `dual-alien.map` / `dual-alien-basic.map` — símbolos do build
  (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `dual-alien-v1.zip` — pacote da versão 1 (fitas, fontes,
  testes, prévias e este README).

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o dual-alien src/dual-alien.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o dual-alien-basic src/dual-alien.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **23/23 verificações**, estável em
  execuções repetidas — vídeo CG6, reg7 no título e reescrito
  nas varreduras, linhas Y0/Y1/Y4/Y5/Y7, variáveis do modo de
  jogo, vetor IM1 próprio, título, `M` começando no modo
  teclado com 3 vidas/nível 1/face verde, labirinto com 157
  energias, 2 alienígenas de cada cor ativos, `O` andando, `Q`
  subindo sem cancelar, `M` trocando a face, alienígena da
  mesma cor caçado (+200), alienígena da outra cor matando e
  renascendo na base, última energia avançando para o nível 2,
  fogo começando no modo joystick com esquerda/troca de
  face/baixo funcionando. `preview.png` e `preview-title.png`
  saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **3 labirintos** originais em rotação (o original tem os
  dele); a partir do nível 4 só a velocidade dos alienígenas
  aumenta, sem labirinto novo.
- A regra mesma-cor-caça/outra-cor-foge é a leitura da mecânica
  descrita publicamente; detalhes finos do original (pontuação
  exata, comportamento em cada nível, bônus) podem diferir —
  aqui energia vale 10, caça 200+50/nível, cristal 500 e nível
  limpo 1000, por decisão desta conversão.
- Sem túnel lateral de fuga estilo Pac-Man: as bordas do
  labirinto são parede, e a saída é trocar a face na hora
  certa.
- O desenho do labirinto na troca de nível/morte leva cerca de
  1–2 segundos (texto e paredes desenhados por software); é uma
  pausa de transição, não travamento.
- Sem música de abertura; os efeitos são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: mais labirintos, ajuste fino de
  velocidade depois do primeiro teste real e, se o Marcelo
  quiser, um modo de 2 jogadores alternando vidas.
