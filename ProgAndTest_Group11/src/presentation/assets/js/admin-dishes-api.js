(() => {
  'use strict';
  const key='nutribite_api_token_v1',login='../../customer/account/login.html';
  const $=id=>document.getElementById(id),mount=$('dishMount'),workspace=$('workspace'),form=$('dishForm'),dialog=$('dishDialog');
  const node=(tag,text,cls)=>{const e=document.createElement(tag);if(text!==undefined)e.textContent=text;if(cls)e.className=cls;return e;};
  const button=(label,fn)=>{const e=node('button',label,'btn-soft');e.type='button';e.addEventListener('click',fn);return e;};
  const msg=node('p','','web-message');msg.setAttribute('role','alert');
  const notify=(text,ok=false)=>{msg.textContent=text;msg.style.color=ok?'#15803d':'#b91c1c';};
  const money=n=>Number(n).toLocaleString('vi-VN')+' VND';
  const imageUrl=d=>/^live_[0-9a-f]{32}\.(jpg|png)$/.test(d.image||'')?'/api/dish-images/'+d.image:
    /^MN0[1-6]$/.test(d.code)&&d.image?'../../assets/img/'+d.code+'.jpg':'';
  async function api(path,method='GET',data){
    const token=sessionStorage.getItem(key);
    if(!token){location.replace(login);throw Error('Sign in required');}
    const headers={Authorization:'Bearer '+token};
    if(data!==undefined)headers['Content-Type']='application/json';
    const res=await fetch('/api/'+path,{method,headers,body:data===undefined?undefined:JSON.stringify(data),cache:'no-store'});
    const result=await res.json();
    if(res.status===401){sessionStorage.removeItem(key);location.replace(login);}
    if(!res.ok)throw Error(result.error||'Request failed');return result;
  }
  let page=1,serial=0,busy=false,editing=null,categories=[];
  function options(){
    const selected=$('category').value;
    $('category').replaceChildren(new Option('All categories',''),...categories.map(c=>new Option(c.name,c.id)));
    $('category').value=selected;
    form.elements.category_id.replaceChildren(...categories.map(c=>new Option(c.name,c.id)));
  }
  async function load(n,preserve=false){
    const seq=++serial;if(!preserve)notify('');
    try{
      const q=new URLSearchParams({q:$('search').value.trim(),status:$('status').value,category_id:$('category').value,page:String(n)});
      const result=await api('admin/dishes?'+q);
      if(seq!==serial)return;
      categories=result.categories;options();
      if(n>1&&!result.items.length&&result.total_pages<n){await load(Math.max(1,result.total_pages),preserve);return;}
      page=n;
      const card=node('div');card.append(msg,node('p',result.total_items+' dishes','live-table-count'));
      const table=node('table',undefined,'data-table dishes-table'),head=node('thead'),hr=node('tr');
      ['Dish ID','Dish name','Category','Price','Discount','Final price','Views / Ordered','Status','Actions'].forEach(t=>hr.append(node('th',t)));
      head.append(hr);table.append(head);const body=node('tbody');
      for(const d of result.items){
        const tr=node('tr');tr.append(node('td',d.code));const name=node('td'),url=imageUrl(d);
        if(url){const img=node('img');img.src=url;img.alt='';img.style.width='48px';img.style.height='40px';img.style.objectFit='cover';name.append(img);}
        name.append(document.createTextNode(' '+d.name));tr.append(name);
        [d.category_name,money(d.price),d.discount+'%',money(d.final_price),d.views+' / '+d.sold].forEach(v=>tr.append(node('td',v)));
        const state=node('td');state.append(node('span',d.status,'web-status '+d.status.toLowerCase()));tr.append(state);
        const td=node('td'),actions=node('div',undefined,'live-row-actions');td.append(actions);actions.append(button('Edit',async()=>{if(busy)return;busy=true;try{open(await api('admin/dishes/'+encodeURIComponent(d.code)));}catch(e){notify(e.message);}finally{busy=false;}}),
          button('Delete',async()=>{if(busy||!confirm('Delete '+d.code+'? Referenced dishes will be discontinued instead.'))return;
            busy=true;try{const result=await api('admin/dishes/'+encodeURIComponent(d.code),'DELETE');notify(result.action==='deleted'?'Dish deleted.':'Dish discontinued to preserve references.',true);await load(page,true);}
            catch(e){notify(e.message);}finally{busy=false;}}));actions.lastElementChild.classList.add('live-delete');
        tr.append(td);body.append(tr);
      }
      table.append(body);const wrap=node('div',undefined,'live-table-wrap');wrap.append(table);card.append(wrap);
      if(!result.items.length)card.append(node('p','No matching dishes.'));
      const pager=node('nav',undefined,'live-pagination');
      if(page>1)pager.append(button('Previous',()=>load(page-1)));
      if(result.total_pages>1)pager.append(node('span','Page '+page+' / '+result.total_pages));
      if(page<result.total_pages)pager.append(button('Next',()=>load(page+1)));
      card.append(pager);
      mount.replaceChildren(card);$('addDish').disabled=false;
    }catch(e){if(seq===serial){mount.replaceChildren(msg);notify(e.message);}}
  }
  function preview(url){$('preview').hidden=!url;if(url)$('preview').src=url;else $('preview').removeAttribute('src');}
  function open(d){
    editing=d||null;form.reset();options();$('formTitle').textContent=d?'Update Dish':'Add New Dish';
    form.elements.code.readOnly=!!d;
    if(d)for(const k of ['code','name','category_id','price','discount','status','description','detail'])form.elements[k].value=d[k];
    else{form.elements.price.value='0';form.elements.discount.value='0';}
    preview(d?imageUrl(d):'');$('formMessage').textContent='';dialog.showModal();
  }
  async function readImage(file){
    if(!['image/jpeg','image/png'].includes(file.type)||file.size>2*1024*1024)throw Error('Choose a JPG or PNG up to 2 MB.');
    return new Promise((resolve,reject)=>{const reader=new FileReader();reader.onload=()=>resolve(reader.result);reader.onerror=()=>reject(Error('Image read failed'));reader.readAsDataURL(file);});
  }
  form.elements.image.addEventListener('change',async()=>{const file=form.elements.image.files[0];try{preview(file?await readImage(file):editing?imageUrl(editing):'');$('formMessage').textContent='';}catch(e){$('formMessage').textContent=e.message;}});
  form.addEventListener('submit',async e=>{
    e.preventDefault();if(busy)return;busy=true;
    const save=form.querySelector('button[type=submit]');save.disabled=true;$('closeDialog').disabled=true;
    try{
      const f=form.elements,payload={name:f.name.value.trim(),category_id:Number(f.category_id.value),price:Number(f.price.value),discount:Number(f.discount.value),status:f.status.value,description:f.description.value,detail:f.detail.value};
      if(!editing)payload.code=f.code.value.trim();
      if(f.image.files[0])payload.image_data=await readImage(f.image.files[0]);else if(f.removeImage.checked)payload.image_data='';
      await api('admin/dishes'+(editing?'/'+encodeURIComponent(editing.code):''),editing?'PATCH':'POST',payload);
      dialog.close();notify('Dish saved.',true);await load(page,true);
    }catch(e){$('formMessage').textContent=e.message;}finally{busy=false;save.disabled=false;$('closeDialog').disabled=false;}
  });
  $('addDish').addEventListener('click',()=>{if(!busy)open(null);});
  $('closeDialog').addEventListener('click',()=>dialog.close());
  $('searchBtn').addEventListener('click',()=>load(1));$('search').addEventListener('keydown',e=>{if(e.key==='Enter')load(1);});
  $('category').addEventListener('change',()=>load(1));$('status').addEventListener('change',()=>load(1));
  const logout=document.querySelector('.sidebar-logout');
  logout.addEventListener('click',async()=>{logout.disabled=true;try{await api('account/logout','POST');sessionStorage.removeItem(key);location.replace(login);}catch(e){workspace.prepend(msg);notify(e.message);logout.disabled=false;}});
  async function start(){const u=await api('account/me');if(u.role!=='admin')throw Error('Administrator account required');$('headerAvatar').title=u.email;await load(1);}
  start().catch(e=>{const a=node('a','Return to sign in','btn-soft');a.href=login;workspace.replaceChildren(msg,a);notify(e.message);});
})();
