#!/usr/bin/env python3
"""Add Cherry Mali options to Peanuts 0.2.1 without replacing the UI."""
from pathlib import Path
import sys,re,json,shutil
p,c,o=map(lambda x:Path(x).resolve(),sys.argv[1:4])
j=p/'android/app/src/main/java/dev/nxnative/android'
donor=c/'android/app/src/main/java/dev/nxnative/android'
def edit(file,old,new):
    f=j/file
    s=f.read_text()
    assert s.count(old)==1,(file,old,s.count(old))
    f.write_text(s.replace(old,new,1))
backend='\n'.join(f.read_text(errors='replace') for f in (p/'dm/gfx/vk_android').rglob('*') if f.suffix in ('.c','.h','.cpp'))
# Do not advertise switches only implemented by the donor's separate S2 engine.
def reader(key):
    return bool(re.search(r'(?:VKA_ENV|getenv|vka_env|env_int)\s*\(\s*"'+re.escape(key)+r'"',backend))
required=['DM_VK_RAM_SAVER','DM_VK_IMG_HOLD','DM_VK_TEX_SOFT','DM_VK_TEX_SOFT_LEVELS','DM_VK_MALI_BC_DECODE','DM_VK_MALI_BC_ALIAS','DM_VK_MALI_TEX_OUTPUT','DM_VK_TBUF_GW','DM_VK_LOW_RAM']
for key in required:
    assert reader(key), 'No Mali reader for '+key
