# MASTERMIND MC-1000

Conversão homebrew inspirada no clássico jogo de dedução de
código (Mastermind, AX-6, ASCII, 1982, NEC PC-6001 Mode 1),
recriada do zero em C para o **CCE MC-1000** (z88dk, alvo
`+mc1000`). Implementação original: nenhuma ROM, código, arte
ou som do original foi copiado; desenho, sons e regras de
detalhe são originais. Sequência 09 do conjunto
**Jogos PC 6001 - MC 1000**, pedido de Marcelo Coelho Silva
em 2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!, Simon): modo de jogo do MC-1000, IRQ
própria de 368 Hz só contando ticks, leitura direta da matriz
pelo AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa,
desenho incremental sem apagar a tela, página de variáveis do
modo de jogo reinicializada com placar espelhado e serviços de
IRQ da ROM **não** encadeados. O texto em escala 1 é desenhado
por uma rotina própria em assembly (o laço em C, com uma
chamada por pixel, levava segundos nas telas com muito texto).

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CSS=0 (verde, amarelo, azul, vermelho) é o certo aqui**:
  os 4 pinos sólidos usam exatamente as 4 cores e o fundo azul
  escuro serve de "preto" dos pinos de retorno, com o amarelo
  claro fazendo o papel do "branco" — o CG6 não tem preto nem
  branco em nenhum CSS. O CSS=1 (buff, ciano, magenta,
  laranja) foi descartado: perderia o verde, o azul e o
  vermelho, e o fundo ficaria claro demais para destacar os
  pinos.
- Como 4 cores não bastam para os níveis 2 e 3, os tipos 5 a 8
  são **padrões de duas cores**. Todo pino leva moldura
  contrastante e o **número do tipo no centro**, para a leitura
  não depender só da cor:

  | Tipo | Pino |
  |---|---|
  | 1 | verde sólido |
  | 2 | amarelo sólido |
  | 3 | azul sólido |
  | 4 | vermelho sólido |
  | 5 | xadrez verde-amarelo |
  | 6 | listras vermelho-amarelo |
  | 7 | listras azul-verde |
  | 8 | diagonal vermelho-azul |

- Desenho incremental: só a casa/pino que muda, a linha da
  tentativa enviada, o campo do HUD que muda, a paleta
  destacada e a mensagem são redesenhados; o tabuleiro inteiro
  só na troca de código (leva cerca de meio segundo; teclas
  apertadas durante esse desenho são ignoradas).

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/10 e recorde/10, pois o
  placar passa de 255).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- O computador sorteia um **código secreto de 4 pinos**,
  escondido atrás dos `?` no topo do tabuleiro. O jogador tem
  **10 tentativas** para deduzi-lo, montando cada tentativa
  casa a casa (a paleta embaixo mostra os tipos do nível; os
  tipos fora do nível aparecem apagados).
- Cada tentativa enviada recebe **pinos de retorno** em 2×2 ao
  lado da linha, com a contagem escrita (`2P1B`):
  **preto (P)** = cor certa no lugar certo (miolo azul escuro,
  moldura amarela); **branco (B)** = cor certa em outro lugar
  (miolo amarelo claro, moldura vermelha). Os pretos vêm
  primeiro, sem dizer quais casas são. **Com repetições, cada
  pino do segredo conta uma única vez** — chutar quatro pinos
  iguais rende no máximo tantos pretos quantas forem as
  ocorrências daquele tipo no segredo, e nenhum branco.
- **Níveis**, escolhidos no título e subindo a cada código
  acertado (o 3 é o teto; errar as 10 tentativas encerra a
  partida e revela o código):

  | Nível | Tipos de pino | Segredo |
  |---|---|---|
  | 1 Fácil | 4 (sólidos) | **sem** repetição |
  | 2 Médio | 6 (sólidos + 2 padrões) | **com** repetição |
  | 3 Difícil | 8 (sólidos + 4 padrões) | **com** repetição |

- **Pontos** por código acertado: 100 × nível + 10 por
  tentativa que sobrou (contando a do acerto). Recorde guardado
  enquanto o programa estiver ligado.
