# Resumo automático da análise

- Medições analisadas: **891**.
- Unidade de emparelhamento: repetição na mesma cena e tamanho.
- Resultado primário: `total_ms`, medido sem instrumentação por fase.
- Teste: Wilcoxon signed-rank exacto por inversão de sinais, aplicado aos log-rácios emparelhados.
- Efeito: correlação rank-biserial; incerteza descritiva do speedup por bootstrap emparelhado de 95%.
- Multiplicidade: correcção de Holm sobre as 54 comparações (2 implementações × 9 cenas/tamanhos × 3 configurações paralelas).
- As repetições são temporais sobre uma única cena gerada por condição; não são réplicas independentes da distribuição de cenas.
- O bootstrap e os testes descrevem diferenças condicionais às cenas fixas e não justificam generalização para populações de cenas.

A interpretação dos valores-p do Wilcoxon pressupõe diferenças independentes e simétricas. As repetições são temporais e podem partilhar ruído ambiental; os valores-p devem, por isso, ser interpretados com cautela e não como prova de generalização.

Os valores individuais estão em `paired_tests.csv`; medianas, quartis nearest-rank e dispersão estão em `descriptive_summary.csv`. Os SVG são gerados pelo mesmo script e não dependem de bibliotecas gráficas externas.

Valores de fase iguais a zero representam fases não disponíveis para aquela implementação, não tempos medidos iguais a zero. `profiled_total_ms` e as fases provêm de uma execução instrumentada separada de `total_ms`.

Após correcção de Holm, **0 de 54** comparações têm p-ajustado < 0,05. Esta contagem não substitui a leitura dos efeitos, intervalos e limitações acima.
