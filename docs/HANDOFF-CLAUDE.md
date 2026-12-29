# Passagem de contexto para uma nova sessão do Claude

Leia este arquivo inteiro antes de responder. Ele resume uma conversa longa que continua aqui.

## Regras de conversa
- Responder sempre em **português**, curto e direto.
- Sempre que houver build novo, mandar o link do run do GitHub Actions.
- O usuário **não quer APK**: preferir sempre correções só no driver (ID9).
- Nunca fazer commit da keystore (`*.jks`, senhas). Nunca colocar dados de jogo, chaves ou dados pessoais no repositório ou em pedidos externos.
- Commits sem linhas de coautoria de IA.
- Não reconstruir patches privados de terceiros (faux123).
- Testar **uma opção por vez**, sempre do mesmo ponto do jogo, e pedir: vídeo + `.7z` do log do Peanuts + `mc7_display_...txt`.
- **Pedido do usuário (12-09, vale sempre):** a próxima build já sai com uma alteração **completa** (várias correções plausíveis juntas, não uma de cada vez); não mandar textos longos nem avisos, só analisar, executar e entregar o link do run com o essencial (o que mudou numa linha, o que enviar de volta, "não testado em aparelho").
- Conferir na **primeira linha** do `mc7_display_...txt` a versão do driver. O usuário várias vezes testou com a versão antiga (118.40.56) sem perceber.

## Aparelho e jogos
- POCO X7 Pro, MediaTek MT6899, GPU **Mali-G720 MC7**, Android 17 (HyperOS 4), SDK 37.
- Emulador: **Peanuts Native** 0.1.11 (`dev.nxnative.android.peanuts`), replay NVN → Vulkan.
- Jogos: FC 27 `0100C49025D3E000`, Hogwarts Legacy `0100F7E00C70E000`, TOTK `0100F2C0115B6000`, DRAGON BALL Sparking! ZERO `010035F022078000`.
- Drivers no Peanuts: **ID9 = "MC7 Mali Vendor HAL Bridge"** (nosso wrapper sobre o `/vendor/lib64/hw/vulkan.mali.so` da Arm); ID20 = PanVK.

## Repositório e build
- Repo: `777vmpc-jpg/PanVK-G720-MC7-Optimized.` (o nome termina com ponto; para clonar: `https://github.com/777vmpc-jpg/PanVK-G720-MC7-Optimized..git`).
- Branch de trabalho: **`p40-99-nc3l1-v6-crowd-guard`** (antes `p40-push-emulation`).
- Código do driver: `PORTING/vendor-wrapper/` (principal: `mc7_vendor_hal.c`; módulos `mc7_*.h`).
- Workflow: `.github/workflows/build-mc7-vendor-wrapper.yml`. O build é disparado manualmente:
  `gh workflow run build-mc7-vendor-wrapper.yml --repo "777vmpc-jpg/PanVK-G720-MC7-Optimized." --ref p40-99-nc3l1-v6-crowd-guard`
  (cota de artefatos cheia: o zip sai como prerelease `mc7-<versão>-run<id>`).
  Ver status: `gh run list --repo "777vmpc-jpg/PanVK-G720-MC7-Optimized." --limit 3`
- A cada build, subir a versão em **três lugares**: string do cabeçalho em `mc7_vendor_hal.c` (`"... 118.40.NN | native ID9 bridge"`) e `packageVersion` + nomes do zip/artefato no workflow. Um `sed -i 's/118\.40\.NN/118.40.MM/g'` nos dois arquivos resolve.
- O build usa `-Wall -Wextra -Werror`: variável não usada quebra o build.
- Link de cada build: `https://github.com/777vmpc-jpg/PanVK-G720-MC7-Optimized./actions/runs/<id>`.

## Versões recentes do driver ID9
| Versão | Run | O que mudou |
|---|---|---|
| 118.40.54 | 47589871203 | `MC7_DENORM=1` (DenormPreserve em todo shader) |
| 118.40.55 | 47591912085 | `MC7_DEFER_DESTROY=1` (adia destruição de imagens/views pequenas) |
| 118.40.56 | 47593453961 | `MC7_TBUF_REFRESH=1` (piorou; deixar desligado) |
| 118.40.57 | 47597085393 | `MC7_DRAW_LIST` grava janela limitada após `MC7_DRAW_DELAY` s (ainda deu tela preta no Hogwarts) |
| 118.40.58 | 47597813227 | `MC7_PIPE_LIST=1`: lista pipelines na criação, sem ganchos de draw → `Download/MC7/pipelines_list.txt` |
| 118.40.59 | 47598859316 | `MC7_SHADER_DUMP=2`: exporta só shaders compute |
| 118.40.60 | 47625684888 | `MC7_SG32=1/2/3`: informa subgrupo de 32 lanes ao Peanuts (1 = fragment, 2 = fragment+compute, 3 = compute) e liga `DM_VK_QUAD_SHFL=1` |
| 118.40.62 | — | Emulação de feedback loop ligada por padrão no Hogwarts (`MC7_FBL_EMU=0` desliga) |
| 118.40.64 | — | `MC7_3D_FLAT=1` (deu tela preta; não usar) |
| **118.40.65** | **47651941417** | **Os 16 shaders compute de névoa volumétrica do Hogwarts viram no-op por padrão** (`MC7_HOGWARTS_FOG=1` mantém a névoa) |

## Arquivos de diagnóstico no celular
- `Download/MC7/` (só existe com alguma opção de dump/lista ligada): `dump/<hash>.spv`, `patches/<hash>.spv` (substitui módulo pelo hash FNV-1a64 do SPIR-V), `pipelines.txt`, `pipelines_list.txt`, `draws.txt`.
- Log do driver: `Download/MC7-Logs/mc7_display_*.txt` (limite de 8 MB).
- Log do Peanuts: `.7z` com `<titleid>-<data>.log` (o usuário exporta pelo app).

## FC 27: torcida piscando (não resolvido)
- Os torcedores e as pessoas fora do campo piscam no início da partida, na animação do juiz e quando o jogador não está com a bola. Acontece no ID9, no PanVK e no Peanuts 0.1.11 original.
- VS da torcida: `e38404aa6d2bcaa9` (instanciado, ~257 instâncias por draw). `MC7_HIDE_VS=e38404aa6d2bcaa9` faz a torcida sumir, mas as placas coloridas continuam. FS da arquibancada: `25847b9f4e6e7779`.
- A torcida lê dados por instância via "buffer textures" (imagens de 16384 texels por linha, copiadas pelo `vka_tbuf.c` do Peanuts).
- Descartado: dual-source, DenormPreserve, patch de escala de render, draws pulados por pipeline assíncrono, re-cópia das buffer textures (`MC7_TBUF_REFRESH` piorou).
- `MC7_DEFER_DESTROY=1` melhorou um pouco.
- Melhor configuração até agora: ID9 + 30 fps + escala 2x + `MC7_DEFER_DESTROY=1`.
- Referência: o MaliPeanutGPT (`Elphari97/peanuts-native-mali`) lista "flicker de luz/exposição no FC27" como problema conhecido.

## Hogwarts Legacy: sombras e luz erradas (investigação atual)
- Com `MC7_DENORM` + `MC7_DEFER_DESTROY` + `MC7_HOGWARTS_SYNC` ligados, apareceu um bloco preto com borda azul no céu, no penhasco depois da caverna. **Com o ambiente limpo, o bloco some.** Para o Hogwarts, deixar o Ambiente extra vazio.
- No ambiente limpo, o personagem **não projeta sombra** no pátio, e a parede de pedra mostra **retângulos de luz com borda reta**.
- `draws.txt` (driver .56) mostra ~2.700 draws só de profundidade por quadro (D24S8 = VkFormat 129 e D32F = 126). Os passes de sombra existem e são desenhados.
- `MC7_DRAW_LIST` dá **tela preta** no Hogwarts, mesmo na versão .57. Usar `MC7_PIPE_LIST` no lugar.
- **Pista principal:** o log do Peanuts mostra a biblioteca de shaders do Hogwarts montada para **subgrupos de 64 lanes**. A Mali tem subgrupo fixo de **16**, e o Peanuts não consegue fixar o tamanho. Então ele reescreve **todo shader com operações de subgrupo como subgrupos de 1 invocação** (`vka_shader.c` `sg_plan` / `single_lane`, `vka_spvpatch.c` `vka_spv_subgroup_single`).
  - O aviso no log é limitado a 8 linhas, então são mais shaders do que aparece.
  - Os shaders compute `fe9df5f7d8a06ff7` e `86aef1f38321c21d` leem texel buffers de 30720 e 983040 bytes, com cara de lista de luzes por bloco. Uma reescrita de 1 lane quebrada explicaria os retângulos de luz e as sombras.
  - Os 1.770 VS/FS exportados não têm nenhuma capability de subgrupo, o que é coerente com a reescrita.
- **Teste pendente (driver 118.40.60):** `MC7_SG32=1`, depois `2`, depois `3`, um por vez, no pátio e na parede de pedra. Pedir vídeo + `mc7_display` com a linha `P41 subgroups reported as 32 lanes`. Pode dar defeito pior ou tela preta.
- Outros testes já disponíveis: `MC7_PIPE_LIST=1` e `MC7_SHADER_DUMP=2`, para ver os pipelines de sombra e os shaders compute de luz.

### Resultado (118.40.61–65)
- `MC7_SG32` 1/2/3, sincronização, feedback loop, shaders de ruído, injeção do light grid (`e46d9341679b3e90`, `b2ba5ef1fa6143d6`), sombra do sol, histórico e filtragem dos volumes: **nenhum é a causa**.
- **Causa:** os 16 shaders compute de *light scattering* da névoa volumétrica (4x4x4, dois volumes RGBA16F de 28x16x64). Com eles vazios, os blocos quadrados somem e as sombras ficam certas. Perde-se a névoa e os raios de luz, e algumas áreas ficam mais escuras.
- Hashes: `0a4b689403f966eb 127b85027a354d8a 2da9733debad4268 41bd450effb03f20 430db5dd5445cb22 4420891a7999bde9 73b042a22999865c 8ebb93e5db3554e0 9420b5783138298d 9f699474a96265fb bf481d75c0bc62df ceba3eb55d0767cd d50d368b6aa7c466 e7723325a335802c f4892419743fdcaf f5180b57a4af3260`.
- Desde a 118.40.65, o driver troca esses módulos por um compute vazio (`mc7_shader_io.h`, `mc7_hl_fog_nop`). Não precisa mais da pasta `Download/MC7/patches`.
- Hipótese ainda não testada para recuperar a névoa: as escritas `image3D` caem na imagem errada por causa da emulação de push descriptors (`MC7_PUSH_EMU=0`).

### Resultado (118.40.66–75)
- A causa dos blocos das paredes não era a névoa: era a **Mali convertendo** texel buffers inteiros lidos como float (teste de GPU da .69: leitura float de view R32UI dá 1 → 1.0). O faux123 corrigiu o mesmo no PanVK 1.1.8.
- Correção na .70/.73: **gêmeo float** para views R32/RG32/RGBA32 UINT/SINT (`mc7_tbuf_twin.h`) e leituras só de bits retipadas para uint (`mc7_tbuf_bits.h`). As paredes da caverna ficaram certas. Ligado por padrão no Hogwarts.
- O teste de GPU também mostrou: escrita float sem formato em view R32UI e escrita uint sem formato em view R32F **convertem** na Mali. `isnan`, `isinf`, float→int e float→uint batem com o Switch. `MC7_SBUF_BITS=1` piora (pontilhado): fica desligado.
- Ainda errados na .73: blocos de 64 px no **piso do banco**, mancha azul/preta no **céu** (borda em degraus também na grade de 64 px) e blocos de ~45 px da **névoa** (volume 28x16x64).
- Diferenças de log PanVK × Mali que sobram: null descriptors (sim × não), alinhamento de storage (4 × 64), GPL. O Peanuts não põe barreira entre dispatches seguidos ("Dispatch order") e estreita as barreiras do jogo (`vka_gbar.c`).
- **118.40.75 (um teste só):** dispatches entre barreiras completas (`mc7_serial.h`, `MC7_SERIAL_DISPATCH=0` desliga); snapshots da grade de luz e dos registros de luz a cada 20 s (`lgrid_*`), leitura dos volumes 3D da névoa com contagem de NaN/inf (`fog_*`, `MC7_FOG_SCAN=0` desliga), teste de GPU com contas em denormais e buffer de 1 MiB, e propriedades de float controls do driver (`mc7_diag75.h`).

### Causa dos blocos do banco, do céu e da névoa (118.40.75 → .76)
- O teste de GPU da .75 mostrou que **o OR atômico num texel buffer falha a partir do elemento 65.536** na Mali (0/16). Leituras e escritas normais nesses índices funcionam (16/16). As barreiras completas (`MC7_SERIAL_DISPATCH`) não mudaram nada.
- As grades de luz lidas do jogo confirmam: todo bloco com slots abaixo de 65.536 tem as luzes certas, e **todo bloco acima tem só zeros** (listas A e B). A grade tem 7680 blocos × 32 slots = 245.760 elementos, montada com `imageAtomicOr` em `e46d9341679b3e90` / `b2ba5ef1fa6143d6`. Esses blocos acendem com a luz 0 no lugar das suas, o que dá os quadrados de 64 px, a mancha do céu (blocos distantes) e a névoa errada.
- **Correção (118.40.76, `mc7_tbuf_atom.h`):** todo atômico sobre `OpImageTexelPointer` de imagem Buffer vira `if (índice < 65536) atômico; else ler / operar / escrever`. É exato quando uma thread é dona da palavra, como na grade de luz. Fica ligado no modo Peanuts; `MC7_TBUF_ATOMIC=0` desliga. Validado no lavapipe com todas as operações atômicas, e no CI (`test_tbuf_atom`).
- `MC7_SERIAL_DISPATCH` e `MC7_FOG_SCAN` passaram a ser opcionais. A grade de luz continua sendo lida a cada 20 s, para confirmar a correção.

### Otimização e ultrawide (118.40.78)
- **FC 27, gargalo principal:** nos logs do host (12-05), cada `vkCmdDraw` leva ~2 ms no driver da Arm (425 draws = 827 ms por quadro; encoder bloqueado ~3,6 vezes por draw). No PanVK são 0,01–0,2 ms; no Hogwarts, 5,6 µs. O FC troca o vertex input dinâmico antes de 86 % dos draws (Hogwarts 23 %).
- 118.40.78: o FC roda **sem vertex input dinâmico** por padrão (o host põe o layout nos pipelines; `MC7_DYN_VIN=1` volta). Cada draw é cronometrado e classificado pela mudança de estado anterior; uma linha `P42 draws in 10 s` a cada 10 s (`mc7_draw_time.h`, `MC7_DRAW_TIME=0` desliga).
- Passes de SPIR-V com checagem rápida: o de atômicos ficou ~9x mais rápido em módulos sem `OpImageTexelPointer`; o de bits ~22 %.
- **Ultrawide (teste):** pacote separado "UW TEST" (`-DMC7_UW_BUILD=1`, `mc7_uw.h`). Vertex shaders com atributos e transformação ganham `gl_Position.x *= k` (spec constant 19779). Pipelines com alvo de cor ou depth com stencil recebem k = (16/9)/aspecto da tela. Usar com "Esticar" no Peanuts. Limites: culling do jogo nas bordas, efeitos que reconstroem posição pela profundidade ficam errados nas laterais.

### Um build só, ultrawide no FC e no DB, DB abrindo (118.40.79)
- **Um pacote só** (o usuário não quer dois): o ultrawide liga sozinho no FC 27 e no Sparking! ZERO (`MC7_UW=0/1` vale para qualquer jogo). O nome do driver continua "... ID9", então o cache de pipelines do Peanuts (`vk_pipelines-<pasta do driver>-fp0.bin`) é o mesmo dos builds normais.
- **Ponteiro sobre o jogador e tela inicial do FC:** na .78 só eram comprimidos shaders com atributos e ≥ 12 operações. O FC desenha o ponteiro e partes do HUD puxando vértices de buffers, sem atributos (`b07f0d1514c720c7`, `dcb70c3ce8cdc256`, com matriz 4×4), e a interface 2D ficava metade comprimida (`11c659b9888874ac`, muitas operações) e metade não (`2957707031ad6c4a`, pixel → NDC). Agora a classe sai do `gl_Position.w`: **w calculado = 3D** (comprimido sempre, com ou sem atributos); **w constante + atributos = 2D** (só no FC, `MC7_UW_UI=0/1`). O 2D ganha a regra de borda (vértice com |x| ≥ 0,999 w fica onde está, para quads de tela cheia continuarem cheios) e um pipeline gêmeo com k, usado só enquanto o alvo tem formato de tela (16:9 ± 3 %, ≥ 320×180); atlas de glifos e texturas ficam como pedidos. Nos dumps do FC: 249 módulos 3D, 18 2D; os 267 passam no `spirv-val`. Teste no lavapipe: no alvo 320×180 o quad interno vai de 192..256 px para 186..236 e a faixa de tela cheia continua 0..319; no alvo 256×256 nada muda.
- **DB Sparking! ZERO:** 203 de 205 colocações de pool falhavam ("VMA validation failed: source=1 target=0"; no host "placed map -5 … the GPU does not see it"). O host põe os pools de código de shader num arquivo por padrão em celular com menos de 9 GiB (`DM_MEM_FILEBACK_KINDS` vazio = "shader"), e a validação só aceitava destino compartilhado com "texture" escrito. Agora aceita peça compartilhada e não executável sempre que `DM_MEM_FILEBACK` não é 0 (`mc7_fb_shared_target`).
- **Quedas de FPS no FC (12-06, 118.40.78):** no menu 57–60 fps; na partida (≈1300 draws) 2–25 fps. Causas nos logs: GPU 20–30 ms por quadro (p50), CPU caindo de 3,2 para 1,6 GHz, memória livre 400–600 MB com ~6.400 faltas de página maiores por segundo, cache de imagens do host cheio (1,2 GB, 583 MB criados e 414 MB descartados entre duas linhas) e a thread de replay esperando núcleo (184 ms num quadro). Nossos draws custam ~1 µs. Próximo passo possível: texturas BC1/BC3/BC7 decodificadas ocupam 4–8× (RGBA8); transcodificar para ETC2/ASTC reduziria a memória.

### Texturas do DB, tela cheia de verdade, sombras (118.40.80)
- **Chão e pedras do DB (preto com ruído azul e quadrados amarelos):** o Unreal comprime as páginas da Runtime Virtual Texture na GPU numa imagem inteira (R32G32B32A32_UINT 1122×1122) e o host copia para a textura BC3 4488×4488 ("bc alias sync", `vkCmdCopyImage`). Aqui a BC fica decodificada (RGBA8), então a cópia gravava bits crus. Agora `mc7_bc_copy_from_image` lê os blocos para um buffer temporário (em faixas de até 2 MiB) e passa pelo mesmo decodificador de GPU dos uploads.
- **Barras nas laterais (intro EA, menus do FC, Slate do Unreal):** camadas ortográficas desenhadas com shader 3D (w calculado = 1) eram comprimidas inteiras. A regra de borda vale também para 3D quando w = 1.
- **Gêmeos para tudo:** cada pipeline com o shader marcado é criado como pedido (k = 1) e de novo com k; o gêmeo só é usado com viewport 16:9 (±3 %, ≥ 320×180; sem viewport, a área de render). Sombras, reflexos, cube maps e atlas ficam normais; prepass de profundidade da tela é comprimido junto com os passes de cor (na .79 o filtro "cor ou stencil" deixava prepass sem stencil fora e comprimia shadow maps com stencil). k fica fixo no primeiro valor.
- Lavapipe: 2D e 3D ortográfico mantêm a faixa de tela cheia e comprimem o quad interno só em viewport 16:9 (inclusive 320×180 dentro de alvo 640×180); 3D em perspectiva comprime tudo em 16:9; nada muda em 256×256 nem em viewport 180×180.
- Continua: efeitos que reconstroem posição pela profundidade nas laterais; torcida piscando (anterior ao ultrawide). `MC7_UW=0` no Ambiente extra desliga o ultrawide do jogo.

### 118.40.81
- Retorno da .80 (12-07): jogadores pretos e replays normais; DB com chão certo. Faltavam: menus do FC ainda com barras e sombras no chão deslocadas para fora do centro.
- **Sombras:** pipelines com profundidade D16 (mapas de sombra; FC e Unreal desenham a cena com 24/32 bits) nunca ganham gêmeo comprimido, mesmo com viewport 16:9.
- **Menus do FC:** shaders 3D sem atributos (UI que puxa vértices de buffers: `b07f0d1514c720c7`, `dcb70c3ce8cdc256`) mantêm a regra de borda para qualquer w; na .80 só valia para w = 1 e a composição dos menus continuava comprimida.
- **Torcida piscando:** `MC7_DEFER_DESTROY` ligado por padrão no FC (0 desliga).
- Se as sombras do chão continuarem deslocadas, a causa é a reconstrução de posição pela profundidade (sombra em espaço de tela), limite do método.
- DB: os travamentos nos menus são do host (CPU da thread de replay em "new images … with their first content", 1,5–3,8 s), não de pipelines; nada nosso aparece nesses quadros.

### 118.40.82
- Retorno da .81 (12-07): menus e intro do FC ainda com bordas; sombras dos jogadores longe deles; torcida piscando; marcador demorando a aparecer; DB demorando a abrir.
- **Sombras e luz do FC:** a máscara de sombra (`5eaf3662815ee289`, caixas com o VS `94f589fbb4304b6e`, alvo R8) e os passes de luz (`e8168b95c6eede16`, `021a26dd10ffbdda`, `dddcd506038cd9b3`, `462952de692c031e`, `375b0fbc0cc41841`, `79b0bdc5e702ddac`, `aa817bc1a325d1ca`) fazem `ndc_x = fma(gl_FragCoord.x / escala, 2, -1)` e multiplicam numa matriz (volta ao mundo ou direto no shadow map). Na imagem comprimida esse pixel mostra a cena em ndc/k, daí a sombra afastada para os lados. `mc7_uw_fs`: esses valores (vindos só de FragCoord.x, sem textura nem input, usados só em aritmética) são multiplicados por uma spec constant (SpecId 19780, 1/k no gêmeo). Pipelines com esses FS ganham gêmeo mesmo com VS normal. Nos dumps do FC: exatamente esses 8 FS; lavapipe confirma o 1/k só em viewport 16:9.
- **Bordas nos menus/intro do FC:** essas cenas acabam na borda 16:9 (sala, logo); comprimidas sobra vazio nas laterais. No FC os gêmeos só são usados durante partida: o VS da torcida (`e38404aa6d2bcaa9`) desenhado nos últimos 10 s (`MC7_UW_GATE=0` usa sempre). Fora da partida a imagem fica só esticada.
- **Marcador demorando:** o gêmeo é compilado numa thread ao lado do pipeline (menos espera para o draw); nas threads "vk-prewarm" continua em sequência para não disputar CPU no carregamento.
- Torcida piscando continua sem causa no driver (acontece também no Peanuts original).

### 118.40.85 (torcida do FC 27 no Peanuts Native)
- Log do host (12-09, 0.1.11, driver 118.40.84): as imagens da torcida são `texture serial 4274 16384x34 format 0x2e` e `4426 16384x14`; o jogo escreve o storage delas com **cópias de buffer na GPU** (`a GPU write into its storage (copy 0x410c902800+0x29a00) is done, re-uploaded`), um anel de slots. O host só reenvia as linhas depois que a cópia termina (`vka_tex_prepare`, caminho tardio); entre a cópia e os draws do mesmo quadro nada atualiza a imagem, então a torcida usa dados de vários quadros atrás, com idade que varia com o atraso do replay. A cópia na GPU do host (`vka_tbuf.c`, `tbuf_img_ask`) só vale para stores em storage texel buffer (`DM_VK_TBUF_GW=1`), nunca para cópias; o MaliPeanutGPT (`mali_staging`) tem outro modelo de memória. Mesma causa da branch `fc27-crowd-host-copy-audit` (patch de host, exige APK).
- **P47 `mc7_tbuf_mirror.h`** (padrão ligado no FC 27 do Peanuts Native; `MC7_TBUF_MIRROR=0/1`): guarda onde a CPU enxerga memórias e buffers (mapeamento placed da ponte e `vkMapMemory` do host); descobre qual memória cada imagem de linhas de 16384 texels mostra (sondas de 64 bytes da origem de uma cópia de 16 KiB ou mais, achadas uma vez só no upload do host; duas cópias diferentes precisam dar o mesmo endereço); a partir daí copia toda cópia de GPU para o storage também para as linhas da imagem, do buffer do pool (bytes da GPU, na ordem da GPU), antes do próximo render pass, e de novo depois de cada upload do host (que pode ter bytes mais velhos). Sem mapeamento CPU (shadow do fork Mali) fica inerte.
- **Teste da 118.40.85 (12-09 06:08, Peanuts Native):** o espelho ligou, viu as cópias da torcida (170496, 256512 e 112128 bytes por quadro, destino em memória do convidado, origem legível) mas só achou o endereço de uma imagem sem relação (serial 4252, 16384x16 de 8 bytes, uma cópia de 2 MB, 3 refreshes no jogo todo); as imagens da torcida (serial 4253 16384x34, 4452 16384x14 e uma 16384x4) ficaram sem endereço (`no remembered GPU copy is in the host's upload`, 20 a 29 buscas sem resposta): o usuário viu a torcida igual. Vídeo do usuário (12-07): em 2 a 3 quadros seguidos a torcida inteira troca para cartões grandes e coloridos (amarelo, laranja, rosa) espalhados pelas arquibancadas e por cima do juiz, e volta ao normal; é o padrão de dados por instância de outra versão lidos com a ordem de instâncias do quadro atual.
- **118.40.86:** a busca do endereço ficou em três caminhos (sondas da origem da cópia no upload; sondas do que pousou no destino, lido agora; sondas do upload procuradas na memória do convidado em passos de 256 bytes ao redor dos destinos das cópias), âncora de reserva, sondas espalhadas onde há dados, confirmação em dois uploads e rejeição de resposta que cabe em dois lugares; log `P47 mirror: search N ...` com o que cada caminho achou.
- **Teste da 118.40.86 (12-09 06:38):** o espelho achou o endereço de 3 imagens (16384x16 de 8 bytes, 16384x14 de **16 bytes por texel** e outra) e fez ~780 refreshes, mas a torcida seguiu igual: a imagem principal da torcida, **16384x34 de 16 bytes por texel = 8,5 MiB** (serial 4283, cópia de 170496 bytes no começo do storage e outra mais adiante, dois slots), ficou de fora pelo meu limite de 8 MiB. O formato 0x2e é RGBA32F (16 bytes), não 4.
- **118.40.87:** limite de 24 MiB (a imagem de 8,5 MiB entra), busca com passo do tamanho do texel, a busca barata na memória do convidado vem primeiro (pré-filtro com 3 sondas), `vkCmdFillBuffer` e `vkCmdUpdateBuffer` também viram faixas espelhadas, e o log diz quando uma imagem fica de fora por tamanho.
- **Teste da 118.40.87 (12-09 07:02, 232 s, Peanuts Native): melhorou bastante** (palavras do usuário). Log: as imagens principais foram achadas (16384x34 de 16 bytes em `0x4109e00000`, 16384x14 em `0x410a66b200`, 16384x16 de 8 bytes), ~6700 refreshes, sem erro nem travamento. Sobra: o host **refaz as imagens da torcida** a cada corte de câmera para a arquibancada (as imagens ficam sem uso por 9+ quadros no jogo e o cache as descarta), sempre sobre o mesmo storage (`0x410a66b200` achado 7 vezes), e cada refazer custava dois uploads até o espelho achar o endereço de novo (cerca de 3 a 6 quadros sem espelho, justo quando a câmera mostra a torcida). No vídeo (12-09 07:09) a densidade da torcida ainda oscila em alguns quadros seguidos.
- **118.40.88:** guarda o endereço de cada storage achado (`mc7_tm_kn`, 16 entradas); a imagem nova de mesma forma (linhas, bytes por texel) é adotada **no primeiro upload** se duas sondas do upload batem com a memória do convidado nesse endereço, e o storage inteiro é copiado do buffer do pool para as linhas uma vez (também ao achar pela busca normal); o replay grava os comandos com o mutex preso (um destroy espera); o log mostra `N ms and M uploads after the image was made` e, no resumo, quantas imagens foram adotadas de imediato.
- **Teste da 118.40.88 (12-09 10:29, 189 s):** sem erro, imagens principais mapeadas (16384x34 em `0x4109200000`, 16384x14 em `0x4109a6b200`, 16384x16 de 8 bytes em `0x40bf288d00`); as imagens refeitas pelo host foram adotadas em 0,15–0,3 s (2 uploads). Os picos de piscada do vídeo (t≈1–3 s, 19 s, 28 s) coincidem com o instante em que o host refez a 16384x14 (`P47 ... 242 ms and 2 uploads after the image was made`): a janela entre refazer a imagem e adotá-la era a piscada que sobrou. A primeira descoberta no início do jogo leva 5–7 s: o upload do host traz o que a GPU copiou **vários quadros antes**, e a busca olhava só as 8 cópias mais novas (`TRY=8`), que ainda não estão no upload. As imagens 16384x4 e x3 nunca recebem cópia grande (não são escritas pela GPU em blocos de 16 KiB ou mais), não precisam do espelho.
- **118.40.89:** (1) a imagem refeita é adotada no **primeiro upload** com **uma** sonda batendo (≥4 palavras diferentes, sem repetir um texel de 16 bytes) em exatamente um dos storages conhecidos da mesma forma (empate = espera); (2) a busca olha **todas** as cópias lembradas (64) numa passada só pelo upload (tabela hash de uma palavra de 8 bytes por sonda, sondas da origem e do que pousou; verificação das outras sondas na mesma distância; **votos por destino de cópia**: com 2 ou mais cópias concordando e sem rival a menos de 2 votos, aceita já no primeiro upload; uma cópia sozinha ainda pede o segundo upload; dado repetido que empata não responde); (3) a busca barata na memória do convidado junta as janelas que se sobrepõem (16 ms -> 3 ms no teste local de 8,5 MiB) e olha 5 sondas no pré-filtro; se ela e a busca por cópias apontam o mesmo endereço, aceita no primeiro upload; (4) depois de 48 buscas sem resposta a imagem ainda tenta 1 vez a cada 256 uploads (antes parava para sempre); (5) log de estado por imagem a cada 12000 passes (`P47 mirror: image 16384xN (B-byte texels): mapped/not mapped, made X ms ago, U host uploads, R ranges, T searches without an answer`) e as buscas aparecem 24 vezes no log (depois 1 a cada 64), com cópias, sondas, acertos e votos.
- **Teste da 118.40.89 (12-09 11:04, usuário: "Bugadas ainda"):** piscadas isoladas na arquibancada caíram de 10 para 0 (métrica de quadro isolado); primeira descoberta em 1,4–1,6 s; 16384x14 e 16384x16 (8 B) adotadas em 1 upload, mas a **16384x34 ainda em 4 uploads** (o host sobe essa imagem em partes de 16+16+2 linhas e a primeira parte não tem sonda: nada para comparar). Sobra visível: **cartões do mosaico (tifo) piscando** quadro a quadro antes do jogo (colorido / sem cor / parcial em 3 quadros seguidos) e torcida rala no close. As imagens de **4 bytes por texel** (16384x16 e 16384x4, ~10 uploads/s) nunca foram achadas: o conteúdo tem poucos valores diferentes (nenhuma janela com 6 palavras distintas) e as escritas nelas são menores que 16 KiB.
- **118.40.90:** (1) imagem refeita cuja parte do upload não tem nada para comparar é ligada **de imediato** ao único storage conhecido da mesma forma (`weak`), conferida na primeira parte com dados (uma sonda batendo confirma; nenhuma batendo com 2+ sondas = solta, sem faixas); (2) anel de 128 destinos de escritas menores (256 B a 16 KiB, cópias, fills e updates) enquanto há imagem sem endereço; a busca na memória do convidado usa essas janelas (só para imagens até 4 MiB) e, quando o upload não tem 2 sondas de 6 palavras, refaz com sondas de **3 palavras distintas exigindo 4 concordando**; (3) estado por imagem mostra `mapped (not checked yet)`.
- **Teste da 118.40.90 (12-09 11:37):** x34 achada em ~1 s, x14 em 3,3 s; usuário: "as piscadas são igualzinho". Medida nos vídeos (bloco 16x16, padrão A-B-A em quadros nativos): a torcida alterna quadro cheio / quadro com ~80% dos torcedores sumidos (ex.: quadros 247-249 e 290-292 do vídeo 11:30). Host: a cópia da GPU cai em posições diferentes do storage a cada quadro (`0x4112edb000`, `0x4112800000`, `0x41128ca800`... +0x29a00), ou seja, anel longo; o tabela tinha 8 trechos e só refazia os trechos conhecidos depois do upload velho do host.
- **118.40.91:** depois de **cada upload do host** numa imagem acompanhada, as linhas que ele subiu são copiadas de volta do buffer do pool (bytes da GPU) antes do próximo passe (`mc7_tm_span`, até 4 trechos por imagem, mais de 4 vira o storage inteiro); a tabela de trechos passou de 8 para 24 por imagem; `MC7_TM_JOBS` 96. Teste 14h novo (20 cópias seguidas, upload parcial de 2 linhas devolve exatamente essas linhas). Hipótese ainda sem prova em aparelho: se continuar piscando, o próximo passo é gravar no log o conteúdo (hash) das linhas lidas no quadro cheio e no ralo.
- **Teste da 118.40.91 (12-09, vídeo 15:06 UTC; o log enviado era da sessão anterior 15:02-15:04, também 91):** piscada isolada (quadro cheio / ralo / cheio) caiu de 63 em 821 quadros (7,7%) para 28 em 1340 (2%), mas continua; os mergulhos se repetem a cada 2-4 s, o mesmo ritmo em que o host apaga e refaz as imagens da torcida (`image cache pruned ... unused for 9+ frames`, 114 em 2 min). Causa provável: a imagem refeita só é adotada depois de 1-5 uploads (3 vezes "let go" do weak por upload velho do host) e os quadros nesse intervalo saem ralos.
- **118.40.92:** `mc7_tm_try_known`: sem nenhuma sonda batendo, mas com **um único** storage conhecido da forma, a imagem refeita é adotada (weak) já no primeiro upload; `mc7_tm_check_weak` só solta depois de **3** conferências discordantes (`weakbad`). Testes 9c/9e/14e ajustados.
- No log do driver: `P47 buffer-texture mirror: on`, `P47 mirror: GPU copy of N bytes: destination guest memory ...` (6 primeiras), `P47 mirror: image 16384xN ... is guest memory 0x...` (aprendeu), `P47 mirror: refresh K: ...` e um resumo a cada 6000 passes (copias vistas, imagens mapeadas, refreshes, buscas sem resposta). Se o resumo mostrar 0 imagens mapeadas, a linha anterior diz por quê (destino sem mapeamento CPU, buffer de upload sem mapeamento, nenhuma cópia lembrada no upload).

