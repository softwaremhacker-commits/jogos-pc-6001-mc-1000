# Catálogo — PC 6001 - PL48 + MC 1000

**Preparado por Marcelo Coelho Silva**
Levantamento de 18/12/2026. Conjunto complementar ao de 16 KB
(`~/workspace/your_files/catalogo-pc6001-candidatos.md`): aqui entram os jogos
do **NEC PC-6001 original** que necessitam **mais de 16 KB de RAM** e que, por
isso, só fazem sentido no MC-1000 com a **PL48 + ROM B** (48 KB). **Placar em 18/12/2026: 28 títulos convertidos em 29 pastas** (os
27 candidatos prováveis abaixo mais o Pyramid, sequências 01 a 07,
smoke tests verdes), prontos localmente para a publicação
escalonada da noite; nada publicado ainda. O Lode Runner tem
**duas versões** por decisão de Marcelo em 2026-12-18: a CG6
colorida (grade 16×14) e a variante RG6/HGR de grade larga
32×14 monocromática (`lode-runner-rg6/`), com 16 fases próprias
validadas por BFS — o mock que embasou a decisão saiu dos anexos
da Release, substituído pelos previews reais da variante.

## Critério

Entram jogos do **PC-6001 original** que:

1. exijam **32 KB de RAM** — **Mode 2** (N60-BASIC 32K) ou **Mode 4**
   (N60 Extended BASIC 32K, que no original exige ainda o cartucho Extended
   BASIC; na conversão isso é só registro de origem, não requisito do MC-1000);
   homebrew/ONION/Inufuto com marca explícita `RAM32K`/`PC-6001(32K)` contam
   igual. Page 1–4 é reserva de páginas gráficas, não RAM total;
2. **não** dependam crucialmente do “entorno turbo” do VDP: atributos por
   célula misturando modos/cores de forma essencial, fonte externa/CG ROM
   indispensável, modos obscuros do 6847, cor de artefato NTSC essencial ou
   troca de modo no meio da linha;
3. tenham texto em inglês/ASCII ou kana em quantidade pequena e traduzível.
   Adventure textual extenso em kana fica fora.

**mkII/SR segue fora** (Mode 5/6), mesmo quando o título também existe no
original com expansão — vale a versão do original. **Portopia e AX-5 seguem
fora** por cor de artefato crucial (e texto, no caso de Portopia).

Correspondência prática de vídeo com o MC-1000, como no conjunto de 16 KB:
SCREEN 3 128×192/4 cores → CG6; SCREEN 4 256×192/2 cores → RG6/HGR;
SCREEN 2 semigráfico 64×48 → GR redesenhado; SCREEN 1 texto 32×16 → texto
ASCII redesenhável. **Nenhum `SCREEN` é afirmado sem tela ou fonte**; onde
falta, está “a conferir” — e isso vale para praticamente todos os títulos
abaixo: “passa” aqui é **provável** (RAM de 32 KB provada, gênero de
ação/puzzle/tabuleiro com texto mínimo provável, nenhum sinal contrário de
vídeo/idioma localizado), não confirmado tela a tela.

## Placar

- **27 candidatos prováveis que passam**, em 7 sequências de 4 (a última com 3,
  aguardando o 4º sair da seção “a conferir”):
  - 16 comerciais/AX/ONION/homebrew de época ou cartucho;
  - 9 do Inufuto com versão PC-6001 de 32 KB (os 8 já levantados no catálogo
    de 16 KB + Ascend, conferido agora na página oficial do autor);
  - mais 2 de título-gênero (3D Flight Simulator e Moon Raiders) fechando a
    sequência 05 — ver contagem detalhada nas sequências.
- **Cerca de 25 a conferir** com RAM de 32 KB provada mas gênero, vídeo ou
  volume de texto sem fonte suficiente (Trick Boy, Led Zone, Star Destroyer,
  Pyramid/Pyramid II, Magnetic Field, sub-jogos AX-9/AX-10, entre outros),
  mais os de RAM ainda desconhecida herdados do catálogo de 16 KB.
