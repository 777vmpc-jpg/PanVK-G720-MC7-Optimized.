package dev.peanuts.ui;

import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

/**
 * The ten sections of Settings (in place of one long page), as data: each section's label, icon,
 * line under its title and groups, and in each group the rows by their title as Settings builds them (upstream's MainActivity.buildSettings and
 * LibrarySettings.add), each with the Peanuts icon of its tile. SettingsPage puts the rows Settings built into these places. A row this table does not
 * know (upstream added one) goes to the section of the heading it was built under, in a group "Mais", so nothing is lost after an update.
 * Plain Java, no Android: peanuts/tests/test_settings_sections.py runs SettingsSectionsJvmTest on it.
 */
public final class SettingsSections {
    private SettingsSections() {}

    /** A row: its title as Settings builds it, and its tile's icon (a pi_* drawable's name) */
    public static final class Row {
        public final String title, icon;
        Row(String title, String icon) { this.title = title; this.icon = icon; }
    }

    /** A group of rows under its label, in one card */
    public static final class Group {
        public final String label;
        public final List<Row> rows;
        Group(String label, Row... rows) { this.label = label; this.rows = Collections.unmodifiableList(java.util.Arrays.asList(rows)); }
    }

    /** A section: a page of its own, an entry of the sidebar or the drawer */
    public static final class Section {
        public final String key, label, icon, line;
        public final List<Group> groups;
        Section(String key, String label, String icon, String line, Group... groups) {
            this.key = key; this.label = label; this.icon = icon; this.line = line;
            this.groups = Collections.unmodifiableList(java.util.Arrays.asList(groups));
        }
    }

    /** Where a row goes: its section and its group's label ("Mais" for a row the table does not know) */
    public static final class Place {
        public final Section section;
        public final String group;
        public final String icon;   // the tile's icon, null when the table does not know the row
        Place(Section s, String group, String icon) { section = s; this.group = group; this.icon = icon; }
        @Override public String toString() { return section.key + "/" + group; }
    }

    public static final String MORE = "Mais";
    private static final String DEFAULTS = "Para todos os jogos. As configurações de cada jogo vêm primeiro.";

    private static Row r(String title, String icon) { return new Row(title, icon); }

