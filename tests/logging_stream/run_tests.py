import argparse
import http.client
import io
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
p=argparse.ArgumentParser();p.add_argument('--cc',default=os.environ.get('CC','cc'));a=p.parse_args()
r=Path(__file__).resolve().parents[2];cc=[a.cc]+(['cc'] if Path(a.cc).stem.lower()=='zig' else [])
s=(r/'src/files/logging.c').read_text()
def function(sig):
    start=s.index(sig);line=s[start:].splitlines()[0]
    if line.rstrip().endswith('}'):return line+'\n'
    m=re.search(r'\n}(?:\n|$)',s[start:]);assert m;return s[start:start+m.end()]
parts=['static bool pairingCommand;\n',s[s.index('static LOG_HTTP_TX loggingTx;'):s.index('DEVICE_TYPE DEVICE_TYPE_REQUESTED')],
       s[s.index('static unsigned realtimeStage'):s.index('void getRealTimeDataStatussen')],
       s[s.index('static const uint32_t eep_addrs_8_bit_1'):s.index('bool readServerResponseUpdatedSettingsDone')]]
for sig in ('bool getUpdateSettingsFromServer(', 'static cJSON *loggingParseJson(', 'bool parse_update_settings_from_json(', 'void resetRxBuffer(', 'bool loggingConnectionReusable(', 'bool areUpdateSettingsAvailable(', 'static const char *loggingRequestName(', 'static void loggingReportHttpRejection(', 'bool readServerResponseDone(', 'bool loggingPairingCommand(', 'bool parse_modbus_settings('):
    parts.append(function(sig))
with tempfile.TemporaryDirectory(prefix='logging-stream-') as t:
    t=Path(t);source=t/'stream.c'
    prototypes='bool loggingTransmitBusy(void);\nbool readServerResponseDone(void);\nbool loggingIoFailed(void);\n'
    source.write_text('#include "stubs.h"\n#include <assert.h>\n'+prototypes+'\n'.join(parts)+'\n'+(r/'tests/logging_stream/test_stream.c').read_text())
    exe=t/('test.exe' if os.name=='nt' else 'test')
    subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror','-Wno-unused-function','-DTULIP_S2_COMM_TEST_ENABLE=1','-I'+str(r/'tests/logging_stream'),'-I'+str(r/'src/files'),str(source),str(r/'src/files/logging_http.c'),str(r/'src/files/cJSON.c'),str(r/'src/files/s2/s2_installation.c'),str(r/'src/files/hybrid_heating.c'),'-lm','-o',str(exe)],check=True)
    result=subprocess.run([str(exe)],capture_output=True,text=True)
    if result.returncode:print(result.stdout[-1000:],result.stderr);result.check_returncode()
    # Interim release: inactive S2 commands must not break normal settings/logging.
    disabled=t/'disabled.c'
    disabled.write_text('#include "stubs.h"\n#include <assert.h>\n'+prototypes+'\n'.join(parts)+r'''
int main(void) {
 loggingResponse.status=200;
 const char *commands[]={
  "{\"settings_updates\":[],\"s2_pairing\":{\"pairing_code\":\"SYNTHETIC\"}}",
  "{\"settings_updates\":[],\"s2_connection\":{}}",
  "{\"settings_updates\":[],\"s2_connection\":{},\"s2_connection\":{},\"s2_pairing\":{},\"s2_pairing\":{}}"
 };
 for(unsigned i=0;i<sizeof(commands)/sizeof(commands[0]);i++) {
  strcpy(readBuffer,commands[i]);buffer_len=strlen(readBuffer);loggingFault=false;
  assert(!parse_modbus_settings()&&!loggingIoFailed()&&!loggingPairingCommand());
  assert(!endpointApplies&&!installationApplies&&!applied&&!readBuffer[0]);
 }
 strcpy(readBuffer,"{\"settings_updates\":[{\"modbus_address\":\"0x305\",\"value\":\"1\"}],\"s2_connection\":{}}");
 buffer_len=strlen(readBuffer);loggingFault=false;
 assert(parse_modbus_settings()&&!loggingIoFailed()&&applied==1&&lastAddress==0x305&&lastValue==1&&!endpointApplies);
 puts("S2-disabled release: pairing/endpoint ignored without logging failure; ordinary settings still apply: PASS");
}
''')
    subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror','-Wno-unused-function','-DTULIP_S2_COMM_TEST_ENABLE=0','-I'+str(r/'tests/logging_stream'),'-I'+str(r/'src/files'),str(disabled),str(r/'src/files/logging_http.c'),str(r/'src/files/cJSON.c'),str(r/'src/files/s2/s2_installation.c'),str(r/'src/files/hybrid_heating.c'),'-lm','-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
    main=(r/'src/main.c').read_text()
    gate=t/'main_gate.c'
    gate.write_text('#include "s2/s2_comm_test_config.h"\n'+main[main.index('int main ( void )'):])
    release=subprocess.check_output(cc+['-E','-P','-I'+str(r/'src/files'),str(gate)],text=True)
    for call in ('APP_S2_Initialize','APP_S2_SESSION_Initialize','APP_S2_COMM_TEST_Initialize',
                 'APP_S2_SESSION_Tasks','APP_S2_Tasks','APP_S2_COMM_TEST_Tasks','APP_S2_COMM_TEST_ApplyEnablePolicy'):
        assert call not in release,call
    assert 'NETWORK_MANAGER_Initialize' in release and 'NETWORK_MANAGER_Tasks' in release
    import xml.etree.ElementTree as ET
    configurations=ET.parse(r/'tulip_connect.X/nbproject/configurations.xml')
    for conf in configurations.findall('.//conf'):
        macros=[p.get('value') for p in conf.findall('.//property') if p.get('key')=='preprocessor-macros']
        assert 'ROM_LENGTH=0xA0000;ROM_ORIGIN=0x60000' in macros,conf.get('name')
    print('Release startup preprocessed without S2; networking retained; both MPLAB origins 0x60000: PASS')
