# Grelha uniforme e LBVH para deteção paralela de colisões

**Autor:** Dário Batista (60241)

**Unidade curricular:** Programação Paralela e Concorrente

**Curso:** Mestrado em Engenharia Informática, Faculdade de Ciências, Universidade de Lisboa

Este repositório contém as implementações, testes e dados de um estudo
experimental de *broad-phase* de colisões entre caixas delimitadoras alinhadas
com os eixos (AABBs) 2D. Compara-se uma grelha uniforme com uma hierarquia
linear de volumes delimitadores construída a partir de códigos de Morton
(LBVH). Contacto entre arestas ou pontos conta como sobreposição.

> **Artigo final:** [`result/paper.pdf`](result/paper.pdf). A fonte LaTeX está em
> [`paper/paper.tex`](paper/paper.tex); proposta e check-in são checkpoints.
> **Apresentação:** [`result/slides.pdf`](result/slides.pdf), fonte em
> [`slides/slides.tex`](slides/slides.tex).

## Perguntas do estudo

1. Como varia o tempo de construção e geração de pares com o número de workers?
2. Como variam os resultados entre cenas uniformes, agrupadas e com objetos de
   dimensões variáveis?

O foco é comparar estas implementações e configurações concretas, não afirmar
uma superioridade universal de grelhas ou BVHs.

## Resultados experimentais disponíveis

O CSV comparativo contém 891 medições: três tipos de cena, três tamanhos
(10 000, 40 000 e 80 000 AABBs), nove configurações e onze repetições por
configuração. As repetições reutilizam a mesma cena gerada para cada par
tipo/tamanho; não são onze cenas independentes.

Como resumo descritivo, para 80 000 objetos, a mediana do tempo total da LBVH
paralela na melhor configuração observada foi:

| Cena | LBVH com 1 worker | Melhor configuração paralela observada | Speedup descritivo |
|---|---:|---:|---:|
| Uniforme | 32,333 ms | 9,759 ms (8 workers) | 3,31× |
| Agrupada | 40,293 ms | 11,608 ms (16 workers) | 3,47× |
| Dimensões variáveis | 37,982 ms | 11,758 ms (8 workers) | 3,23× |

Estes valores são medianas das repetições e o speedup é uma razão entre
medianas; não são resultados dos testes inferenciais. A grelha paralela é
geralmente mais lenta do que a sequencial;
há uma exceção descritiva na cena de dimensões variáveis com 80 000 objetos,
em que 4 e 8 workers dão uma melhoria pequena. O merge sequencial e a gestão
dos mapas locais são custos importantes desta implementação. A LBVH paralela
apresenta escalabilidade sublinear; a ordenação global continua sequencial.

O script de análise calcula estatísticas emparelhadas e produz os gráficos
listados abaixo. Como cada condição tem uma única cena gerada, os testes e
intervalos descrevem variação temporal **condicionada a essas cenas**; não
permitem inferir variabilidade entre cenas da mesma distribuição.
Os testes emparelhados pressupõem diferenças independentes e simétricas; a
validade inferencial é limitada por se tratarem de repetições temporais sobre
uma única entrada por condição.
Na análise incluída, nenhuma das 54 comparações passa o limiar de 0,05 após a
correcção de Holm.

## Entregáveis e ficheiros principais

- **Dados comparativos crus:** [`data/broadphase_benchmark.csv`](data/broadphase_benchmark.csv)
- **Dados preliminares da grelha:** [`data/preliminary_grid_benchmark.csv`](data/preliminary_grid_benchmark.csv)
- **Análise reproduzível:** [`data/analyze.py`](data/analyze.py)
- **Resultados derivados:** [`data/`](data/)
- **Manifesto do ambiente:** [`data/experimental-environment.md`](data/experimental-environment.md)
- **Artigo final (PDF):** [`result/paper.pdf`](result/paper.pdf)
- **Fonte do artigo:** [`paper/paper.tex`](paper/paper.tex)
- **Apresentação (PDF):** [`result/slides.pdf`](result/slides.pdf)
- **Fonte da apresentação:** [`slides/slides.tex`](slides/slides.tex)
- **Proposta:** [`paper/proposal.tex`](paper/proposal.tex)
- **Check-in:** [`paper/progress-checkin.tex`](paper/progress-checkin.tex)
- **Testes:** [`tests/test_broadphase.cpp`](tests/test_broadphase.cpp)

O CSV da grelha é um resultado preliminar do checkpoint e usa cenas/sementes
diferentes do benchmark comparativo; não deve ser combinado com ele como se
fosse a mesma campanha.

## Verificação rápida

Dependências: compilador C++17, GNU Make e threads POSIX para o código;
Python 3 e `librsvg`/`rsvg-convert` para análise e gráficos; Nix para o
ambiente LaTeX do artigo. O `flake.nix` fornece `acmart`, `latexmk`, pdfLaTeX
e BibTeX; `make paper` entra automaticamente nesse ambiente.

