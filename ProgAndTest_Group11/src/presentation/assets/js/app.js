/* ==========================================================================
   NutriBite – Group 11 (TV1 Menu Module)
   Shared Data, PriceHelper, TextHelper, Cart State & Role Session
   Mirrors C++ MenuService.cpp, PriceHelper.cpp, TextHelper.cpp & seed_menu.sql
   ========================================================================== */

const STORAGE_DISHES = "nutribite_tv1_dishes_v2";
const STORAGE_CART   = "nutribite_tv1_cart_v2";
const STORAGE_ROLE   = "nutribite_tv1_role_v2";

const CATEGORIES = [
  { id: 1, name: "Main Course" },
  { id: 2, name: "Appetizer" },
  { id: 3, name: "Dessert" },
  { id: 4, name: "Drink" }
];

// 26 sample dishes from database/seed_menu.sql (21 Available, 3 Sold Out, 2 Discontinued)
const SEED_DISHES = [
  { code: "MN01", category_id: 1, name: "Quinoa Power Bowl", image: "MN01.jpg", price: 65000, discount: 0, status: "AVAILABLE", description: "Quinoa bowl with roasted vegetables and chickpeas.", detail: "Quinoa bowl with roasted vegetables and chickpeas. Served in a bowl with fresh seasonal vegetables and a house dressing.", views: 188, sold: 120, inOrders: true },
  { code: "MN02", category_id: 1, name: "High Protein Bowl", image: "MN02.jpg", price: 60000, discount: 0, status: "AVAILABLE", description: "Grilled chicken, grains and fresh greens.", detail: "Grilled chicken, grains and fresh greens. Served in a bowl with fresh seasonal vegetables and a house dressing.", views: 164, sold: 98, inOrders: false },
  { code: "MN03", category_id: 1, name: "Balanced Green Bowl", image: "MN03.jpg", price: 55000, discount: 0, status: "AVAILABLE", description: "Avocado, greens and herb-roasted chicken.", detail: "Avocado, greens and herb-roasted chicken. Served in a bowl with fresh seasonal vegetables and a house dressing.", views: 142, sold: 84, inOrders: false },
  { code: "MN04", category_id: 1, name: "Vegan Energy Bowl", image: "MN04.jpg", price: 60000, discount: 0, status: "SOLD_OUT", description: "Plant-based bowl with roasted sweet potato.", detail: "Plant-based bowl with roasted sweet potato. Served in a bowl with fresh seasonal vegetables and a house dressing.", views: 120, sold: 66, inOrders: false },
  { code: "MN05", category_id: 2, name: "Salmon Avocado Salad", image: "MN05.jpg", price: 68000, discount: 10, status: "AVAILABLE", description: "Seared salmon, avocado and mixed greens.", detail: "Seared salmon, avocado and mixed greens. Tossed with fresh greens and a light house dressing.", views: 98, sold: 52, inOrders: false },
  { code: "MN06", category_id: 1, name: "Grilled Steak & Asparagus", image: "MN06.jpg", price: 88000, discount: 10, status: "AVAILABLE", description: "Pan-seared steak with roasted potatoes and asparagus.", detail: "Pan-seared steak with roasted potatoes and asparagus. A filling main course, cooked fresh to order.", views: 124, sold: 86, inOrders: true },
  { code: "MN07", category_id: 1, name: "Berry Acai Bowl", image: "", price: 52000, discount: 0, status: "DISCONTINUED", description: "Acai blended with berries and granola.", detail: "Acai blended with berries and granola. Served in a bowl with fresh seasonal vegetables and a house dressing.", views: 45, sold: 12, inOrders: true },
  { code: "MN08", category_id: 2, name: "Caesar Chicken Salad", image: "", price: 59000, discount: 0, status: "AVAILABLE", description: "Romaine, grilled chicken and parmesan.", detail: "Romaine, grilled chicken and parmesan. Tossed with fresh greens and a light house dressing.", views: 77, sold: 40, inOrders: false },
  { code: "MN09", category_id: 2, name: "Greek Salad", image: "", price: 52000, discount: 15, status: "AVAILABLE", description: "Tomato, cucumber, olives and feta.", detail: "Tomato, cucumber, olives and feta. Tossed with fresh greens and a light house dressing.", views: 64, sold: 31, inOrders: false },
  { code: "MN10", category_id: 2, name: "Gỏi cuốn tôm thịt", image: "", price: 45000, discount: 0, status: "AVAILABLE", description: "Fresh rolls with shrimp, pork and herbs.", detail: "Fresh rolls with shrimp, pork and herbs. Tossed with fresh greens and a light house dressing.", views: 110, sold: 75, inOrders: false },
  { code: "MN11", category_id: 1, name: "Phở bò", image: "", price: 55000, discount: 0, status: "AVAILABLE", description: "Rice noodle soup with sliced beef.", detail: "Rice noodle soup with sliced beef. A filling main course, cooked fresh to order.", views: 210, sold: 160, inOrders: true },
  { code: "MN12", category_id: 1, name: "Bún chả Hà Nội", image: "", price: 50000, discount: 0, status: "AVAILABLE", description: "Grilled pork patties with vermicelli and herbs.", detail: "Grilled pork patties with vermicelli and herbs. A filling main course, cooked fresh to order.", views: 150, sold: 102, inOrders: false },
  { code: "MN13", category_id: 1, name: "Cơm tấm sườn bì chả", image: "", price: 48000, discount: 5, status: "AVAILABLE", description: "Broken rice with grilled pork chop.", detail: "Broken rice with grilled pork chop. A filling main course, cooked fresh to order.", views: 132, sold: 90, inOrders: false },
  { code: "MN14", category_id: 1, name: "Bún bò Huế", image: "", price: 52000, discount: 0, status: "SOLD_OUT", description: "Spicy Hue-style beef noodle soup.", detail: "Spicy Hue-style beef noodle soup. A filling main course, cooked fresh to order.", views: 95, sold: 58, inOrders: false },
  { code: "MN15", category_id: 1, name: "Bánh mì thịt nướng", image: "", price: 30000, discount: 0, status: "AVAILABLE", description: "Crispy baguette with grilled pork.", detail: "Crispy baguette with grilled pork. A filling main course, cooked fresh to order.", views: 175, sold: 140, inOrders: false },
  { code: "MN16", category_id: 1, name: "Salmon Teriyaki", image: "", price: 95000, discount: 20, status: "AVAILABLE", description: "Teriyaki glazed salmon with steamed rice.", detail: "Teriyaki glazed salmon with steamed rice. A filling main course, cooked fresh to order.", views: 88, sold: 47, inOrders: false },
  { code: "MN17", category_id: 1, name: "Chicken Curry Rice", image: "", price: 58000, discount: 0, status: "AVAILABLE", description: "Mild chicken curry served with rice.", detail: "Mild chicken curry served with rice. A filling main course, cooked fresh to order.", views: 70, sold: 36, inOrders: false },
  { code: "MN18", category_id: 4, name: "Cà phê sữa đá", image: "", price: 29000, discount: 0, status: "AVAILABLE", description: "Vietnamese iced coffee with condensed milk.", detail: "Vietnamese iced coffee with condensed milk. Made fresh to order and served chilled.", views: 230, sold: 190, inOrders: false },
  { code: "MN19", category_id: 4, name: "Trà đào cam sả", image: "", price: 35000, discount: 10, status: "AVAILABLE", description: "Peach tea with orange and lemongrass.", detail: "Peach tea with orange and lemongrass. Made fresh to order and served chilled.", views: 140, sold: 99, inOrders: false },
  { code: "MN20", category_id: 4, name: "Nước ép cam", image: "", price: 32000, discount: 0, status: "AVAILABLE", description: "Freshly squeezed orange juice.", detail: "Freshly squeezed orange juice. Made fresh to order and served chilled.", views: 85, sold: 60, inOrders: false },
  { code: "MN21", category_id: 4, name: "Sinh tố bơ", image: "", price: 38000, discount: 0, status: "AVAILABLE", description: "Creamy avocado smoothie.", detail: "Creamy avocado smoothie. Made fresh to order and served chilled.", views: 100, sold: 70, inOrders: false },
  { code: "MN22", category_id: 4, name: "Matcha Latte", image: "", price: 42000, discount: 0, status: "AVAILABLE", description: "Matcha green tea with steamed milk.", detail: "Matcha green tea with steamed milk. Made fresh to order and served chilled.", views: 72, sold: 44, inOrders: false },
  { code: "MN23", category_id: 4, name: "Detox Green Juice", image: "", price: 40000, discount: 0, status: "SOLD_OUT", description: "Cold-pressed celery, apple and spinach juice.", detail: "Cold-pressed celery, apple and spinach juice. Made fresh to order and served chilled.", views: 60, sold: 28, inOrders: false },
  { code: "MN24", category_id: 4, name: "Nước dừa tươi", image: "", price: 25000, discount: 0, status: "DISCONTINUED", description: "Fresh young coconut water.", detail: "Fresh young coconut water. Made fresh to order and served chilled.", views: 40, sold: 15, inOrders: false },
  { code: "MN25", category_id: 4, name: "Sinh tố dâu", image: "", price: 39000, discount: 0, status: "AVAILABLE", description: "Strawberry smoothie.", detail: "Strawberry smoothie. Made fresh to order and served chilled.", views: 66, sold: 38, inOrders: false },
  { code: "MN26", category_id: 4, name: "Trà tắc", image: "", price: 22000, discount: 0, status: "AVAILABLE", description: "Iced tea with kumquat.", detail: "Iced tea with kumquat. Made fresh to order and served chilled.", views: 58, sold: 33, inOrders: false }
];

