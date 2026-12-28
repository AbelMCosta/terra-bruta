# Terra Bruta

Jogo de máquinas pesadas num terreno totalmente simulado: escavar, empurrar, carregar, despejar e compactar terra de verdade, com solos diferentes, grãos soltos, lama e água. Feito em **Unreal Engine 5.9** e C++. O nome é provisório e o jogo está em desenvolvimento.

*Heavy machinery sandbox with a fully simulated terrain, made with Unreal Engine 5.9 and C++. Work in progress; help is welcome, in Portuguese or English. See [CONTRIBUTING.md](CONTRIBUTING.md).*

## O que já existe

- Terreno que se escava, empilha, desaba e compacta, com humidade e vários tipos de solo.
- Seis veículos: buldózer, pá carregadora, escavadora, camião articulado, cilindro e mota. Há também um reboque.
- Personagem a pé, que sobe para as máquinas e as conduz.
- Missões, loja, estacas de nível e gravação do jogo.
- Quatro línguas: português, inglês, francês e espanhol.

## Organização

| Pasta | Conteúdo |
|---|---|
| `Source/TerraCore` | Simulação em C++17 puro, sem Unreal: terreno, grãos, água, veículos |
| `Source/TerraBruta` | O jogo no Unreal: imagem, som, comandos, menus |
| `Tests` | Testes da simulação; correm sem abrir o Unreal |
| `Data` | Textos, línguas e valores do jogo |
| `Tools` | Compilação, testes e criação dos materiais |
| `Assets` | Texturas de uso livre (CC0); origem em `Assets/FONTES.md` |
| `docs` | Arquitetura, mods, materiais e lista de trabalho |

## O que não está aqui

A pasta `Content` do Unreal, os modelos realistas das pessoas e os movimentos capturados usam conteúdo da Epic Games, que não se pode redistribuir. Sem eles, o código usa uma personagem mais simples, gerada pelo próprio jogo. Os materiais criam-se com os programas de `Tools/Editor`.

## Direitos

Por agora não há licença aberta: o código pode ser lido e melhorado através do GitHub, mas os direitos continuam do autor. As texturas de `Assets` são CC0.