```sh
make test
make smoke
make analysis
make paper
make slides
```

- `make test` verifica as implementações sequenciais e paralelas contra força
  bruta, incluindo cenas extremas e casos de contacto.
- `make smoke` executa uma medição pequena; os tempos do smoke test não são
  resultados do estudo.
- `make analysis` valida o CSV completo e regenera tabelas e gráficos (SVG e
  PDF) diretamente em `data/`.
- `make paper` regenera a análise e compila `paper/paper.tex` com o template
  `acmart`/`sigplan`; o PDF entregue fica em `result/paper.pdf`. Se o
  `latexmk` já estiver no `PATH`, pode evitar-se o Nix com
  `make paper TEX_ENV=''`.
- `make slides` compila a apresentação Beamer com o tema Metropolis; o PDF fica em
  `result/slides.pdf`. Se o `latexmk` já estiver no `PATH`, use
  `make slides TEX_ENV=''`.

O benchmark completo pode ser repetido com:

```sh
make -s benchmark > /tmp/broadphase_benchmark.csv
```

O comando não substitui o CSV versionado. Para comparar com os dados incluídos,
reproduza também a configuração de threads e ambiente descritos no manifesto.
O programa escolhe automaticamente até três potências de dois compatíveis com
`std::thread::hardware_concurrency()`; noutra máquina, o desenho pode diferir.
O benchmark completo demora significativamente mais do que o smoke test.

Os intermediários de compilação ficam em `build/latex/`, ignorados pelo Git.

## Como ler os dados

Cada linha de `broadphase_benchmark.csv` é uma repetição de uma configuração.

- `total_ms`: tempo total sem instrumentação por fase; métrica primária.
- `profiled_total_ms`: tempo total de uma execução instrumentada separada.
- colunas `*_ms`: tempos de fase dessa execução instrumentada.
- `pair_count`: pares sobrepostos devolvidos, **não** número de candidatos
  geométricos testados.
- `seed`: semente determinística usada para gerar a cena.
- `threads`: máximo de workers solicitado.
- `repetition`: índice temporal iniciado em zero.
- colunas de fase iguais a zero: fase não disponível nessa implementação; não
  representam um tempo medido igual a zero.

O CSV conserva os tempos crus. As tabelas derivadas usam quartis nearest-rank
para descrição; os intervalos bootstrap usam percentis interpolados.
Os testes em `paired_tests.csv` são exactos por inversão de sinais sobre os
log-rácios emparelhados, com correcção de Holm.

## Implementações

- **Grelha sequencial** (`src/uniform_grid.cpp`): insere cada AABB em todas as
  células tocadas, testa os ocupantes e ordena/remove duplicados.
- **Grelha paralela:** usa mapas e buffers locais por worker; consolidação dos
  mapas, ordenação e deduplicação permanecem sequenciais.
- **BVH Morton sequencial** (`src/morton_bvh.cpp`): ordena códigos Morton e
  divide intervalos recursivamente por prefixos comuns.
- **LBVH paralela:** paraleliza geração dos códigos, topologia, propagação de
  limites e consultas; a ordenação global e a ordenação final de pares são
  sequenciais.
- **Força bruta:** referência que testa os `n(n-1)/2` pares.

O benchmark compara implementações completas, incluindo as suas escolhas de
estruturas de dados e gestão de memória. A grelha usa célula de lado 1,0; não
foi feita uma pesquisa de parâmetros para cada cena.

## Mapa do repositório

```text
src/collision/       Interfaces C++ e headers do domínio
src/                 Implementações e benchmarks
tests/               Testes funcionais contra força bruta
data/                CSVs, análise, manifesto e gráficos
paper/               Artigo final, proposta, check-in e bibliografia
slides/              Fonte LaTeX Beamer da apresentação
result/              PDFs do artigo final e da apresentação
build/               Binários e artefactos locais (ignorado pelo Git)
```

## Limitações conhecidas

- uma máquina e uma configuração de software;
- uma cena fixa por tipo e tamanho, com onze repetições temporais;
- densidade aumenta com o número de objetos;
- a cena variable-size altera simultaneamente dimensão média e dispersão;
- parâmetro da grelha fixo, sem afinação por cena;
- AABBs sintéticos 2D, que não representam todos os motores ou cargas reais;
- partes sequenciais e custos de gestão específicos destas implementações.

Estas limitações devem acompanhar qualquer interpretação dos resultados.

## Utilização de ferramentas de IA

O enunciado permite ferramentas de IA desde que a sua utilização seja
declarada. Nesta preparação foi utilizada assistência de IA para revisão do
código/metodologia, implementação da análise e preparação de uma primeira
versão do relatório e desta documentação.
O estudante é responsável por rever e conseguir explicar todo o conteúdo
submetido; a declaração final no relatório deve refletir fielmente o uso
efetivo.
