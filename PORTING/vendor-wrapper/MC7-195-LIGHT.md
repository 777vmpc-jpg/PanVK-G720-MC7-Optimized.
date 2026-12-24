# 118.40.195-LIGHT-ID9

Sobre a 194. Resolução e torcida: iguais à 193. Sparking! ZERO: igual à 194.

- **FC 27, luz do próprio jogo:** o vídeo indicado pelo usuário é o mesmo Peanuts Native, a mesma partida e o mesmo estádio, sem ajuste de luz. Nas cenas de perto ele tem brilho médio 90 e tons claros 219 (de 255); a 193 tinha 65 e 151; a 176, última sem as curvas do driver, 94 e 229. Agora saem todas: medição no gramado, curva nos brancos, nível por imagem e os tons escuros da 194, que foram um erro (deixaram partes escuras demais e aumentavam as piscadas). Ficam as correções da exposição e do histograma no Mali, que são defeito e não gosto.
- `MC7_FC_LIGHT=1` traz de volta a luz da 193, com `MC7_FC_LEVEL`, `MC7_FC_SCENE`, `MC7_FC_HILIGHT`, `MC7_FC_REPLAY` e `MC7_FC_DIM`. Sem ele, essas chaves não fazem nada.
- **Núcleos (P114):** a 194 olhava a máscara da thread principal, que já tinha os 8 núcleos, e desligava. No aparelho o Android deixou abrir de 4 para 8. Agora as threads leves usam os outros quatro; `vk-replay` e `vk-enc` ficam nos rápidos. `MC7_FREE_CORES=0` desliga.
- **FC sem medições em partida:** as amostras e o quadro medido desenho a desenho, que davam um tranco, ficam só no Sparking! ZERO.

No log, para conferir:

- `P103 FC light: the game's own` e `P97 FC exposure: as metered`; não pode aparecer `P106`;
- `P114 cores: ... the light threads get the wider mask` e, a cada 30 s, quantas mudaram;
- `P117 window copy: ms between frames ...`: qual jeito ficou, depois de ~80 s de partida.

Não testado em aparelho.
