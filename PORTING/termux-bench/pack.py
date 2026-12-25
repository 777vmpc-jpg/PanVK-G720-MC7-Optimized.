#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes the Termux test from a dump of the user's own (MC7_SHADER_DUMP=1): python3 -I pack.py <dump dir> <the same through drv.c> <work dir> <bench for this PC> <malioc or -> <ICD json of a software GPU>
Every pixel shader gets a vertex shader that fills its inputs. Each is run on the software GPU first, small, with the data the phone will get: what does not end there is left out."""
import struct,sys,glob,os,subprocess,json,re
from concurrent.futures import ThreadPoolExecutor
dump,drv,work,bench,malioc,icd=sys.argv[1:7]
here=os.path.dirname(os.path.abspath(__file__));o=work+'/mc7teste';os.makedirs(o,exist_ok=True)
def words(p):
    b=open(p,'rb').read();return struct.unpack('<%dI'%(len(b)//4),b)
def read(p):
    w=words(p);T={};C={};D={};V={};P={};stage=None;loops=0;caps=set();st=[];i=5
    while i<len(w):
        op,n=w[i]&0xffff,w[i]>>16;a=w[i+1:i+n]
        if op==15:stage=a[0]
        elif op==17:caps.add(a[0])
        elif op==71:D.setdefault(a[0],{})[a[1]]=a[2:]
        elif 19<=op<=33:T[a[0]]=(op,)+a[1:]
        elif op==59:V[a[1]]=(a[0],a[2])
        elif op==246:loops+=1
        elif op==65:P[a[1]]=a[2]
        elif op==62:st.append(a[0])
        elif op==99 or 227<=op<=242:return None   # writes to pictures or buffers: on the phone one of these stopped the GPU
        i+=n
    if stage!=4 or 5301 in caps:return None
    if any(V.get(P.get(s,s),(0,0))[1] in(2,12) for s in st):return None
    bind=[];ins=[];outs=0
    for v,(pt,sc) in V.items():
        t=T[pt][2];x=T[t];d=D.get(v,{})
        if sc==1 and 30 in d:
            if x[0]!=23 or T[x[1]][0]!=22:return None
            ins.append((d[30][0],x[2]))
        elif sc==3 and 30 in d:outs=max(outs,d[30][0]+1)
        elif sc==9:return None
        elif sc in(0,2,12):
            b=d[33][0]
            if d[34][0]:return None
            if x[0]==27:
                m=T[x[1]];dim,depth,arr,ms=m[2],m[3]==1,m[4],m[5];u=T[m[1]][0]==21
                k={(1,0):0,(1,1):1,(3,0):2,(3,1):3,(2,0):4}.get((dim,arr))
                if k is None:return None
                if depth:
                    if dim!=1:return None
                    k=6 if arr else 5
                if u:
                    if k:return None
                    k=7
                if ms:k=8
                bind.append((b,k))
            elif x[0]==30:bind.append((b,-2 if sc==12 or 3 in D.get(t,{}) else -1))
            else:return None
    if not outs or outs>2:return None
    return bind,ins,outs,loops
VEC={1:'float',2:'vec2',3:'vec3',4:'vec4'}
def cost(p):
    if malioc=='-':return 0
    q=subprocess.run([malioc,'--vulkan','--core','Mali-G720','--fragment','--format','json',p],capture_output=True,text=True)
    try:
        v=json.loads(q.stdout)['shaders'][0]['variants'][0]['performance'];return max(x for x in v['longest_path_cycles']['cycle_count'] if x)
    except Exception:return 0
def one(p):
    n=os.path.basename(p)[:-4];r=read(p)
    if not r:return None
    b,ins,outs,loops=r
    g='#version 450\n'+''.join('layout(location=%d) out %s v%d;\n'%(l,VEC[c],l) for l,c in ins)+'void main(){vec2 p=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2);gl_Position=vec4(p*2.0-1.0,0.0,1.0);vec4 q=vec4(p*(1.0+0.25*0.0),0.5,1.0);\n'+''.join('v%d=%s;\n'%(l,'q'+{1:'.x',2:'.xy',3:'.xyz',4:''}[c]) for l,c in ins)+'}\n'
    open('%s/%s.vs.vert'%(work,n),'w').write(g)
    subprocess.run(['glslangValidator','-V','--target-env','vulkan1.0','%s/%s.vs.vert'%(work,n),'-o','%s/%s.vert'%(o,n)],check=True,stdout=subprocess.DEVNULL)
    a,b2=open(p,'rb').read(),open('%s/%s.spv'%(drv,n),'rb').read();open('%s/%s.frag'%(o,n),'wb').write(a)
    if a!=b2:open('%s/%s.drv'%(o,n),'wb').write(b2)
    return n,outs,loops,cost(p),b,int(a!=b2)
with ThreadPoolExecutor(os.cpu_count()) as ex:got=[x for x in ex.map(one,sorted(glob.glob(dump+'/*.spv'))) if x]
subprocess.run(['glslangValidator','-V','--target-env','vulkan1.0',here+'/nada.frag','-o',o+'/nada.frag'],check=True,stdout=subprocess.DEVNULL)
open(work+'/nada.vs.vert','w').write('#version 450\nlayout(location=0) out vec4 v;void main(){vec2 p=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2);gl_Position=vec4(p*2.0-1.0,0.0,1.0);v=vec4(p,0.5,1.0);}\n')
subprocess.run(['glslangValidator','-V','--target-env','vulkan1.0',work+'/nada.vs.vert','-o',o+'/nada.vert'],check=True,stdout=subprocess.DEVNULL)
def line(x,fill):return '%s %d %d %d %d %d %s'%(x[0],x[1],fill,x[5],round(x[3]*100),len(x[4]),' '.join('%d %d'%b for b in x[4]))
first=['nada 1 0 0 0 0 ','nada 2 0 0 0 0 ']
# with ones only where nothing loops: a count read from there would be a thousand million
want=[line(x,1 if not x[2] else 0) for x in sorted(got,key=lambda x:-x[3])]
def screen(k):
    d='%s/s%d'%(work,k[0]);os.makedirs(d,exist_ok=True)
    for f in os.listdir(o):
        if not f.endswith('.txt') and not os.path.exists(d+'/'+f):os.symlink(os.path.abspath(o)+'/'+f,d+'/'+f)
    left=k[1];good=[]
    while left:
        open(d+'/list.txt','w').write('\n'.join(first+left)+'\n')
        q=subprocess.run([bench,d,'0','16','9'],capture_output=True,text=True,env=dict(os.environ,VK_ICD_FILENAMES=icd))
        ok=set(m[1] for m in re.finditer(r'^\d+ (\w+) \d \d [\d.]+ [\d.]+ .*$',q.stdout,re.M))
        took=[l for l in left if l.split()[0] in ok];good+=took
        if 'FIM' in q.stdout:
            print('left out:',[l.split()[0] for l in left if l not in took]);break
        i=len(took);print('does not end:',left[i].split()[0] if i<len(left) else '-');left=left[i+1:]
    return good
n=4
with ThreadPoolExecutor(n) as ex:good=sum(ex.map(screen,[(k,want[k::n]) for k in range(n)]),[])
good=[l for l in want if l in set(good)]
open(o+'/list.txt','w').write('\n'.join(first+good)+'\n')
keep=set(l.split()[0] for l in first+good)
for f in os.listdir(o):
    if f!='list.txt' and f.rsplit('.',1)[0] not in keep:os.remove(o+'/'+f)
print(len(got),'usable,',len(good),'in the test')
