# 118.40.192-UPLOADS-ID9

Sobre a 191. FC 27 e Sparking! ZERO. Imagem, luz, torcida e resolução: iguais à 191.

- **P110, envios de textura em grupo:** cada textura enviada à GPU custava até quatro esperas (três do driver, uma do host), ~3 ms por envio no log da 191, sem importar o tamanho. No Sparking! ZERO um só pedido com 1961 texturas pequenas levou mais de 6 s: o Peanuts deu a GPU por travada e **fechou o jogo**. Agora os envios que chegam em sequência são guardados e gravados juntos, com as mesmas esperas uma vez só para todos (até 512 por grupo).
- O mesmo para as cópias de textura para textura: num quadro do FC eram 125 seguidas, 4,4 ms dos 24,2 ms.
- Nada muda na imagem: dois itens que tocam os mesmos texels nunca ficam no mesmo grupo, e qualquer outro comando do jogo grava o grupo antes. As tabelas da torcida (imagens de 16384 de largura) ficam fora. `MC7_UP_GROUP=0` desliga.
- **Limite de GPU travada:** 20 s em vez de 6 s (`DM_VK_HANG_S`), para um carregamento pesado não fechar o jogo.
- Sparking! ZERO: tempo de GPU por passe em um quadro a cada 600 (esse quadro atrasa). `MC7_GPU_PROF=0` desliga.

No log, para conferir:

- `P110 texture uploads and image copies that follow one another ...` no início;
- `P110 N uploads and image copies (N of these) in N groups (largest N) ...` durante o jogo.

O que continua limitando: a GPU desenhando a própria cena. FC 27: ~18 a 20 ms na partida, 22 a 35 ms em cenas e replays (o passe principal da cena sozinho: 7 a 11 ms). Sparking! ZERO na luta: 21 a 25 ms.

Não testado em aparelho.
