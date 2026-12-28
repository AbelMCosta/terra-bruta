# Terreno volumétrico escavável

Área de teste própria, separada do mapa do jogo: um bloco de 24 x 24 m com camadas, onde se cavam valas e túneis, se despeja,
se compacta, se guarda e se carrega. Não usa Geometry Script.

## Como abrir
- `VolumeTeste.cmd` abre a área em ecrã inteiro (precisa do espelho `%TEMP%\terra\ue_main` compilado).
- Material: `Tools\Editor\build_volume.py` cria `/Game/Terra/Volume/M_Volume` (correr depois de `build_terrain.py`). Sem ele usa-se
  `M_Terrain`, que em tetos e túneis mostra riscos e costuras.
- Teclas: botão esquerdo escava, direito despeja, C compacta, Q ferramenta, F lanterna, K guarda, L carrega, 1 a 6 vistas de depuração.
- Afinação: `UTerraVolumeSettings`, um Data Asset (`/Game/Terra/Volume/DA_Volume`; se não existir valem os valores da classe). Os números dos
  solos vêm só de `Soil/SoilModel.h`.

## O que está separado do quê
| Parte | Onde | Conhece |
|---|---|---|
| Dados do volume | `TerraCore/Volume/VolumeField, VolumeGen, VolumeEdit, VolumeSave` | nada do Unreal |
| Geometria | `TerraCore/Volume/VolumeMesh` (função pura) e `TerraVolumeMesh` (desenho) | uma cópia fixa das amostras |
| Colisão | `TerraVolumeShape` (malha de triângulos do Chaos) | só os triângulos |
| Física dos solos | `TerraCore/Soil` | nada do volume |
| Ordem das trocas, guarda | `TerraVolumeActor` | todas |

## Campo
Uma rede única de amostras a cada 0,25 m (configurável), dividida em chunks de 8, 16, 32 ou 64 células. Cada amostra tem 6 bytes: distância com
sinal em 16 bits, solo, humidade, compactação e se já foi mexida. A parte cheia de uma amostra, `clamp(0,5 - d / voxel, 0, 1)`, somada dá o
volume, e por isso a massa conta-se no próprio campo.

- **Escavar**: forma exata da ferramenta (esfera, cápsula, caixa arredondada) e limite de pressão; o que resiste mais fica.
- **Despejar**: monte no ângulo de repouso do solo, crista redonda e contorno irregular; o que não cabe volta para quem despejou.
- **Compactar**: o volume desce, a massa não.
- **Camadas e corpos**: espessura, ondulação, humidade e compactação por camada; bolsas de minério e rocha. A mesma semente dá o mesmo terreno.

## Malha
Marching Cubes. Cada chunk recebe uma cópia das suas amostras e das vizinhas, por isso os vértices da borda saem iguais bit a bit dos dois lados.
Nas células ambíguas os cantos sólidos em diagonal ficam separados, sempre pela mesma regra nos dois lados de uma face.

## Troca sem buracos
1. A edição altera o campo na game thread e marca os chunks.
2. Tarefas em segundo plano fazem malha, vértices, distâncias para a luz e colisão. Não tocam em objetos do Unreal.
3. **A malha e a colisão antigas ficam até estarem prontas as novas de todos os chunks dessa edição; trocam todas juntas.**
4. Uma guarda compara jogador e corpos com o campo. Quem ficar soterrado por solo despejado é empurrado para fora.

## Luz
O campo já tem as distâncias de que o Lumen precisa: cada chunk entrega-as ao motor, e assim o céu não atravessa o chão. Entrega também 12 "cards",
as vistas onde o Lumen guarda a luz que o chão devolve; sem elas uma vala à sombra fica preta. O fundo de uma vala funda continua escuro
quando não apanha sol: para isso há a lanterna.

## Ficheiro guardado
Só os chunks modificados, com versão, resumo da configuração e soma de verificação. O ficheiro é tratado como não fiável: é verificado por inteiro
antes de mudar seja o que for. Um único bit trocado é recusado (testado).

## Porquê uma malha própria
- `ProceduralMeshComponent`: um chunk na game thread custa em média 0.057 ms só com malha e 0.769 ms com malha e colisão. Cada componente troca por si, e não entrega distâncias nem cards ao Lumen.
- Própria: na game thread só fica a cópia das amostras e a troca (abaixo); malha, vértices e colisão são feitos fora dela.
- `UDynamicMeshComponent`: **não foi medido.** Ficou de parte porque guarda uma malha editável com topologia, que aqui não é precisa.

## Medições
Uma execução do teste, 1920 x 1080, com outros programas a usar o PC (a frequência varia entre execuções):

```text
frame while digging every other frame: mean 14.494  p95 17.024  worst 18.921 ms  (540)
frame at rest: mean 13.366  p95 14.861  worst 15.846 ms  (76)
edit of the field (game thread): mean 0.337  p95 0.521  worst 0.881 ms  (251)
snapshots of a batch (game thread): mean 0.100  p95 0.173  worst 0.342 ms  (231)
swap of a batch (game thread): mean 0.214  p95 0.353  worst 0.753 ms  (231)
from edit to swap: mean 28.201  p95 30.993  worst 33.616 ms  (231)
mesh of a chunk (worker): mean 0.211  p95 0.469  worst 0.964 ms  (969)
vertex buffers of a chunk (worker): mean 0.270  p95 0.376  worst 0.761 ms  (969)
collision of a chunk (worker): mean 0.250  p95 0.630  worst 1.349 ms  (969)
```

A primeira fotografia de cada teste custa uma imagem de 0,6 a 0,8 s: é o pedido de captura do Unreal, sempre no passo 3 da fotografia
(`slow frame at rest` no registo). As imagens da fotografia não entram na medida "em repouso".

## Testes
- `Tools\test_core.ps1 -Test volume -Dirs Soil,Terrain,Volume`: massa, volume, repouso por solo, bordas, malha, túneis, bordo exterior, ficheiros estragados.
- `Tools\volume_test.ps1 -Project <espelho>\TerraBruta.uproject`: o jogo a correr, com raios contra a colisão depois de cada troca, jogador e bolas,
  guardar e carregar, destruir a meio, e fotografias em `%TEMP%\terra\volume_shots`. `-Extra '-TerraVolumeRays=1500'` compara muito mais pontos.

## Limites desta versão
- **Paredes íngremes não desabam e um pedaço cortado à volta fica no ar.** Só o solo despejado procura o ângulo de repouso.
- Voxel de 0,25 m: arestas vivas ficam redondas e pormenores mais pequenos perdem-se.
- Cada amostra tem um só solo; ao misturar, a quantidade de cada solo pode falhar até 1,6 % (a massa total não).
- Não há níveis de detalhe nem carregamento por zonas: é uma área de teste, não um mundo.
- A área flutua, sem paisagem à volta, e ainda não está ligada às máquinas nem ao mapa do jogo.
- Não há relva em pé nem partículas de solo a cair aqui.