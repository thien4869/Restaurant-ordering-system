"""TV2 HTTP smoke test against a temporary SQLite database."""
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time
from urllib.request import Request, urlopen
from urllib.error import HTTPError

def main():
    exe = Path(sys.argv[1]).resolve()
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
    base = f"http://127.0.0.1:{port}"
    env = dict(os.environ, NUTRIBITE_ADMIN_PASSWORD="TestAdminOnly123!")
    with tempfile.TemporaryDirectory() as tmp:
        db = str(Path(tmp) / "test.db")
        def start():
            return subprocess.Popen([str(exe), db, str(port)], env=env,
                cwd=Path(__file__).resolve().parents[1], stdout=subprocess.DEVNULL)
        def call(path, method="GET", data=None, token=None, expected=200, guest=None):
            headers = {}
            if data is not None: headers["Content-Type"] = "application/json"
            if token: headers["Authorization"] = "Bearer " + token
            if guest: headers["X-Guest-Cart"] = guest
            req = Request(base + "/api/" + path, method=method, headers=headers,
                          data=None if data is None else json.dumps(data).encode())
            try:
                with urlopen(req, timeout=5) as res:
                    status, result = res.status, json.load(res)
            except HTTPError as err:
                status, result = err.code, json.load(err)
            assert status == expected, (path, status, expected, result)
            return result
        def ready(proc):
            for _ in range(100):
                try:
                    call("health")
                    return
                except OSError:
                    if proc.poll() is not None: raise RuntimeError("Server exited")
                    time.sleep(.05)
            raise RuntimeError("Server did not start")
        def login(email, password="CustomerOnly123!", role="customer"):
            return call("account/login", "POST", dict(email=email,password=password,role=role))["token"]
        def register(email):
            call("account/register","POST",dict(email=email,name="Test User",phone="0901234567",
                password="CustomerOnly123!",confirm="CustomerOnly123!"),expected=201)
            return login(email)
        proc=start()
        try:
            ready(proc)
            a=register("a@example.com")
            b=register("b@example.com")
            admin=login("admin@demo.com",env["NUTRIBITE_ADMIN_PASSWORD"],"admin")
            call("cart",expected=401)
            call("cart",token=admin,expected=403)
            guest="a"*64; other="b"*64
            call("cart",guest="invalid",expected=400)
            call("cart",token="invalid",guest=guest,expected=401)
            assert call("cart",guest=guest)["total_quantity"]==0
            call("cart/items","POST",{"code":"MN23","quantity":1},guest=guest,expected=409)
            call("cart/items","POST",{"code":"MN06","quantity":2,"price":1},guest=guest)
            assert call("cart",guest=guest)["subtotal"]==158400
            assert call("cart",guest=other)["total_quantity"]==0
            call("cart/items","DELETE",{"code":"MN06"},guest=other,expected=404)
            call("checkout","POST",{},guest=guest,expected=401)
            call("cart/merge","POST",guest=guest,expected=401)
            call("cart/merge","POST",token=admin,guest=guest,expected=403)
            call("cart/items","PATCH",{"code":"MN06","quantity":3},guest=guest)
            call("cart/items","POST",{"code":"MN26","quantity":1},guest=guest)
            call("cart/items","DELETE",{"code":"MN26"},guest=guest)
            call("cart/items","POST",{"code":"MN06","quantity":98},b)
            merged=call("cart/merge","POST",token=b,guest=guest)
            assert merged["total_quantity"]==99 and merged["capped_items"]==[{"code":"MN06","excess":2}]
            assert call("cart/merge","POST",token=b,guest=guest)["total_quantity"]==99
            assert call("cart",guest=guest)["total_quantity"]==0
            call("cart/items","DELETE",{"code":"MN06"},b)
            assert call("cart",token=b)["total_quantity"]==0
            # Keep a guest item across restart, then remove it without affecting either customer.
            call("cart/items","POST",{"code":"MN26","quantity":1},guest=other)
            assert call("cart",token=a)["total_quantity"]==0
            call("cart/items","POST",{"code":"MN23","quantity":1},a,409)
            call("cart/items","POST",{"code":"MN06","quantity":100},a,400)
            call("cart/items","POST",{"code":"MN06","quantity":0},a,400)
            c=call("cart/items","POST",{"code":"MN06","quantity":2,"price":1},a)
            assert c["subtotal"]==158400
            assert call("cart",token=b)["total_quantity"]==0
            c=call("cart/items","PATCH",{"code":"MN06","quantity":3},a)
            assert c["subtotal"]==237600
            call("cart/items","POST",{"code":"MN26","quantity":1},a)
            call("cart/items","DELETE",{"code":"MN26"},a)
            proc.terminate(); proc.wait(timeout=5)
            proc=start(); ready(proc); a=login("a@example.com"); b=login("b@example.com")
            assert call("cart",token=a)["total_quantity"]==3
            assert call("cart",guest=other)["total_quantity"]==1
            call("cart/items","DELETE",{"code":"MN26"},guest=other)
            info=dict(recipient="Test",phone="0901234567",delivery="STANDARD",payment="CASH",
                province="TP. Hồ Chí Minh",district="Quận 1",ward="Phường Bến Nghé",street="12 Nguyen Hue")
            call("checkout","POST",dict(info,ward="bad"),a,400)
            q=call("checkout/quote","POST",info,a)
            assert q["total_amount"]==252600 and q["shipping_fee"]==15000
            call("checkout","POST",dict(info,expected_total=1),a,409)
            assert call("cart",token=a)["total_quantity"]==3
            o=call("checkout","POST",dict(info,total_amount=1,expected_total=q["total_amount"]),a,201)
            assert o["total_amount"]==252600 and o["payment_status"]=="UNPAID"
            import re
            assert re.fullmatch(r"ORD-\d{8}-\d{4}",o["order_id"]) and o["order_id"].endswith("-0001")
            assert call("cart",token=a)["total_quantity"]==0
            call("checkout","POST",info,a,409)
            call("orders/"+o["order_id"],token=b,expected=404)
            call("cart/items","POST",{"code":"MN06","quantity":4},a)
            assert call("checkout/quote","POST",info,a)["shipping_fee"]==0
            assert call("checkout/quote","POST",dict(info,delivery="EXPRESS"),a)["shipping_fee"]==30000
            online=call("checkout","POST",dict(info,delivery="PICKUP",payment="ONLINE",simulation="success"),a,201)
            assert online["shipping_fee"]==0 and online["payment_status"]=="PAID" and online["payment_simulated"]
            call("cart/items","POST",{"code":"MN06","quantity":1},a)
            failed=call("checkout","POST",dict(info,delivery="PICKUP",payment="ONLINE",simulation="failed"),a,201)
            assert failed["payment_status"]=="FAILED" and failed["transaction_id"] is None
            assert len({o["order_id"],online["order_id"],failed["order_id"]})==3
            if failed["order_id"][:13]==o["order_id"][:13]:
                assert online["order_id"].endswith("-0002") and failed["order_id"].endswith("-0003")
            proc.terminate(); proc.wait(timeout=5)
            proc=start(); ready(proc); a=login("a@example.com")
            assert call("orders/"+o["order_id"],token=a)["total_amount"]==252600
            # TV3 history: owner scope, filtering, status transition and persistence.
            b=login("b@example.com")
            history=call("orders",token=a)
            assert history["total_items"]==3 and len(history["items"])==3
            assert call("orders",token=b)["total_items"]==0
            assert call("orders?q="+o["order_id"],token=a)["total_items"]==1
            assert call("orders?status=NEW",token=a)["total_items"]==3
            call("orders?status=bad",token=a,expected=400)
            call("orders?page=0",token=a,expected=400)
            call("orders/"+o["order_id"]+"/cancel","POST",{},b,404)
            canceled=call("orders/"+o["order_id"]+"/cancel","POST",{},a)
            assert canceled["status"]=="CANCELED" and canceled["payment_status"]=="UNPAID"
            call("orders/"+o["order_id"]+"/cancel","POST",{},a,409)
            assert call("orders?status=CANCELED",token=a)["total_items"]==1
            assert call("orders?status=NEW",token=a)["total_items"]==2
            proc.terminate(); proc.wait(timeout=5)
            proc=start(); ready(proc); a=login("a@example.com")
            assert call("orders/"+o["order_id"],token=a)["status"]=="CANCELED"
            # TV4 admin orders: role, search, forward transitions, stale writes, restart.
            admin=login("admin@demo.com",env["NUTRIBITE_ADMIN_PASSWORD"],"admin")
            call("admin/orders",expected=401)
            call("admin/orders",token=a,expected=403)
            all_orders=call("admin/orders",token=admin)
            assert all_orders["total_items"]==3
            assert call("admin/orders?q=a%40example.com",token=admin)["total_items"]==3
            assert call("admin/orders?status=CANCELED",token=admin)["total_items"]==1
            assert call("admin/orders/"+online["order_id"],token=admin)["customer_email"]=="a@example.com"
            status_path="admin/orders/"+online["order_id"]+"/status"
            call(status_path,"PATCH",dict(status="CONFIRMED",expected_status="NEW"),a,403)
            call(status_path,"PATCH",dict(status="COMPLETED",expected_status="NEW"),admin,409)
            call(status_path,"PATCH",dict(status="INVALID",expected_status="NEW"),admin,400)
            before_sold=call("admin/dishes/MN06",token=admin)["sold"]
            call("admin/orders/"+failed["order_id"]+"/status","PATCH",dict(status="CONFIRMED",expected_status="NEW"),admin,409)
            call("admin/orders/"+online["order_id"]+"/payment","POST",token=admin,expected=409)
            for previous,next_status in (("NEW","CONFIRMED"),("CONFIRMED","IN_TRANSIT"),("IN_TRANSIT","COMPLETED")):
                updated=call(status_path,"PATCH",dict(status=next_status,expected_status=previous),admin)
                assert updated["status"]==next_status
                assert call("orders/"+online["order_id"],token=a)["status"]==next_status
                call(status_path,"PATCH",dict(status=next_status,expected_status=previous),admin,409)
                call("orders/"+online["order_id"]+"/cancel","POST",{},a,409)
            call(status_path,"PATCH",dict(status="NEW",expected_status="COMPLETED"),admin,409)
            assert call("admin/dishes/MN06",token=admin)["sold"]==before_sold+4
            call("admin/orders/"+o["order_id"]+"/payment","POST",token=admin,expected=409)
            # A separate cash order, owned by B, keeps A's order assertions intact.
            b=login("b@example.com")  # Previous sessions expired at restart.
            call("cart/items","POST",{"code":"MN06","quantity":2},b)
            cash=call("checkout","POST",dict(info,delivery="PICKUP"),b,201)
            cash_path="admin/orders/"+cash["order_id"]
            assert re.fullmatch(r"ORD-\d{8}-\d{4}",cash["order_id"])
            if cash["order_id"][:13]==o["order_id"][:13]:assert cash["order_id"].endswith("-0004")
            call(cash_path+"/payment","POST",token=b,expected=403)
            call(cash_path+"/payment","POST",expected=401)
            call(cash_path+"/payment","POST",token=admin,expected=409)
            for previous,next_status in (("NEW","CONFIRMED"),("CONFIRMED","IN_TRANSIT"),("IN_TRANSIT","COMPLETED")):
                call(cash_path+"/status","PATCH",dict(status=next_status,expected_status=previous),admin)
            assert call("admin/dishes/MN06",token=admin)["sold"]==before_sold+6
            paid=call(cash_path+"/payment","POST",token=admin)
            assert paid["payment_status"]=="PAID" and paid["paid_at"] and not paid["payment_simulated"]
            call(cash_path+"/payment","POST",token=admin,expected=409)
            assert call("orders/"+cash["order_id"],token=b)["payment_status"]=="PAID"
            proc.terminate(); proc.wait(timeout=5)
            proc=start(); ready(proc)
            admin=login("admin@demo.com",env["NUTRIBITE_ADMIN_PASSWORD"],"admin")
            assert call("admin/orders/"+online["order_id"],token=admin)["status"]=="COMPLETED"
            assert call(cash_path,token=admin)["payment_status"]=="PAID"
            assert call("admin/dishes/MN06",token=admin)["sold"]==before_sold+6
            call(cash_path+"/payment","POST",token=admin,expected=409)
            import sqlite3
            from contextlib import closing
            # sqlite3.Connection's context manager commits/rolls back, but does not close.
            # Explicit closure is required before TemporaryDirectory cleanup on Windows.
            with closing(sqlite3.connect(db)) as connection:
                assert connection.execute("SELECT COUNT(*) FROM api_cash_payment_log WHERE order_id=?",(cash["order_id"],)).fetchone()[0]==1
            for path in ("manage_orders.html","order_detail.html"):
                with urlopen(base+"/src/presentation/admin/orders/"+path,timeout=5) as res:
                    html=res.read().decode()
                    assert "admin-orders-api.js" in html and "group11.js" not in html
            for path in ("cart/cart.html","checkout/checkout.html","checkout/order_confirmation.html","orders/history.html","orders/order_detail.html"):
                with urlopen(base+"/src/presentation/customer/"+path,timeout=5) as res:
                    html=res.read().decode()
                    assert "commerce-api.js" in html and "group11.js" not in html
            # TV5: live account list/search/pagination, edit, soft deletion and order retention.
            a=login("a@example.com"); b=login("b@example.com")
            users=call("admin/users",token=admin)
            assert users["total_items"]==3
            customer=next(u for u in users["items"] if u["email"]=="a@example.com")
            admin_user=next(u for u in users["items"] if u["role"]=="admin")
            user_path="admin/users/"+str(customer["id"])
            admin_path="admin/users/"+str(admin_user["id"])
            assert set(customer)=={"id","email","name","phone","role"}
            call("admin/users",expected=401)
            call("admin/users",token=a,expected=403)
            call(user_path,"PATCH",dict(name="Denied",phone="0901111111"),a,403)
            call(user_path,"DELETE",token=b,expected=403)
            call(admin_path,"DELETE",token=admin,expected=403)
            call(admin_path,"PATCH",dict(name="No",phone="0901111111"),admin,403)
            assert call("admin/users?q=A%40EXAMPLE.COM",token=admin)["total_items"]==1
            assert call("admin/users?page=2",token=admin)["items"]==[]
            call("admin/users?page=0",token=admin,expected=400)
            call(user_path,"PATCH",dict(name="Bad",phone="123"),admin,400)
            call(user_path,"PATCH",dict(name="Bad",phone="0901111111",role="admin"),admin,400)
            changed=call(user_path,"PATCH",dict(name="TV5 Edited",phone="0901111111"),admin)
            assert changed["name"]=="TV5 Edited" and call("account/me",token=a)["phone"]=="0901111111"
            assert call("admin/users?q=TV5%20Edited",token=admin)["total_items"]==1
            # Create nine extra customers to force a second page.
            for i in range(9):
                call("account/register","POST",dict(name="Page User",email=f"page{i}@example.com",phone="0901234567",
                     password="CustomerOnly123!",confirm="CustomerOnly123!"),expected=201)
            assert len(call("admin/users?page=1",token=admin)["items"])==10
            assert len(call("admin/users?page=2",token=admin)["items"])==2
            # Restart before deletion to verify the edit was durable.
            proc.terminate(); proc.wait(timeout=5)
            proc=start(); ready(proc)
            admin=login("admin@demo.com",env["NUTRIBITE_ADMIN_PASSWORD"],"admin")
            a=login("a@example.com")
            assert call("account/me",token=a)["name"]=="TV5 Edited"
            call(user_path,"DELETE",token=admin)
            call(user_path,token=admin,expected=404)
            call(user_path,"DELETE",token=admin,expected=404)
            call("account/me",token=a,expected=401)
            call("cart",token=a,expected=401)
            call("account/login","POST",dict(email="a@example.com",password="CustomerOnly123!",role="customer"),expected=401)
            assert call("admin/users?q=a%40example.com",token=admin)["total_items"]==0
            assert call("admin/orders/"+online["order_id"],token=admin)["customer_email"]=="a@example.com"
            proc.terminate(); proc.wait(timeout=5)
            proc=start(); ready(proc)
            admin=login("admin@demo.com",env["NUTRIBITE_ADMIN_PASSWORD"],"admin")
            assert call("admin/users",token=admin)["total_items"]==11
            call("account/login","POST",dict(email="a@example.com",password="CustomerOnly123!",role="customer"),expected=401)
            call("account/register","POST",dict(email="a@example.com",name="Again",phone="0901234567",
                 password="CustomerOnly123!",confirm="CustomerOnly123!"),expected=409)
            assert call("admin/orders/"+online["order_id"],token=admin)["status"]=="COMPLETED"
            with urlopen(base+"/src/presentation/admin/users/manage_users.html",timeout=5) as res:
                html=res.read().decode()
                assert "admin-users-api.js" in html and "group11.js" not in html
            # A historical random-format ID remains readable and searchable.
            legacy_id="ORD-"+"a1"*16
            with closing(sqlite3.connect(db)) as connection:
                row=connection.execute("SELECT user_id,payload FROM api_orders WHERE order_id=?",(cash["order_id"],)).fetchone()
                snapshot=json.loads(row[1]);snapshot["order_id"]=legacy_id
                connection.execute("INSERT INTO api_orders(order_id,user_id,payload) VALUES(?,?,?)",(legacy_id,row[0],json.dumps(snapshot)))
                connection.commit()
            b=login("b@example.com")
            assert call("orders/"+legacy_id,token=b)["order_id"]==legacy_id
            assert call("admin/orders?q="+legacy_id,token=admin)["total_items"]==1
            call("orders/"+legacy_id,token=admin,expected=403)
        finally:
            proc.terminate(); proc.wait(timeout=5)
    print("Commerce API HTTP smoke: PASS (auth, isolation, cart, price, shipping, checkout, simulated payment, restart, pages, order history, cancellation, admin orders, admin users, guest merge, sold count, cash payment, sequential order IDs)")

if __name__=="__main__":
    main()
