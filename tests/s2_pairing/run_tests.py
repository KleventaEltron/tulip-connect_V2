import argparse,base64,copy,hashlib,hmac,json,subprocess,tempfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--cc',default='cc');a=p.parse_args();r=Path(__file__).resolve().parents[2];cc=[a.cc]+(['cc'] if Path(a.cc).stem=='zig' else [])
fixture=Path('C:/xampp/htdocs/laravel-tulip-wise-admin/tests/Fixtures/s2-pairing.json')
if fixture.exists():(r/'tests/s2_pairing/portal_fixture.json').write_text(fixture.read_text())
f=json.loads((r/'tests/s2_pairing/portal_fixture.json').read_text());now=f['now_utc']
def b64(b):return base64.b64encode(b).decode()
with tempfile.TemporaryDirectory() as d:
 exe=Path(d)/'pair.exe'
 subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror','-Wno-unused-function','-Wno-misleading-indentation','-I'+str(r/'src/files/s2'),str(r/'tests/s2_pairing/test_pairing.c'),str(r/'src/files/s2/s2_pairing.c'),str(r/'src/files/s2/s2_connection.c'),str(r/'src/files/cJSON.c'),'-lbcrypt','-lm','-o',str(exe)],check=True)
 proc=subprocess.Popen([str(exe)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
 def send(**v):
  proc.stdin.write(json.dumps(v)+'\n');proc.stdin.flush();return json.loads(proc.stdout.readline())
 def start(c):return send(command=c,now=now)
 def response(body,status=200,ms=100):return send(body=body,status=status,now=ms)
 inspect=f['response']['s2_pairing'];pair=f['pair_response']['s2_pairing']
 assert start(inspect)['valid'];q=response(['v1']);assert q['url'].endswith('/v1/endpoint')
 q=response({'name':'CEM','deployment':'LAN'});assert q['url'].endswith('/v1/nodes')
 node='22222222-2222-4222-8222-222222222222'
 assert response([{'id':node,'role':'CEM','brand':'Test','type':'CEM','modelName':'Reference'}])['step']==13
 for key,value in [('schema',3),('serial',0),('serial',1.2),('expires_at',now),('pairing_url','http://cem.local/'),('pairing_url','https://cem.local/v1/'),('pairing_code','x'),('ipv4_override','127.0.0.1'),('network','XX')]:
  c=copy.deepcopy(pair);c[key]=value;assert not start(c)['valid'],(key,value)
 c=copy.deepcopy(pair);c['extra']=1;assert not start(c)['valid']
 for fault in [None,'wrong_code','wrong_role','wrong_leaf','timeout','bad_version','bad_finalize']:
  assert start(pair)['valid'];q=response(['v1']);request=json.loads(q['body']);assert request['nodeIdAlias']=='Room';assert 'token' not in request
  token=pair['pairing_code'].split('-',1)[1].encode();challenge=base64.b64decode(request['clientHmacChallenge']);server_challenge=bytes(range(32,64));leaf=bytes([0x11])*32
  proof=hmac.digest(challenge,token+(bytes([0x33])*32 if fault=='wrong_leaf' else leaf),'sha256')
  if fault=='wrong_code':proof=bytes(32)
  q=response(dict(pairingAttemptId=b64(bytes(range(24))),serverNodeDescription=dict(id=node,role='RM' if fault=='wrong_role' else 'CEM'),serverEndpointDescription=dict(deployment='LAN'),selectedHmacHashingAlgorithm='SHA256',clientHmacChallengeResponse=b64(proof),serverHmacChallenge=b64(server_challenge)),ms=15101 if fault=='timeout' else 101)
  if fault in ['wrong_code','wrong_role','wrong_leaf','timeout']:
   assert not q['valid'];assert not q['authenticated'];continue
  assert q['authenticated'];assert q['url'].endswith('/v1/requestConnectionDetails');assert json.loads(q['body'])['serverHmacChallengeResponse']==b64(hmac.digest(server_challenge,token+leaf,'sha256'))
  q=response(dict(accessToken=b64(bytes(range(32))),initiateSessionUrl='https://session.local/session/',certificateFingerprint={'SHA256':':'.join(['22']*32)}),ms=102)
  assert q['url']=='https://session.local:443/session/'
  q=response(['v2'] if fault=='bad_version' else ['v1'],ms=103)
  if fault=='bad_version':assert not q['valid'];assert json.loads(q['body'])=={'success':False};continue
  assert json.loads(q['body'])=={'success':True}
  q=response(None,status=500 if fault=='bad_finalize' else 204,ms=104)
  assert q['valid']==(fault!='bad_finalize')

 # WAN HMAC binds the DNS domain rather than any certificate fingerprint.
 wan=copy.deepcopy(pair);wan['network']='WAN';wan['pairing_url']='https://cem.example/pairing/'
 assert start(wan)['valid'];q=response(['v1']);request=json.loads(q['body']);challenge=base64.b64decode(request['clientHmacChallenge']);nonce=bytes(range(32,64));token=wan['pairing_code'].split('-',1)[1].encode()
 q=response(dict(pairingAttemptId=b64(bytes(range(24))),serverNodeDescription=dict(id=node,role='CEM'),serverEndpointDescription=dict(deployment='WAN'),selectedHmacHashingAlgorithm='SHA256',clientHmacChallengeResponse=b64(hmac.digest(challenge,token+b'cem.example','sha256')),serverHmacChallenge=b64(nonce)),ms=101)
 assert q['authenticated'] and json.loads(q['body'])['serverHmacChallengeResponse']==b64(hmac.digest(nonce,token+b'cem.example','sha256'))
 proc.stdin.close();assert proc.wait()==0

 # Execute the actual portable C pairing state machine against a real local
 # TLS/HTTP reference responder, not a PIN-to-token shortcut.
 import importlib.util,sys,threading,socket,ssl,http.client,time
 from cryptography import x509
 from cryptography.hazmat.primitives import serialization
 sys.path.insert(0,str(r/'tools/s2_comm_test'))
 spec=importlib.util.spec_from_file_location('bench',r/'tools/s2_comm_test/server.py');bench=importlib.util.module_from_spec(spec);spec.loader.exec_module(bench)
 directory=Path(d)/'cem'
 with socket.socket() as sock:sock.bind(('127.0.0.1',0));port=sock.getsockname()[1]
 bench.initialize(directory,'127.0.0.1','cem-test.invalid',port,header_path=Path(d)/'fixture.h')
 import yaml
 from jsonschema import Draft7Validator,FormatChecker
 specs=r/'tests/s2_pairing/spec'
 def expand(value,source):
  if isinstance(value,list):return [expand(x,source) for x in value]
  if not isinstance(value,dict):return value
  if '$ref' in value:
   name,fragment=value['$ref'].split('#');target=source.parent/name if name else source
   assert target.resolve().is_relative_to(specs.resolve())
   node=yaml.safe_load(target.read_text())
   for key in fragment.strip('/').split('/'):node=node[key]
   return expand(node,target)
  return {key:expand(v,source) for key,v in value.items()}
 def validate(path,method,body,code=None):
  if '/pairing/v1/' in path:name='s2-connect-pairing.yml';path=path.split('/pairing/v1',1)[1]
  elif path.startswith('/v1/'):name='s2-connect-session-init.yml';path=path[3:]
  else:return
  source=specs/name;operation=yaml.safe_load(source.read_text())['paths'][path][method.lower()]
  container=operation.get('requestBody',{}) if code is None else operation['responses'].get(str(code),{})
  schema=container.get('content',{}).get('application/json',{}).get('schema')
  if schema:Draft7Validator(expand(schema,source),format_checker=FormatChecker()).validate(body)
 server=bench.create_server(directory,'127.0.0.1',pairing_code='Room-A1b2C3');thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
 context=ssl.create_default_context(cafile=str(directory/'ca.pem'))
 # Regression: version GET must not silently close a reusable HTTP/1.1 channel.
 reuse=http.client.HTTPConnection('cem-test.invalid',port)
 reuse.sock=context.wrap_socket(socket.create_connection(('127.0.0.1',port)),server_hostname='cem-test.invalid')
 original_socket=reuse.sock
 for path in ['/pairing/','/pairing/v1/endpoint','/pairing/v1/nodes']:
  reuse.request('GET',path);reply=reuse.getresponse();assert reply.status==200 and not reply.will_close;reply.read();assert reuse.sock is original_socket
 reuse.request('GET','/pairing/',headers={'Connection':'close'});reply=reuse.getresponse();assert reply.status==200 and reply.getheader('Connection')=='close' and reply.will_close;reply.read();reuse.close()

 leaf=x509.load_pem_x509_certificate((directory/'server.pem').read_bytes()).public_bytes(serialization.Encoding.DER)
 root=x509.load_pem_x509_certificate((directory/'ca.pem').read_bytes()).public_bytes(serialization.Encoding.DER)
 command=copy.deepcopy(pair);command.update(pairing_url=f'https://cem-test.invalid:{port}/pairing/',network='LAN',node_id='',ipv4_override='192.168.0.10',pairing_code='Room-A1b2C3',expires_at=int(time.time())+300)
 proc=subprocess.Popen([str(exe)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True)
 try:
  started=time.monotonic()
  q=send(command=command,now=int(time.time()),leaf=hashlib.sha256(leaf).hexdigest(),root=hashlib.sha256(root).hexdigest())
  while 'url' in q:
   from urllib.parse import urlsplit
   url=urlsplit(q['url']);validate(url.path,q['method'],json.loads(q['body']) if q['body'] else None);connection=http.client.HTTPConnection(url.hostname,url.port)
   connection.sock=context.wrap_socket(socket.create_connection(('127.0.0.1',port)),server_hostname=url.hostname)
   headers={'Content-Type':'application/json'}
   if q['bearer']:headers['Authorization']='Bearer '+q['bearer']
   connection.request(q['method'],url.path,body=q['body'],headers=headers);reply=connection.getresponse();raw=reply.read();code=reply.status;connection.close()
   validate(url.path,q['method'],json.loads(raw) if raw else None,code)
   q=response(json.loads(raw) if raw else None,status=code,ms=int((time.monotonic()-started)*1000))
   assert q['valid'],q
  assert q['step']==13 and q['authenticated']
  assert server.state.config['client']=='11111111-1111-4111-8111-111111111111'
  # Learned token is immediately usable for the standard session API.
  def post(path,body,bearer):
   connection=http.client.HTTPConnection('cem-test.invalid',port);connection.sock=context.wrap_socket(socket.create_connection(('127.0.0.1',port)),server_hostname='cem-test.invalid')
   connection.request('POST',path,json.dumps(body),{'Content-Type':'application/json','Authorization':'Bearer '+bearer});reply=connection.getresponse();raw=reply.read();code=reply.status;connection.close();return code,json.loads(raw) if raw else None
  code,session=post('/v1/initiateSession',dict(clientNodeId=server.state.config['client'],serverNodeId=server.state.config['server'],supportedS2MessageVersions=['v1.0.0'],supportedCommunicationProtocols=['WebSocket']),server.state.data['active']);assert code==200
  code,communication=post('/v1/confirmAccessToken',{},session['accessToken']);assert code==200 and communication['websocketUrl'].startswith('wss://')
  code,_=post('/v1/unpair',dict(clientNodeId=server.state.config['client'],serverNodeId=server.state.config['server']),server.state.data['active']);assert code==204 and not server.state.data['active']
 finally:
  proc.stdin.close();proc.wait();server.shutdown();server.server_close();thread.join()
 print('PASS: tagged normative OpenAPI validates actual pairing requests/responses.')
 print('PASS: actual portable C engine completed mutual HMAC pairing over real local TLS/HTTP; learned identity/token passed session rotation and protocol unpair.')
 print('PASS: portal inspect/pair fixtures, bounds, real SHA256 HMAC both directions, wrong code/leaf/role, timeout, version negotiation, finalization.')


with tempfile.TemporaryDirectory() as d:
 exe=Path(d)/'receipt.exe'
 subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror','-Wno-unused-function','-Wno-misleading-indentation','-I'+str(r/'tests/s2_token_store_same54/stubs'),'-I'+str(r/'src'),'-I'+str(r/'src/files/s2'),str(r/'tests/s2_pairing/test_receipt.c'),str(r/'src/files/s2/s2_pair_receipt.c'),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)

# Compile the actual cooperative owner with deterministic network/TLS providers.
# Protocol crypto and real TLS/HTTP are independently covered above.
source=(r/'src/app_s2_pairing_tasks.c').read_text();source=source[source.index('typedef enum'):]
a=source.index('static bool hmac(');brace=source.index('{',a);b=brace+1;depth=1
while depth:
 depth+=(source[b]=='{')-(source[b]=='}');b+=1
source=source[:a]+'static bool hmac(const uint8_t *k,size_t kn,const uint8_t *m,size_t mn,uint8_t out[32]){(void)k;(void)kn;(void)m;(void)mn;memset(out,0,32);return true;}'+source[b:]
hardware=(r/'tests/s2_connection/hardware_stubs.c').read_text().replace('assert((at>=304&&at<1020)||(at>=3072&&at<3788)||(at>=1024&&at<1592)||(at>=2048&&at<2616));','assert(at>=148&&at<236);')
with tempfile.TemporaryDirectory() as d:
 src=Path(d)/'app.c';src.write_text((r/'tests/s2_pairing/app_stubs.c').read_text()+hardware+source+(r/'tests/s2_pairing/app_main.c').read_text())
 exe=Path(d)/'app.exe'
 subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror','-Wno-unused-function','-Wno-misleading-indentation','-I'+str(r/'tests/s2_token_store_same54/stubs'),'-I'+str(r/'tests/app_s2_session/stubs'),'-I'+str(r/'src'),'-I'+str(r/'src/files/s2'),str(src),str(r/'src/files/s2/s2_pairing.c'),str(r/'src/files/s2/s2_connection.c'),str(r/'src/files/s2/s2_pair_receipt.c'),str(r/'src/files/cJSON.c'),'-lm','-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
