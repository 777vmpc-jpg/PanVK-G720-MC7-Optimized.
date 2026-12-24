# 118.40.194-CORES-ID9

Sobre a 193. FC 27 e Sparking! ZERO. Resolução e torcida: iguais à 193.

- **P103, luz do FC nas cenas, replays e closes:** comparada com quadros de vídeos públicos do jogo de verdade. O brilho médio já era o mesmo e os brancos já eram mais fracos; o que estava errado eram os tons escuros, claros demais (um véu). A mesma camisa, no sol: azul 37 a 42 aqui, 22 a 26 no aparelho de verdade; preto 20 a 24 contra 3 a 11. Agora os tons escuros dessas câmeras descem, sem mexer na cor, e `MC7_FC_SCENE` vai de 74 para 70. A partida fica como estava. `MC7_FC_SHADOW=0` desliga os tons escuros; de 0 a 100 regula.
- **P117, cópia para a tela numa fila própria:** no FC a cópia final esperava atrás do quadro seguinte e a apresentação segurava a fila da GPU de 6 a 8 ms; a GPU ficava ~2 ms por quadro sem trabalho. Com duas filas no aparelho, a cópia passa na frente. Com uma só, testa a espera do Peanuts dos dois jeitos. `MC7_PRESENT_QUEUE=0` desliga; se o jogo não abrir duas vezes seguidas com ela, a terceira abre sem.
- **P116, testes automáticos em partida:** o driver alterna dois jeitos em 8 turnos de 10 s, mede os quadros e fica com o mais rápido: a fila da cópia (FC e Sparking! ZERO) e a espera curta da thread de gravação (Sparking! ZERO). `MC7_TRY=0` e `MC7_PRESENT_TRY=0` desligam.
- **P114, núcleos:** todas as threads do jogo estavam nos núcleos 4 a 7. O driver verifica se o Android deixa usar os outros e, se deixar, põe neles as threads leves. `MC7_FREE_CORES=0` desliga.
- **P115, medição:** onde a thread de gravação do Sparking! ZERO gasta tempo, função por função, em amostras. `MC7_SAMPLE=0` desliga.
- **Correções da 193:** a lista de shaders do Sparking! ZERO não saía (o driver só aceitava o pacote do FC); o log cortava linhas longas.

No log, para conferir:

- `P103 host's last step ... their dark tones deeper since 194: 100 %`;
- `P117 ...`: quantas filas o aparelho tem, atraso da cópia, e no fim do teste qual jeito ficou;
- `P114 ...`, `P115 ...`, `P116 ...`.

Partida ou luta de 4 a 5 minutos para os testes terminarem; durante eles pode haver diferença de FPS de 10 em 10 s.

Não testado em aparelho.
