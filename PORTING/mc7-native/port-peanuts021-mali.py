#!/usr/bin/env python3
"""Port Cherry 347 Mali onto Peanuts 0.2.1 without replacing its launcher.
Three-way source merge against the pinned Peanuts 0.2.0 common baseline.
No silently resolved native conflicts. No APK is produced from a conflicted tree.
"""
from pathlib import Path
import sys, subprocess, tempfile, shutil, json, re, copy
import xml.etree.ElementTree as ET
p,b,c,o=map(lambda x:Path(x).resolve(),sys.argv[1:5])
o.mkdir(parents=True,exist_ok=True)
c=c/'s1'
report={'merged':[],'added':[],'conflicts':[],'preserved_newer':[]}
def read(f):
    if not f.is_file(): return None
    data=f.read_bytes()
    return data if f.suffix=='.spv' or b'\0' in data else data.replace(b'\r\n',b'\n')
def put(f,s): f.parent.mkdir(parents=True,exist_ok=True); f.write_bytes(s)
def merge(rel, donor):
    f=p/rel; orig=b/rel
    a,base,d=read(f),read(orig),read(donor)
    if d is None or d==base or d==a: return
    if a==base:
        put(f,d); report['added' if a is None else 'merged'].append(str(rel)); return
    if base is None or a is None or rel.suffix=='.spv' or any(b'\0' in v for v in (a,base,d)):
        report['conflicts'].append(str(rel))
        put(o/'conflicts'/rel,d); return
    with tempfile.TemporaryDirectory() as td:
        t=Path(td)
        for n,v in [('current',a),('base',base),('cherry',d)]: put(t/n,v)
        z=subprocess.run(['git','merge-file','-p','--diff3','-L','Peanuts 0.2.1','-L','Peanuts 0.2.0','-L','Cherry Mali 347',str(t/'current'),str(t/'base'),str(t/'cherry')],capture_output=True)
        if z.returncode==0:
            put(f,z.stdout); report['merged'].append(str(rel))
        else:
            # Two inspected conflicts are independent additions at the same anchor.
            # Keep both sides, and require exactly the reviewed empty-base conflict.
            reviewed={
                'dm/gfx/vk_android/vka_mem.c': (b'static int defer_free_on(void)', b'static void seg_free_defer_cb(void *arg)', b'static void mali_seg_destroy(void *arg)'),
                'dm/gfx/vk_android/vka_tex.c': (b'#include "vka_linger.h"', b'// PEANUTS', b'#include "vka_lowram.h"'),
            }
            checks=reviewed.get(str(rel))
            rx=rb'^<<<<<<< Peanuts 0\.2\.1\n(.*?)^\|\|\|\|\|\|\| Peanuts 0\.2\.0\n(.*?)^=======\n(.*?)^>>>>>>> Cherry Mali 347\n'
            matches=list(re.finditer(rx,z.stdout,re.M|re.S))
            if checks and z.returncode==1 and len(matches)==1:
                k=matches[0]; left,common,right=k.groups()
                if not common.strip() and checks[0] in left and checks[1] in left and checks[2] in right:
                    joined=z.stdout[:k.start()]+left+right+z.stdout[k.end():]
                    if not re.search(rb'^(<<<<<<< |\|\|\|\|\|\|\| |>>>>>>> )',joined,re.M):
                        put(f,joined); report['merged'].append(str(rel))
                        report.setdefault('resolved_reviewed',[]).append(str(rel))
                        return
            report['conflicts'].append(str(rel)); put(o/'conflicts'/rel,z.stdout or z.stderr)
# Mali backend and accompanying headers, compute shaders, helper sources.
m=c/'dm/gfx/vk_android_mali'
assert (m/'vka_bc_gpu.h').is_file() and (m/'vka_astc_gpu.h').is_file()
for d in sorted(m.rglob('*')):
    if d.is_file() and d.suffix in ('.c','.h','.cpp','.inc','.glsl','.comp','.frag','.vert','.spv','.spvasm','.tsv','.py','.sh','.md','.txt'):
        merge(Path('dm/gfx/vk_android')/d.relative_to(m),d)
