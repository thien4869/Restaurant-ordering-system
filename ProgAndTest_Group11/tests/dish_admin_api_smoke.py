"""Live TV1 admin integration test using an isolated temporary database."""
import base64
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time
from urllib.error import HTTPError
from urllib.request import Request, urlopen

# Tiny valid PNG, no personal or real restaurant data.
PNG = base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+Xj1sAAAAASUVORK5CYII=")

def main():
    exe = Path(sys.argv[1]).resolve()
    env = dict(os.environ, NUTRIBITE_ADMIN_PASSWORD="TestAdminOnly123!")
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
    base = f"http://127.0.0.1:{port}"
    with tempfile.TemporaryDirectory() as tmp:
        db = str(Path(tmp) / "test.db")
        def start():
            return subprocess.Popen([str(exe), db, str(port)], env=env,
                cwd=Path(__file__).resolve().parents[1], stdout=subprocess.DEVNULL)
        def call(path, method="GET", data=None, token=None, expected=200):
            headers = {}
            if data is not None:
                headers["Content-Type"] = "application/json"
            if token:
                headers["Authorization"] = "Bearer " + token
            req = Request(base + "/api/" + path, method=method, headers=headers,
                          data=None if data is None else json.dumps(data).encode())
            try:
                with urlopen(req, timeout=10) as res:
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
                    if proc.poll() is not None:
                        raise RuntimeError("API process exited")
                    time.sleep(.05)
            raise RuntimeError("API did not start")
        def login(role):
            email, password = ("admin@demo.com", env["NUTRIBITE_ADMIN_PASSWORD"]) if role == "admin" else ("dish@example.com", "CustomerOnly123!")
            return call("account/login","POST",dict(email=email,password=password,role=role))["token"]
        proc = start()
        try:
            ready(proc)
            admin = login("admin")
            call("account/register","POST",dict(name="Test User",email="dish@example.com",phone="0901234567",
                password="CustomerOnly123!",confirm="CustomerOnly123!"),expected=201)
            customer = login("customer")
            route = "admin/dishes"
            call(route,expected=401)
            call(route,token=customer,expected=403)
            all_dishes = call(route,token=admin)
            assert all_dishes["total_items"] >= 24
            assert len(all_dishes["items"])==20
            assert len(all_dishes["categories"])==4
            assert call(route+"?page=2",token=admin)["items"]
            assert call(route+"?status=DISCONTINUED",token=admin)["items"]
            call(route+"?page=0",token=admin,expected=400)
            cat=all_dishes["categories"][0]["id"]
            fields=dict(name="TV1 Smoke Dish",category_id=cat,price=100000,discount=10,
                        status="AVAILABLE",description="Test",detail="Temporary dish")
            dish=dict(fields,code="TV1-SMOKE")
            item=route+"/TV1-SMOKE"
            call(route,"POST",dish,customer,403)
            call(route,"POST",dict(dish,price=-1),admin,400)
            call(route,"POST",dict(dish,discount=101),admin,400)
            call(route,"POST",dict(dish,category_id=2147483647),admin,400)
            call(route,"POST",dict(dish,image_data="data:image/png;base64,AAAA"),admin,400)
            created=call(route,"POST",dict(dish,image_data="data:image/png;base64,"+base64.b64encode(PNG).decode()),admin,201)
            assert created["final_price"]==90000 and created["views"]==0
            filename=created["image"]
            with urlopen(base+"/api/dish-images/"+filename,timeout=5) as res:
                assert res.headers.get_content_type()=="image/png" and res.read()==PNG
            call(route,"POST",dict(dish,code="tv1-smoke"),admin,409)
            assert call(route+"?q=TV1%20Smoke&status=AVAILABLE&category_id="+str(cat),token=admin)["total_items"]==1
            assert call("menu/TV1-SMOKE")["final_price"]==90000
            call("cart/items","POST",dict(code="TV1-SMOKE",quantity=2),customer)
            updated=call(item,"PATCH",dict(fields,price=120000,discount=25),admin)
            assert updated["final_price"]==90000 and updated["image"]==filename and updated["views"]>=1
            updated=call(item,"PATCH",dict(fields,price=120000,discount=10),admin)
            assert updated["final_price"]==108000
            assert call("cart",token=customer)["subtotal"]==216000
            call(item,"PATCH",dict(fields,status="SOLD_OUT"),admin)
            call("cart/items","POST",dict(code="TV1-SMOKE",quantity=1),customer,409)
            assert not call("cart",token=customer)["can_checkout"]
            call(item,"PATCH",dict(fields,price=120000,discount=10),admin)
            order=call("checkout","POST",dict(recipient="Test",phone="0901234567",delivery="PICKUP",payment="CASH"),customer,201)
            assert order["total_amount"]==216000
            assert call(item,"DELETE",token=admin)["action"]=="discontinued"
            call("menu/TV1-SMOKE",expected=404)
            assert call(item,token=admin)["status"]=="DISCONTINUED"
            assert call("orders/"+order["order_id"],token=customer)["total_amount"]==216000
            unused=call(route,"POST",dict(fields,code="TV1-UNUSED"),admin,201)
            assert call(route+"/TV1-UNUSED","DELETE",token=admin)["action"]=="deleted"
            call(route+"/TV1-UNUSED",token=admin,expected=404)
            proc.terminate();proc.wait(timeout=5)
            proc=start();ready(proc);admin=login("admin")
            assert call(item,token=admin)["status"]=="DISCONTINUED"
            assert call(item,token=admin)["image"]==filename
            with urlopen(base+"/api/dish-images/"+filename,timeout=5) as res:
                assert res.read()==PNG
            with urlopen(base+"/src/presentation/admin/dishes/manage_dishes.html",timeout=5) as res:
                html=res.read().decode()
                assert "admin-dishes-api.js" in html and "Reset 26 Seed Dishes" not in html
            print("Dish Admin API HTTP smoke: PASS (auth, list, filters, add, edit, image, cart repricing, safe delete, restart, page)")
        finally:
            proc.terminate();proc.wait(timeout=5)

if __name__=="__main__":
    main()
