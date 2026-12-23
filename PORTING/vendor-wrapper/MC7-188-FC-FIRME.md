# 118.40.188-FC-FIRME-ID9

Sobre a 187 (leva junto a correção de texturas do Sparking! ZERO).

- FC 27, gramado piscando de leve: o nível de luz (P106) era medido do zero a cada quadro em 576 pontos, e listras, jogadores e linhas passando por eles mudavam a luz em 1,1 a 1,6 % de um quadro para outro (vídeos do usuário). Agora são 1296 pontos e o nível é mantido dentro da cena; no corte, muda na hora. Simulado nos mesmos vídeos: 0,03 a 0,06 %.
- `MC7_FC_LEVEL` = 70 de fábrica (40 a 160; 0 desliga). Não precisa mais estar no Extra.
- `MC7_FC_SCENE` = 80 de fábrica: luz de replays, cenas e closes, em % do nível do jogo (40 a 130; 100 = igual ao jogo). Menor = mais escuro.
- Sem os recursos `bufferDeviceAddress` e `fragmentStoresAndAtomics`, o nível é medido a cada quadro, como antes.
- Resolução, menus, torcida e Sparking! ZERO: iguais à 187.

Não testado em aparelho.
