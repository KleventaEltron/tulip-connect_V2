import argparse,os,subprocess,tempfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--cc',default='cc');a=p.parse_args();r=Path(__file__).resolve().parents[2]
cc=[a.cc]+(['cc'] if Path(a.cc).stem.lower()=='zig' else [])
with tempfile.TemporaryDirectory() as d:
 exe=Path(d)/('install.exe' if os.name=='nt' else 'install')
 subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror','-I'+str(r/'src/files/s2'),str(r/'src/files/s2/s2_installation.c'),str(r/'tests/s2_installation/test_installation.c'),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)

with tempfile.TemporaryDirectory() as d:
 exe=Path(d)/('hardware.exe' if os.name=='nt' else 'hardware')
 subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror','-I'+str(r/'tests/s2_token_store_same54/stubs'),'-I'+str(r/'src'),'-I'+str(r/'src/files/s2'),str(r/'src/files/s2/s2_installation.c'),str(r/'src/files/s2/s2_installation_same54.c'),str(r/'tests/s2_installation/test_same54.c'),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)

# Disabled builds still persist/report intent, but explicitly report unavailable.
with tempfile.TemporaryDirectory() as d:
 exe=Path(d)/('hardware-off.exe' if os.name=='nt' else 'hardware-off')
 subprocess.run(cc+['-std=c99','-DTULIP_S2_COMM_TEST_ENABLE=0','-Wall','-Wextra','-Werror','-I'+str(r/'tests/s2_token_store_same54/stubs'),'-I'+str(r/'src'),'-I'+str(r/'src/files/s2'),str(r/'src/files/s2/s2_installation.c'),str(r/'src/files/s2/s2_installation_same54.c'),str(r/'tests/s2_installation/test_same54.c'),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
