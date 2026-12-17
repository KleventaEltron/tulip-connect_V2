import argparse,os,subprocess,tempfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--cc',default=os.environ.get('CC','cc'));a=p.parse_args()
r=Path(__file__).resolve().parents[2];source=(r/'src/config/default/library/tcpip/src/tcp.c').read_text()
start=source.index('bool TCPIP_TCP_DiagnosticsGet(');end=source.index('\n}',start)+2
cc=[a.cc]+(['cc'] if Path(a.cc).stem.lower()=='zig' else [])
with tempfile.TemporaryDirectory(prefix='tulip-tcp-diag-') as d:
 d=Path(d);(d/'tcp.h').write_text('typedef int TCP_SOCKET;\n')
 (d/'tcp_diagnostics.h').write_text((r/'src/config/default/library/tcpip/tcp_diagnostics.h').read_text())
 unit=d/'test.c';exe=d/('test.exe' if os.name=='nt' else 'test')
 unit.write_text((r/'tests/tcp_diagnostics/test.c').read_text().replace('/* FUNCTION */',source[start:end]))
 subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror','-I'+str(d),str(unit),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
