# EGGY MC-1000 (PC-6001, 32 KB)

> **EXIGE ROM B + expansão PL48 (48 KB de RAM).** Não roda no
> MC-1000 base de 16 KB nem só com a ROM A: o binário passa de
> 16 KB de propósito, para caber o escopo maior. Conjunto
> **PC 6001 - PL48 + MC 1000**, pedido de Marcelo Coelho Silva
> em 2026-12-18. Não publicado ainda.

Conversão homebrew de **Eggy** (Bothtec, 1985; versão NEC
PC-6001 de 32 KB), recriada do zero em C para o **CCE MC-1000**
(z88dk, alvo `+mc1000`). É uma implementação **original** das
regras publicamente descritas — o robô bípede **Ena** defende
o planeta Eggy num plano horizontal que gira sem fim,
recolhendo suprimentos lançados de paraquedas. Nenhuma ROM foi
baixada e nenhum código, desenho ou som do original foi
copiado: sprites, telas e sons são originais, feitos para o
hardware do MC-1000.

**Crédito: Preparado por Marcelo Coelho Silva.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Canyon Climber): modo de jogo do MC-1000, IRQ própria
de 368 Hz só contando ticks, leitura direta da matriz pelo
AY-3-8910 (reescrevendo o registrador de direção a cada
varredura), modo de entrada escolhido por quem começa, desenho
incremental com save-under, temporização compensada por dt,
página de variáveis do modo de jogo reinicializada com placar
espelhado e serviços de IRQ da ROM **não** encadeados.

## Memória (PL48)

RAM de `0x0000` a `0xBFFF`, mas `0x8000`–`0x9FFF` é a janela
comutada da VRAM (bit 0 da porta `0x80` = 0 mostra a VRAM).
Por isso código, dados e BSS ficam **abaixo de `0x8000`**: a
principal (TLOAD) tem 23.125 bytes e a BSS termina em
`0x5B55`; a reserva BASIC tem 22.878 bytes e BSS até `0x5D33`
(conferido nos `.map` do build). A VRAM CG6 segue em `0x8000`.
O escopo que os 48 KB permitem: mundo de 512 px que gira em
loop com câmera e rolagem incremental, **20 fases**, **5
setores** com paletas próprias, radar do mundo inteiro,
partículas de explosão e linha de baixo no canal B do AY.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1 (gráfico), bit6 A/S=0, bit5 INT/EXT=0, bits4–2
  GM2/GM1/GM0=`110` (CG6), bit1 CSS=0, bit0=0 (acesso da CPU à
  VRAM, como nos portes testados no aparelho).
- **CG6 é o modo certo aqui** (e não o RG6/HGR de 256×192 em
  2 cores): o jogo vive de estados lidos pela cor — Zorum
  ativo × piscando/colhível, suprimento, civil, mina, pontos
  do radar — e a cor separa isso de relance melhor do que o
  dobro de resolução. **CSS=0** (verde, amarelo, azul,
  vermelho) foi escolhido deliberadamente: azul é o céu e o
  radar, verde são colinas e paraquedas, amarelo é a Ena e os
  suprimentos, vermelho são os Zorums e o perigo. O CSS=1
  (buff, ciano, magenta, laranja) foi descartado: o céu
  ficaria magenta e sumiriam o verde e o vermelho.
- Desenho **incremental**: entidades apagadas por save-under;
  a rolagem desloca só a faixa do solo (y 100–167) em passos
  de 4 px e desenha a coluna nova que entra — o céu não é
  repintado. HUD atualiza só o que muda; o radar (faixa
  inferior) redesenha a cada poucos quadros.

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
  `MC_SCOREA`/`MC_SCOREB` (pontos/100).
- Os serviços da **IRQ da ROM** (música, shape, teclado) **não
  são encadeados**: eles mexem no AY-3-8910 e na tela no meio
  do quadro. A IRQ de 368 Hz é própria (só conta ticks) e
  entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## O jogo

- **Mundo que gira:** plano horizontal de 512 px em loop, com
  câmera seguindo a Ena e **radar** na faixa inferior mostrando
  o mundo inteiro (Ena amarela, suprimentos amarelos, civis
  verdes, Zorums/drones vermelhos, Zorum colhível amarelo).
- **Objetivo:** recolher a **cota de suprimentos** de paraquedas
  da fase (4 na fase 1, até 12), no ar ou no chão antes de
  expirarem. São **20 fases** em 5 setores (Planície Verde,
  Deserto Vermelho, Campos Dourados, Colinas do Sol, Vale das
  Ruínas); vencer a 20 recomeça o ciclo mais difícil. Cada fase
  paga bônus de **100 por civil vivo** + combustível restante/10
  e repõe parte do tanque.
- **Combustível é relógio e vida:** drena com o tempo e a cada
  dano (contato com Zorum −70, tiro de drone −50, mina −90);
  zerou, fim de jogo — não há vidas separadas.