- **Fora mantidos:** Portopia, AX-5 (Orion/Olion + Quest), Eformn, adventures
  textuais em kana (Cyber Village, ONION HOUSE/Circumference, Mystery House
  I/II, Holy Sword, Genma Taisen, Ougon no Haka, Earthbound), versões
  mkII/SR e utilitários.

Leitura honesta: a base é a mesma do catálogo de 16 KB — lista de software do
MAME (`pc6001_cass`, campo Mode/Page), Neo Kobe, página do autor da ONION e
página oficial do Inufuto — reaproveitando os excluídos por Mode 2/4 já
levantados e conferindo cada um contra as ressalvas de vídeo/idioma. Onde a
base dizia apenas “RAM acima do limite, vídeo não decisivo”, o título só
promove a provável se o gênero for conhecido ou legível do título/editora sem
sinal contrário; senão vai para “a conferir”, mesmo sendo famoso. Uma leva de
buscas web falhou no meio do levantamento (erro local da ferramenta, sem
repetição), o que deixou Trick Boy, Led Zone e Star Destroyer sem fonte de
gênero nesta rodada — estão no topo da seção “a conferir”, não promovidos por
presunção.

---

## Sequências sugeridas (ordem de prioridade)

Critério da ordem: primeiro os comerciais famosos de tela fixa/ação com texto
mínimo, depois AX/ONION, depois tabuleiro/misc, e o Inufuto (limpo, mas
homebrew posterior e multiplataforma) por último.

### Sequência 01 — os clássicos

| # | Título | Ano/editora | RAM | Descrição | Vídeo/texto |
|---|---|---|---|---|---|
| 1 | **Door Door** | 1983, Enix (Koichi Nakamura) | Mode 2, Page 2 | Puzzle-plataforma de tela única: Chun prende alienígenas atrás de portas deslizantes; versão PC-6001 com 40 fases | a conferir; texto mínimo provável |
| 2 | **Lode Runner** | 1984, System Soft | Mode 2, Page 2 | Puzzle-plataforma: coletar o ouro cavando buracos para prender guardas; telas do PC-6001 documentadas no MobyGames | a conferir; texto mínimo. Nota: algumas listas citam “PC-6001mkII”, mas o registro MAME `pc6001_cass` é do original com expansão (Mode 2) — é essa versão que vale |
| 3 | **Tiny Xevious** | 1984, Dempa Shinbunsha (DP-1021) | Mode 4, Page 2 (Extended BASIC) | Xevious simplificado para o PC-6001, tiro vertical com alvos aéreos e terrestres; não confundir com Tiny Xevious II, de mkII | a conferir; texto mínimo provável |
| 4 | **Eggy** | 1984, Bothtec | Mode 2, Page 1 | Ação (classificação do MobyGames) | a conferir; texto mínimo provável |

### Sequência 02 — AX e ONION

| # | Título | Ano/editora | RAM | Descrição | Vídeo/texto |
|---|---|---|---|---|---|
| 5 | **Galaxy Mission** (AX-8) | 1984, ASCII | Mode 2, Page 1; no original exige cartucho ROM & RAM (PC-6006) | Tiro espacial de 8 direções, próximo de Space Fury, em Part 1/2; contado como um item | a conferir; título ASCII, texto a conferir |
| 6 | **Powered Knight** (AX-6) | 1982, ASCII (Junpei Ryotsu) | Mode 2, Page 1 — a exceção de RAM dentro do AX-6 | Ação/aventura do AX-6; não confundir com o “Power Knight” avulso de identidade não provada | a conferir |
| 7 | **Take Over** | 1984, MA soft/ONION soft | RAM32K, Page 2 | Ação/história em busca do Dark Star Diamond | a conferir; título inglês |
| 8 | **Runner** | 1983, ONION software | RAM32K, Page 2 | O personagem corre sem parar; ajustar direção/raio e destruir inimigos/objetos | a conferir; título inglês |

### Sequência 03 — ação comercial e ONION

