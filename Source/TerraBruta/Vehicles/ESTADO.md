# Estado do agente de veiculos

## Feito
- Nucleo (Source/TerraCore/Vehicle): 7 maquinas, carga por perfil, bombas de potencia constante, rotacao da escavadora por binario/inercia, terra a subir na lamina.
  Trator com lamina cheia 3,0 km/h; escavadora 10,5-12,8 s por ciclo de 90 graus (operador de teste sem tempo de reacao). `Tools\test_core.ps1 -Test vehicle -Dirs Terrain,Physics,Vehicle`: 0 falhas.
- Unreal: malhas (TerraMeshKit, TerraParts*), TerraVehicleActor (visual), TerraVehicleInput (comandos, camara, lista de controlos), TerraVehicleSound (som sintetizado).
  Compila e liga; `-TerraSmoke -nullrhi` passa com as 7 maquinas.
- 5 rondas visuais feitas; tinta propria e nome em relevo por marca (TerraPartsName.cpp).
- Mota: segura-se a acelerar e a travar em piso irregular (teste bikebrake). Barro humido deixa crosta no balde. Camiao cheio afunda mais que vazio (teste weight).
- MATERIALS.md entregue. Materiais M_Veh* ainda nao existem: usa cores planas e avisa no log.
- TerraVehicleShots: `-TerraVehShots=<pasta> [-TerraVehOnly=<n>]` grava 4 vistas por maquina e sai.

## Como correr
- `Tools\build_ue.ps1 -Name vehicles` (espelho em %TEMP%\terra\ue_vehicles).
- Qualquer execucao com imagem passa por `Tools\gpu_lock.ps1`.

## Falta
- Ouvir o som (nunca foi ouvido) e experimentar o comando de jogo e as alavancas no rato.
- Letras do trator parcialmente tapadas pelo braco da lamina.
- Ciclo da escavadora ainda abaixo dos 14-20 s reais.

## 25 dez. — camião novo, tracção, encostas

- Camião refeito (TerraPartsTruck.cpp, TerraPartsWide.cpp, TerraMeshPanels.cpp): 10,1 x 3,0 x 3,5 m, pneus 750/65 R25.
- Causa de patinar no outeiro: o eixo do meio ficava no ar e, com diferenciais abertos entre eixos, levava o binário todo. Agora: bogie com balanceiros (ContactSpec::beam), veios entre eixos (Spec::shaftLock) e bloqueios que ficam 1,5 s.
- Causa de se enterrar na lama: área de contacto dos pneus pequena demais (0,62 x 0,42 m; agora 0,72 x 0,60 m).
- Caixa não sobe de mudança com rodas a patinar no ar; telemetria mostra o deslizamento (teste "hungup").
- Teste novo "hills": 10 a 35 %, a subir e de lado, cristas e outeiros de 1 a 3 m.
- terra::AddLoad enche balde ou caixa directamente.
- Falta: fotografias finais, malhas estáticas partilhadas por tipo (criar uma máquina custa 90,7 ms).

## O que falta às outras máquinas para se parecerem com as verdadeiras

Peças reutilizáveis já feitas: `EarthWheel` (pneu com barras, jante funda, lama), `WideCab` (cabina larga, vidros inclinados, porta), `CabInterior`, `Louvres`, `Slab`/`Strut`/`Skin` (chapas, longarinas, superfícies curvas), `Mud`.

- **Buldózer (20 t):** capô em caixa direita, sem inclinação nem grelha frontal; cabina estreita com pilares finos (usar `WideCab`); lâmina sem curvatura nem cantos reforçados suficientes; faltam os braços de empurrar com escora diagonal, a armação dos rodetes com protecções e o rasto com sapatas mais altas. 105,6 mil triângulos, 73,6 mil só no chassis: reduzir.
- **Pá carregadora (19 t):** rodas pequenas para a classe (1,60 m; as verdadeiras têm cerca de 1,75 m e 0,60 m de largura: mudar em VehicleSpec.cpp e confirmar os testes); usar `EarthWheel`; capô traseiro sem queda nem grelha grande; faltam o contrapeso arredondado, os guarda-lamas envolventes, a cinemática em Z com balanceiro e biela grossos e a cabina alta e larga.
- **Escavadora (22 t):** contrapeso sem curvatura traseira; lança e braço pouco altos no joelho e sem chapas de reforço; faltam mangueiras ao longo da lança, passadiços, corrimões, capô do motor com grelhas e a cabina com o vidro da frente curvo; balde sem dentes com porta-dentes e sem cantos de desgaste.
- **Cilindro (12 t):** tambor sem armação de chapa grossa à volta e sem raspadores bem visíveis; capô traseiro devia descer para trás; rodas com desenho de losangos ou barras largas (`EarthWheel` com menos altura); tejadilho e pilares demasiado finos.
- **Mota (450 cc):** plásticos planos: faltam abas de radiador curvas, guarda-lamas em bico, placa da frente, banco com curva; garfo sem protecções; motor simplificado; escape sem curva à volta do cilindro.
- **Reboque:** eixo e molas simplificados; faltam guarda-lamas arredondados, dobradiças e fechos da porta, roda de apoio com manivela e nervuras prensadas nos taipais.

