# GOD HURRICANE MC-1000

Conversão homebrew inspirada apenas na ideia geral do clássico de
ação do PC-6001 (God Hurricane, AX-7, ASCII, 1983, Mode 1):
comandar um furacão que suga objetos e inimigos do chão e os
arremessa contra alvos. Recriada do zero em C para o **CCE
MC-1000** (z88dk, alvo `+mc1000`). Implementação **original**:
nenhuma ROM, código, arte, mapa ou som do original foi copiado;
desenhos, regras, fases e sons são originais. Sequência 11 do
conjunto **Jogos PC 6001 - MC 1000**, pedido de Marcelo Coelho
Silva em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo AY-3-8910
(reescrevendo o registrador de direção a cada varredura), modo de
entrada escolhido por quem começa, desenho incremental com
save-under (cópia das linhas em assembly, `LDIR`), temporização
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
  2 cores): a cena pede cor para separar céu, chão, funil e
  alvos de relance. **CSS=0** (verde, amarelo, azul, vermelho)
  foi escolhido deliberadamente: azul é o céu de tempestade,
  verde é o chão e as colinas, amarelo são o funil, as nuvens e
  as janelas, vermelho são os prédios-alvo, os soldados e as
  explosões. O CSS=1 (buff, ciano, magenta, laranja) foi
  descartado: tiraria o azul do céu e o verde do chão, as duas
  cores de fundo da cena.
- A cena (céu, nuvens, colinas, rua e os 3 prédios) é desenhada
  uma vez por fase; o prédio atingido é redesenhado no impacto
  (janelas quebradas, depois escombros). As entidades (objetos,
  balas, explosão e o funil) são apagadas com **save-under** —
  os bytes da VRAM sob cada uma são guardados antes de desenhar
  e restaurados ao apagar, em ordem inversa — nada de apagar a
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
  `MC_SCOREA`/`MC_SCOREB` (pontos/10, teto de 255).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio do
  quadro. A IRQ de 368 Hz é própria (só conta ticks) e entrada,
  som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- Você comanda o **funil do furacão** sobre uma cidade com
  **3 prédios-alvo**. Mova o funil nas quatro direções, desça
  sobre um objeto no chão e aperte **fogo para sugar**: o objeto
  passa a girar no funil (o HUD mostra o que está segurado).
  Aperte **fogo de novo para arremessar** na direção em que o
  funil aponta; segurar **cima** arremessa alto, segurar
  **baixo** arremessa para baixo.
- Objetos sugáveis e o dano que causam ao prédio: **caixa 1**,
  **barril 2**, **carro 2** e **soldado 3**. Impacto vale
  100 pontos por ponto de dano; derrubar um prédio vale 500.
  Objeto que cai no chão quebra e renasce depois em outro ponto
  da rua.
- **Soldados** patrulham a rua e **atiram no funil**: cada tiro
  que acerta tira **8 de energia**. Sugar devolve energia
  (+2, soldado +6) e pontos (10, soldado 50).
- **Energia**: começa em 100, cai **1 por segundo** (contado
  pelos ticks de 368 Hz) e com os tiros. Derrubar os 3 prédios
  passa de **fase** (bônus de 250 × fase e +40 de energia);
  são **5 fases** — vencer a quinta é vitória, com prédios mais
  resistentes e soldados atirando mais rápido a cada fase.
  Energia zero é fim de jogo. Recorde guardado enquanto o
  programa estiver ligado; telas de título, fim de jogo e
  vitória.
- Som AY original: sugar, arremessar, impacto, dano, prédio
  caindo, fase nova, tiro e fanfarra da vitória.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Subir o funil | `Q` (ou `I`) | cima (ou `I`) |
| Descer o funil | `A` | baixo |
| Sugar / arremessar | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`god-hurricane.wav`** (fita em áudio; o jogo
tem quase 16 KB, então o carregamento leva alguns minutos).

1. Copie `god-hurricane.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `god-hurricane.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `god-hurricane-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e,
  no prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/god-hurricane.c` — código-fonte completo e original
  (~1.680 linhas, com o motor reaproveitado dos portes
  anteriores).
- `god-hurricane.bin` / `god-hurricane.cas` /
  `god-hurricane.wav` — principal (modo de jogo/TLOAD, origem
  `0x0100`, 15.935 bytes; BSS termina em `0x3F3F`, folga de
  193 bytes até `0x3FFF` nos 16 KB da máquina base).
- `god-hurricane-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (15.688 bytes).
- `god-hurricane.map` / `god-hurricane-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `god-hurricane-v1.zip` — pacote com fitas, fontes, README e
  prévias.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o god-hurricane src/god-hurricane.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o god-hurricane-basic src/god-hurricane.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **26/26 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com energia 100/fase 1/
  3 alvos, `P`/`O`/`Q`/`A` movendo o funil nas quatro direções
  (Q subindo sem cancelar), energia caindo 1/s, fogo sugando o
  objeto do chão, fogo arremessando e o objeto atingindo o
  prédio do meio e pontuando, derrubar o último prédio passando
  para a fase 2 com 3 alvos novos, fogo começando no modo
  joystick com direita/baixo/cima funcionando e energia zerada
  encerrando a partida. `preview.png` e `preview-title.png`
  saíram daí (as prévias guardam o melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **Uma cidade, 3 prédios e 5 fases** geradas por regra (a
  resistência dos prédios e a cadência dos tiros sobem por
  fase); não há os cenários variados nem a estrutura de fases
  do original de PC-6001 — é uma recriação da ideia, não um
  porte tela a tela.
- Só um objeto segurado por vez, e o arremesso sai sempre na
  horizontal apontada (cima/baixo só mudam a altura do arco);
  não dá para girar com vários objetos nem mirar em diagonal
  livre.
- Soldados são o único inimigo que atira; não há aviões,
  tanques nem chefões, e o tiro deles é reto com mira simples.
- O funil é desenhado com faixas amarelas/vermelhas (não há
  cinza/branco no CG6/CSS=0) e o ritmo de quadros é o do motor
  dos portes anteriores, com movimento compensado por dt.
- Sem música de fundo; os efeitos são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: mais tipos de alvo/inimigo, segurar
  mais de um objeto e ajuste fino de energia/dificuldade depois
  do primeiro teste real.
