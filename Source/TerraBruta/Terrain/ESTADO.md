# Terreno: estado (grãos)

Etapas 1 e 2 FEITAS (`TerrainGrains.h`, `TerraGrains.{h,cpp}`, `TerraGrainScene.{h,cpp}`, `Tests/test_grains.cpp`; espelho `ue_grains`).
Etapa 3:
A. [x] tamanhos por solo  [x] cores pela M_Clod (fórmula de palette.py)  [x] monte despejado 0,63-0,67 m assente (colunas 0,97)
   [x] fusão sem salto  [x] desenho 0,5-1,9 ms na game thread  [x] limite 15 000 grãos (10 threads), 8 100 (4), 2 400 (1)
   [x] imagens e tabela com/sem grãos com os materiais finais
B. [x] `ToolSurfaces.h`, `GrainTools.cpp`  [x] docs/ARQUITETURA.md  [x] chamadas nos veículos (agente dos veículos)
C. [x] forças só do modelo do solo, massa conservada; `vehicle` e `grain_vehicle` passam sem alterar verificações
   Diferenças com grãos (6 posições): escavadora +2 % de volume; o bulldozer leva mais terra (4,3 em vez de 3,2 m3) e
   anda 18 % (corte 28 cm) a 35 % (10 cm) mais devagar; nivelamento automático 7 mm em vez de 1 mm.
Pontos fracos: talude já fundido mais claro/alaranjado do que os grãos; monte mais baixo do que nas colunas; vala 18 % menos funda
   (dispersão ±20 % nos dois modos); 3-5 ms a mais na game thread; tempos ainda não medidos com máquinas a trabalhar.

## Ronda 4 (25/12): grains por omissao
1. [x] Poeira: so fiapos finos junto do jacto, conforme secura e caudal (nada acima de 0,35 de humidade); pouca onde os graos caem.
2. [x] `terra.Grains` = 1 por omissao; `-TerraNoGrains` desliga. Suites terrain, grains, vehicle e grain_vehicle passam.
3. [x] Rastos: cor da paleta e so em chao plano (`PrintTint`, `LiesFlat`); vistos na relva e em terra solta, sem rede palida.
4. [x] Monte: funde-se inteiro quando a superficie para (`MergeHeaps`) e guarda a forma. Com muito volume os graos novos sao
   maiores (`RunStreams`), e o jacto recua quando o monte chega a boca. 12 m3 no nucleo: 1,6 m em todos os solos (era 1,14),
   tambem com 4 threads. Ao fundir a superficie mexe no maximo 2,5 cm por imagem (`Fresh` em TerrainCollapse.cpp).
   Ao fundir, cada coluna fica com a compactacao (max. 0,6) que da a altura dos graos vistos (`crest`, `kPacked`): antes o
   monte inchava ate 16 cm e tapava os torroes. Os graos assentes sobem logo com o chao (`Sink`).
   O que toca numa ferramenta, ou tem uma chapa por baixo (balde, caixa), fica solto.
5. [x] Game thread: limites dados (`UTerraGrainMesh`), graos assentes tratados em segundo plano (`Settle`/`Sink`).
   A mais com graos: 0,9 / 1,4 / 1,4 / 1,3 / 0,1 ms (era 1,8 / 4,6 / 4,9 / 4,7 / 4,1). Corridas t4_off, t4_on, t4_off2, t4_on2.
   Medido de novo com o nucleo final, mas com o PC carregado (outros agentes): 2,1 / 2,3 / 1,6 / 1,0 / 0,1 ms (media de 2 pares).
   Falta repetir com o PC livre: ao empurrar e recuar pode passar de 1,5 ms.
6. [x] Argila molhada: torroes irregulares, amolgados e rasgados, acetinados (M_Clod: `STICKY`, `LUMP`, raio do torrao em UV0.x); cor inalterada, por
   isso o bloco "placed loose soil" do M_Terrain fica igual. Ver com `-TerraGrainShots=<pasta> -TerraGrainSoils`.
   Para integrar: correr build_terrain.py (o M_Clod mudou) e compilar.
A verificacao "gentler than repose" de test_grains.cpp mede agora tambem a terra ja fundida; o limite e o mesmo.