| # | Título | Ano/editora | RAM | Descrição | Vídeo/texto |
|---|---|---|---|---|---|
| 9 | **Slender Island** | 1983, ONION software/Pax Softnica | Mode 2, Page 2 (= RAM32K Page 2 na página do autor) | Derrubar esquadrões sobre a ilha, com inércia difícil | a conferir; título inglês |
| 10 | **3D Asteroid Fire** | T&E Soft | Mode 2, Page 4 | Tiro espacial 3D, pelo título | a conferir |
| 11 | **Space Enemy** (avulso) | ASCII | Mode 4, Page 3 (Extended BASIC) | Tiro espacial; **não** é o Space Enemy do AX-6, que é Mode 1 e pertence ao conjunto de 16 KB | a conferir |
| 12 | **Boxing** | System Soft | Mode 2, Page 3 | Boxe, pelo título | a conferir; texto mínimo provável |

### Sequência 04 — tabuleiro e misc

| # | Título | Ano/editora | RAM | Descrição | Vídeo/texto |
|---|---|---|---|---|---|
| 13 | **Backgammon** | Tecno Soft | Mode 2, Page 2 | Gamão | a conferir; números/texto mínimo provável |
| 14 | **Break Through** | Compac (1985 na lista da série) | Mode 2, Page 2 | Ação, pelo título; não confundir com Break Through II, de mkIISR | a conferir |
| 15 | **Space Mouse** | Wonder Soft | Mode 2, Page 2 | Ação, pelo título | a conferir |
| 16 | **Super Ball** | homebrew | Mode 2, Page 2 | Ação com bola, pelo título; registro de homebrew no MAME | a conferir |

### Sequência 05 — simulador, cartucho homebrew e início do Inufuto

| # | Título | Ano/editora | RAM | Descrição | Vídeo/texto |
|---|---|---|---|---|---|
| 17 | **3D Flight Simulator** (AX-9) | 1984, ASCII | Mode 2, Page 1 | Simulador de voo 3D, pelo título | a conferir; instrumentos/texto a conferir |
| 18 | **Moon Raiders** | 2010, homebrew (cartucho) | RAM=32k na fonte de colecionadores | Ação espacial, pelo título; cartucho da linha PC-6001A | a conferir; texto em inglês presumido |
| 19 | **Neuras** | Inufuto | PC-6001(32K), Page 2 | Puzzle de cartas: pegar, arremessar e alinhar cartas de mesmo número para apagá-las | a conferir; texto mínimo |
| 20 | **Ruptus** | Inufuto | PC-6001(32K) | Destruir todas as bases inimigas (tipo Bosconian); barreiras caem ao destruir uma das pontas | a conferir; texto mínimo |

### Sequência 06 — Inufuto

| # | Título | RAM | Descrição | Vídeo/texto |
|---|---|---|---|---|
| 21 | **Battlot** | PC-6001(32K) | Destruir a base inimiga sem perder a própria 3 vezes (tipo Wizard of Wor) | a conferir; texto mínimo |
| 22 | **Cavit** | PC-6001(32K) | Coletar todos os baús, derrubando pedras nos monstros (tipo Dig Dug/Boulder Dash) | a conferir; texto mínimo |
| 23 | **Impetus** | PC-6001(32K) | Tiro vertical | a conferir; texto mínimo |
| 24 | **Bootskell** | PC-6001(32K) | Empurrar blocos contra monstros, que também empurram de volta (tipo Pengo) | a conferir; texto mínimo |

### Sequência 07 — Inufuto (incompleta: 3 de 4)

| # | Título | RAM | Descrição | Vídeo/texto |
|---|---|---|---|---|
| 25 | **Aerial** | PC-6001 32K (2 páginas; em 16K para após o loader) | Biplano tipo Scramble/Sopwith | a conferir; texto mínimo |
| 26 | **Lift** | PC-6001 32K (idem) | Plataforma com elevadores: pegar todas as bandeiras evitando monstros | a conferir; texto mínimo |
| 27 | **Ascend** | PC-6001 fita 32K, Page 2 (página oficial do autor, conferida nesta rodada) | Subir ao topo evitando monstros; pular empurrando blocos para prendê-los | a conferir; texto mínimo |

