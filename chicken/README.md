# CHICKEN MC-1000

Conversão homebrew inspirada na ideia geral do cartucho
norte-americano **Chicken** (NEC/Datasoft para o PC-6001A, ação
arcade), recriada do zero em C para o **CCE MC-1000** (z88dk,
alvo `+mc1000`). Implementação **original**: nenhuma ROM, código,
arte ou som do original foi copiado; regras, desenhos e sons são
novos, feitos para o hardware do MC-1000. Sequência 13 do
conjunto **Jogos PC 6001 - MC 1000**.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental com save-under, temporização compensada por dt,
página de variáveis do modo de jogo reinicializada com placar
espelhado e serviços de IRQ da ROM **não** encadeados. Os
sprites são pré-deslocados (4 posições × espelho) e desenhados
por cópia mascarada em assembly, com recorte nas bordas.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: verde é o pátio, amarelo é a galinha e o
  milho, azul são as estradas e vermelho são as raposas, os
  carros e o galinheiro. O CSS=1 (buff, ciano, magenta, laranja)
  foi descartado: tiraria o verde, a cor principal dos pátios, e
  o milho se confundiria com o fundo buff. O RG6/HGR
  (256×192, 2 cores) também não serve: pátio, estrada, milho e
  perigos precisam se distinguir pela cor de relance.
- A cena (galinheiro, pátios e estradas alternados) é desenhada
  uma vez por fase. Galinha, raposas e carros são apagados e
  redesenhados com **save-under** (os bytes da VRAM sob cada
  sprite são guardados antes de desenhar e restaurados ao
  apagar) — nada de apagar a tela toda a cada quadro.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/10).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- A galinha parte do pátio inferior e precisa **coletar os 6
  milhos** espalhados pelos pátios e estradas e depois entrar
  pelo **portão do galinheiro** no topo (o portão só abre sem
  milho pendente, e só pelo meio). Completar a fase dá
  **500 pontos + 10 por segundo restante** e sobe o nível:
  carros e raposas ficam mais rápidos e o milho muda de lugar.
- **4 estradas** com carros atravessando nos dois sentidos e
  **4 pátios** com raposas patrulhando — a raposa fareja a
  galinha na mesma faixa e corre atrás dela. Encostar em carro
  ou raposa perde uma vida; renasce na partida, piscando com
  invulnerabilidade temporária, e o milho já coletado fica.
- **Relógio de 75 segundos por fase** em tempo real; esgotar o
  tempo também perde vida. Milho vale **100 pontos**; vida extra
  a cada **5000 pontos** (máximo de 5). Começa com 3 vidas.
  Recorde guardado enquanto o programa estiver ligado; telas de
  título e fim de jogo.
- Som AY original: passo, milho, batida e fanfarra da fase.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Andar esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Subir | `Q` (ou `I`) | cima (ou `I`) |
| Descer | `A` | baixo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`chicken.wav`** (fita em áudio; o jogo tem
cerca de 14,5 KB, então o carregamento leva alguns minutos).

1. Copie `chicken.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `chicken.wav`. (Só
   estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `chicken-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no prompt
  `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/chicken.c` — código-fonte completo e original (~1325
  linhas, com o motor reaproveitado dos portes anteriores).
- `chicken.bin` / `chicken.cas` / `chicken.wav` — principal
  (modo de jogo/TLOAD, origem `0x0100`, 14.516 bytes; BSS
  termina em `0x39B0`, folga de 1.615 bytes até `0x3FFF` nos
  16 KB da máquina base).
- `chicken-basic.bin` / `.cas` / `.wav` — reserva `LOAD` + `RUN`
  (14.269 bytes).
- `chicken.map` / `chicken-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `chicken-v1.zip` — pacote com todos os arquivos acima.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o chicken src/chicken.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o chicken-basic src/chicken.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **25/25 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com 0 pontos/3
  vidas/nível 1/6 milhos, cena CG6 nas 4 cores, `P`/`O`/`Q`/`A`
  andando nos quatro sentidos sem cancelamento, relógio da fase
  andando, coleta de milho pontuando, carro atropelando com
  perda de vida e renascimento, portão levando ao nível 2 com
  bônus, tempo esgotado perdendo vida e fogo começando no modo
  joystick com direita/cima/baixo funcionando.
  `preview.png` (melhor quadro de uma janela) e
  `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- É uma **recriação das regras gerais**, não uma réplica do
  cartucho: o arranjo de pátios/estradas, o milho, o portão e a
  progressão de fases são originais desta versão.
- Ritmo de quadro de cerca de **17 fps** no emulador Z80 do
  smoke test (8 entidades redesenhadas por quadro), com
  movimento compensado por dt — as velocidades são as
  programadas, mas a animação é mais grossa que a dos portes de
  tela única com poucos sprites.
- As raposas perseguem só na horizontal, dentro da própria
  faixa; não trocam de pátio nem cercam a galinha.
- Sem música de fundo; os efeitos são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade das
  raposas/carros e do tempo por fase depois do primeiro teste
  real.
