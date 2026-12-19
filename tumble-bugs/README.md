# TUMBLE BUGS MC-1000

Conversão homebrew inspirada apenas na ideia geral do clássico
de labirinto **Tumble Bugs** (cartucho norte-americano provável
do PC-6001, NEC EUA / Datasoft, a confirmar; listado no manual
do Crowley Manor): um inseto come sementes num labirinto
deixando um rastro, e besouros caçadores que encontram o
rastro passam a segui-lo comendo-o pelo caminho. Recriada do
zero em C para o **CCE MC-1000** (z88dk, alvo `+mc1000`).
Implementação **original**: nenhuma ROM, código, arte, mapa ou
som do original foi copiado; o labirinto é gerado por
algoritmo próprio a cada fase e desenhos, regras e sons são
originais. Sequência 14 do conjunto **Jogos PC 6001 - MC 1000**,
pedido de Marcelo Coelho Silva em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental (só as casas sob as entidades são redesenhadas),
temporização compensada por dt, página de variáveis do modo
de jogo reinicializada com placar espelhado e serviços de IRQ
da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): o labirinto pede cor para separar caminho, parede,
  semente, rastro, inseto e caçador de relance — em 2 cores o
  rastro e as sementes se confundiriam com as paredes. **CSS=0**
  (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: azul é o chão do labirinto, verde são as
  paredes de mato, amarelo são as sementes e o inseto,
  vermelho são os besouros, o rastro e a fruta. O CSS=1 (buff,
  ciano, magenta, laranja) foi descartado: tiraria o verde das
  paredes e o azul do chão, o contraste que separa caminho de
  parede. Sem dúvida CG6×RG6 neste título.
- O labirinto (15×19 casas de 8×8) é desenhado uma vez por
  fase; a cada quadro só as casas sob o inseto e os besouros
  são redesenhadas (parede/caminho/semente/rastro) e as
  entidades redesenhadas na posição nova — nada de apagar a
  tela toda a cada quadro. A geração do labirinto e o desenho
  da cena levam cerca de 2–3 s de CPU entre fases.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/10, teto de 255).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio
  do quadro. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- Você é o **inseto amarelo** no centro de um labirinto novo a
  cada fase. Coma **todas as sementes** para passar de fase:
  são **5 fases** — vencer a quinta é vitória. Cada fase tem
  um besouro a mais (2 na primeira, até 5) e besouros mais
  rápidos.
- **O rastro é o coração do jogo**: cada casa por onde você
  passa guarda seu cheiro (pontinhos vermelhos) por alguns
  segundos. Besouro que pisa no rastro segue o cheiro mais
  forte, **comendo o rastro** pelo caminho, e volta a vagar
  quando ele acaba. Voltar pelo próprio rastro cria pistas
  falsas — e beco sem saída com besouro atrás é morte certa.
- **Semente grande** nos quatro cantos: por 6 segundos os
  besouros ficam verdes, lentos e fogem; encostar neles assim
  vale **200** e o besouro renasce no canto. Semente comum
  vale **10**, a grande **50**, limpar a fase **250 × fase** e
  a **fruta** que aparece no centro na metade da fase vale
  **300**.
- **Fogo empurra** o besouro logo à frente por 2 casas e o
  atordoa por ~2 s (**50** pontos, recarga de 1 s); prensado
  contra a parede, ele só fica atordoado. Besouro atordoado
  não mata.
- Encostar num besouro normal custa **uma vida** (3 vidas;
  as sementes já comidas ficam comidas). Recorde guardado
  enquanto o programa estiver ligado; telas de título, fim de
  jogo e vitória.
- Som AY original: semente, empurrão, besouro comido, morte,
  fase limpa, fase nova, fruta e fanfarra da vitória.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha
Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).
A direção pedida fica guardada e o inseto vira na próxima
esquina, como nos clássicos de labirinto.

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Subir | `Q` (ou `I`) | cima (ou `I`) |
| Descer | `A` | baixo |
| Empurrar o besouro | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da máquina/DIP
switches do MAME a opção **"JOYSTICK A (P1) keyboard mapping"
= On**: sem ela o joystick 1 não entra na matriz e nenhum
código do jogo consegue ligá-la de dentro. O teclado virtual
funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`tumble-bugs.wav`** (fita em áudio; o
jogo tem quase 14 KB, então o carregamento leva alguns
minutos).

1. Copie `tumble-bugs.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando)
   → **File Manager → Cassette** → selecione
   `tumble-bugs.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `tumble-bugs-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play
  e, no prompt `OK`, digite **`RUN`**. Rebobine antes de
  qualquer nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/tumble-bugs.c` — código-fonte completo e original
  (~1.600 linhas, com o motor reaproveitado dos portes
  anteriores).
- `tumble-bugs.bin` / `tumble-bugs.cas` / `tumble-bugs.wav` —
  principal (modo de jogo/TLOAD, origem `0x0100`, 13.913
  bytes; BSS termina em `0x3759`, folga de 2.214 bytes até
  `0x3FFF` nos 16 KB da máquina base).
- `tumble-bugs-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (13.666 bytes).
- `tumble-bugs.map` / `tumble-bugs-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `tumble-bugs-v1.zip` — pacote com fitas, fontes, README e
  prévias.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o tumble-bugs src/tumble-bugs.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o tumble-bugs-basic src/tumble-bugs.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **29/29 verificações** — vídeo CG6
  (`0x80=0x98`), reg7 no título e reescrito nas varreduras,
  linhas Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1
  próprio, título, `M` começando no modo teclado com 3
  vidas/fase 1/2 besouros, `P`/`O`/`Q`/`A` movendo o inseto
  nas quatro direções a partir do cruzamento central (Q
  subindo sem cancelar), comer semente pontuando e baixando o
  contador, fogo empurrando o besouro à frente, semente
  grande ligando o poder e besouro encostado sendo comido,
  última semente passando para a fase 2 com 3 besouros, fogo
  começando no modo joystick com as quatro direções
  funcionando, besouro encostado custando uma vida e sem
  vidas encerrando a partida. `preview.png` e
  `preview-title.png` saíram daí e foram conferidas
  visualmente (labirinto, sementes, rastro vermelho, besouros
  nos cantos, HUD). Ritmo medido no emulador: ~23 quadros/s
  no jogo, com movimento compensado por dt.
- **Não provado pelo smoke test:** carregamento da fita,
  cores exatas, ritmo/velocidade e leitura de
  teclado/joystick de tela no MAME4droid de verdade — é o
  teste do Marcelo. Se algo parecer errado, uma foto da tela
  ajuda a diagnosticar.

## Limitações declaradas

- **Labirinto de tela única** (15×19 casas) gerado por regra,
  sem a janela de ampliação nem o labirinto gigante rolável
  das versões conhecidas do clássico — é uma recriação da
  ideia (comer sementes deixando rastro que os caçadores
  seguem), não um porte tela a tela. A existência/forma exata
  da versão de PC-6001 segue "a confirmar" no catálogo.
- O empurrão com fogo e as sementes grandes são regras
  próprias desta recriação para dar defesa ao inseto; sem
  elas, o rastro sozinho fecharia o jogo rápido demais numa
  tela só.
- Geração do labirinto e desenho da cena levam ~2–3 s de CPU
  entre fases (aritmética `int` do sccz80); no jogo o ritmo é
  ~23 quadros/s medidos no emulador, com dt compensando.
- Sem música de fundo nem voz digitalizada; os efeitos são
  originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: labirinto maior com rolagem ou
  janela de ampliação, ajuste fino de velocidade dos
  besouros e do tempo de rastro depois do primeiro teste
  real.