## Código do Peanuts (para consulta)
- Fork com o código-fonte: branch `peanut-mali-mc7` em `777vmpc-jpg/PanVK-G720-MC7-Optimized.` (é o Peanuts 0.1.11 do upstream com nossos diagnósticos). Arquivos úteis em `dm/gfx/vk_android/`: `vka_shader.c` (plano de subgrupos), `vka_spvpatch.c`, `vka_dev.c` (leitura das propriedades), `vka_tbuf.c`, `vka_draw.c`, `vka_tex.c`.
- Variáveis `DM_VK_*` do Peanuts também podem ir no Ambiente extra (ex.: `DM_VK_QUAD_SHFL=1`). Muitas só valem após reiniciar o jogo.

## Pendências gerais
1. Hogwarts: **resolvido na 118.40.76** (confirmado pelo usuário). Na 118.40.77 os diagnósticos ficaram opcionais: `MC7_LGRID_DUMP=1`, `MC7_TEXEL_PROBE=1`, `MC7_FOG_SCAN=1`, `MC7_SERIAL_DISPATCH=1`.
2. FC 27: torcida piscando. Quedas de FPS na partida (memória/temperatura; ver 118.40.79).
3. Mais tarde: FPS, passo a passo do ID20, telas que faltam traduzir para pt-BR.
- **118.40.93 (P48, 12-09):** vídeo da 91: no quadro "vazio" ~85% da torcida some por igual em todas as arquibancadas (não é setor nem dado velho de tabela: 88–92 mudaram o espelho e nada mudou). Causa provável (a mesma que o fork "Peanut Mali GPT MC7" achou para a torcida do FC 27): sem nullDescriptor na Mali, o host não escreve view nula na tabela bindless; quando o cache (no limite de 512 MiB, descartando o tempo todo) tira uma textura, o slot fica com a view destruída. Agora: `mc7_bindless_fill.h` ligado também no FC 27; `mc7_bindless_guard.h` troca view nula por textura zero, lembra a view de cada slot e, quando o host destrói uma view ainda no slot (depois do MC7_DEFER_DESTROY), escreve a textura zero antes; a imagem zero é limpa e posta em GENERAL nos primeiros command buffers. `MC7_BINDLESS_GUARD=0` / `MC7_BINDLESS_FILL=0` desligam. Não testado em aparelho.
- **Teste da 118.40.93 (12-09 16:35):** usuário: cores das placas da torcida erradas e ainda piscando. Log: P48 ativo, 1024+ slots com view destruída viraram textura zero (placas pretas/erradas). O host 0.1.11 não registra nenhuma leitura do pool nesta Mali (sem linha "texture pool reads: N readbacks"), então as texturas que a torcida lê só pelo pool contam como sem uso e são descartadas após 9 quadros (110 prunes na partida).
- **118.40.94 (P49):** no FC 27 o driver fixa `DM_VK_IMG_LIMIT_MB=1600` (`MC7_IMG_LIMIT_MB=<MiB>`, 0 = limite do host) para o cache não descartar essas texturas; a troca de view destruída por zero (P48) ficou desligada (`MC7_BINDLESS_DEAD_ZERO=1` liga). Preenchimento inicial e view nula → zero continuam. Não testado em aparelho.

## 118.40.95
- FC 27 native 20:9 camera now selected in the single package from PN_BUILD_ID (main build 464512b32a94dd3b6517a5b5d711d0d0, readiness env); MC7_FC_NATIVE_CAMERA=0 off.
- P50: host pool-read report patches no module of this pack (no "modules report" line), so pool-only crowd textures got no image until a draw bound them; FC sets DM_VK_EAGER_TEX=1 (MC7_EAGER_TEX=0 off). Watch RAM (startup MemAvailable ~2.7 GiB).

## 118.40.96
- 95 test: camera plan applied (aspect plan 5 words, 2.2222), but P50 never took effect (stock default set DM_VK_EAGER_TEX=0 first; env showed 0) and the 20:9 picture raised GPU p90 to 22-30 ms (fps 41-58). Fixed: EAGER_TEX=1 is no longer overwritten for FC; P51 sets DM_RES_SCALE=0.75 at readiness when the camera plan is active (MC7_FC_RES_SCALE=1 off, launcher value wins).
- Menus: the game draws its menu in the middle 16:9 of the 20:9 picture (black side bars). Not fixable from the driver; 16:9 + Stretch fills menus but loses the wide camera.

## 118.40.97
- 96 test "tudo bugado": DM_RES_SCALE=0.75 broke shaders that fetch by pixel (res scale lines) with GPU fence timeouts; DM_VK_EAGER_TEX=1 gave 60 ms texture prepare a frame and 1950 MiB images (fps 0.7-48). Both now off by default (MC7_FC_RES_SCALE=<f>, MC7_EAGER_TEX=1 opt in). Behaviour back to 95 (20:9 camera, 94 cache limit).

## 118.40.98
- P52 (mc7_menu_fill.h): with the 20:9 camera FC 27 keeps its menus in the middle 16:9 of the frame (side bars). vkCmdSetViewport/vkCmdSetScissor rectangles that are centred, full height, 16/9-over-shape wide in a 16:9 frame are widened to the frame. FC only, needs DM_VK_PICTURE_ASPECT wider than 16:9; MC7_FC_MENU_FILL=0 off. Logs "P52 menu fill: N viewports widened". Unverified that the game uses viewports for its pillarbox.

## 118.40.99
- 98 test: P52 on but 0 viewports/scissors widened (FC pillarboxes its 20:9 menus another way, as FC does on PC ultrawide); a black row at ~23 % of the picture height appeared in every 98 frame and none of 95's (env identical). P52 is now not routed unless MC7_FC_MENU_FILL=1, so the bridge is 95 again plus the 97 defaults.
- Open: crowd placard colors/flicker (P47 mirror maps 0 images in 98), menus with bars under the 20:9 camera (game behaviour).

## 118.40.100
- User: the black row appears when the phone is rotated (swapchain recreated; host present), not P52.
- 98 crowd: P47 maps x34/x14/x16(8B); x4 16B image (2745 host uploads, CPU-side) never mapped but gets no GPU copies in the host log. No prunes. Web search: nothing on FC crowd flicker on Mali/Eden/Native.
- P48 now counts, with the zero texture off, destroyed views still named by pool slots ("P48 diagnostic: destroyed view still in N pool slot(s)"), to test whether the leftover crowd flicker/colours are reads of such slots. Diagnostic only.

## 118.40.101
- User: 99 "piorou tudo, desfaz". 101 is 98's code exactly (P52 routed by default again), only the version changed; 100 (P48 count-only diagnostic) cancelled and not shipped.

## 118.40.102
- 101 (= 98) plus the P48 count-only diagnostic (from the cancelled 100), at most 4096 scans: "P48 diagnostic: destroyed view still in N pool slot(s)". No visual change intended.

## 118.40.103
- 102 test: 1024 destroyed views were still named by pool slots in ~80 s, but no shader module reads the pool on this pack (no "modules report" line; dmsh_abi_vk.h: only untraced handles use set 1), so those slots are not what the crowd reads. Diagnostic removed again.
- 102 video: the crowd alternates full / thin frame by frame (A-B-A), the 16384x34 per-instance image re-uploaded by the host 4506 times in 187 s.
- P53 (mc7_tbuf_mirror.h): a host upload into a mapped (not weak) crowd image is recorded from the pool buffer (GPU bytes) instead of the host's staging bytes (old for the ring slot being written), with a transfer barrier first; the replay only ran at non-resuming render pass begins. MC7_TM_POOL_UPLOAD=0 off. test_tbuf_mirror passes locally with it.

## 118.40.104 — crowd colours: no mirror into an image that is not checked
- 103 log: a second live 16384x16 image of 8-byte texels was taken (weak, "the storage of an image of its shape that is gone") for the
  storage of the first one, which is still alive and is another texture. Its uploads never held two probes, so it stayed "mapped (not
  checked yet)" for 1373 uploads, and the mirror kept writing the first image's bytes into it. That matches the wrong crowd colours.
- Fix (`mc7_tbuf_mirror.h`): the refresh skips weak images. Their ranges wait until an upload agrees with the storage. Weak adoption
  itself is kept, because remade images whose old copy is not destroyed yet rely on it (test cases 9c–9e and 14e).
- Test: a pass after I3 is taken weak must not upload into I3. This check fails with the skip removed and passes with it.
- Not done: the light flicker in the match-start cutscenes (crowd images are mapped 0.9–1.7 s after creation).

## 118.40.105 — FC lighting (SRC1 put back) and less mirror copying
- 104 result from the user: the crowd is 100%. Lighting is darker than on MaliPeanutGPT. The pre-match scenes run at 31–48 fps (GPU 17–26 ms,
  host recording 16–24 ms); gameplay runs at 58–60.
- 104 host log, 38 s in (pre-match): `[RED] vk: a SRC1 blend factor with no dual-source module ... the second source reads as zero`. One pixel
  shader has no dual-source module in the pack, so the host turns SRC1_COLOR into ZERO. FC's dual blends are colour ONE,SRC1_COLOR and alpha
  ONE,ONE_MINUS_SRC_ALPHA (P44 audit), so that draw replaced the scene behind it instead of multiplying it.
- P54 (`mc7_vendor_hal.c`, before P45): FC only. A pipeline with 1 colour target, colour ONE,ZERO (ADD), alpha ONE,ONE_MINUS_SRC_ALPHA (ADD), and
  a pixel module writing exactly Locations 0 and 1 (one P45 keeps) gets SRC1_COLOR back. P45 then remaps output 1 to Index 1. It logs
  `P54 FC SRC1 put back: fs=...`. `MC7_FC_SRC1_RESTORE=0` turns it off. Not verified on a device.
- Mirror: an upload read from the pool buffer (P53) no longer re-marks every range and its own rows for the next pass. 104 copied about
  450 MiB/s, mostly those same rows. Test expectations follow `mc7_tm_pool_upload_on()`, and CI also runs `MC7_TM_POOL_UPLOAD=0`.
- Menu stretch: still not done. The game draws the menus 16:9 inside the 20:9 picture (P52 never matched).

## 118.40.106 — ADPF profile for Sparking! ZERO and Hogwarts Legacy
- 105 test: FC fine. P54 put back fs d8abc4ba1b10aa6e once, but the host's SRC1 red line still appears later, so another pipeline does not
  fit the pattern; not chased because the user is happy with FC. Hogwarts is GPU-bound (busy 20–25 ms, 30–46 fps). Sparking! ZERO stalls
  for 1–2.5 s at scene changes: the replay thread spent 2.5 s making 3 new images "with their first content" (4488x4488 BC3 images over
  storage the GPU writes, then P42). Not solved.
- Both games took the balanced fallback (`P25 compatibility fallback`, host: "GPU clock floor through ADPF: off"), while FC runs with ADPF
  work reports, the GPU floor and replay nice -8.
- P55: on 0.1.11, DB (010035F022078000) and Hogwarts (0100F7E00C70E000) get FC's frame_work block plus floor=1/ADPF, set with overwrite
  because an earlier fallback call may already have forced them off. `MC7_ADPF_TITLES=0` turns it off. Not verified on a device.
- Sparking! ZERO's white screens in the video have the loading spinner showing: probably its loading screen; not confirmed.

## 118.40.107 — P56: scoped P42 barriers (after MaliPeanutGPT's DM_VK_MALI_BAR_OPT)
- MaliPeanutGPT research for Hogwarts and Sparking! ZERO: their dm/games profiles are byte-identical to Peanuts 0.1.11. Hogwarts only gets
  Dynamic Rendering (`DM_VK_CLASSIC_RP=0`, already set by mc7_peanut_gpt.h) and their ZeroFG x2 frame generation (host-only). Their
  documented native Hogwarts figure is 35.7 fps; ours was 39–48 in 106. Sparking! ZERO is "Untested" there. Their other Mali host paths
  (BAR_OPT, TBDR_OPT, staging and readback opts) are active only in their staging mode, which our placed maps avoid.
- 105 and 106 DB logs: exactly two "bc alias sync (full)" copies (1122x1122 R32G32B32A32_UINT -> 4488x4488 BC3), both handled by P42.
  Each run then has one GPU part of about 4.1 s and a 2 s fence timeout.
- P56: P42 stage 2 MiB -> 8 MiB (10 parts -> 3). Its scratch-reuse barrier changes from ALL_COMMANDS to TRANSFER|COMPUTE. Its decoder
  calls run with `p56_own_src`, which scopes bc_copy_batch's source barrier to TRANSFER (plus COMPUTE when the scratch was used).
- The host's own barrier before its copy still orders the game's writes. `MC7_P42_FAST=0` restores 106.
- Not verified on a device; it is not proven that P42 causes the 4 s.

## 118.40.108 — P57: timing of the driver's image, memory and upload calls (diagnostic)
- 107 results:
  - Sparking! ZERO: the 4 s GPU part and the 2 s fence timeout are gone (P56; P42 now 3 parts a copy). Battle runs 33–43 fps: replay CPU
    26–29 ms a frame (draws 8 + other records 15) and GPU 19–21 ms.
  - Sparking! ZERO's stalls of 0.4–2.4 s are the replay thread's CPU (2433 ms of 2465) making 1–3 new images. Two of them are the
    4488x4488 BC3 virtual-texture pages (82.3 MiB each, recreated after "TextureInitialize on a live texture").
  - FC 27: 57–60 fps, apart from one heavy scene at 22–24 fps (GPU p50 23 ms, ~1100 draws). Its long frames come with major page faults
    (up to 15,382 in one 359 ms frame; 1.26 M in the session; MemAvailable about 627 MiB) and new images (one took 470 ms).
  - FC thermal: status 0, headroom 0.39 -> 0.58, so the phone is not throttling.
- P57 wraps vkCreateImage, vkDestroyImage, vkGetImageMemoryRequirements(2), vkCreateImageView, vkAllocateMemory, vkFreeMemory,
  vkMapMemory2, vkCmdCopyBufferToImage, vkCmdCopyImage and vkUpdateDescriptorSets. It logs every call of 20 ms or more ("P57 slow driver
  call", first 400) and a 30 s summary of calls and time per entry point. No behaviour change. `MC7_SLOW_LOG=0` turns it off.
- Not verified on a device.

## 118.40.109

108 results (P57): no driver entry point is slow enough for the stalls. The only
slow calls are the first BC vkCreateImage (~345 ms, decoder init, once) and a
few 64 MiB vkAllocateMemory (20-74 ms). Big stalls are the host's replay thread:
- Sparking! ZERO frame 1560: 2.5 s of replay CPU for 4 new images (two 4488x4488
  RVT pages over GPU-written 1122x1122 storage, 82 MiB each); frame 1029 2.2 s.
- FC 27 frame 1247: 167 first uploads, 30.2 MB in 585 ms (~52 MB/s).
- Hogwarts: 1333 images, 2.9 s at load; frame 537 111 images 366 ms.

Cause found: the host's guest memory type is type 0 (0x7, device-local,
host-visible, coherent, NOT cached; host log "guest memory type 0 (0x7)"). The
host wants DL|HV|HC|HOST_CACHED and falls back. Mali only has 0xB cached
(non-coherent), as MaliPeanutGPT's docs also note for G925. So every CPU read of
guest pools (deswizzle uploads, gw_content, scans) is uncached. MaliPeanutGPT
measured 10x on gw_sync/gw_up with cached memory, but only in its staging mode
(explicit flush/invalidate). Faking COHERENT on 0xB would corrupt data; not done.

- P58: DM_VK_UPLOAD_MT=5 (host max 6) and DM_VK_UPLOAD_MT_MIN=128 KiB for FC 27,
  Sparking! ZERO and Hogwarts on 0.1.11 (FC had 2 helpers from 1 MiB). Uncached
  reads are latency-bound, so more threads read more at once. Batch/in-flight
  staging sizes unchanged. MC7_UPLOAD_WIDE=0 off; MC7_UPLOAD_MT / _MIN override.
- P57: vkBindImageMemory / vkBindImageMemory2(KHR) now timed too.

Next: check "texture uploads ... MB / ms" in the long frames, plus any P57
bind slow lines. If DB's RVT stall stays, the time is host code (gw_content,
tracking) over uncached memory.

## 118.40.110

109 results:
- FC 27: P58 on; first uploads much faster (12 MB / 1.2 ms, 5.3 MB / 4 ms).
  Menu 60 fps; a ~15 s window at ~32 fps (974 draws, GPU 18.5 ms, texture
  prepare 8.4 + other records 14.4 ms; major faults up to 2083 in a frame).
  Images grew to 1270 MiB (P49 limit 1600) -> RAM pressure. P52 menu fill
  matched nothing again.
- Sparking! ZERO and Hogwarts: P58 never ran. p1_new_host() is TOTK/FC only,
  so both take the P25 compatibility fallback, which ends before P58.
  (The host already defaults to VB/DYN filters, DRV_MEMO, VIN_SKIP etc.)
- DB battle ~40 fps: replay CPU ~23 ms/frame (draws 7, other records 13; sets
  writes 4-5 us a draw), GPU 18-20 ms. Driver update-sets ~0.6 ms a frame.
- DB RVT re-init (TextureInitialize on a live texture) still 2.5 s for three
  images and 1.3 s for twelve; uploads 22 ms; driver calls fast (bind 0.0 ms
  max). Host CPU reading GPU-written storage uncached (gw_content).
- vkBindImageMemory: 5964 calls 3.3 ms; never slow.

Change: P58 moved into p58_wide_upload(), also called on the fallback path.

## 118.40.111

User: the driver must take over everything. Explained: host CPU code (replay,
gw_content over uncached guest memory) is out of the driver's reach; the GPU is
the driver's. Hogwarts GPU busy 20-21 ms p50 / 37 p90, DB battle 18-20 ms,
FC heavy scenes 18-23 ms.

- P59: DM_VK_GPUPROF=900 (host step profiler, one frame in 900) forced for
  FC 27, Sparking! ZERO and Hogwarts on 0.1.11, both perf paths (reviewed and
  fallback). Output: "gpu prof:" lines in the host log (top 16 steps with pass
  attachments and shader keys, dispatches by compute shader: the bridge's BC
  decoder / P42 appear there). MC7_GPU_PROF=0 off, =<n> interval.
- Plan for 112: act on the costliest passes/dispatches in the driver.

## 118.40.112

111 results (P59 GPU profile):
- Hogwarts: 16-26 ms GPU a frame; two passes on c0:122 d:129 at 1280x720
  (316 draws) 5.2 + 3.9 ms, depth prepass ~1M vertices 2.2 ms. Game content.
- DB battle 15-20 ms, FC 8-10 ms (heavy 19 ms). The bridge's compute (BC
  decode, P42) is < 0.2 ms a frame: not the GPU cost.
- Host pool-read feedback: Hogwarts reports modules; DB and FC (NVN2) none, as
  the translator traced their handles (no pool reads to patch).
- User screenshot: DB World Tournament stands without crowd.

Change (P60): DB had neither bindless fill nor P48 guard: p40_bl_on() was
Hogwarts/FC only, and the host's bindless layout was found only in the push
emulation's vkCreateDescriptorSetLayout hook (FC/Hogwarts only). Now
p40_bl_on() includes Sparking! ZERO on 0.1.11, and p60_create_dsl sits over
vkCreateDescriptorSetLayout where the push emulation does not (passthrough +
p40_bl_note). MC7_BINDLESS_FILL=0 / MC7_BINDLESS_GUARD=0 off.
Expect in DB's driver log: "P40 bindless fill: on", "host tables found",
"P48 bindless guard: on".

FC menu stretch: the stretched menus were the 16:9 picture + Stretch (before
the native 20:9 camera, 95); camera plan and full-width menus exclude each
other (the game pillarboxes its UI). MC7_FC_NATIVE_CAMERA=0 = old behaviour.

## 118.40.113 — P61 FC menu fill (native 20:9 camera kept)
- User: fill the FC menus "de qualquer forma". The frame stays 16:9 (host widens it to 20:9); the game keeps
  menus/title/HUD in the middle 80 %.
- P61 (`mc7_uw.h`, the P42 machinery in a second mode, FC 27 only, when the camera plan is active):
  vertex shaders with a constant w (2D with attributes) and projected shaders at vertices with w = 1
  (vertex-pulled UI, orthographic menu layers) get gl_Position.x *= 1.25 (picture aspect / 16:9) from the
  centre; projected 3D (w != 1) untouched; edge vertices (|x| >= 0.999 w) stay. No fragment-shader 1/k pass.
- Twins bound only on frame-sized 16:9 targets (widest seen, 3 %) and while no match is on screen (crowd VS
  e38404aa6d2bcaa9 not drawn for 5 s), so the match HUD/markers keep the game's place.
- MC7_FC_UI_FILL=0 off. Logs "P61 FC menu fill ... on", "P61 menu fill: frame WxH", "P61 menu fill: N pipelines
  with a twin". test_uw.c: MC7_TEST_FILL=1 run in CI.
- Cost: every patched pipeline is made twice (as P42 did). Not verified on a device.

## 118.40.114 — P62 FC background fill (P61 removed)
113 results:
- P61 never switched on: `mc7_uw_fill_on()` cached "off" before DM_TEMP existed (readiness/probe device).
  Its premise was also wrong: under the native 20:9 plan the UI text and panels already span the 20:9 width.
  What stays pillarboxed are the 16:9 pictures (menu backgrounds, the scene composited into menus, title,
  movies), drawn as a box at x = +-0.8 w, full height. P61 and its test are removed (`mc7_uw.h`, `test_uw.c`
  back to 112; the P42 hook again gated by `mc7_uw_on()` only).
