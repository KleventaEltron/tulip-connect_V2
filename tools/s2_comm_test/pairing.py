"""LAN bench responder for the normative RM-initiated S2 Connect pairing API.
Test tool only. Codes/challenges/tokens are never logged. Not a WAN/discovery service.
"""
import base64
import hashlib
import hmac
import json
import re
import secrets
import time
import uuid
from cryptography import x509
from cryptography.hazmat.primitives import serialization

class Pairing:
    def __init__(self, state, code):
        if not re.fullmatch(r'(?:[A-Za-z0-9]{1,32}-)?[A-Za-z0-9]{4,64}', code):
            raise ValueError('invalid temporary pairing code')
        self.state = state
        self.alias, self.code = code.split('-', 1) if '-' in code else ('', code)
        self.until = time.monotonic() + 20 * 60
        self.attempts = {}
        directory = state.directory
        leaf = x509.load_pem_x509_certificate((directory/'server.pem').read_bytes())
        root = x509.load_pem_x509_certificate((directory/'ca.pem').read_bytes())
        self.leaf = hashlib.sha256(leaf.public_bytes(serialization.Encoding.DER)).digest()
        self.root = hashlib.sha256(root.public_bytes(serialization.Encoding.DER)).hexdigest()
    def node(self):
        return dict(id=self.state.config['server'], brand='Tulip bench', type='CEM', modelName='Reference CEM', role='CEM')
    def get(self, path):
        if path in ('/', '/pairing/'):
            return 200, ['v1']
        if path == '/pairing/v1/endpoint':
            return 200, dict(name='Tulip bench', deployment='LAN')
        if path == '/pairing/v1/nodes':
            return 200, [self.node()]
        return None
    def post(self, path, bearer, body):
        with self.state.lock:
            if path == '/v1/unpair':
                if not self.state.data['active'] or not secrets.compare_digest(bearer,self.state.data['active']) or body != dict(clientNodeId=self.state.config['client'],serverNodeId=self.state.config['server']):
                    return 401, {}
                self.state.data.update(active='',pending=None,pending_at=0)
                self.state.communications.clear();self.state.save()
                return 204, None
            if path in ('/pairing/v1/preparePairing','/pairing/v1/cancelPreparePairing'):
                return (204,None) if body.get('serverNodeId') == self.state.config['server'] else (400,{})
            if path == '/pairing/v1/requestPairing':
                # Minimum one second response latency/rate limit, as specified.
                time.sleep(1)
                if time.monotonic() >= self.until:return 403, {}
                if body.get('nodeId', self.state.config['server']) != self.state.config['server'] or body.get('nodeIdAlias',self.alias) != self.alias or ('nodeId' in body and 'nodeIdAlias' in body):return 400, {}
                if body.get('clientNodeDescription',{}).get('role')!='RM' or 'WebSocket' not in body.get('supportedCommunicationProtocols',[]) or 'v1.0.0' not in body.get('supportedS2MessageVersions',[]) or 'SHA256' not in body.get('supportedHmacHashingAlgorithms',[]):return 400, {}
                try:
                    client=str(uuid.UUID(body['clientNodeDescription']['id']))
                    challenge=base64.b64decode(body['clientHmacChallenge'],validate=True)
                except (KeyError,ValueError):return 400, {}
                if not 32<=len(challenge)<=128:return 400, {}
                attempt=base64.b64encode(secrets.token_bytes(24)).decode()
                nonce=secrets.token_bytes(32)
                self.attempts={attempt:dict(client=client,nonce=nonce,until=time.monotonic()+15,details=False,token=base64.b64encode(secrets.token_bytes(32)).decode())}
                proof=hmac.digest(challenge,self.code.encode()+self.leaf,'sha256')
                return 200,dict(pairingAttemptId=attempt,serverNodeDescription=self.node(),serverEndpointDescription=dict(name='Tulip bench',deployment='LAN'),selectedHmacHashingAlgorithm='SHA256',clientHmacChallengeResponse=base64.b64encode(proof).decode(),serverHmacChallenge=base64.b64encode(nonce).decode())
            if path not in ('/pairing/v1/requestConnectionDetails','/pairing/v1/finalizePairing'):return None
            a=self.attempts.get(bearer)
            if not a or time.monotonic()>=a['until']:return 401, {}
            if path.endswith('/requestConnectionDetails'):
                proof=base64.b64encode(hmac.digest(a['nonce'],self.code.encode()+self.leaf,'sha256')).decode()
                if not secrets.compare_digest(body.get('serverHmacChallengeResponse',''),proof):return 403, {}
                a['details']=True
                cfg=self.state.config
                return 200,dict(initiateSessionUrl='https://%s:%d/'%(cfg['hostname'],cfg['port']),accessToken=a['token'],certificateFingerprint={'SHA256':self.root})
            if type(body.get('success')) is not bool:return 400, {}
            if body['success']:
                if not a['details']:return 400, {}
                self.state.config['client']=a['client']
                temporary=self.state.directory/'config.new'
                temporary.write_text(json.dumps(self.state.config))
                temporary.replace(self.state.directory/'config.json')
                self.state.data.update(active=a['token'],pending=None,pending_at=0);self.state.save();self.state.communications.clear()
                self.until=0
            self.attempts.pop(bearer,None)
            return 204,None
