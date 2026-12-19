# INTER-FIGHT MC-1000

Conversão homebrew inspirada na ideia geral do clássico de
combate espacial **Inter-Fight** (AX-3, ASCII, 1982, PC-6001
Mode 1), recriada do zero em C para o **CCE MC-1000** (z88dk,
alvo `+mc1000`). Implementação **original**: nenhuma ROM,
código, desenho ou som do original foi copiado — regras,
naves, arena, física e sons são novos. Sequência 08 do
conjunto **Jogos PC 6001 - MC 1000**, pedido de Marcelo
Coelho Silva em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Pitfall!,
Freeway, H.E.R.O.): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa,
desenho incremental com save-under, temporização compensada
por dt, página de variáveis do modo de jogo reinicializada
com placar espelhado e serviços de IRQ da ROM **não**
encadeados.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU
  à VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): o duelo pede cor para distinguir de relance nave
  do jogador, naves inimigas, tiros de cada lado, escudo e
  estrela. **CSS=0** (verde, amarelo, azul, vermelho) foi
  escolhido deliberadamente: azul é o fundo da arena (o CG6
  não tem preto), amarelo é a estrela central, a nave do
  jogador e os tiros dela, verde são as naves inimigas e o
  escudo do jogador, vermelho são os tiros inimigos, os
  asteroides e o perigo. O CSS=1 (buff, ciano, magenta,
  laranja) foi descartado: não tem azul nem verde — o fundo
  ficaria magenta e sumiria o contraste nave/tiro/escudo.
- A arena (estrelas de fundo, estrela central, asteroides e
  moldura) é desenhada uma vez por onda. Naves e tiros são
  desenhados de forma incremental com **save-under** (os
  bytes da VRAM sob cada entidade são guardados antes de
  desenhar e restaurados ao apagar) — nada de apagar a tela
  toda a cada quadro.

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
  placar** em `MC_SCOREA`/`MC_SCOREB` (pontos/100 e
  recorde/100).
- Os serviços da **IRQ da ROM** (música, shape, teclado)
  **não são encadeados**: eles mexem no AY-3-8910 e na tela
  no meio do quadro. A IRQ de 368 Hz é própria (só conta
  ticks) e entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

Duelo de naves numa arena fechada, com física de inércia:

- **Arena com gravidade central**: uma estrela no centro
  puxa todas as naves — quanto mais perto, mais forte.
  Dá para orbitar, usar a gravidade para curvar e fugir, mas
  encostar na estrela fere o casco. Quatro **asteroides**
  servem de obstáculo e cobertura: bloqueiam tiros e ferem
  quem bate. O arranjo dos asteroides muda a cada onda
  (3 arranjos em rodízio). A moldura da arena rebate sem
  dano.
- **Piloto**: girar (16 rumos), acelerar com propulsão,
  atirar e levantar o **escudo**. Não há freio: a nave
  mantém a velocidade (com arrasto leve) e a gravidade faz
  o resto.
- **Energia única** (0–100): propulsão gasta devagar, cada
  tiro custa 4, o escudo drena enquanto estiver levantado e
  absorve tiros inimigos ao custo de 8 de energia por
  impacto. Sem usar nada, a energia recarrega. Com o escudo
  levantado não dá para atirar nem acelerar.
- **Casco** (0–100): tiro inimigo tira 20, batida em nave
  inimiga 15, estrela 20, asteroide 10. Casco zerado perde
  uma das **3 vidas** e renasce com invulnerabilidade breve.
- **Ondas**: onda 1 é o duelo clássico, 1 contra 1; onda 2
  traz 2 inimigos; da onda 3 em diante, 3. Os inimigos
  perseguem, aceleram, atiram quando alinhados, fogem da
  estrela e, da onda 2 em diante, levantam escudo quando um
  tiro seu vem perto. A cada onda eles têm mais casco e
  atiram mais rápido. Vencer a onda repara 30 de casco e
  enche a energia.
- **Pontos**: 25 por acerto, 200 + 50×onda por abate.
  Recorde guardado enquanto o programa estiver ligado.
