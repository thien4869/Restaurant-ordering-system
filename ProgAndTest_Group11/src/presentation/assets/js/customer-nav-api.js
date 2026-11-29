/* Shared live customer navigation. Never infer administrator role from local storage. */
(() => {
  'use strict';
  const key='nutribite_api_token_v1';
  const header=document.querySelector('.site-header .header-actions');
  if(!header)return;
  const link=document.createElement('a');
  link.id='returnToAdmin';
  link.className='btn-soft return-admin';
  link.href='/src/presentation/admin/orders/manage_orders.html';
  link.textContent='Admin Panel';
  link.title='Return to the administrator dashboard';
  link.hidden=true;
  header.prepend(link);
  let generation=0;
  async function refresh(){
    const seq=++generation;
    link.hidden=true;
    const token=sessionStorage.getItem(key);
    if(!token)return;
    try{
      const res=await fetch('/api/account/me',{headers:{Authorization:'Bearer '+token},cache:'no-store'});
      if(!res.ok)return;
      const user=await res.json();
      if(seq===generation && sessionStorage.getItem(key)===token && user.role==='admin')link.hidden=false;
    }catch(e){ /* Do not reveal admin navigation if verification fails. */ }
  }
  refresh();
  window.addEventListener('pageshow',e=>{if(e.persisted)refresh();});
  document.addEventListener('visibilitychange',()=>{if(!document.hidden)refresh();});
})();