## Passos 1 a 3 feitos (25 dez., 06:30)

- Testes do núcleo: veículos, física, personagem e grãos sem falhas. "hills" e "tipfull" são novos.
- No jogo (sem imagem): `-TerraVehHills` 36 de 36 encostas do mapa; `-TerraVehDrive` PASS.
- Atenção: as árvores só ficam sólidas quando há uma máquina perto (ATerraPropsActor::StandingTrees diz onde estão).
- Camião: 132 mil triângulos, dos quais cerca de 31 mil são detalhes escondidos além de 45 m. Falta descer dos 120 mil.
- Criar uma máquina, antes (sem placa gráfica): 1.ª de cada tipo 29 a 137 ms, seguintes 5 a 27 ms.
- Malhas estáticas partilhadas: ver a secção seguinte.

## Passo 4 e acabamento do camião (25 dez.)

- `TerraVehicleMeshes.h/.cpp` (subsistema do mundo): constrói uma vez por tipo as malhas estáticas de todas as peças e cilindros, com 3 níveis de detalhe (30 m e 80 m). A geometria sai em threads; as malhas nascem poucas por imagem durante o carregamento. Quem pedir uma máquina antes disso espera só por esse tipo.
- As lagartas, a carga e o fumo continuam procedimentais. Cada lagarta nova é desenhada numa imagem diferente.
- `FTerraLink`: eixos e balanceiros do camião são peças próprias que seguem as rodas (sem física nova).
- Descarga parada: a terra passa por cima do próprio monte até a encosta ficar estável (`Machine::Buried`, `TailLip`). Teste "tipfull".
- A lama é cortada pelo contorno, com margem de pó seco.
- O utilizador aprovou o camião: as outras seis máquinas seguem o mesmo estilo (ver o fim).
- Mota: o condutor antecipa o cavalinho, ainda a salva acima de 70 graus e nivela-a no ar. Teste "bikeheap": 128 embates contra montes, nenhuma queda (antes 4).
- Descarga: a terra cai 1 m atrás da cauda; o próprio monte já não levanta as rodas traseiras (verificado em "tipfull").
- Camião: cerca de 120 mil triângulos no nível mais próximo.

## Terra solta em grãos (25 dez., passos 1 a 4 feitos)

- Passo 1 feito: `Source/TerraCore/Vehicle/VehicleSoil.cpp`. `TouchSoil()` diz ao terreno onde está o aço, com chapas que seguem as formas desenhadas (lâmina curva com pontas, lados dos baldes cortados em fatias até à linha da boca, caixa do camião em V). Se as formas desenhadas mudarem, mudar também ali.
- Passo 4 feito com o agente do terreno: o balde larga a terra em vários jactos ao longo do lábio (`PourSoil`), a caixa por baixo apanha os grãos que chegam ao fundo ou à carga (`Gather()`, `CatchSoil`). O que já não cabe como grãos (`GrainRoom`) passa directamente.
- A caixa cheia tem uma chapa ao nível da carga: o excesso fica em cima e cai pelos lados.
- Descarga do camião com grãos: a terra sai da cauda com a velocidade com que deslizou.
- A cor da carga usa a mesma paleta do terreno e dos grãos (Tools/Editor/palette.py).
- Imagens: `-TerraVehWork=<pasta>` (`TerraVehicleWork.h/.cpp`), com ou sem `-TerraNoGrains`; `-TerraVehOnly=0..3` (empurrar, carregar, escavar, descarregar); `-TerraVehTimes` só mede tempos. Correr cada parte num processo próprio: as partes vizinhas ficam noutro terreno, e perto do depósito a terra é vendida.
- Testes com o código final: `vehicle` sem grãos 0 falhas; `grain_vehicle` (com e sem grãos) 0 falhas. Descarga de lama com grãos: o chão debaixo das rodas traseiras já não sobe (0,00 m; antes 0,11). A causa era a terra que não cabia como grãos: caía a 0,35 m da cauda; agora cai onde caía sem grãos (`Pour`, parâmetro `rest`).
- Tempo por imagem a 1600x900, sem grãos / com grãos (média, ms): empurrar 16,4 / 17,5 (duas repetições com grãos; a primeira medição, 24,0, foi posta de parte porque não se repetiu), carregar 12,1 / 12,6, escavar 11,7 / 12,0, descarregar 10,6 / 11,4. Nenhuma parte perde terra.
- Risca clara na caixa levantada: era sol a passar por uma fenda de 4 cm entre a chapa de fora e a parede da frente. Fechada em `TerraPartsTruck.cpp`.
- Carga desenhada: superfície livre arredondada, textura ao longo da superfície e torrões soltos do tamanho dos grãos (`UpdateLoad`).
- Escavadora: a cena enche o camião com o balde baixo sobre o meio da caixa (1,22 de 1,27 m3). Um jogador só com teclas também consegue (1,06 de 1,15 m3 numa simulação), mas tem de nivelar o balde (C/Z) enquanto levanta a lança; sem isso o balde esvazia-se pelo caminho. Uma ajuda de nivelamento automático resolveria: por decidir.
- Os grãos estão agora ligados por omissão; `-TerraNoGrains` desliga-os e `-TerraGrains` já não faz nada.

