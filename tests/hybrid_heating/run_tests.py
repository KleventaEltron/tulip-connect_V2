import argparse
import os
from pathlib import Path
import subprocess
import tempfile

p=argparse.ArgumentParser()
p.add_argument('--cc',default=os.environ.get('CC','cc'))
a=p.parse_args()
root=Path(__file__).resolve().parents[2]
cc=[a.cc]+(['cc'] if Path(a.cc).stem.lower()=='zig' else [])
with tempfile.TemporaryDirectory(prefix='tulip-hybrid-') as d:
    exe=Path(d)/('hybrid.exe' if os.name=='nt' else 'hybrid')
    subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror','-I'+str(root/'src/files'),
        str(root/'tests/hybrid_heating/test_hybrid.c'),str(root/'src/files/hybrid_heating.c'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)

    # Compile the real controller adapter/output routines with hardware stubs.
    text=(root/'src/app_active_mode_controller.c').read_text()
    def function(text, signature):
        start=text.index(signature)
        i=text.index('{',start)
        depth=1
        end=i+1
        while depth:
            depth+=(text[end]=='{')-(text[end]=='}')
            end+=1
        return text[start:end]+'\n'
    parts=[function(text,sig) for sig in (
        'static bool hybridExternalBlock(', 'void TurnOnAuxiliaryHeatingSource(',
        'static void applyHeatingAuxiliaryOutputs(void)\n{', 'static void updateHybridHeating(')]
    log=(root/'src/files/logging.c').read_text()
    start=log.index('case ADDRESS_TULIP_CONNECT_HYBRID_HEATING_DELAY_MINUTES:')
    end=log.index('\n        }',start)+len('\n        }')
    parts.append('static void applySetting(uint16_t address,uint16_t value){switch(address){'+log[start:end]+'}}\n')
    ntc=(root/'src/files/ntc.c').read_text()
    parts.append(function(ntc,'bool NTC_HeatingTemperatureFresh('))
    pump=(root/'src/files/circulation_pump.c').read_text()
    parts.append(function(pump,'void CIRCULATION_PUMP_Tasks()'))
    source=Path(d)/'adapter.c'
    source.write_text((root/'tests/hybrid_heating/adapter_stubs.h').read_text()+'\n'.join(parts)+
        (root/'tests/hybrid_heating/test_adapter.c').read_text())
    subprocess.run(cc+['-std=c99','-Wall','-Wextra','-Werror','-Wno-unused-but-set-variable','-I'+str(root/'src/files'),
        str(source),str(root/'src/files/hybrid_heating.c'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)

    # Guard placement must cover all early exits and the circulation anti-seize path.
    task=text[text.index('void APP_ACTIVE_MODE_CONTROLLER_Tasks'):]
    assert task.index('updateHybridHeating();') < task.index('if (checkForcedOffHeatpump()')
    assert task.index('updateHybridHeating();') < task.index('if(!validateThreeWayValveStateOkay(')
    pump=(root/'src/files/circulation_pump.c').read_text()
    pump=pump[pump.index('void CIRCULATION_PUMP_Tasks()'):]
    assert pump.index('// External hybrid installation owns circulation') < pump.index('switch ( circulation_pump_data.state )')
    assert 'lastTemperatureUpdateSeconds = getsystemOnCounter();' in ntc[ntc.index('void AdcVerwerk('):]
    print('Main-loop guard ordering, ADC freshness marking and hybrid circulation ownership: PASS')
