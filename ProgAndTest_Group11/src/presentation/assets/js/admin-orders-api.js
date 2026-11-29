/* Live admin orders: server verifies role on every data request. */
(() => {
  'use strict';
  const key='nutribite_api_token_v1', login='../../customer/account/login.html';
  const page=document.body.dataset.page;
  const mount=document.getElementById('ordersMount')||document.getElementById('orderMount');
  const workspace=document.getElementById('workspace');
  const node=(tag,text,cls)=>{const e=document.createElement(tag);if(text!==undefined)e.textContent=text;if(cls)e.className=cls;return e;};
  const button=(label,fn)=>{const b=node('button',label,'btn-soft');b.type='button';b.addEventListener('click',fn);return b;};
  const link=(label,url)=>{const a=node('a',label,'btn-soft');a.href=url;return a;};
  const money=n=>Number(n).toLocaleString('vi-VN')+' VND';
  const date=v=>v?new Date(v.replace(' ','T')+'Z').toLocaleString('vi-VN'):'';
  const states=['NEW','CONFIRMED','IN_TRANSIT','COMPLETED','CANCELED'];
  const transitions={NEW:['CONFIRMED','CANCELED'],CONFIRMED:['IN_TRANSIT','CANCELED'],IN_TRANSIT:['COMPLETED']};
  const message=node('p','','web-message');message.setAttribute('role','alert');
  function error(e){message.textContent=e.message;message.style.color='#b91c1c';}
  async function api(path,method='GET',data){
    const token=sessionStorage.getItem(key);
    if(!token){location.replace(login);throw Error('Sign in required');}
    const headers={Authorization:'Bearer '+token};
    if(data!==undefined)headers['Content-Type']='application/json';
    const res=await fetch('/api/'+path,{method,headers,body:data===undefined?undefined:JSON.stringify(data),cache:'no-store'});
    const result=await res.json();
    if(res.status===401){sessionStorage.removeItem(key);location.replace(login);}
    if(!res.ok)throw Error(result.error||'Request failed');
    return result;
  }
  // Menu, Orders and Users are live.
  const footer=document.querySelector('.web-footer');if(footer)footer.textContent='NutriBite · Group 11 · Live admin orders';
  const logout=document.querySelector('.sidebar-logout');logout.removeAttribute('onclick');
  logout.addEventListener('click',async()=>{
    logout.disabled=true;
    try{await api('account/logout','POST');sessionStorage.removeItem(key);location.replace(login);}
    catch(e){workspace.prepend(message);error(e);logout.disabled=false;}
  });
  async function list(){
    const filter=document.getElementById('orderFilter'),search=document.getElementById('adminSearch');
    search.maxLength=100;
    states.forEach(s=>filter.append(new Option(s,s)));
    const controls=document.querySelector('.table-controls');
    controls.append(button('Search',()=>load(1)));
    let serial=0;
    async function load(n){
      const seq=++serial;
      try{
        const data=await api('admin/orders?status='+filter.value+'&q='+encodeURIComponent(search.value.trim())+'&page='+n);
        if(seq!==serial)return;
        const card=node('div');card.append(node('p',data.total_items+' orders','live-table-count'));
        const table=node('table',undefined,'admin-table orders-table');
        const head=node('thead'),hr=node('tr');
        ['Order number','Customer email','Date','Status','Payment','Total','Action'].forEach(s=>hr.append(node('th',s)));
        head.append(hr);table.append(head);
        const body=node('tbody');
        for(const o of data.items){
          const tr=node('tr');
          [o.order_id,o.customer_email,date(o.created_at)].forEach(v=>tr.append(node('td',v)));
          const state=node('td');state.append(node('span',o.status,'web-status '+o.status.toLowerCase()));tr.append(state);
          const payment=node('td');payment.append(node('div',o.payment_method),node('span',o.payment_status+(o.payment_simulated?' (simulated)':''),'web-status '+o.payment_status.toLowerCase()));tr.append(payment,node('td',money(o.total_amount)));
          const td=node('td');td.append(link('View details','order_detail.html?code='+encodeURIComponent(o.order_id)));tr.append(td);body.append(tr);
        }
        table.append(body);
        const wrap=node('div',undefined,'live-table-wrap');wrap.append(table);card.append(wrap);
        if(!data.items.length)card.append(node('p','No orders found.'));
        const pager=node('nav',undefined,'live-pagination');
        if(n>1)pager.append(button('Previous',()=>load(n-1)));
        if(data.total_pages>1)pager.append(node('span','Page '+n+' / '+data.total_pages));
        if(n<data.total_pages)pager.append(button('Next',()=>load(n+1)));
        card.append(pager);
        mount.replaceChildren(card);
      }catch(e){if(seq===serial){mount.replaceChildren(message);error(e);}}
    }
    filter.addEventListener('change',()=>load(1));search.addEventListener('keydown',e=>{if(e.key==='Enter')load(1);});
    await load(1);
  }
  async function detail(){
    const id=new URLSearchParams(location.search).get('code');if(!id)throw Error('Order code required');
    const path='admin/orders/'+encodeURIComponent(id);
    function render(o){
      const card=node('section',undefined,'web-card live-detail');
      card.append(node('h1','Order details'),node('h2',o.order_id),node('p','Customer: '+o.customer_email),
        node('p','Placed: '+date(o.created_at)),node('p','Status: '+o.status),
        node('p','Payment: '+o.payment_method+' / '+o.payment_status+(o.payment_simulated?' (simulation only)':'')),
        node('p','Recipient: '+o.recipient_name),node('p','Phone: '+o.phone),node('p','Delivery: '+o.full_address));
      if(o.note)card.append(node('p','Note: '+o.note));
      if(o.updated_at)card.append(node('p','Updated: '+date(o.updated_at)));
      if(o.canceled_at)card.append(node('p','Canceled: '+date(o.canceled_at)));
      const items=node('div',undefined,'live-item-list');items.append(node('h3','Ordered dishes'));for(const i of o.items)items.append(node('p',i.name+' · '+i.quantity+' × '+money(i.final_price)+' = '+money(i.line_total)));card.append(items);
      card.append(node('p','Subtotal: '+money(o.subtotal)),node('p','Shipping: '+money(o.shipping_fee)),node('h2','Total: '+money(o.total_amount)),message);
      message.textContent='';
      if(o.paid_at)card.append(node('p','Cash received: '+date(o.paid_at)));
      if(o.payment_method==='CASH'&&o.payment_status==='UNPAID'&&['IN_TRANSIT','COMPLETED'].includes(o.status)){
        const pay=button('Confirm cash received',async()=>{
          if(!confirm('Confirm that '+money(o.total_amount)+' has actually been received?'))return;
          pay.disabled=true;
          try{render(await api(path+'/payment','POST'));}catch(e){error(e);pay.disabled=false;}
        });
        card.append(pay);
      }
      const next=o.payment_method==='ONLINE'&&o.payment_status!=='PAID'?(transitions[o.status]||[]).filter(s=>s==='CANCELED'):(transitions[o.status]||[]);
      if(next.length){
        const select=node('select',undefined,'form-control');next.forEach(s=>select.append(new Option(s,s)));
        const save=button('Update status',async()=>{
          const status=select.value;
          if(!confirm('Change '+o.status+' to '+status+'?'))return;
          save.disabled=true;select.disabled=true;
          try{render(await api(path+'/status','PATCH',{status,expected_status:o.status}));}
          catch(e){error(e);save.disabled=false;select.disabled=false;}
        });
        card.append(node('h3','Update order status'),select,save,button('Reload',async()=>{try{render(await api(path));}catch(e){error(e);}}));
      }else card.append(node('p','No further order status changes allowed.'));
      card.append(link('Back to orders','manage_orders.html'));
      mount.replaceChildren(card);
    }
    render(await api(path));
  }
  async function start(){
    const user=await api('account/me');
    if(user.role!=='admin')throw Error('Administrator account required');
    const avatar=document.getElementById('headerAvatar');avatar.textContent='A';avatar.title=user.email;
    if(page==='manage_orders')await list();else await detail();
  }
  start().catch(e=>{workspace.replaceChildren(message,link('Return to sign in',login));error(e);});
})();
