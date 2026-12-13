#!/usr/bin/env python3
"""Keep the original Peanuts screens, group every MC7 option by purpose."""
from pathlib import Path
import sys,json
p,o=map(lambda x:Path(x).resolve(),sys.argv[1:3])
j=p/'android/app/src/main/java/dev/nxnative/android'
def once(s,old,new):
    assert s.count(old)==1,(old,s.count(old))
    return s.replace(old,new,1)
f=j/'Mc7MaliOptions.java'
s=f.read_text()
start='    static void rows(Activity a,String id,Consumer<Ui.Setting> add,Runnable refresh) {'
a=s.index(start)
b=s.index('    static void put(',a)
lines=s[a:b].splitlines()
# Move rows rather than duplicate preferences, listeners or state.
groups={'graphics':[],'performance':[],'memory':[]}
keys={
    'mc7_mali_profiles':'graphics','mc7_tex_detail':'graphics','mc7_bc_mode':'graphics',
    'mc7_astc':'graphics','mc7_fxaa':'graphics',
    'mc7_thermal':'performance','mc7_predict':'performance','mc7_keep_gpu':'performance',
    'mc7_low_ram':'memory','mc7_fileback':'memory'}
for line in lines[1:-1]:
    matches=[k for k in keys if '"'+k+'"' in line]
    assert len(matches)==1,line
    groups[keys[matches[0]]].append(line)
assert sum(map(len,groups.values()))==len(keys)
s=s[:a]+''.join('    static void '+k+'(Activity a,String id,Consumer<Ui.Setting> add,Runnable refresh) {\n'+'\n'.join(v)+'\n    }\n' for k,v in groups.items())+s[b:]
f.write_text(s)
f=j/'GameSettings.java'
s=f.read_text()
s=once(s,'        Mc7MaliOptions.rows(a,id,row -> advanced.add(row),again);','')
s=once(s,'        // ---- Speed ----','        Mc7MaliOptions.graphics(a,id,row -> picture.add(row),again);\n\n        // ---- Speed ----')
# Preserve upstream driver selection but place it beside graphics.
s=once(s,'        speed.add(track(recRows, Recommend.DRIVER,','        picture.add(track(recRows, Recommend.DRIVER,')
s=once(s,'        // ---- Game options: the profile\'s own switches ----','        Mc7MaliOptions.performance(a,id,row -> speed.add(row),again);\n        Mc7MaliOptions.memory(a,id,row -> speed.add(row),again);\n\n        // ---- Game options: the profile\'s own switches ----')
# RAM saver and background pipeline controls belong with performance.
s=once(s,'        advanced.add(track(recRows, Recommend.PSO_ASYNC, pso));','        speed.add(track(recRows, Recommend.PSO_ASYNC, pso));')
s=once(s,'        advanced.add(new Ui.Setting(a, "💾", "RAM saver",','        speed.add(new Ui.Setting(a, "💾", "RAM saver",')
s=once(s,'        advanced.add(new Ui.Setting(a, "⚡", "Use fast cores",','        speed.add(new Ui.Setting(a, "⚡", "Use fast cores",')
s=once(s,'        advanced.add(new Ui.Setting(a, "🧱", "Classic render passes",','        picture.add(new Ui.Setting(a, "🧱", "Classic render passes",')
s=once(s,'        advanced.add(new Ui.Setting(a, "🧩", "Instanced draws",','        speed.add(new Ui.Setting(a, "🧩", "Instanced draws",')
# Keep troubleshooting rows in Advanced, move controls to the original category.
s=once(s,'        advanced.add(new Ui.Setting(a, "⏸️", "Pause on return",','        controls.add(new Ui.Setting(a, "⏸️", "Pause on return",')
f.write_text(s)
f=j/'MainActivity.java'
s=f.read_text()
lines=s.splitlines(True)
manual=[x for x in lines if 'Mc7Backup.run(this,null)' in x]
auto=[x for x in lines if 'Mc7Backup.automatic(this)' in x]
assert len(manual)==len(auto)==1
s=s.replace(manual[0],'').replace(auto[0],'')
s=once(s,'        sys.addView(gpuRow.view);','        perf.addView(gpuRow.view);')
a=s.index('        sys.addView(new Ui.Setting(this, "📁", "Folders"')
b=s.index('        // some phones stop',a)
files=s[a:b].replace('sys.addView','fileCard.addView')
s=s[:a]+'''        Ui.add(content, Ui.section(this, Mc7MaliOptions.tr(this,"Files and backups","Arquivos e backups")), Ui.SECTION_GAP);
        LinearLayout fileCard = settingsCard(content);
'''+files+manual[0].replace('upd.addView','fileCard.addView')+auto[0].replace('upd.addView','fileCard.addView')+s[b:]
s=once(s,'        Ui.add(content, Ui.section(this, "Performance and picture"), Ui.SECTION_GAP);','        Ui.add(content, Ui.section(this, Mc7MaliOptions.tr(this,"Graphics and performance","Gráficos e desempenho")), Ui.SECTION_GAP);')
f.write_text(s)
# Add translations for upstream category titles if this build uses the Java dictionary.
f=j/'Mc7Text.java'
s=f.read_text()
needle='    static {\n'
assert s.count(needle)==1
s=s.replace(needle,needle+'''        PT.put("Picture","Gráficos");
        PT.put("Speed","Desempenho");
        PT.put("Performance and picture","Gráficos e desempenho");
        PT.put("Background pipelines","Pipelines em segundo plano");
        PT.put("Game options","Opções do jogo");
        PT.put("Files and backups","Arquivos e backups");
        PT.put("Graphics and performance","Gráficos e desempenho");
        PT.put("Advanced switches","Configurações avançadas");
        PT.put("Extra environment","Ambiente adicional");
''')
# Dictionary load may replace keys, so append overrides after the load calls.
a=s.index('    static {\n')
b=s.index('\n    }',a)
block=s[a:b]
rows=[x for x in block.splitlines(True) if 'PT.put(' in x]
if rows:
    for line in rows:block=block.replace(line,'')
    block=block.rstrip('\n')+'\n'+''.join(rows).rstrip('\n')
    s=s[:a]+block+s[b:]
f.write_text(s)
(o/'mc7-ui-layout-report.json').write_text(json.dumps({'graphics':['resolution','upscaler','aspect ratio','GPU driver','texture detail','BCn','ASTC','Mali profiles','classic render passes'],'performance':['FPS','background pipelines','RAM saver','Low RAM','file-backed pools','thermal cap','fast cores'],'files':['folders','storage','manual backup','automatic update backup'],'controls':['controllers','touch','pause on return'],'advanced':['diagnostics','extra environment'],'preferences':'existing keys unchanged'},indent=2))