supports={k:reader(k) for k in ('DM_VK_PREDICT','DM_VK_PRESENT_FXAA','DM_VK_ADPF_SPAN_ANY')}
cls=r'''package dev.nxnative.android;
import android.app.Activity;
import android.app.ActivityManager;
import android.content.Context;
import android.content.SharedPreferences;
import android.os.LocaleList;
import android.widget.Toast;
import java.util.List;
import java.util.function.Consumer;

final class Mc7MaliOptions {
    private Mc7MaliOptions() {}
    static final boolean PREDICT = __PREDICT__, FXAA = __FXAA__, KEEP_GPU = __KEEP_GPU__;
    static String tr(Context c,String en,String pt) {
        LocaleList l=c.getResources().getConfiguration().getLocales();
        return !l.isEmpty() && "pt".equals(l.get(0).getLanguage()) ? pt : en;
    }
    static int get(Context c,String id,String k,int def) {
        return Prefs.of(c).getInt(Prefs.gameKey(k,id),def);
    }
    static void set(Context c,String id,String k,int v) {
        Prefs.of(c).edit().putInt(Prefs.gameKey(k,id),v).apply();
    }
    static boolean ram(Context c,String id) {
        return Prefs.of(c).getBoolean(Prefs.gameKey("ram_saver",id),true);
    }
    static void flag(Activity a,String id,Consumer<Ui.Setting> add,String key,String en,String pt,String noteEn,String notePt,boolean def) {
        add.accept(new Ui.Setting(a,"⚙️",tr(a,en,pt),null).toggle(a,get(a,id,key,def?1:0)!=0,(b,on)->set(a,id,key,on?1:0))
            .note(tr(a,noteEn,notePt)));
    }
    static void choice(Activity a,String id,Consumer<Ui.Setting> add,Runnable refresh,String key,String en,String pt,String[] labels,int def) {
        int value=Math.max(0,Math.min(labels.length-1,get(a,id,key,def)));
        String title=tr(a,en,pt);
        add.accept(new Ui.Setting(a,"🎮",title,v->new dev.peanuts.ui.Sheet(a).setTitle(title)
            .setSingleChoiceItems(labels,value,(d,w)->{d.dismiss();set(a,id,key,w);refresh.run();})
            .setNegativeButton(tr(a,"Cancel","Cancelar"),null).show()).value(labels[value]).chevron(a));
    }
    static void rows(Activity a,String id,Consumer<Ui.Setting> add,Runnable refresh) {
        flag(a,id,add,"mc7_mali_profiles","Mali game profiles","Perfis Mali por jogo","Cherry compatibility settings for supported games","Correções de compatibilidade do Cherry para jogos compatíveis",true);
        choice(a,id,add,refresh,"mc7_tex_detail","Texture detail","Detalhes das texturas",new String[]{tr(a,"Full (original)","Completo (original)"),tr(a,"Softer","Suave"),tr(a,"Softest","Mais suave")},0);
        choice(a,id,add,refresh,"mc7_bc_mode","BCn decoder","Decodificador BCn",new String[]{tr(a,"Game profile","Perfil do jogo"),"CPU","GPU",tr(a,"Automatic","Automático")},0);
        flag(a,id,add,"mc7_astc","ASTC conversion (lossy)","Conversão ASTC (com perda)","Optional compression; disabled by default","Compressão opcional; desativada por padrão",false);
        flag(a,id,add,"mc7_low_ram","Low RAM profile","Perfil Low RAM","Enable the game's low-RAM limits; no forced resolution change","Ativa os limites de memória do jogo; sem reduzir a resolução",false);
        flag(a,id,add,"mc7_fileback","File-backed shader pools","Pools de shaders em arquivo","Can reduce RAM use; storage reads can cause stutter","Pode economizar RAM; leituras podem causar travadas",false);
        flag(a,id,add,"mc7_thermal","Hold 30 fps when hot","Limitar a 30 FPS quando aquecer","Optional thermal pacing","Limite térmico opcional",false);
        if(PREDICT)flag(a,id,add,"mc7_predict","Predict unseen pipelines","Antecipar pipelines inéditos","Experimental background prediction","Predição experimental em segundo plano",false);
        if(FXAA)flag(a,id,add,"mc7_fxaa","FXAA filter","Filtro FXAA","Optional anti-aliasing","Suavização de serrilhado opcional",false);
        if(KEEP_GPU)flag(a,id,add,"mc7_keep_gpu","Keep GPU clock up","Manter frequência da GPU","May increase power use and temperature","Pode elevar consumo e temperatura",false);
    }
    static void put(List<String> env,String k,int v) {
        env.removeIf(x->x.startsWith(k+"="));env.add(k+"="+v);
    }
    static void env(Context c,String id,List<String> env) {
        boolean fc="0100C49025D3E000".equals(id);
        boolean profiles=get(c,id,"mc7_mali_profiles",1)!=0;
        int bc=0,alias=0;
        if(profiles) {
            switch(id) {
                case "0100C49025D3E000":
                    bc=1;alias=1;
                    put(env,"DM_VK_TBUF_GW",0);
                    put(env,"DM_VK_MALI_UPLOAD_OPT",1);put(env,"DM_VK_MALI_ARCH_OPT",1);put(env,"DM_VK_MALI_HOST_CACHED",1);
                    break;
                case "01007EF00011E000":
                    put(env,"DM_VK_TBUF_GW",0);put(env,"DM_VK_MALI_PASS_DUP_NULL",1);
                    put(env,"DM_VK_MALI_UPLOAD_OPT",1);put(env,"DM_VK_MALI_ARCH_OPT",1);put(env,"DM_VK_MALI_HOST_CACHED",1);
                    break;
                case "010075101EF84000":
                    put(env,"DM_VK_TBUF_GW",0);put(env,"DM_VK_CLASSIC_RP",1);break;
                case "0100AD80208A8000":
                    put(env,"DM_VK_MALI_CLIP_EMU",1);put(env,"DM_VK_TBUF_GW",1);put(env,"DM_VK_CLASSIC_RP",1);break;
                case "0100F7E00C70E000":
                    put(env,"DM_VK_CLASSIC_RP",0);put(env,"DM_VK_TBUF_GW",1);break;
                default: break;
            }
        }
        int mode=get(c,id,"mc7_bc_mode",0);
        put(env,"DM_VK_MALI_BC_DECODE",mode==0?bc:Math.max(0,Math.min(2,mode-1)));
        put(env,"DM_VK_MALI_BC_ALIAS",alias);
        put(env,"DM_VK_MALI_TEX_OUTPUT",get(c,id,"mc7_astc",0)!=0?1:0);
        boolean saver=ram(c,id);
        put(env,"DM_VK_RAM_SAVER",saver?1:0);
        if(saver){put(env,"DM_VK_IMGMEM_BLOCK_MB",16);put(env,"DM_VK_IMG_HOLD",1);put(env,"DM_VK_COMPILER_BG_CORES",1);}
        else put(env,"DM_VK_IMG_HOLD",0);
        int td=Math.max(0,Math.min(2,get(c,id,"mc7_tex_detail",0)));
        put(env,"DM_VK_TEX_SOFT",td>0?1:0);
        if(td>0)put(env,"DM_VK_TEX_SOFT_LEVELS",td);
        // No resolution override, VRS, or lossy texture mode by default.
        if(get(c,id,"mc7_low_ram",0)!=0)put(env,"DM_VK_LOW_RAM",1);
        boolean fileback=get(c,id,"mc7_fileback",0)!=0;
        put(env,"DM_MEM_FILEBACK",fileback?1:0);
        if(fileback){env.removeIf(x->x.startsWith("DM_MEM_FILEBACK_KINDS="));env.add("DM_MEM_FILEBACK_KINDS=shader");}
        if(PREDICT)put(env,"DM_VK_PREDICT",get(c,id,"mc7_predict",0));
        if(FXAA && get(c,id,"mc7_fxaa",0)!=0){put(env,"DM_VK_FSR",0);put(env,"DM_VK_PRESENT_SGSR",0);put(env,"DM_VK_PRESENT_FXAA",1);}
        if(KEEP_GPU)put(env,"DM_VK_ADPF_SPAN_ANY",get(c,id,"mc7_keep_gpu",0));
        if(get(c,id,"mc7_thermal",0)!=0)put(env,"DM_THERMAL_CAP",1);
    }
    static void warn(Activity a) {
        ActivityManager am=(ActivityManager)a.getSystemService(Context.ACTIVITY_SERVICE);
        if(am==null)return;
        ActivityManager.MemoryInfo m=new ActivityManager.MemoryInfo();am.getMemoryInfo(m);
        long free=m.availMem>>20;
        if(free<3072)a.runOnUiThread(()->Toast.makeText(a,tr(a,"Low available RAM: ","RAM disponível baixa: ")+free+" MiB",Toast.LENGTH_LONG).show());
    }
}
'''
for k,v in [('PREDICT','DM_VK_PREDICT'),('FXAA','DM_VK_PRESENT_FXAA'),('KEEP_GPU','DM_VK_ADPF_SPAN_ANY')]:
    cls=cls.replace('__'+k+'__','true' if supports[v] else 'false')
