# 118.40.189-FC-REPLAY-ID9

Sobre a 188.

- FC 27, piscada clara em cenas e replays (relato do usuário na 188): defeito da 188. O nível de luz só andava 0,007 por quadro dentro da cena, e o corte de câmera era reconhecido por uma média só, que perdia metade ou mais dos cortes. Nesses casos a imagem ficava clara demais e descia aos poucos.
- Agora diferença pequena (o tremor) é ignorada e diferença grande é corrigida na hora. O corte é visto em seis partes da imagem.
- A luz de cena/replay (`MC7_FC_SCENE`) entra no corte; no meio de uma cena, entra em 45 imagens.
- Simulado nos 15 vídeos do usuário (54826 imagens): mais de 10 % clara demais, 385 na 188 e 0 na 189; tremor do gramado, 0,32 % na 188 e 0,17 % na 189.
- De fábrica: `MC7_FC_LEVEL` 73 e `MC7_FC_SCENE` 74 (escolha do usuário).
- Resolução, menus, torcida e Sparking! ZERO: iguais à 188.

Não testado em aparelho.