- Enviar com casa vazia não conta tentativa: apita, avisa e
  pula o cursor para a primeira casa vazia.
- Som AY original: um tom por tipo de pino ao montar, clique
  ao mover, aviso ao enviar, zumbido no erro/fim e fanfarra
  curta no acerto.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Título: escolher nível | `O` / `P` | esquerda / direita |
| Título: começar | `M` ou espaço | botão de fogo |
| Mover a casa | `O` / `P` | esquerda / direita |
| Trocar o pino da casa | `Q` (avança) / `A` (volta) | cima (avança) / baixo (volta) |
| Enviar a tentativa | `M` ou espaço | botão de fogo |
| Resultado: continuar/voltar | `M` ou espaço | botão de fogo |

Não misture os modos no meio da partida: no modo teclado, `Q`
avança o pino; no modo joystick, o mesmo ponto elétrico é o
"baixo" (volta o pino).

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`mastermind.wav`** (fita em áudio; o jogo
tem cerca de 12 KB, então o carregamento leva alguns minutos).

1. Copie `mastermind.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `mastermind.wav`. (Só
   estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, escolha o nível com **`O`/`P`** e comece
   com **`M`** (teclado) ou com o **fogo do joystick**
   (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `mastermind-basic.wav`, monte
  do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/mastermind.c` — código-fonte completo e original
  (~1.565 linhas, com o motor reaproveitado dos portes
  anteriores e o renderizador de texto em assembly).
- `mastermind.bin` / `mastermind.cas` / `mastermind.wav` —
  principal (modo de jogo/TLOAD, origem `0x0100`, 12.452
  bytes; BSS termina em `0x31A4`, folga de 3.675 bytes até
  `0x3FFF` nos 16 KB da máquina base).
- `mastermind-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (12.205 bytes).
- `mastermind.map` / `mastermind-basic.map` — símbolos do build
  (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` / `preview-result.png` —
  tabuleiro em jogo, título e resultado capturados nesse teste.
- `mastermind-v1.zip` — pacote com tudo acima.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o mastermind src/mastermind.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o mastermind-basic src/mastermind.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **36/36 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título com as 4 cores, `O`/`P` escolhendo o nível, `M`
  começando no teclado no nível 1 com segredo sem repetição,
  enviar incompleto não contando, tom AY do pino, tentativa
  repetida (1P 0B) e rotação do segredo (0P 4B) com
  pretos/brancos conferidos contra o cálculo independente do
  teste, acerto na 3ª tentativa valendo 180 pontos com placar
  espelhado, segredo revelado e fanfarra, subida para o nível
  2 (6 tipos, com repetição — repetido contando só as
  ocorrências do segredo, 2P 0B no sorteio do teste) e para o
  nível 3 (8 tipos, acerto de primeira valendo 400, teto de
  nível), seta e fogo do joystick escolhendo nível, começando
  e enviando tentativa, espaço começando no teclado e dez
  tentativas erradas encerrando com o segredo revelado e volta
  ao título. `preview.png`, `preview-title.png` e
  `preview-result.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo e leitura de teclado/joystick de tela no
  MAME4droid de verdade — é o teste do Marcelo. Se algo parecer
  errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **Não há preto nem branco no CG6**: o pino "preto" é azul
  escuro de moldura amarela e o "branco" é amarelo claro de
  moldura vermelha; a contagem escrita ao lado (`2P1B`) e a
  legenda do título tiram a dúvida.
- Os tipos 5–8 são padrões de duas cores (o CG6 só tem 4), não
  cores novas; o número no centro de cada pino ajuda a
  distinguir, mas exige atenção redobrada nos níveis 2 e 3.
- Sempre **4 pinos e 10 tentativas** nos três níveis; a
  dificuldade sobe só pelos tipos e pela repetição. Sem
  cronômetro: dedução sem pressa.
- O título e o tabuleiro levam cerca de 1 s e meio segundo para
  desenhar na troca de tela; teclas apertadas nesse intervalo
  são ignoradas.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: nível com 5 pinos (exigiria
  redesenhar o tabuleiro), modo de 2 jogadores (um monta o
  código, o outro deduz) e ajuste de cores/padrões depois do
  primeiro teste real.
