"""Generate throwaway TLS 1.2 test roots and leaf files outside the repo."""
import ssl
import subprocess


def certs(folder, exe, ip, mismatched=False):
    def run(*args):
        subprocess.run([exe, *args], cwd=folder, check=True, stdout=subprocess.DEVNULL,
                       stderr=subprocess.PIPE, timeout=25)

    run('req', '-new', '-x509', '-newkey', 'rsa:2048', '-nodes', '-sha256', '-days', '2',
        '-subj', '/CN=TimeBridge ephemeral fixture root',
        '-addext', 'basicConstraints=critical,CA:TRUE,pathlen:0',
        '-addext', 'keyUsage=critical,keyCertSign,cRLSign', '-keyout', 'root.key', '-out', 'root.pem')
    contexts = []
    leaves = [('right', ip)]
    if mismatched:
        leaves.append(('wrong', '127.0.0.2'))
    for name, identity in leaves:
        run('req', '-new', '-newkey', 'rsa:2048', '-nodes', '-subj', f'/CN={identity}',
            '-keyout', f'{name}.key', '-out', f'{name}.csr')
        ext = folder / 'extensions'
        ext.write_text(f'basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature,keyEncipherment\n'
                       f'extendedKeyUsage=serverAuth\nsubjectAltName=IP:{identity}\n', encoding='ascii')
        run('x509', '-req', '-in', f'{name}.csr', '-CA', 'root.pem', '-CAkey', 'root.key',
            '-set_serial', str(len(contexts) + 1), '-days', '2', '-sha256', '-extfile', ext.name,
            '-out', f'{name}.pem')
        tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls.minimum_version = tls.maximum_version = ssl.TLSVersion.TLSv1_2
        tls.load_cert_chain(folder / f'{name}.pem', folder / f'{name}.key')
        contexts.append(tls)
    return contexts

