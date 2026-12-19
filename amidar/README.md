# AMIDAR MC-1000

Conversão homebrew do clássico de pintar a grade **Amidar**
(Konami; versão NEC PC-6001), recriada do zero em C para o
**CCE MC-1000** (z88dk, alvo `+mc1000`). É uma implementação
**original** das regras publicamente descritas do jogo — o
gorila (nas fases pares, o pintor de chapéu) percorre as linhas
de uma grade de retângulos e pinta cada retângulo ao fechar o
seu contorno, fugindo de perseguidores em rotas previsíveis e
de um caçador, com um pulo limitado que inverte os
perseguidores. Nenhuma ROM foi baixada e nenhum código,
desenho ou som do original foi copiado: grade, sprites e sons
são originais, feitos para o hardware do MC-1000.
Sequência 02 do conjunto **Jogos PC 6001 - MC 1000**, pedido de
Marcelo Coelho Silva em 2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental com save-under em duas fases sem apagar a tela,
temporização compensada por dt, página de variáveis do modo de
jogo reinicializada com placar espelhado e serviços de IRQ da
ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): o jogo inteiro é ler de relance o que já foi
  pintado e o que falta, e isso pede cor. **CSS=0** (verde,
  amarelo, azul, vermelho) foi escolhido deliberadamente:
  verde é a selva por pintar (nas fases do pintor, a tinta),
  amarelo é o retângulo pintado (no pintor, a tela por
  pintar), azul é a moldura e a linha já percorrida, vermelho
  é a linha que falta e o perigo. O CSS=1 (buff, ciano,
  magenta, laranja) foi descartado: tiraria o verde da selva e
  deixaria a grade magenta, sem o contraste pintado/por pintar
  que é a leitura principal do jogo.
- A cena é desenhada uma vez por fase (e ao renascer). Dentro
  da fase, só o segmento que muda de estado é repintado e só
  as entidades são apagadas e redesenhadas: o fundo sob todos
  os sprites é guardado antes de desenhar qualquer um
  (save-under em duas fases, em assembly), de modo que
  restaurar devolve a cena exata mesmo quando os sprites se
  sobrepõem — nada de apagar a tela toda a cada quadro.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/100, com teto de 255).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **Grade de 6×8 cruzamentos, 35 retângulos** (5×7). O gorila
  anda pelas linhas da grade, virando nos cruzamentos; ao
  passar da metade de um segmento, o segmento fica pintado
  (linha azul grossa; a que falta é vermelha fina) e vale
  **10 pontos**. Quando os quatro lados de um retângulo estão
  pintados, ele é **pintado por dentro** e vale **100 pontos**.
  Pintar os 35 avança a fase, com bônus de **500** mais **100
  por pulo não usado**.
- **Fases alternam o tema**: ímpares são do **gorila** na selva
  (por pintar verde, pintado amarelo); pares são do **pintor**
  de chapéu (tela amarela, tinta verde). Cada fase seguinte
  tem um perseguidor a mais (de 4 até 6 no total) e, nas fases
  mais altas, perseguidores mais rápidos.
- **Perseguidores em rotas previsíveis**: as máscaras verdes
  têm preferência fixa de curva em cada cruzamento (umas
  preferem virar à esquerda, outras à direita; depois seguir
  reto, depois a outra curva) — a rota de cada uma é sempre a
  mesma e dá para decorar.
- **Um caçador** de chifres vermelhos escolhe, em cada
  cruzamento, a saída que mais aproxima do jogador (sem
  inverter o sentido, salvo se for a única saída).
- **Pulo**: o botão de fogo faz o gorila/pintor pular —
  **3 pulos por fase**. Durante o pulo ele não pode ser pego,
  **todos os perseguidores invertem o sentido** na hora e o
  caçador passa a **fugir** (escolhe a saída que mais afasta)
  por cerca de 3 segundos.
