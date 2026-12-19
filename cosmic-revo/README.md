# COSMIC REVO MC-1000

Conversão homebrew inspirada no clássico espacial do NEC PC-6001
(Cosmic Revo, ASCII, 1982, AX-3, Mode 1), recriada do zero em C
para o **CCE MC-1000** (z88dk, alvo `+mc1000`). Código, desenhos,
regras e sons são originais — nenhuma ROM, código, arte ou som do
original foi copiado. Sequência 08 do conjunto **Jogos PC 6001 -
MC 1000**, pedido de Marcelo Coelho Silva em 2026-12-18.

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
  2 cores): a cena pede leitura por cor — planeta, nave, inimigos
  e tiros precisam se distinguir de relance numa órbita circular.
  **CSS=0** (verde, amarelo, azul, vermelho) foi escolhido
  deliberadamente: azul é o espaço (fundo), verde é o planeta e
  o HUD, amarelo é a nave, os tiros e os continentes, vermelho
  são os inimigos e os avisos de gravidade/escape. O CSS=1
  (buff, ciano, magenta, laranja) foi descartado: o espaço
  ficaria magenta ou buff e não haveria azul nem verde, as duas
  cores principais da cena. Não houve dúvida real entre CG6 e
  RG6, então não foi gerada segunda imagem.
- O fundo (espaço, estrelas, planeta central com atmosfera e
  anéis-guia de órbita) é desenhado uma vez. A cada quadro só as
  entidades são apagadas e redesenhadas, com **save-under** (os
  bytes da VRAM sob cada sprite são guardados antes de desenhar
  qualquer um e restaurados na ordem inversa ao apagar) — nada
  de apagar a tela toda a cada quadro. O banner de onda também
  guarda e restaura a região sob ele.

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

- **A nave orbita um planeta central** no sentido horário, numa
  órbita circular de raio variável. **Os inimigos orbitam no
  sentido contrário**, em faixas de raio diferentes e com leve
  ondulação radial — o encontro é sempre de frente, rápido.
- **Gravidade simples**: a órbita de equilíbrio cresce com a
  velocidade angular da nave. Acelerar (queima prograda) faz a
  órbita **subir**; frear (queima retrógrada) faz a gravidade
  puxar a nave **para o planeta**. Empuxo radial para fora e
  para dentro corrige a trajetória na hora, mas a órbita volta
  para o equilíbrio da velocidade atual. A barra **VEL** do HUD
  mostra a velocidade, com a marca da órbita estável inicial.
- **Cair no planeta** (raio mínimo) ou **escapar da órbita**
  (raio máximo) perde uma vida, assim como colidir com um
  inimigo ou ser atingido. Avisos **GRAVIDADE!** e
  **ESCAPANDO!** aparecem no rodapé perto dos limites. Ao
  renascer, a nave volta à órbita estável com invulnerabilidade
  temporária piscando.
- **O tiro é radial, para fora**: para acertar um inimigo, a
  nave precisa estar por dentro da órbita dele e alinhada no
  ângulo — ou seja, pilotar a órbita faz parte da mira. Inimigo
  destruído vale **150 pontos** (blindado, de núcleo verde a
  partir da onda 3, leva dois tiros e o primeiro vale 50).
- **Ondas** cada vez maiores, mais povoadas e com inimigos mais
  rápidos: limpar a onda dá **500 pontos** de bônus. A partir da
  **onda 2**, os inimigos **atiram para dentro** quando estão
  alinhados por fora da nave. Vida extra a cada 10.000 pontos;
  começa com 3 vidas. Recorde guardado enquanto o programa
  estiver ligado; telas de título e fim de jogo.
- Som AY original: tiro, tiro inimigo, impacto, explosão, morte,
  bônus e fanfarra de onda.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Acelerar — órbita sobe | `P` (ou `1`) | direita (ou `1`) |
| Frear — gravidade puxa p/ baixo | `O` (ou `Y`) | esquerda (ou `Y`) |
| Empuxo para fora | `Q` (ou `I`) | cima (ou `I`) |
| Empuxo para dentro | `A` | baixo |
| Atirar (radial, para fora) | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
afasta do planeta; no modo joystick, o mesmo ponto elétrico é o
"baixo" (aproxima).

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`cosmic-revo.wav`** (fita em áudio; o jogo
tem cerca de 15 KB, então o carregamento leva alguns minutos).

1. Copie `cosmic-revo.wav` para a pasta **`MAME4droid/roms`** do
   celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `cosmic-revo.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `cosmic-revo-basic.wav`, monte
  do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer nova
  tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/cosmic-revo.c` — código-fonte completo e original
  (~1.440 linhas, com o motor reaproveitado dos portes
  anteriores).
- `cosmic-revo.bin` / `cosmic-revo.cas` / `cosmic-revo.wav` —
  principal (modo de jogo/TLOAD, origem `0x0100`, 15.486 bytes;
  BSS termina em `0x3D7E`, folga de 641 bytes até `0x3FFF` nos
  16 KB da máquina base).
- `cosmic-revo-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (15.239 bytes).
- `cosmic-revo.map` / `cosmic-revo-basic.map` — símbolos do build
  (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo e do
  título capturadas nesse teste.
- `cosmic-revo-v1.zip` — pacote completo da versão 1.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o cosmic-revo src/cosmic-revo.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o cosmic-revo-basic src/cosmic-revo.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **29/29 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com 3 vidas/onda 1/
  órbita estável, nave orbitando no sentido horário, inimigos
  nascendo e orbitando no sentido contrário, `P` acelerando e a
  órbita subindo, `O` freando e a gravidade puxando para baixo,
  `Q` afastando, `A` aproximando, `M` atirando, tiro radial
  destruindo inimigo e pontuando, limpar a onda avançando com
  bônus, cair no planeta e escapar da órbita perdendo vida e
  renascendo em órbita estável, fogo começando no modo joystick
  com acelera/afasta/aproxima/atira funcionando.
  `preview.png` e `preview-title.png` saíram daí (a prévia do
  jogo guarda o melhor quadro de uma janela).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- A gravidade é um modelo simples e estável (órbita de
  equilíbrio conforme a velocidade angular, com amortecimento),
  não uma simulação newtoniana de dois corpos: não há órbitas
  elípticas livres nem assistência gravitacional.
- O tiro sai sempre radialmente para fora; não há tiro para
  dentro nem na direção do voo — inimigo por dentro da nave só
  é atingível descendo a órbita para dentro da dele.
- Inimigos atiram só a partir da onda 2, para dentro e quando
  alinhados; não há tiros teleguiados nem inimigos que mudem de
  faixa de órbita de forma agressiva (só a ondulação radial).
- A tela de título leva cerca de 2 segundos para desenhar por
  completo (desenho por plot/rect do motor); o jogo em si roda
  a ~30 quadros/s compensados por dt.
- Sem música de fundo; os efeitos são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade/gravidade
  depois do primeiro teste real e, se fizer sentido, tiro
  tangencial como arma alternativa.
