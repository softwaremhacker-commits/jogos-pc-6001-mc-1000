# SPACE MOUSE MC-1000 (PC-6001, 32 KB)

> **EXIGE ROM B + expansão PL48 (48 KB de RAM).** Não roda no
> MC-1000 base de 16 KB nem só com a ROM A: o binário passa de
> 16 KB de propósito, para caber o escopo maior. Conjunto
> **PC 6001 - PL48 + MC 1000**, pedido de Marcelo Coelho Silva
> em 2026-12-18. Não publicado ainda.

Conversão homebrew de **Space Mouse** (NEC PC-6001, 32 KB;
clássico de Takanari Suzuki, 1981), recriada do zero em C para
o **CCE MC-1000** (z88dk, alvo `+mc1000`). É uma implementação
**original** das regras publicamente descritas: a gata **Alice**
sobe uma torre pelos vãos de cada piso — **sem poder descer** —
antes que o **oxigênio** acabe e sem ser pega pelos **ratos
espaciais**, que correm sempre em frente, **caem pelos vãos**
do piso e só viram ao bater em parede, obstáculo, outro rato
ou moeda pousada. A **moeda de poder que cai** dá
invencibilidade para **socar os ratos** e **quebrar tetos**,
subindo vários pisos de uma vez. Nenhuma ROM foi baixada e
nenhum código, desenho ou som do original foi copiado:
sprites, sons, torres e regras de detalhe são originais, feitos
para o hardware do MC-1000.

**Crédito: Preparado por Marcelo Coelho Silva.**

## O escopo que os 48 KB permitem

- **5 torres** geradas por semente (30, 38, 44, 52 e 60
  andares), com câmera que sobe por andar, cores próprias e
  foguete no telhado; vencida a 5ª, o ciclo recomeça mais
  rápido (**modo infinito**).
- **Portas trancadas** sobre vãos (da torre 2 em diante), com
  **chave** colocada abaixo de cada uma; **lajes duras**
  vermelhas (da torre 3) que nem o poder quebra — é preciso
  achar o vão; **obstáculos** que barram Alice e viram os
  ratos; segundo vão em parte dos pisos.
- **4 tipos de rato**: normal (vermelho), **veloz** (amarelo),
  **blindado** (verde, 2 socos) e **saltador** (salta um vão
  em vez de cair), até 9 simultâneos na torre final (mais nas
  dificuldades/ciclos seguintes).
- **Moeda de poder** que cai pela torre e pousa: soco em
  **cadeia** com bônus crescente (100, 200, 300…), quebra de
  teto segurando cima, poder acumulável ao pegar outra moeda.
- **Oxigênio** com barra no HUD e **cápsulas** (+45 s),
  **tesouros** (200 pts), **vida extra** no meio de cada torre
  e a cada 10.000 pontos; **5 vidas** iniciais, recorde da
  sessão, partículas, linha de baixo no canal B do AY e
  **3 dificuldades** (O/P no título; mudam oxigênio, ritmo de
  ratos e velocidade).
- Pontos: andar subido 10, tesouro 200, chave/cápsula 50,
  moeda 100, rato socado 100×cadeia, torre vencida 1.000 +
  10 por segundo de oxigênio restante.

## Memória (PL48)

RAM de `0x0000` a `0xBFFF`, mas `0x8000`–`0x9FFF` é a janela
comutada da VRAM (bit 0 da porta `0x80` = 0 mostra a VRAM).
Por isso código, dados e BSS ficam **abaixo de `0x8000`**
(principal: BSS termina em `0x5274`; BASIC: `0x5452`,
conferido nos `.map`) e a VRAM CG6 segue em `0x8000`.
Tamanhos exatos na seção Arquivos.

## Vídeo: modo CG6 do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB). Porta `0x80 = 0x98`:
  bit7 A/G=1, bit6 A/S=0, bit5 INT/EXT=0, bits4–2 GM=`110`
  (CG6), **bit1 CSS=0**, bit0=0 (CPU acessa a VRAM).
- **CG6 é o modo certo aqui** (não o RG6/HGR 256×192 em
  2 cores): a cena pede distinguir de relance Alice, ratos de
  4 tipos, moeda, porta, laje dura e itens. **CSS=0** (verde,
  amarelo, azul, vermelho): azul é o interior da torre (o CG6
  não tem preto), amarelo é Alice e as lajes, vermelho são
  ratos, obstáculos e perigo, verde são portas, oxigênio e o
  traje. CSS=1 (buff, ciano, magenta, laranja) daria fundo
  magenta e tiraria verde e vermelho.
- Desenho **incremental com save-under**: a cena (lajes, vãos,
  portas, obstáculos, itens, HUD) é desenhada uma vez por
  torre/transição de câmera; Alice, até 14 ratos e a moeda
  guardam/restauram os bytes sob si, na ordem inversa.
  Nada de apagar a tela toda a cada quadro.

## Regra do projeto: modo de jogo do MC-1000

- Fita principal com `zcc +mc1000 -subtype=gaming`:
  carregamento por **TLOAD**, origem `0x0100`, entrada
  `0x0200`, página de variáveis do modo de jogo em
  `0x0100`–`0x01FF`, **reinicializada** na partida (música/
  shape desligados com `0xFF`, ganchos `MC_JOB`/`MC_JOBM`
  como `RET`, placares zerados) e placar **espelhado** em
  `MC_SCOREA`/`MC_SCOREB` (pontos/10).
- IRQ de 368 Hz **própria** (só conta ticks); serviços da IRQ
  da ROM (música, shape, teclado) **não encadeados**. Entrada,
  som e desenho diretos no hardware; temporização compensada
  por dt.
