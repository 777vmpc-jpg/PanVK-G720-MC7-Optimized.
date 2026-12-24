# 118.40.193-OVERLAP-ID9

Sobre a 192. FC 27 e Sparking! ZERO. Resolução, luz e torcida: iguais à 192.

- **Correção da 192:** o agrupamento de cópias (P110) desligava sozinho no aparelho: o Android pergunta ao driver por todos os comandos que existem, e um que ele não conhecia (`vkCmdSetEvent2`) desligava tudo. Agora um comando desconhecido só fecha o grupo antes de rodar. O teste pergunta por todos os 311 comandos.
- **P111, passes sobrepostos:** entre um passe e o próximo o Peanuts manda a GPU parar até o fim do anterior, até para preparar a geometria. Agora só esperam os estágios que podem ler a imagem do passe anterior (pixels, compute, cópias); se a geometria for ler uma dessas imagens, a espera inteira volta. São 17 a 24 passes por quadro no FC e ~50 no Sparking! ZERO. `MC7_OVERLAP=0` desliga.
- **P112, imagem final do FC:** o último filtro calculava contraste e correção para daltônicos mesmo desligados nas opções. Desligados, são pulados; ligados, imagem idêntica bit a bit. `MC7_FC_PIC=0` desliga.
- **P113, núcleos:** o driver prendia as duas threads por onde passa todo quadro (`vk-replay` e `vk-enc`) em dois núcleos cada. No Sparking! ZERO elas esperavam 4 a 6 ms por quadro por um núcleo. Agora podem usar qualquer um dos núcleos rápidos. `MC7_CORES=0` volta ao de antes.
- **Sparking! ZERO:** a GPU recebe a primeira parte do quadro depois de 128 desenhos, não 256 (`DM_VK_CHUNK`).

No log, para conferir:

- `P110 N uploads and image copies ... in N groups` (não pode aparecer `P110 off`);
- `P111 passes whose pixels ...`, a cada 30 s;
- `P112 ...`; `P113 threads ...`, a cada 30 s: as threads que mais usam CPU, quanto esperam e em que núcleo;
- `P103 shader ...`: os shaders mais caros dos dois jogos, para estudar.

Não testado em aparelho.