(j/'Mc7MaliOptions.java').write_text(cls)
# Replace the previous unconditional RAM saver default and flash-backed pools.
f=j/'GameActivity.java'
s=f.read_text()
start='        // MC7 Mali: preserve complete texture detail; RAM saver controls allocations.'
end='        if ("0100C49025D3E000".equals(id)) env.add("DM_MEM_FILEBACK_KINDS=shader");'
assert s.count(start)==s.count(end)==1
a=s.index(start);b=s.index(end,a)+len(end)
s=s[:a]+s[b:]
old='        if (Prefs.ramSaver(this, id)) { env.add("DM_MEM_FILEBACK=1"); env.add("DM_MEM_FILEBACK_KINDS=shader,texture"); }'
assert s.count(old)==1
# Leave existing trailing comment harmless; actual settings handled once.
s=s.replace(old,'        Mc7MaliOptions.env(this,id,env); Mc7MaliOptions.warn(this);')
f.write_text(s)
edit('Prefs.java','static boolean ramSaver(Context c, String titleId) { return of(c).getBoolean(gameKey("ram_saver", titleId), false); }','static boolean ramSaver(Context c, String titleId) { return Mc7MaliOptions.ram(c,titleId); }')
edit('Prefs.java','"res_scale", "lsfg"}','"res_scale", "lsfg", "mc7_mali_profiles", "mc7_tex_detail", "mc7_bc_mode", "mc7_astc", "mc7_low_ram", "mc7_fileback", "mc7_thermal", "mc7_predict", "mc7_fxaa", "mc7_keep_gpu"}')
edit('GameSettings.java','                .says("Texture data in a file: needs GBs free", "Texture data in compressed RAM"));','                .says("RAM saver: smaller allocation blocks", "Normal allocation policy"));\n        Mc7MaliOptions.rows(a,id,row -> advanced.add(row),again);')
# Port the donor backup core; retain Peanuts' own SaveStore and lock logic.
shutil.copyfile(donor/'UpdateBackup.java',j/'UpdateBackup.java')
backup=r'''package dev.nxnative.android;
import android.app.Activity;
import android.content.Context;
import android.os.Environment;
import java.io.File;
import java.text.SimpleDateFormat;
import java.util.*;
final class Mc7Backup {
    private Mc7Backup(){}
    static boolean automatic(Context c){return Prefs.of(c).getBoolean("mc7_backup_updates",true);}
    static void automatic(Context c,boolean on){Prefs.of(c).edit().putBoolean("mc7_backup_updates",on).apply();}
    static void run(Activity a,Runnable proceed){
        android.app.AlertDialog wait=new dev.peanuts.ui.Sheet(a).setMessage(Mc7MaliOptions.tr(a,"Backing up saves…","Criando backup dos saves…")).setCancelable(false).show();
        Context c=a.getApplicationContext();
        new Thread(()->{
            String summary;
            boolean complete;
            try {
                List<UpdateBackup.Item> items=new ArrayList<>();
                Set<String> seen=new HashSet<>();
                for(Game g:Game.load(c)){
                    File save=Folders.save(c,g);
                    if(save==null)continue;
                    File backups=SaveUi.backups(g);
                    boolean writable=Environment.isExternalStorageManager()&&SaveZip.writable(backups);
                    for(Users.User u:Users.list(c)){
                        File f=Users.saveDir(save,u.uid);
                        if(!seen.add(SaveStore.canon(f)))continue;
                        items.add(new UpdateBackup.Item(g.titleId,g.name,u.uid.equals(Users.FIRST)?"":u.uid.substring(0,Math.min(8,u.uid.length())),f,save,backups,writable));
                    }
                }
                List<UpdateBackup.Result> results=UpdateBackup.run(items,AppStorage.root(c),new SimpleDateFormat("yyyyMMdd-HHmmss",Locale.ROOT).format(new Date()),it->SaveUi.busy(it.titleId),null);
                int n=0;
                StringBuilder problems=new StringBuilder();
                for(UpdateBackup.Result r:results){
                    if(r.outcome==UpdateBackup.Outcome.BACKED_UP||r.outcome==UpdateBackup.Outcome.UNCHANGED)n++;
                    else if(r.outcome!=UpdateBackup.Outcome.EMPTY)problems.append("\n").append(r.item.name).append(": ").append(r.outcome).append(" ").append(r.detail==null?"":r.detail);
                }
                complete=problems.length()==0;
                summary=Mc7MaliOptions.tr(c,"Saves secured: ","Saves protegidos: ")+n+problems;
            } catch(Exception ex){complete=false;summary=ex.toString();}
            final boolean ok=complete;final String msg=summary;
            a.runOnUiThread(()->{
                if(a.isFinishing()||a.isDestroyed())return;
                wait.dismiss();
                dev.peanuts.ui.Sheet d=new dev.peanuts.ui.Sheet(a).setTitle(Mc7MaliOptions.tr(a,"Save backup","Backup dos saves")).setMessage(msg);
                if(proceed!=null){
                    d.setNegativeButton(Mc7MaliOptions.tr(a,"Cancel","Cancelar"),null);
                    d.setPositiveButton(ok?Mc7MaliOptions.tr(a,"Continue","Continuar"):Mc7MaliOptions.tr(a,"Continue without full backup","Continuar sem backup completo"),(x,w)->proceed.run());
                }else d.setPositiveButton("OK",null);
                d.show();
            });
        },"mc7-save-backup").start();
    }
}
'''
(j/'Mc7Backup.java').write_text(backup)
edit('MainActivity.java','        upd.addView(updateRow.view);','''        upd.addView(updateRow.view);
        upd.addView(new Ui.Setting(this,"💾",Mc7MaliOptions.tr(this,"Back up saves now","Fazer backup dos saves agora"),v->Mc7Backup.run(this,null)).chevron(this).view);
        upd.addView(new Ui.Setting(this,"💾",Mc7MaliOptions.tr(this,"Back up before in-app updates","Backup antes das atualizações pelo app"),null).toggle(this,Mc7Backup.automatic(this),(b,on)->Mc7Backup.automatic(this,on)).view);''')
edit('Updater.java','                install(a, got);','                if(Mc7Backup.automatic(a))Mc7Backup.run(a,()->install(a,got)); else install(a,got);')
report={'supported_optional_backend_readers':supports,'features':['RAM saver toggle','texture detail','BCn CPU/GPU/auto','ASTC opt-in','low RAM','shader fileback','Mali game profiles','thermal option','memory warning','save backup before in-app install and manual action'],'note':'Unsupported S2-only controls are not shown. External APK installations cannot invoke automatic backup.'}
(o/'mali-options-report.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report,indent=2))
