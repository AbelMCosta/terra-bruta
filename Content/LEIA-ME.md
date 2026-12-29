# Pasta Content

| Pasta | O que tem |
|---|---|
| `Terra/Terrain` | Materiais e texturas do terreno, erva, água, pó e torrões |
| `Terra/Tex` | Texturas digitalizadas CC0 (origem em `Assets/FONTES.md`) |
| `Terra/Soils` | Um ficheiro por tipo de solo |
| `Terra/Vehicles` | Materiais das máquinas |
| `Terra/Props` | Materiais das árvores, rochas e correntes |
| `Terra/Character` | Materiais da personagem simples |
| `Terra/Maps` | O mapa `Valley`. É quase vazio: o relevo é criado pelo código |
| `Terra/World`, `Terra/Volume` | Chuva e área volumétrica |

Os modelos das máquinas, das árvores e do terreno não estão aqui, porque são criados em C++ (`Source/TerraBruta`).

Falta de propósito `Terra/Character/Human`: as pessoas realistas foram feitas com o MetaHuman, da Epic Games, e não se podem publicar aqui. Sem elas, o jogo usa a personagem simples.

Os materiais e as texturas são criados pelos programas de `Tools/Editor`. Uma alteração feita à mão no editor perde-se se o programa voltar a correr: avisa antes, ou muda também o programa.