- DB (log of a 75 s session): startup frame 9.9 s (GPU fences 3.7 s, 2370 new images 2.7 s); battle start
  frames at 1.2 s and 2.5 s = host replay CPU on "new images ... with their first content": the BC3 4488x4488
  RVT textures made over 1122x1122 RGBA32UI storage (GPU-written, host "bc alias sync"), about 38 MB of
  uncached guest storage read on the CPU (host vka_tex.c storage_mode scans a compressed texture's storage).
  Frames 1502-1503: one GPU part of 4.08 s ("fence not reached after 2.0 s", not the 6 s hang). Seen in
  105/106/108/113 (4.05-4.13 s), not in 107/109/111, and in FC 27 too (96: 4.7 s, after the game's GPU
  breadcrumbs report): not DB content alone. No gate in either log. Cause unknown.
  Steady battle ~35 fps: replay recording 14.6-16.1 ms a frame (CPU 12.7; descriptor writes 5.7 us of a
  10.4 us draw), GPU 7.8 ms; the replay already runs on the fast cores (host mask f0); the driver's own
  vkUpdateDescriptorSets is ~2 ms a second.
- FC 111 driver log: etc_uploads=0 (the BC->ETC2 path is unused).

Change (P62, `mc7_fc_bg_fill.h`, FC 27 only, with the camera plan active):
- Vertex shaders, before each OpReturn of the entry point: a vertex at |x| in [0.797, 0.803] w and |y| in
  [0.997, 1.003] w (w > 0) goes to x = +-w. The 16:9 picture box then covers the 20:9 frame; everything
  else (UI at other places, edge vertices, w <= 0) is untouched. Works for 2D with attributes, 2D without
  and vertex-pulled projected shaders; shaders with both a computed w and inputs (3D meshes, shadows) and
  the crowd VS e38404aa6d2bcaa9 are skipped. Position as a plain variable or a gl_PerVertex member.
- Gate: PN_BUILD_ID (or title) of FC 27 and `mc7_fc_camera_plan_active()`; an undecided state is not cached.
  MC7_FC_BG_FILL=0 off. Logs "P62 FC 27 background fill ...: on" and "P62 background fill: N vertex shaders
  (pulled projected, 2D with attributes, 2D without; last <hash>)". A refused module keeps the original.
- Checks: test_bg_fill.c (classes, gate, spirv-val of all outputs) and test_bg_lvp.c, drawn on lavapipe:
  2D / pulled (w = 2, 1, 0.37) / flipped viewport boxes at +-0.8 grow from 128 to 160 of 160 columns;
  +-0.5 panels, +-0.81, y +-0.9, 3D with attributes and full-frame quads unchanged. Not verified on a device.
- Next: DB 4 s GPU part (which submission, which pipeline) and host first-content stalls.

## 118.40.115 — P63 BC textures as ETC2/EAC on the GPU (Android 17, BC7), P64 shader loop guard
User: "RGBA8 precisamos remover, pesa muito" (decoded BC textures), and what to take from TOTKDroid (BC→ASTC/ETC2
on Mali, loop guard).
- Why: until 114 the GPU texture self-test ran on SDK 37 only with MC7_ETC_PROBE=1, so on Android 17 no BC texture
  ever became ETC2/EAC: every BC texture was held decoded as RGBA8 (FC 27: 1.2-1.3 GB).
- P63 (`mc7_vendor_hal.c`, `mc7_etc_probe.h`, `mc7_bc_upload.h`, `mc7_etc_copy_guard.h`, `mc7_tex_probe_guard.h`,
  FC 27 / TOTK / Hogwarts / Sparking! ZERO on 0.1.11, `p63_etc_title_host`):
  - the self-test runs on Android 17 for these titles, with a crash marker in the app cache (a crash inside it:
    the next run keeps the BC decoder; MC7_ETC_PROBE=1 forces, 0 never);
  - GPU transcoder `mc7_bc_etc2_linear.comp` now also takes BC7 (decoder from Granite's tables, MIT), BC1 without
    alpha (ETC2 RGB8), BC2 (ETC2 RGBA8) and signed BC4/BC5 (EAC R11/RG11 SNORM). BC6H stays decoded (RGBA16F).
    One call site per encoder (runtime SPIR-V 106 KB, was 144 KB in 114 and 209 KB with BC7 inlined twice);
  - runtime probe per mode (bits in r42_etc_runtime_modes): modes 0-7 with the fixed blocks, BC7 (mode 8) with 16
    blocks chosen free of rounding ties, so a GPU that fuses or rounds differently does not fail it; a mode that
    fails keeps the BC decoder for that mode only;
  - a transfer the ETC copy cannot take is skipped on its own instead of failing the whole command buffer
    (MC7_ETC_STRICT=1: old behaviour); P42 integer→BC copies also go into ETC images; decode blits for the other
    P63 titles (`p63_blit_device`, RGB8 blit mode added).
- P64 (`mc7_loop_guard.h`, hook in `r63_create_shader` after clip-emu, before DenormPreserve): every structured
  loop gets its own Function counter, reset on each entry edge; an existing exit branch that dominates the back
  edge (back edge, header, or first dominating break) also leaves once the counter reaches the cap. Dominators and
  natural loops from the CFG (spirv-opt puts merge blocks before continue blocks). No block/edge/phi added. Unroll
  loops and loops left only by return are left. Result validated (`mc7_spv_validate`, universal 1.6, block layout
  skipped); invalid or refused by the driver: original kept. MC7_LOOP_GUARD=0 off, 1 every title, N cap.
  Default cap 100000 (TOTKDroid's) for the P63 titles. Aim: DB/FC 4 s GPU parts if they are runaway loops.
- Checks (CI): test_bc7_etc.py (BC7 decode = Pillow on 2563 blocks, PSNR floors), test_etc_lvp.py on lavapipe
  (production runtime SPIR-V = C reference for modes 0-8, rounding ties apart), test_loop_guard.c (raw and -O:
  every loop but unroll guarded, spirv-val, lavapipe: runaway loops stop at the cap, nested 300x400 and others
  exact), the transcoder guarded (39 of 39 loops) gives the same blocks. Locally also 101 modules / 1116 loops
  (1113 guarded, the 3 others unroll) all valid. Not verified on a device.
- Logs: "P63 texture probe done: ETC2/EAC on, runtime modes 0x1ff", "P63 ETC decode blit RGB8=.. BC1=.. RGBA8=..",
  "P64 shader loop guard: on, 100000 passes", "P64 loop guard: N modules, X of Y loops bounded", any
  "P64 loop guard: module ... left as it was" (validator message) or "refused by the driver".
- Delivery: run 48648078154 passed all 38 build and test steps, but the artifact upload was refused ("Artifact
  storage quota has been hit", private repo; the quota counts storage accumulated over the billing month, and
  community reports say deleting artifacts does not clear it for days, raising the Actions budget does). The
  workflow now publishes the same zip as a prerelease (tag mc7-<version>-run<run id>) when the upload fails
  (contents: write; the checkout keeps no credentials; only that step gets the token). Old artifacts of other
  workflows (Faux123 RC4, peanut-mali apk, MLNative, PanVK test, ...: 154, 3.7 GB, 90-day retention) are kept
  until the user says; driver artifacts expire after 14 days.

## 118.40.116 — reconhecer o Peanuts Native atualizado (host 24f42e1b109d) para as otimizações seguras
(**Superada em parte pela 117**: os gates 0.1.11-only de câmera/P62/P52 foram removidos; ver abaixo.)
Contexto: o usuário atualizou o Peanuts Native; os logs da 115 mostram o host `24f42e1b109d` (não mais
`663e598b3c93`/0.1.11). Nele a 115 ficou ruim: as otimizações pesadas corretamente desligaram (P25 fallback,
"no version-specific optimizations"), mas os hacks de câmera/aspecto 20:9 do FC 27 dispararam mesmo assim
(gated por processo/título, não por host) → geometria distorcida. Escolha do usuário: ligar as otimizações
**seguras** no host novo e manter a câmera/aspecto 20:9 do FC **só no 0.1.11** até confirmar no host novo.
- `mc7_p1_host.h`: `p1_is_0111(build)` segue significando **exatamente** a família 0.1.11 (`663e598b3c93` ou
  o processo MC7). Novo `p1_host_recognized(build)` = `p1_is_0111(build) || build=="24f42e1b109d"`. Para somar o
  próximo host (quando houver log), basta acrescentar o id aqui.
- Gates repontados de `p1_is_0111` → `p1_host_recognized` (otimizações seguras passam a valer no host novo):
  `p40_fc_etc_host`, `p40_totk_upload_host`, `p40_hogwarts_host` (→ `p40_frame_host`, ETC2/EAC P63), cláusula DB
  de `p63_etc_title_host`, `p1_new_host` (→ `p1_reviewed_host`: otimizador de shader R63, caminho P25 afinado em
  vez de fallback), e a cláusula DB de `p40_bl_on` (bindless). O perfil pesado de memória do FC (`p38_fc_defaults`,
  bloco `exact = reviewed && p1_is_0111`) continua travado em 0.1.11.
- Câmera/aspecto 20:9 do FC seguem **só 0.1.11**. Em `mc7_bg_on` (P62) e `p52_on` (P52): no host `24f42e1b109d`
  decide **off**; na família 0.1.11 decide **on**; enquanto o build do host **ainda não é conhecido** a decisão é
  **adiada** (pedida de novo), nunca cacheada off — isso é importante porque `DM_VK_PICTURE_ASPECT=20:9` é setado
  pela câmera na readiness, **antes** do `DM_BUILD_COMMIT` aparecer (device create/P25); um gate simples
  `&& p1_is_0111(...)` travaria o 0.1.11 em off na primeira chamada. `mc7_fc_camera_prepare` pula o plano quando
  `DM_BUILD_COMMIT=="24f42e1b109d"` (strcmp direto, seguro quanto a timing: ausente ou `663e598b3c93` → segue como
  antes). No host novo o fill não move geometria; se o host ainda forçar 20:9 sem os fills, o FC fica no máximo com
  barras (pillarbox), não distorcido. Remover esses gates 0.1.11-only quando o FC for confirmado bom no host novo.
- Testes atualizados (o gate novo precisava de `DM_BUILD_COMMIT` nos casos "on"): `test_bg_fill.c` seta
  `663e598b3c93` nos modos on/off e ganhou o modo `MC7_TEST_BG=newhost` (FC + `24f42e1b109d` → fill off);
  `test_bg_lvp.c` seta `663e598b3c93`; `test_fc_native_camera.c` valida que `prepare` pula no host novo e volta a
  engatar em 0.1.11. Workflow: linha `MC7_TEST_BG=newhost`.
- Checagem local (`clang -fsyntax-only -ferror-limit=0`, mesmos stubs): 62 erros, conjunto **idêntico** ao da 115
  (Android/panvk stubs), **nenhum** nos headers alterados. Validação real é no CI (`-Wall -Wextra -Werror`).
  Não testado em aparelho.

## 118.40.117 — Peanuts Native 2.0 (0.2.0, host 24f42e1b109d) recebe o perfil do 0.1.11
Pedido do usuário: "Quero pra adicionar na versão 2.0 o que tava usando na 0.1.11". O log do 116 no host novo
(`summary.txt` do Peanuts: `version: 0.2.0`, `commit: 24f42e1b109d`) mostrou FPS caindo, iluminação do campo
piscando e imagem esticada. Causas apontadas: (a) a câmera/aspecto 20:9 do FC estava pulada no host novo, então o
jogo desenhava 16:9 e o host esticava (`DM_VK_STRETCH=1` também aparece nos logs 0.1.11 com a câmera 20:9 boa, então
não é o stretch em si); (b) o ETC2/EAC ligado no host novo junto com o decode de BC do próprio host.
- `mc7_p1_host.h`: `p1_is_0111_exact` (663e598b3c93 ou pacote MC7) + `p1_host_20` (24f42e1b109d). **`p1_is_0111` agora é
  a família 0.1.11 + 2.0**, então tudo que era "0.1.11" vale no 2.0: perfil FC de memória (`p38_fc_defaults` exact),
  P58 upload largo, P59 perfil de GPU, P55 ADPF para DB/Hogwarts, etc. (todos são ajustes por variável de ambiente
  do host, não reescrita de comandos). `p1_host_recognized` ficou como alias da família.
- Câmera 20:9 do FC, P62 (fundo) e P52 (menu): **gates de host removidos** (arquivos de volta ao estado da 115,
  como no 114: valem em qualquer host). Os testes (`test_bg_fill`, `test_bg_lvp`, `test_fc_native_camera`) e a
  linha `MC7_TEST_BG=newhost` do workflow voltaram ao que eram.
- **ETC2/EAC (P63) só no 0.1.11 exato**: `p63_etc_title_host` = `p1_is_0111_exact` + 4 títulos. No 2.0 (Android 17)
  o probe de textura não roda e o BC segue decodificado (RGBA8, como antes da 115). Pode ser religado no 2.0 se o
  usuário pedir.
- **Loop guard (P64)** no 2.0: gate próprio `p64_guard_title_host` (família 0.1.11 + 2.0), usado em `p64_loop_cap`.
- `test_p1_host.c`: asserts novos (2.0 na família, ETC2 só no exato, loop guard na família, títulos parecidos
  `...000x` e DM_TEMP ausente fora).
- Logs a conferir no 2.0: `FC27 native camera readiness status=1 plan=1`, `P62 ... on`, `P52 FC 27 menu fill: on
  (picture 20:9...)`, `P25 compatibility reviewed revision=24f42e1b109d`, `P64 shader loop guard: on`, e a ausência
  de `P40 startup: running texture probe` / `ETC decode blit` (ETC2 off). Conferir também se a iluminação do campo
  ainda pisca: se sim, o culpado deixa de ser o ETC2 e passam a ser P54/P45 (SRC1 / dual-source) ou o bindless
  (`MC7_FC_SRC1_RESTORE=0`, `MC7_DUAL_SPV=0`, `MC7_BINDLESS_FILL=0`, um por vez).
- Checagem local: `test_p1_host`, `test_fc_native_camera` passam; `test_bg_fill`/`test_bg_lvp` compilam com `-Werror`;
  `clang -fsyntax-only` do HAL: 62 erros, conjunto idêntico ao da 115. Não testado em aparelho.

## 118.40.118 — FC 27 no 2.0: modo portátil, ETC2 de volta, NaN da iluminação, ultra wide pelo driver
Retorno da 117 ("só piorou, continuo piscando, ultra wide não funcionou, deixar o ETC2"). Causas achadas nos logs
de 116/117 (host 24f42e1b109d, FC update 655360, main build `731ae9feaa0c8856657f5123951cf2d2`):
- **Modo docked:** todo log 0.1.11 (e o 2.0 com o pack antigo) tem `[nxlaunch] env DM_OPMODE=0` e o jogo desenha
  1280x720. O pack que o 2.0 fez para o update 655360 não traz essa linha: o host usa o op_mode do perfil (docked),
  alvos 1920x1080. GPU p50/p90 das linhas `[longframe]`: 0.1.11/113 17,3/24,3 ms; 116 21,5/35,9; 117 24,7/41,6.
- **Memória:** 117 (ETC2 off) chegou a 1,6 GiB de imagens, o cache fixo de 1600 MiB (P49) entrou em descarte de imagens
  usadas a cada 2 quadros (36 prunes) e 2,75 M faltas de página maiores, quadros de 1–2,7 s (116: 679 k). O
  `summary.txt` do 116 mostra o jogo morto pelo low-memory killer (PSS 4835 MB, RSS 2776 MB).
- **Ultra wide:** o plano da câmera 20:9 só tem linhas para 464512b3; no build novo o host diz "the profile's aspect
  rows are for another game version; 16:9 kept" e estica. O host aborta se uma linha do plano não bater
  (`aspect_plan.h`), então nada de plano adivinhado.
- **P42 nunca ligava os gêmeos desde a 84:** `mc7_peanut_gpt.h` põe `DM_VK_CLASSIC_RP=1` no FC e o P42 só via
  `vkCmdBeginRendering`.
- MaliPeanutGPT: o pisca de luz do FC27 sumiu com `DM_VK_TBUF_GW=0` (já é nosso padrão); o scan de NaN deles viu o
  fragment `b8e5d704c13cb6e0` gravar um alvo 256x1 RGBA16F todo NaN em rajadas.
Mudanças:
- **P65 (`mc7_fc_console.h`):** na abertura de readiness do HAL, `PN_BUILD_ID` de FC 27 (464512b3 ou 731ae9fe) e
  nenhum `DM_OPMODE` do launcher → `DM_OPMODE=0` (portátil, 720p do próprio jogo, como no 0.1.11; não é escala de
  render). O host lê uma vez (`hle_oe.c dm_opmode`). `MC7_FC_DOCKED=1` mantém docked; modo do launcher é respeitado.
  Log: `P65 FC 27 console mode at readiness: ...`. Teste em `test_fc_native_camera.c`.
- **P63 ETC2/EAC na família** (0.1.11 + 2.0) de novo: `p63_etc_title_host` usa `p1_is_0111`; `test_p1_host.c` atualizado.
- **NaN bit tests** (`mc7_nan_bits.h`) ligados por padrão no FC 27 da família (`MC7_NAN_BITS=0` desliga): o Vulkan deixa
  o compilador assumir sem NaN/Inf sem float controls, e o tradutor reproduz as regras do Switch com OpIsNan/OpIsInf.
- **P59** (perfil de GPU 1 quadro em 900) desligado por padrão; `MC7_GPU_PROF=<n>` liga.
- **P42 ultra wide** ligado por padrão no FC 27 da família quando não há plano de câmera e `DM_VK_STRETCH=1`
  (`mc7_uw_fc_default`); a decisão espera `DM_TEMP` (o device da readiness não decide). Ganchos de render pass clássico
  (`vkCmdBeginRenderPass/2/2KHR`, `vkCmdEndRenderPass/2/2KHR`). O portão "só em partida" abre também quando o P47
  atualiza as linhas da torcida (`p65_crowd_refreshes` → `mc7_uw_crowd_count`), porque o hash do VS da torcida
  (`e38404aa6d2bcaa9`) é do pack antigo. Menus seguem esticados (tela cheia). O filtro de mapa de sombra (profundidade
  D16, 118.40.81) lia `VkPipelineRenderingCreateInfo`, que pipeline de render pass clássico não usa: agora
  `vkCreateRenderPass/2/2KHR` guardam por pass os subpasses com D16 (`vkDestroyRenderPass` esquece) e esses pipelines
  ficam sem gêmeo (na 80 as sombras do chão saíram do lugar). `test_uw.c` cobre a tabela.
- Primeira partida depois da atualização recompila pipelines (NaN bits + gêmeos do P42).
Logs a conferir: `P65 ... handheld`, host `WindowInitialize ... 1280x720`, `P40 startup: running texture probe`/ETC,
`P40 NaN bit tests: on`, `P42 ultrawide ...: on (FC 27 default ...)`, `P42 ultrawide: a match is on screen (crowd rows
refreshed)`, `P59 GPU time by pass: off`.
- Checagem local: `test_p1_host`, `test_fc_native_camera` (P65 incluído) passam; passo P42 do CI (`test_uw` + spirv-val)
  passa (também com ASan/UBSan); `test_bg_fill`/`test_bg_lvp` compilam com `-Werror`; `clang -fsyntax-only` do HAL: 62 erros, conjunto idêntico
  ao da 117. Não testado em aparelho.

## 118.40.119 — FC 27: sombra dos jogadores como na 114 (sem compressão do ultra wide, sem limitador de loops)
Retorno da 118 (12-11 06:41, host 2.0, FC update 655360): "recuperar a sombra do personagem da 114; quedas no menu, nas
cenas e na tela de carregamento da partida; a luz ainda pisca um pouco".
- A 118 funcionou: P65 portátil, ETC2 ligado, NaN bits (256+ módulos, 2652 testes), P42 ligou ("a match is on screen,
  twins bound" aos 45 s). Partida a 55–58 fps (GPU p50 10,5–13 ms); janelas de mais de 500 draws a 36 fps (116: 7,7; 117: 3,1).
- **Sombra:** a 118 foi o primeiro build desde a 83 com a compressão do P42 ativa no FC (84–117: RP clássico sem ganchos ou
  câmera 20:9 nativa). O perfil de GPU da 117 mostra compute em blocos 8x8 sobre o alvo da cena (18952 grupos em
  1472x824); esses shaders refazem a posição do pixel e não recebem 1/k, então na imagem comprimida sombras e oclusão saem
  do lugar. O portão de partida abriu ainda no carregamento/cenas de entrada (torcida). **P42 desligado por padrão no FC**
  (`MC7_UW=1` liga; ganchos de RP clássico, filtro D16 e sinal da torcida ficam para quem ligar).
- **P64 (limitador de loops, desde a 115) fora do FC por padrão** (`MC7_LOOP_GUARD=1` liga): contador e segunda saída em
  todo loop (584 em 128 módulos), sem nenhum caso de loop sem fim no FC até a 114. TOTK, Hogwarts e DB mantêm.
- **Quedas (log da 118):** carregamento e cenas: primeira execução compilou 125 pipelines em segundo plano (20,6 s) e 25 no
  caminho do quadro (1,3 s); ~80 mil faltas de página maiores entre 40 e 60 s (MemAvailable 700–960 MB); CPU dos Job do
  jogo. Sem gêmeos do P42, os pipelines 3D compilam uma vez só. Cenas: GPU 23–32 ms; replay 17–21 ms, metade em
  "texture prepare" do host (~10 ms; 7–9 ms já no 0.1.11). Menus: travadas de 240–370 ms com CPU e GPU quase paradas
  (o jogo esperando; nada do driver nesses quadros).
- Mantido: barreiras completas do FC (`DM_VK_BAR_SCOPED=0`). O padrão do host daria ~1–2 ms nas cenas (117: 2,4 ms de
  bolhas num quadro de 36 ms), mas no Stray do MaliPeanutGPT o pisca ficou um pouco menos frequente com barreiras completas.
- A primeira partida da 119 recompila (os shaders mudam sem P42 e P64).
- Logs: `P42 ultrawide ...: off (FC 27: off by default since 118.40.119 ...)`, `P64 shader loop guard: off`,
  `P40 NaN bit tests: on`, `P65 ... handheld`.
- Checagem local: `test_p1_host` (P64 fora do FC, dentro dos outros), `test_fc_native_camera`, passo P42 do CI com
  `MC7_UW=1`, teste da decisão padrão (FC sem `MC7_UW`: off; `MC7_UW=1`: on), syntax-check do HAL com o mesmo conjunto
  de erros da 117. Não testado em aparelho.


## 118.40.120 — FC 27: NaN preservado em todo shader (luz do campo), buscas do espelho da torcida espaçadas
Retorno da 119 (12-11 07:13, host 2.0, FC update 655360): "ainda tá com bug de iluminação; otimizar menu, tela de
carregamento e cenas; dá para recompilar o jogo para a minha GPU em APK?".
- A 119 rodou como pedido: P65 portátil, ETC2 ligado, NaN bits ligados, P42 e P64 desligados. Menus 52–59 fps;
  carregamento (f1368–f2161) 17–36 fps; partida 57–59 fps (GPU ~10,5 ms). Sem janelas pesadas de cena nessa sessão.
- **Luz (P66, `mc7_nan_keep.h`):** o tradutor do host reproduz as regras de NaN do Maxwell com selects em isnan e com
  NMin/NMax/NClamp (o código do host já troca FMin/FMax/FClamp no build do pack Android; no iOS ele compila com
  matemática relaxed pelo mesmo motivo). Sem `SignedZeroInfNanPreserve`, o Vulkan deixa o compilador da Arm supor que
  não há NaN/infinito e dobrar essas proteções; a Mali declara suporte (P41: "signed zero/inf/nan preserve 1"). Agora todo
  módulo do FC no 0.1.11/2.0 recebe `OpExecutionMode SignedZeroInfNanPreserve 32` em cada entry point (com a capability
  e `SPV_KHR_float_controls` quando faltam) e FMin/FMax/FClamp viram NMin/NMax/NClamp (só pesa em pack sem a troca).
  É o último passo antes de criar o módulo; se o driver recusar, o módulo é refeito sem. NaN bits (P40) continuam.
  `MC7_NAN_KEEP=0` desliga, `1` liga em todo título. O log conta módulos com RelaxedPrecision e com Float16 (matemática
  de 16 bits não fica coberta).
- **Carregamento (P47):** a busca do endereço de uma imagem da torcida olha até 36 janelas de memória do jogo (9 MiB cada
  na 16384x34) na thread que grava os uploads do host, com o lock do espelho (as cópias do replay esperam junto). Na 119,
  8 buscas caíram no quadro de 664 ms (f1533, 41,0–41,3 s), 4 no de 419 ms (f1535, vk-enc ocupado 357 ms) e a busca 16
  (36 janelas) em f1585/f1586. O laço medido aqui: ~10–25 ms por busca num Xeon. Agora uma busca de 2 ms ou mais faz a
  próxima esperar 4x o tempo dela (buscas usam no máximo 1/5 do tempo); o upload no meio passa sem busca e o seguinte
  pergunta. Cada busca leva o tempo no log (`..., X ms`) e o resumo diz total, a maior e uploads adiados.
  `MC7_TM_SEARCH_PACE=0` volta ao comportamento anterior. Na 119 as imagens foram achadas ~16 s antes da partida.
- **Menus:** as travadas de 360–490 ms (f99, f214, f305, f649, f1324) são CPU do replay do host ("replay recording 367
  (its CPU 361)") sem imagem nova, pipeline, upload nem espera; nenhuma chamada do driver de 20 ms ou mais (P57) nesses
  quadros (o resumo do P23 só sai atrasado por elas). Fica com o host.
- Resto do carregamento: faltas de página maiores (11352 num quadro, MemAvailable ~1 GB) e imagens novas do host;
  vkCreateImage ~0,21 ms por chamada (3986 no carregamento, 845 ms), vkAllocateMemory ~1 ms (400, 391 ms). Boot: a
  primeira imagem ETC leva 1030 ms (frame 18, ainda na abertura).
- APK: não. O Peanuts já roda o código ARM64 do jogo direto na CPU e compila/guarda os shaders para a Mali; um APK
  seria empacotar o jogo (dados da EA).
- A primeira partida da 120 recompila os shaders (o SPIR-V muda).
- Logs: `P66 NaN, infinity and signed zero kept in every shader ...: on (FC 27 default on the 0.1.11 family; device keeps
  fp32 NaN when asked ...)`, `P66 NaN kept: N modules ...`, `P47 mirror: searches paced ...: on`, `P47 mirror: search N
  ..., X ms`.
- Checagem local: `test_nan_keep` (frag/comp em SPIR-V 1.3 e 1.6, dois entry points, depois do DenormPreserve, recortes
  no meio de instrução e magic errado; também com ASan/UBSan) + spirv-val; o passo P66 do CI rodado como está no
  workflow; `test_tbuf_mirror` nas 5 variantes do CI (e com ASan); `test_p1_host`; syntax-check do HAL com o mesmo
  conjunto de erros da 117. Não testado em aparelho.

## 118.40.121 — FC 27: câmera 20:9 da 114 na versão nova do jogo (P67), filtro de NaN na luz
Retorno da 120 (12-11 10:42, host 2.0, FC update 655360, main 731ae9fe): "ativar o ultra wide do driver e deixar
ativado; a iluminação ainda buga um pouco; a sombra do jogador tá bugada; não mexa na sombra: a da build 114".
- O ultra wide da 114 era a câmera nativa: as 5 palavras do plano de aspecto do main 464512b3
  (`mc7_fc_native_camera.h`; o host escreve no main antes de selar). O jogo calcula a própria vista 3D para 20:9 e
  toda passada concorda, sombras dos jogadores inclusive (confirmado pelo usuário na 114 e no AUDIT NC1). O update 655360
  mudou o código de lugar e o host só aplica linhas do build que roda: na 120 o host disse "the profile's aspect rows are
  for another game version; 16:9 kept" e o quadro 16:9 foi esticado. O P42 (compressão por shader) segue desligado.
- **P67 (`mc7_fc_camera_scan.h`):** no open da readiness (antes do host carregar os módulos, onde as linhas da 464512b3
  já eram postas), para um PN_BUILD_ID que não seja 464512b3: acha a pasta do pack (`MC7_FC_PACK`, ou
  `Android/data/<pacote>/files/packs/0100C49025D3E000` com pacote/usuário tirados do `DM_VK_DRIVER`), confere que o
  `# BUILD_ID` do `main.fixups.tsv` é o build que vai rodar e lê o `main.patched.bin` uma vez, em pedaços de 4 MiB, só
  até o `# TEXT_END` (no arquivo o texto fica no mesmo offset do módulo: `map_image` copia o arquivo na base). Procura
  o mesmo trecho: em +0 a instrução que deixa a razão num registrador float (LDR St,[Xn,#imm] ou FDIV Sd: ratio_fmov),
  em +0x14/+0x18 e +0x30/+0x34 o float 16/9 montado (MOVZ Wd,#0x8e39 e MOVK Wd,#0x3fe3,LSL #16 no mesmo registrador:
  ratio_movz/ratio_movk). Primeiro as palavras da 464512b3, depois a mesma forma com outros registradores; só aceita um
  lugar único. Põe `DM_ASPECT_PLAN` com as palavras lidas do próprio arquivo (o host confere cada uma de novo antes de
  escrever), `DM_VK_PICTURE_ASPECT=20:9` (se não houver), `MC7_FC_CAMERA_ROWS` (o mesmo plano, para
  `mc7_fc_camera_plan_active`: P42 fica fora, P62 fundo e P52 como na 114), `MC7_UW=0` e `DM_VK_STRETCH=0` sem
  sobrescrever o que o launcher deu. Não achou/mais de um/pack de outro build/tarde: nada muda (sombra intacta) e o log
  diz o motivo. `MC7_FC_NATIVE_CAMERA=0` desliga. No log só offset e contagens, nenhum código do jogo.
- **Luz (P40 NaN guard, `mc7_nan_guard.h`):** ligado por padrão no FC 27 da família (0.1.11/2.0): componente NaN escrito
  por fragment shader vira 0. O P40 bits e o P66 mantêm as regras de NaN, mas não impedem um NaN feito na GPU de chegar
  aos alvos de luz/exposição (alvos 256x1 RGBA32F). Roda depois do P66 no mesmo módulo, então o OpIsNan não é dobrado.
  A decisão espera o `DM_TEMP` (título conhecido). `MC7_NAN_GUARD=0` desliga; `1` liga também no Hogwarts. Na 120 o
  otimizador R63 não aceitou nenhum módulo do FC, então pular o R63 nos módulos guardados não perde nada.
- A primeira partida da 121 recompila os shaders (o SPIR-V muda).
- Logs: driver `P67 FC 27 camera of 114 on main build 731ae9fe: found at main+0x... (...; N ms over M MiB)` (ou o motivo),
  `P40 NaN guard on fragment outputs ...: on (FC 27 default on the 0.1.11 family ...)`, `P40 NaN guard: N fragment
  modules`, `P62 FC 27 background fill ...: on`; host `main: aspect plan: 5 words for the 2.2222 picture`.
- Checagem local: `test_fc_camera_scan` (464512b3 refaz o plano exato; lugar cruzando o pedaço de 4 MiB; forma com
  FDIV/LDR/registradores X; 464512b3 vence forma; dois lugares, nenhum, par quebrado, depois do TEXT_END; BUILD_ID
  maiúsculo, outro build, sem main, DM_TEMP, 21:9, desligado, 464512b3, sem pack); as linhas geradas passaram no
  `asp_plan_parse`/`asp_plan_apply` do próprio host (local, sem commit: FMOV #2.25 e as metades do float 20/9);
  `test_nan_chain` (P66 e depois o guard: spirv-val), `test_nan_guard`, `test_fc_native_camera`, `test_p1_host`;
  syntax-check do HAL com o mesmo conjunto de erros da 120. Não testado em aparelho.

## 118.40.122 — FC 27: buscas da torcida em fatias (quedas no carregamento), luz perto do gol (P68)
Retorno da 121 (12-11 11:40, host 2.0, FC update 655360, main 731ae9fe): "resolver as quedas; perto do gol a
iluminação fica mais clara". O P67 achou a câmera (main+0x9971034, 211 ms), o host aplicou as 5 palavras.
- **Diagnóstico (log da 121, ~7200 quadros):** partida 57,6-59,8 fps (melhor que a 120: 5-16 quadros perdidos a cada
  300 contra 21-62), GPU p50 ~10,5 ms. Cenas/entrada 35-47 fps: a gravação do replay do host leva 17-24 ms por quadro
  (preparo de texturas 8-10 ms + ~1500 draws) e a GPU 17-20 ms; não é chamada do driver (P57: vkCmdCopyBufferToImage
  ~0,15 ms/quadro, vkUpdateDescriptorSets ~0,5 ms/quadro). O preparo de texturas sobe de ~0,6 para ~8 ms quando a
  torcida aparece (quadro ~1700) e fica: o host reenvia as imagens da torcida depois de cada escrita da GPU no
  armazenamento (5-6 MB por quadro) lendo memória do jogo, que nesta Mali é tipo 0x7 (coerente, sem cache: a única
  coerente visível ao host) — o host não tem chave para isso; o P58 (5 ajudantes) já está ligado. Carregamento: esperas
  de fence de 100-215 ms do host e **as buscas do espelho da torcida (P47) do driver: 9 de 45-123 ms em ~8 s
  (0,9 s no total)**, na thread que grava os envios do host com o lock do espelho.
- **P47 em fatias (`mc7_tbuf_mirror.h`):** a busca lê memória sem cache (cada leitura de 4 bytes custa como um miss).
  Agora cada busca tem prazo (`MC7_TM_SEARCH_US`, padrão 3000 µs; 0 = buscas inteiras como na 121): a passada pela
  memória do jogo (`mc7_tm_pool_pass`) para no prazo e a próxima busca daquela imagem continua do endereço onde parou
  (janelas ordenadas por endereço), com as sondas do seu próprio envio. A passada responde quando termina: o único
  endereço que serviu em todas as fatias; dois diferentes encerram sem resposta, como uma busca fazia. Cada resposta
  ainda precisa de uma segunda de outro envio (`mc7_tm_answer`). Fatia interrompida não conta como busca sem resposta
  (skip=0). A passada pelas cópias (lê o envio inteiro) só roda se sobrar prazo, e não roda de novo para envios do
  tamanho de um que não coube. Sondas do envio: no máximo 1024 janelas (eram 4096) e a janela é lida uma vez
  (`mc7_tm_probe_ok_d` comparava relendo a memória). O espaçamento da 120 continua. Log: `(time budget: the
  guest-memory pass goes on at the next search)` e `N searches stopped at their time budget`. A torcida pode levar
  alguns segundos a mais para ser mapeada; até lá fica como sem o espelho.
- **Luz perto do gol — P68 NaN hold (`mc7_nan_hold.h`):** o alvo 256x1 R32G32B32A32_SFLOAT (e mais três iguais) recebe
  NaN em todos os texels em rajadas (um NaN que todos leem). Sem o guard (120) a rajada piscava a luz; com o guard da
  121 (NaN vira 0) o alvo fica com zeros nesses quadros e a luz clareia perto do gol, onde as rajadas vêm. Para pipeline
  cujo alvo de cor é float de 32 bits (R32/RG32/RGB32/RGBA32 SFLOAT; render pass clássico pelo registro do P41,
  `mc7_nr_rp_f32`, ou dynamic rendering), o fragment module é refeito só para aquele pipeline a partir do módulo como o
  jogo fez (registro do P41, sem o guard), com DenormPreserve e P66 como todo módulo, e antes de cada return do entry
  point lê de volta toda saída float com Location que o shader grava: se algum componente é NaN a invocação termina
  (OpKill; OpTerminateInvocation no SPIR-V 1.6). O host carrega os alvos de cor (só limpa quando o jogo limpa), então o
  texel fica com o valor do quadro anterior. Os demais pipelines seguem com o guard da 121 (NaN vira 0). Pipelines com
  blend dual-source ficam de fora (o P45 faz o módulo deles). `MC7_NAN_HOLD=0` desliga; `1` liga também sem o guard.
  Log: `P68 NaN hold on 32-bit float colour targets ...: on`, `P68 NaN hold: fs=... , N float outputs checked before M
  returns` (16 primeiros) e `P68 NaN hold: N pipelines ...`.
- Checagem local: `test_tbuf_mirror` com as 6 variantes do CI (nova: `MC7_TM_SEARCH_US=0`) e dois casos novos (14i: 961
  endereços em fatias de 64 — a passada continua, responde no fim e a segunda passada confirma no envio 32; 14j: dois
  lugares em fatias diferentes nunca respondem); `test_nan_hold` (P66 e depois o hold: 2 saídas, 3 returns — um dentro
  de laço —, gl_FragDepth e saída nunca gravada de fora; spirv-val 1.1 com OpKill e 1.3 com OpTerminateInvocation);
  `test_nan_guard`, `test_nan_chain`; syntax-check do HAL com o mesmo conjunto de erros da 121. Não testado em aparelho.

## 118.40.123 — FC 27: menus e início esticados (P69); DB: mips do streaming (P70), 1ª textura BC sem trava (P71)
Retorno da 122 (12-11 15:32, FC 731ae9fe; DB 121 de 12:18): "iluminação do FC ainda; DB fps baixo e gargalos do
início ao fim, menus também; esticar tudo do menu e início no FC; cenas travando, carregamento péssimo no FC e no DB".
- **Diagnóstico FC (log 122, ~240 s, sem mc7_display):** menus 55-60 fps; carregamento 18-45 fps; cenas 37-48 fps com
  1000-1260 draws (GPU p50 ~20 ms, gravação do replay 21-22 ms, metade preparo de texturas do host); partida 47-58.
  Pior trava: quadro ~1900 (50 s), 2,4 s com 22 pipelines novos compilados no caminho do quadro (120-200 ms cada,
  "first met in this run"). Preparo de texturas ~9 ms/quadro do fim da carga ao fim: reenvio do host de texturas que a
  CPU escreve (memória do jogo tipo 0x7, sem cache) — sem chave no host. Luz: sem dado novo (pedir o mc7_display da
  123 e vídeo perto do gol).
- **Por que o menu do FC não enchia:** a imagem de fundo do menu é um trapézio (inclinada em 3D): na captura da 113
  (2712x1220) o lado direito vai de x = 0,793 w no topo a 0,811 w embaixo; o P62 só pega |x| = 0,8 w ± 0,3 %.
- **P69 (`mc7_fc_bg_fill.h`, `p40_dual_create`):** `mc7_bg_vs_ex` com faixa e escala (`mc7_bg_band_p62` igual ao de
  antes; `mc7_bg_band_p69`: |x| de 0,775 w a 0,83 w e |y| de 0,98 w a 1,10 w, x vezes 1,29). Todo módulo de vértice
  que o P62 pegou também é refeito com a faixa do P69 + clip emu + loop guard + DenormPreserve + P66 (`p69_chain`) e
  guardado por handle (`mc7_bg69_*`, hash conferido com `mc7_mod_hash`, esquecido no destroy). Pipeline cujos alvos de
  cor são todos 8-bit UNORM/sRGB (o quadro onde os menus são desenhados; dynamic rendering ou render pass clássico pelo
  registro do P41, agora com `u8` e ligado também sem narrow RT) recebe essa cópia só naquela chamada. A imagem
  inclinada cobre o quadro e mantém a forma (esticada 1,29x); 3D com atributos, torcida (e38404aa6d2bcaa9) e alvos
  float ficam como antes. Se o driver recusar um pipeline com cópia (P41/P68/P69), ele é refeito como pedido.
  `MC7_FC_MENU_FILL2=0` desliga (o P62 continua). Log: `P69 FC 27 menu fill ...: on`, `P69 menu fill: N vertex modules
  with the stretch kept`, `P69 menu fill: N pipelines into the 8-bit frame with the stretch so far`.
- **Diagnóstico DB (log 121):** batalha 52-59 fps; cenas pesadas 34-44 fps (GPU p50 20-23 ms; gravação 21-27 ms com a
  CPU principal a 2,0-2,3 GHz); menus 26-48 fps com 41-95 draws (latência gravação→GPU ~20 ms). Trava de ~4,4 s nos
  quadros 17826-17828: 216 imagens novas, 3,4 s "com o primeiro conteúdo" (host). Erro: 48 "R42 ETC incompatible copy
  image ... this transfer skipped": o Unreal refaz a textura maior e copia os mips da menor (64x128 → 256x512 e
  128x128 → 512x512 a partir do mip 2); a menor (< 256) ficava decodificada (RGBA8) e a maior ETC2 — cópia impossível,
  mips vazios. E o 1º vkCreateImage BC3 levou 1129,9 ms (montagem dos pipelines do decodificador BC/ETC, sem cache).
- **P70 (`mc7_bc_upload.h`, `p70_etc_min`):** no DB e no Hogwarts toda textura BC a partir de 4x4 fica ETC2/EAC (antes
  256): as cópias do streaming viram cópias de blocos. `MC7_ETC_SMALL=0` volta a 256, `1` liga em todo título.
- **P71 (`p71_bc_early`):** quando o probe de texturas termina, os pipelines do decodificador BC/ETC são feitos numa
  thread própria (o destroy do device espera ela). Log: `P71 BC/ETC decoder made ahead ...: ready in N ms`.
  `MC7_BC_EARLY=0` desliga.
- Relatório de prontidão "Placed memory maps FAIL": é o relatório do driver do sistema (selftest com "GPU driver:
  system": "a placed map does not work"); com a ponte os jogos usam placed maps ("a placed map works ... used without
  the extension").
- Checagem local: `test_bg_fill` (P62 igual; P69 em `.p69` válido no spirv-val, OpFMul sem OpFNegate; gate e
  registro), `test_bg_lvp` no lavapipe (trapézio da 113: original 126/128/130 colunas, P62 igual, P69 160/160/160;
  também w 2→1,2, viewport invertido e inclinado ao contrário; painel ±0,5, ±0,76, ±0,86, caixa curta, além de 1,1 w,
  quadro cheio e 3D com atributos ficam iguais); syntax-check do HAL com o mesmo conjunto de erros da 122, 0 avisos.
  Não testado em aparelho.

## 118.40.133 — (branch mali/mc7-b23-baa800a-crowd, sobre o baa800a do Builder, run 50254593556) torcida como na 114 / b5
Pedido do usuário: "pegar essa versão [baa800a] e atualizar pra corrigir a torcida; pegar a build 114 ou a b5, que foi estável nas torcidas, e implementar nessa versão".
Auditoria da torcida no baa800a contra a 114 (2862aa7) e a b5 (751b3c7): o espelho P47 (`mc7_tbuf_mirror.h`) só diferia da 114 num comentário (o Builder disse "intacto", mas não era byte a byte);
`mc7_tbuf_refresh/bits/atom.h` e os testes iguais; os ganchos do HAL (`mc7_tm_/mc7_tr_/mc7_df_` na mesma ordem) iguais; P75 (lotes BC→ETC), P76 (cache de pipelines) e P77 (barreiras globais
idênticas na mesma chamada) não tocam a torcida. O que o commit de "economia de RAM" do Builder enfraqueceu e a 114/b5 não tinham:
- **P41 (`mc7_df_hold`) 16 → 8 submits**: é a correção da torcida piscando (views/imagens pequenas destruídas enquanto quadros em voo ainda as leem). Voltou a 16 (o arquivo fica idêntico ao da b5).
- **P49 (limite do cache de imagens) 1024 MiB em aparelho ≤ 9 GiB**: na 114 e na b5 é 1600 (a b23 tinha 1536). O limite é o que impede o host de expulsar as texturas da torcida (lidas só pelo pool)
  como "sem uso": com o limite fixo o host não mede pressão para imagens (`g_img_pinned`). As imagens de uma partida ficam em 0,2–0,5 GiB nos logs, então 1600 não custa memória até uma sessão longa. Voltou a 1600.
- `mc7_tbuf_mirror.h` restaurado byte a byte da 114.
Mantido do baa800a: FBL desligado no FC, P66 desligado no 0.2.2.x, P75-P77, P76, divisão replay/encoder (cpu6,7 / cpu4,5), M_PURGE sob pressão, upload 3 / 262144 (o "stock" da b5).
Acrescentado da linha 129-132 (que o usuário testou): P78 (pool dos blocos grandes do host; `MC7_HOST_POOL=0` desliga) e P59 ligado no FC com host conhecido (`MC7_GPU_PROF=0` desliga).
Não repetido (regrediu na 131): isenção da torcida de NaN bits/P66/loop guard e robustez 1/1 (P79).
- CI: a política confere os 7 arquivos da torcida contra a 114 (`CROWD114.blobs`), `mc7_defer_destroy.h` contra a b5 (`CROWDB5.blobs`), e que o limite 1600 e o hold 16 existem.
- Observação das medições antigas: nas corridas 129/130 o espelho P47 contou "images mapped" 1245 (≈5 imagens da torcida refeitas por segundo) na 129 e 3 na 130; a diferença entre as duas foi a separação dos
  núcleos do encoder (P24) e o P59. No log novo: se "images mapped … at once" crescer ~5/s, o host está refazendo as imagens da torcida (é o que pisca).
Não testado em aparelho.

## 118.40.134 — (branch mali/mc7-b23-baa800a-crowd) luz de 720p da 130 de volta, P57 no FC, P75 desligado
Teste do usuário na 118.40.133 (06:29 local, 720p handheld: `DM_OPMODE=0`, 1280x720; 58 s: menu → escolha de time → partida → carregamento → pré-jogo; sem vídeo). Pedido: luz "muito embranquecida" nas cenas/replays,
tela de carregamento, escolha de time (o personagem aparece) e "iniciar partida" com quedas de FPS, e no Dragon Ball Sparking! ZERO texturas bugadas e quedas de FPS (sem log do DB neste envio).
- **Luz (P80, `p80_light_a`):** o baa800a do Builder (base da 133) desligou a emulação de feedback loop, o P66 no 0.2.2.x e os twins P68 de 16 bits / B10G11R11 para acertar as cores das cenas no 1080p; no 720p da 133 a luz
  ficou "muito embranquecida", e as 129-130 (com esses três) foram "normais" a 720p (bd52a21: "720p a iluminação do campo fica normal"). Modo handheld (`DM_OPMODE=0` ou sem valor) volta ao conjunto da 130:
  `mc7_fbl_emu.h` do bd52a21 (render pass clássico e dinâmico), P66 em todo shader, `mc7_nr_f32` com B10G11R11 e 32 bits multicanal (`mc7_nr_expand`), seleção de hold/twin como no bd52a21, `P68_TWIN_CAP` 1024. Docked mantém o baa800a.
  `MC7_LIGHT_SET=1/0` força um ou outro. Log: `P80 FC 27 lighting set: ...`. Esse conjunto custa ~250 pipelines twin (RAM) e o STORE forçado dos passes clássicos com feedback loop: foi o que a 130 já pagava.
- **P75 desligado** (`MC7_P75=1` liga): nos logs do FC "merges=0, repeated source decodes avoided=0"; o teste cobre só a função de junção, não o conversor que consome as regiões juntadas; texturas de DB (arrays, páginas de
  virtual texture) são onde ele poderia agir.
- **P57 ligado no FC** (as chamadas de imagem/memória/cópia; as escritas de descritor ficam sem tempo): os travamentos de 400-2200 ms da thread do replay não têm causa nomeada (o "new images ... with their first content" do
  host soma o dele e o do driver). Log: `P57 slow driver call: ...` (≥ 20 ms) e `P57 driver call time since start: ...` a cada 30 s.
- **P59 a cada 600 quadros no FC (era 1800):** na 133 o quadro perfilado (1801) não deixou quadro longo; mais perfis (a cada ~10 s) dão os passes mais caros de cada cena (menu, escolha de time, carregamento, entrada em campo, replay).
- **P81 (`mc7_p81_slow_cmds.h`, só FC, `MC7_SLOW_CMDS=0` desliga):** tempo de `vkQueueSubmit/2`, `vkEndCommandBuffer`, `vkCmdCopyBuffer`, `vkCmdCopyBufferToImage`, `vkCmdBeginRenderPass/Rendering` e
  `vkQueuePresentKHR` por fora de todos os outros ganchos (inclusive o espelho P47, que fica como na 114): `P81 slow call: <nome> <ms> ms on tid ... (...)` para chamadas ≥ 20 ms e `P81 command-path call time since start: ...` a cada
  30 s. É o que falta para dar nome aos 400-540 ms de CPU da thread do replay (o 421 ms do quadro 1218 da 133 coincide, no relógio, com a primeira atividade do espelho P47: `P47 mirror: host upload into image 16384x4 ... GPU write of
  170496 bytes` às t=34,6 s do log do driver = t=31,25 s do host, mas as buscas seguintes do espelho às 36 s não pesaram na CPU — hipótese a confirmar com o P81).
- **Diagnóstico da 133 (host + driver):** 125 mil faltas de página maiores em 85 s (mesma ordem das 129/130: 95-114 mil), memória disponível 2,6 GB → 0,9 GB, RSS 2,2 GB (imagens 640 MiB, pools 450 MiB, scratch 80 MiB); a thread do
  replay leva ~1,4 ms por falta (swap em flash — "Memory extension" — ou páginas de código/arquivo expulsas). Congelamento de 2,2 s no carregamento da partida (host t=41,7 s, quadro 1460): 190 imagens novas com 1007 faltas maiores
  na thread do replay, 30 MB de textura em 657 ms; 583 quadros longos em 58 s, 300-430 ms esperando fence de GPU com a GPU ocupada 11-21 ms (a GPU também sofre sob pressão de memória). Cenas pesadas depois do carregamento:
  GPU p50 29-31 ms com 620-700 draws (31-33 fps; provavelmente as cenas de entrada em campo), menu 150-260 draws a 40-59 fps. A conversão BC→ASTC chegou a 34.816 regiões / 41,6 M blocos / 4.440 imagens em 58 s (carregamento).
  Pontos de memória que o driver controla já estão no limite (P49 fixo em 1600 MiB só protege a torcida; o host mantém 84-90 imagens "superseded", 150 MiB, porque `DM_VK_IMG_DEAD` está em 0).
- **Torcida:** inalterada em relação à 133 (arquivos da 114 byte a byte, hold 16, P49 1600).
Não testado em aparelho.

## 118.40.135 — (branch mali/mc7-b23-baa800a-crowd) a busca do espelho da torcida em fatias com orçamento pela taxa de envios
**DESFEITO na 118.40.136:** a busca em fatias deixou 7 de 9 imagens da torcida sem mapa (ver a seção 136). O que vale daqui é o diagnóstico (P81) e o texto abaixo sobre a causa dos 140-183 ms.
Teste do usuário na 118.40.134 (12:18 local, 249 s, host + driver): "Torcida demorando renderizar e outra procura as iluminações que estão incorretas".
- **O que o P57/P81 mostraram (a causa dos 400-540 ms "sem causa" de todos os logs):** 20 chamadas lentas de `vkCmdCopyBufferToImage` de 26-183 ms em 5 s, todas em imagens de 16384 de largura da torcida
  (x3, x4, x14, x16), às t=46,4-55,8 s do log do driver, exatamente nos instantes das buscas do espelho P47 (`search 2..16`): cada busca lê memória sem cache (36 janelas, ~290 ns por leitura) na thread que grava os envios do host
  **com o lock do espelho**, e a thread do replay espera o mesmo lock (duas threads paradas ~150 ms ao mesmo tempo às t=53,6-54,6 s: `vkCmdCopyBufferToImage` de 128x32, 64x16, 32x8, 256x256 de 130-165 ms). A 114 (que a b5 restaurou) já era assim:
  a 119/120/122 tinham achado e consertado (`MC7_TM_SEARCH_PACE`, `MC7_TM_SEARCH_US`); o "exato 114" trouxe de volta. P81 por 241 s: `vkCmdCopyBufferToImage` 158 mil chamadas, 3865 ms (só as 20 lentas dão ~2,2 s); `vkQueueSubmit` 1,7 s,
  `vkCmdBeginRenderPass` 1,9 s, `vkCmdBeginRendering` 0,5 s (1-2 % do tempo). P57: `vkCreateImage` 5994 chamadas / 1850 ms (0,31 ms cada), `vkAllocateMemory` 1026 / 926 ms (máx 51,8 ms), `vkMapMemory2` 135 ms.
- **Mudança na torcida (a única):** `mc7_tbuf_mirror.h` = o da 114 + a busca em fatias da 122 (`MC7_TM_SEARCH_US`, 3000 µs; a passada pela memória do jogo continua do ponto onde parou no próximo envio daquela imagem; as decisões são as da 114) com o
  espaçamento da 120 desligado (`MC7_TM_SEARCH_PACE=1` liga) e **orçamento por taxa de envios** (`mc7_tm_budget_us`): 5 % do intervalo desde o envio anterior da imagem (`MC7_TM_SEARCH_DUTY`), no mínimo a fatia e no máximo 40 ms
  (`MC7_TM_SEARCH_MAX_US`). A x34 recebe 10-40 envios por segundo (fatias de 3 ms: aprende em ~1-2 s), a x16 de 8 bytes ~1 por segundo (fatias de até 40 ms: ~3-4 s por passada). `MC7_TM_SEARCH_US=0` devolve as buscas inteiras da 114.
  Os outros 5 arquivos da torcida seguem iguais aos da 114 (CROWD114.blobs: espelho e teste com os blobs novos); o teste do espelho ganhou os casos 14i/14j da 122, o 14k (orçamento) e a 6ª variante do CI (`MC7_TM_SEARCH_US=0`).
  Aprendizado na 134: x16 2395 ms / 3 envios depois da criação, x14 3829 ms / 6, x34 3735 ms / 24; depois estável (9 imagens seguidas, ~60 atualizações/s, 0 "let go" após t=68 s).
- **Luz:** no log da 134 a emulação de feedback loop (ligada pelo P80 no handheld) **não achou nenhum desenho que amostra o próprio anexo em 249 s** (nenhuma linha `classic pass reopened ...`): ela não age nas cenas deste teste. O conjunto P80 deixou
  de ser "muito embranquecido" (o usuário não repetiu a queixa); sobra "iluminações incorretas" sem vídeo/minuto. Para achar o passe/shader que escreve NaN/Inf: uma sessão com `DM_VK_NANSCAN=1` (e `DM_VK_NANSCAN_LINES=400`) no
  Ambiente extra lista, no log do host, cada passe com NaN/Inf, o anexo (formato, tamanho) e os VS/FS dos desenhos; custo: um dispatch por anexo float por passe.
- **Perfis de GPU (P59, 21 no log):** jogo 10-13 ms GPU (passe principal 1280x720 c0:122C d:126C, 154-260 draws, 4-7 ms); a cena de entrada em campo (quadro 3601): 34 ms, o jogo cai para 1136x640 (resolução dinâmica do próprio jogo) — passe principal
  14,7 ms/362 draws, sombra 1024x1024 3,3 ms/219 draws, pré-passe de profundidade 3,0 ms/221 draws, 195 dispatches de compute 3,6 ms; 51-54 fps no fim (replay/comemoração, quadro 11401: 39 passes, 18 ms).
- **O congelamento de 2,5 s do carregamento** (quadro 2115, t=53,4 s, CPU do processo 80 ms) não é do driver: o processo inteiro parou (faltas de página maiores no swap, memória livre ~1 GB).
Não testado em aparelho.

## 118.40.136 — (branch mali/mc7-b23-baa800a-crowd) torcida da 114 de volta byte a byte; P59 / P57 / P81 também no Sparking! ZERO
Teste do usuário (12:38 DB na 134; 12:45 FC na 135 + um print da torcida no minuto 02:03): "torcida tá buga ... corrigir o DB todas as texturas e FPS ... toda iluminação e shaders, sombras, branqueado".
- **A torcida bugada é da 135.** O print (figuras de papelão com uma mancha escura redonda no peito, em quase todas) é de um jogo com `P47` em fatias: no log da 135, `images mapped ... of 9 followed now` = **2** (só a x14 e a x34, de 16 bytes);
  as duas x16 de 8 bytes, as x4 e a x16 de 4 bytes ficam `not mapped` (a x4 de 4 bytes: 1505 envios do host, 52 buscas sem resposta). Na 134 (espelho da 114 inteiro) a x14, a x34 e as duas x16 de 8 bytes estavam `mapped`.
  Causa: a busca só roda quando o host envia linhas da imagem, e as x16 de 8 bytes recebem 1-7 envios na sessão toda (os dados chegam por cópias da GPU); fatiada a 3-40 ms, a passada da memória do jogo e a das cópias
  (`the copies' pass stopped, not again for uploads this batch`, `best address 0 votes`) nunca terminam, e o voto da 114 (dois acordos) nunca fecha. A 114 inteira (60-183 ms por busca) fecha com 1-2 buscas.
  **Volta o `mc7_tbuf_mirror.h` / `test_tbuf_mirror.c` da 114 byte a byte** (blob 88fdcd6e…; `CROWD114.blobs` como na 133/134; o CI confere). Sem "exceção" nenhuma: a regra "torcida da 114, nunca troca" vale.
- **O que custa a 114 (aceito):** 20 buscas de 26-183 ms por sessão, quase todas nos 5 s em que as imagens da torcida nascem (tela de carregamento / entrada no estádio); as duas threads que gravam envios (tid do replay e a do encoder) param juntas
  porque `mc7_tm_up` pega o `mc7_tm_mu` antes de saber se a imagem é da torcida. Nada fora do espelho tira isso sem mudar o espelho.
- **Sparking! ZERO (log da 134, 12:38, 2 min):** sem erro de textura no driver (`etc_rejected=0 etc_copy_fallback_images=0`, ASTC `mismatches=0` nos 6 modos, `R42 incompatible copy` nenhum).
  Batalha 46-50 fps: gravação do replay **18-21 ms por quadro** (draws 4,8 + preparo de textura 1,2 + commit 3,8-4,4 + **outras gravações 8-11 ms**; 550-660 draws, 31-37 passes, 55-66 barreiras (21-27 totais), 18,8 dispatches, 7,1 submits por quadro) com GPU 14-15 ms p50:
  limitado pela CPU do replay. Travas: primeiro quadro 13,5 s (2366 imagens novas, 6,7 s), 4,2 s (190 imagens), 2,9 s e 3,1/2,9 s com a GPU ociosa (espera de fence de 3,2 s com GPU 6-31 ms: pressão de memória / RVT 1122x1122).
  Pipelines em segundo plano (`DM_VK_PSO_ASYNC=2`, o padrão do launcher): 104 na fila, 101 feitos, mediana 99 ms, p90 508 ms, máx 1753 ms, **696 draws pulados à espera** (o host pula o desenho até o pipeline ficar pronto: objeto/material faltando por alguns quadros, parece textura bugada; a lista de prewarm cresce a cada sessão).
  FC e DB têm o mesmo "not mirrored into its storage: no push descriptors" (16 linhas, só texturas 1x1): não é do DB.
- **Mudança (só diagnóstico, comportamento igual):** `P59` (GPU por passe) liga no DB na 0.2.2.x (um quadro em 900; `MC7_GPU_PROF=<n>`), `P57` (chamadas lentas de imagem/memória) e `P81` (submit, end, cópias, begin pass, present) ligam no DB (as escritas de descritor ficam sem tempo, como no FC).
  Para a próxima: o log do DB passa a dizer quanto das "outras gravações" é do driver e qual passe pesa na GPU.
- **Luz:** o conjunto P80 (handheld) é idêntico ao da 130 em tudo que muda o desenho (diff 130→136: P76 cache privado, P77 barreiras repetidas, P75 desligado, escalas de scratch; nenhuma mudança de shader/pipeline/robustez). O host passou a rodar o FC com `DM_VK_INSTANCE=1` (Game settings › Instanced draws; ausente na 130, presente
  da 132 em diante): draws por quadro 935 → ~420 e gravação do replay 14,1 → 10,8-13,0 ms (ajuda a CPU). Sem NaN scan nem vídeo não há como localizar a "iluminação incorreta" pelo log: pedido de vídeo curto com a cena (ou uma sessão com `DM_VK_NANSCAN=1`).
Não testado em aparelho.

## 118.40.137 — (branch mali/mc7-b23-baa800a-crowd) Sparking! ZERO: NaN bit tests + P66 ligados, `DM_VK_TBUF_GW=1` (o padrão do host); FC igual à 136
Teste do usuário na 118.40.136 (DB 13:24 com 5 prints; FC 14:58, 720p handheld, 125 s): "torcida não corrigida, iluminação e fps, DB texturas bugadas, imagem tremendo e borradas; FC em cenas e animações a iluminação não está certa; 1080p e 720p".
- **O que os prints do DB mostram:** o menu principal (3D a 1920x1080) está limpo; na arena de lava (seleção de personagem, diálogo pré-luta) Vegeta, Goku e Gohan aparecem pixelados, com pontos pretos que mudam de quadro a quadro e bordas serrilhadas.
  O perfil de GPU por passe (P59 no DB, primeira vez) explica a resolução: a cena 3D da batalha é feita em **768x432** (passes `c0:122 c1:77 d:129` = B10G11R11 + velocidade R16G16 + D24S8, 31 passes por quadro com 55-95 draws cada, 8,8 ms de 14,7) e **um único draw de tela cheia a 1920x1080 `c0:37`** (0,42 ms)
  a sobe para o quadro final (depois 76 draws de HUD); há um compute de 5184 grupos de 64 (= 768x432) de pós-processo. Ou seja, o jogo escolhe 768x432 (a resolução dinâmica/modo dele; menus a 1080p) e o host só ajusta a janela (SGSR 1 no present, `DM_VK_NDSR=4`; sem rede neural, sem DLSS: o log não tem NDSR/DLSS).
  `DM_VK_INSTANCE` não está ligado no DB (o usuário não ligou o teste que sugeri).
- **Hipótese principal para o pontilhado preto que muda de quadro (tremendo):** NaN no buffer HDR da cena que o anti-aliasing temporal do jogo carrega para o histórico. O DB não tinha o que o FC tem desde a 118/120: `P40 NaN bit tests` (as guardas `isnan`/`isfinite` do Unreal viram teste de bits,
  porque o compilador da Mali pode dobrá-las para falso sem os controles de float) e **P66** (`SignedZeroInfNanPreserve` em todo shader, min/max/clamp exatos para NaN). `cv5_float_profile()` agora vale para o FC 27 **e** o Sparking! ZERO (host reconhecido); `MC7_NAN_BITS=0` / `MC7_NAN_KEEP=0` desligam. No log do DB passam a sair
  `P40 NaN bit tests: N modules, M tests rewritten` e `P66 NaN kept: N modules ... M with RelaxedPrecision, K with Float16` (o que diz se os shaders do DB usam meia precisão: se usarem, é o próximo suspeito).
- **`DM_VK_TBUF_GW=1` no DB** (`mc7_peanut_gpt.h`): o README do host para o jogo diz que `DM_VK_TBUF_GW=1` (com `DM_VK_PSO_ASYNC=0`) evita draws pulados e os cortes/auras do cel-shading sumindo (um texel buffer só de leitura sobre um intervalo que um compute acabou de escrever é lido do buffer da GPU e não da cópia antiga da CPU).
  O 0 que o driver mandava vem da regra "Mali: 0, menos DS2 e Hogwarts", escrita para as tabelas da torcida do FC 27 e do Stray. `DM_VK_SB_GW=0` vai junto (a pergunta "há escrita pendente em algum lugar?" por draw do host 0.2.2.x, B23). `MC7_TBUF_GW=0/1` e `DM_VK_SB_GW` do usuário valem. Teste novo `test_db_defaults.c` (DB 1/0, FC 0, Hogwarts 1, outros 0).
  Não mexi no `DM_VK_PSO_ASYNC` do DB: no log da 136 foram 151 draws pulados (696 na 134) e 15 pipelines em segundo plano (61 na 134): a lista de prewarm cresce (311 → 401 chaves) e o problema cai a cada sessão; síncrono trocaria isso por travadas de 100-1750 ms.
- **FC (log da 136):** a torcida é a da 133/134 (espelho da 114 byte a byte): 4 imagens mapeadas (x14, x34 e as duas x16 de 8 bytes, 3,4-4,3 s depois da criação), as outras 5 (x4 de 16 bytes ×2, x16 de 4 bytes, x4 de 8 e de 4 bytes) sem mapa (sem cópias da GPU para achar: 49-50 buscas sem resposta, 830-1060 envios do host)
  — igual à 133 (que o usuário não criticou) e à 134. A emulação de feedback loop do P80 não achou nenhum desenho que amostra o próprio anexo (nenhuma linha `reopened` em 129/130/132/135/136; só no Hogwarts, 123). 63 de 65 pipelines de exposição têm gêmeo NaN-hold.
  **Custo grande da torcida na CPU do replay:** `texture prepare` 0,4 ms/quadro nos menus e **7-8,5 ms/quadro com a torcida na tela** (o host envia 5-6 MB/quadro das tabelas da torcida, lendo memória do jogo sem cache; 160-178 faltas de proteção de escrita por quadro): metade do orçamento de 16,7 ms do replay. Não é do driver (o P53 troca a fonte do envio pelo buffer da GPU, mas a leitura da CPU do host já foi feita).
  O host passou a rodar o FC com `DM_VK_INSTANCE=1` (Game settings › Instanced draws) desde a 132; não está provado que mexa na torcida/luz, mas é a única diferença de ambiente entre a 130 e a 136 que o driver não controla: teste de um fator = desligar no FC e comparar.
- **Resumo de CPU do driver no DB (P57/P81, 120 s):** `vkAllocateMemory` 1917 chamadas / 1832 ms (~1 ms cada), `vkMapMemory2` 969 / 761 ms, `vkCreateImage` 5220 / 617 ms, `vkQueueSubmit` 35494 / 2042 ms (0,058 ms; ~7 por quadro), `vkCmdBeginRenderPass` 47200 / 690 ms: ~1,5 ms por quadro de batalha;
  as "outras gravações" de 8-11 ms são código do host. Primeiro quadro do DB 12,6 s (2366 imagens novas), mais 3,8 s e 2,3 s: ~metade é alocar/mapear/criar imagens.
Não testado em aparelho.

## 118.40.139 — (branch mali/mc7-b23-baa800a-crowd) FC: luz e torcida de volta às condições da 133 (a que o Builder acertou) mais o hold de Inf dos alvos 32 bits multicanal; junta a 138 do Builder (P82, P83, DB NaN/SB_GW)
Pedido do usuário depois da 137: "você não corrigiu nada, tenta novamente / faça tudo, não deixe nada de fora": torcida, luz em cenas e animações, branqueado, FPS no 1080p e no 720p; DB texturas, imagem tremendo e borrada.
**Base:** c93c789, a "118.40.138" que o Builder subiu em cima da minha 137 enquanto esta estava pronta (CI verde: P82 vertex Position invariante em FC/DB, P83 corte do cache RAM de shaders sob pressão, DB com `MC7_NAN_KEEP/BITS=1` no perfil `mc7_cv6_performance` — na 137 esse perfil forçava 0 antes do hook de shader e o P40/P66 do DB nunca ligava —, `DM_VK_SB_GW=1` no DB). Esta 139 reaplica por cima o conjunto de luz/torcida do FC; renomeei para 139 para não repetir o número.
- **Linha do tempo que decide o FC (queixa do usuário por build, 720p handheld):** 133 (baa800a: sem FBL, sem P66 no 0.2.2.x, P68 sem o hold de Inf multicanal, NaN bit tests ligados) = torcida sem queixa, "muito embranquecido";
  134/135/136 (P80 = o conjunto inteiro da 130: FBL de passes clássicos + P66 em todo shader + P68 "expandido") = branqueado resolvido, mas "torcida demorando / bugada / não corrigida" e "iluminação de cenas e animações não está certa" (as mesmas queixas das 129/130,
  que tinham o mesmo conjunto). O commit do Builder diz "restore 114 crowd & scene colors" e foi justamente ele que tirou FBL de passes clássicos, P66 e as gêmeas B10G11R11. Nenhum log de FC das 129-136 tem uma linha `pass reopened` (o FBL nunca agiu), e as
  pipelines de exposição (63-65, `float_kinds=2 twin=1`) são as mesmas nos dois conjuntos: logo o que muda na luz entre 133 e 134 é o **hold de Inf nos alvos 32 bits multicanal** (`f32&4`, `hold_inf`), o P66 e o FBL. Só o primeiro tem cara de ser o conserto do branqueado.
- **Mudança (P80 reescrito, `p80_mode`):** 0 = baa800a (docked, 1080p; também `MC7_LIGHT_SET=0`); **1 = handheld por padrão: baa800a + `mc7_nr_expand=2` (multicanal 32 bits = tipo 5, Inf-hold; B10G11R11 fora do tipo 2) + lógica de gêmeas da 130, sem FBL, sem P66**; 2 = o conjunto inteiro da 130
  (`MC7_LIGHT_SET=130`: FBL, P66, B10G11R11). `p40_fbl_emu()` no FC só com o conjunto 130 ou `MC7_FBL_EMU=1`; `p66_on()` no FC em host 0.2.2.x só com o conjunto 130 ou `MC7_NAN_KEEP=1` (no DB continua ligado: 137). `test_nr_kinds.c` cobre os três modos de `mc7_nr_f32`.
  A torcida fica com o espelho da 114 byte a byte, `hold 16`, P49 1600 e agora as mesmas condições de shader/passe da 133. P59 do FC: um quadro em 3600 (era 600; o quadro perfilado desliga o encoder do host).
- **DB (137 + 138 do Builder):** NaN bit tests + P66 (agora de fato ligados: a 138 do Builder corrigiu a ordem com `mc7_cv6_performance`) + `DM_VK_TBUF_GW=1` + `DM_VK_SB_GW=1` (escolha do Builder; o padrão do host é `sb_gw` desligado e o README do host só pede TBUF_GW=1: no próximo log do DB conferir as linhas `tbuf gw: texture ID` e o `texture prepare` do replay; se o custo subir sem essas linhas, voltar a 0). Os 5 prints (arena de lava: personagens pixelados com pontos pretos que variam por quadro) batem com o perfil de GPU: cena 3D a 768x432 + 1 draw de tela cheia a 1920x1080.
  **Subgrupos:** nos dois jogos o host roda todo shader com operações de subgrupo como "subgrupo de 1 invocação" (a biblioteca é de 64 lanes, a Mali tem 16 fixo e não dá para fixar: `subgroup shaders (built for 64 lanes; the device's 16 ...): compute one lane`; FC: 6+ shaders listados, entre eles o
  `c22e98a6160841e8` de 1 grupo 2x por quadro; DB: `fa5e1dc5bb45bb9b` e `e17ea810bfe92442` a cada quadro). Reduções que terminam em átomo de um líder funcionam; reduções que usam o valor do grupo depois (média de exposição, estatísticas de vizinhança do TAA) saem erradas. É a causa candidata comum de "exposição que pisca/branqueia"
  (FC) e "TAA que treme" (DB), e **não tem conserto geral no driver sem os shaders** (emular 32/64 lanes em 16 com memória de workgroup exige barreira em fluxo uniforme). Próximo passo possível: um censo dos módulos de compute reescritos (hash, tamanho de grupo) para escolher quais emular.
Não testado em aparelho.


## 118.40.142 — (branch mali/mc7-b23-baa800a-crowd) sobre a 141 do Builder (DB no perfil 114): DB pipelines síncronas (README do host), FC uploads pequenos sem esperar a trava do espelho da torcida (P88), gêmea sRGB da BC7 no caminho CV2 (P89)
Teste do usuário na 118.40.140 (FC 18:16 e DB 18:19, `mc7_display`; prints da 138 às 17:38; vídeos 15:30-15:37): torcida "de papelão" ao longe, 38 FPS (1% 19) no plano aberto do estádio; DB com texturas erradas, tom vermelho na arena de lava, imagem tremendo/borrada.
**Base:** 618c882, a 141 do Builder ("restore build 114 Sparking and FC crowd profile": DB volta ao decodificador BC original da 114, sem ASTC/ETC, loop guard, P66/NaN e otimizador por padrão; `DM_VK_TBUF_GW=0`; FC respeita o `DM_VK_INSTANCE` do launcher; P82/P84 só com opt-in). Espelho da torcida da 114 intocado (`CROWD114.blobs` / `CROWDB5.blobs` iguais byte a byte).
- **Por que as texturas do DB estavam erradas na 134-140:** nos logs do host do DB na 134 e na 136 há 1268 e 1432 linhas `texture ... format 0x4e/0x4d (VkFormat 145) ... vkCreateImage -11` por sessão (473 de 256x256, 367 de 64x64 com 7 mips, 244 de 128x128 e uma de 3840x2452 mostrada como não ligada); zero nos logs da linha 0.2.0 e zero no FC.
  O host 0.2.2.1 cria toda BC com `MUTABLE_FORMAT` e uma lista de 2 formatos [o próprio, a gêmea sRGB]. No caminho CV2 (estrito) a BC7 do DB era decodificada para R8G8B8A8 e `cv12_compat_mode` usava o valor do formato como "modo": a gêmea BC7_SRGB virava "outro codec", `cv8_astc_chain_map` recusava a lista (nenhuma linha `CV2P13 ... guest=145` no log da 140).
  O perfil 114 do Builder (141) tira o DB desse caminho: no decodificador original a lista é mapeada por `mc7_bc_format` ([R8G8B8A8_UNORM, R8G8B8A8_SRGB]) e a vista gêmea passa (conferido no código), então essas texturas voltam a ser criadas na 141/142.
- **P89 (caminho CV2, hoje sem efeito no DB):** BC7_UNORM e BC7_SRGB com o mesmo modo em `cv12_compat_mode`; `bc_create_view` aceita a vista gêmea só em imagem `MUTABLE_FORMAT` (`bc_image_mutable`), e `r32_copy_compatible` aceita cópia entre as duas. Só vale se o DB voltar ao caminho CV2 (a falha de ~1400 texturas por sessão não volta). BC6H U/S, BC4/BC5 SNORM e outros títulos inalterados. `test_p89_bc7_twin.c` (falha com o header antigo: verificado).
- **DB `DM_VK_PSO_ASYNC=0`** (`mc7_peanut_gpt.h`, `mc7_db114()`): o README do host para o jogo pede `DM_VK_PSO_ASYNC=0` no Android (sem draws pulados, sem cortes/auras do cel-shading sumindo), e o rendering.md do host diz que o resultado de um draw pulado que o jogo guarda fica errado na sessão. O launcher mandava 2 (696 draws pulados na 134, 151 na 136; a 114 também rodava com 2). Os snapshots de texel buffer da 114 (`TBUF_GW=0`, escolha do Builder) ficam. `MC7_DB_PSO_ASYNC=<n>` mantém outra escolha. `test_db_defaults.c`: DB=0 (mesmo com o launcher em 2), override 2, Hogwarts 2, FC 0.
- **P88 (FC, travadas no começo da partida):** no log da 140 os 28 `vkCmdCopyBufferToImage` lentos do P81 (632-659 s) vêm em pares: a busca da torcida (P47) numa thread de gravação e, nos mesmos milissegundos, um upload de 512x512/256x256/128x128/64x64/8x8 (e um 268x49) na outra, esperando a trava `mc7_tm_mu` (13 pares, 22-147 ms cada, 0,76 s no total).
  O hook do espelho pega a trava antes de procurar a imagem e só segue imagens de 16384 texels de largura. `mc7_p88_upload_route.h` (novo; nada no espelho muda) fica na frente do hook só quando o espelho está ativo: largura conhecida (lista de imagens da camada BC, toda imagem no FC 0.2.2.x) e diferente de 16384 → direto para a próxima chamada, exatamente o que o hook faria, sem a trava; 16384 ou imagem desconhecida → pelo espelho como antes. `MC7_P88=0` desliga. `test_p88_upload_route.c` segura a trava em outra thread e exige que o upload de 512x512 termine (o controle negativo trava: verificado).
- **O que não mudou:** a torcida "de papelão" ao longe é o impostor do próprio jogo (mesmo LOD da 114; nada no espelho muda), resolução 1x (P86), conjunto de luz P80 da 139/140, o perfil 114 do DB e o `DM_VK_INSTANCE` do launcher no FC (141 do Builder). A cena do DB a 768x432 é escolha do jogo.
Não testado em aparelho.

## 118.40.144 — P90: Sparking! ZERO texturas de volta ao caminho CV2 (ASTC + BC7 decodificada com a gêmea sRGB do P89)
Log do DB na 141 (19:11): sem erro de textura, mas GPU no limite (30-48 ms por quadro, ~40 FPS) e o usuário achou as texturas "horríveis". O decodificador da 114 expande toda BC para 32 bits por texel (4-8x os bytes lidos pela GPU). A falha da 134-140 era a lista gêmea da BC7 recusada, corrigida pelo P89 (142). Agora: BC1/3/4/5 → ASTC 4x4, BC7 → R8G8B8A8 com vista sRGB; shaders continuam no perfil 114 do Builder. `MC7_DB_TEX114=1` volta ao decodificador da 114. FC: o log da 142 confirma o P88 (nenhum upload pequeno lento; só os da própria torcida).
Não testado em aparelho.

## 118.40.146 — FC de volta à 142; DB da 144/145 mantido
Usuário na 144: "não resolveu o FC, só piorou". A 144 não mexeu no FC; as mudanças de FC entre 142 e 144 são da 143 do Builder (P90: mapa de exposição P68 e SRC1 transacional) e a 145 acrescentou o P91 (pacote de shaders privado com variante SRC1). 146 reverte a 143 inteira (código e testes) e deixa o P91 só com `MC7_FC_DUAL_LIB=1`. DB: P90 texturas CV2 (144) e P92 (145) mantidos. Torcida 114 intocada.
Não testado em aparelho.

## 118.40.173 — FC: SRC1 em todos os shaders (P95), exposição original, conjunto de luz 1 também no docked
Pedido sobre a 172: iluminação do céu, torcida, jogadores, replays, estádios e grama; menus e FPS ok. Causa provável achada no código do host: sem módulo dual-source ele lê SRC1 como zero (log da 143: 16 linhas, que é o limite do log); o perfil do jogo `010008301AA96000` do Peanuts registra o mesmo como "washed out to white", resolvido listando todos os shaders que escrevem exatamente as cores 0 e 1. Detalhes e chaves em `PORTING/vendor-wrapper/MC7-173-FC-LIGHT.md`.
Não testado em aparelho.

## 118.40.174 — FC: exposição automática (P96), warps de 32 em compute
Vídeo da 173: no corte para a câmera aberta o brilho médio vai de 137 a 237 e volta em 2 s = adaptação de exposição partindo de valor errado. P95 confirmado no log. Candidatos: `a1181f933d1a660e` (histograma, pela forma) e `595d7a47ad27b74b` (redução); o host os roda na Mali com 1 lane por subgrupo. P96 mantém os warps via memória de workgroup, só com fluxo provado uniforme; senão fica como estava. O log mc7_display leva os dois módulos (base64): não publicar nem commitar. Detalhes em `PORTING/vendor-wrapper/MC7-174-FC-EXPOSURE.md`.
Não testado em aparelho.

## 118.40.175 — FC: exposição pela média da tela inteira (P97)
Log da 174: P96 recusou os dois shaders. Com o código deles: `a1181f933d1a660e` faz a média de um bloco da tela, `595d7a47ad27b74b` a média dos blocos. Com 1 lane por subgrupo a "média" da tela era UM bloco dos 32 primeiros. P97 troca os dois por módulos próprios com as mesmas somas (idênticos bit a bit num interpretador), só para o hash exato. O log leva agora outros 4 shaders de compute que ainda rodam com 1 lane: não publicar nem commitar. Detalhes em `PORTING/vendor-wrapper/MC7-175-FC-EXPOSURE2.md`.
Não testado em aparelho.

## 118.40.176 — FC: histograma contado uma vez (P98), sem votação de 60 Hz, diagnósticos desligados
175 no aparelho: P97 trocou os dois módulos e a exposição ficou estável no vídeo. P98: `0e63b702d529782e` (histograma 256 faixas por bloco) somava cada contagem 32 vezes com 1 lane por subgrupo; módulo próprio, só para o hash exato (mesmo resultado do original no interpretador e contagem simples no lavapipe). Os outros 3 shaders de compute usam o caminho por thread quando o ballot não é cheio: ficam. FPS: experimento `DM_VK_FRAME_RATE=0` no FC (no log da 175 os quadros duravam 2 ou 4+ atualizações do painel de 120 Hz, nunca 3); `DM_VK_FRAME_RATE=1` volta. O maior ganho disponível é o modo Handheld (720p) no Peanuts (FC roda docked/1080p por padrão): escolha do usuário. Detalhes em `PORTING/vendor-wrapper/MC7-176-FC-HIST-PACE.md`.

## 118.40.177 — FC: tempo de GPU visto pelo jogo ×1,25 (P99), exposição 0,25 EV mais baixa
176 no aparelho: P98 aplicado; branco estourado em jogo caiu de 10–28% (175) para 0–1%, mas tomadas contra nuvem clara ainda têm 11–33%. Usuário: ainda um pouco branco, torcida pisca às vezes, FPS igual. A hipótese de ritmo da 176 estava errada (o padrão 2/4+ atualizações voltou sem a votação de 60 Hz; começa quando os clocks caem por calor): `DM_VK_FRAME_RATE` voltou ao padrão do host. P99: a GPU fica em 17–18 ms no docked com imagens de 1824x1024 a 1176x664, sinal de resolução dinâmica do próprio jogo; o driver aumenta só os carimbos de GPU que o jogo lê (fila de 1024 consultas) para ele baixar a resolução antes (`MC7_FC_GPU_SCALE=100` desliga; inferência, não provado). Exposição: gosto do usuário, `MC7_FC_DIM=0` desliga. No log: `P99 FC scene passes by size`, `P99 FC GPU stamps read` e `gpu prof` (1 quadro em 1200). Portátil por ~18 s na 176: GPU ~13 ms e até 54 fps. Piscada da torcida: não localizada no vídeo; espelho igual à 114. Detalhes em `PORTING/vendor-wrapper/MC7-177-FC-FPS-EXPO.md`.
Não testado em aparelho.

## 118.40.178 — FC: fundo do menu em 20:9 (P100), luz por cena, resolução dinâmica também em jogo, busca P47 em 4 threads
177 no aparelho: campo com luma média 91 (176: 105), logo mais escuro como o usuário disse; tomadas contrastadas ainda com 13–20% ≥235. Jogo ~46 fps, cenas ~24. P100: os fundos do menu são desenhados no quadro HDR com profundidade D32S8 (a partida usa D32), por isso P62/P69 não pegavam: foto por `0f0e256ae6e0aeba` (6 vértices), sala verde por `f8429b2ed4a39c65` + pré-passe `65bdd075110fab75` (108). São chaves do pacote, não o hash do driver: a biblioteca privada marca esses três módulos com um OpString `mc7-p100-N`. A foto tem os cantos esticados 1,29x; a sala tem pipeline gêmeo usado só em draws de até 600 vértices. A ligação shader→fundo é inferência de dois quadros perfilados. Exposição: a redução fixa de 0,25 EV saiu; agora 0 no campo e até 0,65 EV conforme o contraste (`mean.comp`). P99: o jogo só baixa a resolução quando lê 31–33 ms de GPU, também em jogo; fator 1,25 → 2,1. P47: ~1,4 s de travada no carregamento era a nossa busca; mesma busca completa, mesma resposta, dividida com 3 threads (não é fatiar entre quadros, como na 135). NÃO resolvido: ~0,5 s quando o jogador aparece = host lendo memória sem cache do jogo antes de chamar o driver.
Chaves: `MC7_FC_MENU_FILL3=0`, `MC7_FC_DIM=0`, `MC7_FC_GPU_SCALE=100`, `MC7_TM_SCAN_THREADS=0`. No log procurar `P100 menu`.
Não testado em aparelho.

## 118.40.179 — FC: resolução que segue o FPS, cena do menu com zoom uniforme, ombro nos brancos (P101)
178 no aparelho: jogo 57–60 fps, mas a cena ficou em 1000x568 (mínimo do jogo) quase a partida toda com GPU em 13–14 ms: é o borrado da imagem e da torcida; fator 2,1 passou do ponto. Fator agora adaptativo (`mc7_p101_scene.h`): jogo mira 55–57,5 fps; replay/cena/close (têm pré-passe de profundidade D32 sem cor) mira 30–34 fps. Os carimbos passam por um relógio contínuo por partes (`p99_map`), senão mudar o fator quebraria as diferenças. Menu: esticar só a sala (P100) deixou os jogadores atrás dos escudos; P100 removido. Agora o triângulo que mostra a cena pronta do menu (HDR+D32S8 → 8 bits) usa viewport de 127%: sala e jogadores crescem juntos; textos vêm depois e não mudam. Brancos: ombro no fim do shader `ab2b6579dacf38a0` (HDR→8 bits), posto pela biblioteca privada: joelho 55%, branco 80%; o corpo desse shader não estava disponível, o log 179 traz o dump. Exposição por contraste até 0,9 EV. Câmera 20:9: estava ligada na 178 (plano de 5 palavras no log do host; trave 2,96:1 no replay); a linha "16:9 kept" é do perfil do launcher.
Chaves: `MC7_FC_GPU_SCALE`, `MC7_FC_MENU_FILL3=0`, `MC7_FC_MENU_ZOOM`, `MC7_FC_HILIGHT`, `MC7_FC_DIM=0`. No log procurar `P101`.
Não testado em aparelho.

## 118.40.180 — FC: resolução guiada pelo tamanho da cena, nitidez na ampliação (P102), brancos mais leves
179 no aparelho: ombro nos brancos e zoom do menu entraram (menu aprovado pelo usuário); jogo 59–60 fps, mas ainda em 1000x568 quase sempre, porque o fator ficou em 191–215 % e o jogo não sobe de volta. Agora há uma largura desejada (`p101_size`): jogo 1472 (1328–1712, desce <53 fps, sobe ≥58), replay/close 1328 (1176–1472, desce <27, sobe ≥37); o fator anda até a cena chegar lá, e no replay pode ir abaixo de 100 % (até 60). O log da 179 trouxe o FS `ab2b6579dacf38a0`: uma só leitura bilinear amplia a cena; P102 troca por cinco com realce limitado ao mínimo/máximo dos vizinhos. Brancos: joelho 45 %, topo 72 %.
Chaves: `MC7_FC_SHARP` (80), `MC7_FC_HILIGHT` (72), `MC7_FC_GPU_SCALE`. No log procurar `P101 resolution` e `P102`.
Não testado em aparelho.

## 118.40.181 — FC: resolução do jogo/launcher sem interferência, curva própria de luz nos replays
**Pedido do usuário (vale sempre): NÃO mexer mais na resolução; ele escolhe 1080p ou 720p no Peanuts Native.** Removido tudo que escalava os carimbos de GPU (177–180). Nitidez P102 desligada por padrão. O FS `ab2b6579dacf38a0` grava luz linear (termina decodificando sRGB): 72 % de luz = 221/255 na tela, por isso a 180 não mudou nada para o usuário. Replay/cena/close (pré-passe D32 do mesmo tamanho da cena) agora com curva em valores de tela: joelho 40 %, topo 72 % (184/255). O tipo da cena chega ao shader pela profundidade do viewport do triângulo final (0,6 jogo; 0,7 replay) via `gl_FragCoord.z`. Jogo e menu com a curva da 180.
Chaves: `MC7_FC_REPLAY` (72), `MC7_FC_HILIGHT` (72, em luz), `MC7_FC_SHARP` (0). No log: `P101 frames shown so far`.
Não testado em aparelho.

## 118.40.182 — FC: luz no último passo do host (P103), busca da torcida sem leitura palavra a palavra
181 no aparelho com `MC7_FC_REPLAY=40`: o log prova o shader `ab2b6579dacf38a0` trocado e 1851 quadros com a curva de replay, mas as fotos têm 255 (o limite seria 102), e no jogo passa de 221. Ou seja, a saída desse shader nunca foi o que a tela mostra: as curvas de 179–181, a nitidez P102 e talvez o zoom do menu não chegaram à tela. Agora a curva fica no shader de apresentação do host (SGSR 1, FSR, CRT, cópia girada; reconhecidos pelas palavras exatas de `vka_present_*.h`), em valores de tela; a escolha jogo/replay vai pela profundidade do viewport do triângulo do host (0,6–0,7; qualquer outra = imagem intacta). Menu, vídeo e >500 ms sem cena: intactos. HUD entra na curva. P102 e o remendo do shader de tom na biblioteca saíram. O log traz (uma vez) as palavras dos FS `6c1b070417bfd32e` e `4818965724d6d261`, os últimos passes do jogo, para entender o caminho.
Torcida: ~64 dos 85 ms de cada busca P47 eram leituras de 8 bytes do buffer de staging (sem cache, ~280 ns cada). Agora uma cópia única para memória com cache, e a busca olha a cópia; as palavras da memória do jogo são lidas uma vez numa tabela. Mesmas respostas (561 buscas aleatórias idênticas às da 181, e o teste `test_tm_scan178`). Não é a divisão por quadros da 135. Em 1080p a torcida continua limitada pela GPU (23–42 ms por quadro nas cenas); 720p é escolha do usuário.
Chaves: `MC7_FC_REPLAY` (72), `MC7_FC_HILIGHT` (72, em luz). No log: `P103 host's last step`, `P103 pictures put on the screen so far`.
Não testado em aparelho.

## 118.40.183 — FC: exposição medida no gramado, uma curva só de branco, imagens guardadas pelo host
182 no aparelho: a curva do P103 chega à tela (brancos do close em 186, jogo 211–224) e as buscas lentas da torcida caíram de 12 para 1. O usuário quer o gramado e as cenas com a mesma cor e brilho. Luma mediana da grama nas fotos: jogo 104–107, escanteio 107, close no gol 151, atrás do gol 85. A exposição do jogo segue a média (log) da imagem inteira; no jogo ela é a própria grama (0,92–1,03), no close a grama é só 28 %. O módulo da média (P97) agora entrega a média dos blocos de grama (verde > vermelho > azul), por inteiro a partir de 15 % da imagem; sem grama vale o escurecimento da 179. Não alcança limites de exposição, tempo de adaptação depois do corte nem ajuste de cor por câmera do jogo.
Branco: uma curva só, topo 82 % (209/255), para jogo, replay, cena e close.
Travadas (log do host da 180): imagens novas somam 11,7 s, 4,6 s em partida; uma imagem 1080p levou 667 ms porque o host lê toda a memória dela (sem cache, 8 bytes por vez, `mem_any` em `vka_tex.c`) para saber se está vazia. O laço é interno do host (símbolos ocultos, fora da GOT): só dá para corrigir lá. P104 liga `DM_VK_TEX_LINGER_FRESH=1` (padrão do host para perfis de época 2): a próxima textura no mesmo lugar e formato herda a imagem. `DM_VK_IMG_DEAD` continua 0: na B17 ligado não reduziu page faults e refaz imagens. O cache de pipelines do host já funciona (1 criado em quadro).
Chaves: `MC7_FC_DIM=0`, `MC7_FC_HILIGHT` (64, em luz), `MC7_FC_REPLAY` (0 = igual ao jogo), `MC7_FC_KEEP=0`. No log: `P97 FC exposure`, `P103 host's last step`, `P104 FC images kept`.
Não testado em aparelho.

## 118.40.184 — FC: escurecimento sem grama corrigido (unidades), travadas no log
183 no aparelho: grama em 75, 81, 88 e 94 em quatro cenas (medição no gramado funciona); 207 num replay 2 s depois de um corte escuro e 152 num close com só uma faixa de grama. Defeito desde a 178: nos blocos o rgb já vem exposto e o w (log) está em unidades absolutas da cena (host log 174/175: 0,26 contra 6,0), e o escurecimento por contraste comparava os dois direto: sempre 0. Agora a exposição sai do menor `log(Y)-w` dos blocos. Até 1,2 stop, só ao ar livre (w médio de 5 a 6; menus ficam). Mínimo de exposição do jogo observado: 0,00041. Grama conta a partir de 1 % dos blocos, inteira em 8 %; diante de arquibancada escura segue 85 %.
Cache da 183 (P104): cerca de 20 % menos imagens criadas em partida, FPS igual (40–45 contra 44). Fica ligado.
P105: quadros de 150 ms ou mais no log do driver, com páginas relidas e imagens criadas. `MC7_FC_LONG=0` desliga.
Sparking! ZERO: usuário relata texturas faltando; nada mudou para o jogo entre 172 e 184 (tudo atrás do título do FC). Falta o log do DB; testar `MC7_DB_TEX114=1`.
Não testado em aparelho.

## 118.40.185 — FC: toda câmera na luz do jogo (P106), brancos mais fracos
184 no aparelho: grama 103–109 na partida, 149 na câmera de transmissão, 161–167 no escanteio, ~154 no close; no vídeo fica em 149 e depois funde para 114, então é a câmera que assenta mais clara, não a adaptação. O P97 não alcança isso.
P106 (`mc7_p103_present.h`, `test_p106/level.vert`, `mc7_p106_spv.h`): o vertex shader do último desenho do host (`fsr.vert` / `rot.vert`, reconhecidos pelas palavras) é trocado pelo nosso, que mede a imagem pronta em 576 pontos (grama; sem grama, a imagem toda) e passa o nível ao pixel shader do P103. Mesmo quadro, sem memória, nunca clareia, piso 0,6. O layout de descritores do host (1 imagem, só FRAGMENT) é aberto ao VERTEX em `p106_layout`; sem isso ou sem o vertex reconhecido, o pixel shader fica sem o nível. Menus intactos.
Curva: joelho 30 % / topo 52 % em luz (58 % / 75 % da tela). Chaves: `MC7_FC_LEVEL` (60..160, 0 desliga), `MC7_FC_HILIGHT` (64 = 184).
Sparking! ZERO: primeiro log do DB (184, 25 s): nenhum erro de textura no driver. Nada alterado. A build em que o jogo roda bem para o usuário é a `MC7-FC-Texturas-ID9` (20/12, texto 118.40.148, fonte 4e5f443 + perfil do host MaliPeanutGPT CP3 9e2840f), não a 172. Comparação binária com a 172, função por função: conversores idênticos e, no host b208, os mesmos ajustes para o título; só no host CP3 ela liga também `DM_VK_MALI_BC_DECODE=1`, `BC_ALIAS=1`, `TBUF_ATOMIC_SSBO=1`, e as builds desde a 167 não reconhecem esse host. Causa não encontrada no b208: falta o log do jogo rodando nela (mostra o host e os ajustes) e uma foto.
Travadas em carregamento, início e cortes: não tratadas (o driver gasta ~74 ms em quadros de até 2,4 s).
Não testado em aparelho.

## 118.40.186 — FC: clarão de um quadro na partida corrigido
185 no aparelho (o usuário usa `MC7_FC_LEVEL=60`): luz igual em todas as câmeras. Sobrou um quadro claro em cada vídeo (5 na partida pelo log). Defeito desde a 182: `p103_depth` subtraía sem sinal dois relógios de threads diferentes; quando a cena era anotada depois da leitura do relógio, a diferença ficava enorme e o quadro saía sem curva nem nível, como se fosse menu. Também acontecia no quadro após uma travada de mais de meio segundo. Agora só volta ao "como estava" depois de meio segundo e mais de 12 imagens sem cena.
Embaçado na entrada em campo: o próprio jogo baixa a cena para 1000x568 (até 664x376) quando a GPU não acompanha (P99). Não alterado (decisão do usuário sobre resolução).
Não testado em aparelho.

## 118.40.187 — Sparking! ZERO: texturas que faltavam
O usuário mandou a build em que o DB rodou bem: `MC7-163-FC158-ID9`, código em `c7ebce4` (ramo `mali/mc7-151-cp31-id9`), com os logs. A linha 167 a 186 partiu da 148 e não tinha o commit `4eb83cd` (154): a vista sRGB das texturas BC7 (guardadas em RGBA8) era recusada em `bc_create_view`, sem linha no log. Portado como estava, com os testes (P107). Só no DB, igual à 163: lotes 256/4096, `MC7_TRUNC_OPT=0`, formato de tela do Peanuts em vez de 20:9 forçado, sem `DM_VK_MALI_*`. FC igual à 186.
Referência do DB para comparar: a 163. Conferir no log `P107 BC7 twin ... result=0`.
Não testado em aparelho.

## 118.40.188 — FC: luz firme (gramado), nível 70, chave das cenas
186 no aparelho (nível 75): o clarão sumiu; ficou uma piscada leve do gramado. O nível do P106 era medido do zero a cada quadro e tremia 1,1 a 1,6 % (p95) nos vídeos. Não é corrida de leitura: a barreira do host antes da apresentação é ALL_COMMANDS. Agora 48x27 pontos e o nível fica guardado: o pixel shader grava (nível, imagem medida, idade, nível medido) em 16 bytes de um buffer do driver, por endereço, e o vertex shader parte dali (a etapa de vértices não pode gravar na G720). Corte = a medida salta mais de 0,045 da escala da tela: nível novo na hora. Dentro da cena: zona morta de 0,04 e no máximo ~0,007 por quadro. Simulado nos vídeos: 0,03 a 0,06 %. Cada par de módulos do host tem o seu lugar (64). Sem os dois recursos do aparelho, mede a cada quadro como antes ("measured afresh" no log).
`MC7_FC_LEVEL` 70 de fábrica (pedido do usuário). `MC7_FC_SCENE` (80, 40 a 130): replays, cenas e closes, em % do nível; o desenho avisa pelo firstInstance. Piso do nível 0,45.
Log: `P106 ... level held from picture to picture` e, a cada 1500 imagens, `P106 level held at`, com quantas imagens mudaram a luz dentro de uma cena (deve ser pouco).
Leva a correção do Sparking! ZERO da 187, ainda sem retorno do usuário.
Não testado em aparelho.

## 118.40.189 — FC: piscada clara em cenas e replays (defeito da 188)
188 no aparelho (`MC7_FC_LEVEL=70`, `MC7_FC_SCENE=70`): em cenas, replays e no gol a luz subia e descia do nada. A 188 andava no máximo ~0,007 por quadro dentro da cena e via o corte só pela média medida, que nos vídeos acha de um sexto a três quartos dos cortes. Depois de um corte perdido ou de uma mudança de exposição do próprio jogo, a imagem ficava até 30 % clara demais por mais de um segundo.
`level.vert`: diferença até 0,015 só anda 3 % por quadro; o excesso é seguido por inteiro a partir de 1/15. Corte = diferença média de seis partes da imagem > 0,025 (0,015 quando falta trocar o tipo). O tipo (jogo ou cena) troca no corte ou até 5 quadros depois; no meio da cena, em 45 quadros. Estado: nível, 2 x idade + tipo, seis médias em dois números. Simulado nos vídeos: 385 imagens mais de 10 % claras demais na 188, nenhuma na 189.
De fábrica `MC7_FC_LEVEL` 73 e `MC7_FC_SCENE` 74 (usuário). Log novo: `P106 light inside a shot` (mudanças de mais de 3 % num quadro sem corte, com a idade e o tipo) e o total de trocas de tipo; se ainda houver piscada, é por aí.
Não testado em aparelho.

## 118.40.190 — FC: medição de luz fora do estágio de vértices (custava ~3 ms por quadro)
Pedido: só lag, quedas de FPS e gargalos. Tempo de quadro menos GPU do jogo, linhas de partida limitadas pela GPU (17 a 19 ms), mediana por build nos logs do host: 173 2,9; 174 2,8; 176 2,9; 177 2,8; 178 3,4; 179 2,3; 185 4,2; 188 5,6 ms. O excesso entrou com o P106: 1296 `textureLod` em sequência numa invocação de vértice, sem mais nada para a GPU rodar.
Agora `level.vert -DLIGHT` (compute, 108 invocações x 12 pontos, mesmas somas e mesmo filtro) grava o nível nos 16 bytes por endereço; `-DSEEN` é o triângulo que só o repassa; o pixel shader não grava. O driver segura o `vkCmdBeginRendering` do último passe do host até o primeiro `vkCmdBindDescriptorSets` (o conjunto diz qual imagem), despacha e só então abre o passe. O layout do conjunto do host ganha VERTEX|COMPUTE e o do driver é idêntico. Um só estado e um só pipeline para todos os caminhos do host (SGSR, FSR, CRT, cópia girada). Sem `bufferDeviceAddress`, sem pipeline ou com `MC7_FC_LIGHT_CS=0`: como na 189.
Testes: `test_p103_lvp` roda as duas formas lado a lado; `test_p106_order.c` confere a ordem dos comandos com as próprias linhas do driver. P59 (um quadro em 1200) desligado de fábrica no FC.
Gargalos que ficam: GPU (17 a 18,5 ms em partida a 1080p, 25 a 44 em cenas); `mem_any` do host em imagens novas (188: 37 quadros com 80 ms ou mais de CPU no replay, 9 s no total, vários em cortes); memória livre de 420 a 770 MiB. O `mem_any` lê ~280 ns por 8 bytes sem cache: leituras de 64 bytes ou a pergunta `gpu_image_over` antes dele resolveriam no host.
Não testado em aparelho.

## 118.40.191 — travadas do Sparking! ZERO e do FC: a busca do host por dados em imagens novas
Pedido: travadas do DB e ms mais baixo nos dois jogos. Log da 190: no DB, 16,3 s dos ~36 s de quadros longos são "new images with their first content" = `mem_any_mapped` do host (`vka_tex.c:828`), 8 bytes por leitura sem cache, repetida até três vezes por decisão (`storage_mode`); FC 2,6 s.
P108 (`mc7_p108_host_scan.h`): a função é achada em `libnxhost*` pelas 96 palavras exatas (só o alvo dos BL fica livre; host b208b0cc8ca4 compilado com NDK 28.2.13676358, +0x54f348 no build de referência). Em +0x44 entra `ldr x16; br x16; .quad`; o desvio chama a busca nova com x19 e [x20,#0x30] e volta em +0xb8 com w0. `mprotect` sempre com PROT_EXEC (sem `execmod` no Android). Blocos de 1 KiB sem desvio interno, `ldp q`; a partir de 64 KiB usa os ajudantes de `mc7_tm_scan178.h` (campo `zero`). Resposta "vazia" vale uma vez, por 0,2 ms, na mesma thread.
Não coincidiu no aparelho? A linha `P108 host scan:` traz o build ID e o motivo; nada é escrito.
P109 (`mc7_p109_stall.h`): 90 ms sem `vkQueueSubmit` = uma linha com threads, estado, `wchan`, ms de CPU e páginas lidas. Para as travadas de 150 a 670 ms sem causa conhecida (GPU e CPU paradas).
DB: `DM_VK_GPUPROF=2400` de fábrica nesta build, para saber que passes ocupam os 21 a 25 ms da GPU. Ler e desligar.
Testes: `test_p108_host_scan.c` (também em ARM com qemu: a função do host, antes e depois da troca), `test_p109_stall.c`.
Pista não tratada: `tbuf_view` do host copia 140 a 270 buffers pequenos (~0,31 MB) por quadro da mesma memória sem cache, até ~5 ms da thread de replay no DB; a linha `P108 guest memory` dá o custo por tamanho de leitura.
Não testado em aparelho.

## 118.40.192 — FC e Sparking! ZERO: envios e cópias de textura em grupo
Pedido: resto das travadas e ms mais baixo, sem mexer na resolução ("Nada de 720"). O usuário achou a 191 melhor nos dois jogos.
Log da 191: P108 funcionou (DB 16,3 s → 0,565 s; FC 0,367 s). O DB fechou sozinho aos ~79 s: `fence 15410 not reached in 6.0 s`, um submit com 1961 cópias; o custo segue a quantidade (~3 ms por envio), não os bytes (~3,7 MB). Cada envio BC = 3 barreiras do driver + 1 ALL→ALL do host.
P110 (`mc7_p110_upload_group.h`): guarda envios e `vkCmdCopyImage` por command buffer e grava tudo no próximo outro comando: barreira, cópias ao scratch, barreira, conversões, barreira, cópias às imagens, barreira. Absorve barreiras de memória sem HOST e as de imagem UNDEFINED→GENERAL de imagens fora do grupo. `p110_conflict`: escrita/escrita, escrita/leitura e leitura/escrita dos mesmos texels gravam o grupo antes. Um `vkCmd*` de nome desconhecido desliga o P110 (log). Sem scratch: um a um por `bc_copy`. Imagens de 16384 de largura ficam fora (torcida).
Perfis do FC (191), por local do host: `vka_exec.c:1591` = cópias textura→textura, 125 em 4,4 ms no quadro 3601; `:1506` = blits. Passe principal da cena 7 a 11 ms.
`DM_VK_HANG_S=20` e, no DB, `DM_VK_GPUPROF=600`: padrões que o ambiente do usuário substitui.
Teste: `test_p110_upload_group.c` (lavapipe, conversores substitutos em `test_p110_convert.comp`; sem os dois últimos argumentos usa os de verdade, lento): mesmos bytes com e sem grupo. Fora do CI: validação de sincronização sem mensagens, e oito versões estragadas de propósito, todas pegas.
Pistas não tratadas: preparo de texturas 7,6 ms por quadro na thread de replay e 12 MB de envios em alguns quadros de cena; `tbuf_view` (ver 191).
Não testado em aparelho.

## 118.40.193 — FC e Sparking! ZERO: passes sobrepostos, P110 ativo de verdade, núcleos
Log da 192: `P110 off: vkCmdSetEvent2 is a command it does not follow`. O loader do Android pede ao driver todos os comandos do núcleo do Vulkan, não só os que o host usa. `mc7_any_cmd.h`: código gerado que chama uma função com o command buffer e segue para o comando com registradores e pilha intactos (512 lugares, aarch64 e x86-64). P110 e P111 passam por ele todo comando que não conhecem.
P111 (`mc7_p111_overlap.h`): a barreira de fim de passe do host (uma global, anexos → ALL_COMMANDS) passa a ir só para FRAGMENT|EARLY|LATE|COLOR_OUTPUT|COMPUTE|TRANSFER. As imagens escritas ficam "devidas" por command buffer; uma ligação delas em estágio anterior ao raster (conjunto ou push), um módulo com escrita ou acesso por pool nesses estágios, ou o fim do command buffer pedem a barreira inteira. Dentro de um passe já aberto ele é fechado e reaberto com LOAD, e o passe fica marcado para as próximas vezes.
P112 (`mc7_p112_picture.h`): saída antecipada nas chaves 6c1b070417bfd32e e 4818965724d6d261, só com os módulos exatos (hash e palavras), contraste e filtro a 0 e sem teste de alfa.
P113 (`mc7_p113_cores.h`): núcleos com 80 % da capacidade máxima ou mais para as duas threads (P24 dava 6-7 a uma e 4-5 à outra; `run_delay` no DB: 4 a 5 e 5 a 6 ms por quadro). Os núcleos 0 a 3 ficam a ~444 MHz de média.
DB, leitura do log da 192: intervalo ≈ latência (44 ms do início da gravação ao fim na GPU, 27 de GPU). Por desenho 20 µs, 10 deles em `stage_writes`: ~230 cópias de buffers pequenos por quadro em `tbuf_view` e ~600 consultas. `DM_VK_TBUF_COPY=0` evitaria as cópias, mas o próprio host avisa de partículas lidas pela metade: não usar. `DM_VK_CHUNK` 256 → 128.
FC: limitado pela GPU (84 % mais a apresentação); `vkQueuePresentKHR` de 8 a 12 ms é consequência da fila da GPU, não a causa.
Não vale: "FC perdeu compressão por DM_VK_UBWC=0" (verificado, falso).
Testes: `test_any_cmd.c`, `test_p111_overlap.c` (mesmos bytes; fora do CI: 160 sementes com validação de sincronização sem mensagens e doze versões estragadas de propósito, onze pegas e uma equivalente à correta), `test_p112_run.c`, `test_p113_cores.c`, `T_NAMES` no teste do P110.
Não testado em aparelho.

## 118.40.194 — FC e Sparking! ZERO: luz comparada com o jogo de verdade, cópia para a tela em fila própria, testes automáticos
Pedido: comparar a luz do FC (cenas, replays, estádios, torcida) com vídeos e fotos do jogo real, "tou achando muito claro nas cenas e replays"; e mais FPS nos dois jogos. Resolução nunca.
Luz: 129 quadros públicos (três por vídeo, i.ytimg.com `maxres1..3`; o YouTube pede login para o resto), 14 capturados direto de um Switch com a mesma versão. Valores de tela 0 a 255, nosso (vídeo da 192, mesma luz da 193) x real: média de cenas 67 a 82 x 64 a 87; brancos 160 a 175 x 193 a 250; então nível e brancos não são o defeito. Mesma camisa do Barcelona no sol: azul 37 a 42 x 22 a 26; 5 % mais escuros 20 a 24 x 3 a 11; grená 28 a 33 x 23 a 27; amarelo 140 a 156 x 102 a 135. Um véu nos escuros. A camisa vem de um vídeo só (dois quadros): base boa, não prova para todo estádio.
P103 (`p103_curve_shadow`): atrás do nível, l vezes (l²+0,0064)/(l²+0,0144) na proporção do tipo de cena que o nível carrega (`mod(level.y, 2)`), antes do joelho; partida e menus bit a bit iguais. `MC7_FC_SHADOW` 0 a 100. `MC7_FC_SCENE` 74 → 70. Previsto na camisa: azul 29 a 33, grená 21 a 24, amarelo 134 a 151, escuros 12 a 15.
FC, log da 193: intervalo ~22,5 ms, GPU ~18,8, vazio de 3,3 a 3,9 ms por quadro; nas janelas presas na GPU, 1,5 a 2. A thread de apresentação manda a cópia (SGSR) atrás do quadro seguinte já na fila, e o `queueBuffer` do Android espera a cópia anterior com a trava da fila na mão (6 a 8 ms).
P117 (`mc7_p117_present_queue.h`): duas filas da família do host quando existem; a cópia (lote único que espera o semáforo do `vkAcquireImageANDROID`) vai para a segunda com um semáforo de linha do tempo a mais, que o próximo envio da fila do host espera; `vkQueueSignalReleaseImageANDROID` acompanha. Teste em partida: 8 turnos de 10 s; a fila própria fica se não for 2 % mais lenta. Uma fila só: `DM_VK_PRESENT_PREWAIT` pelo `DM_CTL`, 0 fica se for 2 % mais rápido. Marcador `mc7-own-queue-194` no cache: depois de duas partidas do app sem chegar a 600 cópias, uma sem a fila.
P116 (`mc7_p116_try.h`): motor dos testes; Sparking! ZERO `DM_VK_ENC_SPIN` 1000 x 200. P114: ~110 threads em 4-7 no aparelho, provável cpuset; tenta abrir para as leves e diz o que o kernel deixou. P115: amostras da thread de gravação por tempo de CPU, para achar os ~8 ms de "outros". P57 mede `vkCreateBufferView`. Um quadro com a GPU medida desenho a desenho (FC duas vezes, Sparking! ZERO uma): um tranco curto; `MC7_TRY=0` desliga.
Erros da 193: a lista de shaders do Sparking! ZERO não saiu (`p91_valid` exigia o título do FC; `p96_visit_game`); `bridge_log` cortava em 768 letras. P112 não deu ganho mensurável. P113 mudou pouco.
Ler no próximo log: `P117` (filas, atraso, resultado), `P114` (máscara permitida), `P115` (funções), `P116` (resultado) e os shaders do Sparking! ZERO.
Testes: `test_p114_free_cores.c`, `test_p115_sampler.c`, `test_p116_try.c`, `test_p117_present_queue.c` (chamadas gravadas e 300 quadros no lavapipe; fora do CI, camada de validação sem erros), `test_p103_lvp` com os tons escuros (com os shaders do host, fora do CI), caso do segundo título em `test_p95_dual_all.c`.
Não testado em aparelho.

## 118.40.195 — FC: a luz do próprio jogo; núcleos de verdade
194 no aparelho: "partes muito escuro e piscando e as sombras também, e desde quando entra no jogo já começa a iluminação errada". O usuário indicou como alvo um vídeo público (W0yuldTh2DI): Peanuts Native 0.1.11, Barcelona x Real, mesmo estádio, outro aparelho, sem ajuste de luz. **Alvo da luz daqui em diante: esse vídeo, ou seja, a imagem original do jogo.**
Medido (0 a 255; três quadros do modelo x oito da 176 x seis da 192/193): média 90 x 94 x 65; p95 219 x 229 x 151; >= 235: 2,3 x 4,0 x 0 %. Grama em jogo 108 x 118 (176). Azul da camisa 49 no modelo e 30 a 42 na 176: varia com a cena, e o "véu" da 194 (dois quadros de outro vídeo) não existia. **Erro da 194; não repetir ajustes por amostra pequena.**
`p195_light()`: sem `MC7_FC_LIGHT=1`, P97 fica na média da tela (175), P98 fica, e P103/P106 deixam os shaders do host como são (`p103_plain`); sem o compute do P106 por quadro. O código das curvas continua para quem ligar.
P114: `had` era a máscara da thread principal (ff no aparelho); agora a da thread que pergunta (f0, como as ~100 do jogo; pediu tudo e recebeu ff). O cpuset `/top-app` não prende.
P115 e P116 só no Sparking! ZERO.
P117 na 194: a família tem 2 filas; cópia pronta 8 a 10 ms depois de entregue na fila própria, 22 a 46 na do jogo. O teste não terminou (170 s de log); FPS por janela não decide, a cena muda junto.
Não testado em aparelho.

## 118.40.196 — caminhos do host na thread de replay; tons escuros do FC
Pedido: "tem umas partes escuras, como no gramado, como na cena"; mais FPS e menos ms nos dois jogos. Resolução nunca.
Log da 195 (amostras do P115). Sparking! ZERO em luta, 25 a 28 ms por quadro na `vk-replay`: 24,6 % em `vka_tex_gw_tbuf_pending(0, tudo)`, duas vezes por desenho, e ~33 % esperando registros de comando em memória sem cache (`exec` e `vka_state_op`). FC: 28 % em `dm_guest_read_mapped`.
**Achado:** `process_vm_readv` do próprio processo sobre memória da Mali dá EFAULT (o kernel não consegue fixar as páginas); o host lê isso como "não mapeado" e segue com **zeros**: tabelas da torcida do FC (16384x34, 16384x14) subiam zeradas. Atinge também a sombra dos uniform buffers, handles de textura adiados e `mem_any_mapped`.
P118 (`mc7_p118_host_paths.h`), funções achadas pelo código de máquina inteiro (hash com os endereços mascarados), como no P108:
- leituras: o slot de importação de `process_vm_readv` do host passa por `mc7_hr_readv`; `process_vm_writev` com os papéis trocados (e um buffer de 8 KiB quando o destino também é da GPU); de 256 KiB para cima, só dentro de alocações colocadas, cópia direta com as threads auxiliares. O host não importa mmap/mprotect/munmap (tem os seus, sobre `syscall`): o slot de `syscall` é que espera a cópia.
- pergunta dos texel buffers: o "sim" vale até `g_gw_done` andar; o "não" é sempre perguntado de novo.
- `exec`: cabeçalho e conteúdo de ligações de estado, desenhos e dispatches lidos de janelas de 1 KiB copiadas para memória com cache; esquecidas em JUMP, CALL, END e esperas. Só no Sparking! ZERO.
- `ft_hash` e os dois laços de `img_edges_take`: mesmos valores, 64 bytes por vez.
P119 (`mc7_p119_shade.h`): cor de maior componente m vezes 1 + 0,6 (1-m)³ no último desenho do host. Depende só do pixel; nada pisca. Não na EASU (a RCAS vem depois). `MC7_FC_SHADE`.
P117 medido no aparelho: 25,16 ms na fila própria contra 22,33 como o host faz. Desligado; `MC7_PRESENT_QUEUE=1` liga.
Sobra no Sparking! ZERO: a GPU, 21 a 25 ms por quadro. O shader 721151ec1561911e (3,3 ms) é o TAA do UE4 em 1280x720.
Testes: `test_p118_host_paths.c` (x86, thread sanitizer, qemu); **`test_p118_host_lib.c <libnxhost.so>`** (fora do CI: carrega a biblioteca do host sob qemu-aarch64 e compara toda a memória dela com o código original e com o trocado; pegou x1/x2 vivos depois dos laços de `img_edges_take`); `test_p103_lvp` com o P119.
Ler no próximo log: linhas `P118` (lugares, contagens) e `P119`; `vk-replay` por quadro nos dois jogos.
Não testado em aparelho.

## 118.40.197 — caminho dos comandos do Sparking! ZERO ligado de verdade; luz igual em todas as câmeras do FC
196 no aparelho. Sparking! ZERO em luta: 50 a 54 fps com o aparelho frio, 42 a 47 depois de ~5 min (CPU presa em 1,5 GHz); era 32 a 39. `vk-replay` 98 % ocupada, 43 % em `vka_state_op` + `exec`: **o P118 do `exec` não ligou** ("not in the library as known"). A função aponta 108 vezes para textos e tabelas, que no APK publicado ficam em outro lugar da página; as outras três funções não apontam para nenhum.
P118: `exec` reconhecido por `mc7_hx_shape` (números de add/sub, load/store e mov abertos; instruções, registradores e desvios fechados), as quatro palavras trocadas uma a uma e a tabela de saltos (57 distâncias). Se ainda não bater, `mc7_hx_tell` diz os blocos de 64 palavras diferentes e mostra as palavras de até seis.
FC, usuário: "teve uma parte que ficou muito luminosa, na parte que eles fizeram o gol"; quer gramado e cenas iguais. A luz do jogo pura tem grama a 118 na partida e 138 ou mais em outras câmeras. `p197_level()`: a medição do P106 (compute) volta, só para baixar o que passa da partida: 120 %, mesmo alvo para todos os tipos de cena, sem joelho nos brancos; depois o P119. Simulado nos 43 quadros do vídeo da 195: grama de 92 a 120 (196: 92 a 144). `MC7_FC_EVEN`, 0 desliga. `MC7_FC_LIGHT=1` continua igual à 193.
Leituras diretas no FC: 5,9 MB em 2 ms, ~1,3 ms por quadro.
Próximo no Sparking! ZERO, se o `exec` ligar: GPU, 18 a 19 ms (TAA 721151ec1561911e 3,3 ms).
Testes: `test_p118_host_paths.c <libnxhost.so>` com 104 endereços trocados, um registrador e a tabela; `test_p103_lvp` com `even()` (grama 106, 146 e 165 vira 117, 121 e 121).
Não testado em aparelho.

## 118.40.198 — FC com a luz da versão de Switch 2; passes do Sparking! ZERO juntados; espera da tela fora da trava
Pedido (com dois vídeos do FC 27 no Switch 2 e o link do malisx2): "o personagem está muito branco, a iluminação, torcida, tudo". **Alvo da luz agora: a versão de Switch 2** (substitui o vídeo do 195).
A cópia do usuário é a de Switch 1 (log do host: NVN1), clara por natureza; capturas públicas dela têm a grama em 85/110/54 a 116/146/82. Switch 2: 47/61/13 a 67/105/43, mediana da imagem 30 a 80 (nossa 80 a 120), camisa branca 219 a 226 (nossa 255).
P122 (`p122_tone` em `mc7_p119_shade.h`): maior componente m vezes a + (1-a)(1-m)^5 + (t-a)m^3, a 0,74, t 0,92, e até 10 % menos vermelho no verde da grama; só na profundidade da partida e das cenas (P101); depois do nível da 197; no lugar do P119 ali. Só pelo pixel: não pisca. `MC7_FC_LOOK` 0 a 100. Se o usuário achar escuro: 60 a 80.
P120 (`mc7_p111_overlap.h`, só Sparking! ZERO): o host corta o mesmo passe em ~15 pedaços por quadro; o fim do passe fica guardado e o passe continua se o próximo é igual com LOAD. `p120_cut` antes de um desenho que lê o que os pedaços anteriores escreveram. `MC7_MERGE`.
P123 (`mc7_p117_present_queue.h`): espera a cópia anterior em `vkAcquireImageANDROID`, sem a trava da fila; teste em partida, fica se for 2 % mais rápido, sai após o primeiro turno se for 8 % pior. `MC7_PRESENT_EARLY`.
P121 (`mc7_p121_gpu_clock.h`): relógio da GPU por command buffer. Ler no próximo log: `P120`, `P121`, `P122`, `P123`/`P117` (resultado do teste).
178/179 davam 58 a 60 fps porque desenhavam a cena em 1000x568 (a imagem borrada que o usuário recusou).
Travadão na apresentação dos personagens (DB): 22 pipelines, 2,26 s na primeira vez de cada personagem; ficam salvos.
malisx2 0.8.0: nada sobre a luz do FC; driver próprio, sem partes para portar além do P93.
Testes: `test_p103_lvp` (`even()` com 0, 50 e 100), `test_p111_overlap.c` em pedaços com modelo de sincronização (4 de 4 proteções retiradas são pegas; validação de sincronização sem mensagens), `test_p110_upload_group.c`, `test_p117_present_queue.c` (`early()`).
Não testado em aparelho.

## 118.40.199 — FC: replay escuro sobe até a partida; tons escuros abertos; P123 fora do FC
198 no aparelho, uma partida à noite e uma de dia. Usuário: à noite, um replay mais claro está "desse nível", que é o que quer (só à noite); de dia "ainda tem umas partes clara e meio escura… como se não desse pra olhar direito". Mantém o alvo Switch 2.
Medido nos 546 quadros: noite, grama 52/86/46 na partida e 39/65/34 na câmera aberta do replay; dia, 65/87/31 e 47/62/20 atrás do gol. De dia, 10 % da tela abaixo de 20 (15 a 38 % nas cenas de abertura). Branco em 235 (Switch 2: 219 a 226).
P124 (`rise()` em `test_p106/level.vert`, `MC7_FC_RAISE`, 108): o nível do P106 agora vai de 0,45 a 1,3; acima de 1 a curva é s²l/(1+(s²-1)l), branco continua branco. Só pela grama (peso `share`), desliga quando ela some no escuro. `P106_LIFT(x)` vai na metade alta de `percent`; constante de especialização 4.
P122: b 1,8 (preto), a 0,75, t 0,88. `MC7_FC_EVEN` 115. Simulado: grama (verde) 92 a 94 em todas as câmeras da noite, 88 a 96 de dia.
Chuva e neve: sem quadros nas gravações nem em capturas públicas do Switch 2. Pedir gravação se o usuário reclamar.
P123 no aparelho, duas vezes pior (25,5 x 22,7 ms; 39,9 x 30,7): desligado no FC (`p117.asked`), sem teste. No Sparking! ZERO o teste continua.
A gravação foi com bateria a 9 a 10 % e 44 a 46 °C, 4 W: os 23 ms de GPU na partida não servem de comparação com as anteriores.
Na partida de dia a cartela "Titulares" ficou presa na tela até o fim do vídeo; causa desconhecida, ver se repete.
Carregamento: conversão de texturas com 0,87 s de GPU num só command buffer (1305 uploads, 23 MB, linha `P121`): candidato para a próxima.
Testes: `test_p103_lvp` (`even()` com a grama erguida, `raised()`: firme com a medida tremendo, nunca mais clara enquanto a tela escurece), `test_p117_present_queue.c`.
Não testado em aparelho.

## 118.40.200 — FC: luz sem saltos, branco e céu iguais em toda câmera, listras da sombra, constantes sem checagem
199 no aparelho (partida no fim da tarde). Usuário: "texturas sombras bugadas", quedas nas cenas, carregamento "horrível", "uma piscada" depois de um tempo; perguntou do céu e de todos os horários.
Piscada: `level.vert` seguia a medida de uma vez (QUICK); em fusões, vinhetas e logo após cortes ela sobe e desce 10 %. Agora só um corte seco (`SNAP` 0,06, com o quadro anterior parecido) define o nível; no resto, no máximo `STEP` 0,012 por quadro. Simulado nos 5873 quadros do vídeo: 49 saltos > 0,02 fora de corte viram 0.
Branco: `hold()` usa a mesma forma de `rise()`, s²l/(1+(s²-1)l), também abaixo de 1; `p106_tone` e o remendo do pixel iguais. Antes o branco caía a 165–175 em câmeras claras e o céu junto.
Horários (noite, nublado, fim de tarde): grama 58/97/51, 72/98/33, 66/96/42; Switch 2 62/103/42. Sem chuva nem neve em gravações ou capturas.
P125 (`mc7_p125_shadow_bias.h`, `MC7_FC_SHADOW_BIAS`, 200): listras diagonais nas camisas nos replays de gol (235–240 s; já havia nas 190/191) = mapa de sombra de 1024² D16 com pouco bias. Soma inclinação 2 e 2 unidades só nesse passe. Ler no log a linha `P125` com os valores do jogo; se a sombra descolar do pé, baixar para 100.
P126 (`mc7_p126_free_constants.h`, `MC7_FC_UB_FREE`): robustBufferAccess ligado por causa da torcida (baa800a) valia também para os shaders de pixel (290 a 400 constantes por pixel). VK_EXT_pipeline_robustness, só `uniformBuffers` do estágio de pixel. Ganho desconhecido: comparar GPU ms das cenas (33 a 48) e da partida (17,4 a 20). Se aparecer textura ou luz errada, desligar primeiro este.
Conversão BC1/BC7, **pronta e fora do pacote**: o que vai para o aparelho é a candidata 3 do ScarletNX (o passo 21 do CI instala por cima da `mc7_cv10_ldr_fit.glsl`, que reprova na qualidade e nunca foi usada) e ajusta as 64 divisões por inteiro; daí os 942 ms para 20,5 MB (linha `P121` da 199). `build_cv12_scarlet_adapter.py --light` ordena as 64 e ajusta as 4 primeiras; todas só se o bloco ainda estiver longe. No lavapipe 4 a 10 vezes mais rápido em blocos comuns, no máximo 0,08 dB a menos (`test_cv12_light_quality.py`). `verify_fc148_shader_identity.py` (167, regra do usuário) exige os conversores da referência byte a byte: só trocar com o sim dele, e então mudar os dois hashes (mode0, mode8).
O conjunto local (`all200.sh`) não roda os passos 18 a 21: ao mudar shader de conversão, rodar 19 e 21 antes, senão o ZIP sai com o antigo.
Alvos principais do FC já são comprimidos (AFBC); só os de uso storage não são.
Testes: `test_p103_lvp` (`held()` com fusão e vinheta), `test_p125_shadow_bias.c`, `test_p126_free_constants.c`.
Não testado em aparelho.

## 118.40.201 — FC: segunda tabela da torcida; conversor rápido no pacote; P126 também no Sparking! ZERO
200 no aparelho (FC): "muita queda de fps", "partes da torcida não tão certas", começo do jogo. DB da 199: quedas.
Torcida: cartões deitados por cima das mãos. Seis rodadas com cartões: certas 180, 181, 185, 198; erradas 199 e 200. Só nas erradas a segunda imagem 16384x16 (8 bytes) é reenviada sem parar (2851 vezes) e o log do P47 mostra 700 a 978 "images mapped" em vez de 3 a 4: recebia a memória da irmã como palpite, recusava após 3 envios e recebia de novo. Agora `im->no` guarda a recusada e `mc7_tm_let_go()` solta um palpite sem prova quando outra imagem tem aquela memória provada. É inferência por 6 de 6, não prova: o shader do cartão não está nos despejos. Na próxima rodada olhar se "images mapped" volta a 3 ou 4.
P47 = 114 + `CROWD164-search.patch` + `CROWD201-twins.patch` + `CROWD216-owner.patch` (o CI desfaz os três, do último ao primeiro, e compara). Mudou o cabeçalho, regerar com `git diff -U0`.
Conversor BC1/BC7 `--light` no pacote, autorizado pelo usuário; mode0 e mode8 da trava FC148 trocados, os outros dez continuam travados. O passo 21 compara com a busca completa (`/tmp/cv12-all`).
P126 no DB: mesma chave `MC7_FC_UB_FREE`. Se aparecer cor ou luz errada no DB, desligar primeiro este.
P120: no DB todo passe continuado (93506) foi desfeito por contagem de amostras; o host conta em todo passe, da primeira draw ao fim. `p120_qfree` conta em quantos nenhuma draw posterior precisava do corte. Se for quase todos, dá para adiar o corte (falta uma saída correta para a draw que precisa dele dentro da contagem).
Comparar com a 200/199: linha `P121` (conversão, ms por command buffer), fps do carregamento (26–36) e das cenas de abertura (27–37), GPU do DB na luta (20–28 ms).
Queda da 200 em 188–213 s: CPU e memória (6,4 de 7,1 GB), não GPU.
Testes: `test_tbuf_twins.c` (reprova na 200), `test_tbuf_mirror.c`, `test_p126_free_constants.c`, `test_p111_overlap.c`, `test_cv12_light_quality.py`.
Não testado em aparelho.

## 118.40.202 — FC: cenas sem grama no nível da partida, tons escuros mais abertos, céu com cor
201 no aparelho (FC, partida de dia, vídeo 7:29). Usuário: fps "péssimo" (antes 58 a 60), partes escuras em replay e torcida, quer tudo igual, céu "uma luz só", diagnóstico completo.
Escuro: `level.vert` media a cena sem grama pela média de todos os pontos; céu branco, cartelas e placas contavam e baixavam o nível para 0,69 a 0,86. Agora `mid` = só pontos com luz < 0,30 a 0,50; `MID` 0,110 segura, `DIM` 0,093 levanta. Vinheta branca (< 4 a 12 % dos pontos sobram): fica o nível que estava. Partida igual.
P122: `P122_DARK` 2,2 (era 1,8). Simulado em 12 quadros do vídeo (desfazendo e refazendo): parte abaixo de 20 vai de 9,7 para 5,5 %.
P127 (`mc7_p127_sky.h`, `MC7_FC_SKY`): a tabela de cor do jogo acaba no branco e o céu de dia passa muito dela (azul no fade de abertura, 202/221/224 chapado depois; igual em toda gravação desde a 173). Remendo logo depois da tabela, antes da interface, em `6c1b0704…`, `4818965…` e `ab2b6579…`. `P127_MIX` 0,6: se o céu ficar azul demais, baixar. Se camisa clara ou placa azular, olhar os limites de `lead`.
P112 vale também para `ab2b6579…` (cena sem interface, 1,1 ms por quadro). A chave `mode` do P95 ganhou o bit 8: a biblioteca do FC é refeita no primeiro início.
Só contam, não mudam nada (`MC7_FC_WATCH=0` desliga): linha `P128` = alguém lê a imagem do `ab2b6579…` na partida? Se "read in 0", dá para pular o desenho (cuidado: pausa e vinheta de replay podem ler; imagem velha apareceria). Linha `P129` = quanto dos 12 MiB da torcida muda entre envios; "changed elsewhere" 0 em várias partidas = só as linhas que a GPU copiou precisam ir (1,1 ms a cada dois quadros). Não pular linhas sem isso: shader que grave direto no buffer não é visto pelo P47.
Diagnóstico: 58 a 60 fps da 178 era o jogo em 1000x568 (o borrado recusado). RAM do app igual em todas (2,4 a 2,7 GB). A 201 perdeu 25 a 30 % depois de 225 s: núcleos grandes a 1500 MHz e GPU mais lenta, gravando a tela. Retângulo ciano e branco na abertura = animação da LaLiga. Torcida da 201 certa: 5 imagens mapeadas.
DB: sem log da 201 ainda (P126 e contagem do P120).
Testes: `test_p103_lvp` (`plain()`), `test_p112_run.c` (P127 contra a regra em C), `test_p128_watch.c`.
Não testado em aparelho.

## 118.40.203 — menos trabalho de GPU por quadro
202 no aparelho (FC e DB, dois vídeos). Usuário: fps caindo, acha que cena está presa em 30, quer 60 e menos ms em tudo. Luz sem queixa.
Não há trava de 30: `DM_FPS_TARGET=60`, ForceSimRate/MaxSimFps e o regulador do jogo em 60, intervalo 1 em 100 %. Cena custa 29 a 35 ms de GPU (partida 17 a 19). Passe principal 12,2 ms de média na cena, até 20 em close; pixel shaders com 25 a 71 leituras de textura.
P130 (`mc7_p130_rows.h`, `MC7_FC_ROWS`): por fora do P47. Envia só as linhas que a GPU copiou desde o último envio daquela imagem. As linhas são anotadas na própria camada: a tabela do espelho (24 faixas) vive cheia. Inteiro nos 4 primeiros, a cada 250 ms, e por 10 s se um lugar mudar fora das cópias. Se a torcida piscar ou parar, desligar primeiro este.
P131 (`mc7_p131_gather.h`, `MC7_DB_GATHER`): `721151ec1561911e` do DB (3,3 ms em média, 6,2 com o aparelho quente). Profundidade por 5 `textureGather`, cor por 5 `texelFetch`, sem os caches em memória compartilhada; fica a última barreira. Travado por hash do módulo que chega em `vkCreateShaderModule`. Se a linha `P131` não aparecer no log do DB, o host mudou o módulo antes: conferir palavras. O módulo do jogo não entra no repositório; `test_p131_run <módulo.spv>` compara bit a bit.
P132 (`mc7_p132_aniso.h`, `MC7_ANISO`): anisotropia no máximo 4, nos dois jogos. O valor pedido nunca tinha sido registrado: ler a linha `P132 samplers`. Se for tudo até 4, não houve ganho nem perda. Se o usuário achar o chão distante borrado, `MC7_ANISO=0`.
Descartado: precisão reduzida no código de tom da saída (umas 50 contas por pixel, estimado abaixo de 0,1 ms).
Comparar com a 202: DB perfil a cada 600 quadros, linha 320x180 `721151ec` (3,3 ms); FC passo `vka_exec.c:647` (1,1 a 1,5 ms).
Testes: `test_p130_rows.c`, `test_p131_run.c`.
Não testado em aparelho.

## 118.40.204 — travada no replay (memória) e passes do DB
203 no aparelho (FC 190 s, DB 10 min). Usuário: travada na vinheta vermelha que entra no replay, foco total em ms e gargalo, quer números.
Medido na 203: `721151ec` do DB 4,42 -> 1,74 ms por vez. DB na luta 38,1 fps (36,9 a 37,4 na 198/200; a 202 estava quente, 30,2), GPU p50 23,7 ms. FC na partida 44 a 47. P132: o FC pede no máximo 2x e o DB só um 8x, ou seja, quase nada a ganhar.
Travada: 716/330/232 ms na entrada do replay; GPU 2 ms; três threads do jogo leram 5024 páginas de volta. MemAvailable 536 a 604 MiB. É swap.
P134 (`mc7_p134_keep.h`, `MC7_KEEP`): `mincore` no bloco do jogo (0x4000000000) a cada 1 s; `pagemap` é fechado. Página que saiu e voltou: tocada a cada 2 s com `MADV_POPULATE_READ` (até 384 MiB, só com 300 MiB livres). Rajada de faltas (32 em 10 ms): lê o resto do bloco de 256 KiB e o seguinte, em três threads. O primeiro replay ainda pode travar: é nele que aprende. Linha `P134 game memory` a cada 30 s. Se "came back" passar muito de 384 MiB, o limite pega só os endereços mais baixos: rever.
P135 (`MC7_FC_DEAD`): `DM_VK_IMG_DEAD=1`. As mesmas 41 imagens (226 MiB) em toda varredura da partida. Se um quadro sair preto ao voltar para um menu, desligar primeiro este.
P130: o host manda a imagem de 34 linhas em 3 chamadas; a 203 só cortava chamada com a imagem inteira. Agora por linha.
P133 (em `mc7_p111_overlap.h`, `MC7_MERGE_QUERY`): passe continuado não é mais encerrado antes da contagem de amostras depois de 120 partes seguidas sem precisar; um desenho que precise marca o passe para sempre (e fica um quadro sem o corte, contado em "too late"). Sombra ou luz piscando uma vez no DB: olhar essa contagem.
Medição nova: `P121 measured in turns` alterna com e sem a cada 16 quadros (2400 quadros) e dá ms de GPU por quadro. Uma medição por versão: `p121_ab_start`.
Testes: `test_p134_keep.c`, `test_p111_overlap.c` com `T_CALM=1` e `-DP133_FREE=2`, `test_p130_rows.c` em pedaços.
Não testado em aparelho.

## 118.40.205 — volta atrás na memória, sem medição no meio da luta, piso de CPU medido
204 no aparelho (FC de noite, DB). Usuário: FC de noite com luz estranha, fps péssimo, muita travada, RAM; DB com picos de ms. Quer 1080p sempre.
Erros da 204, medidos: P134 fez o swap girar: 17 mil a 43 mil faltas de página por segundo (190 a 203: 1 a 3 mil), mais de 10 GB lidos adiantado, RAM do processo 3041 MB (203 e antes: 2335 a 2625), FC na partida 44,5 -> 28,2 fps, travadas até 1656 ms. P135 soltou imagens desenhadas pela GPU em 62 varreduras, até 240 MB cada, e elas voltam vazias. É a causa provável da luz de noite (nada mais de luz mudou da 203 para a 204), não provada. Os dois foram removidos. Não repetir: `DM_VK_IMG_DEAD` no FC, leitura adiantada de swap.
O que ficou da 204: P133 (21,93 -> 21,56 ms de GPU por quadro no DB, 1050 quadros de cada lado, nenhum desenho atrasado) e P130 por linha.
DB na 204: 39,6 fps na luta (203: 38,1), GPU 21,7 ms no meio. GPU parada 12 a 14 % da luta esperando a gravação (20,2 ms por quadro no `vk-replay`, 15,4 de CPU; núcleos lidos a 1,1 a 2,0 GHz). Passes já enxutos.
P136 (`mc7_p136_floor.h`, `MC7_SCHED_FLOOR`): `sched_setattr` com util_min 768 em `vk-replay` e `vk-enc`. A chamada está em SYSCALLS.TXT da bionic 16 e na lista comum da 15: o app não morre por ela. Só fica se o tempo entre imagens cair 1,5 %. Solta com o aparelho quente (status 2+). A linha do início diz também o util_min que o sistema (ADPF) já dá.
P121 agora faz vários testes em fila e decide: P130 (FC, por GPU), P136 (os dois, por tempo entre imagens), P123 (DB, idem). Turnos de 10 s não prestam: o P123 no DB deu 7 % numa sessão e zero na outra. Novo teste: uma entrada em `p121_t` e `p121_way(...)`.
P115 (amostras), P116 (quadro cronometrado por desenho, espera do codificador) e o teste antigo do P117 não rodam mais sozinhos no DB: `MC7_SAMPLE=1`, `MC7_TRY=1`.
P137 (`mc7_p137_ram.h`, `MC7_RAM_LOG`): uma vez, depois de um minuto de partida, soma `/proc/self/smaps` por nome. Ler antes de tentar cortar RAM de novo.
Ler no próximo log: `P136`, `P121 measured`, `P137`. FC em cena custa 29 a 41 ms de GPU em 1080p: 60 ali não sai sem baixar qualidade.
Testes: `test_p136_floor.c`.
Não testado em aparelho.

## 118.40.206 — sem medição e sem trabalho repetido
205 no aparelho (FC, 420 s). Usuário: parece 48 fps, travadinhas, lento nas cenas e replays; prioridade às cenas do FC; "remova todas as cores duplicadas" (entendido como coisas duplicadas) e o diagnóstico.
Medido na 205: 47,9 fps no meio (204: 28), cenas 35 a 42, RAM 2287 MB (204: 3041), aparelho frio. Cena é limite da GPU: 28 a 30 ms em 1080p, passe principal 9,7 a 12,4. GPU parada 3 a 8 %. Travadas de 150 a 788 ms na carga da partida = páginas do jogo voltando do swap.
Removido: P57, P81, P109, P115, P116, P117 com P123, P121, P128, P129, P130, P136, P137, amostras de alocação e de threads (R118, P24), sensor térmico, leituras extras da biblioteca de shaders no início (P96, P103, P112) e contadores do caminho de gravação. Ficou uma varredura de threads a cada 30 s só para o P114 (`mc7_p114_free_cores.h`).
Host: no DB acabou o quadro cronometrado a cada 600; nos dois jogos `DM_LONGFRAME_THREADS=0` e `DM_VK_PACE_PROF=0`. Para medir de novo: `MC7_GPU_PROF=<n>`; o código das partes está na 205 (`e9eaff7`).
Respostas que ficam: P136 = EPERM no kernel do aparelho. P130 sem ganho em duas medições. P129 = nenhuma linha da torcida mudada por fora. P123 no DB: 27,18 -> 25,40 ms numa sessão e 25,45 -> 25,59 na outra.
Descartado agora: meia precisão nos pixel shaders do passe principal (análise de intervalos: só 3 a 10 % das contas têm faixa segura); juntar as duas passadas de cor `ab2b6579` e `6c1b0704` (uns 0,7 ms, exige trocar descritor no meio do quadro).
A torcida (P47) não foi tocada; sem o P130 os envios são os da 202.
Testes: `test_p113_cores.c` e `test_p114_free_cores.c` refeitos, `test_p132_aniso.c` separado do teste do P130.
Não testado em aparelho.

## 118.40.207 — clarão no replay, leituras de textura mais leves, uma contagem de cena
206 no aparelho (FC, 110 s). Usuário: um flash branco do nada no replay, na hora do chute, perto do fim; focar no gargalo das cenas.
Medido na 206: partida 46,5 a 48,7 fps (205: 47,9), ou seja, a limpeza não deu fps. Cenas do fim 23 a 26 fps com GPU p50 34,6 a 35,7 ms: limite da GPU em 1080p. Travadas de 338 e 303 ms = páginas voltando do swap.
Clarão: o log da 206 não prova qual foi. Nos vídeos antigos quase todos são a vinheta branca do próprio jogo. Um caso nosso achado (vídeo da 201, 311,9 a 312,6 s): na fusão para um canto claro do gramado o nível descia só 0,012 por quadro, 0,67 s até 34 % claro demais. Regra nova em `test_p106/level.vert` (só o compute): ver o comentário "207". `State` agora tem 32 bytes (`P106_EACH`). Simulada em 4 vídeos: o pior caso cai de 0,67 para 0,29 s, os outros ficam abaixo de 0,1 s. Linha nova `P106 the game's picture was nearly white`: se ela bater com o clarão, o branco é do jogo.
P138 (`mc7_p138_coords.h`, `MC7_FC_COORDS`): tira o `OpSelect(OpIsNan v, 0, v)` só onde ele é a coordenada de uma leitura de textura, antes do P40 bits. 54 shaders locais: 431 leituras, todos válidos no `spirv-val`. Custo pelo compilador do Mesa para a família G720 (ferramenta só local): sfu -6 a -11 % e cvt -4 a -5 % nos três materiais principais, sfu -23 % no filtro temporal. No aparelho não foi medido.
P139 (`mc7_p139_costs.h`, `MC7_FC_COSTS`): três quadros de cena com contagem de pixels por desenho (occlusion query), soma por shader no log. Serve para escolher qual material atacar. Remover quando tiver respondido.
Ler no próximo log: `P139`, `P138 texture reads`, `P106 light inside a shot`, `P106 the game's picture`.
Testes: `test_p138_p139.c`, `test_p138.frag`, casos novos em `test_p103_lvp.c`.
Não testado em aparelho.

## 118.40.208 — leituras de buffer de 4 em 4 nos pixel shaders do FC
207 no aparelho (FC, 180 s). Usuário: melhorar mais o fps e os gargalos; dá para passar para a CPU? cache ajuda?
Medido na 207: partida 47 a 54 fps (GPU 15 a 18 ms); cenas pesadas 20 a 27 fps (GPU p50 33 a 47 ms); outras 37 a 41. CPU: replay 9 a 15 ms, encoder 3 a 7 ms por quadro, ou seja, limite da GPU. Travadas de 259 a 818 ms na carga e na entrada de replay = 1.000 a 10.000 páginas voltando do swap. Nenhum aviso de clarão do P106.
P139 respondeu e saiu: quase não há sobreposição (passe principal cobre 0,7 a 0,8 da tela); o custo está em cada pixel.
P140 (`mc7_p140_wide_reads.h`, `MC7_FC_READS`): junta leituras vizinhas (mesmo vec4) de buffer constante (vec4[]) e de storage (uint[] com endereço `elemento*tamanho + campo + b - (b & -64)`). Storage passa por uma segunda visão do mesmo binding; registros que não são múltiplos de 16 (292) pedem `scalarBlockLayout`, ligado na criação do device (`p140_records`). Supõe que o buffer do jogo começa em múltiplo de 16.
Decidido com a conta do Mesa: vale juntar em todo o shader (limitar por distância ou por quantos ficam abertos foi pior na maioria); compute fica fora (perde threads); os registros de `c07e20de` e `da640ad3` (nomes do host) ficam como eram (faltam registradores; no driver pelo hash do módulo `b430be65e675fe4e` e `c4dad15c68193bc0`).
Igualdade: 20 pixel shaders do jogo desenhados no lavapipe com buffers aleatórios antes e depois, iguais bit a bit (os que descartam quase tudo, também sem o descarte), e o endereço de cada leitura comparado (55 mil, nenhuma diferença). Só local; no repositório fica `test_p140.c` com shaders sintéticos.
Ideia examinada e deixada: tirar as barreiras ALL_COMMANDS do host entre quadros (talvez 2 a 5 ms, mas exige rastrear cada recurso).
Ler no próximo log: `P140 buffer reads` (records too / not), fps e GPU das mesmas cenas.
Testes: `test_p140.c`, `test_p140.vert`, `test_p140.frag`; `test_p138.c` separado do P139.
Não testado em aparelho.

## 118.40.209 — imagem que ninguém lê não é desenhada; relógio da GPU
208 no aparelho (FC, Bilinear). Usuário: fps ainda ruim, nem com o Bilinear melhorou.
Medido na 208: partida 50 a 53 fps (GPU p50 16 a 17,6 ms), menu 58 a 60, cenas pesadas 19 a 28 (GPU 32 a 43 ms), fim da sessão com o jogo voltando do swap. P140 funcionou (leituras pela metade) e não deu fps: a estimativa do malioc para LS é o pior caso. Bilinear economiza uns 0,8 ms.
P141 (`mc7_p141_unread.h`, `MC7_FC_UNREAD`): `ab2b6579` (1,1 ms por quadro) desenha a imagem sem interface; `6c1b0704` monta a final direto da cena HDR. Depois de 240 sem leitura o passe sai. Fica abaixo de P68/P101 em `bridge_gdpa_inner`; `vkCreateGraphicsPipelines` sai antes dali e tem o seu próprio `p141_route`.
P138/P140 por shader: `02a38d2de8db3a9c` e `42216138837f0759` sem P140, `e8168b95c6eede16` sem os dois (passavam de 32 registradores = metade dos pixels ao mesmo tempo).
P142 (`mc7_p142_clock.h`, `MC7_FC_CLOCK`, `MC7_FC_BOOST`): clock da GPU e velocidade da memória, com o pedido `APerformanceHint_notifyWorkloadIncrease` (API 36) testado em ABBA; só fica se render 4 % de clock.
P143 (`mc7_p143_unknown.h`, `MC7_FC_DUMP`): os 11 shaders pesados sem arquivo local vão uma vez para o log (zstd, base64). Tirar quando tiverem chegado.
Calibração: 128 FMA por ciclo por núcleo; a 1300 MHz x 7 núcleos, 1 ciclo por pixel em 1080p = 0,228 ms.
Ler no próximo log: `P141`, `P142 GPU clock`, `P143`, fps e GPU das mesmas cenas.
Testes: `test_p141_unread.c`, `test_p142_clock.c`, `test_p143.c`.
Não testado em aparelho.

## 118.40.210 — driver universal: 0.2.2 em diante, sem esperar build nova
209 no aparelho com Peanuts 0.2.3 (`cd676cc6d68d`). Usuário: iluminação e fps não funcionaram; quer o driver universal.
Causa: as regras aceitavam só revisões exatas. No log: `P25 compatibility fallback`, P78/P108/P118 `host revision not known`, luz 0, sem P95/P97/P106/P142.
`mc7_p1_host.h`: `p1_host_0221()` agora é a família 0.2.2 e tudo que veio depois (`p1_host_newer`: 12 a 40 dígitos hex, fora da lista das versões antigas, fora dos forks). `MC7_HOST_NEW=0` volta a recusar revisões desconhecidas. 0.2.0, 0.2.1 e 0.1.x continuam com o perfil próprio. NULL e "unknown" não entram.
P144 (`mc7_p144_pack.h`): acha `packs/<título>/shaders/v-*/dmsh_vk.lib` como o host: a versão que o `libnxhost` cita, senão a mais nova com o mesmo ABI (`288a138fa7d1`). `p91_known()` aceita a versão conhecida ou esse ABI.
P108: `mem_any` da 0.2.3 (18 palavras, função própria). P118: `exec` da 0.2.3 (`MC7_HX_EXEC_023`, mesma tabela de comandos); `vka_tex_gw_tbuf_pending` a 0.2.3 já responde sozinha.
P141 retirado: 0 de 3000 imagens livres (ela entra em ~60 desenhos por quadro). P143 só com os três shaders que faltam (`7ff836a3…`, `40d7a867…`, `c073cfaf…`).
0.2.3 x 0.2.2.1 pela fonte: mesma versão de shaders e ABI, mesmos 59 comandos, mesmas opções `DM_*`, mesmas chamadas ao Vulkan. O renderizador saiu de `dm/gfx` para `engine/gfx`, `dm/gfx/tools` virou `packer`.
Se sair versão nova: ver no log `P25 host revision`, `P144`, `P108`, `P118`; se P108/P118 disserem "not in the library as known", compilar a biblioteca (NDK r28c, igual à publicada) e somar a assinatura.
Ler no próximo log: `P25 host revision`, `P144`, `P95`, `P106`, `P142 GPU clock`, fps e GPU das mesmas cenas.
Testes: `test_p144_pack.c`; `test_p1_host.c`, `test_b11_native022.c <rev> later`; `test_p118_host_lib.c <libnxhost.so>` em qemu-aarch64 com 0.2.2.1 e 0.2.3.
Não testado em aparelho.

## 118.40.211 — jogadores mais claros, sem escurecer do nada, partes gerais em todos os jogos
210 no aparelho, duas corridas (06:21 e 06:30). Usuário: em duas cenas a cor escurece do nada e volta; jogadores muito escuros na partida e em partes de replays e cenas; torcida parada em replays; mais fps; todos os jogos.
Medido: mesma build, 45 a 54 fps e depois 57 a 60 na partida. Na segunda a CPU foi até 3,25 GHz o tempo todo (na primeira, 2,5) e a GPU fez o mesmo trabalho uns 34 % mais rápido. É o estado de energia do aparelho; o pedido `APerformanceHint_notifyWorkloadIncrease` não muda nada (411 sem, 424 com).
Torcida: o mosaico antes do jogo já era quase parado na gravação da 201; as tabelas da torcida receberam dados novos 40 a 82 vezes por segundo. Não é o driver.
P145 (`mc7_p145_people.h`): curva do P122 só onde o verde lidera 8 % ou mais; o resto usa meio 1,0, escuro 2,5, expoente 4, topo 0,88. Nível + visual num bloco só (`p103_tone`), menu com caminho próprio. `p122_tone` virou `p119_shade`.
P106: limite de subida 1,5 com gramado, 1,4 sem (era 1,3); `UP` 0,30 (era 0,15). Mudou `level.vert`? Refazer `mc7_p106_spv.h` com `embed.py` (7 variantes).
P146 (`mc7_every_game()`, `MC7_ALL_GAMES`): P55, P78, P108, P110, P111, P113, P114, P118 (leitura e hash) e os avisos do host valem para qualquer título na 0.2.2 em diante. Ficam por jogo: luz, torcida, P104, P118 (percurso e pergunta), P120, P126, P132.
P142 e P143 retirados (medição respondida, shaders recebidos).
Ler no próximo log: `P146`, `P106`, `P145`, fps e a frequência máxima da CPU nas mesmas cenas.
Testes: `test_p103_lvp.c` (curva, nível), `test_p1_host.c` (regra de todos os jogos).
Não testado em aparelho; outros jogos além de FC e DB nunca rodaram com P110/P111.

## 118.40.212 — gramado estourado, brilho na pele, borda das sombras
211 no aparelho (07:01). Usuário: replays e cenas com luz estourada, jogador branco demais, clarão no gramado; roupa e torcida não podem escurecer; sombras "meio feias" na partida; perguntou se um pouco menos de resolução só em cenas e replays daria fps.
Causa: gramado quase branco do próprio jogo não era reconhecido como gramado pelo P106, então o nível ficava em 1.
P147: `level.vert` conta verde muito claro à parte (precisa do tamanho mínimo `BOARD`), piso 0,30 para o gramado e segundo nível para o resto (`State {v,w}`); `p103_tone(level=2)` mistura os dois pela liderança do verde. Com dois níveis, o EASU do FSR fica como o host fez (o RCAS faz tudo). Pele: `min(r-g, g-b)/g` de 0,10 a 0,20 e `r/b` de 1,10 a 1,60, até 16 % no topo (`MC7_FC_SKIN`). Camisa amarela fica de fora.
P148 (`mc7_p148_shadow_edge.h`, `MC7_FC_SHADOW_EDGE`): soma dos 4 `textureGatherOffset` x 1/15 seguida de clamp vira Fma com contraste 1,7. 14 dos 52 materiais em mãos; custo igual no malioc.
P149: só uma linha dizendo se `VK_KHR_fragment_shading_rate` existe no driver do aparelho. Se existir, é o caminho mais limpo para aliviar cenas sem mexer no tamanho.
Resolução: não mexida. 178 a 180 mostraram que o ajuste do jogo pula entre 1000 e 1824 quando se mexe nos tempos de GPU. Só voltar a isso se o usuário pedir, e só em cenas e replays.
Varredura: 28 gravações, 14.929 imagens, regra antiga e nova (números em `MC7-212-PITCH-LIGHT.md`).
Revisados: Peanuts Native 0.2.3 e `hotfix-0.2.3.1`, MaliPeanutGPT CP3.1, Valhall Native 2.4.0, Cherry Native 352. Nada que dê fps no FC ou DB e que falte aqui.
Ler no próximo log: `P147`, `P148`, `P149`, fps e a frequência máxima da CPU.
Testes: `test_p103_lvp.c`, `test_p148_edge.c`. Não testado em aparelho.

## 118.40.213 — sombra no campo, torcida mais leve nas cenas, torcida igual entre câmeras
212 no aparelho (07:45, fora do Wild Boost, 4,8 a 5,6 W): partida 53 fps e GPU 15,3 ms, escanteio 26 fps e GPU 34,5 ms. P147 funcionou (gramado igual em todas as cenas). Usuário: aceitou aliviar o fundo das cenas (continua 1080p); sombra feia é a do jogador e da trave no campo, jogando, e quer "só mais um pouquinho", não o dobro; torcida com cores diferentes entre cenas; não quer nem o gramado estourado nem o apagado.
P150 (`mc7_p150_shadow_size.h`, `MC7_FC_SHADOW_SIZE`): mapa de sombra D16 1024 vira 1536 no driver, por baixo de tudo (`vendor_device_proc`). Passe, viewport, scissor e clears crescem; framebuffer imageless ganha um gêmeo maior. Os materiais trocam as constantes de tamanho por `textureSize`. Contraste da P148 cai para 1,2 com o mapa maior.
P151 (`mc7_p151_far_shade.h`, `MC7_FC_FAR_SHADE`): `VK_KHR_fragment_shading_rate` 2x2 só em draws com 16 instâncias ou mais de VS que lê InstanceIndex e buffer texture (a torcida), só nos passes coloridos HDR de plano fechado (P101 avisa). Pipeline ganha estado dinâmico, então compila de novo na primeira vez.
P152 (`level.vert`, `mc7_p145_people.h`): soma própria do que não é gramado nem brilho, levada a um alvo (`STAND`), de 0,85 a 1,45; com gramado em mais da metade da tela nada desce. Peso de gramado só para matiz de grama (`p152_grass`). `P122_MID` 0,78 e vermelho 15 % (mais onde o jogo lavou o verde).
P149 retirada (respondida: o driver do aparelho oferece).
Se `P151 ... draws` não aparecer no log, a assinatura da torcida não bateu nesta versão do jogo: ver `p151_crowd`. Se aparecer e o fps não subir, o custo não é a torcida.
Ler no próximo log: `P150`, `P151`, fps e GPU ms em escanteio e replay.
Testes: `test_p150_run.c` (lavapipe), `test_p151_far.c`, `test_p103_lvp.c` (P152). Não testado em aparelho.

## 118.40.214 — cada partida com o seu gramado e a sua luz
213 no aparelho (08:28): usuário achou o verde muito forte e igual em toda partida, luz ainda forte de manhã, gramado piscando para outra cor, sombra sem diferença ("já remova"), torcida desfocada. Pediu cada horário e cada estádio com a sua luz.
Retiradas: P148, P149, P150, P151 (não refazer: rejeitadas pelo usuário).
P153 (`test_p106/level.vert`, compute): aprende a luz do gramado na câmera de jogo (média de até 600 quadros, zera no menu) e leva o gramado a `AIM * (luz/OWN)^0,7`, preso entre `AIM_LOW` e `AIM_HIGH`. Outras câmeras chegam perto (`VIEW` 0,2). Torcida acompanha pela raiz.
Piscada 1: ao sair da partida o jogo segura a última imagem sem desenhar; após 500 ms o driver soltava a luz. Agora o shader compara com a assinatura da última cena (`unlike`) e só solta quando a imagem é outra. O viewport vai de 0 a d e o vértice escolhe a ponta (`x.z`).
Piscada 2: fechando o menu de pausa. Sem gramado à vista o nível do gramado fica parado; dentro de um plano nada sobe sem gramado à vista.
Estado por par de módulos agora tem 64 bytes (`P106_EACH`). Push do compute: bits 1 replay, 2 cena nova, 4 parado há 500 ms, 8 menu (`p103_is`).
Tom: `P122_MID` 0,80, `P122_RED` 0,05, `P152_WASHED` 0,12, `P153_SOFT` 0,08, `P145_MID` 0,92, `P145_DARK` 2,2.
Referência: quadros de 77 vídeos públicos do Switch 2; nenhuma lista por estádio encontrada, por isso a regra mede em vez de ter tabela.
Ler no próximo log: `P153 this match's pitch` (luz do jogo e nível), um valor por partida.
Testes: `test_p103_lvp.c` (`hours`, `last_picture`). Não testado em aparelho.

## 118.40.215 — cenas e replays: geometria mais leve
214 no aparelho (11:42). Usuário: luz "tá ótimo" (não mexer em luz, gramado, tom); fps péssimo, resolver cenas e replays.
Medido: 51,7 fps na partida com GPU 15,7 ms; depois uma troca de memória pesada (47 mil faltas por 10 s) e a CPU presa em 1500 MHz levaram a GPU a 20 a 22 ms para o mesmo trabalho. A 214 não é mais lenta que a 212/213.
Cenas: custo quase igual em 1000x568 e em 1080p (perfis antigos), logo resolução não resolve. Ossos: 11 a 14 ns por vértice, constante, preso na unidade de memória. (linhas `gpu prof` dos logs 173 a 202).
P154 (`mc7_p154_geometry.h`, `MC7_FC_GEOMETRY`): vértice e computação do FC. `p140_join(..., whole)` junta só o que o console lê como quatro valores; `p154_rows` escreve vizinhos como primeiro + n (leituras e gravações), sem supor alinhamento. malioc: 62 -> 19 acessos nos ossos, 18 -> 9 na malha.
`p140_wide_reads` (pixel) gera as mesmas palavras de antes (150 arquivos comparados).
Descartado: o passo final (ampliador + luz) custa perto de 1 ms, a nossa parte 0,25; linhas da P154 nos shaders de pixel (sem ganho no malioc); NMax/NMin já vêm do host.
Falta ver: os shaders de vértice do passe principal (`472157e32a9befa7`, `d74d4f668f8d50c2`, `e1266d3b80593cbd`, `4549f771f6f8ebd1`...). `MC7_SHADER_DUMP=1` grava todos em `Download/MC7/dump`.
Ler no próximo log: `P154 geometry` (quantos shaders, leituras em quantas linhas), GPU ms nas mesmas cenas.
Testes: `test_p154.c`. Não testado em aparelho; se der ganho, estudar levar para todos os jogos.
## Teste no Termux (25/12)
Teste 1 rodou no aparelho: Termux acessa a GPU; parou no 95º shader (escrita em buffer derrubou a GPU). `9d6361aacc5ba0cc` (sombra suave) 7,6 ms em tela cheia, estável por 20 s. Valores 0,000 não valem (cortados).
Teste 2 (`mc7-teste2.sh`): original x driver, 3 conjuntos de dados, retoma depois de falha. Usar para escolher o que otimizar no passo principal das cenas (perfil da 197: 14,4 ms com só 82 desenhos, profundidade dos mesmos objetos 0,8 ms -> peso nos pixels).

## 238 NOSTOCK: P178 desligada por padrão

- O usuário: o quadriculado preto na luta do DB apareceu na 236. A única mudança de funcionamento da 236 foi a P178; causa não identificada (laço da 236? handle reaproveitado em tabela por `VkImage`? nada no log).
- 238: `MC7_IMAGE_STOCK` ausente = desligada (imagens como na 235). `MC7_IMAGE_STOCK=1024` religa só para investigar. Não religar por padrão sem a causa achada e um teste no aparelho na mesma luta.
- Ganho perdido: imagem nova no DB 0,70 -> 0,44 ms.

## 237 STOCK: a thread `mc7-images` da 236 entrava em laço (erro meu)

- **Medido (236 no aparelho):** com o estoque cheio ela destruía e refazia a mesma imagem sem parar: DB 184 mil imagens em 53 s, FC 124 mil. FC na partida caiu de 55-60 para 25-43 fps (GPU 13,5 -> 18,5 ms, gravação 12 -> 20 ms; quadros >= 100 ms 25 -> 76).
- **Correção:** lugar cedido não é reposto até a imagem ser pedida de novo; teto `made <= estoque + 2 * pedidos`. O teste novo estoura no código da 236.
- **P178 onde funcionou:** DB imagem nova 0,70 -> 0,44 ms (quadros com >= 50: 0,64 -> 0,35).
- **Aberto:** quadriculado preto no DB (fotos do usuário, run 236), sem nada no log; comparar com `MC7_IMAGE_STOCK=0`. FC: o usuário diz haver uma câmera com a luz não corrigida (perguntado em que segundo do vídeo).
- Lição: contador que só cresce ("made ahead") deve ser limitado e conferido no teste.

## 236 IMAGES (P178): imagens prontas antes do pedido, todo jogo

- **Resultado da 235 (medido):** FC: pipelines dentro de quadros longos 103 -> 0; quadros >= 100 ms 75 (30,0 s) -> 24 (4,9 s). DB: colocação 4,3 -> 2,3 ms, mas quadros >= 100 ms 45 (10,3 s) -> 52 (12,3 s), sem melhora no total.
- **Paradas do DB (`DM_HITCH_DUMP`, 19 lidas):** quase sempre a RenderThread espera e a GameThread roda código do jogo (carga main+0x1494778 / 0x1b0bbb4, limpeza de memória main+0x20a9cb4). "ended by RenderThread 0" no log do host engana.
- **Luta do DB a 20-32 fps na 235:** cenário pesado (textura virtual do chão, 4488x4488; 28-42 fps também nas 190-195) + partículas em compute (46ba5b48 20x, 248dc53f, 1930110c, b90c2289, 7ced2c0d 6x por quadro) nunca vistas em 17 runs. Custo exato desconhecido: falta run com `DM_VK_GPUPROF=300` + `DM_VK_GPUPROF_LIST=1` (`MC7_GPU_PROF` só vale no host 0.1.11: corrigir na próxima build). O mesmo para cenas e replays do FC (235: GPU 22-27 ms e gravação 15-23 ms nesses trechos).
- **"Instanced draws" (`DM_VK_INSTANCE=1`):** não junta nada em nenhum dos dois jogos. Não repetir.
- **P178:** imagem nova = 0,65-0,73 ms na vk-replay (até 325 num quadro); `vkCreateImage` da ARM é 0,17-0,40 disso. Thread `mc7-images` mantém VkImages sem memória, iguais em todos os campos; lista por jogo no cache privado. `MC7_IMAGE_STOCK=0` desliga.
  Ganho calculado, não medido: -0,2 a -0,3 ms por imagem. Só vale a partir da segunda abertura do jogo.
- Próximo candidato: `over_evict` de `vka_tex_get` percorre todas as imagens vivas a cada imagem comprimida nova (não medido; exigiria mexer no código do host).
- Detalhes: `PORTING/vendor-wrapper/MC7-236-IMAGES.md`.

## Pesquisa de 26/12 (antes do teste da 235): outros projetos para Mali

Lidos: Peanuts `dev` (15348bac) e tag `v0.2.3-2`, MaliPeanutGPT CP3.1 e issues 23 e 38, `juyang302-droid/MaliPeanutGPT-G720` Opt1 a Opt4, `davdxpx/peanuts-native` `core-v2` (26/12), Valhall Native 2.4.0, Cherry Native 352.
- **`v0.2.3-2` / `dev`:** só kits e interface. Nada de desempenho.
- **Primeira parte do quadro menor (`DM_VK_CHUNK_FIRST`, davdxpx 2c71c53d; 37 -> 41,8 fps numa Mali-G57):** não serve aqui. No log da 234 a GPU do FC esperou a gravação 0,08 ms em média (5 de 1440 quadros acima de 1 ms); fps das cenas = 1000 / GPU ms. O DB já envia ~28 partes. Não fazer.
- **Host apenas, não dá pelo driver:** Opt1 a Opt4 (medidos só no BotW), `vka_compwake.h`. O autor desfez `UBM_HASH` + `UB_INC` + `g_gwix` na G720 (28 -> 22 fps no BotW).
- **Defeitos do driver da ARM que o davdxpx contorna (r44p1, não vistos aqui):** passe só com R11G11B10F, RGBA32F ou R8G8 e sem profundidade sai vazio ou com ruído, resolvido com um D16 provisório; `NoContraction` em vertex shaders contra manchas no chão com teste EQUAL. Lembrar se aparecer ruído ou mancha.
- **`DM_VK_INSTANCE=1` no DB (issue 23, G720 MC8, PanVK, não o driver da ARM):** GPU ~50 -> ~42 ms. Continua sem teste nosso; é a chave "Instanced draws" do app.
- **Caminho novo: ajustes da Unreal por nome.** O host acha `TAutoConsoleVariable` na `main` (`packer/ue_cvar.py`) e escreve o valor (`hle_uecvar.c`: ponteiro em +0x10, cópia do jogo e depois a do render). No DB 2.0.76 (UE 5.1.1) `r.Streaming.PoolSize` está em main+0x9aee6e0 e o host sobe de 500/600 para 1000 MB.
  O driver roda no mesmo processo e pode fazer o mesmo com outros nomes, em qualquer jogo da Unreal. Falta saber quais: não chutar.
- **Paradas do DB fora da luta (27,8 s, 30,1 s, 30,8 s, 70,6 s, 72,2 s, 72,6 s, 76,0 s: 315 a 634 ms):** `RenderThread 0` ocupada, 0 pipeline, quase 0 colocação e envio. `DM_HITCH_DUMP=200:20` (diagnóstico do próprio host, até 24 paradas, uma leitura de cada) diz onde ela está. Vai em "Extra environment", sem build.

## 235 DARK (P175, P176, P177): menus, piscada ao sair da partida, sombra mais preta

- **Menu do FC:** o nosso `DM_VK_PREWARM_MAX=1024` cortava a lista (1244 a 1293 chaves; 441 das 1024 inúteis): as mais novas nunca eram preparadas em nenhuma run. 64 pipelines dentro de quadros na 234 = 4,5 s. Agora 4096.
- **P176 (todo jogo):** estoque de pares buffer + memória AHB dedicada nos tamanhos que se repetem, feito por thread própria (`mc7-pools`); até 48 MiB, zero com menos de 1200 MiB livres. `MC7_POOL_STOCK=0` desliga.
- **P177:** a leitura de `/proc/self/maps` antes de cada mapa (0,65 ms) nunca recusou nada: depois de 64 certas, 1 em 32.
- DB, 1024 colocações: alocação 1955 ms, proteções 545, cópia 708, mapas 1041. Esperado cerca de 60 % a menos (conta, não medido). O DB usa o caminho AHB dedicado (`X7`), não o mremap.
- **Piscada:** `level.vert`: `own_.z` virou um caminho de 5 quadros (0 partida, 1 menu); nível preso acima de 1 desce devagar. Teste `leaves` (P235): salto da tela inteira 8,7 -> 2,0 de 255.
- **P175:** sombra de jogadores e trave 50 % mais escura, só nos 4 shaders do gramado (`95a95d7d`, `7bfafd11`, `24c5f6fa`, `7610bc91`; ladrilho 40x60 e 24). Luz fora da sombra igual ao bit. `MC7_FC_SHADOW_DARK`.
  Dois mapas: `105A005C` (jogadores e trave) e `105A005A` (estádio); fica o menor. Se ficar preta demais: 30.
- Sem alavanca achada: quadros de 370 a 690 ms do DB com a `RenderThread 0` ocupada; carga de GPU das cenas do FC.
- Detalhes: `PORTING/vendor-wrapper/MC7-235-DARK.md`.

## 234 SHADOW (P174, P150 e P148 de volta): trava do app desfeita; sombras no gramado

- **Na 233 o P174 nunca rodou:** nas duas runs o app prendia o vk-replay no cpu7 (chave ligada ou regra dele para janela fora da frente). DB com GPU e MHz iguais: preso 4 a 9 fps a menos (185 janelas x 299 livres).
  Agora `p174_unlock` desfaz tudo a cada 250 ms; a chave do app tanto faz. Não medido no aparelho.
- **Sombras:** a 212/213 não alcançou 1 dos 129 shaders que leem o mapa: `5eaf3662815ee289` (máscara da tela inteira; tamanho do mapa em inteiro, soma / 61). Com o mapa de 1536 ele seguia na grade de 1024: degraus de 0,24 na luz.
  Corrigido, mapa 2048 e contraste 1,4. `MC7_FC_SHADOW_SIZE=0`, `MC7_FC_SHADOW_EDGE=0` desligam. Se pesar na GPU: `MC7_FC_SHADOW_SIZE=1536`.
- Detalhes: `PORTING/vendor-wrapper/MC7-234-SHADOW.md`.

## 233 CORE (P174): núcleo mais rápido livre para o vk-replay, medido no aparelho
- "Use fast cores" do app (= "Fact Score" do usuário) PRENDE o vk-replay só no cpu7 e deixa o resto do processo entrar lá: na run da 231 (ligado) espera 10,2 ms nos slides e 5,5 nas cenas, contra 1,6 e 1,5
  (medianas de 98 e 1200 janelas sem ele). Poucas janelas ligadas (2 e 4). Não copiar a trava. O usuário vai desligar no app.
- P174 tira os OUTROS threads do cpu7 e deixa o vk-replay nos quatro; teste no aparelho 5 s sem / 10 com / 5 sem, fica se a espera dele + a do thread mais ocupado cair 1/12. `MC7_OWN_CORE=0`.
- 25 runs: 1 ms de espera do vk-replay ~ 0,9 ms de GPU parada; espera do vk-enc sem essa ligação.
- Shaders do DB não são públicos (issues igawa6/peanuts-native 92 e seedds/nxnative 714: dentro dos pacotes criptografados); só com `MC7_SHADER_DUMP=1` no aparelho.
- Detalhes: `PORTING/vendor-wrapper/MC7-233-CORE.md`.

## 232 SLIDES (P172): travadas do carregamento; HUD ainda sem causa

Pedido: "na tela laranja tá dando umas travas os slides, e o hud na parte de baixo tá piscando às vezes quando vai sumir". Detalhes em `PORTING/vendor-wrapper/MC7-232-SLIDES.md`.
Carregamento na 231: `vk-replay` trabalha 6 a 8 ms por quadro e espera núcleo 10 ms; GPU 13 a 14 ms; 31 fps. P172 abre os oito núcleos só enquanto essa espera dura e mede se compensou. `MC7_REPLAY_CORES=0` desliga.
Só testado aqui, não no aparelho. Não resolve paradas únicas de 0,3 a 0,8 s (180 texturas num quadro; páginas voltando da memória comprimida).
HUD: barras somem 1 a 3 quadros, voltam e apagam; acontece desde 23/12; não é P62/P69 (nada se desloca) nem 230/231. Causa em aberto. P173 anota os alvos de 8 bits criados na partida (até 40 linhas).
Ler no próximo log: `P172 vk-replay without a core`, `P173 picture`, e "waited for a core" nas janelas do carregamento.

**Dragon Ball: o que dá para otimizar (estudo de 26/12 sobre os logs da 198, 206, 221 e 228; nenhuma mudança feita).** Pedido: otimizar o DB inteiro, dos menus ao fim.
- Menus: 289 de 300 quadros no ritmo de 60; a média cai por paradas isoladas de 240 a 360 ms com a `RenderThread 0` do jogo ocupada, sem pipeline nova e quase sem trabalho de gravação. Carga e entrada da luta: 440 a 1050 ms, a mesma thread, mais 800 a 1000 faltas de página.
- Luta: limite da GPU, 17 a 25 ms. Passe principal 1280x720 (122 + 77) 5 a 6 ms, TAA `721151ec` 1,65 (3,2 antes da P131), `222c5c31` com `0b58fdee` 0,84.
- P172 não serve: nas 363 janelas dos três logs mais novos (206, 221, 228) só agiria em 1. P168 e P163 também não: `6ebe5aed`, `85574393` e `05b25b6e` têm no máximo 2 ciclos no malioc, e as constantes fixas já são grátis.
- Falta: os shaders de material do passe principal (temos 8 de 53, 25 % do custo medido; o maior, `1cf99bf8546ce9a9`, não). Pedir uma luta curta com `MC7_SHADER_DUMP=1`.

**231 no aparelho (26/12, 09:24):** partida 57 a 60 fps (GPU 13 a 14 ms), cenas 31 a 44; P171 aprendeu vermelho 0,83 e azul 0,36 a 0,37. Sem [RED], nenhum desenho pulado.
**Cenas:** não há trava de 30 (o host troca os três 30 por 60). Orçamento 29 ms de GPU: 3D 16,7, tela cheia 12,6; 2,69 M vértices contra 1,12 M na partida. Baixar a resolução não resolve. Com os núcleos grandes a 2500 MHz
ou menos a partida fica em 45 fps, a 3250 MHz em 58,5; causa do limite não provada. O usuário não quer Termux nem Wild Boost.

## 231 PITCH (P171): gramado igual em jogo, cenas e replays

Pedido: "o gramado como tá diferente" e "identificar as cores automático". Eu tinha dito que a imagem da 230 não tinha defeito; estava errado. Medido nos vídeos: o jogo dá ao mesmo gramado luz
de 0,06 a 0,33 e azul de 0,31 a 0,48 do verde conforme a câmera; o driver igualava a luz, mas 10 % mais escura nas cenas (`MC7_FC_SCENE`) e não tocava na cor. Agora aprende a cor do gramado
no jogo da própria partida e leva cenas e replays até ela. Detalhes em `PORTING/vendor-wrapper/MC7-231-PITCH.md`. `MC7_FC_SAME=0` desliga. O estado por picture passou de 64 para 80 bytes (`P106_EACH`).

**Tela em 120 Hz: resolvido no aparelho (26/12, 08:06 a 08:12).** Caiu a 60 Hz aos 41,9 °C de pele; `settings put system thermal_limit_refresh_rate 120` por ADB devolveu os 120 e segurou até 44,3 °C,
fim do jogo. O contador do host confirma (quadros de 3 atualizações até o fim). Script simples: `mc7-120hz-v4.sh` (entregue, fora do repositório).

## 230 no aparelho (26/12, 07:48, 515 s, 3 vídeos): nítida; o calor corta Hz e fps
P170 em uso (`blend 1, factors 6 7`), mais de 4000 imagens de cena sem o desfoque; nos vídeos os jogadores ficam sem o halo. Ganho de fps nas cenas não aparece na medida (500-800 desenhos: 29,1 ms x 26,4 na 228 e 30,8 na 229, planos diferentes).
P106: 9 linhas novas "too light", 7 a 20 imagens após o corte, até 0,07 por uns 0,15 s; uma delas (07:55:40) é a dissolvência do próprio jogo no vídeo 182176 a 1:20. Não se vê a olho. Os clarões dos vídeos são as vinhetas de La Liga.
Quem baixa o painel: voto `PRIORITY_THERMAL_LIMIT_REFRESH_RATE` (0; 60) do sistema, posto às 07:42:42 a 40,4 C, retirado quando o jogo fecha. Próximo teste: `mc7-120hz-v3.sh` (tenta `thermal_limit_refresh_rate` primeiro). O README do Enki013/hyperosunfcker diz que ADB não vence essa regra e que é preciso root; não testado aqui.
Calor x mesma partida (380 a 470 desenhos, 371 trechos de 5 s de 24 partidas): headroom até 0,45 = 16,4 ms / 49 fps; 0,50-0,55 = 17,3 / 46; 0,55-0,60 (43,5 a 45 C) = 21,0 / 38; 0,60-0,65 = 25,3 / 36. COMPARAR BUILDS SÓ COM HEADROOM PARECIDO.

## Painel 120 -> 60 Hz: é temperatura (26/12, teste do usuário no Termux com ADB)
`mc7-hz.txt`: cai a 40,4 C de pele, faixa pedida (0; 60), Android "thermal 0", ajustes `miui/user/peak_refresh_rate` em 120 o tempo todo; `min_refresh_rate` continua null depois de gravado. O pedido `com.xiaomi.joyose.OVERRIDE_GAME_FRESHRATE` a cada 15 s NÃO segura. Voltou a 120 por cerca de 50 s a 41,6 C (não se sabe se o jogo estava na frente).
Nos logs do host a linha `pace ... panel N Hz` fica velha (só lida no começo): NÃO usar. Usar `on-screen for 1 / 2 / 3 / 4+`: a 60 Hz não há 1 nem 3. Assim medido em cerca de 50 partidas de FC, a queda que fica vem quase sempre com headroom 0,43-0,49 (40 a 42 C, limite severo 57 C); partida que começa quente cai antes. Trechos de menu a 60 fps firmes parecem 60 Hz nessa conta e não são.
Próximo teste: `mc7-120hz-v2.sh` (entregue ao usuário) compara os ajustes do sistema antes e depois da queda, tenta `thermal_limit_refresh_rate` e `is_smart_fps`, devolve tudo ao parar.

## 118.40.230 — FC: cenas e replays sem o desfoque de câmera (P170), luz direto no lugar após o corte
Pedido (229, 06:58): "o hz caiu pra 60", imagem do replay péssima, jogo de luz quando o replay entrou, gramado certo?
229 no aparelho: P169 achou e aplicou (`GlobalLodScale 1 -> 0.7`), sem ganho: GPU 22,5 x 27,5 ms (300-500 desenhos, planos diferentes) e 30,8 x 27,9 (500-800) contra a 228; partida 15,8 x 15,9. RETIRADO, não refazer. Base 228.
Mapa lido da lista (campos vivos, nunca testados): `FifaTransformSpaceSettings.PlayerLodPercentageScale=1`, `GameRenderSettings.EdgeModelLodScale=1`, `CinematicManagerSettings.DofQuality=1`, `FifaRenderingSettings.CircularDofQualityOverride=1`, `EnableSubsteppingDuringReplay=1`. O código da busca está no commit c3e5456.
Foto: faixa borrada em volta de cada jogador e das cabeças contra o céu = profundidade de campo. Cadeia, em 17/17 quadros de cena e 0/45 de partida (49 logs): cópia 1920x1080 `7b5f4966`, cópia 960x540 `7b5f4966`, `76a789a5` (horizontal, 5 pontos), `bde858fa` (vertical), `1e258193` mistura por cima. Dump: 545e9a21, cab3ce98, e2c4983d, 9d5931f5.
P170 (`mc7_p170_dof.h`, `MC7_FC_DOF=1` devolve): a mistura não é desenhada; os dois borrões e a cópia de meia tela só são pulados enquanto a mistura está sendo pulada (250 ms) e só no tamanho exato da metade. A cópia de tela inteira fica (o resto do quadro lê dela). Cerca de 1 ms de 25 a 30; medido nos perfis, não com a build.
Luz: no vídeo o gramado fica em 96-97 do começo ao fim; o clarão é a vinheta branca de La Liga (do jogo). No log, P106 ficou acima do pedido 1 a 4 imagens após o corte (0,994/0,944/0,920/0,907 x 0,855). `EARLY` em `level.vert`: até 4 imagens após o corte desce de uma vez; o alvo não mudou; fora de transições (idade 0).
60 Hz: refresh 8,329 -> 8,31 ms perto do quadro 8400, headroom 0,43. É do aparelho, o driver não segura (120 e `DM_VK_FRAME_RATE` já testados).
NÃO PROVADO: que o blend é o esperado no aparelho (o log diz), o ganho de fps, o aspecto do fundo nítido.

## 118.40.229 — FC: detalhe das malhas pelo ajuste do próprio Frostbite (P169)
Pedido: pesquisar em sites como subir o fps das cenas. Opção "Dynamic resolution" não aparece para o usuário; bateria não é assunto.
Pesquisa: (1) FC 27 no Switch é um jogo de 30 fps, sem modo desempenho; 60 vem de patch. (2) Patch do FPSLocker para a mesma versão (PR #1641, BID 731AE9FEAA0C8856): o regulador de resolução dinâmica mira 33,3 ms. NÃO usar: baixaria a resolução. (3) MaliPeanutGPT #38, mesmo aparelho, driver do sistema, 1.0x: mediana 58,5 fps, GPU 13,8 ms em 15 min, faixa de 400 a 600 desenhos pior janela 33,1 fps; não diz modo do console nem cenas. (4) Em PC os relatos de cena a meia taxa citam "Cutscene Quality"; no Switch não há esse menu. gbatemp, forums.ea.com e docs.veniceunleashed.net não abrem daqui.
P169 (`mc7_p169_detail.h`, `MC7_FC_LOD`, 70): `MeshSettings.GlobalLodScale` achado por nome, tipo conferido contra `MaxSimFps`. Uma busca (71 ms num módulo de 240 MB aqui) na criação do dispositivo, em thread própria, depois uma leitura por segundo.
NÃO PROVADO: se a classe existe no FC com esse nome, se jogadores e torcida obedecem, o sentido (menor = menos detalhe, como nos Frostbite antigos).
Ler no próximo log: `P169 detail of the meshes: found|<motivo>`, `GlobalLodScale A -> B`, e as linhas `P169 has <Classe>: campo=valor` (aos 60 s): é o mapa para o próximo passo (sombra, corte, qualidade). Depois de lido, tirar a lista.
Se não obedecer: não insistir no mesmo campo; escolher pela lista.

## 228 no aparelho (22:15 DB, 22:23 FC): por que as cenas param em 30
Usuário: melhor versão, base agora. P167 e P168 em uso (128+ shaders de pixel), sem device lost.
1. Não há trava de fps no jogo nem no host: o FC pede intervalo 2 (30) no início e o host ignora (`interval mode display`, teto 60). As cenas dão 24 a 40 fps e seguem a GPU (cenas: mediana 27,9 ms de GPU, 31,3 fps).
2. O aparelho troca o painel de 120 para 60 Hz ao esquentar. Assinatura: ciclo medido 8,329 ms (120) contra 16,619 (60), que a linha `panel up to frame` divide por dois e mostra como 8,31 ms / 120,34 Hz. Depois da troca somem os quadros de 3 atualizações (40 fps): só 60 ou 30. Mais de 30 partidas, margem térmica 0,43 a 0,57, quase sempre ~0,47. Nesta: ~quadro 4800 no FC, ~13000 no DB.
3. Pedir 120 Hz na janela NÃO segura: na partida das 14:36 a janela pedia 120 e o Android informou 60,17 Hz. `DM_VK_FRAME_RATE=0` (176) também não. Não refazer.
4. O fps médio quase não muda com a troca (mesma faixa de GPU: 31,6 contra 31,4 nas cenas; 48,0 contra 45,8 na partida); o que muda é a fluidez.
P168: escalação 36,3 ms (40,2 na 226; 35 a 40 nas anteriores), cenas de 500 a 800 desenhos 27,9 (30,8 na 226). São tomadas diferentes, poucas janelas: ganho não provado.

## 118.40.228 — FC: shaders de pixel leem luzes, sombras e torcida em linhas (P168)
Pedido: "Vamos tirar então essa limitação da GPU".
Achado: nos shaders pesados o limite é a unidade de memória. No malioc cada leitura custa 1 ciclo, traga 1 ou 4 valores (buffer de texels: 2); as constantes fixas até 128 palavras são grátis. As 33 a 100 leituras de endereço variável (ficha de ~40 números por luz) eram quase tudo: `4b43f301` 104 -> 1 sem elas.
P168 (`mc7_p168_pixel_rows.h`, `MC7_FC_ROWS`): `p154_rows` nos shaders de pixel de 4000 palavras ou mais, depois da P163. Na 215 tinha sido descartado só na conta, antes da P163; nunca foi ao aparelho. 298 shaders: 6468 -> 4828 ciclos de leitura, nenhum pior.
Conta, não medida: ~8 % do custo das cenas acima do piso (37 % do custo está em chaves sem par no dump, contadas como zero).
Tentado e deixado de fora: ler a linha inteira no primeiro bloco (4228 -> 4207, lê antes do que o jogo pede); reconhecer `(x >> 2) * 4` como x (nada). As 18 leituras de `fp_s0` presentes em todos são constantes do desenho além dos 128 registradores: perto do mínimo. Limpezas e cópias fora do passe principal: 0,5 a 1 ms ao todo.
Prova: `check_p168.py` confere cada endereço antes e depois (170 shaders, 109 872, 0 errados; acusa erro proposital). ATENÇÃO: o teste de desenho (`samex`) não entra nos laços de luz; sozinho não prova nada sobre eles.
Ler no próximo log: `P168 rows: N pixel shaders`; GPU das cenas contra 21,5 / 40,2 / 30,8 ms (226, quadros 2648, 2730, 3996) e a partida contra 16 ms. Primeira partida recompila ~170 shaders. Se não render, dizer e não insistir.

## 118.40.227 — FC: cores da torcida trocadas (P167)
226 no aparelho (21:22, 48 s de partida, 2 fotos): torcida em verde-limão, rosa e azul ao acaso; "nada de ganho de fps".
Causa: o espelho P47 ligou a tabela 16384x16 de **4 bytes** (cores de pessoas e cartões) a um endereço que não é o dela (`search 7` e `search 17`, 1 endereço cada, 0 da própria cópia da GPU) e passou a desenhar o que a GPU grava ali. Em 59 registros desde a 173 só nesse ela foi ligada. Controle: 17:37 (219), mesma abertura, 897 envios sem ligar, mosaico certo; outras com 919 a 4239 envios também sem ligar. É loteria da posição na memória: não veio da 226.
P167: `MC7_TM_FOUR=0` no FC (posto junto do P162); `mc7_tm_cimg` não segue imagem de 4 bytes por texel. `CROWD227-four.patch`: o CI desfaz 227, 216, 201, 164 nessa ordem. Teste `test_tbuf_four.c` (1 mostra o defeito, 0 a correção). Os testes travados usam R32_SFLOAT de 4 bytes: por isso é variável e não regra fixa.
Ver no próximo log: `P167 crowd: image 16384x16 (4-byte texels, VkFormat N)`; `images mapped` 3 a 4, nenhuma de 4 bytes. Se a torcida errar de novo, olhar a segunda tabela 16384x16 de 8 bytes.
FPS na 226: partida 50 fps (GPU 16 ms); cenas GPU 21 a 40 ms, 16 a 40 fps, igual às anteriores. Na abertura há quadros de 100 a 290 ms com até 5009 faltas de página e replay 14 ms por quadro à espera de núcleo: memória e CPU, além da GPU.

## 118.40.226 — FC: volta ao padrão normal (sai a P166)
Pedido (225 no aparelho, 20:56): "Volte ao normal... não adiantou nada. Alguma coisa tá travando o FPS nas cenas e no replay". `mc7_vendor_hal.c` = 224 com versão nova; P166, `MC7_FC_SCENE_SHADE` e testes retirados.
225 medida: cenas 25 a 41 ms de GPU, 24 a 38 fps. A conta de 20 a 25 % estava errada. A mesma cerimônia (1000 a 1100 desenhos) custa 27 a 33 ms de GPU desde a 191.
**Regra do usuário: "nunca repita as mesmas coisas que já foi testado."** Para cenas/replays já testado, não refazer: P151 (torcida mais grossa), P163 além do que está, P166 (cor em 2 x 2), P154 além das linhas, P155, meia precisão, sombras P148/P150, quadros gerados, resolução, relógio/ADPF, `DM_VK_PRESENT_PREWAIT` (0 já é o padrão), segunda fila P117/P123.
Causa, pelos perfis das 16:28 e 17:10 (219; 51 e 83 quadros): cenas 2,6 a 2,8 milhões de vértices por quadro, partida 1,0 a 1,1; GPU = 16 ms + 2,8 a 2,9 ms por milhão (r2 0,58 e 0,51), cerca de metade da diferença cena/partida. Partes: torcida (`c35f44bf`) 1,7 a 2,5 ms por quadro em medição separada, jogador desenhado em pré-passe, sombra e passe principal. É regressão, não prova.
Relógio: o último passe de tela cheia (`6c1b0704`/`ab2b6579`, 1920x1080 c0:37) leva 1,36 ms em cena e em partida (não é o relógio que cai nas cenas); a partir do quadro 31201 leva 1,80 (GPU ~25 % mais lenta com o aparelho quente). Serve de termômetro nos próximos perfis.
Intervalo menos GPU nas cenas: 4 a 5 ms em todas as versões. Desde `PREWAIT=0`, `vkQueuePresentKHR` segura a fila 23 a 27 ms (antes 9 a 11) sem mudar o fps.
`dc9d5ca9` no passe de sombra: o mesmo com e sem pixel shader difere só ~0,4 ms por quadro; não vale.

## 118.40.225 — FC: cenas e replays com a cor calculada em blocos de 2 x 2 (P166)
Pedido (depois da 224, sem log novo): "Otimiza também as cenas e replays, quero ganho garantido, mesmo que use o padrão das texturas apenas nas cenas e replays". O 720p e os 30 fps da partida das 20:25 foram escolha do usuário no painel, não são defeito.
P166 (`mc7_p166_scene_shade.h`, `MC7_FC_SCENE_SHADE` 0/1/2, padrão 2): `VK_KHR_fragment_shading_rate` nos pixel shaders de 4000 palavras ou mais (190 de 230 no dump), só no passe colorido das cenas (P101, no mesmo quadro) e até 8 quadros depois. Contorno, profundidade e tamanho da imagem ficam em 1080p. Partida: 1 x 1.
Fora: torcida (a P151 da 213 só fez isso nela: não rendeu, 28,9 -> 29,7 ms, e ficou desfocada) e os 40 shaders que descartam pixel por conta própria (o passe das cenas é EQUAL sobre o pré-passe; bloco descartado vira buraco). Entre eles `f3c0793a` e `461619b8`, ~8 % das cenas.
Conta, não medida: 22 quadros de cena dos perfis da 218/219 têm 79 % no passe principal; os shaders pegos com chave conhecida somam ~45 %. Mesma partida em 720p x 1080p: ~19,5 x ~25 ms. Espera-se 20 a 25 % menos GPU nas cenas.
O sinal de cena da P101 está certo: nos 80 quadros da 219, os sem pré-passe são partida (16 a 19 ms), os com pré-passe são cenas (20 a 36).
O estado dinâmico novo muda os pipelines grandes: compilam de novo na primeira partida.
Ler no próximo log: `P166 players, pitch and stadium ...: on`, `P166 N pipelines`; GPU busy das cenas contra 24 a 26 ms a 1080p. Se reclamarem de borrado: `MC7_FC_SCENE_SHADE=1`. Se não render nada, retirar (como a P151).
Testes: `test_p166.sh` (driver de mentira; o Vulkan de software não tem a extensão). Não testado em aparelho.

## 118.40.224 — FC: a proteção da exposição volta (defeito da P163, 222 e 223)
Partida do FC na 223 (20:25): "algumas imagens e cenas, replays não estão certas. A iluminação, cor". Sem foto.
Defeito nosso: a P163 reescrevia também os três shaders da exposição (`ab543bf09715a930`, `00784bd07a9ca2bf`, `15891cd642177a6f`). `fc169_target` os reconhece pelas palavras exatas e deixou de reconhecer: as linhas `FC169 half exposure guard`, nas duas partidas da 221, somem na 223. Valor acima de 65504 vira infinito numa tabela 256x1 que o jogo guarda de um quadro para o outro.
No log: a luz medida saltou até 7,16 dentro de uma tomada (221: 2,15 e 3,02); gramado do jogo 0,17 -> 0,238 por 50 s com a mesma medição (6,7), volta quando a imagem é refeita (volta a 1080p); `P147 ... 0.59`. Combina com o defeito, não é prova.
Correção: `p163_wanted`, só módulos de 4000 palavras ou mais. Os 8 menores davam 2 de 2254 ciclos. Teste em `test_p163.c`.
Conferido aqui: 567 shaders do dump, tudo que reconhece módulo depois da P163 (hold, FC169, NonUniform, trunc, dual): só esses três perdiam algo. 171 shaders desenhados com valores extremos (0, 1e12, 1e-7): 16,1 milhões de valores, nenhum diferente.
REGRA: passo novo que muda palavras de um shader -> rodar antes os reconhecedores do que vem depois, e comparar os TIPOS de linha do log com os da versão anterior.
Na mesma partida, pelo painel do app: modo portátil (720p) de 1:40 a 5:04 e limite de 30 fps de 4:12 a ~7:15. Não comparar imagem nem FPS com as da 221 nesses trechos.
Ler no próximo log: três linhas `FC169 half exposure guard`; `P163 ... the big ones`; `P159 exposure ... by up to`.

## 118.40.223 — Dragon Ball: pools fora do arquivo (P164), núcleo livre para a `vk-enc` (P165)
Partida do DB na 221 (19:32, 22 min), aparelho quente desde o início (margem 0,66; núcleos 1,0 a 1,5 GHz). Luta ~40 fps nos 2 primeiros minutos, 27 a 35 depois, 18 a 25 a partir do minuto 13 (GPU de 23 para 40 a 50 ms com os mesmos desenhos = calor).
Aos 17,5 min o usuário ligou os quadros gerados do app: "display backpressure", espera da imagem 30 a 50 ms; GPU 26 ms e só 23 fps. Recomendar desligado.
P164 (`mc7_p92_db_defaults`): `DM_MEM_FILEBACK=0` no DB. 1451 pools de shader copiados para um arquivo (~8 ms cada, ~11 s na thread do jogo por estimativa de 22 amostras, 660 no 1º minuto) e 4 MiB no arquivo no fim. `MC7_DB_FILEBACK_KINDS=shader` volta. Com pouca RAM e o "RAM saver" do app: só os pools grandes de textura.
P165 (`mc7_p165_enc_cores.h`): `vk-enc` trabalhava 6 a 7 ms por quadro e esperava núcleo 7 a 8 (2,5 com o aparelho frio). Espera >= 90 % do trabalho por 10 s -> seis turnos de 5 s (rápidos / todos), fica com o que for 10 % melhor por 3 min. `MC7_ENC_CORES=0` desliga. Todos os jogos da 0.2.2 em diante.
Os quadros de 150 a 200 ms com milhares de "major faults" não são desses pools (sem colocação de pool neles): memória voltando do swap. Não resolvido.
P163 testada nos 20 shaders do DB que temos: no máximo -5 % em um (721151ec); não usada lá. Faltam os pixel shaders pesados do DB: pedir `MC7_SHADER_DUMP=1` e `MC7_GPU_PROF=600` numa partida curta.
Ler no próximo log: `P92 DB: ... fileback=none (P164`, nenhuma linha "file-backed pools", `P165 vk-enc waited`, "encoder ... waited for a core" no pace cost. Só testado aqui, não no aparelho.

## 118.40.222 — shaders pesados mais leves, mesma imagem (P163)
221 no aparelho (18:48 e 19:08): luz aprovada ("Iluminação tá boa"), NÃO MEXER MAIS. P160 confirmada (espera nas devoluções 1971 -> 9 ms). Sobra o FPS de cenas e replays: GPU 25 ms, 33 fps.
P163 (`mc7_p163_lean.h`, `mc7_p163_optimize`): `render_scale[]` do `support_buffer` (membro no byte 192) vale sempre 1,0 sem `DM_RES_SCALE` (`vka_bind.c`); vira constante e o SPIRV-Tools tira o resto. Roda por último, depois de P138/P140/P40. 178 de 298 pixel shaders mudam; 10 a 15 % menos GPU nas cenas por conta (malioc), não medido. `MC7_FC_LEAN=0` desliga; desliga sozinho com `DM_RES_SCALE` diferente de 1.
Guardado em `cache/mc7-p163-v1` do app; trocar `P163_KEPT` sempre que o resultado mudar. Tirar também o `NoContraction` renderia só mais ~4 % das contas (não das leituras) e muda arredondamento: ficou de fora.
Sessão longa (19:08, 22 min): mesma jogada vai de 14 para 26 ms de GPU e 60 para 30 fps; margem de calor 0,28 -> 0,68, núcleos em 1,2 GHz. É o aparelho se protegendo; comparar versões só no mesmo minuto da sessão.
Ler no próximo log: `P163 FC's pixel shaders: without the resolution scale`, `P163 lean: N pixel shaders, M of them as kept`; GPU busy das cenas contra 24,6 ms (18:48, primeiros 3 minutos).

## 118.40.221 — cenas e replays mais suaves (P161), P160 ligada de verdade, quadros mais regulares (P162)
220 no aparelho (18:02, com o extra `DM_VK_PRESENT_PREWAIT=0`): P159 em uso (34 cortes; saltos medidos 22, entregues 11). ERRO da 220: `DM_VK_DEFER_FREE` ficou "unset" porque o setenv estava no bloco `p1_reviewed_host`, e a 0.2.3 não passa por ali: 92 travadas com espera, 3,7 s. A reserva do endereço funcionou ("keeps a pool's range reserved"). Agora em `p59_gpu_prof` (todo host, todo jogo); `test_p162_env.sh` roda essas linhas. Regra: ajuste novo só vale com a linha do log e o teste do ponto onde é chamado.
P162: `DM_VK_PRESENT_PREWAIT=0` medido (219 sem x 220 com): fps igual (49,6/49,3 partida; 33,5/33,4 cenas), p95 do quadro 31,9 -> 23,4 ms na partida e 48,0 -> 35,9 nas cenas. Padrão só no FC; `=1` volta. São duas partidas diferentes.
P161 (pedido: cenas e replays "um pinguinho mais fracos", reflexo do sol): `SCENE` 90 % (`MC7_FC_SCENE`, 60 a 110, 0 = como a partida) e até 12 % a menos no topo do que não é gramado (`MC7_FC_SOFT`, 0 a 20; com a pele nunca passa de 20 %). Só com os dois níveis do compute; a partida sai bit a bit igual no teste. `level.z` = quanto é cena.
Ler no próximo log: `P160 pools the game gives back: DM_VK_DEFER_FREE=1`, `P161`, `P162`; no do app `DM_VK_DEFER_FREE=1:` e `waited for give-backs`.

## Preparo da 221 — quais shaders pesam nas cenas
Perfil `GPUPROF_SPLIT` da 219 (17:10, 80 quadros): 88 % do custo acima do piso está no passe principal (1920x1080, cor 122, D32, ~295 desenhos); 11 pixel shaders somam 70 %. Só 15 dos 80 quadros têm pré-passe de profundidade.
Chave do host -> hash do dump, achado alinhando a ordem do prewarm (host) com `pipelines.txt` (driver) e exigindo que cada par exista nos dois lados; igual com três larguras de janela:
`52b2e035`=`8d81d5aa` 10,1 %; `70d3eb46`=`f3c0793a` 8,3 %; `b31c5905`=`4b43f301` 6,2 %; `37b63099`=`2599da99` 4,0 %; `c07e20de`=`b430be65` 4,0 %; `56934a3e`=`461619b8` 3,9 %.
Pares em aberto (qual é qual): `30cc6b91` 6,7 % e `7311f57e` 4,0 % = {`1807d19f`, `3866222f`}; `e29cdd44` 6,7 % e `63fc67f3` 1,6 % = {`25847b9f`, `f74fd169`}. Sem par provado: `aae31b52` 9,4 % (um desenho por quadro), interface `cfa9e861` 6,1 %.
No Termux (teste 2, `t3/r2.txt`) o que o driver faz hoje NÃO muda esses: jogo 0,39 a 1,06 ms, driver igual a ±4 % (medida única). Os 14 % da soma vêm de outros shaders.
Pelo compilador da ARM, os 10 têm 64 registradores (metade das threads) e 7 derramam na pilha (16 a 144 bytes). Oito são da mesma família: 2 a 3 laços de luz, 74 a 150 ifs. É por aí: menos valores vivos nos laços; medir no Termux com repetição antes de pôr na build.

## 118.40.220 — luz parada quando as placas mudam (P159) e devolução de memória sem esperar a GPU (P160)
219-CUT no aparelho (17:10 e 17:37, 4 vídeos): o clarão de 3 quadros nos cortes sumiu. Sobrou a luz que sobe/desce DENTRO da tomada: o jogo mede a tela inteira, com as placas de publicidade (vídeo 5a051a51 aos 33,5 s e 22,1 s).
P159: módulo `mean.comp -DSTEADY` no lugar do da P97 (só ele, comparação exata); a exposição continua a do jogo, muda só a medida entregue. Corte = correlação dos blocos < 0,45 e < 40 % parados, ou > 55 % mudaram muito. `MC7_FC_STEADY=0` desliga. `P95_MAGIC` não muda (o módulo não vai para a biblioteca).
P160: o endereço de um pool devolvido fica reservado (PROT_NONE), o que permite `DM_VK_DEFER_FREE=1` do próprio app (sem espera pela GPU); `dm-giveback` com nice -8. `MC7_POOL_ROOM=0` desliga. Nenhuma cerca é forjada.
Ler no próximo log: `P159 FC exposure: what the game measures holds still`, `P159 exposure: in N pictures`, `P160 memory the game gives back`; no log do app: `the driver keeps a pool's range reserved after vkFreeMemory`, `DM_VK_DEFER_FREE=1`, e `waited for give-backs` nos [longframe] (antes 46 em 142 s, 1690 ms).
Aberto: quadros de ~30 ms a cada 5 a 14 no jogo (thread de apresentação esperando na fila); `DM_VK_PRESENT_PREWAIT=0` nunca foi medido no aparelho. FPS de cenas: GPU 22 a 31 ms, sem ganho nesta versão.

## 118.40.219 — a luz no corte volta a ser a do jogo (P156 desligada)
218-WHITE2 no aparelho (15:33 e 16:28, com vídeo). Defeito real no vídeo: jogo -> cena, 3 quadros ~3x claros demais; começo da fusão cena -> jogo, 3 quadros a ~0,3 da luz, inclusive a imagem antiga congelada. Em ~120 cortes de vídeos anteriores à 217 não existe.
Causa: a exposição do jogo são dois números (o da cena e `c3[4].x`); a 174 só gravou o primeiro, que atrasa; o segundo compensa. A P156 desfazia a compensação (limite de e^1, o resto vazava). Não voltar a mexer na exposição no HDR sem gravar os DOIS números quadro a quadro.
P156 agora só com `MC7_FC_EYE=1`. P158 (brancos no sol) fica, sem ler memória. `P95_MAGIC` novo.
Detectores usados: vídeo -> luz por quadro com a curva P145 desfeita, comparando os 3 primeiros quadros após o corte com 0,3 s depois.
Ler no próximo log: `P156 FC exposure: the game's own`, `P158 FC whites` (6 "in place"), `P147 a pitch far too bright` (deve sumir nas fusões).
Perfil `gpu prof split` da 218: cenas 29 ms acima do piso (mediana de 38 quadros); maiores: `aae31b52` 1 desenho 3,7 ms, `52b2e035` 3,0, `70d3eb46` 2,4, `30cc6b91` 1,9, `b31c5905` 1,7, interface `cfa9e861` 1,6. Falta ligar as chaves aos arquivos do dump.

## 118.40.218 — sem quadros gerados, erro da 217 na abertura, brancos no sol (P158), teste no Termux
217 no aparelho (14:36): P157 (ZeroFG) custou 9 a 14 ms por quadro, não 4 a 10; quadros do jogo com a mesma carga de GPU: 47,6 -> 36,4 / 35,4 -> 24,1 / 29,7 -> 21,2. O painel caiu para 60 Hz e sobraram ~200 MB a menos. Removido a pedido do usuário; não tentar de novo.
Erro da P156: aprendeu a "partida" em 49 quadros da tela de carregamento (exposição -5,63) e clareou a abertura inteira. Agora só tomada de 90 quadros conta como partida e as outras câmeras só podem descer (45 % do que têm a mais). Piso da exposição lido do jogo (-8,03).
P158 (`mc7_p156_eye.h`, `MC7_FC_WHITE` 0 a 80, padrão 40): nos mesmos 6 shaders, a cor acima do gramado é segurada antes da tabela do jogo: gramado 99,8 %, camisa no sol 66 %. Aparência na tela NÃO vista.
`PORTING/termux-bench`: mede os shaders de pixel do dump na GPU real; pacote gerado fora do repositório (nunca commitar shaders do jogo).
Ler no próximo log: `P156 exposure` (play deve ficar perto de "by the game" na partida), `P158`, fps nas mesmas cargas de GPU.

## 118.40.217 — exposição sem atraso no HDR (P156), quadros gerados só em cenas e replays (P157)
216 no aparelho: usuário ainda vê luz errada e fps ruim nas cenas; pediu para só mandar build com os dois tratados.
Causa da luz, nos dados do próprio aparelho (log do host da 174, 680 quadros seguidos): o jogo lê a medida 2 a 3 quadros depois. Após um corte até 3 quadros com a exposição da cena anterior (até 11x), 6 a 10 para sair do escuro; dentro da cena 148 saltos > 0,1. As correções P103–P153 agiam na imagem pronta, tarde demais.
P156 (`mc7_p156_eye.h`, `test_p97/mean.comp -DEYE`, `MC7_FC_EYE`): `tile` guarda a exposição do quadro, `mean` decide a certa no mesmo quadro, os 6 shaders de pixel luz->imagem multiplicam pela razão. Estado: 1088 bytes depois dos slots do P106. Na partida termina na exposição do jogo (visual da 214). Simulado nos 680 quadros: 0 saltos, máximo 0,05. `P95_MAGIC` mudou (biblioteca refeita uma vez).
P157 (`mc7_p157_scene_frames.h`, `MC7_FC_GEN`): chama `nxhost_framegen_*` do host pelo nome. Cena/replay `set(1,2,0,50)`, partida/menu `set(1,2,40,50)` (nenhum gerado acima de 40). Não ligar/desligar entre cenas (refaz a cadeia, ~200 ms). Respeita a escolha feita no app. Custo por quadro gerado na G720 NÃO medido (estimado 5 a 7 ms); os quadros do jogo não aumentam, caem 2 a 5 por segundo nas cenas.
Ler no próximo log: `P156 exposure` (saltos do jogo e mostrados), `P156 FC exposure without` (3 de computação + até 6 de pixel), `P157`, e no log do host `frame generation: first ... generated frame(s)` e o tempo da GPU nas cenas.
Testes: `test_p156_run.c` (lavapipe, 17 cenas), `test_p157_scene_frames.c` (host de mentira). Não testado em aparelho.

## 118.40.216 — shaders de vértice com um só "se", mesa da torcida, clarão após o corte
215 no aparelho (12:40), com o dump de todos os shaders (269 de vértice, 298 de pixel). Usuário: um bug de luz (sem print), torcida com falhas; pediu para otimizar todos os shaders.
P155 (`mc7_p155_one_if.h`, `MC7_FC_ONE_IF`): o host escreve cada instrução condicional do console como um "se" próprio (até mais de cem por shader, quase todos a mesma pergunta). O shader é lido como grafo e reescrito com um if/else por pergunta grande. Só vértice do FC com 40 "se" ou mais, com buffers, sem laços nem gravações; o que não é entendido fica como veio. Nenhuma leitura é feita que o original não faça (o jogo lê fora dos buffers).
Medido: 181 de 269 mudam; malioc em 168 deles, caminho mais longo 6873 -> 5518 ciclos (-20 %), aritmética -17 %, derrame 5494 -> 140 bytes; o mais pesado 82 -> 45; um (`fc117fbb45dee924`) uns 8 % pior. Igual bit a bit em 271 500 rodadas com números inventados. Com menos de 40 "se" não ganha (3 a 7 % pior).
P154 agora só linhas (sem o `p140_join` inteiro) e, em computação, só shaders com 60 acessos ou mais em linhas (os dois dos ossos). Os outros ficam como o host os fez.
Pixel: P140 e P138 já fizeram a parte grande (soma dos limites 17549 -> 8140 no dump). Consultas de tamanho: nada a ganhar. O que resta são os laços de luz e as constantes do jogo.
Torcida: no log da 215 a segunda tabela de 16384x16 (8 bytes), feita 67 ms antes da primeira, recebeu como palpite a memória da primeira e, com 6 envios em 5 min, nunca foi conferida. Mesmo defeito da 199/200 por outro caminho. `mc7_tm_spoken`: memória que uma imagem viva provou ser sua não vira palpite para imagem mais velha que o último envio da dona; busca de novo após 1 s. O log prova a ligação errada, não que seja exatamente a falha vista.
Luz: depois de um corte a exposição do próprio jogo ainda muda por 2 a 4 quadros e o nível fechava só metade por quadro (1,087 -> 1,000 -> 0,953). `level.vert`: mesma imagem, mais clara por igual (seis partes na mesma proporção, 5 % ou mais) = exposição, o nível vai junto no mesmo quadro; para cima só nos 8 quadros após o corte. Dissolver, faixa e fade continuam como na 214.
Os quadros quase brancos 0,1 a 0,5 s depois de carregamentos longos são as transições do próprio jogo: não mexer.
Ler no próximo log: `P155 one if` (shaders, "se" antes e depois), `P106 too light inside a shot` (deve ser raro), `P154 geometry`, GPU ms nas mesmas cenas.
Testes: `test_p155.c` (interpretador próprio), `test_p154.c`, `test_tbuf_twins.c` modos `l` e `r`, `settles()` em `test_p103_lvp.c`. Não testado em aparelho.

## 239 STRIPES: P131 e P176 desligadas por padrão

- Listras/quadriculado no fundo da arena do Torneio de Artes Marciais (DB): sumiram no aparelho com `MC7_DB_GATHER=0` e `MC7_POOL_STOCK=0` juntas. 239 = essa combinação sem digitar nada. Qual das duas era, não se sabe.
- `MC7_DB_GATHER=1` religa a P131; `MC7_POOL_STOCK=48` religa a P176. Não religar por padrão sem a causa achada.
- O usuário não quer mais testar com "Extra environment": entregar a solução pronta no driver.
- Aberto: torcida do DB piscando (também com as duas desligadas; não visto nos vídeos); FPS baixo na arena com plateia (GPU 34 a 43 ms). As medições de 47 a 50 fps eram em arenas sem plateia: não comparar com esta.
- FC na 238: 50,8 fps de mediana em jogo (450 a 800 draws), entre os melhores das versões anteriores (234: 53,6; 235: 52,6).

## 241 TURBO60: AFBC, ADPF proporcional, latência sem pre-wait, sombra 1536 e luz pós-wipe

Base: `mali/mc7-240-arena` (`97df6109`: P179 UBO/vértices do DB, faixa estreita de gramado do FC, P180 cópias da torcida, P181 trim sob pressão). P131, P176 e P178 seguem desligadas por padrão.
- **P182 (AFBC e RAM saver no FC 0.2.2+):** `DM_VK_UBWC=0` não é mais forçado em hosts `0.2.2+` (mantém AFBC nos alvos 1080p enquanto o host `DM_VK_VIEW_RELIST=1` trata só a textura cruzada; `MC7_FC_MUTABLE=1` volta ao antigo). Fileback de shader-pool no FC 0.2.2+ fica só para aparelhos <= 9 GiB ou com < 2560 MiB livres (ou `MC7_RAM_SAVER=1`).
- **P183 (ADPF proporcional / temperatura):** `DM_VK_ADPF_SPAN=0`, `DM_VK_GPU_FLOOR=0` e `DM_VK_GPU_FLOOR_ADPF=0` por padrão (evita trava de clock/tensão pelo span de 2 estágios em 60 fps). `DM_VK_ENC_SPIN=8` e `PN_LOCK_SPIN=20`. `MC7_POWER_PROFILE=performance` ou `MC7_GPU_FLOOR=1` religam o piso máximo.
- **P184 (latência):** `DM_VK_PRESENT_PREWAIT=0` para todos os jogos em `0.2.2+` (`MC7_PRESENT_PREWAIT=1` volta à espera na CPU).
- **Sombra 1536:** `P150_SIZE` de 2048 para 1536 (-44% pixels/PCF; `5eaf3662815ee289` já consulta `textureSize`; `MC7_FC_SHADOW_SIZE=2048` volta).
- **Iluminação FC (`level.vert` / `mc7_p106_spv.h`):** `reveal` agora cobre volta do wipe ao jogo ao vivo (`livePlay`, bit 1 ou 0) e reduz também boost > 1,0 dos jogadores/arquibancada; cortes médios (`CUT < far < SNAP`, `e.x > 0.12`) após tomada estável descem no quadro 0.
- **241 no aparelho (`042857`, 7901 quadros, Peanuts `0.2.3` `cd676cc6d68d`):** calor e 120 Hz resolvidos (`thermal 0`, `headroom 0.37->0.44`, 0 cortes de clock térmico, 120,07 Hz até o fim, 0 saltos de luz na partida em 294 cortes). Gargalos medidos no log: (1) `DM_VK_ADPF_SPAN=0` deixou os núcleos Cortex-A725 presos em `1800 MHz` (`policy4`) e `1000-1800 MHz` (`policy7`) mesmo a 38-53 fps; (2) `UBWC_RAWVIEW` do `0.2.3` (workaround de Turnip a7xx) pôs `VK_IMAGE_COMPRESSION_DISABLED_EXT` nos 8 alvos `1920x1080` (`VkFormat 122` e `37`), desligando o AFBC da Mali; (3) `DM_COOP=auto` ocioso offline forçou `acquire pacer 16.667 ms (fallback: local play)` em vez da grade medida de 2 refreshes (`16.658 ms` em 120,07 Hz); (4) `DM_VK_PSO_ASYNC=0` travou o quadro por `384,4 / 123,6 / 97,4 ms` em variantes de `static vertex input`; (5) `DM_VK_CHUNK=512` gerou 4-6 `part submits` disputando `V.qmu` com `vkQueuePresentKHR` (`lock 6,8 ms`, esperas de `36-58 ms` no encoder); (6) `DM_VK_REUP_SAME=0` e `DM_VK_UB_INC=0` reenviaram `4,0-12,0 MB/quadro` (`texture prepare 3,5-4,6 ms`); (7) `Job0`/`Job1`/`Job2` presos em 4 núcleos (`0xf0`) — e em 3 núcleos (`0x70`) durante os testes perdidos da `P174` — causaram paradas de `429-1119 ms` em condvar com 4 núcleos Cortex-A725 (`0x0f`) ociosos.

## 242 PACE60: clock sob demanda (span 26 ms), AFBC real 1080p, frame-pacing na grade de 120 Hz, PSO assíncrono seguro, 1 submit/quadro, REUP_SAME e 8 núcleos para Jobs

- **P185 (ADPF span de 2 estágios com alvo 26 ms, sem piso fixo de GPU):** `DM_VK_ADPF_SPAN=100` com `DM_VK_GPU_FLOOR_PERIOD=26` e `DM_VK_GPU_FLOOR=0` / `DM_VK_GPU_FLOOR_ADPF=0`. Em 60 fps limpos (span 21-25 ms < 26 ms) mantém tensão baixa e 120 Hz frios; em cortes, slides, transições, cenas e replays (> 26 ms) sobe os Cortex-A725 para 2,8-3,25 GHz na hora. `PN_LOCK_SPIN=50` restaurado; `DM_NUP_CACHE_MB=24` em <= 9 GiB.
- **P186 (AFBC real nos alvos 1080p do FC):** `p173_create_image` remove `VK_IMAGE_COMPRESSION_DISABLED_EXT` encadeado após `VkImageFormatListCreateInfo` em imagens 2D `OPTIMAL` do FC (`MC7_AFBC_RAWVIEW=0` desliga), mantendo toda a `pViewFormats` para o próprio driver ARM validar AFBC.
- **P187 (frame-pacing cravado na grade de 120 Hz offline):** quando `DM_COOP=auto` está sem sala/descoberta/join ativos, define `DM_COOP=0` antes de `nnMain`, liberando `acquire pacer` na grade medida do painel (`2 refreshes = 16,658 ms`) sem afetar Link Play quando usado (`MC7_COOP=1` mantém o nó ocioso).
- **P188-P190 (pipeline, fila e uploads no FC `0.2.2+`):** mantém `DM_VK_PSO_ASYNC=2` + `DM_VK_PSO_SLOTS=2` (no `0.2.2+` `vka_psosync.h` já compila alvos pequenos/escritas de forma síncrona e consulta o cache antes), sobe `DM_VK_CHUNK=2048` (elimina `part submits` no meio do quadro disputando `V.qmu`), e liga `DM_VK_REUP_SAME=1`, `DM_VK_UB_INC=1` e `DM_VK_IMG_GPU_ONCE=1` (`DM_VK_IMG_DEAD` segue desligado).
- **P191 (8 núcleos Cortex-A725 para `Job0`/`Job1`/`Job2` e helpers):** `p114_choice` mantém `0x100a Job0`..`Job2`, `vk-upload`, `vk-pso*`, `vk-prewarm` e `dm-giveback` em `0xff` (todos os 8 Cortex-A725) enquanto `vk-replay`, `vk-enc` e `main` ficam prioritários em `0xf0`; desativa os ensaios de 3 núcleos da `P174` no FC por padrão (`MC7_OWN_CORE=1` religa) mantendo `p174_unlock` ativo a cada 250 ms.
- Não testado em aparelho.