# Host and NVN support added specifically for the Mali variant, not old launcher files.
for sub in ('dm/host','dm/gfx/nvn','dm/gfx/tex','dm/peanuts'):
    for d in sorted((c/sub).rglob('*')):
        if d.is_file() and d.suffix in ('.c','.h','.cpp','.inc') and 'third_party' not in d.parts:
            data=read(d)
            if b'NX_VK_MALI' in data:
                merge(Path(sub)/d.relative_to(c/sub),d)
# The decoder is a separate dependency under its own license.
src=c/'dm/peanuts/third_party/bc_decoder'
assert (src/'bc_decoder.cpp').is_file()
dst=p/'dm/peanuts/third_party/bc_decoder'
if dst.exists():
    for f in src.rglob('*'):
        if f.is_file(): merge(Path('dm/peanuts/third_party/bc_decoder')/f.relative_to(src),f)
else:
    shutil.copytree(src,dst); report['added'].append('dm/peanuts/third_party/bc_decoder/')
# Imported Cherry host files select vk_android_mali under NX_VK_MALI.
# This port merges that backend into vk_android, so normalize the include
# paths for all native sources, including the NVN and host bridges.
fixed=[]
missing=[]
for sub in ('dm/host','dm/gfx','dm/peanuts','android'):
    for f in sorted((p/sub).rglob('*')):
        if not f.is_file() or f.suffix not in ('.c','.cpp','.h','.hpp','.inc','.S'): continue
        if 'third_party' in f.parts: continue
        data=f.read_bytes()
        new=re.sub(rb'(?m)^([ \t]*#[ \t]*include[ \t]*")([^"\n]*vk_android_mali/[^"\n]+)(")',lambda m:m[1]+m[2].replace(b'vk_android_mali/',b'vk_android/')+m[3],data)
        if new!=data:
            f.write_bytes(new)
            fixed.append(str(f.relative_to(p)))
        for m in re.finditer(rb'(?m)^[ \t]*#[ \t]*include[ \t]*"([^"\n]*vk_android/[^"\n]+)"',new):
            name=m[1].decode()
            if name.startswith('.') and not (f.parent/name).is_file():
                missing.append(str(f.relative_to(p))+': '+name)
report['normalized_mali_includes']=fixed
report['missing_backend_includes']=missing
if missing:
    (o/'merge-report.json').write_text(json.dumps(report,indent=2))
    sys.exit('Missing backend headers: '+'; '.join(missing))
# Cherry low-RAM profile ABI: port parser, scalar declarations and generated
# C regions together. The generic host and packer must agree on the schema.
# Append fields to the current layout rather than replacing the newer layout.
def replace_once(src,old,new):
    assert src.count(old)==1, old
    return src.replace(old,new,1)
f=p/'dm/games/game.py'
s=f.read_text()
d=(c/'dm/games/game.py').read_text()
start='    # Cherry: the low-RAM keys, applied only on a device the low-RAM gate picks'
stop="    pdq = g.get('push_desc_qcom_old', 'on')"
part=d[d.index(start):d.index(stop,d.index(start))]
anchor=next(x for x in s.splitlines(True) if x.startswith(stop))
s=replace_once(s,anchor,part+anchor)
line=next(x for x in d.splitlines(True) if "f'#define DM_GAME_LOW_RAM_PLACE_PART_MB" in x)
anchor=next(x for x in s.splitlines(True) if "f'#define DM_GAME_SPARSE_PLAIN_ALL" in x)
s=replace_once(s,anchor,anchor+line)
f.write_text(s)
f=p/'dm/peanuts/profile/gen_runtime_profile.py'
s=f.read_text()
d=(c/'dm/peanuts/profile/gen_runtime_profile.py').read_text()
for prefix,anchor_prefix,expected in [("    'LOW_RAM_", "    'POOL_GIVEBACK_ASYNC':", 2),("    ('low_ram_place_part_mb',", "    ('pool_giveback_async',", 1),("    'low_ram_", "    'pool_giveback_async':", 3)]:
    rows=[x for x in d.splitlines(True) if x.startswith(prefix)]
    assert len(rows)==expected, (prefix,rows)
    lines=''.join(rows)
    anchor=next(x for x in s.splitlines(True) if x.startswith(anchor_prefix))
    s=replace_once(s,anchor,anchor+lines)
