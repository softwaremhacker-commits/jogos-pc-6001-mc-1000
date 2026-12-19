# MAZES & MONSTERS MC-1000

Conversão homebrew inspirada apenas na ideia geral de labirinto
com monstros do cartucho norte-americano provável do PC-6001
(Mazes & Monsters, NEC EUA, a confirmar; gênero labirinto no
catálogo do conjunto). Recriada do zero em C para o **CCE
MC-1000** (z88dk, alvo `+mc1000`). Implementação **original**:
nenhuma ROM, código, arte, mapa ou som do original foi copiado
ou baixado — os labirintos são gerados por algoritmo próprio a
cada fase, e desenhos, regras e sons são originais. Sequência 14
do conjunto **Jogos PC 6001 - MC 1000**, pedido de Marcelo Coelho
Silva em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!, Head-On): modo de jogo do MC-1000, IRQ
própria de 368 Hz só contando ticks, leitura direta da matriz
pelo AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental com save-under sem apagar a tela toda, temporização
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
  2 cores): o labirinto pede cor para separar de relance chão,
  muros, herói/tesouros e monstros — em 2 cores, monstro,
  tesouro e herói se confundiriam nos corredores. **CSS=0**
  (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: azul é o chão de pedra, verde são os muros
  de musgo, amarelo são o herói, as gemas, a chave e as
  espadas, vermelho são os monstros e a porta de saída. O
  CSS=1 (buff, ciano, magenta, laranja) foi descartado: tiraria
  o azul do chão e o verde dos muros, as duas cores do cenário.
  Células de 8×8 dão uma grade de 15×21 legível nas 128 colunas,
  sem precisar da resolução horizontal do RG6.
- O labirinto é desenhado uma vez por fase (padrões escritos
  direto nos bytes da VRAM, 2 bytes por tile). A cada quadro só
  o herói e os monstros são apagados e redesenhados, com
  **save-under** (os bytes da VRAM sob cada um são guardados
  antes de desenhar e restaurados ao apagar, em ordem inversa)
  — nada de apagar a tela toda a cada quadro.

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
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não**
  são encadeados: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- Você é o **herói** no canto inferior esquerdo de um
  **labirinto gerado a cada fase** (grade 15×21, escavação
  iterativa própria com atalhos). Pegue a **chave** amarela
  (200 pontos, sorteada longe da largada) e fuja pela **porta**
  vermelha do canto superior direito, que fica verde com a
  chave na mão. Sair vale 100 × fase + 5 por segundo restante.
- **Gemas** amarelas valem 50 cada e ficam pelo caminho —
  coletar é opcional, mas o relógio e os monstros cobram o
  desvio.
- **Monstros** vermelhos caçam o herói pelos corredores
  (decisão a cada cruzamento, com um toque de acaso): encostar
  custa **uma vida**. As **espadas** dos cantos (100 pontos)
  dão **poder por ~9 segundos**: os monstros ficam azuis, fogem
  e podem ser caçados por 200 pontos cada (renascem depois de
  alguns segundos no topo do labirinto).
- **Relógio por fase** (95 s na primeira, caindo até 60 s):
  zerar custa uma vida e devolve 45 s. **3 vidas**, vida extra
  a cada 5000 pontos (até 5). São **5 fases** — vencer a quinta
  é vitória — com mais monstros (2, 3, 4, 4, 4), monstros mais
  rápidos, mais gemas e mais atalhos a cada fase. Recorde
  guardado enquanto o programa estiver ligado; telas de título,
  fim de jogo e vitória.
- Som AY original: gema, chave/espada, caçada, morte, fase nova
  e vida extra.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Subir | `Q` (ou `I`) | cima (ou `I`) |
| Descer | `A` | baixo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

O herói anda continuamente na direção escolhida e vira no
próximo cruzamento em que a nova direção estiver livre (estilo
clássico de labirinto). Não misture os modos no meio da
partida: no modo teclado, `Q` sobe; no modo joystick, o mesmo
ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping" =
On**: sem ela o joystick 1 não entra na matriz e nenhum código
do jogo consegue ligá-la de dentro. O teclado virtual funciona
independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`mazes-and-monsters.wav`** (fita em áudio;
o jogo tem quase 15 KB, então o carregamento leva alguns
minutos).

1. Copie `mazes-and-monsters.wav` para a pasta
   **`MAME4droid/roms`** do celular (nome exato, sem sufixo
   `(1)`), ao lado do `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando)
   → **File Manager → Cassette** → selecione
   `mazes-and-monsters.wav`. (Só estar na pasta não monta a
   fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `mazes-and-monsters-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e,
  no prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/mazes-and-monsters.c` — código-fonte completo e original
  (~1.520 linhas, com o motor reaproveitado dos portes
  anteriores).
- `mazes-and-monsters.bin` / `mazes-and-monsters.cas` /
  `mazes-and-monsters.wav` — principal (modo de jogo/TLOAD,
  origem `0x0100`, 15.234 bytes; BSS termina em `0x3C82`, folga
  de 893 bytes até `0x3FFF` nos 16 KB da máquina base).
- `mazes-and-monsters-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (14.987 bytes; BSS até `0x3E60`, folga de 415
  bytes).
- `mazes-and-monsters.map` / `mazes-and-monsters-basic.map` —
  símbolos do build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `mazes-and-monsters-v1.zip` — pacote com fitas, fontes, README
  e prévias.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o mazes-and-monsters src/mazes-and-monsters.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o mazes-and-monsters-basic src/mazes-and-monsters.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **29/29 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título com labirinto/muros/monstros, `M` começando no modo
  teclado com 3 vidas/fase 1/gemas/2 monstros/sem chave,
  `P`/`O`/`Q`/`A` movendo nas quatro direções (Q subindo sem
  cancelar), coleta de gema pontuando, chave, espada ligando o
  poder e caçada ao monstro pontuando, monstro encostando
  custando vida, fim de jogo na última vida com volta ao
  título, porta com a chave avançando para a fase 2 (3
  monstros, gemas novas, bônus) e fogo começando no modo
  joystick com as quatro direções funcionando.
  `preview.png` e `preview-title.png` saíram daí (a prévia do
  jogo guarda o melhor quadro de uma janela) e foram conferidas
  visualmente.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de
  tela no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- O original de PC-6001 é um cartucho norte-americano provável,
  ainda a confirmar no catálogo; esta é uma **recriação da
  ideia** (labirinto, chave, tesouros e monstros) com regras e
  labirintos próprios, não um porte tela a tela — não há
  salas, itens ou monstros específicos do original.
- Um herói só, sem modo de 2 jogadores; os monstros usam caça
  gananciosa por cruzamento (com acaso), sem busca de caminho
  completa — eles podem ficar presos em voltas em labirintos
  com muitos atalhos, o que também é uma defesa do jogador.
- Gemas são opcionais: a fase termina pela porta com a chave,
  mesmo com gemas restantes. Não há chefões nem itens além de
  chave, gemas e espadas.
- O ritmo de quadros é o do motor dos portes anteriores, com
  movimento compensado por dt; a transição de fase redesenha o
  labirinto inteiro e leva cerca de um segundo.
- Sem música de fundo; os efeitos são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade dos
  monstros e do relógio depois do primeiro teste real, e
  monstros com personalidades distintas.