parsed={}
for line in result.stdout.splitlines():
    if '_HEX ' in line:
        name,data=line.split(' ',1);wire=bytes.fromhex(data);_,rest=wire.split(b'\r\n',1)
        class Socket:
            def makefile(self,*args):return io.BytesIO(b'HTTP/1.1 200 OK\r\n'+rest)
        reply=http.client.HTTPResponse(Socket());reply.begin();parsed[name]=reply.read()
    else:print(line)
body=json.loads(parsed['REALTIME_HEX']);assert len(body['devices'])==17
assert [d['index'] for d in body['devices']]==list(range(17))
assert all(d['sample']==1 for d in body['devices']);assert parsed['GET_HEX']==b''
assert [d['index'] for d in json.loads(parsed['ALONE_HEX'])['devices']]==[0,1]
assert [d['index'] for d in json.loads(parsed['UNKNOWN_HEX'])['devices']]==[0,1]
assert [d['index'] for d in json.loads(parsed['SPARSE_HEX'])['devices']]==[0,1,4,16]
print('Actual request wire bytes decoded independently: all 17 device objects intact and settings CSV matches value order.')
print('Unknown FFFF cascade status sends only Connect/master; sparse and fully populated valid cascades preserved.')
import uuid
first_id=body['upload_id']
assert uuid.UUID(first_id).version==4
assert json.loads(parsed['RETRY_HEX'])['upload_id']==first_id
assert json.loads(parsed['RETRY_HEX'])['date_time_utc']=='2026-11-12 12:01:00'
assert json.loads(parsed['NEXT_CYCLE_HEX'])['upload_id']!=first_id
assert parsed['AFTER_PARTIAL_GET_HEX']==b''
assert 'upload_id' not in json.loads(parsed['LEGACY_UPLOAD_HEX'])
print('Partial acceptance proceeds to settings; retry ID stable, next-cycle ID distinct, retry time current, entropy failure retains legacy upload.')

layout=json.loads((r/'tests/logging_stream/expected_layout.json').read_text())
expected=[]
for first,end in layout['ranges']:
    expected.extend(2 if address==0x100 else (address*3)&65535 for address in range(first,end))
for group in layout['groups']:
    for address in group['addresses']:
        value=1 if address==layout['silent'] else 0 if address==layout['boost'] else address+1000
        expected.append(value&255 if group['bits']==8 else value)
assert parsed['SETTINGS_HEX']==(''.join(str(v)+',' for v in expected)).encode()+b'18521,1,4,60,'
print('Settings CSV independently matches the legacy layout fixture (including mirrored mode bits).')

assert parsed['CONFIGURED_HEX']==parsed['SETTINGS_HEX'][:-len(b'18521,1,4,60,')]+b'600,601,602,603,604,605,606,607,608,609,610,611,612,613,614,615,616,617,618,619,620,621,622,623,624,625,626,627,628,629,630,631,632,633,634,635,636,18521,1,4,60,'
print('Legacy/S2 settings positions preserved; versioned hybrid trailer appended after both.')
prefix=parsed['CONFIGURED_HEX'][:-len(b'18521,1,4,60,')]
assert parsed['HYBRID_ZERO_HEX']==prefix+b'18521,1,4,0,'
assert parsed['HYBRID_MAX_HEX']==prefix+b'18521,1,4,120,'
print('Applied hybrid delay reports decode default 60, explicit zero and maximum 120 correctly.')
