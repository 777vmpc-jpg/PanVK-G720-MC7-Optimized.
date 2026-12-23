# 118.40.190-FC-LAG-ID9

Sobre a 189. Só desempenho do FC 27; a luz é a mesma.

- **Defeito meu, da 185 à 189:** a medição de luz (P106) lia 1296 pontos em fila, num vértice só, com o resto da placa parado. Nos logs do host, o tempo do quadro além do trabalho de GPU do jogo era de 2,3 a 3,4 ms (173 a 180), 4,2 ms na 185 e 5,6 ms na 188, com a mesma carga (17 a 19 ms).
- Agora 108 invocações de um compute shader leem os pontos em paralelo, logo antes do último desenho. O vertex shader só repassa o nível e o pixel shader não grava nada.
- Luz igual: 120 imagens lado a lado com a 189, diferença máxima de 0,000004 no nível.
- O diagnóstico de GPU que prendia um quadro a cada 1200 ficou desligado (`MC7_GPU_PROF=1200` liga).
- `MC7_FC_LIGHT_CS=0`: medição como na 189, para comparar.
- No log: `P106 the light measured by a compute shader of its own: result 0`.

O que continua limitando:

- Partida: a GPU, 17 a 18,5 ms por quadro em 1080p; cenas e replays, 25 a 44 ms.
- Travadas de 100 a 600 ms em cortes de câmera: o host lê toda a memória de uma imagem nova, 8 bytes por vez e sem cache (`mem_any` em `vka_tex.c`), para saber se está vazia. Não há chave para isso; só muda no host.
- Travadas de 1 s ou mais: memória livre em 420 a 770 MiB, páginas voltando do swap.

Resolução, torcida, menus e Sparking! ZERO: iguais à 189.

Não testado em aparelho.