O 4º lugar da sequência 07 fica reservado ao primeiro título promovido da
seção “a conferir” — candidatos naturais: Trick Boy, Led Zone ou Star
Destroyer, se a conferência de gênero/tela confirmar ação com texto mínimo e
sem truque de VDP.

---

## A conferir

RAM de 32 KB provada, mas falta fonte de gênero, tela ou volume de texto para
promover sem presunção. Ordem: prioridade de conferência.

| Título | RAM | O que falta / sinal |
|---|---|---|
| **Trick Boy** (T&E Soft) | Mode 2, Page 2 | Gênero/tela sem fonte nesta rodada (busca falhou); conferir primeiro |
| **Led Zone** (T&E Soft, TE-24, 1983) | Mode 2, Page 3 | Idem; existe também versão mkII, que segue fora — vale a do original |
| **Star Destroyer** (T&E Soft) | Mode 2, Page 3 | Idem |
| **Pyramid** (Magic Soft) | Mode 2, Page 1 | Relato de colecionador cita “uso extremamente criativo de cor” em Pyramid, Magnetic Fields e Door Door — conferir se é atributo por célula essencial ou só paleta |
| **Pyramid II** (T&E Soft) | Mode 4, Page 3 | Idem, mais Extended BASIC de origem; níveis do usuário por fita são opcionais |
| **Magnetic Field** (Enix, E-G045, 1983) | Mode 2, Page 2 | Ação segundo o MobyGames, mas com o mesmo sinal de cor criativa acima |
| **Bounder Robo** (AX-9) | Mode 2, Page 1 | Gênero/tela não localizados |
| **Blue Sky** (AX-9) | Mode 2, Page 2 | Gênero/tela não localizados (a Demonstration do AX-9 não é jogo e não conta) |
| **Outlaw** (AX-10, 1985) | Mode 2, Page 1 | Gênero/tela não localizados |
| **The Seven Bibles** (AX-10) | Mode 2, Page 1 | Gênero/texto não localizados; título sugere risco de texto |
| **Pop Hand** (AX-10) | Mode 2, Page 2 | Gênero/tela não localizados |
| **Risuning** (AX-10) | Mode 2, Page 2 | Gênero/tela não localizados |
| **Battle Field** (ASCII) | Mode 2, Page 2 | Gênero/texto não localizados; estratégia com kana é risco a afastar |
| **Zunou 4989** (Enix) | Mode 2, Page 2 | Modo de construção com salvar/carregar opcional; volume de texto a conferir (há versão mkII, fora) |
| **Ultra Yonin Mahjong** (Tsukumo) | Mode 2, Page 1 | Mahjong para 4: regras/texto e leitura das pedras a conferir; prioridade baixa |
| **Miyuki the Shoubushi** (Pax Softonica) | Mode 2, Page 3 | Gênero/texto não localizados; título romanizado sugere texto japonês |
| **Nana-chan no Kinjirareta Asobi** (Pax Softonica) | Mode 2, Page 1 | Idem (há versão mkII, fora) |
| **Raita no Growing Up** (Enix) | Mode 2, Page 2 | Gênero/texto não localizados |
| **The Amazon** (Image Soft) | Mode 2, Page 3 | Gênero não confirmado na base; se for adventure textual, cai para “fora” |
| **UFO vs YOU** (ONION, 1982) | RAM32K, Page 2 | Tiro simples, mas o autor avisa gradiente no PC-6001 original por “configuração estranha do chip”, ausente no emulador — conferir se é enfeite ou dependência de VDP antes de promover |

RAM ainda desconhecida (herdados do catálogo de 16 KB; podem cair em qualquer
um dos dois conjuntos, ou fora por mkII): **Love Match Tennis** e **Napoleon**
(Enix, 1983), **Power Knight avulso** (se for o Powered Knight do AX-6, entra
aqui na sequência 02; identidade não provada), **Block** e **Head On avulso**
(itens TOSEC anunciados no MAME 0.284, sem Mode confiável), e o pool comercial
de cerca de 55 títulos de 1981–1984 sem evidência pública de RAM listado na
Parte I, seção 3 do catálogo de 16 KB — não repetido aqui.