- Som AY original: tiro, acerto, explosão, zumbido do escudo
  e fanfarra de onda vencida.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1**
(linha Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1,
fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Girar esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Acelerar (propulsão) | `Q` (ou `I`) | cima (ou `I`) |
| Escudo | `A` | baixo |
| Atirar | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado,
`Q` acelera; no modo joystick, o mesmo ponto elétrico é o
"baixo" (escudo).

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da
máquina/DIP switches do MAME a opção **"JOYSTICK A (P1)
keyboard mapping" = On**: sem ela o joystick 1 não entra na
matriz e nenhum código do jogo consegue ligá-la de dentro.
O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`inter-fight.wav`** (fita em áudio).

1. Copie `inter-fight.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina
   rodando) → **File Manager → Cassette** → selecione
   `inter-fight.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é
   esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `inter-fight-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play
  e, no prompt `OK`, digite **`RUN`**. Rebobine antes de
  qualquer nova tentativa e dê Play depois do
  `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/inter-fight.c` — código-fonte completo e original,
  com o motor reaproveitado dos portes anteriores.
- `inter-fight.bin` / `inter-fight.cas` / `inter-fight.wav`
  — principal (modo de jogo/TLOAD, origem `0x0100`, 15.903
  bytes; BSS termina em `0x3F1F`, folga de 225 bytes até
  `0x3FFF` nos 16 KB da máquina base).
- `inter-fight-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (15.656 bytes).
- `inter-fight.map` / `inter-fight-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local
  do projeto do Freeway (`../freeway-mc1000/tools/z88dk`),
  se existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `inter-fight-v1.zip` — pacote da versão 1 (fontes, teste,
  binários, fitas, prévias e este README).

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o inter-fight src/inter-fight.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o inter-fight-basic src/inter-fight.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do
  AY simulada impondo a direção do reg7 (começando com a
  direção errada de propósito): **24/24 verificações** —
  vídeo CG6, reg7 no título e
  reescrito nas varreduras, linhas Y0/Y1/Y4/Y5/Y7, variáveis
  do modo de jogo, vetor IM1 próprio, título, `M` começando
  no modo teclado (onda 1, 1 inimigo, 3 vidas), gravidade
  central puxando a nave sem toque nos controles, `P`
  girando, `Q` acelerando com gasto de energia, `M`
  atirando, `A` levantando o escudo com drenagem de energia,
  tiro abatendo o inimigo com placar espelhado em
  `MC_SCOREA`, avanço para a onda 2 com 2 inimigos e fogo
  começando no modo joystick com direita/cima/baixo
  funcionando. `preview.png` e `preview-title.png` saíram
  daí (a prévia do jogo guarda o melhor quadro de uma
  janela).
- **Não provado pelo smoke test:** carregamento da fita,
  cores exatas, ritmo/velocidade e leitura de
  teclado/joystick de tela no MAME4droid de verdade — é o
  teste do Marcelo. Se algo parecer errado, uma foto da
  tela ajuda a diagnosticar.

## Limitações declaradas

- Recriação da **ideia** do duelo espacial, não do programa
  original: arena, física de gravidade, escudo/energia e
  ondas são desenho novo desta conversão; não há modo de
  2 jogadores humanos (os oponentes são controlados pelo
  computador), nem as telas/regras exatas do Inter-Fight de
  1982.
- O fundo do espaço é azul, não preto: o CG6 do MC6847 não
  tem preto na paleta de 4 cores.
- Sem freio nem marcha à ré: parar exige girar e acelerar
  contra a velocidade, ou usar a gravidade.
- Máximo de 3 inimigos e 8 tiros simultâneos; os asteroides
  são fixos dentro da onda (não derivam) e a gravidade é
  uma aproximação inteira, não uma simulação física exata.
- O WAV usa `--fast` (pensado para emulador); para um
  MC-1000 real, gerar sem `--fast`.
- Próximos passos naturais: 2 jogadores no mesmo teclado,
  asteroides derivando e ajuste fino de gravidade/energia
  depois do primeiro teste real.
