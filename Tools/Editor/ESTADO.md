# Estado do agente de materiais

## Feito e visto no jogo
- `tex_import.py`, `build_props.py`, `build_terrain.py`, `build_vehicles.py` (12 materiais), `build_character.py` (8).
- Estilo estilizado e quente; todas as cores de solo, rocha, relva e maquinas em `palette.py`.
- Fronteiras entre solos irregulares (fraccoes do C++ + altura + ruido), sem dentes triangulares; relva na cor dos tufos.

## Falta / a melhorar
- Orcamento: 16,7 ms a 1440p ainda nao confirmado (ver medidas no relatorio).
- Paredes da vala com manchas; mais relevo de pedras na estrada; folhas e rocha distante.
- `shots.py` (teste isolado dos props) nao foi repetido; o jogo e o teste usado.

## Como correr
Ordem: tex_import (aceita -nullrhi), build_props, build_terrain, build_vehicles, build_character.
    UnrealEditor-Cmd <uproject> -run=pythonscript -script=<script> -unattended -nosplash -RenderOffscreen -AllowCommandletRendering
Um render de cada vez: `Tools\shots_game.ps1` ja usa o lock; o resto deve ser envolvido com `Tools\gpu_lock.ps1`.
Projecto de teste: %TEMP%\terra\ue_mat2 (o TerraShots.cpp desse espelho tem vistas extra: 10-12, 20-24).

## Ronda 'colinas' (05h)
- Medido antes (n0, 1440p). Aplicados: chao distante, rocha sem tijolos, arbustos (LOD sem casca ficava com material de tronco), favos (liquen), paredes, lama, estrada. A rever.
- n1-n3 vistos: chao distante sem xadrez, rocha sem tijolos, arbustos redondos, favos eram liquen + pedrinhas chatas (removidos), lama com pocas. n4 = medida final.
- n5 (final, 1440p): GPU media 18,7 ms antes e depois (por vista em %TEMP%\terra\mat_game\n0 e n5). Folha: %TEMP%\terra\mat_game\antes_depois.jpg
- Fraco: estrada (sulcos quase invisiveis, pedras parecem furos), paredes da vala pouco estratificadas, falesia de perto lisa na silhueta, arbusto alto muito oval, chuva sem brilho evidente.

## Ronda GPU (25/12) - tabela por passagem, ProfileGPU, 2560x1440, RTX 3060 Ti, ms
| passagem                       | 01    | 06    | 11    | 12    |
|--------------------------------|-------|-------|-------|-------|
| Lumen screen probe (async)     | 5.2   | 5.2   | 6.0   | 5.0   |
| Lumen translucency vol (async) | <0.3  | 0.4   | 1.5   | 1.2   |
| TSR (graficos + async)         | 2.7+1.0 | 1.9+1.5 | 1.2+0.6 | 1.2+0.6 |
| Base pass                      | 2.5   | 2.3   | 1.1   | 2.5   |
| Velocity (WPO)                 | 1.5   | 0.8   | 1.5   | 1.7   |
| Sombras (VSM depths)           | 1.6   | 0.5   | 2.5   | 1.6   |
| Luzes (inclui SMRT)            | 1.4   | 1.9   | 2.2   | 2.0   |
| Nevoa volumetrica              | 1.1   | 1.9   | 2.8   | 1.7   |
| Nuvens volumetricas            | 1.8   | 1.1   | 2.7   | 2.5   |
| GPU do frame                   | 16.7  | 17.7  | 20.6  | 19.5  |

Uma mudanca de cada vez (poupanca media de 2 corridas; vista 11 / vista 01; ruido +-0.3):
- sem nevoa 1.2/1.3; nevoa GridPixelSize 12: 0.5/0.1; 16: 0.7/0.6; GridSizeZ 64: 0.4/0.2
- sem nuvens 2.6/3.9; ViewRaySampleMaxCount 64: 0.2/0.7; DistanceToSampleMaxCount 60: 0.4/0.9
- Lumen DownsampleFactor 24: 0.4/0.1; 32: 0.8/0.0
- SMRT raios 4: 0.5/0.1; amostras 2: 0.3/0.2; VSM ResolutionLodBiasDirectional 0.7: 1.2/0.2 (suaviza sombras)
- relva escondida 0.6/0.1 (barata: nao rarear); detritos 0.1; arvores escondidas 2.4/0.9, so a sombra delas 2.5/0.2
- arvores no LOD mais distante 1.9/0.3; ForceLODShadow, WPO/cache rigida nas sombras: nada

Aplicado em Config/DefaultScalability.ini: VolumetricFog GridPixelSize 16, SMRT 6 raios x 2 amostras, Lumen
DownsampleFactor 24, VolumetricCloud DistanceToSampleMaxCount 40. Medido com o GPU livre, 2 corridas cada
(GPU ms, antes -> depois): 01 13.3/14.3 -> 13.0/13.1; 05 14.6/13.5 -> 12.8/13.0; 06 13.0/12.8 -> 11.3/11.5;
10 14.5/14.1 -> 13.5/13.3; 11 14.3/13.8 -> 13.1/14.3; 12 14.0/14.1 -> 12.5/12.5; restantes <= 12.8 depois.
As medidas de 16-20 ms da primeira tabela foram com outros editores a usar o GPU.
Por decidir: r.TSR.ShadingRejection.Flickering=0 poupa mais 0.4-0.5 ms mas pode fazer a relva cintilar.

Pontos 2-5 (vistos no jogo, %TEMP%\terra\mat_game\fix1 e fix3):
- Pantano: crosta molhada cinzento-castanha escura (BOG na palette), bordas largas, sem brilho rasante; juncos na margem (TerraGrass.cpp).
- Arbusto alto: tufos separados em hastes, contorno irregular (compilado). Ainda um pouco em andares.
- Solo mexido: um tom por solo e humidade para monte, parede e torroes (DUG_DRY/DUG_WET na palette; a camada de graos
  deve usar a mesma formula). Areia e argila menos saturadas. O monte e sobretudo areia; os torroes escuros sao outro solo.
- Estrada: as pedrinhas pintadas no shader (liam como furos) foram removidas; ficam as pedras 3D, mais claras.
- Para integrar: build_terrain.py, TerraPropMeshes.cpp, TerraGrass.cpp, Config/DefaultScalability.ini.

## Terra solta igual aos grãos (25/12)
- M_Terrain: onde há terra solta (`loose` > ~2 mm) a cor passa a ser a do M_Clod (mesma fórmula, textura em 0,45 m, torrões de poucos cm, seco/molhado, cascalho com tinta de pedra; specular 0.15). Se mudar o M_Clod, mudar também o bloco "placed loose soil".
- Arbusto: os três tipos são agora tufos irregulares (baixo, alto, largo) com o mesmo número de folhas (96/30, alto 190/52).
- Falta: na chuva, o monte grande ainda mostra um quadriculado muito leve.
