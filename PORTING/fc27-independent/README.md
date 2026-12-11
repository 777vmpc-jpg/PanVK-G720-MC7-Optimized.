# Runtime independente para FC 27 no Android

Este diretório contém só a primeira peça: leitura de metadados de um .nup local. Não contém código da EA, ROM, chaves ou código do Peanuts; não executa o jogo, não extrai arquivos e não abre pacotes criptografados.

## Validação que existe
- Formato público a55uka/nup, SPEC.md na revisão 92089de3.
- Cabeçalho v1, limites do índice e das tabelas, hash do índice e metadados dos pacotes (ID, versão, ExeFS/RomFS).
- O SHA-256 verifica integridade do índice, não autoria. O leitor ainda não valida a árvore inteira nem o conteúdo apontado por ela.
- A CI usa entradas sintéticas, sem arquivos comerciais.

## Fronteiras das próximas peças
1. Integrar o seletor de arquivos do Android (SAF) ao leitor e validar a árvore de arquivos em modo somente leitura, sem pedir acesso geral ao armazenamento.
2. Validar o carregador ARM64 do convidado com um programa de teste próprio. A memória, as chamadas ao sistema do Switch e o carregamento de módulos são componentes separados do leitor NUP.
3. Testar uma superfície Vulkan nativa na Mali-G720 antes de traduzir comandos. Depois comparar saídas de texturas, comandos e shaders, com testes fora do jogo, usando as APIs de gráficos do Android.
4. Só declarar compatibilidade após um teste real, do clique no ícone a uma partida offline, com o .nup local e sem reduzir a qualidade visual.

Referências: [especificação NUP](https://github.com/a55uka/nup/blob/92089de3/SPEC.md), [seletor de arquivos no Android](https://developer.android.com/training/data-storage/shared/documents-files), [Vulkan para engines nativas no Android](https://developer.android.com/games/develop/vulkan/native-engine-support).
