# Ambiente e proveniência experimental

## Campanha comparativa

O ficheiro `data/broadphase_benchmark.csv` foi modificado em
**2026-12-02 20:15** (hora local do sistema de ficheiros). O CSV regista
`hardware_threads=16`, mas não serializa o modelo do processador, o commit,
nem todos os detalhes do ambiente. Os dados não permitem provar por si só
qualquer metadado que não esteja registado nas linhas.

Os seguintes valores foram verificados no ambiente deste repositório durante
a auditoria. São compatíveis com a campanha e com o check-in anterior, mas,
como não foram gravados pelo executável junto de cada amostra, devem ser
tratados como metadados documentais, não como campos auto-verificados do CSV:

| Elemento | Valor verificado/documentado |
|---|---|
| CPU | AMD Ryzen 7 5700X, 8 núcleos físicos, 16 threads lógicas |
| Sistema | Linux x86_64; kernel observado `6.18.66-1-lts` |
| Compilador observado | GCC 16.2.1 |
| Flags por omissão do Makefile | `-O2 -g -std=c++17 -Wall -Wextra -Wpedantic -pthread` |
| Governor observado | `powersave` |
| Driver/EPP observados | `amd-pstate-epp` / `balance_performance` |
| Afinidade/isolamento | não configurados |
| Threads no CSV comparativo | 1, 4, 8 e 16 workers |
| Repetições | 11 por configuração, sobre a mesma cena gerada |
| Aquecimento | uma chamada normal e uma instrumentada por configuração |
| Ordem | rotação cíclica das configurações entre repetições |
| Célula da grelha | 1,0 unidades do mundo |
| Cenas | uniforme, quatro clusters e dimensões variáveis |
| Tamanhos | 10 000, 40 000 e 80 000 AABBs |
| Temporização | `std::chrono::steady_clock` |

O estado de energia não fixa uma frequência constante. Não foi usada afinidade
de CPU nem isolamento da máquina, pelo que frequência dinâmica, SMT, escalonador
e carga exterior podem afetar os tempos.

## Parâmetros das cenas

- Uniforme: centros em `[-500,500]²`, extensões por eixo em `[0.1,0.9]`.
- Agrupada: quatro centros em `(±150,±150)`, desvio padrão 35 e as mesmas
  extensões da cena uniforme.
- Dimensões variáveis: centros uniformes em `[-500,500]²`, extensões por eixo
  em `[0.1,3.0]`.
- A semente deriva do tamanho e do tipo de cena; está registada em cada linha
  do CSV.

A distribuição variable-size tem dimensão média superior à uniforme. O desenho
não isola o efeito da variância mantendo constantes tamanho médio, densidade ou
número de sobreposições.

## Integridade, limites e reprodução

O CSV contém 891 linhas de dados e 81 grupos (cena, tamanho, implementação e
threads), com onze repetições em cada grupo. `data/analyze.py` verifica
colunas, valores finitos, chaves duplicadas, grupos e índices de repetição
antes de produzir resultados.

O executável gera uma cena uma vez por combinação de tipo/tamanho e repete os
tempos sobre a mesma entrada. Assim, as onze observações são repetições
temporais emparelháveis, não onze cenas independentes. As inferências estatísticas
do script `data/analyze.py` são condicionais às cenas fixas.

As distribuições da biblioteca padrão C++ podem diferir entre implementações
da biblioteca, apesar da mesma semente. O CSV fornecido preserva os tempos e
sementes da campanha; repetir o comando noutra máquina não garante cenas
idênticas nem tempos idênticos.

O CSV preliminar da grelha em `data/preliminary_grid_benchmark.csv` usa outro
gerador/semente e não deve ser combinado com a campanha comparativa como se
fosse uma medição emparelhada.