Inufuto posterior aos 8 clássicos: a página oficial lista ainda Cacorm,
Guntus, Cracky, Hopman, Yewdow, AntiAir, Osotos, Mieyen, Mazy 2, Svellas,
Awass, SwordWork e Uchotos, entre outros. Só **Ascend** foi conferido título
a título nesta rodada (fita PC-6001 32K, Page 2) e entrou na sequência 07; os
demais ficam a conferir na página de cada um antes de contar — o padrão do
autor é fita de 32K no PC-6001, mas padrão não é prova.

---

## Seguem fora, e por quê

| Título | RAM | Motivo |
|---|---|---|
| **Portopia Renzoku Satsujin Jiken** (Enix) | Mode 2, Page 1 | Adventure extenso em kana **e** cor de artefato NTSC no SCREEN 4 — fora por todos os critérios, como determinado |
| **AX-5 — Orion/Olion + Quest** (ASCII, 1982) | Mode 2, Page 2 / Page 1 | Explora borrão/cor de artefato no SCREEN 4 (branco/preto/vermelho/azul) — fora como determinado, mesmo com a PL48 |
| **Eformn** (System Soft) | Mode 2, Page 1 | Troca o modo gráfico **no meio da linha** de varredura, com problemas no PC-6001 comum (nota do MAME) — dependência crucial do VDP |
| **Cyber Village** (ONION, 1984) | RAM32K, Page 2 | Adventure de comandos digitados, texto extenso |
| **ONION HOUSE / Circumference** (ONION/MIA, 1983) | RAM32K, Page 2 | Adventure semitempo real com comandos e ação, texto extenso |
| **Mystery House I e II** (Micro Cabin) | Mode 2, Page 2 | Adventure com barreira de idioma registrada no MAME (lista de palavras pela tecla HELP) |
| **Holy Sword** (Xtal Soft) | Mode 2, Page 2 | Barreira de idioma registrada no MAME |
| **Genma Taisen** (PonyCa) | Mode 2, Page 2 | Barreira de idioma registrada no MAME |
| **Ougon no Haka** (Magical Zoo) | Mode 2, Page 3 | Barreira de idioma registrada no MAME |
| **Earthbound** (Xtal Soft, NEXA-13014, 1983) | Mode 2, Page 2 | Adventure japonês de 1983 (sem relação com o EarthBound da Nintendo); texto extenso provável — fora salvo prova de tradução/pouco texto |
| **Versões mkII/SR** (Mode 5/6) | 64 KB+ | Fora como determinado: ex. Door Door mkII, Nuts & Milk (mkII), Tiny Xevious II, Led Zone/Nana-chan/Zunou 4989 nas versões mkII, Hudson S2-xxxx, Dempa DP-31xxxx de mkII, Nausicaä: Kiki Ippatsu |
| **Sea Bomber** (cartucho EUA) | — | Classificado com mínimo mkII/PC-6601; provável exclusão até prova contrária |
| **Utilitários** | — | Electric Pencil (RAM=32k), Micro-Painter, Music Editor, Touch Panel, Video Calc: não são jogos |

Nota de fronteira: os adventures acima só voltariam à mesa como caso
separado, com tradução completa localizada — nenhum tem tradução localizada
nesta base. The Curse of Crowley Manor, adventure em inglês de 16 KB, pertence
ao conjunto de 16 KB, não a este.

---

## Fontes

Base obrigatória reaproveitada (Mode/Page, ONION, Inufuto clássico, sinais de
vídeo/idioma):

- `~/workspace/your_files/catalogo-pc6001-candidatos.md` (Partes I–III)
- `~/workspace/projects/pc6001-catalogo/pesquisa/comerciais.md`,
  `ax-onion-revista.md` e `exclusoes-conferencia.md`

