/* TV5 live account management. No localStorage demo data. */
(() => {
  'use strict';
  const key='nutribite_api_token_v1',login='../../customer/account/login.html';
  const workspace=document.getElementById('workspace'),mount=document.getElementById('usersMount');
  const search=document.getElementById('userSearch'),dialog=document.getElementById('userDialog');
  const form=document.getElementById('userForm'),output=document.getElementById('formMessage');
  const node=(tag,text,cls)=>{const e=document.createElement(tag);if(text!==undefined)e.textContent=text;if(cls)e.className=cls;return e;};
  const button=(text,fn)=>{const b=node('button',text,'btn-soft');b.type='button';b.addEventListener('click',fn);return b;};
  const message=node('p','','web-message');message.setAttribute('role','alert');
  const notify=(text,ok=false)=>{message.textContent=text;message.style.color=ok?'#15803d':'#b91c1c';};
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
  document.querySelector('.web-footer').textContent='NutriBite · Group 11 · Live user administration';
  const logout=document.querySelector('.sidebar-logout');logout.removeAttribute('onclick');
  logout.addEventListener('click',async()=>{
    logout.disabled=true;
    try{await api('account/logout','POST');sessionStorage.removeItem(key);location.replace(login);}
    catch(e){workspace.prepend(message);notify(e.message);logout.disabled=false;}
  });
  const close=form.querySelector('button[type=button]');close.removeAttribute('onclick');
  close.addEventListener('click',()=>dialog.close());
  form.elements.name.maxLength=100;
  form.elements.phone.pattern='0[0-9]{8,10}';
  search.maxLength=100;
  let page=1,selected=null,serial=0,busy=false;
  const controls=document.querySelector('.table-controls');
  controls.append(button('Search',()=>load(1)),button('Add customer',()=>edit(null)));
  const passwordFields=[];
  for(const [name,label] of [['password','Initial password'],['confirm','Confirm password']]){
    const wrap=node('label',label,'web-field'),input=node('input',undefined,'form-control');
    input.name=name;input.type='password';input.autocomplete='new-password';input.minLength=8;input.maxLength=128;
    wrap.append(input);form.insertBefore(wrap,output);passwordFields.push({wrap,input});
  }
  async function load(n,preserveMessage=false){
    const seq=++serial;
    if(!preserveMessage)notify('');
    try{
      const data=await api('admin/users?q='+encodeURIComponent(search.value.trim())+'&page='+n);
      if(seq!==serial)return;
      if(n>1&&!data.items.length&&data.total_pages<n){await load(Math.max(1,data.total_pages),preserveMessage);return;}
      page=n;
      const card=node('div');card.append(message,node('p',data.total_items+' active accounts','live-table-count'));
      const table=node('table',undefined,'admin-table users-table'),head=node('thead'),hr=node('tr');
      ['ID','Full name','Email','Phone','Role','Actions'].forEach(t=>hr.append(node('th',t)));
      head.append(hr);table.append(head);
      const body=node('tbody');
      for(const u of data.items){
        const tr=node('tr');
        [u.id,u.name,u.email,u.phone].forEach(v=>tr.append(node('td',String(v))));
        const role=node('td');role.append(node('span',u.role,'web-status '+u.role));tr.append(role);
        const td=node('td'),actions=node('div',undefined,'live-row-actions');td.append(actions);
        if(u.role==='customer'){
          actions.append(button('Edit',()=>edit(u)),button('Delete',async()=>{
            if(busy||!confirm('Disable account '+u.email+'? Login will be blocked; order history is retained.'))return;
            busy=true;
            try{await api('admin/users/'+u.id,'DELETE');notify('Account deleted.',true);await load(page,true);}
            catch(e){notify(e.message);}
            finally{busy=false;}
          }));actions.lastElementChild.classList.add('live-delete');
        }else actions.append(node('span','Protected','web-status'));
        tr.append(td);body.append(tr);
      }
      table.append(body);const wrap=node('div',undefined,'live-table-wrap');wrap.append(table);card.append(wrap);
      if(!data.items.length)card.append(node('p','No users found.'));
      const pager=node('nav',undefined,'live-pagination');
      if(page>1)pager.append(button('Previous',()=>load(page-1)));
      if(data.total_pages>1)pager.append(node('span','Page '+page+' / '+data.total_pages));
      if(page<data.total_pages)pager.append(button('Next',()=>load(page+1)));
      card.append(pager);
      mount.replaceChildren(card);
    }catch(e){if(seq===serial){mount.replaceChildren(message);notify(e.message);}}
  }
  function edit(u){
    if(busy)return;
    form.reset();selected=u?u.id:null;
    form.querySelector('h2').textContent=u?'Edit user':'Add customer';
    form.elements.email.readOnly=!!u;form.elements.email.required=true;form.elements.email.maxLength=100;
    form.elements.email.value=u?u.email:'';form.elements.name.value=u?u.name:'';form.elements.phone.value=u?u.phone:'';
    for(const {wrap,input} of passwordFields){wrap.hidden=!!u;input.disabled=!!u;input.required=!u;}
    output.textContent='';dialog.showModal();
  }
  form.addEventListener('submit',async e=>{
    e.preventDefault();if(busy)return;
    busy=true;const save=form.querySelector('button[type=submit]');save.disabled=true;close.disabled=true;
    try{
      const payload={name:form.elements.name.value,phone:form.elements.phone.value};
      if(selected===null){
        await api('admin/users','POST',{...payload,email:form.elements.email.value,password:form.elements.password.value,confirm:form.elements.confirm.value});
        dialog.close();form.reset();search.value='';notify('Customer created.',true);await load(1,true);
      }else{
        await api('admin/users/'+selected,'PATCH',payload);
        dialog.close();notify('User updated.',true);await load(page,true);
      }
    }catch(e){output.textContent=e.message;output.style.color='#b91c1c';}
    finally{busy=false;save.disabled=false;close.disabled=false;}
  });
  dialog.addEventListener('close',()=>{for(const {input} of passwordFields)input.value='';});
  search.addEventListener('keydown',e=>{if(e.key==='Enter')load(1);});
  async function start(){
    const u=await api('account/me');
    if(u.role!=='admin')throw Error('Administrator account required');
    document.getElementById('headerAvatar').title=u.email;
    await load(1);
  }
  start().catch(e=>{const a=node('a','Return to sign in','btn-soft');a.href=login;workspace.replaceChildren(message,a);notify(e.message);});
})();
