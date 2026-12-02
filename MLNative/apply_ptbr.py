#!/usr/bin/env python3
"""MLNative UI overlay for the pinned upstream. Keep protocol, JNI and licensing intact."""
from pathlib import Path
import re, sys, json
root=Path(sys.argv[1])
main=root/"android/app/src/main"
java=main/"java"
def edit(rel, old, new):
    p=java/rel
    s=p.read_text()
    if s.count(old)!=1: raise SystemExit("Unexpected UI anchor: "+rel+": "+old)
    p.write_text(s.replace(old,new))
# Translate exact presentation labels consistently across the UI and its
# section/search tables. Never translate preference keys, environment names,
# filenames, shader IDs, URLs, or game titles.
labels={
"Home":"Início","Settings":"Configurações","Library":"Biblioteca","Games":"Jogos","Play":"Jogar","Prepare":"Preparar","Build":"Compilar","Builds":"Compilações","Add game":"Adicionar jogo","Add game…":"Adicionar jogo…","Add folder":"Adicionar pasta","Folders":"Pastas","Game folder":"Pasta de jogos","Update and DLC folder":"Pasta de atualizações e DLC","Build folder":"Pasta de compilação","Frontend pictures":"Imagens da biblioteca","Frontend folder":"Pasta do frontend","Rescan":"Reescanear","Only while charging":"Somente ao carregar","Overnight":"Durante a noite","Space":"Espaço","Load NSP / XCI directly":"Carregar NSP / XCI diretamente","Free up space":"Liberar espaço","Storage":"Armazenamento","Play time":"Tempo de jogo","Played":"Tempo jogado","Console":"Console","Keys and firmware":"Chaves e firmware","Keys":"Chaves","Firmware":"Firmware","Clock":"Relógio","Time of day":"Hora do dia","Graphics":"Gráficos","Driver":"Driver","GPU driver":"Driver gráfico","Picture":"Imagem","Console mode":"Modo do console","Resolution":"Resolução","Resolution scale":"Escala de resolução","Upscaler":"Escalonador","FSR sharpness":"Nitidez FSR","CRT filter":"Filtro CRT","Dynamic resolution":"Resolução dinâmica","Speed":"Desempenho","Frame rate cap":"Limite de FPS","Frame generation":"Geração de quadros","Use fast cores":"Usar núcleos rápidos","Overlay":"Sobreposição","Controls":"Controles","Buttons":"Botões","Button mapping":"Mapeamento de botões","Touch":"Toque","On-screen controls":"Controles na tela","Show / hide button":"Mostrar / ocultar botão","Controller":"Controle","Controller: in-game panel":"Controle: painel do jogo","Quick menu button":"Botão de menu rápido","Rumble":"Vibração","Screens":"Telas","Second screen":"Segunda tela","Bottom screen":"Tela inferior","Games without a companion":"Jogos sem segunda tela","Swap screens":"Trocar telas","Companion":"Tela auxiliar","Companion beside the game":"Tela auxiliar ao lado do jogo","Companion on a TV":"Tela auxiliar na TV","Dual-screen companions":"Auxiliares de duas telas","TV and monitors":"TV e monitores","Display":"Tela","Screen rotation":"Rotação da tela","Keep the screen on while preparing":"Manter tela ligada ao preparar","Users":"Usuários","amiibo pictures":"Imagens de amiibo","App":"Aplicativo","Look":"Aparência","Home view":"Visual da tela inicial","Theme":"Tema","Feel":"Interação","Haptics":"Resposta tátil","Motion":"Animações","Sounds":"Sons","Pop-ups":"Notificações","Pop-up place":"Posição da notificação","Pop-up time":"Duração da notificação","Pop-up size":"Tamanho da notificação","Pop-ups at once":"Notificações simultâneas","Pop-up sound":"Som da notificação","In-game panel":"Painel do jogo","Mods tab":"Aba de mods","Updates":"Atualizações","App update":"Atualização do aplicativo","Check for updates":"Buscar atualizações","Changelog":"Histórico de mudanças","Build kits":"Kits de compilação","Mod kits":"Kits de mods","Extras":"Extras","Smooth Experience":"Experiência fluida","Start screen":"Tela inicial","Preparing graphics notice":"Aviso de preparação gráfica","Graphics driver notice":"Aviso do driver gráfico","Play with other apps' sound":"Jogar com áudio de outros apps","Help":"Ajuda","Checks":"Verificações","Readiness check":"Verificação de compatibilidade","Graphics self-test":"Autoteste gráfico","Questions and logs":"Dúvidas e logs","Questions and answers":"Perguntas e respostas","Share log":"Compartilhar log","Developer":"Desenvolvedor","Testing":"Testes","Advanced":"Avançado","Tester settings":"Configurações de teste","ADB control (debug)":"Controle ADB (depuração)","Developer view":"Modo desenvolvedor","About":"Sobre","Search settings":"Buscar configurações","Search every setting":"Buscar em todas as configurações","Search":"Buscar","Close":"Fechar","Back":"Voltar","Cancel":"Cancelar","Open":"Abrir","Details":"Detalhes","Hide details":"Ocultar detalhes","Show details":"Mostrar detalhes","Copy details":"Copiar detalhes","Details copied":"Detalhes copiados","Import":"Importar","Export":"Exportar","Remove":"Remover","Delete":"Excluir","Remove from list":"Remover da lista","Ready":"Pronto","Checking…":"Verificando…","Shaders needed":"Shaders necessários","Shaders missing":"Shaders ausentes","Update shaders":"Atualizar shaders","Game resolution":"Resolução do jogo","Game language":"Idioma do jogo","Background pipelines":"Pipelines em segundo plano","RAM saver":"Economia de RAM","Allow":"Permitir","Allow file access":"Permitir acesso aos arquivos","Open settings":"Abrir configurações","Update":"Atualizar","Later":"Mais tarde","Starting…":"Iniciando…","Checking for updates…":"Buscando atualizações…","Nothing to clean up.":"Nada para limpar.","Looking at the app's storage…":"Verificando o armazenamento…","Removing…":"Removendo…","A game's data":"Dados do jogo","Not everything was removed":"Nem todos os itens foram removidos","A game's pack and shaders are kept while it is in your list. Remove game data… shows what it takes first.":"Os pacotes e shaders são mantidos enquanto o jogo estiver na lista. Confira o espaço antes de remover dados.","The app needs All files access to read your game dump. Allow it, then come back.":"O aplicativo precisa de acesso aos arquivos para ler seus jogos. Permita e volte.","Where the app finds your games, the space they take and the time you played.":"Local dos jogos, espaço ocupado e tempo jogado.","GPU driver, picture and speed":"Driver gráfico, imagem e desempenho","Game, update and DLC folders, builds, space and play time":"Pastas de jogos, atualizações, DLC, compilações e espaço","The app, the games in it and the people who made it.":"O aplicativo, os jogos e seus colaboradores.","Peanuts Native":"MLNative","Peanuts Native details":"Detalhes do MLNative","Banana Native details":"Detalhes do MLNative"
}
# Restrict replacement to UI source, not native engine, update parser, prefs,
# JSON schemas or third-party code. Exact quoted strings only.
nx_names="MainActivity Ui PadFocus AdvancedPage AdvancedTable GameSettings GamePagePort GameList GameLanguage InGamePanel SidePanel StorageUi StorageScan PackUi PrepareText ReadinessActivity SelftestActivity UsersUi SaveUi SaveMigrate ModsPanel CheatsUi DriverFetch DriverLaunch DriverZip ReleasePage CtrlScreen GameActivity".split()
paths=[java/"dev/nxnative/android"/(x+".java") for x in nx_names]
paths+=list((java/"dev/peanuts/ui").glob("*.java"))
# Keep dispatch labels consistent in the UI classes; retain identifiers.
count=0
for p in paths:
    if not p.is_file(): continue
    s=p.read_text()
    for en,pt in labels.items():
        old=json.dumps(en,ensure_ascii=False)
        new=json.dumps(pt,ensure_ascii=False)
        count+=s.count(old)
        s=s.replace(old,new)
    p.write_text(s)
