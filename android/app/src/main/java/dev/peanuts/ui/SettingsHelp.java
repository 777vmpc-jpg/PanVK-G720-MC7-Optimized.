package dev.peanuts.ui;

import java.util.Collections;
import java.util.HashMap;
import java.util.Map;

/**
 * What each row of Settings does and its app default, for the bottom screen's explanation of the row the focus is on (SettingsPage, BottomPanel's
 * explanation page). Keyed by the row's title as Settings builds it (SettingsSections has the same titles). The default is the words the row's value
 * shows on a fresh install; null for a row that opens a page or does something (Rescan, Share log), and for a default that depends on the device.
 * Plain Java, no Android: peanuts/tests/test_settings_explain.py runs SettingsHelpJvmTest on it.
 */
public final class SettingsHelp {
    private SettingsHelp() {}

    /** A row's explanation and its default (null: none to name) */
    public static final class Help {
        public final String text, deflt;
        Help(String text, String deflt) { this.text = text; this.deflt = deflt; }
    }

    private static final Map<String, Help> ALL;

    private static void put(Map<String, Help> m, String title, String text, String deflt) { m.put(title, new Help(text, deflt)); }

    static {
        Map<String, Help> m = new HashMap<>();
        // Library
        put(m, "Pasta de jogos", "A folder the app looks in for your games: NSP, NSZ, XCI and XCZ files, .nup files and dump folders. Everything inside shows on Home. Open it to remove it from the list; its files stay where they are.", null);
        put(m, "Pasta de atualização e DLC", "A folder with game updates and DLC as NSP or NSZ files, matched to their games by title ID. Open it to remove it from the list; its files stay where they are.", null);
        put(m, "Pasta de preparação", "Onde as novas preparações são gravadas, no celular ou no cartão SD. A primeira pasta é o padrão, e a página do jogo pode escolher outra.", null);
        put(m, "Imagens de frontend", "A pasta onde seu frontend, como ES-DE ou Cocoon, guarda as capas e imagens que baixou. Cada jogo pega capa e banner dali, e Opções do jogo › Imagens ainda pode escolher outras. O app só lê a pasta.", null);
        put(m, "Pasta de frontend", "Uma pasta para frontends como o Cocoon. Cada jogo pronto ganha aqui um arquivinho com o nome dele, que o inicia. O app mantém os arquivos atualizados e só mexe nos dele. Abra para desligar.", null);
        put(m, "Adicionar pasta", "Adiciona uma pasta com jogos, com atualizações e DLC, para preparações, com as imagens do seu frontend, ou para um frontend: pergunta o que tem nela e depois abre o seletor de pastas. Adicione várias seguidas, no celular e no cartão SD.", null);
        put(m, "Pastas", "As pastas de um jogo: onde ficam os arquivos, o pack e os saves. Com mais de um jogo, pergunta qual primeiro.", null);
        put(m, "Procurar de novo", "Lê as pastas de novo, para jogos que você adicionou ou removeu com o app aberto.", null);
        put(m, "Carregar NSP / XCI direto", "Prepara e roda arquivos NSP e XCI sem compressão direto, sem criar cópia .nup. Economiza gigabytes, mas os arquivos originais precisam ficar onde estão e suas keys precisam estar no app a cada início. Arquivos NSZ e XCZ continuam sendo importados para .nup.", "Off");
        put(m, "Free up space", "Apaga o dump original de um jogo já preparado. O jogo continua rodando pela preparação. Guarde o original enquanto puder vir uma atualização: a atualização precisa dele.", null);
        put(m, "Armazenamento", "Encontra sobras e arquivos antigos que o app não precisa mais e remove os que você marcar. Saves nunca aparecem na lista.", null);
        put(m, "Jogado", "O tempo que você jogou cada jogo neste app, contado só com o jogo rodando. O tempo de cada jogo está na página dele e no card da segunda tela.", null);
        put(m, "Só carregando", "A new build starts only while the phone charges. A build that runs goes on when the phone is unplugged; the next one waits for the charger.", "Off");
        put(m, "Durante a noite", "New builds start only from 23:00 to 7:00. A build that runs at 7:00 goes on; the next one waits for the night. On Android 14 and newer it asks once for Alarms & reminders, so the builds start on time.", "Off");
        // Console
        put(m, "Keys", "O prod.keys do seu console. O app precisa dele para ler dentro de arquivos NSP e XCI e para preparar um jogo. Ele fica dentro do app.", null);
        put(m, "Firmware", "O firmware do seu console, de uma pasta ou de um .zip. O app pega dele as fontes e as partes de Mii. Use a mesma versão das suas keys.", null);
        put(m, "Time of day", "O relógio que o jogo vê a partir do próximo início.", "O relógio do celular");
        // Graphics
        put(m, "GPU driver", "O driver Vulkan em que os jogos rodam: o do próprio celular, ou um que você instalou. Cada jogo pode ter o seu.", "System");
        put(m, "Console mode", "No dock desenha como numa TV, até 1080p. Portátil desenha como na tela do próprio Switch, até 720p, que é mais leve. Sem definir, cada jogo usa o próprio modo.", "O de cada jogo");
        put(m, "Resolução", "O tamanho em que os jogos com opção própria desenham.", "Celular 1080p");
        put(m, "Resolution scale", "Desenha a imagem do jogo num múltiplo do tamanho que o jogo pede. Acima de 1x é mais nítido e exige mais da GPU, abaixo de 1x é mais leve. A partir do próximo início.", "1x");
        put(m, "Upscaler", "Como a imagem do jogo é ampliada para a tela. FSR e SGSR também deixam mais nítido, os filtros simples só ampliam.", "SGSR 1");
        put(m, "FSR sharpness", "O quanto o FSR deixa a imagem nítida. Maior é mais definido e pode mostrar bordas duras.", "Default");
        put(m, "CRT filter", "Desenha a imagem como uma TV de tubo: linhas de varredura e, nos visuais CRT, máscara de grade e vinheta, também curvada. Um jogo pode ter o próprio, e o menu rápido muda ao vivo.", "Off");
        put(m, "Filtro CRT na tela de baixo", "Draws the same CRT filter look on a game's companion screen on the bottom screen too, live. Android 13 and later; not on the companion beside the game.", "Off");
        put(m, "Resolução dinâmica", "Deixa o jogo desenhar menor numa cena pesada, para segurar o FPS.", "40%");
        put(m, "Frame rate cap", "O FPS máximo dos jogos. Um limite menor economiza bateria e deixa o aparelho mais frio.", "60 fps");
        put(m, "Frame generation", "Desenha quadros entre os do jogo, para movimento mais suave com um pouco mais de atraso nos comandos. Precisa do Lossless.dll.", "Off");
        put(m, "Usar núcleos rápidos", "Mantém as threads mais ocupadas do jogo fora dos núcleos pequenos do processador. Mais rápido, e um pouco mais quente.", "Off");
        put(m, "Overlay", "Mostra o FPS e outros valores por cima do jogo. Toque na linha para escolher o que aparece.", "On");
        // Controls
        put(m, "Mapeamento de botões", "Qual botão do seu controle aperta qual botão do Switch. Cada jogo pode ter o seu.", null);
        put(m, "On-screen controls", "Quando os controles na tela aparecem por cima do jogo.", "Auto");
        put(m, "Botão mostrar / ocultar", "O botãozinho no centro superior do jogo que oculta os controles na tela.", "On");
        put(m, "Controle: painel do jogo", "How a controller opens the in-game menus: pressed, the game menu; held, the quick menu. By touch, swipe in from the left edge for the game menu or from the right edge for the quick menu.", "Home, ou segure − e +");
        put(m, "Botão do menu rápido", "A button of your own that opens the quick menu in a game at once. Home (on the AYN Thor: Back) still opens the game menu, and held the quick menu.", "Não definido");
        put(m, "Vibração", "Deixa os jogos vibrarem o controle, ou o celular quando não houver controle.", "On");
        // Screens
        put(m, "Tela de baixo", "Num aparelho com segunda tela: o jogo selecionado, com Jogar e a página dele, enquanto você está no app. Desligado deixa essa tela para o Android.", "On");
        put(m, "Jogos sem companion", "O que a segunda tela mostra enquanto você joga um jogo sem companion: a tela do Android, as estatísticas ao vivo, ou a capa. A engrenagem da página de estatísticas escolhe o que aparece e as proteções de OLED.", "Estatísticas");
        put(m, "Trocar telas", "Inicia os jogos na outra tela e o companion nesta, para uma tela de cima encaixável. A partir do próximo início.", "Off");
        put(m, "Dual-screen companions", "Companions de duas telas são páginas feitas para um jogo que aparecem enquanto você joga, como mapa, itens ou estatísticas: numa segunda tela, ao lado do jogo ou pelo menu do jogo. Instale, atualize ou remova aqui, também de um arquivo .dsmod.zip sem internet.", null);
        put(m, "Companion ao lado do jogo", "On a device with one screen, while a controller is connected, the game and its companion share the screen: the game at the left or on top, the companion beside it. Arrange screens in the in-game menu moves and resizes them. Without a controller the touch controls need the whole screen, so the game keeps it.", "On");
        put(m, "Companion numa TV", "Enquanto você joga neste aparelho, uma TV ou monitor conectado por cabo ou sem fio mostra o companion do jogo. Com Jogar na TV o jogo vai para a TV, e o companion fica neste aparelho.", "Off");
        put(m, "TV e monitores", "O que uma TV ou monitor conectado mostra. Sistema deixa para o Android e o aparelho, como em qualquer app. Jogar na TV inicia o jogo em tela cheia lá, e a tela que ele deixou fica preta.", "System");
        put(m, "Screen rotation", "Se o jogo mantém a tela em paisagem ou gira com o celular.", "Paisagem");
        put(m, "Manter a tela ligada durante a preparação", "Mantém a tela ligada enquanto o Início mostra um jogo sendo preparado. Alguns celulares param o trabalho quando a tela apaga.", "On");
        // Users
        put(m, "Usuários", "Os usuários do console, cada um com seus saves, e com qual os jogos iniciam.", "Player");
        put(m, "Miis", "Crie seus próprios Miis. Jogos que pedem um Mii listam eles como do console.", null);
        put(m, "amiibo", "Deixa os jogos encontrarem seus amiibo no suporte do próprio Peanuts, sem boneco nem keys. Desligado, o jogo não encontra amiibo, como antes. A chave de amiibo nas Opções do jogo vem primeiro. A partir do próximo início.", "Off");
        put(m, "imagens de amiibo", "Turning this on downloads each amiibo's picture from AmiiboAPI on GitHub (raw.githubusercontent.com) when a page shows it, while amiibo is on, and keeps it on this device. Off, the app downloads nothing for amiibo and shows its own card.", "Off");
        // App
        put(m, "Home view", "How Home shows your games: Grid, Row, Compact, Carousel or Covers. The View button on Home switches it too; hold it to choose.", "Grade");
        put(m, "Vibração", "A vibração de toque do app. Sistema segue o Android, Desligado desliga a vibração do app.", "System");
        put(m, "Tema", "O visual do app: fundo e cores, nas duas telas. Os jogos não mudam.", "Classic");
        put(m, "Animações", "As animações do app e os fundos animados. Sistema segue o Android, Reduzido mantém só transições e progresso.", "System");
        put(m, "Sons", "Sons suaves a cada passo, escolha e Jogar, no app e nos menus do jogo. Mudo quando os sons de toque do Android estão desligados ou o celular está no silencioso.", "Off");
        put(m, "Pop-ups", "Mensagens curtas por cima do jogo, como quando a segunda tela some ou volta. Desligado não mostra nenhuma.", "On");
        put(m, "Posição dos avisos", "Onde os avisos aparecem. Em cima descem da borda superior, embaixo à esquerda e à direita entram por aquele lado. Vários se empilham, o mais novo perto da borda.", "Centro superior");
        put(m, "Tempo dos avisos", "Quanto tempo um aviso fica antes de sumir. Com o TalkBack ligado, pelo tempo que a acessibilidade do Android pedir.", "3 segundos");
        put(m, "Tamanho dos avisos", "O tamanho do texto dos avisos, e com ele o aviso.", "Normal");
        put(m, "Avisos ao mesmo tempo", "Quantos avisos aparecem ao mesmo tempo. Os outros esperam a vez.", "Até quatro");
        put(m, "Som dos avisos", "O som suave dos menus quando um aviso aparece. Só com Sons ligado.", "On");
        put(m, "Aba Mods", "As abas Cheats e Mods do menu rápido: os cheats e mods do jogo enquanto ele roda, cada aba quando o jogo tiver. A página Mods e Cheats de cada jogo pode ocultá-las.", "On");
        put(m, "Atualização do app", "Uma versão mais nova do app: o que ela traz, o download e a instalação. Jogos, preparações, saves, mods e configurações ficam.", null);
        put(m, "Check for updates", "Procura uma versão mais nova do app no GitHub.", null);
        put(m, "Atualizações beta", "Uma versão nova fica como pré-versão no GitHub por cerca de um dia antes de virar versão final. Ligado, o app já oferece nesse período, marcada como beta. Desligado, só versões finais, e uma beta oferecida some na hora. Uma beta instalada fica até a próxima atualização.", null);
        put(m, "Histórico de mudanças", "O que a versão do app que você tem trouxe. Vem das releases no GitHub uma vez e fica guardado, então aparece sem internet depois.", null);
        put(m, "Build kits", "O kit de preparação de um jogo tem a lista de shaders e as correções dele. O app baixa das releases no GitHub para preparar o jogo e guarda. Com ele pronto antes, a preparação começa na hora e funciona sem internet.", "Para meus jogos");
        put(m, "Mod kits", "Um kit de mods converte um mod inteiro, como o CTGP Deluxe, para a sua versão do jogo. O app traz kits de mods. Com downloads ligados, procura versões mais novas nas releases do GitHub, e um mod instalado só muda quando você atualiza em Mods e Cheats do jogo.", "Off");
        put(m, "Experiência Suave", "O jogo inicia e roda sem detalhes técnicos: um amendoim e a capa do jogo no lugar das linhas de log, e sem avisos de trabalho gráfico por cima do jogo. As partes aparecem abaixo enquanto estiver ligado. Os logs guardam todos os detalhes.", "Off");
        put(m, "Tela inicial", "Parte da Experiência Suave: a capa do jogo e um amendoim no lugar das linhas de log, até o jogo aparecer.", "On");
        put(m, "Aviso de preparação gráfica", "Parte da Experiência Suave: sem aviso enquanto o jogo prepara gráficos em segundo plano. Na primeira vez, partes da imagem podem faltar por um momento.", "On");
        put(m, "Aviso do driver gráfico", "Parte da Experiência Suave: sem aviso quando o driver gráfico deixou partes da imagem de fora.", "On");
        put(m, "Jogar com o som de outros apps", "Desligado, iniciar um jogo pausa música ou vídeo, como a maioria dos jogos faz. Ligado, continuam tocando junto do jogo, vídeo em picture-in-picture também, e uma ligação ainda pausa o som do jogo. A partir do próximo início.", "Off");
        // Help
        put(m, "Readiness check", "Verifica se este aparelho roda seus jogos: Android, memória, acesso aos arquivos, a GPU e o driver dela, e o que cada jogo precisa.", null);
        put(m, "Autoteste gráfico", "Desenha uma imagem de teste por alguns segundos, sem jogo, e diz se a GPU e o driver passaram.", null);
        put(m, "Questions and answers", "Respostas para dúvidas comuns e o que tentar quando algo falha. Abre o navegador.", null);
        put(m, "Share log", "Envia o log mais recente de um jogo ou de uma preparação, para relatar um bug.", null);
        // Developer
        put(m, "Avançado", "Todas as chaves que o host do app oferece, por área, com busca. Cada uma começa em Auto, que não grava nada.", "Auto");
        put(m, "Configurações de teste", "Mostra as opções de teste nas configurações do jogo: resolução avançada, Upscaler e Resolução dinâmica.", "Off");
        put(m, "ADB control (debug)", "Deixa comandos adb adicionarem jogos, iniciarem a preparação e instalarem drivers de GPU. Ligue só enquanto usar o adb.", "Off");
        put(m, "Visão de desenvolvedor", "Shows the messages only testers need, such as an unknown switch or an ignored adb command, and the in-game menu's tool words. Off, those messages go to the log only and the in-game menu says it in plain words. On for an app installed before this version, off for a new one.", null);
        ALL = Collections.unmodifiableMap(m);
    }

    /** The row's help, null for a row this table does not know */
    public static Help of(String title) { return title == null ? null : ALL.get(title); }

    /** Every title with help, for the test */
    static java.util.Set<String> titles() { return ALL.keySet(); }

    /** The line under a row's title on the explanation: its section, and for the game defaults whose a game can override, that they are for every game */
    public static String place(SettingsSections.Section s) {
        if (s == null) return "";
        return s.key.equals("graphics") || s.key.equals("controls") ? s.label + ", for every game" : s.label;
    }
}
