import subprocess,os,itertools,sys
from concurrent.futures import ThreadPoolExecutor
from cryptography.hazmat.primitives import hashes,serialization as ser
from cryptography.hazmat.primitives.asymmetric import rsa,ec,padding as pad
from cryptography.exceptions import InvalidSignature
W='work'; os.makedirs(W,exist_ok=True)
cnt=itertools.count(); bad=[]; done=0
def f(b):
    if isinstance(b,str): b=b.encode()
    p=f'{W}/{next(cnt)}'; open(p,'wb').write(b); return p
def node(name,ch,*ins):
    r=subprocess.run(['./drive',name,*ch,'--',*[f(x) for x in ins]],capture_output=True,text=True)
    if r.stdout.startswith('ERR') or r.returncode: return 'ERR '+r.stdout+r.stderr
    return [bytes.fromhex(l) for l in r.stdout.split('\n')[:-1]]
def ossl(*a,data=None):
    r=subprocess.run(['openssl',*a],capture_output=True,input=data); return r.returncode,r.stdout,r.stderr
def ck(c,what):
    global done; done+=1
    if not c: bad.append(what)
H={'SHA-1':hashes.SHA1,'SHA-256':hashes.SHA256,'SHA-384':hashes.SHA384,'SHA-512':hashes.SHA512}
pemk=lambda k:k.private_bytes(ser.Encoding.PEM,ser.PrivateFormat.PKCS8,ser.NoEncryption())
pemt=lambda k:k.private_bytes(ser.Encoding.PEM,ser.PrivateFormat.TraditionalOpenSSL,ser.NoEncryption())
pubp=lambda k:k.public_key().public_bytes(ser.Encoding.PEM,ser.PublicFormat.SubjectPublicKeyInfo)
def rsa_case(bits,src):
    if src=='node':
        priv,pub=node('RSA Keygen',[f'Size={bits} bit']); k=ser.load_pem_private_key(priv,None)
        ck(k.key_size==bits,'keygen bits'); ck(pub==pubp(k),'keygen pub')
    elif src=='ossl':
        priv=ossl('genpkey','-algorithm','RSA','-pkeyopt',f'rsa_keygen_bits:{bits}')[1]; k=ser.load_pem_private_key(priv,None); pub=pubp(k)
    else: k=rsa.generate_private_key(65537,bits); priv,pub=pemt(k),pubp(k)
    kf,pf=f(priv),f(pub); t=f'rsa{bits}/{src}'
    for hn,h in H.items():
        lim=bits//8-2*h.digest_size-2
        for m in (b'',b'xin chao',os.urandom(lim)):
            c=[f'Padding=OAEP',f'OAEP hash={hn}']; P=pad.OAEP(pad.MGF1(h()),h(),None); w=f'{t} oaep {hn} {len(m)}'
            e=node('RSA Encrypt',c,m,pub); ck(e[0]!='E' and k.decrypt(e[0],P)==m,w+' node>py')
            ck(node('RSA Decrypt',c,k.public_key().encrypt(m,P),priv)==[m],w+' py>node')
            o=['-pkeyopt','rsa_padding_mode:oaep','-pkeyopt',f'rsa_oaep_md:{hn.replace("-","").lower()}','-pkeyopt',f'rsa_mgf1_md:{hn.replace("-","").lower()}']
            if m:
                ck(ossl('pkeyutl','-decrypt','-inkey',kf,'-in',f(e[0]),*o)[1]==m,w+' node>ossl')
                ck(node('RSA Decrypt',c,ossl('pkeyutl','-encrypt','-pubin','-inkey',pf,'-in',f(m),*o)[1],priv)==[m],w+' ossl>node')
        ck(str(node('RSA Encrypt',c,os.urandom(lim+1),pub)).startswith('ERR'),t+' too long '+hn)
    c=['Padding=PKCS#1 v1.5']; P=pad.PKCS1v15()
    for m in (b'',b'abc',os.urandom(bits//8-11)):
        e=node('RSA Encrypt',c,m,pub)[0]; ck(k.decrypt(e,P)==m,t+' pkcs node>py'); ck(node('RSA Decrypt',c,k.public_key().encrypt(m,P),priv)==[m],t+' pkcs py>node')
        if m:
            ck(ossl('pkeyutl','-decrypt','-inkey',kf,'-in',f(e))[1]==m,t+' pkcs node>ossl')
            ck(node('RSA Decrypt',c,ossl('pkeyutl','-encrypt','-pubin','-inkey',pf,'-in',f(m))[1],priv)==[m],t+' pkcs ossl>node')
    for hn in ('SHA-256','SHA-384','SHA-512'):
        h=H[hn]
        for pn in ('PSS','PKCS#1 v1.5'):
            c=['Padding='+pn,'Hash='+hn]
            for m in (b'',b'hello world',os.urandom(3000)):
                w=f'{t} {pn} {hn} {len(m)}'
                salts=[h.digest_size,0,20,pad.PSS.MAX_LENGTH] if pn=='PSS' else [None]
                P=lambda s:pad.PSS(pad.MGF1(h()),s) if pn=='PSS' else pad.PKCS1v15()
                s=node('RSA Sign',c,m,priv)[0]
                try: k.public_key().verify(s,m,P(h.digest_size),h()); ok=True
                except InvalidSignature: ok=False
                ck(ok,w+' node>py')
                for sl in salts: ck(node('RSA Verify',c,m,k.sign(m,P(sl),h()),pub)==[b'\x01'],w+f' py>node salt {sl}')
                o=['-'+hn.replace('-','').lower()]+(['-sigopt','rsa_padding_mode:pss','-sigopt','rsa_pss_saltlen:digest'] if pn=='PSS' else [])
                mf=f(m); ck(ossl('dgst',*o,'-verify',pf,'-signature',f(s),mf)[0]==0,w+' node>ossl')
                so=ossl('dgst',*o,'-sign',kf,mf)[1]; ck(node('RSA Verify',c,m,so,pub)==[b'\x01'],w+' ossl>node')
                ck(node('RSA Verify',c,m+b'x',so,pub)==[b'\x00'],w+' tampered data')
                x=bytearray(so); x[5]^=1; ck(node('RSA Verify',c,m,bytes(x),pub)==[b'\x00'],w+' tampered sig')
CV={'P-256':(ec.SECP256R1,'prime256v1'),'P-384':(ec.SECP384R1,'secp384r1'),'P-521':(ec.SECP521R1,'secp521r1'),'P-224':(ec.SECP224R1,'secp224r1'),'secp256k1':(ec.SECP256K1,'secp256k1'),
 'brainpoolP256r1':(ec.BrainpoolP256R1,'brainpoolP256r1'),'brainpoolP384r1':(ec.BrainpoolP384R1,'brainpoolP384r1'),'brainpoolP512r1':(ec.BrainpoolP512R1,'brainpoolP512r1')}
def ec_case(cn,src):
    cls,on=CV[cn]; t=f'{cn}/{src}'
    if src=='node':
        r=node('EC Keygen',['Curve='+cn])
        if r[0]=='E': ck(False,t+' '+r); return
        priv,pub=r; k=ser.load_pem_private_key(priv,None); ck(k.curve.name==cls.name,t+' curve'); ck(pub==pubp(k),t+' pub')
    elif src=='ossl':
        priv=ossl('genpkey','-algorithm','EC','-pkeyopt','ec_paramgen_curve:'+on)[1]
        if not priv: ck(False,t+' openssl cannot make key'); return
        k=ser.load_pem_private_key(priv,None); pub=pubp(k)
    else: k=ec.generate_private_key(cls()); priv,pub=pemt(k),pubp(k)
    kf,pf=f(priv),f(pub)
    for hn in ('SHA-256','SHA-384','SHA-512'):
        h=H[hn]; c=['Hash='+hn]; d='-'+hn.replace('-','').lower()
        for m in (b'',b'hello',os.urandom(2000)):
            w=f'{t} ecdsa {hn} {len(m)}'; s=node('ECDSA Sign',c,m,priv)[0]
            try: k.public_key().verify(s,m,ec.ECDSA(h())); ok=True
            except InvalidSignature: ok=False
            ck(ok,w+' node>py'); ck(node('ECDSA Verify',c,m,k.sign(m,ec.ECDSA(h())),pub)==[b'\x01'],w+' py>node')
            mf=f(m); ck(ossl('dgst',d,'-verify',pf,'-signature',f(s),mf)[0]==0,w+' node>ossl')
            so=ossl('dgst',d,'-sign',kf,mf)[1]; ck(node('ECDSA Verify',c,m,so,pub)==[b'\x01'],w+' ossl>node'); ck(node('ECDSA Verify',c,m+b'.',so,pub)==[b'\x00'],w+' tampered')
    # nhiều lần để gặp bí mật có byte 0 ở đầu
    for i in range(6):
        p=ec.generate_private_key(cls()); a=node('ECDH',[],priv,pubp(p)); b=node('ECDH',[],pemk(p),pub); z=k.exchange(ec.ECDH(),p.public_key())
        ck(a==[z] and b==[z],t+' ecdh py'); ck(ossl('pkeyutl','-derive','-inkey',kf,'-peerkey',f(pubp(p)))[1]==z,t+' ecdh ossl')
jobs=[(rsa_case,b,s) for b in (2048,3072,4096) for s in ('node','ossl','py')]+[(ec_case,c,s) for c in CV for s in ('node','ossl','py')]
with ThreadPoolExecutor(max(2,os.cpu_count()*2//3)) as ex:
    for j,r in [(j,ex.submit(*j)) for j in jobs]:
        try: r.result()
        except Exception as e: bad.append(f'{j[1:]} EXC {type(e).__name__} {e}')
print('checks',done,'bad',len(bad)); print('\n'.join(bad[:40]))