# Independent update channel. No upstream APK installation is offered.
edit("dev/nxnative/android/Updater.java",
     "static boolean available(Context c) { return !sources(c).isEmpty(); }",
     "static boolean available(Context c) { return false; }")
edit("dev/nxnative/android/Updater.java",
     "static void onStart(Activity a) {",
     "static void onStart(Activity a) {\n        if (!available(a)) return;")
edit("dev/nxnative/android/Updater.java",
     "static void checkNow(Activity a) {",
     'static void checkNow(Activity a) {\n        if (!available(a)) { msg(a, "Atualizações MLNative", "Instale apenas as versões publicadas no repositório MLNative."); return; }')
# Classic UI: static background, no animated peanut field. Keep other themes.
edit("dev/peanuts/ui/Backdrop.java",
     "if (Themes.CLASSIC.equals(k)) return false;",
     "if (Themes.CLASSIC.equals(k)) { c.drawColor(v.getContext().getColor(dev.nxnative.android.R.color.bn_bg)); return true; }")
edit("dev/peanuts/ui/Backdrop.java",
     "if (Themes.GAMEART.equals(k)) return GameArt.fading();",
     "if (Themes.CLASSIC.equals(k)) return false;\n        if (Themes.GAMEART.equals(k)) return GameArt.fading();")
