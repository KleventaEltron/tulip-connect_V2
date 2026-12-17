"""One-click launcher for the private S2 CEM with genuine LAN pairing."""
import argparse
import ipaddress
import json
import os
from pathlib import Path
import secrets
import string
import socket
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


def usable(value):
    try:
        address = ipaddress.IPv4Address(value)
        return not (address.is_loopback or address.is_link_local or
                    address.is_unspecified or address.is_multicast or int(address) == 0xffffffff)
    except ipaddress.AddressValueError:
        return False


def addresses():
    """List active Windows adapter addresses; retain adapters without default routes."""
    if os.name == 'nt':
        script = r"""
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$items = @(Get-NetIPConfiguration | Where-Object { $_.NetAdapter.Status -eq 'Up' } | ForEach-Object {
    $adapter = $_
    foreach ($address in $adapter.IPv4Address) {
        [PSCustomObject]@{ ip=$address.IPAddress; name=$adapter.InterfaceAlias;
            gateway=[bool]$adapter.IPv4DefaultGateway }
    }
})
ConvertTo-Json -InputObject $items -Compress
"""
        try:
            result = subprocess.run(['powershell.exe', '-NoProfile', '-NonInteractive', '-Command', script],
                                    capture_output=True, text=True, encoding='utf-8-sig',
                                    timeout=20, check=True, creationflags=subprocess.CREATE_NO_WINDOW)
            items = json.loads(result.stdout)
            unique = {item['ip']: item for item in items if usable(item['ip'])}
            if unique:
                return sorted(unique.values(), key=lambda item: (not item['gateway'], item['name'], item['ip']))
        except (OSError, subprocess.SubprocessError, ValueError, KeyError, TypeError):
            print('Adapter listing unavailable; using the local routing/address fallback.')
    found = set()
    try:
        # UDP connect selects a route only: no data is sent, no Internet reply needed.
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
            probe.connect(('192.0.2.1', 9))
            found.add(probe.getsockname()[0])
    except OSError:
        pass
    try:
        found.update(item[4][0] for item in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET))
    except OSError:
        pass
    return [dict(ip=value, name='Local address (check controller LAN)', gateway=False)
            for value in sorted(found) if usable(value)]


def choose(items, requested=None):
    if requested:
        if not usable(requested) or requested not in {item['ip'] for item in items}:
            raise ValueError('The requested IPv4 address is not on an active local adapter.')
        return requested
    if not items:
        raise ValueError('No usable local IPv4 address found. Connect Ethernet or Wi-Fi and retry.')
    if len(items) == 1:
        print('Detected PC address:', items[0]['ip'], '(' + items[0]['name'] + ')')
        return items[0]['ip']
    print('Choose the adapter on the SAME LAN as the controller (avoid VPN/virtual adapters):')
    for index, item in enumerate(items, 1):
        print(f"  {index}. {item['ip']}  {item['name']}")
    while True:
        answer = input('Adapter number: ').strip()
        if answer.isdigit() and 1 <= int(answer) <= len(items):
            return items[int(answer)-1]['ip']
        print('Enter one of the numbers above.')


def pairing_code():
    """Fresh display-only code; never saved to the bench configuration."""
    return ''.join(secrets.choice(string.ascii_uppercase + string.digits) for _ in range(8))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--ip', help='Select a specific active local adapter without a prompt')
    args = parser.parse_args()
    directory = HERE/'local'
    if not (directory/'config.json').is_file():
        raise ValueError('Existing bench setup not found. Perform the documented initial setup first; this launcher never resets pairing.')
    print('Using Python:', sys.executable)
    try:
        import jsonschema
        import cryptography
        import server
    except ModuleNotFoundError as error:
        requirements = HERE/'requirements.txt'
        raise ValueError(
            f'Missing Python module: {error.name}.\n'
            f'Install into THIS interpreter using PowerShell:\n'
            f'& "{sys.executable}" -m pip install -r "{requirements}"\n'
            'Then reopen Start S2 Server.cmd.') from error
    items = addresses()
    # Listen on all local IPv4 adapters by default: no adapter-selection prompt.
    # An explicit --ip remains available to restrict listening to one adapter.
    if args.ip:
        bind = choose(items, args.ip)
        routes = [bind]
    else:
        if not items:
            raise ValueError('No usable local IPv4 address found. Connect Ethernet or Wi-Fi and retry.')
        bind = '0.0.0.0'
        routes = [item['ip'] for item in items]
    code = pairing_code()
    instance = server.create_server(directory, bind, pairing_code=code)
    try:
        config = instance.state.config
        print('')
        print('=== Tulip S2 test-CEM is gestart ===')
        print(f"Pairing-URL: https://{config['hostname']}:{instance.server_address[1]}/pairing/")
        print('Locatie in portal: Lokaal netwerk (LAN)')
        print('IPv4-routeadres: gebruik het pc-adres op hetzelfde netwerk als Connect:')
        for route in routes:
            print('  ' + route)
        print('')
        print('Klik eerst op CEM controleren in de portal.')
        print('Tijdelijke pairingcode: ' + code)
        print('De code is 20 minuten geldig en vervalt na succesvol koppelen.')
        print('Nieuwe code nodig? Sluit dit venster en start opnieuw.')
        print('Bestaande koppeling en tokens blijven bij herstart bewaard.')
        print('Er worden geen firmwarebestanden aangepast.')
        print('')
        print(f"Server luistert op {bind}:{instance.server_address[1]}. Ctrl+C stopt.")
        print('Bij verbindingsproblemen: controleer de Windows-firewall voor Python/deze poort.', flush=True)
        instance.serve_forever()
    finally:
        instance.server_close()


if __name__ == '__main__':
    try:
        main()
    except KeyboardInterrupt:
        print('S2 CEM stopped.')
    except (OSError, ValueError, RuntimeError) as error:
        print('Cannot start S2 CEM:', error, file=sys.stderr)
        sys.exit(1)
