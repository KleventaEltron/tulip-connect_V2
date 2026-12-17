import argparse,base64,hashlib,json,os,subprocess,tempfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--cc',default='cc');a=p.parse_args();r=Path(__file__).resolve().parents[2]
cc=[a.cc]+(['cc'] if Path(a.cc).stem.lower()=='zig' else [])
ca=bytes([0x30])+bytes(range(1,64))
body=dict(schema=1,request_id='00112233-4455-4677-8899-aabbccddeeff',host='cem.example.local',port=8443,api_path='/v1',ipv4_override='192.168.0.50',client_node_id='11111111-1111-4111-8111-111111111111',server_node_id='22222222-2222-4222-8222-222222222222',initial_access_token=base64.b64encode(bytes(range(32))).decode(),ca_der_base64=base64.b64encode(ca).decode(),reset_pairing=False)
portal=json.loads((r/'tests/s2_connection/portal_fixture.json').read_text())
cases=[dict(valid=True,body=body),dict(valid=True,body=portal['response']['s2_connection'])]
for key,value in [('host','192.168.0.1'),('host','UPPER.local'),('host','x'*64+'.local'),('port',0),('port',1.5),('api_path','/v2'),('api_path','/../v1'),('ipv4_override','127.0.0.1'),('ipv4_override','192.168.001.1'),('initial_access_token','1234'),('ca_der_base64',base64.b64encode(bytes(449)).decode()),('reset_pairing',1),('request_id','00000000-0000-0000-0000-000000000000')]:
 b=dict(body);b[key]=value;cases.append(dict(valid=False,body=b))
b=dict(body);del b['server_node_id'];cases.append(dict(valid=False,body=b))
b=dict(body);b['extra']=1;cases.append(dict(valid=False,body=b))
canonical='s2-connection-v1\n'+body['host']+'\n8443\n/v1\n192.168.0.50\n'+body['client_node_id']+'\n'+body['server_node_id']+'\n'+body['ca_der_base64']+'\n'
with tempfile.TemporaryDirectory() as d:
 exe=Path(d)/'connection.exe'
 subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror','-I'+str(r/'src/files/s2'),'-I'+str(r/'tests/s2_connection'),str(r/'src/files/s2/s2_connection.c'),str(r/'src/files/cJSON.c'),str(r/'tests/s2_connection/test_connection.c'),'-lbcrypt','-lm','-o',str(exe)],check=True)
 result=subprocess.run([str(exe)],input=''.join(json.dumps(c)+'\n' for c in cases),text=True,capture_output=True,check=True)
 assert result.stdout.splitlines()[0]==hashlib.sha256(canonical.encode()).hexdigest(),result.stdout
 assert result.stdout.splitlines()[1]==portal['public_digest'],result.stdout
 print('Independent Tulip Website fixture matches firmware parser and public SHA256:',portal['public_digest'])
 print(result.stdout)

# Compile actual bounded hardware facade and credential preparation with only
# hardware/crypto providers substituted; real Windows SHA256 and real journals.
source=(r/'src/files/s2/s2_connection_same54.c').read_text()
source=source[source.index('typedef char layout_check'):]
def replace_function(text,start,replacement):
 begin=text.index(start);brace=text.index('{',begin);end=brace+1;depth=1
 while depth:
  depth+=(text[end]=='{')-(text[end]=='}');end+=1
 return text[:begin]+replacement+text[end:]
source=replace_function(source,'static bool hash(', 'static bool hash(const void *p,size_t n,uint8_t out[32]) {return testHash(p,n,out);}')
source=replace_function(source,'static bool trust(', 'static bool trust(const uint8_t *p,size_t n) {return n>=64&&p[0]==0x30;}')
with tempfile.TemporaryDirectory() as d:
 src=Path(d)/'facade.c';src.write_text('#include "s2_connection_same54.h"\n#include "test_hash.h"\n'+(r/'tests/s2_connection/hardware_stubs.c').read_text()+source+(r/'tests/s2_connection/hardware_main.c').read_text())
 exe=Path(d)/'facade.exe'
 subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror','-I'+str(r/'tests/s2_token_store_same54/stubs'),'-I'+str(r/'src'),'-I'+str(r/'src/files/s2'),'-I'+str(r/'tests/s2_connection'),str(src),str(r/'src/files/s2/s2_connection.c'),str(r/'src/files/s2/s2_token_store.c'),str(r/'src/files/s2/s2_token_store_same54.c'),str(r/'src/files/cJSON.c'),'-lbcrypt','-lm','-o',str(exe)],check=True)
 result=subprocess.run([str(exe)],input=json.dumps(portal['response']['s2_connection'])+'\n',text=True,capture_output=True,check=True)
 import uuid
 expected=[1]+[int.from_bytes(uuid.UUID(portal['response']['s2_connection']['request_id']).bytes[i:i+2],'little') for i in range(0,16,2)]+[int.from_bytes(bytes.fromhex(portal['public_digest'])[i:i+2],'little') for i in range(0,32,2)]+[1]
 report=next(line for line in result.stdout.splitlines() if line.startswith('PORTAL_REPORT26 '))
 assert [int(x) for x in report.split(' ',1)[1].split(',') if x]==expected
 print(result.stdout)
 print('All 26 endpoint report words independently match portal UUID/digest/readiness encoding.')
