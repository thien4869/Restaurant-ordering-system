(() => {
  'use strict';
  const node=(tag,text,cls)=>{const e=document.createElement(tag);if(text!==undefined)e.textContent=text;if(cls)e.className=cls;return e;};
  const cats=document.getElementById('homeCategories'),featured=document.getElementById('homeFeatured');
  const key='nutribite_api_token_v1';
  const get=async(path,token)=>{const res=await fetch('/api/'+path,{cache:'no-store',headers:token?{Authorization:'Bearer '+token}:{}});if(!res.ok){const e=Error('Unable to load '+path);e.status=res.status;throw e;}return res.json();};
  const img=d=>/^live_[0-9a-f]{32}\.(jpg|png)$/.test(d.image||'')?'/api/dish-images/'+d.image:/^MN0[1-6]$/.test(d.code)&&d.image?'../../assets/img/'+d.code+'.jpg':'';
  async function loadCategories(){
    try{const data=await get('categories');const cards=data.map(c=>{const a=node('a',undefined,'home-category');a.href='../menu/menu.html?category_id='+encodeURIComponent(c.id);a.append(node('strong',c.name),node('span','Browse dishes →'));return a;});cats.replaceChildren(...cards);if(!cards.length)cats.append(node('p','No categories available.'));}catch(e){cats.replaceChildren(node('p','Categories unavailable. Please visit the menu.'));}
  }
  async function loadFeatured(){
    try{const data=await get('menu?sort=ORDERS_DESC&page=1');const dishes=data.items.filter(d=>d.status==='AVAILABLE').slice(0,3);
      featured.replaceChildren(...dishes.map(d=>{const a=node('a',undefined,'home-dish');a.href='../menu/dish_detail.html?code='+encodeURIComponent(d.code);const url=img(d);
        if(url){const photo=node('img');photo.src=url;photo.alt=d.name;photo.loading='lazy';photo.addEventListener('error',()=>photo.replaceWith(node('div','Photo unavailable','home-image-placeholder')));a.append(photo);}
        else a.append(node('div','Photo coming soon','home-image-placeholder'));
        a.append(node('h3',d.name),node('p',d.category_name),node('span',Number(d.final_price).toLocaleString('vi-VN')+' VND','home-price'),node('span','View details →','home-category-link'));return a;}));
      if(!dishes.length)featured.append(node('p','No featured dishes available. Explore the full menu.'));
    }catch(e){featured.replaceChildren(node('p','Featured dishes unavailable. Please visit the menu.'));}
  }
  async function account(){
    const token=sessionStorage.getItem(key);if(!token){
      const guest=sessionStorage.getItem('nutribite_guest_cart_v1');
      if(guest)try{const res=await fetch('/api/cart',{headers:{'X-Guest-Cart':guest},cache:'no-store'});if(res.ok){const cart=await res.json();document.getElementById('cartBadge').textContent=cart.total_quantity+' items';}}catch(e){}
      return;
    }
    const link=document.getElementById('accountLink');
    try{const u=await get('account/me',token);link.textContent='Account';link.href='../account/profile.html';
      if(u.role==='customer'){const cart=await get('cart',token);document.getElementById('cartBadge').textContent=cart.total_quantity+' items';}
    }catch(e){if(e.status===401)sessionStorage.removeItem(key);}
  }
  loadCategories();loadFeatured();account();
})();
