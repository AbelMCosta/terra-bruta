![Terra Bruta: um camião articulado despeja terra ao fim da tarde](docs/apresentacao/capa.jpg)

# Terra Bruta

**Um jogo de máquinas pesadas em que a terra é terra a sério.** Escava, empurra, carrega, despeja e compacta um terreno que se desfaz, escorrega, fica em lama e deixa passar a água. Feito em **Unreal Engine 5.9** e C++.

O jogo está em desenvolvimento e o nome é provisório.

*A heavy machinery sandbox where the ground really behaves like soil, made with Unreal Engine 5.9 and C++. Work in progress; help is welcome, in Portuguese or English. See [CONTRIBUTING.md](CONTRIBUTING.md).*

[Novidades](#novidades) · [Máquinas](#as-máquinas) · [Terra](#a-terra) · [Água](#a-água) · [Pessoas](#as-pessoas) · [Paisagens](#as-paisagens) · [Como ajudar](#como-ajudar)

## Novidades

### 30 de dezembro de 2026

<img src="docs/apresentacao/salto.jpg" alt="O salto parado e o salto a correr, passo a passo">

**Todas as máquinas em todos os terrenos.** Um ensaio novo conduz as sete máquinas por seis tipos de solo, de seco a debaixo de água, em plano, em encosta e em lombas. Com ele, o cilindro e a mota deixaram de ficar presos em lama e areia molhada, e a escavadora vira mais depressa em andamento.

**Trabalhar em encosta.** A pá carregadora e o camião ganharam uma marcha atrás curta: a pá já sai do monte a subir com a concha cheia. Os pneus grandes agarram melhor em terra solta, por isso o atrelado cheio sobe encostas de areia e de lama. A lama que seca fica mais firme. O cilindro foi ensaiado em plano e em encosta, em todos os solos.

**As ferramentas em cada solo.** Outro ensaio escava, carrega, empurra, reboca e despeja em seis tipos de solo, de seco a encharcado. O bulldozer com a lâmina enterrada em barro já não para: no mesmo tempo, avança cerca de 50 % mais. O camião e o atrelado cheios largam melhor a terra molhada.

**Concha limpa.** O resto de terra que fica na concha já não escorrega para a frente e para trás: fica colado ao fundo. Areia e brita saem todas; barro e lama deixam metade do que deixavam.

**O pântano já se drena com uma vala.** A pá carregadora, o camião, o bulldozer e a escavadora deixam de ficar presos em terra molhada. A água que sobra infiltra-se pela lama, em vez de ficar em poças a alturas diferentes.

**Bulldozer mais forte de frente.** A lâmina mantém a altura e leva a terra sem patinar. De ré, só alisa.

**Bomba de água nova.** Um motor a diesel sobre dois flutuadores, que boia quando a água sobe. A mangueira segue o chão até ao sítio onde a água sai, e já se vê enquanto escolhes o lugar. Depois de colocada, podes rodá-la.

![A bomba de água nova](docs/apresentacao/bomba.jpg)

**Água com som de água.** O ribeiro, as cheias e o andar dentro de água deixaram de soar a bolhas: agora ouve-se o marulho largo de água a correr, à volta de quem joga.

**Volantes, pedais e joysticks.** O jogo aceita volantes e joysticks de qualquer marca que o Windows reconheça. Os da Logitech começam já com direção, acelerador e travão; nos outros, escolhes a linha e moves o comando. Fica em Pausa, "Volante e joysticks", com força no volante e marcha-atrás na caixa de velocidades. Ainda só foi ensaiado com aparelhos simulados: se tiveres um, diz como correu.

![A página do volante e dos joysticks](docs/apresentacao/volante.jpg)

**Jogo novo sem onda.** Ao começar um jogo novo, a zona encharcada ao lado do estaleiro soltava uma onda para cima da estrada. Agora a água fica nas poças.

**Salto novo.** A pessoa dobra os joelhos, balança os braços, sobe com impulso e recebe o chão com as pernas. A correr, salta de passada aberta e aterra já a correr.

**Terra mais calma à frente da lâmina.** Os grãos espremidos já não saltam do monte com a máquina parada. O balde assenta na aresta e deixa de se enterrar em chão firme, e as rodas a patinar levantam menos barro.

<table>
<tr>
<td width="50%"><img src="docs/apresentacao/tubos.jpg" alt="Tubo de betão por baixo de uma passagem de terra"><br><b>Tubos de betão.</b> Compram-se na loja, assentam-se no chão e tapam-se com terra. A água passa por dentro e a tua passagem deixa de ser uma barragem.</td>
<td width="50%"><img src="docs/apresentacao/lavagem.jpg" alt="Buldózer lavado entre os painéis da lavadora"><br><b>Lavagem no estaleiro.</b> Há uma lavadora de alta pressão para tirar o barro das máquinas e de quem as conduz.</td>
</tr>
<tr>
<td><img src="docs/apresentacao/cabina_buldozer.jpg" alt="Cabina do buldózer à chuva"><br><b>Cabinas arrumadas.</b> Os ecrãs do buldózer, da carregadora, do cilindro e da escavadora ficam por dentro do vidro, e a chuva já não pinga dentro da cabina.</td>
<td><img src="docs/apresentacao/cabina_cilindro.jpg" alt="Cabina do cilindro à chuva"><br><b>Buldózer mais forte, cilindro que não fica preso.</b> O buldózer tem mais 30 % de potência. O cilindro atravessa terra encharcada sem ficar parado.</td>
</tr>
</table>

<img src="docs/apresentacao/roupa.jpg" alt="Dois trabalhadores com a roupa nova" width="60%">

**Roupa a sério.** As calças, a camisa e o colete têm agora dobras nos joelhos e nos cotovelos, costuras, bolsos e fecho, e caem soltos em vez de se colarem ao corpo. O pescoço ficou fechado em todas as caras.

**Pirâmides de barro: acabaram.** Uma máquina presa em barro encharcado fazia crescer montes de quase dois metros ao acelerar. O barro espremido pelas rodas agora só vai para onde há espaço, e fica lama normal à volta.

**A estrada já mostra o que fazes.** A percentagem da missão sobe a cada passagem do cilindro. Antes, cada troço só contava depois de calcado de lado a lado. O jogo também avisa onde a terra está molhada demais para calcar.

### 29 de dezembro de 2026

<table>
<tr>
<td width="50%"><img src="docs/apresentacao/mota_curva.jpg" alt="Mota de motocross numa curva"><br><b>Mota de motocross nova.</b> Modelada de raiz, com suspensão, corrente e travões que mexem. A roda da frente já não sai da forqueta quando se vira o guiador.</td>
<td width="50%"><img src="docs/apresentacao/niveis.jpg" alt="Quadrados de nível junto a uma estaca"><br><b>Linhas de nível mais finas.</b> Os quadrados junto às estacas são agora só um contorno e deixam ver o chão.</td>
</tr>
<tr>
<td><img src="docs/apresentacao/barragem_1.jpg" alt="Água a romper uma barragem de terra"><br><b>Água que leva a terra.</b> Uma barragem de terra pode romper: a água abre caminho, faz espuma e deixa o chão molhado.</td>
<td><img src="docs/apresentacao/buldozer.jpg" alt="Buldózer visto de baixo"><br><b>Buldózer mais seguro.</b> Já não trepa o monte que empurra, e a lâmina alivia sozinha a subir. Os grãos soltos também já não prendem depois da gravação automática.</td>
</tr>
</table>

**Terra solta que já não entra nas máquinas.** O chão já não cresce por dentro do cilindro quando lhe cai terra em cima: fica menos levantado e sai dali mais depressa. A mota tem agora a mesma proteção.

**Mota que aterra melhor.** O piloto corrige mais cedo no ar e a suspensão absorve a pancada, por isso já não cai ao saltar montes íngremes.

**Buldózer que não dá a volta.** Com a lâmina forçada para baixo, alivia quando a traseira perde apoio. O chão também já não dá saltos à frente da lâmina.

**Água e lama mais naturais.** A corrente escava mais fundo e mais largo na areia, com margens que caem. A lama despejada pelo camião espalha-se num só monte.

Também entraram roupa nova para as personagens, portas de cabina que se abrem, sons novos e a escolha das teclas.

## Como se joga

![Os quatro passos: marcar, escavar, transportar e nivelar](docs/apresentacao/ciclo.svg)

Recebes trabalhos, compras máquinas na loja e moldas o vale: abres estradas, nivelas terrenos e levas a terra de um lado para o outro. A pé, sobes para qualquer máquina e conduzes.

## As máquinas

| | |
|:---:|:---:|
| ![Buldózer](docs/apresentacao/buldozer.jpg)<br>**Buldózer** | ![Pá carregadora](docs/apresentacao/carregadora.jpg)<br>**Pá carregadora** |
| ![Escavadora](docs/apresentacao/escavadora.jpg)<br>**Escavadora** | ![Camião articulado](docs/apresentacao/camiao.jpg)<br>**Camião articulado** |
| ![Cilindro](docs/apresentacao/cilindro.jpg)<br>**Cilindro compactador** | ![Mota de motocross](docs/apresentacao/mota.jpg)<br>**Mota de motocross** |

Há ainda um reboque. As marcas são todas inventadas.

![Vista de dentro da cabina do buldózer](docs/apresentacao/cabina.jpg)

*De dentro da cabina, com as mãos nos comandos e a altura da lâmina no ecrã.*

## A terra

![Corte do terreno com terra vegetal, areia, argila, cascalho e rocha](docs/apresentacao/solo.svg)

- **Cada solo é diferente.** A areia escorre, a argila aguenta-se em blocos e o cascalho rola.
- **Grãos soltos de vários tamanhos** saltam da lâmina, caem do balde e juntam-se ao monte.
- **A água muda tudo.** Terra molhada pesa mais, cola e vira lama.
- **As máquinas deixam marcas:** rodados, lagartas e chão calcado.

![Rasto do camião na erva](docs/apresentacao/rasto.jpg)

## A água

![A água passa por cima de uma barragem de terra e alaga o vale](docs/apresentacao/barragem_2.jpg)

A água corre pelo terreno que moldaste. Se abrires uma vala, segue por ela. Se a barragem for fraca, leva-a.

## As pessoas

![Retratos de seis personagens do jogo](docs/apresentacao/pessoas.jpg)

Escolhes a cara, o cabelo, a roupa e o capacete.

![Cartaz ilustrado com três personagens](docs/apresentacao/cartaz.jpg)

## As paisagens

| | |
|:---:|:---:|
| ![Falésia ao sol da tarde](docs/apresentacao/falesia.jpg) | ![Pântano junto à falésia](docs/apresentacao/pantano.jpg) |

![Colinas e pinheiros ao fim da tarde](docs/apresentacao/colinas.jpg)

As imagens são tiradas do próprio jogo. A capa tem o título por cima, e o cartaz foi desenhado a partir de retratos do jogo.

## Como ajudar

1. Lê o [CONTRIBUTING.md](CONTRIBUTING.md): explica como compilar e testar.
2. Começa sempre pelo `main` atualizado e trabalha num ramo novo.
3. Vê em [docs/REVISAO.md](docs/REVISAO.md) o que falta fazer, por ordem de prioridade.

O jogo existe em português, inglês, francês e espanhol. O modo para jogar em rede local fica para o fim.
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

Os modelos realistas das pessoas e os movimentos capturados usam conteúdo da Epic Games, que não se pode redistribuir. Sem eles, o código usa uma personagem mais simples, gerada pelo próprio jogo. As fotografias acima mostram esses modelos, mas os ficheiros ficam de fora. O resto da pasta `Content` está aqui, guardado com Git LFS: usa `git clone`, porque o ZIP do GitHub pode não trazer estes ficheiros. Vê `Content/LEIA-ME.md`.

## Direitos

Por agora não há licença aberta: o código pode ser lido e melhorado através do GitHub, mas os direitos continuam do autor. As texturas de `Assets` são CC0.