# TUTANKHAM MC-1000

Conversão homebrew do clássico de exploração de tumba
**Tutankham** (Konami, 1982; versão NEC PC-6001), recriada do
zero em C para o **CCE MC-1000** (z88dk, alvo `+mc1000`). É uma
implementação **original** das regras publicamente descritas do
jogo — atravessar câmaras-labirinto horizontais, pegar chaves
para abrir portas trancadas, recolher tesouros e atirar nos
monstros somente na horizontal. Nenhuma ROM foi baixada e nenhum
código, desenho ou som do original foi copiado: câmaras, sprites
e sons são originais, feitos para o hardware do MC-1000.
Sequência 02 do conjunto **Jogos PC 6001 - MC 1000**, pedido de
Marcelo Coelho Silva em 2026-12-18.

**Crédito: Preparado pelo Dr. Marcelo Coelho Silva, advogado
OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo AY-3-8910
(reescrevendo o registrador de direção a cada varredura), modo de
entrada escolhido por quem começa, desenho incremental com
save-under sem apagar a tela, temporização compensada por dt,
página de variáveis do modo de jogo reinicializada com placar
espelhado e serviços de IRQ da ROM **não** encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): a tumba pede cor para separar de relance parede,
  corredor, porta, tesouro e perigo. **CSS=0** (verde, amarelo,
  azul, vermelho) foi escolhido deliberadamente: amarelo é a
  pedra arenosa das paredes e o ouro, azul é o escuro das
  câmaras, vermelho são as portas trancadas, os monstros e o
  perigo, verde são o explorador e as gemas. O CSS=1 (buff,
  ciano, magenta, laranja) foi descartado: o fundo ficaria
  magenta/buff claro e sumiriam o azul do escuro e o verde das
  gemas.
- A cena é desenhada uma vez por câmara, na transição. Dentro da
  câmara, só as entidades que mudam (explorador, monstros,
  morcego, tiro) são apagadas e redesenhadas, com **save-under**
  (os bytes da VRAM sob cada sprite são guardados antes de
  desenhar e restaurados ao apagar); coletar chave/tesouro ou
  abrir porta redesenha só aquele retângulo — nada de apagar a
  tela toda a cada quadro.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/100).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **8 câmaras-labirinto horizontais por fase**, interligadas:
  sair pela borda direita do corredor central leva à câmara
  seguinte; sair pela esquerda volta à anterior. Cada câmara é
  uma grade de corredores horizontais com passagens e pilares,
  gerada por regra determinística que muda com a câmara e a fase.
- **Chaves e portas trancadas**: nas câmaras pares, uma parede
  divisória com porta trancada corta a câmara — a chave fica do
  lado da entrada e os tesouros, do outro lado. Nas ímpares, quem
  está trancada é a **porta de saída**, e a chave fica no fundo
  da câmara. Encostar na porta com uma chave abre (consome a
  chave, +100). Chave coletada vale +50 e pode ser carregada
  para outra câmara.
- **Tesouros**: 2 por câmara — gema **500** e cálice **1000**
  pontos. Completar as 8 câmaras vale **+1000** e avança para a
  **fase seguinte, com monstros mais rápidos e surgindo em maior
  número** (até 4 ao mesmo tempo). Vida extra a cada 10.000.
- **Tiro somente horizontal**: o fogo dispara para o lado para o
  qual o explorador está virado (esquerda ou direita) — nunca
  para cima ou para baixo, como no original. Um tiro por vez.
- **Monstros e morcego perseguindo**: múmias e escorpiões surgem
  nas bordas dos corredores e perseguem o explorador contornando
  as paredes (100 pontos); o **morcego voa por cima das paredes**
  (200 pontos). Encostar em qualquer um perde uma vida (começa
  com 3) e renasce na entrada da câmara, piscando invulnerável
  por alguns segundos; chave, tesouros e porta da câmara são
  mantidos.
- HUD com pontos, vidas, fase, chaves carregadas, tesouros e
  câmara atual (x/8); recorde guardado enquanto o programa
  estiver ligado; telas de título e fim de jogo.
- Som AY original: tiro, chave, porta, tesouro, monstro abatido,
  morte e fanfarra de fase/vida extra.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Andar esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Subir pelo corredor | `Q` (ou `I`) | cima (ou `I`) |
| Descer pelo corredor | `A` | baixo |
| Atirar (horizontal) | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`tutankham.wav`** (fita em áudio; o jogo tem
quase 16 KB, então o carregamento leva alguns minutos).

1. Copie `tutankham.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `tutankham.wav`. (Só
   estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `tutankham-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no prompt
  `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/tutankham.c` — código-fonte completo e original (~1660
  linhas, com o motor reaproveitado dos portes anteriores).
- `tutankham.bin` / `tutankham.cas` / `tutankham.wav` — principal
  (modo de jogo/TLOAD, origem `0x0100`, 15.972 bytes; BSS
  termina em `0x3F64`, folga de 155 bytes até `0x3FFF` nos
  16 KB da máquina base).
- `tutankham-basic.bin` / `.cas` / `tutankham-basic.wav` —
  reserva `LOAD` + `RUN` (15.725 bytes).
- `tutankham.map` / `tutankham-basic.map` — símbolos do build (o
  smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `tutankham-v1.zip` — pacote da versão 1 (fitas, fonte, README
  e prévias).

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o tutankham src/tutankham.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o tutankham-basic src/tutankham.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **32/32 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com 3 vidas/fase 1/
  câmara 0, andar nos quatro sentidos pelos corredores (`P`,
  `Q` subindo sem cancelar, `A`, `O`), tiro horizontal com `M`,
  monstros surgindo e perseguindo, pegar a chave, abrir a porta
  divisória encostando com a chave e atravessar para o lado
  direito, coletar tesouro pontuando, sair pela direita para a
  câmara seguinte, tiro matando monstro e pontuando, fogo
  começando no modo joystick com direita/cima/baixo e tiro
  funcionando, contato com monstro perdendo vida e renascendo na
  entrada, e completar a câmara 8 (abrindo a porta de saída
  trancada) avançando para a fase 2.
  `preview.png` e `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **8 câmaras por fase** geradas por regra (o original tem um
  mapa maior e fixo, com rolagem horizontal dentro das câmaras);
  aqui cada câmara cabe numa tela e a travessia é por troca de
  tela nas bordas.
- Sem a **bomba de flash** e sem os **portais de teletransporte**
  do original; a defesa é só o tiro horizontal.
- Os monstros terrestres perseguem pelo eixo dominante e podem
  ficar presos atrás de uma parede por alguns segundos (o
  morcego, que voa por cima, compensa); não há pathfinding
  completo nem os tipos adicionais de inimigo do original.
- A troca de câmara redesenha a cena inteira e leva uma fração
  de segundo; dentro da câmara o desenho é incremental.
- Sem a música do original; os efeitos são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: bomba de flash, mais variedade de
  câmaras/inimigos e ajuste fino de velocidade depois do
  primeiro teste real.
