# Shut the Box — MC-1000

Sequência 09 do conjunto **Jogos PC 6001 - MC 1000**.
Preparado pelo Dr. Marcelo Coelho Silva, advogado OAB-ES 28266.

Recriação original, escrita do zero em C (z88dk, alvo `+mc1000`), das
regras clássicas do jogo de dados Shut the Box (referência: AX-4,
ASCII, 1982, PC-6001 Mode 1). Nenhum código, gráfico ou som do
original foi copiado; desenhos e sons são originais, feitos para o
hardware do MC-1000.

## Como jogar

- Nove peças numeradas de 1 a 9 começam abertas.
- Role os dados e feche peças abertas cuja soma iguale o total dos
  dados (uma peça só ou várias). Repita: rolar, fechar.
- Quando a soma das peças abertas é 6 ou menos, rola-se **um dado só**.
- Se nenhuma combinação das peças abertas soma o total, a rodada
  termina e os pontos da rodada são a soma das peças que ficaram
  abertas. Fechar todas é "shut the box": zero ponto.
- Partida de **5 rodadas**; vence o menor total. O melhor total da
  sessão fica na tela de título e no HUD.
- A tela mostra SOMA (dados), MARCADO (soma selecionada) e FALTA.

## Controles

Quem começa escolhe o modo: **M/espaço** = teclado, **fogo** =
joystick (não misture no meio da partida).

| Ação | Teclado | Joystick |
|---|---|---|
| Mover o cursor | O / P | esquerda / direita |
| Marcar/desmarcar peça | M | fogo |
| Rolar os dados / confirmar fechamento | ESPAÇO | cima |
| Limpar a seleção | A | baixo |

## Vídeo

**RG6/HGR 256×192, 2 cores** (branco sobre preto, CSS=1, porta
0x80 = 0x9E, VRAM em 0x8000). O original rodava em SCREEN 4 do
PC-6001 (256×192 monocromático, cor de artefato não crucial), então
o RG6 é a homenagem fiel: mesma resolução e peças/dados legíveis.
O CG6 (128×192, 4 cores) daria cor, mas cortaria a largura das nove
peças pela metade — sem dúvida real, vai só a versão RG6 (uma imagem
de título e uma de partida nas previews).

## Como carregar

Principal (modo de jogo): copie `shut-the-box.wav` para a pasta
`roms` ao lado do `mc1000.zip`, ligue a máquina até o prompt BASIC,
monte e rebobine a fita (Gerenciador de Arquivos → Cassette), digite
`TLOAD` e aperte Play no Controle da Fita. A tela fica parada depois
do `TLOAD` enquanto a máquina escuta — é esperado.

Alternativa BASIC: monte `shut-the-box-basic.wav`, digite `LOAD`,
Play, depois `RUN` (rebobine antes de tentar de novo).

## Arquivos

- `shut-the-box.wav` / `.cas` — fita principal, modo de jogo (TLOAD)
- `shut-the-box-basic.wav` / `.cas` — fita BASIC (LOAD + RUN)
- `src/shut-the-box.c` — fonte original
- `build.sh` — recompila as duas fitas (z88dk local do Freeway)
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico
- `preview-title.png`, `preview.png` — título e partida (do smoke)
- `shut-the-box-v1.zip` — pacote com tudo acima

## Limites

- Um jogador, partida fixa de 5 rodadas, sem apostas nem adversário.
- Regra do dado único: soma aberta ≤ 6 (variante clássica).
- Melhor total só da sessão (não grava em fita).
- O smoke test (30/30) prova lógica, entrada, vídeo RG6 e o modo de
  jogo num emulador Z80 genérico; **não** prova carga por fita, cores
  exatas nem leitura de teclado no MAME4droid/hardware — isso só o
  teste no aparelho confirma. As fitas usam `--fast` (emulador); para
  hardware real, recompilar sem `-Cz--fast`.