## Outras seis máquinas (25 dez., feitas)

O coordenador aprovou o estilo do buldózer e pediu para seguir sem esperar resposta entre máquinas. Ordem: buldózer, escavadora, pá carregadora, cilindro, mota, reboque.

- **Buldózer: feito e aprovado.** `TerraPartsDozer.cpp`, 118,1 mil triângulos. A face da lâmina não mudou de forma: `AddBlade` em VehicleSoil.cpp continua certo.
- Aço gasto pela terra (`FTerraMesh::bWorn` e `Smear`, em TerraMeshKit): acetinado, com riscos no sentido em que a terra desliza e película castanha. Usado na lâmina, dentro dos dois baldes e no tambor. É só coordenadas de textura e cor de vértice; o material M_VehSteel não mudou.
- **Escavadora: feita.** `TerraPartsExcavator.cpp`, 115,3 mil triângulos. A secção do balde não mudou.
- Biela e balanceiro do balde (`FTerraRam::Rocker/Crank/Push`, resolvidos em `UpdateRams`): só desenho, a simulação é a mesma. A pá usa o mesmo mecanismo para a cinemática em Z.
- Ajuda de nivelamento do balde (`terra::BucketHelp`, VehicleLoad.h): ligada por omissão, tecla T / D-pad esquerda, cede logo ao comando do balde. Teste "level".
- **Pá carregadora: feita.** `TerraPartsLoader.cpp`, 113,1 mil triângulos. Rodas de 1,75 x 0,60 m. O nome está na torre e na porta: nos braços ficava tapado pelo guarda-lamas.
- **Cilindro: feito.** `TerraPartsRoller.cpp`, 68,8 mil triângulos. `FTerraMesh::Turn` roda a textura para as manchas de ferrugem não se repetirem.
- `TerraPartsHeavy.cpp` deixou de existir; `BoxArm` está em TerraPartsCommon.cpp. `TerraPartsRoad.cpp` também: `Axle` e `FenderLip` estão em TerraPartsCommon.cpp.
- `-TerraVehHide` (com `-TerraVehWork`) esconde as máquinas, para medir quanto custa desenhá-las.
- **Mota (segunda versão, por aprovar) e reboque (aprovado).** `TerraPartsBike.cpp`, 69,3 mil triângulos; `TerraPartsTrailer.cpp`, 69,8 mil.
- Tempos a 1600x900 com grãos, máquinas à vista / escondidas (média de duas medições, ms): empurrar 16,8 / 12,5, carregar 11,7 / 11,4, escavar 11,9 / 11,3. No buldózer a diferença estava no processador: as duas lagartas eram recalculadas e reenviadas vértice a vértice em cada imagem.
- **Lagartas (27 dez.):** cada sapata é uma instância de uma malha partilhada (`Shoes`, seis aspectos) e só muda a posição (`UpdateTrack`). Precisa de `used_with_instanced_static_meshes` = True em `vehicle()` de Tools/Editor/build_vehicles.py e dos materiais refeitos; sem isso as lagartas ficam cinzentas.
- **Costas do balde (feito):** `VehicleBack.cpp` dá contacto ao fundo e às costas do balde (escavadora e pá), com a resistência do solo em cada ponto; o chão fica com a marca por `ITerrain::Compact`. Teste "back". Aço enterrado, antes/depois, escavadora: barro firme 1,88/0,10 m, barro húmido 2,59/0,40, areia 2,63/0,57, lama 2,68/0,58-0,66.
- **Braços da pá no chão (feito, `Machine::ArmSpeed`):** com "baixar" premido, o balde pousa e deixa 79 % do peso no eixo da frente; ao soltar, flutua (81 %); premir outra vez em contacto empurra com toda a força (9 %). O estado `Arms` é gravado (gravações antigas continuam a abrir). Teste "arms". Enchimento com o operador original: areia 90, terra 98, barro húmido 105, cascalho 95 % (antes 90, 93, 110, 92).
- **Máquinas paradas na lama tremiam (até 0,26 m/s, já antes):** a altura do chão mudava aos saltos. Rodas, lagartas e balde sentem agora essa altura suavizada, só em lama (`Contact::level`, `BackPoint::level`). Agora no máximo 0,07 m/s nos testes; em 48 ensaios extra houve um com 0,114.
- A cena de escavar (`-TerraVehWork`, parte 2) usa a técnica do operador de teste (abre balde e braço, depois baixa); a antiga só enchia porque o balde atravessava o chão. `-TerraVehCurled` desce com o balde fechado.
- **Verificação final (26 dez., 01:06 a 01:24, com o mapa das novas zonas):** compilação de raiz da árvore partilhada sem erros; `vehicle` e `grain_vehicle` 0 falhas; TERRA_SMOKE, TERRA_VEHHILL (seis máquinas com motor) e TERRA_VEHDRIVE passam. `-TerraVehHills -TerraVehOnly=6` dá sempre FAIL: o reboque sozinho não tem motor.
- **Vista do banco:** a câmara fica nos olhos da pessoa sentada (`UTerraHumanComponent::EyeLocation`, a partir do osso da cabeça) e a cabeça fica escondida. Na mota fica 14 cm mais atrás, dentro da cabeça escondida, para se verem o guiador e o horizonte. `TERRA_VEHDRIVE` verifica-o. O guiador da mota foi subido para 1,2 m para dar com os punhos.
- **Cabina (28 dez.):** `TerraPartsCockpit.cpp` constrói alavancas, volante, pedais, instrumentos e mostrador e dá os pontos de pega (`FTerraVehicleModel::Hands/Feet`); a mesma geometria serve a malha e a pose. `ATerraVehicleActor::Touch` entrega-os ao condutor e `HoldControls` (TerraHumanSeat.cpp) leva lá as mãos e os pés. `TerraVehicleScreens.cpp` desenha os mostradores com dados da máquina. `TerraPartsLining.cpp` é o forro. `BoardingPoints` dá degraus e pegas para subir. Verificação: `-TerraVehCab` (TERRA_VEHCAB, folga máxima 1,5 cm; `-TerraVehHour=`, `-TerraVehNight`, `-TerraVehHud`). O registo dá o curso de cada alavanca e falha se um comando não chegar ao fim.
- **Cabina da escavadora pela referência do utilizador (28 dez., por aprovar):** ecrã pequeno ao alto no montante direito (página 3 de `TerraVehicleScreens.cpp`, `FCockpit::bTablet`), pés juntos e alavancas altas das lagartas, câmara recuada e 20 graus mais aberta (`ViewBack`, `ViewUp`, `ViewWide`, `ViewPitch` do modelo; `ATerraVehicleActor::ViewAngle`). O buldózer tem a mesma disposição (altura da lâmina, até à cota, nível [T]; ecrã à direita da lâmina, `Mount` e `TabletRoll`) e um corrimão de cada lado da escada, a 25 cm do eixo, devolvido por `BoardingPoints`. O cilindro também a tem: vibração [H] em cima, compactação debaixo do tambor com a marca dos 60 % da missão, e pegas dos dois lados da escada. A pá carregadora também: altura do gume em grande, carga, até à cota, nível [T]. T liga e desliga o nivelamento do balde (`LevelLoader` em TerraVehicleGrading.cpp, ligado de início): com os braços a mexer e a alavanca do balde parada, o balde mantém o ângulo; `-TerraVehCab` verifica-o com o balde cheio. Falta o camião.
- **Nivelamento automático do buldózer (28 dez.):** `TerraVehicleGrading.cpp`. T: segue as estacas; outra vez (ou fora das estacas): mantém a altura e a inclinação do gume; outra vez: desliga. PgUp/PgDn 1 cm, Home/End 0,5 %. Só dá o plano à máquina; os cilindros são os do núcleo. Alivia até 30 cm com sobrecarga e devolve a lâmina quando se mexe na alavanca. O estado está no actor (`Grading`) e não em `Machine`: passar para lá quando houver multijogador. Verificação: `-TerraVehGrade` (TERRA_VEHGRADE).
- **Faróis (28 dez.):** queda de luz suave em vez do inverso do quadrado, para a lâmina não queimar; valores em `FTerraLamp::Power` (lux) e `Cone`, acertados com terra.MinEV -3.
- **Som das lagartas (28 dez.):** ruído filtrado e irregular, mais abafado em solo mole; sem tons puros. Medido em ficheiro, nunca ouvido.
- **Som do resto do jogo (29 dez.), em `Source/TerraBruta/Audio`:** terra (corte, queda, despejo), passos, água, vento, chuva e clique dos menus, tudo sintetizado e misturado numa só voz (`TerraSoundMix`, `TerraSoundVoices`); `TerraSoundscape` lê o jogo e nunca o altera. Não usar `ITerrain::Sample` aí: refaz o mapa dos montes de grãos (até 5 ms). Teste: `-nullrhi -TerraSoundTest=<pasta>` grava e mede cada som; `-TerraSoundWalk=<pasta>` e `-TerraSoundLog` medem em jogo. Máquinas limitadas a metade da escala, lagartas mais baixas e abafadas. Medido, nunca ouvido.
- **Fumo:** gasolina quase invisível, um pouco mais com o acelerador a fundo; gasóleo fino e cinzento, mais escuro com carga (`UpdateSmoke`).
- **Descarga da escavadora:** balde 1704 kg e mais 1173 kg de grãos soltos em cima; a caixa passa de 0 para 2876 kg. A cena `dig` acaba com uma vista para dentro da caixa.
- Por medir com o PC sossegado: tempo de criação das máquinas 1 a 6 (buldózer: 2,6 a 3,1 ms) e tempo por imagem ao descarregar o camião. Os tempos de empurrar, carregar e escavar são de antes do mapa novo e do fumo novo.
- Limites conhecidos: barro húmido com grãos enche 6 pontos menos na pá (110 para 104 %); a segunda passagem da escavadora em barro firme baixou de 115 para 103 %; empurrar com o buldózer fica acima do objectivo de 16,7 ms.
- **Teclas (29 dez.):** todas as teclas do jogador estão numa só tabela, `Source/TerraBruta/UI/TerraKeys.cpp`; comandos e textos do ecrã lêem-na (`TerraKeys::Get` / `Label`), nunca `EKeys::` directo. Página `STerraKeys`. Teste: `-TerraKeysTest=<pasta>` duas vezes seguidas, com placa gráfica (a primeira grava, a segunda repõe).