f.write_text(s)
# Copy only these three profile keys for titles present in both catalogs.
keys={'low_ram_place_part_mb','low_ram_img_cache_max_mb','low_ram_app_pool_mb'}
imported=[]
for src in sorted((c/'dm/games').glob('*/game.tsv')):
    dst=p/'dm/games'/src.parent.name/'game.tsv'
    if not dst.is_file(): continue
    old=dst.read_text()
    present={x.split('\t',1)[0] for x in old.splitlines()}
    add=[x for x in src.read_text().splitlines() if x.split('\t',1)[0] in keys-present]
    if add:
        dst.write_text(old.rstrip('\n')+'\n'+'\n'.join(add)+'\n')
        imported.append(str(dst.relative_to(p)))
report['low_ram_profiles']=imported
gen=p/'dm/peanuts/profile/gen_runtime_profile.py'
# Validate generated Python syntax before running the schema generator.
for source in (gen,p/'dm/games/game.py'):
    compile(source.read_text(),str(source),'exec')
for args in [('c-regions','--write'),('c-regions','--check'),('check-all',)]:
    subprocess.run([sys.executable,str(gen),*args],cwd=p,check=True)
report['low_ram_schema']='generated and checked against every game'
# Build wiring remains Peanuts 0.2.1, including its generic host and other features.
f=p/'android/host/CMakeLists.txt'
s=f.read_text()
old='project(nxhost C ASM)'
assert s.count(old)==1
s=s.replace(old,'project(nxhost C CXX ASM)')
line='file(GLOB GFX_C CONFIGURE_DEPENDS \${GFX}/*.c \${GFX}/nvn/*.c \${GFX}/tex/*.c \${GFX}/vk_android/*.c)'
# These are CMake literals, not shell substitutions.
line=line.replace('\\$','$')
assert s.count(line)==1
s=s.replace(line,line+'\nlist(APPEND GFX_C \${ROOT}/dm/peanuts/third_party/bc_decoder/bc_decoder.cpp \${GFX}/vk_android/vka_bc_dec.cpp)'.replace('\\$','$'))
s=s.replace('\${HOST} \${NX_COOP_VENDOR_DIR})'.replace('\\$','$'),'\${HOST} \${NX_COOP_VENDOR_DIR} \${ROOT}/dm/peanuts/third_party/bc_decoder)'.replace('\\$','$'))
s=s.replace('PRIVATE _GNU_SOURCE DM_NUP_ZSTD PN_AMIIBO','PRIVATE NX_VK_MALI _GNU_SOURCE DM_NUP_ZSTD PN_AMIIBO')
s=s.replace('PRIVATE _GNU_SOURCE DM_NUP_ZSTD DM_NSP_DIRECT PN_AMIIBO','PRIVATE NX_VK_MALI _GNU_SOURCE DM_NUP_ZSTD DM_NSP_DIRECT PN_AMIIBO')
assert s.count('PRIVATE NX_VK_MALI')==2
f.write_text(s)
# Translation: import only exact matching resource keys, kinds and format placeholders.
# Do not overwrite Peanuts 0.2.1 default resources or Java layouts.
res=p/'android/app/src/main/res'
# Include all default resource files, not just the small shared strings.xml.
english_by_key={}
for directory in (res/'values',p/'android/app/src/peanuts/res/values'):
    for xml in sorted(directory.glob('*.xml')):
        for item in ET.parse(xml).getroot():
            if item.tag in ('string','string-array','plurals') and item.get('translatable')!='false':
                english_by_key[item.tag,item.get('name')]=item
