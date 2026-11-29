"""Loopback integration test. Run: python tests/account_api_smoke.py <restaurant_api executable>."""
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time
from urllib.error import HTTPError
from urllib.request import Request, urlopen


def main():
    executable = Path(sys.argv[1]).resolve()
    with socket.socket() as sock:
        sock.bind(('127.0.0.1', 0))
        port = sock.getsockname()[1]
    base = f'http://127.0.0.1:{port}'
    env = dict(os.environ, NUTRIBITE_ADMIN_PASSWORD='TestAdminOnly123!')
    with tempfile.TemporaryDirectory() as tmp:
        proc = subprocess.Popen([str(executable), str(Path(tmp) / 'test.db'), str(port)], env=env,
                                cwd=Path(__file__).resolve().parents[1], stdout=subprocess.DEVNULL)
        def call(path, method='GET', data=None, token=None, expected=200):
            headers = {}
            if data is not None:
                headers['Content-Type'] = 'application/json'
            if token:
                headers['Authorization'] = 'Bearer ' + token
            req = Request(base + path, data=json.dumps(data).encode() if data is not None else None,
                          headers=headers, method=method)
            try:
                with urlopen(req, timeout=5) as res:
                    status, result = res.status, json.load(res)
            except HTTPError as err:
                status, result = err.code, json.load(err)
            if status != expected:
                raise AssertionError((path, status, expected, result))
            return result
        try:
            for _ in range(100):
                try:
                    call('/api/health')
                    break
                except OSError:
                    if proc.poll() is not None:
                        raise RuntimeError('API process exited')
                    time.sleep(.05)
            else:
                raise RuntimeError('API did not start')
            prefix = '/api/account/'
            info = dict(name='Demo User', email='test@example.com', phone='0901234567',
                        password='CustomerOnly123!', confirm='CustomerOnly123!', role='admin')
            call(prefix+'me', expected=401)
            call(prefix+'register', 'POST', dict(info, phone='bad'), expected=400)
            call(prefix+'register', 'POST', dict(info, confirm='different'), expected=400)
            call(prefix+'register', 'POST', dict(info, email='ADMIN@DEMO.COM'), expected=409)
            created = call(prefix+'register', 'POST', info, expected=201)
            assert created['role'] == 'customer' and 'passwordHash' not in created
            call(prefix+'register', 'POST', dict(info, email='TEST@example.com'), expected=409)
            login = dict(email=info['email'], password=info['password'], role='customer')
            call(prefix+'login', 'POST', dict(login, password='wrong'), expected=401)
            call(prefix+'login', 'POST', dict(login, role='admin'), expected=401)
            session = call(prefix+'login', 'POST', login)
            token = session['token']
            assert len(token)==64 and session['expires_in']==3600
            assert call(prefix+'me', token=token)['email']==info['email']
            assert call(prefix+'me', 'PATCH', {'name':'New Name','phone':'0902222222','role':'admin'}, token)['role']=='customer'
            assert call(prefix+'me', token=token)['name']=='New Name'
            assert call(prefix+'me', 'PATCH', {'name':'New Name','phone':'0902222222','address':'Test delivery address'}, token)['address']=='Test delivery address'
            call(prefix+'me', 'PATCH', {'name':'Rejected','phone':'0902222222','address':123}, token, expected=400)
            assert call(prefix+'me', token=token)['name']=='New Name'
            call(prefix+'me', token='0'*64, expected=401)
            admin = call(prefix+'login', 'POST', dict(email='admin@demo.com',password=env['NUTRIBITE_ADMIN_PASSWORD'],role='admin'))
            assert admin['user']['role']=='admin'
            new_customer=dict(info,email='created-by-admin@example.com',role='customer')
            call('/api/admin/users','POST',new_customer,expected=401)
            call('/api/admin/users','POST',new_customer,token,expected=403)
            call('/api/admin/users','POST',dict(new_customer,role='admin'),admin['token'],expected=400)
            added=call('/api/admin/users','POST',new_customer,admin['token'],expected=201)
            assert added['role']=='customer' and 'passwordHash' not in added
            call('/api/admin/users','POST',new_customer,admin['token'],expected=409)
            call(prefix+'login','POST',dict(login,email=new_customer['email']))
            call(prefix+'me', 'PATCH', {'name':'No','phone':'0902222222'}, admin['token'], expected=403)
            call(prefix+'logout', 'POST', token=token)
            call(prefix+'me', token=token, expected=401)
            call(prefix+'recover', 'POST', {'email':info['email']}, expected=400)
            call(prefix+'login', expected=405)
            # Home and Menu must remain distinct on every live customer page.
            from html.parser import HTMLParser
            from urllib.parse import urljoin, urlparse
            class Links(HTMLParser):
                def __init__(self):
                    super().__init__()
                    self.current = None
                    self.links = []
                def handle_starttag(self, tag, attrs):
                    if tag == 'a':
                        self.current = [dict(attrs).get('href', ''), '']
                def handle_data(self, data):
                    if self.current is not None:
                        self.current[1] += data
                def handle_endtag(self, tag):
                    if tag == 'a' and self.current is not None:
                        self.links.append(self.current)
                        self.current = None
            customer_root = '/src/presentation/customer/'
            with urlopen(base + '/', timeout=5) as res:
                assert urlparse(res.geturl()).path == customer_root + 'home/home.html'
                home_html = res.read().decode()
                assert 'home-api.js' in home_html and 'homeFeatured' in home_html
            for page in ('home/home', 'menu/menu', 'menu/dish_detail', 'account/login',
                         'account/register', 'account/profile', 'account/forgot_password', 'cart/cart', 'checkout/checkout',
                         'checkout/order_confirmation', 'orders/history', 'orders/order_detail', 'info/store_info'):
                url = base + customer_root + page + '.html'
                with urlopen(url, timeout=5) as res:
                    parsed = Links()
                    html = res.read().decode()
                    parsed.feed(html)
                    assert html.count('id="customerFooter"') == 1, page
                    assert 'class="web-footer"' not in html, page
                    assert '0934174331' in html and 'NutriBite@gmail.com' in html, page
                    assert 'tel:0934174331' in html and 'mailto:NutriBite@gmail.com' in html, page
                    assert 'customer-nav-api.js' in html, page
                    assert 'To be updated' not in html, page
                    if page == 'info/store_info':
                        for section in ('about','ordering','delivery','payment','cancellation','privacy','contact','faq'):
                            assert 'id="'+section+'"' in html
                for label, expected_path in [('Home', 'home/home.html'), ('Menu', 'menu/menu.html')]:
                    targets = [urlparse(urljoin(url, href)).path for href, text in parsed.links if text.strip() == label]
                    assert targets and all(t == customer_root + expected_path for t in targets), (page, label, targets)
            with urlopen(base + '/src/presentation/admin/orders/manage_orders.html', timeout=5) as res:
                assert 'id="customerFooter"' not in res.read().decode()
            with urlopen(base + '/src/presentation/assets/js/customer-nav-api.js', timeout=5) as res:
                nav_js = res.read().decode()
                assert '/api/account/me' in nav_js and 'returnToAdmin' in nav_js
            assert call(prefix+'me', token=admin['token'])['role']=='admin'
            call(prefix+'me', token=token, expected=401)
            # Server mode must serve real account pages, not demo handlers.
            for page in ('login', 'register', 'profile', 'forgot_password'):
                with urlopen(base + '/src/presentation/customer/account/' + page + '.html', timeout=5) as res:
                    html = res.read().decode()
                    assert 'account-api.js' in html and 'group11.js' not in html
                    assert 'Admin12345' not in html and 'Customer12345' not in html
                    if page != 'profile':
                        assert 'method="post"' in html and ('action="/api/account/' + ('recover' if page=='forgot_password' else page) + '"') in html
            with urlopen(base + '/src/presentation/assets/js/account-api.js', timeout=5) as res:
                assert b'/api/account/' in res.read()
            proc.terminate()
            proc.wait(timeout=5)
            # Restart against the same DB without the admin bootstrap secret.
            clean_env = dict(env)
            clean_env.pop('NUTRIBITE_ADMIN_PASSWORD', None)
            proc = subprocess.Popen([str(executable), str(Path(tmp) / 'test.db'), str(port)], env=clean_env,
                                    cwd=Path(__file__).resolve().parents[1], stdout=subprocess.DEVNULL)
            for _ in range(100):
                try:
                    call('/api/health')
                    break
                except OSError:
                    if proc.poll() is not None:
                        raise RuntimeError('API process exited after restart')
                    time.sleep(.05)
            else:
                raise RuntimeError('API did not restart')
            call(prefix+'me', token=admin['token'], expected=401)
            persisted = call(prefix+'login', 'POST', login)
            assert persisted['user']['id'] == created['id']
            assert persisted['user']['name'] == 'New Name'
            assert persisted['user']['phone'] == '0902222222'
            assert call(prefix+'me',token=persisted['token'])['address']=='Test delivery address'
            assert call(prefix+'login','POST',dict(login,email=new_customer['email']))['user']['id']==added['id']
            call(prefix+'register', 'POST', info, expected=409)
            admin2 = call(prefix+'login', 'POST', dict(email='admin@demo.com',password=env['NUTRIBITE_ADMIN_PASSWORD'],role='admin'))
            assert admin2['user']['id'] == admin['user']['id']
            # Account security: password change, code rotation, single use, session revocation.
            user_login=dict(login,email=new_customer['email'])
            active=call(prefix+'login','POST',user_login)['token']
            other=call(prefix+'login','POST',user_login)['token']
            call(prefix+'recovery-code','POST',{'current_password':'wrong'},active,403)
            call(prefix+'recovery-code','POST',{'current_password':env['NUTRIBITE_ADMIN_PASSWORD']},admin2['token'],403)
            code1=call(prefix+'recovery-code','POST',{'current_password':info['password']},active)['recovery_code']
            code2=call(prefix+'recovery-code','POST',{'current_password':info['password']},active)['recovery_code']
            assert len(code2)==64 and code1!=code2
            reset=dict(email=new_customer['email'],recovery_code=code2,password='ChangedPass123!',confirm='ChangedPass123!')
            call(prefix+'recover','POST',dict(reset,recovery_code=code1),expected=401)
            call(prefix+'recover','POST',dict(reset,email='unknown@example.com'),expected=401)
            call(prefix+'recover','POST',reset)
            call(prefix+'recover','POST',reset,expected=401)
            call(prefix+'me',token=active,expected=401)
            call(prefix+'me',token=other,expected=401)
            call(prefix+'login','POST',user_login,expected=401)
            user_login['password']=reset['password']
            active=call(prefix+'login','POST',user_login)['token']
            fresh=call(prefix+'recovery-code','POST',{'current_password':user_login['password']},active)['recovery_code']
            change=dict(current_password=user_login['password'],password='ChangedAgain123!',confirm='ChangedAgain123!')
            call(prefix+'password','POST',change,active)
            call(prefix+'me',token=active,expected=401)
            call(prefix+'recover','POST',dict(reset,recovery_code=fresh),expected=401)
            user_login['password']=change['password']
            assert call(prefix+'login','POST',user_login)['user']['id']==added['id']
            for _ in range(5):
                call(prefix+'login','POST',dict(user_login,password='wrong'),expected=401)
            call(prefix+'login','POST',dict(user_login,email=user_login['email'].upper()),expected=429)
            # Password change survives restart; the in-memory throttle resets.
            proc.terminate();proc.wait(timeout=5)
            proc=subprocess.Popen([str(executable),str(Path(tmp)/'test.db'),str(port)],env=clean_env,
                                  cwd=Path(__file__).resolve().parents[1],stdout=subprocess.DEVNULL)
            for _ in range(100):
                try:
                    call('/api/health');break
                except OSError:
                    if proc.poll() is not None:raise RuntimeError('API process exited after restart')
                    time.sleep(.05)
            else:raise RuntimeError('API did not restart')
            assert call(prefix+'login','POST',user_login)['user']['id']==added['id']
            call(prefix+'recover','POST',dict(reset,recovery_code=fresh),expected=401)
            # An unused recovery code survives restart (only a hash is stored).
            active=call(prefix+'login','POST',user_login)['token']
            durable=call(prefix+'recovery-code','POST',{'current_password':user_login['password']},active)['recovery_code']
            import sqlite3
            from contextlib import closing
            with closing(sqlite3.connect(str(Path(tmp)/'test.db'))) as connection:
                saved=connection.execute('SELECT code_hash FROM api_recovery_codes WHERE user_id=?',(added['id'],)).fetchone()[0]
                assert durable not in saved and len(saved)==97
            proc.terminate();proc.wait(timeout=5)
            proc=subprocess.Popen([str(executable),str(Path(tmp)/'test.db'),str(port)],env=clean_env,cwd=Path(__file__).resolve().parents[1],stdout=subprocess.DEVNULL)
            for _ in range(100):
                try:
                    call('/api/health');break
                except OSError:
                    if proc.poll() is not None:raise RuntimeError('API process exited after restart')
                    time.sleep(.05)
            else:raise RuntimeError('API did not restart')
            call(prefix+'recover','POST',dict(reset,recovery_code=durable))
            call(prefix+'recover','POST',dict(reset,recovery_code=durable),expected=401)
            assert call(prefix+'login','POST',dict(user_login,password=reset['password']))['user']['id']==added['id']
        finally:
            proc.terminate()
            proc.wait(timeout=5)
    print('Account API HTTP smoke: PASS (registration, validation, role, login, profile, logout, admin, static pages, SQLite restart, Home navigation, shared footer, login throttling, password change, single-use recovery)')


if __name__ == '__main__':
    main()