## Ronda 5 (25/12): zonas de escavacao
Trabalho no espelho %TEMP%\terra\dev (copia do projecto); copiar so quando testado.
1. [x] Nucleo: agua do solo por coluna (ground, do gerador), pedras inteiras (stony), TerrainGen com 7 zonas, versao 3 do gerador.
2. [x] Tests/test_areas.cpp (4 partes)  3. [x] Materiais, relva, mapa, textos  4. [x] Imagens (-TerraAreaShots); tempos de geracao e de imagem antes/depois NAO medidos (PC partilhado)  5. [x] Copiado para o projecto a 26/12; falta refazer os materiais em ue_main (build_terrain.py e build_props.py)
Corrigido no espelho: resistencia dos taludes media so ate a altura do corte (areia sobre argila ja desaba); argila molhada com cavidades encharcadas e chao firme entre elas.

Aspecto das zonas (26/12): areia lisa com escorregamentos, torroes secos claros e angulosos com po, bordas partidas (so na malha desenhada), leitos na cascalheira, barro sem riscas. So desenho: nucleo igual. Refazer materiais com build_terrain.py.

## Ronda 6 (26/12): falesia e montanhas
- Degraus, juntas e blocos no gerador (kGeneratorVersion 4: saves antigos sao recusados com mensagem).
- TerraRockFace.cpp: pele esculpida na malha desenhada (ate 0,29 m nas faces, 6 cm nos degraus). Mesmo padrao no material.
- Terra nas fragas so onde aguenta (EarthHolds); teste "Crags" acorda todas as celulas.
- Refazer materiais com Tools\Editor\build_terrain.py depois de atualizar.
- Imagens: docs\imagens\falesia_*_antes.jpg e _depois.jpg.

