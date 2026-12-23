# 118.40.191-STALLS-ID9

Sobre a 190. Travadas do Sparking! ZERO e do FC 27. Imagem, luz, torcida e resolução: iguais à 190.

- **P108, a maior travada do Sparking! ZERO:** antes de criar cada imagem o Peanuts pergunta se a memória dela está vazia (`mem_any_mapped`, `vka_tex.c`), 8 bytes por vez em memória sem cache, ~300 ns cada, até três vezes seguidas. No log da 190 foram 16,3 s parados (5 imagens 3,6 s; 180 imagens 4,1 s); no FC, 2,6 s. O driver acha essa função na memória pelo código exato e troca só o laço por uma busca de 64 bytes por vez, dividida entre 4 threads. A resposta é a mesma.
- Só troca se a função aparecer uma única vez, palavra por palavra (host `b208b0cc8ca4`). Senão não mexe em nada e o log diz. `MC7_HOST_SCAN=0` desliga.
- **P109:** quando nada chega à GPU por 90 ms, uma linha no log diz quais threads trabalhavam ou estavam presas, e onde. É para as travadas de 150 a 670 ms ainda sem causa. `MC7_STALL_LOG=0` desliga.
- Sparking! ZERO: tempo de GPU por passe em um quadro a cada 2400 (~1 por minuto; esse quadro atrasa). `MC7_GPU_PROF=0` desliga.

No log, para conferir:

- `P108 host scan: replaced (...)` no início;
- `P108 guest memory, us for 16 KiB ...` uma vez;
- `P108 host scan: N storages looked through (...) in N ms` a cada 30 s.

O que continua limitando:

- Sparking! ZERO na luta: GPU, 21 a 25 ms por quadro a 1280x720.
- FC 27: GPU, ~17 ms na partida; 26 a 39 ms em cenas, replays e escanteios.

Não testado em aparelho.
