"""mk_cs.py: compile pwr_cs.hlsl (MS d3dcompiler_47 under wine) into ../asi/pwr_cs.h"""
import os,subprocess,sys
from concurrent.futures import ThreadPoolExecutor
H=os.path.dirname(os.path.abspath(__file__)); T=os.path.expanduser('~/projects/kcd1-sss/tools')
def one(e):
    out='%s/%s.dxbc'%(H,e)
    if os.path.exists(out): os.replace(out,out+'.prev')
    r=subprocess.run(['wine',T+'/bin/fxc_lite.exe','Z:'+T+'/d3dc/d3dcompiler_47.dll','Z:%s/pwr_cs.hlsl'%H,e,'cs_5_0','8000'],env=dict(os.environ,WINEPREFIX=T+'/wineprefix',WINEDEBUG='-all',FXC_OUT='Z:'+out),capture_output=True,text=True,timeout=90)
    return e,out,(r.stdout+r.stderr).strip()
L=[]
with ThreadPoolExecutor(4) as ex:
    for e,out,msg in ex.map(one,['copy_cs','half_cs','sky_cs','pull_cs','push_cs','last_cs','vis_cs']):
        if not os.path.exists(out): sys.exit('%s: not compiled\n%s'%(e,msg[-900:]))
        b=open(out,'rb').read(); print(e,len(b),'bytes',[l for l in msg.splitlines() if 'warning' in l or 'error' in l][:3])
        L.append('static const BYTE %s[%d] = {\n'%(e,len(b))+'\n'.join(','.join('%d'%x for x in b[i:i+40])+',' for i in range(0,len(b),40))+'\n};\n')
open(H+'/../asi/pwr_cs.h','w').write('/* made by shader/mk_cs.py from shader/pwr_cs.hlsl: do not edit */\n'+''.join(L))
