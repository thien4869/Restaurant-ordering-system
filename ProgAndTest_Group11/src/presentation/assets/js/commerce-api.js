/* Live TV2 preview; no demo data or payment gateway. */
(() => {
  'use strict';
  const tokenKey = 'nutribite_api_token_v1';
  const root = '/src/presentation/customer/';
  const guestStorage='nutribite_guest_cart_v1';
  function guestKey(){let key=sessionStorage.getItem(guestStorage);if(!key){key=Array.from(crypto.getRandomValues(new Uint8Array(32)),b=>b.toString(16).padStart(2,'0')).join('');sessionStorage.setItem(guestStorage,key);}return key;}
  const signIn = () => location.assign(root + 'account/login.html');
  const money = n => Number(n).toLocaleString('vi-VN') + ' VND';
  async function api(path, method='GET', data) {
    const token=sessionStorage.getItem(tokenKey);
    const isCart=path==='cart'||path==='cart/items';
    if (!token && !isCart) { signIn(); throw Error('Sign in required'); }
    const headers=token?{Authorization:'Bearer '+token}:{'X-Guest-Cart':guestKey()};
    if(data!==undefined) headers['Content-Type']='application/json';
    const res=await fetch('/api/'+path,{method,headers,body:data===undefined?undefined:JSON.stringify(data),cache:'no-store'});
    const result=await res.json();
    if(res.status===401) { sessionStorage.removeItem(tokenKey); signIn(); throw Error('Session expired'); }
    if(!res.ok) throw Error(result.error||'Request failed');
    return result;
  }
  function badge(cart) {
    const el=document.getElementById('cartBadge');
    if(el) el.textContent=cart.total_quantity+' items';
  }
  async function refreshBadge() {
    try { badge(await api('cart')); } catch(e) { /* menu remains available to admin */ }
  }
  async function add(code,quantity) { const c=await api('cart/items','POST',{code,quantity}); badge(c); return c; }
  window.NutriCommerce={add,refreshBadge};
  const page=document.body.dataset.page;
  if(!['cart','checkout','order_confirmation','history','order_detail'].includes(page)) return;
  document.querySelectorAll('.nav-pill a[href*="/admin/"]').forEach(el=>el.remove());
  const footer=document.querySelector('.web-footer');
  if(footer) footer.textContent='NutriBite · Group 11 · Live customer services';
  const mount=document.getElementById('cartMount')||document.getElementById('confirmationMount')||document.getElementById('checkoutSummary')||document.getElementById('ordersMount')||document.getElementById('orderMount');
  const node=(tag,text,cls)=>{ const el=document.createElement(tag); if(text!==undefined) el.textContent=text; if(cls) el.className=cls; return el; };
  const link=(label,url)=>{ const a=node('a',label,'btn-soft'); a.href=url; return a; };
  const button=(label,handler)=>{ const b=node('button',label,'btn-soft'); b.type='button'; b.addEventListener('click',handler); return b; };
  const message=node('p','','web-message'); message.setAttribute('role','alert');
  function error(e) { message.textContent=e.message; message.style.color='#b91c1c'; }
  function appendItems(container,items) {
    for(const i of items) {
      const row=node('p',i.name+' · '+i.quantity+' × '+money(i.final_price)+' = '+money(i.line_total));
      container.append(row);
    }
  }
  async function showCart() {
    const c=await api('cart'); badge(c); renderCart(c);
  }
  function renderCart(c) {
    const card=node('section',undefined,'web-card');
    card.append(node('h2','Your dishes'),message);
    message.textContent='';
    let busy=false;
    for(const i of c.items) {
      const row=node('section',undefined,'live-cart-row'),info=node('div');
      info.append(node('h3',i.name),node('p',money(i.final_price)+' × '+i.quantity+' = '+money(i.line_total)));
      if(!i.available) info.append(node('p','Unavailable — remove before checkout','web-warning'));row.append(info);
      const mutate=async (method,qty)=>{
        if(busy) return; busy=true;
        card.querySelectorAll('button').forEach(b=>b.disabled=true);
        try { const data={code:i.code}; if(qty!==undefined)data.quantity=qty;
          const updated=await api('cart/items',method,data); badge(updated); renderCart(updated);
        } catch(e) { error(e); card.querySelectorAll('button').forEach(b=>b.disabled=false); }
        finally {busy=false;}
      };
      const actions=node('div',undefined,'web-actions');actions.append(button('−',()=>mutate('PATCH',i.quantity-1)),button('+',()=>mutate('PATCH',i.quantity+1)),button('Remove',()=>mutate('DELETE')));actions.lastElementChild.classList.add('live-delete');row.append(actions);
      card.append(row);
    }
    if(!c.items.length) card.append(node('p','Your cart is empty.'));
    card.append(node('h2','Subtotal: '+money(c.subtotal)),link('Continue shopping',root+'menu/menu.html'));
    if(c.can_checkout) {
      if(!sessionStorage.getItem(tokenKey))card.append(node('p','Sign in to keep your cart and place an order.'),link('Sign in to checkout',root+'account/login.html?next=checkout'));
      else card.append(link('Proceed to checkout',root+'checkout/checkout.html'));
    }
    mount.replaceChildren(card);
  }
  async function showCheckout() {
    if(!sessionStorage.getItem(tokenKey)){location.replace(root+'account/login.html?next=checkout');return;}
    const form=document.getElementById('checkoutForm');
    const output=document.getElementById('formMessage');
    const submit=form.querySelector('button[type=submit]');
    submit.disabled=true;
    const c=await api('cart'); badge(c);
    const user=await api('account/me');
    const locations=await api('checkout/locations');
    form.elements.recipient.value=user.name; form.elements.phone.value=user.phone;
    function makeSelect(name) {
      const old=form.elements[name]; const select=node('select',undefined,'form-control');
      select.name=name; select.required=true; old.replaceWith(select); return select;
    }
    const province=makeSelect('province'),district=makeSelect('district'),ward=makeSelect('ward');
    function options(el,values) { el.replaceChildren(new Option('Select',''),...values.map(v=>new Option(v,v))); }
    options(province,Object.keys(locations)); options(district,[]); options(ward,[]);
    province.addEventListener('change',()=>{ options(district,Object.keys(locations[province.value]||{})); options(ward,[]); });
    district.addEventListener('change',()=>options(ward,locations[province.value]?.[district.value]||[]));
    function updateFields() {
      const pickup=form.elements.delivery.value==='PICKUP';
      document.getElementById('addressFields').hidden=pickup;
      document.getElementById('addressFields').style.display=pickup?'none':'';
      for(const name of ['province','district','ward','street']) { form.elements[name].required=!pickup; form.elements[name].disabled=pickup; }
      const simulated=form.elements.payment.value==='ONLINE';
      document.getElementById('simulationField').hidden=!simulated;
      document.getElementById('simulationField').style.display=simulated?'':'none';
    }
    updateFields();
    function summary(q) {
      mount.replaceChildren(node('h2','Order summary'));
      appendItems(mount,q?q.items:c.items);
      mount.append(node('p','Subtotal: '+money(q?q.subtotal:c.subtotal)),node('p','Shipping: '+(q?money(q.shipping_fee):'Calculate before ordering')),node('h3','Total: '+(q?money(q.total_amount):'Pending')));
      if(!c.can_checkout) mount.append(node('p','Cart empty or unavailable.'),link('Return to cart',root+'cart/cart.html'));
    }
    summary(null);
    let busy=false;
    const data=()=>Object.fromEntries(new FormData(form));
    const quote=button('Calculate total',async()=>{
      if(busy||!form.reportValidity())return;
      busy=true; quote.disabled=true; submit.disabled=true;
      try { summary(await api('checkout/quote','POST',data())); output.textContent=''; }
      catch(e) { output.textContent=e.message; }
      finally {busy=false; quote.disabled=!c.can_checkout; submit.disabled=!c.can_checkout;}
    });
    form.insertBefore(quote,submit); quote.disabled=!c.can_checkout;
    form.addEventListener('change',()=>{updateFields(); summary(null);});
    form.addEventListener('input',()=>summary(null));
    form.addEventListener('submit',async event=>{
      event.preventDefault(); if(busy||!c.can_checkout)return;
      busy=true; submit.disabled=true; quote.disabled=true;
      try {
        const payload=data(); const q=await api('checkout/quote','POST',payload); summary(q);
        if(!confirm('Place order for '+money(q.total_amount)+'? Online payment is simulated.'))return;
        const order=await api('checkout','POST',{...payload,expected_total:q.total_amount});
        location.assign(root+'checkout/order_confirmation.html?code='+encodeURIComponent(order.order_id));
      } catch(e) { output.textContent=e.message; }
      finally {busy=false; submit.disabled=false; quote.disabled=false;}
    });
    submit.disabled=!c.can_checkout;
  }
  async function confirmation() {
    const id=new URLSearchParams(location.search).get('code');
    if(!id) throw Error('Order code required');
    const o=await api('orders/'+encodeURIComponent(id));
    const card=node('section',undefined,'web-card');
    card.append(node('h1','Order recorded'),node('h2',o.order_id),node('p','Order status: '+o.status),node('p','Payment: '+o.payment_status+(o.payment_simulated?' (simulation only)':'')),node('p','Delivery: '+o.full_address));
    appendItems(card,o.items);
    card.append(node('p','Shipping: '+money(o.shipping_fee)),node('h2','Total: '+money(o.total_amount)),link('Back to menu',root+'menu/menu.html'),link('My orders',root+'orders/history.html'));
    if(o.payment_status==='FAILED') card.append(node('p','Simulated payment failed. No money was collected.'));
    mount.replaceChildren(card); await refreshBadge();
  }
  const statuses=['NEW','CONFIRMED','IN_TRANSIT','COMPLETED','CANCELED'];
  function dateLabel(value) {
    if(!value) return '';
    const d=new Date(value.replace(' ','T')+'Z');
    return Number.isNaN(d.getTime())?value:d.toLocaleString('vi-VN');
  }
  function detailLink(id) { return root+'orders/order_detail.html?code='+encodeURIComponent(id); }
  async function history() {
    const filter=document.getElementById('orderFilter');
    for(const status of statuses) filter.append(new Option(status,status));
    const search=node('input',undefined,'form-control');
    search.type='search'; search.placeholder='Search order code'; search.maxLength=64;
    search.setAttribute('aria-label','Search order code');
    const controls=document.querySelector('.web-filter');
    controls.append(search,button('Search',()=>load(1)));
    let serial=0;
    async function load(pageNo) {
      const requestId=++serial;
      const q=search.value.trim();
      if(!/^[a-zA-Z0-9-]*$/.test(q)) {
        mount.replaceChildren(message); error(Error('Search using letters, digits and hyphens.')); return;
      }
      try {
        const result=await api('orders?status='+filter.value+'&q='+q+'&page='+pageNo);
        if(requestId!==serial) return;
        const card=node('section',undefined,'web-card');
        card.append(node('h2',result.total_items+' orders'));
        const list=node('div',undefined,'live-order-list');
        for(const o of result.items) {
          const row=node('section',undefined,'live-order-row'),info=node('div'),side=node('div',undefined,'live-order-side');
          info.append(node('h3',o.order_id),node('p',dateLabel(o.created_at)),node('span',o.status,'web-status '+o.status.toLowerCase()),
            node('p','Payment: '+o.payment_status+(o.payment_simulated?' (simulation)':'')));
          side.append(node('strong',money(o.total_amount)),link('View details',detailLink(o.order_id)));row.append(info,side);list.append(row);
        }
        card.append(list);
        if(!result.items.length) card.append(node('p','No orders found.'));
        if(result.page>1) card.append(button('Previous',()=>load(result.page-1)));
        if(result.total_pages>1) card.append(node('p','Page '+result.page+' / '+result.total_pages));
        if(result.page<result.total_pages) card.append(button('Next',()=>load(result.page+1)));
        mount.replaceChildren(card);
      } catch(e) { if(requestId===serial) {mount.replaceChildren(message);error(e);} }
    }
    filter.addEventListener('change',()=>load(1));
    search.addEventListener('keydown',e=>{if(e.key==='Enter')load(1);});
    await load(1); await refreshBadge();
  }
  async function orderDetail() {
    const id=new URLSearchParams(location.search).get('code');
    if(!id) throw Error('Order code required');
    const path='orders/'+encodeURIComponent(id);
    async function render(o) {
      const card=node('section',undefined,'web-card live-detail');
      card.append(node('h1','Order details'),node('h2',o.order_id),node('p','Placed: '+dateLabel(o.created_at)),
        node('p','Status: '+o.status),node('p','Payment: '+o.payment_method+' / '+o.payment_status+(o.payment_simulated?' (simulation only)':'')),
        node('p','Recipient: '+o.recipient_name),node('p','Phone: '+o.phone),node('p','Delivery: '+o.full_address));
      if(o.note) card.append(node('p','Note: '+o.note));
      appendItems(card,o.items);
      card.append(node('p','Subtotal: '+money(o.subtotal)),node('p','Shipping: '+money(o.shipping_fee)),node('h2','Total: '+money(o.total_amount)),message);
      message.textContent='';
      if(o.canceled_at) card.append(node('p','Canceled: '+dateLabel(o.canceled_at)));
      if(o.status==='CANCELED' && o.payment_simulated) card.append(node('p','Payment record is simulated. No real refund is needed.'));
      if(o.status==='NEW') {
        const cancel=button('Cancel order',async()=>{
          if(!confirm('Cancel this order? This cannot be undone.')) return;
          cancel.disabled=true;
          try { await render(await api(path+'/cancel','POST',{})); }
          catch(e) {error(e);cancel.disabled=false;}
        });
        card.append(cancel);
      }
      card.append(link('Back to my orders',root+'orders/history.html'));
      mount.replaceChildren(card);
    }
    await render(await api(path)); await refreshBadge();
  }
  const work=page==='cart'?showCart():page==='checkout'?showCheckout():page==='history'?history():page==='order_detail'?orderDetail():confirmation();
  work.catch(e=>{mount.replaceChildren(message);error(e);mount.append(link('Return to menu',root+'menu/menu.html'));});
})();