// Clean generated SVG artwork for dishes without uploaded photos (MN07-MN26 & new dishes)
function dishArtworkDataUri(dish) {
  const cat = Number(dish.category_id);
  const palettes = {
    1: { bg: "#F5E7D7", plate: "#FFFDF9", c1: "#C95D1E", c2: "#3B8C4F", c3: "#E39B2B", label: "MAIN" },
    2: { bg: "#E7F1E4", plate: "#FFFDF9", c1: "#3F9B54", c2: "#E87A3E", c3: "#89C34A", label: "APPETIZER" },
    3: { bg: "#F9E7EC", plate: "#FFFDF9", c1: "#D96688", c2: "#F2B84B", c3: "#8E4B2E", label: "DESSERT" },
    4: { bg: "#E5F0F5", plate: "#FFFFFF", c1: "#EA6A12", c2: "#2E8B57", c3: "#D99B26", label: "DRINK" }
  };
  const p = palettes[cat] || palettes[1];
  const isDrink = cat === 4;
  const graphic = isDrink
    ? `<rect x="86" y="42" width="68" height="120" rx="14" fill="${p.plate}" stroke="#D9CEC3" stroke-width="3"/>
       <rect x="94" y="68" width="52" height="86" rx="10" fill="${p.c1}" opacity="0.88"/>
       <circle cx="110" cy="96" r="10" fill="#FFFFFF" opacity="0.35"/>
       <circle cx="130" cy="122" r="8" fill="#FFFFFF" opacity="0.35"/>
       <line x1="126" y1="22" x2="116" y2="90" stroke="${p.c2}" stroke-width="6" stroke-linecap="round"/>`
    : `<circle cx="120" cy="112" r="68" fill="${p.plate}" stroke="#E3D7CA" stroke-width="3"/>
       <circle cx="120" cy="112" r="52" fill="#FEF4E4"/>
       <path d="M120 112 L120 62 A50 50 0 0 1 170 112 Z" fill="${p.c2}" opacity="0.88"/>
       <path d="M120 112 L170 112 A50 50 0 0 1 120 162 Z" fill="${p.c1}" opacity="0.88"/>
       <path d="M120 112 L120 162 A50 50 0 0 1 70 112 Z" fill="${p.c3}" opacity="0.88"/>
       <circle cx="120" cy="112" r="16" fill="#FFFFFF" stroke="#E5DDD5" stroke-width="2"/>`;
  const svg = `<svg xmlns="http://www.w3.org/2000/svg" width="240" height="240" viewBox="0 0 240 240">
    <rect width="240" height="240" fill="${p.bg}"/>
    ${graphic}
    <rect x="64" y="194" width="112" height="26" rx="13" fill="#1F1915" opacity="0.78"/>
    <text x="120" y="211" font-family="Inter,Arial,sans-serif" font-size="12" font-weight="700" fill="#FFFFFF" text-anchor="middle">#${dish.code} • ${p.label}</text>
  </svg>`;
  return "data:image/svg+xml;charset=UTF-8," + encodeURIComponent(svg);
}