english=list(english_by_key.values())
donor=ET.parse(c.parent/'android/app/src/main/res/values-pt-rBR/strings.xml').getroot()
trans={(x.tag,x.get('name')):x for x in donor}
out=ET.Element('resources')
fmt=re.compile(r'%(?:\d+\$)?[-#+ 0,(<]*\d*(?:\.\d+)?[a-zA-Z%]')
def shape(x): return [(a.tag,sorted(fmt.findall(''.join(a.itertext())))) for a in x] if len(x) else sorted(fmt.findall(''.join(x.itertext())))
for x in english:
    y=trans.get((x.tag,x.get('name')))
    if y is not None and shape(x)==shape(y): out.append(copy.deepcopy(y))
dest=res/'values-pt-rBR/strings.xml'
dest.parent.mkdir(parents=True,exist_ok=True)
ET.ElementTree(out).write(dest,encoding='utf-8',xml_declaration=True)
report['pt_BR_matching_resources']=len(out)
report['pt_BR_unmatched_resources']=len(english)-len(out)
# Peanuts 0.2.1's launcher mostly uses literal Java strings rather than XML.
# Translate at the display boundary only: never change preference keys,
# command arguments, title IDs, filenames, or strings used by native replay.
java=p/'android/app/src/main/java'
en=ET.parse(c.parent/'android/app/src/main/res/values/strings.xml').getroot()
pt={(x.tag,x.get('name')):x for x in donor}
def display_text(x):
    return ''.join(x.itertext()).strip().replace("\\'","'").replace('\\"','"').replace('\\n','\n')
pairs={}
ambiguous=set()
def add_pair(a,z):
    if not a or not z or a==z: return
    if a in pairs and pairs[a]!=z: ambiguous.add(a)
    else: pairs[a]=z
for x in en:
    y=pt.get((x.tag,x.get('name')))
    if y is None: continue
    if x.tag=='string' and not len(x) and not len(y):
        add_pair(display_text(x),display_text(y))
    elif x.tag=='string-array' and len(x)==len(y):
        for a,z in zip(x,y): add_pair(display_text(a),display_text(z))
for a in ambiguous: pairs.pop(a,None)
# Reviewed labels that differ from the donor or are exclusive to 0.2.1.
pairs.update({
    'Settings':'Configurações','App settings':'Configurações do aplicativo',
    'Game settings':'Configurações do jogo','Check for updates':'Verificar atualizações',
    'Questions and answers':'Perguntas e respostas','Appearance':'Aparência',
    'Display':'Tela','Controls':'Controles','Controllers':'Controles físicos',
    'On-screen controller':'Controle na tela','Screen rotation':'Rotação da tela',
    'Controller: in-game panel':'Controle: painel durante o jogo',
    'Open the in-game panel with a controller':'Abrir o painel do jogo com um controle',
    'Resolution':'Resolução','Frame rate cap':'Limite de FPS','Use fast cores':'Usar núcleos rápidos',
    'Upscaler':'Escalonamento de imagem','FSR sharpness':'Nitidez do FSR',
    'CRT filter':'Filtro CRT','CRT filter on the bottom screen':'Filtro CRT na tela inferior',
    'Dynamic resolution':'Resolução dinâmica','Frame generation':'Geração de quadros',
    'GPU driver':'Driver da GPU','Time of day':'Hora do dia','Users':'Usuários',
    'Advanced':'Avançado','Folders':'Pastas','Game, pack and save folders':'Pastas de jogos, pacotes e saves',
    'Storage':'Armazenamento','Remove leftovers and old files; never saves':'Remover arquivos antigos e resíduos, sem apagar saves',
    'Keep the screen on while preparing':'Manter a tela ligada durante a preparação',
    'Readiness check':'Verificação de compatibilidade','Graphics self-test':'Autoteste gráfico',
    'Needs no game':'Não requer um jogo','Share log':'Compartilhar log','The newest log':'Log mais recente',
    'Tester settings':'Configurações de teste','Defaults for all games':'Padrões para todos os jogos',
    'System':'Sistema','Help':'Ajuda','About':'Sobre','Overlay':'Sobreposição',
    'Games':'Jogos','Library':'Biblioteca','Play':'Jogar','Prepare':'Preparar',
    'Import':'Importar','Add games':'Adicionar jogos','Updates':'Atualizações',
    'Update':'Atualizar','Cancel':'Cancelar','Close':'Fechar','Back':'Voltar',
    'Save':'Salvar','Delete':'Excluir','Remove':'Remover','Search':'Pesquisar',
    'Done':'Concluído','Ready':'Pronto','Not ready':'Não está pronto','Not Supported Yet':'Ainda não suportado',
    'Details':'Detalhes','Hide details':'Ocultar detalhes','Show details':'Mostrar detalhes',
    'On':'Ativado','Off':'Desativado','Default':'Padrão','Automatic':'Automático',
    'Performance':'Desempenho','Quality':'Qualidade','Balanced':'Equilibrado',
    'Handheld':'Portátil','Docked':'Dock','Console mode':'Modo do console',
    'Classic render passes':'Passagens de renderização clássicas',
    'RAM saver':'Economia de RAM','Texture quality':'Qualidade das texturas',
    'Experimental':'Experimental','Language':'Idioma','System default':'Padrão do sistema',
})
# Use exact strings only, preserve spans and unrecognized/dynamic text.
import json
def jstr(x): return json.dumps(x,ensure_ascii=True)
chunks=[list(sorted(pairs.items()))[i:i+180] for i in range(0,len(pairs),180)]
cls='''package dev.nxnative.android;
import android.content.Context;
import android.os.LocaleList;
import java.util.HashMap;
import java.util.Map;
public final class Mc7Text {
    private Mc7Text() {}
    private static final Map<String,String> PT = new HashMap<>();
    static {
'''
cls+=''.join('        load'+str(i)+'();\n' for i in range(len(chunks)))+'    }\n'
for i,chunk in enumerate(chunks):
    cls+='    private static void load'+str(i)+'() {\n'
    cls+=''.join('        PT.put('+jstr(a)+','+jstr(z)+');\n' for a,z in chunk)
    cls+='    }\n'