## Mota de motocross nova (29 dez., ponto 17)

- **Modelo:** `TerraPartsBike.cpp` (quadro, plásticos, banco, escape, braço, corrente, amortecedor), `TerraPartsBikeEngine.cpp`, `TerraPartsBikeFront.cpp` (rodas, guiador, garfo), ferramentas em `TerraBikeShapes.h`. 178 mil triângulos ao perto; passos de distância próprios (12 e 40 m).
- **Roda da frente:** saía do garfo porque a roda era desenhada a subir a direito e a virar num eixo vertical, enquanto o garfo virava e corria no eixo inclinado da direcção (até 14 cm de diferença). Agora `Source/TerraCore/Vehicle/BikeGeometry.h` coloca garfo, braço e rodas juntos, com o pneu no chão onde a física o tem. A física não mudou.
- **Verificar:** `-TerraBikeFit -nullrhi` mede folgas nas próprias malhas (todo o ângulo e curso; sai com 1 se algo tocar); `-TerraBikeTour=<pasta>` tira as fotografias e mede a placa gráfica (`-TerraBikeFrom=99`: só a medida); `Tools\test_core.ps1 -Test bike` tem o teste `axles`.
- **Regra:** quem mudar o garfo, o guarda-lamas ou o radiador volta a correr `-TerraBikeFit`. A folga mais pequena é 8,8 mm (pneu ao guarda-lamas, no fim do curso).
- **Postura:** `SeatElbows` em `FTerraAnimInput` levanta os cotovelos; só a mota o usa. De pé ainda não há postura.