function resolveDishImage(dish, imgBasePath, preferDetail = false) {
  if (dish.image && dish.image.startsWith("data:")) return dish.image;
  if (preferDetail && dish.code === "MN06" && dish.image === "MN06.jpg") {
    return imgBasePath + "MN06_detail.jpg";
  }
  if (dish.image) return imgBasePath + dish.image;
  return dishArtworkDataUri(dish);
}

// ---- Persistence ----
function loadDishes() {
  try {
    const raw = localStorage.getItem(STORAGE_DISHES);
    if (raw) {
      const parsed = JSON.parse(raw);
      if (Array.isArray(parsed) && true) return parsed;
    }
  } catch (e) {}
  return JSON.parse(JSON.stringify(SEED_DISHES));
}

function saveDishes(list) {
  localStorage.setItem(STORAGE_DISHES, JSON.stringify(list));
}

function resetSeedData() {
  if (getRole() !== "admin") return;
  const used = new Set(readStore("nb_orders", []).flatMap(o => o.items.map(i=>i.code)));
  const current = loadDishes();
  const seed = SEED_DISHES.map(d=>({...d, inOrders:d.inOrders||used.has(d.code)}));
  current.filter(d=>used.has(d.code)&&!seed.some(x=>x.code===d.code)).forEach(d=>seed.push({...d,status:"DISCONTINUED",inOrders:true}));
  saveDishes(seed);
}
function readStore(key, fallback) { try { return JSON.parse(localStorage.getItem(key)) ?? fallback; } catch { return fallback; } }
function writeStore(key, value) { localStorage.setItem(key, JSON.stringify(value)); }
function currentUser() { const email = readStore("nb_session", null); return readStore("nb_users", []).find(u=>u.email===email) || null; }
function getRole() { return currentUser()?.role || "guest"; }
function setRole(role) { if(role === "guest") localStorage.removeItem("nb_session"); }
function cartKey() { return "nb_cart_" + (currentUser()?.email || "guest"); }
function loadCart() { return readStore(cartKey(), []); }
function saveCart(cart) { writeStore(cartKey(), cart); }

