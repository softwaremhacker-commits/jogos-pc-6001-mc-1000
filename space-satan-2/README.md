# SPACE SATAN 2 MC-1000

Conversão homebrew inspirada apenas no registro de catálogo do
clássico espacial do NEC PC-6001 (Space Satan 2, PC-6000 Note
No.1, ASCII, 1983, Mode 1 Page 1 — jogo espacial parte
2/continuação, descrição detalhada não localizada). Como não há
regras públicas do original, esta é uma **implementação original
de tiro espacial com identidade de "parte 2"** — setores,
inimigos e chefão próprios, sem depender do Space Satan 1 —
recriada do zero em C para o **CCE MC-1000** (z88dk, alvo
`+mc1000`). Nenhuma ROM, código, arte, mapa ou som do original
foi copiado; desenhos, regras, fases e sons são originais.
Sequência 11 do conjunto **Jogos PC 6001 - MC 1000**, pedido de
Marcelo Coelho Silva em 2026-12-18.

**Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.**

Reaproveita o motor provado dos portes anteriores (Freeway,
H.E.R.O., Pitfall!): modo de jogo do MC-1000, IRQ própria de
368 Hz só contando ticks, leitura direta da matriz pelo AY-3-8910
(reescrevendo o registrador de direção a cada varredura), modo de
entrada escolhido por quem começa, desenho incremental com
save-under sem apagar a tela toda a cada quadro, temporização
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
  2 cores): a cena pede leitura por cor — nave, demônios, tiros
  e orbes precisam se distinguir de relance. **CSS=0** (verde,
  amarelo, azul, vermelho) foi escolhido deliberadamente: azul é
  o espaço (fundo), vermelho são os demônios e o chefão, amarelo
  é a nave, os tiros e os olhos, verde é o HUD, as asas e os
  orbes. O CSS=1 (buff, ciano, magenta, laranja) foi descartado:
  tiraria o azul do espaço e o vermelho dos demônios, as duas
  cores principais da cena. Não houve dúvida real entre CG6 e
  RG6, então não foi gerada segunda imagem.
- O fundo (espaço, nebulosa, planeta distante e estrelas fixas)
  é desenhado uma vez por partida; as estrelas em rolagem, a
  nave, os inimigos, o chefão, os tiros e o orbe são apagados
  com **save-under** — os bytes da VRAM sob cada um são guardados
  antes de desenhar qualquer um e restaurados na ordem inversa.
  O banner de setor/chefão, ao expirar, redesenha o fundo uma
  única vez (com as entidades já apagadas naquele ponto do
  quadro); nada de apagar a tela toda a cada quadro.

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

- A legião voltou: você pilota o **caçador** na metade inferior
  da tela, atirando para cima, através de **4 setores**. Cada
  setor tem uma cota de inimigos (14 no setor 1, +4 por setor);
  limpar a cota chama o **chefão** daquele setor — o Satanás
  espacial, que varre o alto da tela, cospe leques de fogo e
  solta diabretes. Derrotar o chefão do setor 4 é a **vitória**
  (banner próprio) e o jogo continua em setores mais difíceis,
  sem fim.
- Três inimigos, todos originais: **diabrete** (desce ondulando,
  1 tiro, 100 pontos), **gárgula** (zigue-zague atirando, 2
  tiros, 200 pontos, do setor 2 em diante) e **disco cultista**
  (paira no alto perseguindo a sua coluna e atirando mirado, 3
  tiros, 300 pontos, do setor 3 em diante). Inimigo que escapa
  por baixo volta para a fila do setor — a cota precisa ser
  destruída, não só evitada.
- A cada 8 destruições cai um **orbe verde**: pegar sobe a arma
  (simples → dupla → **tripla** em leque, +250 pontos). Morrer
  volta a arma para simples. Chefão derrotado vale
  2.000 + 500 × setor; acerto no chefão vale 50 e a barra
  vermelha do HUD mostra a energia dele (38 pontos de vida no
  setor 1, +14 por setor).
- Começa com **3 vidas**, vida extra a cada 10.000 pontos,
  invulnerabilidade piscando ao renascer, recorde guardado
  enquanto o programa estiver ligado; telas de título e fim de
  jogo. Som AY original: tiro, tiro inimigo, impacto, explosão,
  orbe, morte, chefão e fanfarra de setor/vitória.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1** (linha Y1
da matriz: sobe=I, desce=Q, esquerda=Y, direita=1, fogo=9).

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Mover esquerda/direita | `O` / `P` (ou `Y`/`1`) | esquerda/direita (ou `Y`/`1`) |
| Subir | `Q` (ou `I`) | cima (ou `I`) |
| Descer | `A` | baixo |
| Atirar | `M` ou espaço | botão de fogo (ou `9`) |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Não misture os modos no meio da partida: no modo teclado, `Q`
sobe; no modo joystick, o mesmo ponto elétrico é o "baixo".

