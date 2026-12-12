# FC 27: runtime independente para Android

O APK de diagnóstico é independente do Peanuts. Ele não contém jogo, chaves, firmware ou módulos da EA e não executa o FC 27.

- **Selecionar .nup local:** abre o arquivo selecionado pelo usuário em modo leitura e reconhece a base/atualização do FC 27, após verificar o índice. Não extrai, copia ou tenta executar conteúdo. O arquivo precisa estar disponível por um descritor local com acesso aleatório.
- **Testar ARM64 e Vulkan:** o interpretador de diagnóstico carrega um ELF AArch64 sintético incluído no app; testa MOVZ, ADD, um SleepThread de duração zero e o encerramento do convidado. Não dispara syscalls nativas do convidado. O resultado do programa (42) vai para uma transferência Vulkan e é lido de volta da memória do dispositivo.
- O teste Vulkan de CI roda no renderizador Mesa por software. O resultado na Mali-G720 deve ser medido no aparelho. Nenhuma chamada gráfica NVN ou shader do jogo é executado.

Compilar: confira o workflow [build-fc27-independent-apk.yml](../../.github/workflows/build-fc27-independent-apk.yml), que usa NDK r28c, JDK 17 e Gradle 8.14.3. O APK usa dev.mc7.fc27runtime e não substitui outros programas. A build de diagnóstico é assinada com a chave de debug, não com a chave de produção de outro projeto.

Próximas lacunas: leitor completo ExeFS/RomFS, carregador NSO/NRO e relocação, serviços Switch (IPC, memória, threads, arquivos e áudio/controle), tradução de comandos NVN e shaders para Vulkan, validação em uma partida offline no aparelho. A leitura de metadata e o teste sintético não atestam essas etapas nem desempenho.

Referências: [formato NUP](https://github.com/a55uka/nup/blob/92089de3/SPEC.md), [API pública de referência libnx](https://github.com/switchbrew/libnx/blob/master/nx/include/switch/kernel/svc.h), [Vulkan Android](https://developer.android.com/ndk/guides/graphics/getting-started).

## Build NSO 0.2
A seleção procura ExeFS/main da atualização do FC 27, valida intervalos no contêiner e mostra o Build ID e os tamanhos das seções NSO. Suporta extensão NUP RAW e Zstandard em fluxo; lê até 64 bytes da seção de código RAW ou LZ4. Se a seção usa ZBIC, mostra o formato e não tenta tratá-lo como Zstandard padrão. Não valida ainda todos os hashes de conteúdo e não executa NSO. O pacote dev.mc7.fc27runtime.nso pode ser instalado ao lado da primeira build, sem substituir o aplicativo anterior.