- **3 vidas**; ser pego perde uma vida e renasce no canto
  inicial com invulnerabilidade temporária piscando, mantendo
  tudo o que já foi pintado na fase. Vida extra a cada
  **8000 pontos** (máximo de 5). Recorde guardado enquanto o
  programa estiver ligado; telas de título e fim de jogo.
- O HUD mostra pontos, fase e tema, vidas, pulos restantes
  (ícones `J`) e quantos retângulos faltam.
- Som AY original: pulo, retângulo pintado, morte, fanfarra de
  fase e vida extra.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Andar pela grade | `O`/`P` lados, `Q` sobe, `A` desce | direções do joystick |
| Pular (inverte perseguidores) | `M` ou espaço | botão de fogo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

A direção desejada pode ser apertada antes do cruzamento: o
gorila vira ao chegar nele. Apertar a direção oposta inverte o
sentido no meio do segmento. Não misture os modos no meio da
partida: no modo teclado, `Q` sobe; no modo joystick, o mesmo
ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`amidar.wav`** (fita em áudio; o jogo tem
cerca de 15 KB, então o carregamento leva alguns minutos).

1. Copie `amidar.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `amidar.wav`. (Só
   estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `amidar-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no prompt
  `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/amidar.c` — código-fonte completo e original (~1700
  linhas, com o motor reaproveitado dos portes anteriores).
- `amidar.bin` / `amidar.cas` / `amidar.wav` — principal
  (modo de jogo/TLOAD, origem `0x0100`, 15.095 bytes; BSS
  termina em `0x3BF7`, folga de 1.032 bytes até `0x3FFF` nos
  16 KB da máquina base).
- `amidar-basic.bin` / `.cas` / `.wav` — reserva `LOAD` + `RUN`
  (14.848 bytes; BSS termina em `0x3DD5`, folga de 554 bytes).
- `amidar.map` / `amidar-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `amidar-v1.zip` — pacote com as fitas, este README e as
  prévias.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -pragma-define:CRT_ENABLE_STDIO=0 -Cz--audio -Cz--fast -o amidar src/amidar.c
zcc +mc1000 -create-app -m -O3 -pragma-define:CRT_ENABLE_STDIO=0 -Cz--audio -Cz--fast -o amidar-basic src/amidar.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **25/25 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado (fase 1, 3 vidas,
  3 pulos, 4 inimigos), andar e pintar segmento pontuando,
  virar no cruzamento, pulo gastando um pulo, invertendo os
  perseguidores e pondo o caçador em fuga, retângulos pintados
  em amarelo, fechar o contorno pintando o retângulo (+100),
  pintar o último retângulo avançando para a fase 2 (pintor,
  5 inimigos), perseguidor alcançando o jogador parado
  (perde vida e renasce), fogo começando no modo joystick com
  direita/cima/baixo e pulo pelo fogo, e o caçador se
  aproximando do jogador parado. `preview.png` (melhor quadro
  de uma janela, com retângulos já pintados via poke) e
  `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- A **grade é a mesma em todas as fases** (5×7 retângulos);
  o que muda é o tema gorila/pintor, o número de
  perseguidores (4 a 6) e a velocidade deles nas fases altas.
  Não há as grades variadas nem os bônus de canto do original.
- As rotas dos patrulheiros são por **preferência fixa de
  curva**, não as rotas desenhadas do original; o caçador é
  guloso por distância de grade no cruzamento, sem planejar o
  caminho inteiro.
- O segmento é pintado ao **passar da metade** dele; voltar
  atrás antes da metade não pinta.
- O pulo é de **3 por fase** e a fuga do caçador dura cerca de
  3 segundos; os patrulheiros só invertem o sentido, sem fugir.
- Desenhar a cena da fase (início de fase e renascimento) leva
  uma fração de segundo; durante o jogo o desenho é
  incremental.
- Sem a música do original; os efeitos são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: grades diferentes por fase e
  ajuste fino de velocidade depois do primeiro teste real.