// ---- Single shared PriceHelper (CONVENTIONS B.4) ----
function priceAfterDiscount(price, discount) {
  const d = Math.max(0, Math.min(100, Number(discount) || 0));
  return Math.floor((Number(price) * (100 - d) + 50) / 100);
}

function formatVnd(amount) {
  const n = Math.trunc(Number(amount) || 0);
  const sign = n < 0 ? "-" : "";
  return sign + Math.abs(n).toString().replace(/\B(?=(\d{3})+(?!\d))/g, ".") + " VND";
}

function categoryName(id) {
  const c = CATEGORIES.find(x => x.id === Number(id));
  return c ? c.name : "";
}

function statusLabel(status) {
  if (status === "AVAILABLE") return "Available";
  if (status === "SOLD_OUT") return "Sold Out";
  return "Discontinued";
}

function statusBadgeClass(status) {
  if (status === "AVAILABLE") return "badge badge-available";
  if (status === "SOLD_OUT") return "badge badge-soldout";
  return "badge badge-discontinued";
}

// ---- Vietnamese diacritic-insensitive normalizer (mirrors TextHelper.cpp) ----
function normalizeText(str) {
  return String(str || "")
    .normalize("NFD")
    .replace(/[\u0300-\u036f]/g, "")
    .replace(/đ/g, "d")
    .replace(/Đ/g, "D")
    .toLowerCase()
    .replace(/\s+/g, " ")
    .trim();
}

function compareCode(a, b) {
  const mA = String(a).match(/^([A-Za-z]+)(\d+)$/);
  const mB = String(b).match(/^([A-Za-z]+)(\d+)$/);
  if (mA && mB && mA[1] === mB[1]) return Number(mA[2]) - Number(mB[2]);
  return String(a).localeCompare(String(b));
}