Se o joystick de tela do MAME4droid não responder mesmo começando
pelo fogo, confira nas configurações da máquina/DIP switches do
MAME a opção **"JOYSTICK A (P1) keyboard mapping" = On**: sem ela
o joystick 1 não entra na matriz e nenhum código do jogo consegue
ligá-la de dentro. O teclado virtual funciona independentemente.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`space-satan-2.wav`** (fita em áudio; o jogo
tem cerca de 15,5 KB, então o carregamento leva alguns minutos).

1. Copie `space-satan-2.wav` para a pasta **`MAME4droid/roms`**
   do celular (nome exato, sem sufixo `(1)`), ao lado do
   `mc1000.zip`.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina rodando) →
   **File Manager → Cassette** → selecione `space-satan-2.wav`.
   (Só estar na pasta não monta a fita.)
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta a fita — isso é esperado.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):** `space-satan-2-basic.wav`,
  monte do mesmo jeito, rebobine, digite **`LOAD`**, dê Play e,
  no prompt `OK`, digite **`RUN`**. Rebobine antes de qualquer
  nova tentativa e dê Play depois do `TLOAD`/`LOAD`.

O `.cas` é o mesmo programa para outros emuladores; no MAME,
`.wav`.

## Arquivos

- `src/space-satan-2.c` — código-fonte completo e original
  (~1.480 linhas, com o motor reaproveitado dos portes
  anteriores).
- `space-satan-2.bin` / `space-satan-2.cas` /
  `space-satan-2.wav` — principal (modo de jogo/TLOAD, origem
  `0x0100`, 15.635 bytes; BSS termina em `0x3E13`, folga de
  493 bytes até `0x3FFF` nos 16 KB da máquina base).
- `space-satan-2-basic.bin` / `.cas` / `.wav` — reserva
  `LOAD` + `RUN` (15.388 bytes).
- `space-satan-2.map` / `space-satan-2-basic.map` — símbolos do
  build (o smoke test lê as variáveis por eles).
- `build.sh` — recompila as duas versões com o z88dk local do
  projeto do Freeway (`../freeway-mc1000/tools/z88dk`), se
  existir; senão, o do PATH.
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico.
- `preview.png` / `preview-title.png` — telas do jogo (chefão do
  setor 1) e do título capturadas nesse teste.
- `space-satan-2-v1.zip` — pacote com fitas, fontes, README e
  prévias.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -Cz--audio -Cz--fast -o space-satan-2 src/space-satan-2.c
zcc +mc1000 -create-app -m -O3 -Cz--audio -Cz--fast -o space-satan-2-basic src/space-satan-2.c
```

## O que foi testado

- Compilação limpa das duas variantes; tamanhos conferidos
  contra os 16 KB da máquina base.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do AY
  simulada impondo a direção do reg7 (começando com a direção
  errada de propósito): **30/30 verificações** — vídeo CG6,
  reg7 no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1 próprio,
  título, `M` começando no modo teclado com 3 vidas/setor 1/
  arma 1, `P`/`O`/`Q`/`A` movendo a nave nas quatro direções
  (Q subindo sem cancelar), `M` atirando, inimigos nascendo,
  tiro destruindo diabrete e pontuando, arma tripla disparando
  3 tiros, limpar o setor chamando o chefão, derrotar o chefão
  avançando para o setor 2 com bônus, colisão perdendo vida e
  renascendo no centro, última vida encerrando a partida e
  recomeço pelo título, fogo começando no modo joystick com
  direita/cima/baixo/atira funcionando. `preview.png` e
  `preview-title.png` saíram daí (a prévia do jogo guarda o
  melhor quadro de uma janela, com a nave visível).
- **Não provado pelo smoke test:** carregamento da fita, cores
  exatas, ritmo/velocidade e leitura de teclado/joystick de tela
  no MAME4droid de verdade — é o teste do Marcelo. Se algo
  parecer errado, uma foto da tela ajuda a diagnosticar.

## Limitações declaradas

- **Não é um porte tela a tela**: do original só se conhece o
  registro de catálogo (jogo espacial parte 2, Mode 1 Page 1);
  setores, inimigos, chefão, regras e desenhos são uma criação
  original com identidade de continuação, sem relação de código
  ou arte com o Space Satan 1.
- A nave fica na metade inferior da tela e atira só para cima;
  não há rolagem de cenário (só estrelas em rolagem sobre fundo
  fixo), armas secundárias nem chefões diferentes por setor — o
  mesmo Satanás volta mais resistente e a legião, mais rápida e
  numerosa.
- Depois da vitória no setor 4 o jogo continua sem fim, com a
  dificuldade subindo por regra (cota, cadência, vida do
  chefão); não há final definitivo nem placar salvo em fita.
- A tela de título leva cerca de 2 segundos para desenhar por
  completo (desenho por plot/rect do motor); o movimento do jogo
  é compensado por dt a partir dos ticks de 368 Hz.
- Sem música de fundo; os efeitos são originais e simples.
- O WAV usa `--fast` (pensado para emulador); para um MC-1000
  real, gerar sem `--fast`.
- Próximos passos naturais: chefões variados por setor, ajuste
  fino de dificuldade/ritmo depois do primeiro teste real.
