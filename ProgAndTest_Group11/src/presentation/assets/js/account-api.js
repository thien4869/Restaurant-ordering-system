/* Live account pages only. Demo mode keeps its original group11.js. */
(() => {
  'use strict';
  const key = 'nutribite_api_token_v1';
  const page = document.body.dataset.page;
  const prefix = '/api/account/';
  const token = () => sessionStorage.getItem(key);
  const clear = () => sessionStorage.removeItem(key);
  const checkoutNext=new URLSearchParams(location.search).get('next')==='checkout';
  const go = (name) => location.replace(name + '.html'+(name==='login'&&checkoutNext?'?next=checkout':''));
  async function request(path, method = 'GET', data, authenticated = false) {
    const headers = {};
    if (data !== undefined) headers['Content-Type'] = 'application/json';
    if (authenticated && token()) headers.Authorization = 'Bearer ' + token();
    const response = await fetch(prefix + path, {
      method, headers, body: data === undefined ? undefined : JSON.stringify(data),
      cache: 'no-store', credentials: 'same-origin'
    });
    const result = await response.json();
    if (!response.ok) {
      const error = new Error(result.error || 'Request failed');
      error.status = response.status;
      throw error;
    }
    return result;
  }
  document.querySelectorAll('.nav-pill a[href*="/admin/"], #cartBadge, .demo-note, a[href="forgot_password.html"]').forEach(el => el.remove());
  const links = document.querySelector('.auth-links');
  if (page === 'login' && links) links.replaceChildren(Object.assign(document.createElement('a'), {href: 'register.html'+(checkoutNext?'?next=checkout':''), textContent: 'Create account'}));
  const footer = document.querySelector('.web-footer');
  if (footer) footer.textContent = 'NutriBite · Group 11 · Live account preview';
  const accountLink = document.getElementById('accountLink');
  if (accountLink) { accountLink.href = 'profile.html'; accountLink.textContent = token() ? 'Account' : 'Sign in'; }
  function message(el, text, ok = false) {
    el.textContent = text;
    el.style.color = ok ? '#15803d' : '#b91c1c';
  }
  function submit(form, handler, output) {
    form.addEventListener('submit', async event => {
      event.preventDefault();
      const button = form.querySelector('button[type="submit"]');
      button.disabled = true;
      message(output, '');
      try { await handler(Object.fromEntries(new FormData(form))); }
      catch (error) { message(output, error.message || 'Unable to contact the server'); }
      finally { button.disabled = false; }
    });
  }
  const form = document.getElementById('accountForm');
  if (form && (page === 'login' || page === 'register')) {
    const output = document.getElementById('formMessage');
    submit(form, async data => {
      if (page === 'register') {
        await request('register', 'POST', data);
        go('login');
      } else {
        if (token()) {
          try { await request('logout', 'POST', undefined, true); }
          catch (error) { if (error.status !== 401) throw error; }
          clear();
        }
        const result = await request('login', 'POST', data);
        sessionStorage.setItem(key, result.token);
        if(result.user.role==='admin') location.replace('../../admin/orders/manage_orders.html');
        else {
          const guest=sessionStorage.getItem('nutribite_guest_cart_v1');
          if(guest){
            const res=await fetch('/api/cart/merge',{method:'POST',headers:{Authorization:'Bearer '+result.token,'X-Guest-Cart':guest},cache:'no-store'});
            const merged=await res.json();
            if(!res.ok)throw Error('Cart could not be merged. Sign in again to retry: '+(merged.error||'Request failed'));
            sessionStorage.removeItem('nutribite_guest_cart_v1');
            if(merged.capped_items.length)alert('Some combined quantities exceeded 99 per dish. Quantities were limited to 99.');
          }
          if(checkoutNext)location.replace('../checkout/checkout.html');else go('profile');
        }
      }
    }, output);
  }
  if (page !== 'profile') return;
  const mount = document.getElementById('profileMount');
  if (!token()) { go('login'); return; }
  mount.textContent = 'Loading account...';
  async function profile() {
    try {
      const u = await request('me', 'GET', undefined, true);
      // Static template only; all server-provided data is assigned as text/value.
      mount.innerHTML = '<section class="web-card auth-card"><h2 id="profileRole"></h2><p id="profileEmail"></p><form class="web-form" id="liveProfile"><label class="web-field">Full name<input class="form-control" name="name" required maxlength="100"></label><label class="web-field">Phone<input class="form-control" name="phone" required type="tel" pattern="0[0-9]{8,10}"></label><label class="web-field">Delivery address<textarea class="form-control" name="address" maxlength="250" rows="3"></textarea></label><div class="web-message" id="profileMessage" role="alert"></div><button class="btn-orange-lg" type="submit">Save changes</button></form><p id="adminNote"></p><button class="btn-soft" type="button" id="logout">Sign out</button></section>';
      mount.querySelector('#profileRole').textContent = u.role === 'admin' ? 'Administrator' : 'Customer';
      mount.querySelector('#profileEmail').textContent = u.email;
      const f = mount.querySelector('#liveProfile');
      const output = mount.querySelector('#profileMessage');
      f.elements.name.value = u.name;
      f.elements.phone.value = u.phone;
      f.elements.address.value = u.address || "";
      if (u.role === 'admin') {
        f.querySelectorAll('input,textarea,button').forEach(el => el.disabled = true);
        const note=mount.querySelector('#adminNote');
        const manage=document.createElement('a'); manage.href='../../admin/orders/manage_orders.html'; manage.textContent='Manage orders'; note.append(manage);
      } else {
        submit(f, async data => {
          try {
            const updated = await request('me', 'PATCH', data, true);
            f.elements.name.value = updated.name;
            f.elements.phone.value = updated.phone;
            f.elements.address.value = updated.address || "";
            message(output, 'Profile saved.', true);
          } catch (error) {
            if (error.status === 401) { clear(); go('login'); return; }
            throw error;
          }
        }, output);
      }
      const logout = mount.querySelector('#logout');
      logout.addEventListener('click', async () => {
        logout.disabled = true;
        try { await request('logout', 'POST', undefined, true); }
        catch (error) {
          if (error.status !== 401) { message(output, error.message); logout.disabled = false; return; }
        }
        clear(); go('login');
      });
    } catch (error) {
      if (error.status === 401) { clear(); go('login'); return; }
      mount.textContent = 'Unable to load profile: ' + error.message;
    }
  }
  profile();
})();