function escapeHtml(str) {
  return String(str || "")
    .replace(/&/g, "&amp;")
    .replace(/</g, "&lt;")
    .replace(/>/g, "&gt;")
    .replace(/"/g, "&quot;")
    .replace(/'/g, "&#39;");
}

function showToast(msg) {
  const el = document.getElementById("toast");
  if (!el) return;
  el.textContent = msg;
  el.classList.add("show");
  clearTimeout(window._toastTimer);
  window._toastTimer = setTimeout(() => el.classList.remove("show"), 3000);
}

// ---- Cart Drawer Helpers (live preview, clearly linked to TV2 Manage Cart) ----
function addDishToCart(code, qty = 1) {
  if(getRole() !== "customer") { showToast("Please sign in as a customer to add dishes."); return false; }
  if(!Number.isSafeInteger(qty) || qty < 1 || qty > 99) { showToast("Quantity must be between 1 and 99."); return false; }
  const dishes = loadDishes();
  const dish = dishes.find(d => d.code === code && d.status !== "DISCONTINUED");
  if (!dish) { showToast("Dish not found"); return false; }
  if (dish.status === "SOLD_OUT") { showToast("This dish is sold out."); return false; }
  const cart = loadCart();
  const existing = cart.find(item => item.code === code);
  if (existing && existing.qty + qty > 99) { showToast("Maximum quantity is 99."); return false; }
  if (existing) existing.qty += qty;
  else cart.push({ code, qty });
  saveCart(cart);
  updateCartBadge();
  return true;
}

function getCartItemCount() {
  const dishes = loadDishes();
  const validCodes = new Set(dishes.filter(d => d.status === "AVAILABLE").map(d => d.code));
  return loadCart()
    .filter(item => validCodes.has(item.code))
    .reduce((sum, item) => sum + item.qty, 0);
}

function updateCartBadge() {
  const el = document.getElementById("cartBadge");
  if (!el) return;
  const count = getCartItemCount();
  el.textContent = count === 1 ? "1 item" : `${count} items`;
}

function openCartDrawer() {
  renderCartDrawer();
  const drawer = document.getElementById("cartDrawer");
  if (drawer) drawer.classList.add("open");
}

function closeCartDrawer() {
  const drawer = document.getElementById("cartDrawer");
  if (drawer) drawer.classList.remove("open");
}

function changeCartQty(code, delta) {
  let cart = loadCart();
  const item = cart.find(x => x.code === code);
  if (!item) return;
  item.qty = Math.min(99, item.qty + delta);
  if (item.qty <= 0) cart = cart.filter(x => x.code !== code);
  saveCart(cart);
  updateCartBadge();
  renderCartDrawer();
}

function renderCartDrawer() {
  const mount = document.getElementById("cartDrawerItems");
  const totalEl = document.getElementById("cartDrawerTotal");
  if (!mount || !totalEl) return;
  const dishes = loadDishes();
  const cart = loadCart();
  let total = 0;
  const validRows = [];
  for (const item of cart) {
    const d = dishes.find(x => x.code === item.code && x.status === "AVAILABLE");
    if (!d) continue;
    const unit = priceAfterDiscount(d.price, d.discount);
    const sub = unit * item.qty;
    total += sub;
    validRows.push(`
      <div class="drawer-item">
        <div>
          <div style="font-weight:700; font-size:14px;">${escapeHtml(d.name)}</div>
          <div style="font-size:12px; color:#7A7067;">${formatVnd(unit)} × ${item.qty} = <strong>${formatVnd(sub)}</strong></div>
        </div>
        <div class="drawer-item-qty">
          <button type="button" onclick="changeCartQty('${d.code}', -1)">-</button>
          <span style="min-width:18px; text-align:center; font-weight:700; font-size:13px;">${item.qty}</span>
          <button type="button" onclick="changeCartQty('${d.code}', 1)">+</button>
        </div>
      </div>`);
  }
  mount.innerHTML = validRows.length
    ? validRows.join("")
    : `<div class="empty-state" style="padding:32px 16px;">Your cart is empty.</div>`;
  totalEl.textContent = formatVnd(total);
}

function syncHeaderRoleUI() {
  const sel = document.getElementById("roleSwitcher");
  const av = document.getElementById("headerAvatar");
  const role = getRole();
  if (sel) sel.value = role;
  if (av) {
    av.textContent = role === "admin" ? "A" : (role === "customer" ? "U" : "G");
    av.style.background = role === "admin" ? "#6B3A14" : (role === "customer" ? "#B58467" : "#9CA3AF");
    av.title = "Current Role: " + role.toUpperCase();
    if(av.tagName === "A") {
      av.href = role === "guest" ? "../account/login.html" : "../account/profile.html";
      av.textContent = role === "guest" ? "Sign in" : (currentUser()?.name || "U").charAt(0).toUpperCase();
      av.className = role === "guest" ? "btn-soft" : "avatar-circle";
      if(role === "guest") av.style.background = "";
    }
  }
}
