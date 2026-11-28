/* Live TV2 preview; no demo data or payment gateway. */
(() => {
  'use strict';
  const tokenKey = 'nutribite_api_token_v1';
  const root = '/src/presentation/customer/';
  const signIn = () => location.assign(root + 'account/login.html');
  const money = n => Number(n).toLocaleString('vi-VN') + ' VND';
  async function api(path, method='GET', data) {
    const token=sessionStorage.getItem(tokenKey);
    if (!token) { signIn(); throw Error('Sign in required'); }
    const headers={Authorization:'Bearer '+token};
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
    if(!sessionStorage.getItem(tokenKey)) return;
    try { badge(await api('cart')); } catch(e) { /* menu remains available to admin */ }
  }
  async function add(code,quantity) { const c=await api('cart/items','POST',{code,quantity}); badge(c); return c; }
  window.NutriCommerce={add,refreshBadge};
  const page=document.body.dataset.page;
  if(!['cart','checkout','order_confirmation'].includes(page)) return;
  document.querySelectorAll('.nav-pill a[href*="/orders/"], .nav-pill a[href*="/admin/"]').forEach(el=>el.remove());
  const footer=document.querySelector('.web-footer');
  if(footer) footer.textContent='NutriBite · Group 11 · Live cart and simulated checkout';
  const mount=document.getElementById('cartMount')||document.getElementById('confirmationMount')||document.getElementById('checkoutSummary');
  const node=(tag,text,cls)=>{ const el=document.createElement(tag); if(text!==undefined) el.textContent=text; if(cls) el.className=cls; return el; };
  const link=(label,url)=>{ const a=node('a',label,'btn-soft'); a.href=url; return a; };
  const button=(label,handler)=>{ const b=node('button',label,'btn-soft'); b.type='button'; b.addEventListener('click',handler); return b; };
  const message=node('p','','web-message'); message.setAttribute('role','alert');
  function error(e) { message.textContent=e.message; message.style.color='#b91c1c'; }
  function appendItems(container,items) {
    for(const i of items) {
      const row=node('p',i.name+' × '+i.quantity+' — '+money(i.line_total));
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
      const row=node('section',undefined,'web-card');
      row.append(node('h3',i.name),node('p',money(i.final_price)+' × '+i.quantity+' = '+money(i.line_total)));
      if(!i.available) row.append(node('p','Unavailable — remove before checkout'));
      const mutate=async (method,qty)=>{
        if(busy) return; busy=true;
        card.querySelectorAll('button').forEach(b=>b.disabled=true);
        try { const data={code:i.code}; if(qty!==undefined)data.quantity=qty;
          const updated=await api('cart/items',method,data); badge(updated); renderCart(updated);
        } catch(e) { error(e); card.querySelectorAll('button').forEach(b=>b.disabled=false); }
        finally {busy=false;}
      };
      row.append(button('−',()=>mutate('PATCH',i.quantity-1)),button('+',()=>mutate('PATCH',i.quantity+1)),button('Remove',()=>mutate('DELETE')));
      card.append(row);
    }
    if(!c.items.length) card.append(node('p','Your cart is empty.'));
    card.append(node('h2','Subtotal: '+money(c.subtotal)),link('Continue shopping',root+'menu/menu.html'));
    if(c.can_checkout) card.append(link('Proceed to checkout',root+'checkout/checkout.html'));
    mount.replaceChildren(card);
  }
  async function showCheckout() {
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
    card.append(node('p','Shipping: '+money(o.shipping_fee)),node('h2','Total: '+money(o.total_amount)),link('Back to menu',root+'menu/menu.html'));
    if(o.payment_status==='FAILED') card.append(node('p','Simulated payment failed. No money was collected.'));
    mount.replaceChildren(card); badge({total_quantity:0});
  }
  const work=page==='cart'?showCart():page==='checkout'?showCheckout():confirmation();
  work.catch(e=>{mount.replaceChildren(message);error(e);mount.append(link('Return to menu',root+'menu/menu.html'));});
})();