    public static final List<Section> ALL = Collections.unmodifiableList(java.util.Arrays.asList(
            new Section("library", "Biblioteca", "library", "Onde o app encontra seus jogos, o espaço que ocupam e o tempo que você jogou.",
                    new Group("Pastas", r("Pasta de jogos", "folder-games"), r("Pasta de atualização e DLC", "addons"), r("Pasta de preparação", "folder-build"), r("Imagens de frontend", "picture"), r("Pasta de frontend", "external"), r("Adicionar pasta", "add"),
                            r("Pastas", "folder"), r("Procurar de novo", "search")),
                    new Group("Preparações", r("Só carregando", "battery"), r("Durante a noite", "sleep")),
                    new Group("Espaço", r("Carregar NSP / XCI direto", "storage"), r("Free up space", "trash"), r("Armazenamento", "storage")),
                    new Group("Tempo de jogo", r("Jogado", "clock"))),
            new Section("console", "Console", "console", "O que os jogos encontram num console: as keys, o firmware e o relógio.",
                    new Group("Keys e firmware", r("Keys", "key"), r("Firmware", "firmware")),
                    new Group("Clock", r("Time of day", "clock"))),
            new Section("graphics", "Gráficos", "driver", DEFAULTS,
                    new Group("Driver", r("GPU driver", "driver")),
                    new Group("Imagem", r("Console mode", "docked"), r("Resolução", "resolution"), r("Resolution scale", "scale"), r("Upscaler", "upscale"),
                            r("FSR sharpness", "contrast"), r("CRT filter", "crt"), r("Filtro CRT na tela de baixo", "crt"), r("Resolução dinâmica", "dynamic")),
                    new Group("Velocidade", r("Frame rate cap", "gauge"), r("Frame generation", "frame-gen"), r("Usar núcleos rápidos", "cores"), r("Overlay", "list"))),
            new Section("controls", "Controls", "controller", DEFAULTS,
                    new Group("Botões", r("Mapeamento de botões", "buttons")),
                    new Group("Toque", r("On-screen controls", "touch-controls"), r("Botão mostrar / ocultar", "eye")),
                    new Group("Controle", r("Controle: painel do jogo", "controller"), r("Botão do menu rápido", "menu"), r("Vibração", "rumble"))),
            // Screens: a device without a second screen builds no row of Second screen (LibrarySettings), so the group is not there (ScreensCard names its rows)
            new Section("screens", "Telas", "companion", "O que cada tela mostra, onde fica o companion e quando a tela fica ligada.",
                    new Group("Second screen", r("Tela de baixo", "companion"), r("Jogos sem companion", "screens-cover"), r("Trocar telas", "swap-off")),
                    new Group("Companion", r("Companion ao lado do jogo", "beside"), r("Companion numa TV", "tv-companion"), r("Dual-screen companions", "companion")),
                    new Group("TV", r("TV e monitores", "tv")),
                    new Group("Display", r("Screen rotation", "screen-landscape"), r("Manter a tela ligada durante a preparação", "awake"))),
            new Section("users", "Usuários", "user", "Quem joga, e os Miis e amiibo que os jogos podem usar.",
                    new Group("Usuários", r("Usuários", "user")),
                    new Group("Miis", r("Miis", "mii")),
                    new Group("amiibo", r("amiibo", "amiibo"), r("imagens de amiibo", "amiibo"))),
            new Section("app", "App", "settings", "Visual e sensação do app, os avisos, o painel do jogo e as atualizações.",
                    new Group("Visual", r("Home view", "library"), r("Tema", "contrast")),
                    new Group("Sensação", r("Vibração", "haptics"), r("Animações", "motion"), r("Sons", "sound")),
                    new Group("Pop-ups", r("Pop-ups", "info"), r("Posição dos avisos", "aim"), r("Tempo dos avisos", "clock"), r("Tamanho dos avisos", "scale"),
                            r("Avisos ao mesmo tempo", "layers"), r("Som dos avisos", "sound")),
                    new Group("Painel do jogo", r("Aba Mods", "mods")),
                    new Group("Atualizações", r("Atualização do app", "download"), r("Check for updates", "update"), r("Histórico de mudanças", "log"), r("Atualizações beta", "update"), r("Build kits", "kit"), r("Mod kits", "kit")),
                    new Group("Extras", r("Experiência Suave", "peanut"), r("Tela inicial", "play"), r("Aviso de preparação gráfica", "hourglass"),
                            r("Aviso do driver gráfico", "driver"), r("Jogar com o som de outros apps", "audio"))),
            new Section("help", "Ajuda", "info", "Verificações deste aparelho, o log e respostas para dúvidas comuns.",
                    new Group("Verificações", r("Readiness check", "check"), r("Autoteste gráfico", "self-test")),
                    new Group("Dúvidas e logs", r("Questions and answers", "question"), r("Share log", "share"))),
            new Section("developer", "Desenvolvedor", "developer", "Para testes e adb. Deixe como está, a não ser que tenham pedido para mudar.",
                    new Group("Testes", r("Avançado", "settings"), r("Configurações de teste", "flask"), r("ADB control (debug)", "usb"), r("Visão de desenvolvedor", "terminal"))),
            new Section("about", "Sobre", "peanut", "O app, os jogos nele e as pessoas que o fizeram.")));

    /** What each section holds, in a few words: a tablet's tile of it (SettingsPage's hub) */
    private static final String[][] SUMMARY = {
            {"library", "Pastas de jogos, atualizações e DLC, preparações, espaço e tempo de jogo"}, {"console", "Keys, firmware e o relógio"},
            {"graphics", "Driver de GPU, imagem e velocidade"}, {"controls", "Botões, controles na tela e o controle"},
            {"screens", "As duas telas, o companion, uma TV, rotação, manter a tela ligada"}, {"users", "Usuários, Miis e amiibo"},
            {"app", "Visual do Início, tema, vibração, animações, sons, avisos, o painel do jogo, atualizações, Experiência Suave e som de outros apps"},
            {"help", "Verificação de compatibilidade, autoteste, log e respostas"}, {"developer", "Avançado, configurações de teste, adb e visão de desenvolvedor"},
            {"about", "O app, os jogos, créditos, licenças e Peanuts cracked"}};

    /** A section's few words of what it holds; its line when there are none. Screens' on a device without a second screen speaks of one screen */
    public static String summary(Section s, DeviceScreens.Kind kind) {
        if (s.key.equals("screens") && kind != DeviceScreens.Kind.TWO_SCREENS) return "O companion ao lado do jogo, uma TV, rotação, manter a tela ligada";
        for (String[] x : SUMMARY) if (x[0].equals(s.key)) return x[1];
        return s.line;
    }

    /** A section's icon on this device: Screens shows this kind of device (two screens, a phone, a tablet, a foldable, a handheld) */
    public static String icon(Section s, DeviceScreens.Kind kind) {
        return s.key.equals("screens") ? kind.icon : s.icon;
    }