edit("dev/peanuts/ui/Backdrop.java",
     "return Themes.CLASSIC.equals(k);","return false;")
# Brand palette: same semantic color names so existing widgets keep contrast.
day=["#FFF2F5F9","#FFFFFFFF","#FFD7E0EA","#FFE4EDF7","#FF175CD3","#FF134DAF","#FFFFFFFF","#FF15243B","#FF52657D","#FF175CD3","#FF176B70","#FFFFFFFF","#FFB42318","#FFFEE4E2","#FFFFF0C2"]
night=["#FF101722","#FF182333","#FF2B3B50","#FF22344C","#FF78A9FF","#FF4C82DF","#FF101722","#FFE7EFFA","#FFAEBFD3","#FF9BC0FF","#FF72D5C8","#FF102827","#FFFDA29B","#FF442325","#FF44371E"]
names="bg card card_stroke tint banana banana_deep on_banana text text_2 accent leaf on_leaf danger danger_tint warn_tint".split()
for mode, colors in [("values",day),("values-night",night)]:
    for path,prefix in [(main/"res"/mode/"colors.xml","bn_"),(root/"android/app/src/peanuts/res"/mode/"peanuts_classic_colors.xml","pn_classic_")]:
        s=path.read_text()
        for n,c in zip(names,colors):
            s,k=re.subn(r'(<color name="'+prefix+n+r'">)#[0-9A-Fa-f]+(</color>)',lambda m:m[1]+c+m[2],s)
            if k!=1: raise SystemExit("Palette mismatch: "+str(path)+" "+n)
        path.write_text(s)
manifest=main/"AndroidManifest.xml"
s=manifest.read_text().replace('@mipmap/ic_launcher_round','@drawable/mlnative_logo').replace('@mipmap/ic_launcher','@drawable/mlnative_logo')
for en,pt in {"Picture":"Imagem","Who's playing?":"Quem está jogando?","Mii editor":"Editor de Mii","Dual-screen companions":"Auxiliares de duas telas","Theme":"Tema","Update":"Atualizar","GPU driver":"Driver gráfico"}.items():
    s=s.replace('android:label="'+en+'"','android:label="'+pt+'"')
manifest.write_text(s)
(main/"res/drawable/mlnative_logo.xml").write_text('''<vector xmlns:android="http://schemas.android.com/apk/res/android" android:width="108dp" android:height="108dp" android:viewportWidth="108" android:viewportHeight="108">
<path android:fillColor="#101722" android:pathData="M0,0H108V108H0Z"/>
<path android:fillColor="#78A9FF" android:pathData="M18,30H27L41,49L55,30H64V78H54V47L41,65L28,47V78H18Z"/>
<path android:fillColor="#72D5C8" android:pathData="M70,30H80V68H94V78H70Z"/>
</vector>''')
# Cache file index: limit the disposable index's size, remove older entries
# for the same exact file path when probing a changed file. No save or pack edits.
edit("dev/peanuts/ui/LibraryScanner.java",
     'if (!f.isFile()) return;\n        try {\n            JSONObject o = new JSONObject(new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8));',
     'if (!f.isFile() || f.length() > (16L << 20)) return;\n        try {\n            JSONObject o = new JSONObject(new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8));')
edit("dev/peanuts/ui/LibraryScanner.java",
     'a = new JSONArray(json); cache.put(key, a); cacheDirty = true;',
     'a = new JSONArray(json); String prefix = f.getPath() + "|"; cache.keySet().removeIf(k -> k.startsWith(prefix) && !k.equals(key)); cache.put(key, a); cacheDirty = true;')
print("MLNative PT-BR UI: %d exact label occurrences; new palette, launcher icon, independent updater and bounded index." % count)
