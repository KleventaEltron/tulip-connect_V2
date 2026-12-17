"""Compile the actual Harmony DNS query sender against controlled UDP/network IO."""
import argparse,os,subprocess,tempfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--cc',default=os.environ.get('CC','cc'));a=p.parse_args()
r=Path(__file__).resolve().parents[2]
s=(r/'src/config/default/library/tcpip/src/dns.c').read_text()
start=s.index('static TCPIP_DNS_RESULT _DNS_Send_Query(TCPIP_DNS_DCPT* pDnsDcpt, TCPIP_DNS_HASH_ENTRY* pDnsHE)\n{')
end=s.index('\n}\n',start)+3
cc=[a.cc]+(['cc'] if Path(a.cc).stem.lower()=='zig' else [])
with tempfile.TemporaryDirectory(prefix='tulip-dns-query-') as d:
 d=Path(d);unit=d/'test.c';exe=d/('test.exe' if os.name=='nt' else 'test')
 unit.write_text((r/'tests/dns_query/stubs.c').read_text()+'\n'+s[start:end]+'\n'+(r/'tests/dns_query/cases.c').read_text())
 subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror',*(['-Wno-self-assign'] if Path(a.cc).stem.lower()=='zig' else []),str(unit),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