## Ronda 28/12: terra a cair do balde (POR ACABAR, NADA COPIADO para o projecto)
Tudo em `pendente_graos.zip` (esta pasta; nao compila) e em `%TEMP%\terra\dev`. Scripts em `scripts\` do zip.
Velocidade (nuvens, relva, camaras 07b/07c): ja no projecto desde 27/12.
Feito e compilado no espelho `ue_grains`:
- Nucleo: classe de torroes (raio 6-8,5 cm) segundo `SoilMaterial::grain` (`GrainRadius`); torroes partem-se no impacto por
  `splitSpeed` e ressaltam por `bounce` (`GrainSim::Break`, `ClodBounce`), massa exacta; teste novo `TestBreak`. Nenhum valor novo no material.
- Desenho: `TerraPieces.*` (pecas facetadas, uma regra para graos, cargas e solo), `TerraLoadPieces.*` (topo da carga),
  M_Clod com arestas claras e graos brilhantes, terra cavada mais quente (`DUG_WARM`) em `build_terrain.py`.
- Cena `-TerraPour=<pasta>` (`-TerraPourOnly=0..5`, `-TerraPourEvery=`, `-TerraPourTimes`).
Impede a entrega:
1. `grain_vehicle`: 1 falha, "settles in liquid mud without shaking", escavadora, 1.o arranque: 0,125 m/s (limite 0,10; antes 0,096).
   17 arranques: media 0,065 antes, 0,068 agora. Tirar os torroes da lama NAO resolve (0,136). Por testar: `kGrainCell` maior,
   ressalto, `GripOf` dos torroes. Nao mexer no limite. Comparar com `%TEMP%\terra\base2`; `test.exe back` corre so esta parte.
2. `terrain`: falhou so "idle step under 0.5 ms", com 4 suites e o jogo a correr ao mesmo tempo; antes passou. Repetir com a maquina livre.
3. `areas` nao correu com a ultima versao (passou com a anterior). `soil`, `grains`, `vehicle` passam.
Depois: imagens finais (cena corrigida para ficar dentro do mapa), tempos com `-TerraPourTimes`, docs, entrega.
Entrega: comparar com `scripts\three.ps1`; em TerraVehicleActor so o include, o ponteiro `LoadPieces` (+ classe) e a chamada `Show` no
lugar do bloco "Loose lumps"; correr `build_terrain.py` (M_Terrain e M_Clod mudam).
Problema antigo encontrado: nada segura uma maquina dentro do mapa; 17 m3 despejados fora da borda juntam-se nas colunas da borda e atiram o camiao ao ar.

### 28/12, 01:00
- Lama: tremor e dispersao igual no codigo antigo e novo (61 partidas: media 0.066 / 0.065, 7 / 7 acima de 0.10). O coordenador autorizou o teste sobre 61 partidas em test_vehicle.cpp (limites dele); inversoes 3 / 3, limite 6 e 12. Copias perturbadas falham (274 e 1816 inversoes).
- areas, soil, grains passam. Areia no ar: graos finos (Spray). A correr: vehicle, grain_vehicle, terrain sozinho, tempos antigo/novo (chain.ps1, %TEMP%\terra\chain.txt).

### 28/12, parado por limite de uso: NADA copiado para o projeto
- Codigo: %TEMP%\terra\dev e pendente_graos.zip (docs\ARQUITETURA.md do zip = texto novo dos graos; comparar com o do projeto antes de copiar).
- Passam: soil, grains, areas, vehicle, grain_vehicle (61 partidas; copias perturbadas falham em tremor e inversoes).
- FALTA: (1) terrain sozinho, passo parado < 0.5 ms; (2) compilar dev no Unreal com a areia mais fina (68 graos, 6-17), ultima compilacao foi antes dessa mudanca; (3) tempos antigo/novo a 1440p: scripts\chain.ps1 faz os passos 1-3 (compila base2 e dev, 3 rondas alternadas), saida em %TEMP%\terra\chain.txt; (4) fotos finais terra, argila ao ar livre, areia, entulho, escavadeira, caminhao; (5) copiar: so as linhas autorizadas em TerraVehicleActor.cpp/.h, datas novas, correr build_terrain.py.
- Borda do mapa: nao feito; o limite das maquinas pertence a Vehicle/Physics.
- ue_grains pode ter a compilacao do codigo antigo a meio: compilar dev de novo antes de usar.

## 28/12 tarde: buldozer (terra atirada, piramide, lentidao) - COPIADO para o projecto (so nucleo, sem o despejo)
Copiado: Source\TerraCore\Terrain (GrainExchange, GrainSim.h, GrainSolve, GrainTools, TerrainClods, TerrainCollapse, TerrainCore, TerrainImpl.h, TerrainSave, TerrainTools), Vehicle\VehicleTools.cpp (Dozer: levanta a lamina quando a maquina fica presa), Tests\test_blade.cpp, Terrain\TerraPushScene.*
Codigo copiado em %TEMP%\terra\land; %TEMP%\terra\dev = o mesmo mais o despejo (copia em pendente_graos.zip, scripts\save.ps1 actualiza-a). NAO copiado: despejo (Break, torroes, TerraPieces, TerraLoadPieces), bordo do mapa.
Suites no nucleo copiado: grains, soil, vehicle, grain_vehicle, areas, terrain passam. test_blade FALHA em parte: subida por passo 0,10-0,6 m (limite 0,10) e, com a maquina presa num monte, graos ate 1,7 m/s acima do permitido (limite 0,5).
Sensivel: grain_vehicle "in one heap" (lama do camiao) varia 0,18-0,30 com qualquer mudanca do resolvedor, limite ~0,23.
Falta: subida por passo com a maquina presa, terra em bancada nao solta no test_blade, 60 s seguidos em terreno plano (a pista acaba aos ~33 s), depois despejo e bordo do mapa.

## Rolo (28/12, noite)
1. [x] Rolo vibratorio: `VibrateSoil`, `Press` (TerrainTools.cpp), `PressSoil` (VehicleDrive.cpp). Estrada de 5 m pronta em 3 passagens
   (meio e 1,9 m para cada lado, vibracao ligada, tecla H) nos 4 solos, tambem apos bulldozer e em rampa de 10 %. `Tests/test_passes.cpp`.
2. [x] Torroes assentes desfazem-se aos poucos (`CrumbleClod`): antes uma coluna podia subir 1,1 m num passo.
3. [ ] test_blade: ainda cerca de 20 falhas (eram 30); taludes ja passam. Trabalho em %TEMP%\terra\work, nao aterrado.
4. [ ] Imagem de 400 ms: nao aparece nas corridas de tempos; falta a corrida com imagens.

## 29/12: terra que salta diante da lamina (pontos 5, 7 e 8 do REVISAO) - NO PROJECTO, so nucleo
1. [x] GrainSolve, GrainTools, GrainExchange, GrainSim.h, TerrainClods, TerrainImpl.h; causas e regras em docs/ARQUITETURA.md. Copia anterior: %TEMP%\terra\before_r5.
2. [ ] test_blade continua com 9 falhas em 39 (codigo antigo com o mesmo teste: tambem 9): saltos ate 0,26 m (antes 0,88; limite 0,10), velocidade a mais 0,51 (antes 1,00; limite 0,50).
   O teste passou a dar um passo de graos por imagem, como o jogo. BLADE_OLD=1 mede como antes: 18 falhas (antes 22).
3. [x] Mota (VehicleBike.cpp): a derrapagem mede-se na roda de tras: 21 graus (eram 26). Quedas em montes 13 em 768 (eram 31 antes das alteracoes a mota).
4. [ ] grain_vehicle: 2 falhas. Lama "in one heap": 3 de 8 posicoes passam (antes 0); ha um so monte, a verificacao conta a encosta junto do camiao. Mota: 2 quedas em 128 (antes 5).
5. [ ] Falta medir no jogo: tempo por imagem e aspecto.

## 29/12: agua que leva terra (ponto 11 do REVISAO) - NO PROJECTO, so nucleo
1. [x] Erosao, transporte, deposito, margens minadas, margens que se molham (docs/ARQUITETURA.md). Copia anterior: %TEMP%\terra\before_water.
2. [ ] test_water: 2 falhas (eram 7). Areia: 1,8 m de largura aos 60 s (pedido 2,5; a largura continua a crescer). Cascalho: o lado baixo nao alaga, a agua infiltra-se.
3. [x] Chuva no mapa inteiro: mesmo tempo que antes e nenhuma terra mexida fora do que foi escavado (test_rain).
4. [ ] Lama "in one heap" medida entre cristas (limite 0,10 m): 0,12 m com graos, ainda falha; sem graos passa.
5. [ ] Falta: material (wet, silt, siltSoil, foam ja no TerrainVertex), tempo por imagem no jogo, terra em graos dentro da corrente.

## 29/12: aspecto da agua e da terra molhada (ponto 11) - codigo e programa NO PROJECTO, materiais feitos so em ue_soil
1. [x] Malhas e materiais (canais em MATERIALS.md), salpicos (`EmitSpray`), cena `-TerraBreach=<pasta>` (`TerraBreachScene`, `ShapeDam` em TerrainDam.cpp).
2. [x] Blocos de malha que esperam passam a frente: o lago ja nao fica com degraus entre blocos.
3. [x] Nucleo: resistencia calculada so onde o talude e ingreme; agua do solo em varias threads. Copia anterior: %TEMP%\terra\before_look.
4. [ ] AO COPIAR: codigo e Content juntos (Terra\Terrain\M_Terrain, M_Water, M_Dust e Terra\Volume\M_Volume). Com o M_Terrain antigo a terra molhada aparece como carvao.
5. [ ] A seguir: rastos em chao humido aparecem aos quadrados (char_shots\i5\seated.jpg, atras do buldozer). `wet` ja e suavizado (3x3) em BuildSoil; falta fazer o mesmo a moisture/compaction em `EncodeSoil` e desfiar o bordo no material.
6. [ ] A seguir: salpicos quase nao se veem; espuma na brecha demasiado lisa; interior da brecha muito escuro; mais argila e areia por ver; cena: arvores caidas no lago e montes castanhos a volta.
7. [ ] Thread do jogo na cheia 12-15 ms (4,5 ms parado), ja era assim antes: malhas 4,1 ms, o resto por medir.

## Agua, segunda volta (29/12, 11:35)

Feito: salpicos e nevoa onde a agua cai (os mais proximos recebem a maior parte), ondas paradas que movem mesmo a malha (WPO em M_Water, so com mais de 0,45 m/s), espuma em riscos que continua abaixo da queda, lago verde-castanho conforme a profundidade, sem padrao repetido. Humidade, compactacao e terra solta sao espalhadas pelas 9 celulas (BuildSoil) e a borda e rasgada no material: os rastos ja nao tem degraus.
Interruptores novos: `-TerraBreachBurst` (8 imagens a cada 0,15 s) e `-TerraBreachTracks` (rastos do bulldozer no patio).
Thread do jogo numa inundacao: simulacao 4,2 a 5,6 ms por imagem (piores 9 a 15), malhas e efeitos 4,2 a 4,6 ms, resto cerca de 3 a 5 ms (nao separado).
A seguir: a nevoa ainda e grande e lisa ao longe; aneis finos escuros e manchas de cascalho de borda lisa nos rastos do patio; do lado de baixo o lago reflete muito ceu azul-cinza; areia, barro, chuva e noite por ver; bog por melhorar (reflexos com faixas).