# MAZY MC-1000

Conversão homebrew inspirada apenas na descrição pública do
homebrew de PC-6001 (Mazy, de Inufuto, marcado PC-6001(16K),
Page 2, versão de 23/02/2020): labirinto em que se acha a
saída, pega-se a faca e atira-se nos monstros. Recriada do
zero em C para o **CCE MC-1000** (z88dk, alvo `+mc1000`).
Implementação **original**: nenhuma ROM, código, arte, mapa
ou som do original foi copiado nem baixado; labirintos
(gerados por regra, com semente), desenhos, regras e sons são
originais. Sequência 14 do conjunto **Jogos PC 6001 - MC
1000**, pedido de Marcelo Coelho Silva em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!, God Hurricane): modo de jogo do MC-1000,
IRQ própria de 368 Hz só contando ticks, leitura direta da
matriz pelo AY-3-8910 (reescrevendo o registrador de direção
a cada varredura), modo de entrada escolhido por quem começa,
desenho incremental com save-under, temporização compensada
por dt, página de variáveis do modo de jogo reinicializada
com placar espelhado e serviços de IRQ da ROM **não**
encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): o labirinto de 15×21 casas de 8×8 já é legível em
  128 px e a cor separa de relance parede (azul), chão
  (verde), herói e faca (amarelos) e monstros e porta
  (vermelhos); em RG6 tudo viraria o mesmo tom e a faca
  sumiria no meio das paredes. **CSS=0** (verde, amarelo,
  azul, vermelho) foi escolhido deliberadamente pelo verde do
  chão e o azul das paredes; o CSS=1 (buff, ciano, magenta,
  laranja) tiraria os dois.
- O labirinto é desenhado uma vez por fase (grade por escrita
  direta na VRAM); a casa da faca e a porta são redesenhadas
  quando mudam. As entidades (herói, monstros, facas voando e
  explosão) são apagadas com **save-under** — os bytes da
  VRAM sob cada uma são guardados antes de desenhar e
  restaurados ao apagar, em ordem inversa — nada de apagar a
  tela toda a cada quadro.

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

- Você está num **labirinto de 15×21 casas**, gerado por
  regra a cada fase (semente tirada do tempo de espera no
  título, então o desenho muda de partida para partida).
  Começa no canto superior esquerdo; a **porta de saída** fica
  no canto inferior direito, **trancada** enquanto houver
  monstro vivo (HUD mostra `SAIDA --`; aberta, `SAIDA OK` e o
  miolo da porta fica amarelo).
- Pegue a **faca** no chão: **+3 facas de arremesso** (máximo
  5 na mão, 10 pontos) e outra faca surge em outro canto para
  **recarregar**. Aperte **fogo para arremessar** na direção
  em que o herói estiver virado (até 2 facas voando por vez);
  faca que bate na parede se perde.
- **Monstros** perseguem você pelo labirinto (escolhem nos
  cruzamentos o caminho que aproxima, com um pouco de
  aleatoriedade). Matar um vale **100 pontos**; matar o
  último **abre a saída**. Chegar na porta aberta passa de
  fase: bônus de **250 × fase** e **+1 vida** (máximo 5).
- São **5 fases**: 3 a 6 monstros, cada vez mais rápidos (na
  quinta, tão rápidos quanto o herói). Tocar num monstro
  custa **1 vida** (começa com 3) e devolve você ao início da
  fase, invulnerável e piscando por instantes. Vencer a
  quinta fase é vitória. Recorde guardado enquanto o programa
  estiver ligado; telas de título, fim de jogo e vitória.
- Som AY original: pegar faca, arremessar, monstro morre,
  dano, saída abre, fase nova, faca na parede e fanfarra da
  vitória.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Mover para cima | `Q` (ou `I`) | cima (ou `I`) |
| Mover para baixo | `A` | baixo |
| Arremessar a faca | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`mazy.wav`** (fita em áudio; o jogo tem
quase 16 KB, então o carregamento leva alguns minutos).

1. Copie `mazy.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `mazy.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `mazy-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/mazy.c` — código-fonte completo e original (~1.830
  linhas, com o motor reaproveitado dos portes anteriores).
- `mazy.bin` / `mazy.cas` / `mazy.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`, 15.927 bytes; BSS termina em
  `0x3F37`, folga de 201 bytes até `0x3FFF` nos 16 KB da
  máquina base).
- `mazy-basic.bin` / `.cas` / `.wav` — reserva `LOAD` + `RUN`
  (15.680 bytes, mesmo código).
- `mazy.map` / `mazy-basic.map` — símbolos do build (o smoke
  test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `mazy-v1.zip` — pacote com fitas, fontes, README e prévias.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o mazy src/mazy.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o mazy-basic src/mazy.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **29/29 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  IRQ contando ticks, título, `M` começando no modo teclado com
  3 vidas/fase 1/3 monstros/saída trancada, `P`/`O`/`Q`/`A`
  movendo o herói nos corredores do labirinto gerado (Q subindo
  sem cancelar), pegar a faca (+3 e pontos, placar espelhado em
  `MC_SCOREA`), fogo arremessando, faca matando o último
  monstro e abrindo a saída, sair pela porta passando para a
  fase 2 com 4 monstros, fogo começando no modo joystick com
  direita/esquerda/baixo/cima funcionando e monstro encostando
  com 1 vida encerrando a partida. `preview.png` e
  `preview-title.png` saíram daí (as prévias guardam o melhor
  quadro de uma janela) e foram conferidas visualmente.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **Labirintos gerados por regra** (salas escavadas com alguns
  atalhos), 5 fases com mais monstros e mais rápidos; não há
  os cenários nem a estrutura de fases do homebrew de PC-6001
  — é uma recriação da ideia a partir da descrição pública,
  não um porte tela a tela.
- A saída só abre **depois de matar todos os monstros** (a
  faca recarrega em outro canto, então nunca falta munição);
  não dá para fugir sem lutar nem arremessar na diagonal.
- Um só tipo de monstro, com perseguição simples nos
  cruzamentos; sem itens além da faca, sem música de fundo —
  os efeitos são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: tipos novos de monstro/item e
  ajuste fino de velocidade/dificuldade depois do primeiro
  teste real.