- Leitura direta da matriz pelo AY-3-8910, reescrevendo o
  registrador de direção (reg7=`0x5A`: tom A+B, ruído no C,
  IOA saída, IOB entrada) a cada varredura.
- A versão BASIC (`LOAD` + `RUN`) é só reserva e **também
  exige PL48 + ROM B** (passa de 16 KB igual).

## Controles

Quem começa escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1**
(linha Y1: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).
**Não misture os modos no meio da partida.** Não há descer:
cada andar subido é compromisso, como no clássico.

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Correr esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Subir pelo vão / abrir porta / quebrar teto com poder | `Q` (ou `I`), `M` ou espaço | cima ou botão de fogo |
| Título: dificuldade | `O`/`P` (fácil/normal/difícil) | esquerda/direita |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da
máquina/DIP switches do MAME a opção **"JOYSTICK A (P1)
keyboard mapping" = On** — sem ela o joystick 1 não entra na
matriz e nenhum código do jogo consegue ligá-la de dentro.
O teclado virtual funciona independentemente.

## Como carregar (MAME4droid / emulador com PL48 + ROM B)

Arquivo principal: **`space-mouse.wav`**. Como o jogo passa
de 16 KB, o carregamento leva alguns minutos, e a máquina
precisa estar configurada com **48 KB (PL48) e a ROM B** —
na máquina base de 16 KB a fita não cabe.

1. Copie `space-mouse.wav` para a pasta de fitas do emulador
   (nome exato, sem sufixo `(1)`), ao lado do `mc1000.zip`.
2. Inicie o MC-1000 com PL48 + ROM B até o prompt `OK`.
3. Menu do MAME (**START+COIN** juntos, com a máquina
   rodando) → **File Manager → Cassette** → selecione
   `space-mouse.wav`. (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. No título, ajuste a dificuldade com `O`/`P` e comece com
   **`M`** (teclado) ou com o **fogo do joystick**.

### Se não carregar

- **Versão alternativa (BASIC):** `space-mouse-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play
  e, no prompt `OK`, digite **`RUN`**. Rebobine antes de
  qualquer nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/space-mouse.c` — fonte completo e original
  (2.262 linhas, com o motor reaproveitado dos portes
  anteriores).
- `space-mouse.bin` / `.cas` / `.wav` — principal (modo de
  jogo/TLOAD, origem `0x0100`): **20.852 / 20.863 /
  8.901.396 bytes**; BSS até `0x5274`.
- `space-mouse-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN`: **20.605 / 20.616 / 8.797.552 bytes**;
  BSS até `0x5452`.
- `space-mouse.map` / `space-mouse-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local
  do projeto do Freeway, se existir; senão, o do PATH.
  WAV com **`--fast`** declarado (pensado para emulador;
  para MC-1000 real com PL48, gerar sem `--fast`).
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico
  (pilha em `0xBFFF`, como na PL48).
- `preview.png` / `preview-title.png` — jogo (Alice, dois
  ratos e obstáculos) e título capturados nesse teste.
- `space-mouse-v1.zip` — pacote v1 (README, fonte, teste,
  prévias e fitas principal e BASIC).

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o space-mouse src/space-mouse.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o space-mouse-basic src/space-mouse.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 48 KB da PL48 e BSS abaixo de `0x8000`.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do
  AY simulada impondo a direção do reg7 (começando com a
  direção errada de propósito): **27/27 verificações** —
  vídeo CG6 CSS=0, reg7 reescrito e linhas Y0/Y1/Y4/Y5/Y7
  varridas, título nas 4 cores, `M` começando no modo teclado
  (torre 1, 5 vidas, oxigênio cheio), página do modo de jogo
  reinicializada, `P`/`O` correndo, `Q` subindo pelo primeiro
  vão e pontuando, ratos surgindo, rato caindo pelo vão do
  piso e virando na parede, moeda dando poder, soco matando
  e pontuando, poder quebrando o teto, porta barrando sem
  chave e abrindo com chave, rato pegando Alice (perde vida
  e renasce), oxigênio zerado com 1 vida encerrando o jogo,
  telhado vencendo a torre com bônus e abrindo a torre 2,
  fogo começando no modo joystick com direita e cima
  funcionando. `preview.png` e `preview-title.png` saíram
  daí.
- **Não provado pelo smoke test:** carregamento da fita,
  cores exatas, ritmo/velocidade, leitura de teclado/
  joystick e o comportamento na PL48/ROM B de verdade — é o
  teste do Marcelo. Se algo parecer errado, uma foto da tela
  ajuda a diagnosticar.

## Limitações declaradas

- Recriação original inspirada nas descrições públicas do
  clássico; as 5 torres, portas, lajes duras, tipos de rato
  e itens são desenho próprio para aproveitar os 48 KB, não
  cópia do conteúdo da versão de 32 KB do PC-6001 (que não
  foi baixada nem examinada).
- A câmera sobe **por andar** (redesenho da cena na
  transição), não é rolagem suave pixel a pixel.
- Alice não desce nem pula: subir exige estar sob o vão
  (com poder, quebra o teto onde estiver, exceto laje dura).
  Ao morrer, renasce no mesmo andar, com os ratos limpos e
  oxigênio ao menos pela metade.
- A moeda de poder cai na vertical e pousa onde o piso é
  sólido; ratos viram ao encontrá-la pousada, mas ela não
  rola nem persegue vãos.
- O WAV usa `--fast` (pensado para emulador); para um
  MC-1000 real com PL48, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade dos
  ratos e do oxigênio depois do primeiro teste real, e
  rolagem suave se o Marcelo quiser.