- **Agachar para pular:** segurar para baixo agacha e carrega;
  soltar pula, com altura proporcional ao tempo agachado. A
  **arma só atira no ar**, na diagonal para baixo na direção
  encarada — no chão, fogo não faz nada.
- **Zorums** perseguem a Ena pelo chão. Um tiro deixa o Zorum
  **piscando**: passar por cima **colhe** o corpo e repõe
  **+170 de combustível** (e 100 pontos); se demorar, ele
  revive; um segundo tiro destrói sem colheita. **Humanos**
  correm pelo campo e não devem ser atingidos: um tiro
  **transforma o humano em Zorum** e o civil se perde para o
  bônus. Da fase 2, **drones Gusp** voam, mergulham e atiram;
  **minas** no chão explodem ao pisar (pule por cima).
- **Pontos:** suprimento 200, colheita 100, Zorum atingido 50,
  drone 150, bônus de fase como acima. Recorde guardado
  enquanto o programa estiver ligado; telas de título, fase
  completa e fim de jogo.
- Som AY original: efeitos no canal A (pulo, tiro, suprimento,
  colheita, dano, explosão, transformação, fanfarra), **linha
  de baixo no canal B** durante a partida e ruído no canal C.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Andar esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Agachar (segurar) | `A` | baixo |
| Pular | soltar o `A` | soltar o baixo |
| Atirar (só no ar, diagonal) | `M` ou espaço | botão de fogo |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, quem
agacha é o `A`; no modo joystick, o mesmo ponto elétrico do
"baixo" é a tecla `Q`.

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Pré-requisito: máquina com **ROM B + PL48 (48 KB)** — no
emulador, a configuração equivalente do MC-1000 expandido.
Arquivo principal: **`eggy.wav`** (fita em áudio; o jogo tem
23 KB, então o carregamento leva alguns minutos).

1. Copie `eggy.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 expandido vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `eggy.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `eggy-basic.wav`, monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/eggy.c` — código-fonte completo e original (2.176
  linhas, com o motor reaproveitado dos portes anteriores).
- `eggy.bin` / `.cas` / `.wav` — principal (modo de jogo/TLOAD,
  origem `0x0100`, **23.125 bytes**; BSS termina em `0x5B55`,
  abaixo da janela da VRAM — exige os 48 KB da PL48).
- `eggy-basic.bin` / `.cas` / `.wav` — reserva `LOAD` + `RUN`
  (**22.878 bytes**, BSS até `0x5D33`).
- `eggy-v1.zip` — pacote com o WAV principal (`eggy.wav`).
- `eggy.map` / `eggy-basic.map` — símbolos do build (o smoke
  test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o eggy src/eggy.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o eggy-basic src/eggy.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos e fim da BSS
  conferidos contra os 48 KB da PL48 e a janela da VRAM.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **31/31 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado (fase 1, cota 4, 4
  civis, tanque cheio), `P` andando com a câmera rolando, fogo
  no chão sem atirar, agachar carregando e soltar pulando alto,
  fogo no ar atirando e pouso, mundo girando em loop (wrap de
  512 px), suprimento recolhido pontuando, tiro deixando o
  Zorum piscando e colheita repondo combustível, humano virando
  Zorum com civil perdido, contato tirando combustível, cota
  cumprida com bônus e fase 2, combustível zerado encerrando e
  recomeço, fogo começando no modo joystick com direita,
  agachar/pular e tiro no ar. `preview.png` e
  `preview-title.png` saíram daí.
- **Não provado pelo smoke test:** carregamento da fita na
  ROM B + PL48, cores exatas, ritmo/velocidade e leitura de
  teclado/joystick de tela no MAME4droid de verdade — é o teste
  do Marcelo. Se algo parecer errado, uma foto da tela ajuda a
  diagnosticar.

## Limitações declaradas

- As 20 fases são **recriações originais** a partir das
  descrições públicas (cota de suprimentos, bônus por civis,
  dificuldade crescente), não cópias dos traçados do PC-6001;
  os setores, torres em ruínas e antenas são cenário próprio.
- A cota é cumprida recolhendo suprimentos; eles continuam
  caindo até a cota fechar (no original, a fase também pode
  fechar pelo fim das quedas, com bônus pelo que foi pego).
  Suprimento no chão expira depois de um tempo e conta como
  perdido, sem encerrar a fase.
- Drones Gusp e minas são acréscimos desta conversão para usar
  o escopo da PL48, declarados como tais; os Zorums só andam
  pelo chão e não atiram.
- O tiro é uma rajada diagonal única na direção encarada; não
  há tiro para cima nem para trás, como no original descrito.
- Sem salvamento de recorde entre sessões e sem pausa.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de drenagem de
  combustível, velocidade dos Zorums e cadência das quedas
  depois do primeiro teste real na ROM B + PL48.
