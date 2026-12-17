import argparse,os,subprocess,tempfile,re
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--cc',default=os.environ.get('CC','cc'));a=p.parse_args()
r=Path(__file__).resolve().parents[2];s=(r/'src/config/default/net_pres/pres/net_pres_enc_glue.c').read_text()
h=(r/'src/config/default/net_pres/pres/net_pres_enc_glue.h').read_text()
functions=[]
for sig in ['int NET_PRES_EncGlue_StreamClientReceiveCb0(', 'int NET_PRES_EncGlue_StreamClientSendCb0(', 'bool NET_PRES_EncProviderStreamClientOpen0(']:
 start=s.index(sig);end=s.index('\n}',start)+2;functions.append(s[start:end])
macro=next(l for l in h.splitlines() if l.startswith('#define NET_PRES_SNI_HOST_NAME'))
cc=[a.cc]+(['cc'] if Path(a.cc).stem.lower()=='zig' else [])
with tempfile.TemporaryDirectory(prefix='tulip-logging-tls-') as d:
 d=Path(d);src=d/'test.c';exe=d/('test.exe' if os.name=='nt' else 'test')
 src.write_text((r/'tests/logging_tls/stubs.c').read_text()+'\n'+macro+'\n'+'\n'.join(functions)+'\n'+(r/'tests/logging_tls/cases.c').read_text())
 subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror',str(src),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