cls+='''
    public static CharSequence tr(Context c, CharSequence s) {
        if (!(s instanceof String) || c == null) return s;
        LocaleList list=c.getResources().getConfiguration().getLocales();
        if (list.isEmpty() || !"pt".equals(list.get(0).getLanguage())) return s;
        String v=PT.get(s.toString());
        return v == null ? s : v;
    }
    public static CharSequence[] items(Context c, CharSequence[] a) {
        if (a == null) return null;
        CharSequence[] b=a.clone();
        for(int i=0;i<b.length;i++) b[i]=tr(c,b[i]);
        return b;
    }
}
'''
# Avoid String[] array covariance when a caller supplies an array of strings.
cls=cls.replace('CharSequence[] b=a.clone();','CharSequence[] b=new CharSequence[a.length];')
cls=cls.replace('b[i]=tr(c,b[i]);','b[i]=tr(c,a[i]);')
(java/'dev/nxnative/android/Mc7Text.java').write_text(cls)
f=java/'dev/nxnative/android/Ui.java'
s=f.read_text()
for old,new in [
    ('t.setText(s);','t.setText(Mc7Text.tr(t.getContext(),s));'),
    ('b.setText(s);','b.setText(Mc7Text.tr(b.getContext(),s));'),
    ('label.setText(s);','label.setText(Mc7Text.tr(label.getContext(),s));'),
    ('value.setText(s);','value.setText(Mc7Text.tr(value.getContext(),s));'),
    ('status.setText(s);','status.setText(Mc7Text.tr(status.getContext(),s));'),
    ('note.setText(s);','note.setText(Mc7Text.tr(note.getContext(),s));'),
    ('tag.setText(s);','tag.setText(Mc7Text.tr(tag.getContext(),s));'),
]:
    assert old in s,old
    # Match identifier boundaries, not e.g. text.setText or badge.setText.
    s,n=re.subn(r'(?<![\w.])'+re.escape(old),lambda _:new,s)
    assert n,old