    /**
     * The rows whose icon shows what they are set to now: the row's title, then pairs of how its value line starts (a whole word or more) and the icon
     * for it. A row with a switch has the pairs "on" and "off" instead. A value that starts otherwise (upstream changed its text) keeps the table's icon
     */
    static final String[][] BY_VALUE = {
            {"Tela de baixo", "On", "companion", "Off", "screens-android"},
            {"Jogos sem companion", "A capa do jogo", "screens-cover", "Estatísticas", "gauge", "Android's", "screens-android", "Precisa", "screens-android"},
            {"Trocar telas", "On", "swap-on", "Off", "swap-off"},
            {"Companion ao lado do jogo", "on", "beside", "off", "screen-landscape"},
            {"Companion numa TV", "on", "tv-companion", "off", "tv"},
            {"Screen rotation", "Automático", "screen-rotate", "Paisagem", "screen-landscape"},
            {"Manter a tela ligada durante a preparação", "on", "awake", "off", "sleep"},
            {"Console mode", "Docked", "docked", "Handheld", "console"},
            {"Botão mostrar / ocultar", "on", "eye", "off", "eye-off"}};

    /** Whether the row's icon follows its value (BY_VALUE) */
    public static boolean followsValue(String title) {
        for (String[] r : BY_VALUE) if (r[0].equals(title)) return true;
        return false;
    }

    /**
     * The icon of a row's tile as it is set now: from its value line, or from its switch (on: null when it has none); otherwise the table's icon (the
     * place's), null for a row the table does not know
     */
    public static String icon(Place p, String title, CharSequence value, Boolean on) {
        for (String[] r : BY_VALUE) {
            if (!r[0].equals(title)) continue;
            String now = on != null ? (on ? "on" : "off") : value == null ? "" : value.toString();
            for (int i = 1; i + 1 < r.length; i += 2) if (startsWord(now, r[i])) return r[i + 1];
        }
        return p == null ? null : p.icon;
    }

    private static boolean startsWord(String s, String start) {
        return s.startsWith(start) && (s.length() == start.length() || !Character.isLetter(s.charAt(start.length())));
    }

    /** Upstream's headings of the one long page, and the section their rows belong to now (for a row the table does not know, and for Ctl's old names) */
    private static final String[][] HEADINGS = {
            {"Biblioteca", "library"}, {"Atualizações", "app"}, {"Display", "screens"}, {"Controls", "controls"}, {"Performance and picture", "graphics"},
            {"Padrões do jogo", "graphics"}, {"System", "console"}, {"Ajuda", "help"}, {"Sobre", "about"}};

    public static Section section(String key) {
        for (Section s : ALL) if (s.key.equals(key)) return s;
        return null;
    }

    /** Where a row of this title goes; heading is the label it was built under on the long page (null: none, the first card) */
    public static Place place(String title, String heading) {
        for (Section s : ALL) for (Group g : s.groups) for (Row r : g.rows) if (r.title.equals(title)) return new Place(s, g.label, r.icon);
        return new Place(ofHeading(heading), MORE, null);
    }

    /** The section of one of upstream's headings; App for one this table does not know */
    static Section ofHeading(String heading) {
        if (heading != null) for (String[] h : HEADINGS) if (h[0].equalsIgnoreCase(heading.trim())) return section(h[1]);
        return section("app");
    }

    /** The place a name points at, for the control interface (`nav to=settings section=...`): a section's label or key, a group's label, or one of the
     *  long page's old headings (its section). Null when it is none of these */
    public static Place find(String name) {
        if (name == null) return null;
        String n = name.trim();
        for (Section s : ALL) if (s.label.equalsIgnoreCase(n) || s.key.equalsIgnoreCase(n)) return new Place(s, null, s.icon);
        for (Section s : ALL) for (Group g : s.groups) if (g.label.equalsIgnoreCase(n)) return new Place(s, g.label, s.icon);
        for (String[] h : HEADINGS) if (h[0].equalsIgnoreCase(n)) return new Place(section(h[1]), null, null);
        return null;
    }

    /** Every name find() takes, for the control interface's error line */
    public static List<String> names() {
        List<String> out = new ArrayList<>();
        for (Section s : ALL) out.add(s.label);
        return out;
    }

    /** The group order of a section, with "Mais" last for rows the table does not know */
    public static List<String> groupOrder(Section s) {
        List<String> out = new ArrayList<>();
        for (Group g : s.groups) out.add(g.label);
        out.add(MORE);
        return out;
    }

    /** The position of a row in its group (the table's order; a row it does not know after the others, in the order it was built) */
    public static int order(Section s, String group, String title) {
        for (Group g : s.groups) if (g.label.equals(group)) for (int i = 0; i < g.rows.size(); i++) if (g.rows.get(i).title.equals(title)) return i;
        return Integer.MAX_VALUE;
    }
}