Fontes da base, citadas lá: lista de software do MAME `hash/pc6001_cass.xml`
(Mode 1 = 16K, Mode 2 = 32K, Mode 3 = Extended 16K, Mode 4 = Extended 32K,
Mode 5/6 = mkII/SR; Page = resposta ao “How Many Pages?”), Neo Kobe
(https://archive.org/details/Neo_Kobe_NEC_PC-6001_2016-02-25), página do autor
da ONION (https://onitama.tv/pc60page/), página oficial do Inufuto
(http://inufuto.web.fc2.com/8bit/) e entrevista da série AX
(https://www.gamedeveloper.com/business/history-of-japanese-computer-games).

Conferências web desta rodada (18/12/2026):

- Door Door: puzzle-plataforma de tela única, Chun prende alienígenas atrás de
  portas; versão PC-6001 com 40 fases —
  http://www.staroceans.org/wiki/A/Door_Door e
  https://dvdtranslations.eludevisibility.org/door_door/Door_Door_FAQ_v1_1.txt
- Lode Runner: telas da versão PC-6001 documentadas —
  https://www.mobygames.com/game/243/lode-runner/screenshots/
- Tiny Xevious: edição PC-6001 simplificada do Xevious, Dempa —
  https://www.mobygames.com/game/11460/xevious/
- Eggy e Magnetic Field: gênero “Action” na lista PC-6001 do MobyGames —
  https://www.Mobygames.com/platform/pc-6001/page:1/
- Galaxy Mission (AX-8, 1984): tiro de 8 direções próximo de Space Fury;
  anúncio de usado confirma que no PC-6001 exige cartucho ROM & RAM PC-6006 —
  https://hg101.kontek.net/spacewar/spacewar8.htm e
  https://www.suruga-ya.com/en/product/153000512
- AX-8/AX-9/AX-10, Led Zone (TE-24, 1983), Tiny Xevious (DP-1021, 1984):
  Arcade-History, tipo “NEC PC-6001 Series cass.” (mistura a série; não prova
  RAM sozinho)
- Inufuto: descrições e padrão multiplataforma (Aerial = Scramble, Battlot =
  Wizard of Wor, Bootskell = Pengo, Cavit = Dig Dug, Impetus = tiro vertical,
  Lift = plataforma, Neuras = puzzle, Ruptus = Bosconian) —
  https://www.madrigaldesign.it/creativemu/news_archive.php?id=2024 ;
  Ascend conferido na página oficial: PC-6001 fita 32K, Page 2 —
  http://inufuto.web.fc2.com/8bit/ascend ; Neuras idem, PC-6001(32K) —
  http://inufuto.web.fc2.com/8bit/neuras
- Moon Raiders: homebrew de 2010, RAM=32k, e o relato de “uso extremamente
  criativo de cor” em Magnetic Fields/Pyramid/Door Door —
  https://forum.vcfed.org/index.php?threads/who-knows-something-about-the-old-nec-pc-6001a-around-here.59461/page-2
- Earthbound (Xtal Soft): adventure de 1983, sem relação com o da Nintendo —
  https://darx.net/platforms/nec-pc-6000-series e
  https://en.wikipedia.org/wiki/List_of_Xtalsoft_games

Lacuna registrada: uma leva de buscas (Trick Boy/Eggy, Led Zone/Star
Destroyer, Pyramid, ONION, adventures) falhou por erro local da ferramenta de
busca e não foi repetida; os títulos afetados ficaram em “a conferir” ou
apoiados só na base, conforme indicado em cada linha.

## Atualização de publicação (18/12/2026, 23h09)

Fontes publicadas no repositório público
https://github.com/softwaremhacker-commits/pc-6001-pl48-mc-1000
(29 pastas, commit `e4f2f725e648ba6e2a8730ccf199b8612e8f002f`).
Release v1.0 com os 203 anexos ainda pendente: a sessão do
GitHub neste navegador caiu e nenhuma tentativa de login foi
feita; aguardando Marcelo restabelecer/aprovar a sessão uma
única vez. Placar: 28 títulos em 29 pastas, fontes no ar,
anexos aguardando a Release.