f.write_text(s)
f=java/'dev/peanuts/ui/Sheet.java'
s=f.read_text()
for a,z in [
    ('title = t; return this;', 'title = dev.nxnative.android.Mc7Text.tr(getContext(),t); return this;'),
    ('message = m; return this;', 'message = dev.nxnative.android.Mc7Text.tr(getContext(),m); return this;'),
    ('super.setPositiveButton(s, Feel.confirm(l))','super.setPositiveButton(dev.nxnative.android.Mc7Text.tr(getContext(),s), Feel.confirm(l))'),
    ('super.setNegativeButton(s, l)','super.setNegativeButton(dev.nxnative.android.Mc7Text.tr(getContext(),s), l)'),
    ('super.setNeutralButton(s, l)','super.setNeutralButton(dev.nxnative.android.Mc7Text.tr(getContext(),s), l)'),
    ('super.setItems(items, l)','super.setItems(dev.nxnative.android.Mc7Text.items(getContext(),items), l)'),
    ('super.setSingleChoiceItems(items, checked, l)','super.setSingleChoiceItems(dev.nxnative.android.Mc7Text.items(getContext(),items), checked, l)'),
    ('super.setMultiChoiceItems(items, checked, l)','super.setMultiChoiceItems(dev.nxnative.android.Mc7Text.items(getContext(),items), checked, l)'),
]:
    s=replace_once(s,a,z)
f.write_text(s)
# Android 13+ system app-language picker; keep the original launcher layout.
f=p/'android/app/src/main/AndroidManifest.xml'
s=f.read_text()
s=replace_once(s,'        android:name=".NxApp"','        android:name=".NxApp"\n        android:localeConfig="@xml/mc7_locales"')
f.write_text(s)
(res/'xml').mkdir(exist_ok=True)
(res/'xml/mc7_locales.xml').write_text('<?xml version="1.0" encoding="utf-8"?>\n<locale-config xmlns:android="http://schemas.android.com/apk/res/android"><locale android:name="en"/><locale android:name="pt-BR"/></locale-config>\n')
report['pt_BR_display_dictionary_entries']=len(pairs)
report['pt_BR_limit']='Exact static labels at Ui and Sheet display boundaries; dynamic and other direct Java UI strings may remain English.'
# Defaults in the actual 0.2.1 game activity, no forced resolution change.
f=p/'android/app/src/main/java/dev/nxnative/android/GameActivity.java'
s=f.read_text()
old='        if (Prefs.classicPasses(this, id)) env.add("DM_VK_CLASSIC_RP=1");'
assert s.count(old)==1
s=s.replace(old,old+'''
        // MC7 Mali: preserve complete texture detail; RAM saver controls allocations.
        env.add("DM_VK_RAM_SAVER=1");
        env.add("DM_VK_IMGMEM_BLOCK_MB=16");
        env.add("DM_VK_IMG_HOLD=1");
        env.add("DM_VK_COMPILER_BG_CORES=1");
        if ("0100C49025D3E000".equals(id)) env.add("DM_MEM_FILEBACK_KINDS=shader");
''')
f.write_text(s)
# Use the existing private key and independent application ID.
f=p/'android/app/build.gradle'
s=f.read_text()
a='            signingConfig nxRelease ? signingConfigs.live : signingConfigs.debug'
k='        if (nxRelease) live { storeFile file(signStore); storePassword signPass; keyAlias signAlias; keyPassword signPass }'
assert s.count(a)==1 and s.count(k)==1
s=s.replace(k,k+'\n        mc7Stable { storeFile file(System.getenv("NX_SIGN_STORE")); storePassword System.getenv("NX_SIGN_PASS"); keyAlias "mc7native"; keyPassword System.getenv("NX_SIGN_PASS") }')
s=s.replace(a,'            signingConfig signingConfigs.mc7Stable')
f.write_text(s)
(o/'merge-report.json').write_text(json.dumps(report,indent=2))
print(json.dumps({k:len(v) if isinstance(v,list) else v for k,v in report.items()},indent=2))
if report['conflicts']: sys.exit('Native source conflicts require explicit resolution; no incompatible APK will be built.')
