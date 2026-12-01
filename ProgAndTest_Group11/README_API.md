# NutriBite C++ REST API — local integration preview

The optional API uses TV1 MenuService/SQLite and AccountService/UserRepository.
Run from ProgAndTest_Group11, not the frontend-only folder.

## Build

Requirements: C++17 compiler, CMake, Boost >= 1.75 (Beast, Asio, JSON), SQLite3, OpenSSL Crypto; Python 3 for smoke tests.

Windows x64 Native Tools Command Prompt (adjust vcpkg path if needed):
```cmd
cmake -S . -B build-api -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Debug -DGROUP11_BUILD_API=ON -DCMAKE_TOOLCHAIN_FILE="%USERPROFILE%/vcpkg/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build build-api
ctest --test-dir build-api --output-on-failure
py tests/account_api_smoke.py build-api/restaurant_api.exe
build-api\restaurant_api.exe
```

Linux: configure with the installed dependencies and GROUP11_BUILD_API=ON, then build, test and run ./build-api/restaurant_api.

Open http://127.0.0.1:8080 in the browser. Menu and dish detail are live; Account opens the live login/profile pages. Opening the HTML files directly still uses the original demo. The server only serves allowlisted pages/assets.

## Storage and sessions

Optional executable arguments: database path and port (defaults restaurant_menu.db and 8080). TV1 menu is initialized if its categories table is absent. API accounts use an independent api_accounts table in the same SQLite file; no changes to the original TV1/TV5 schema. Passwords use salted PBKDF2-HMAC-SHA256 (600000 iterations), not plaintext. Users and profile edits persist across restarts. Sessions are held in memory, expire after an hour, and are invalidated on restart; the browser token is stored in sessionStorage. Back up the DB securely and do not commit real user data. Use one server process per DB.

Optional admin bootstrap: set NUTRIBITE_ADMIN_PASSWORD to a strong 12-128 byte password before starting the server for the first time. The server creates admin@demo.com only if absent; subsequent starts use the stored password, not a replacement from the environment. No built-in demo password. Admin profile is read-only. Email-based password recovery and admin profile mutations are not exposed. Authenticated password change and customer offline recovery codes are described below.

## Endpoints

- GET /api/health
- GET /api/categories
- GET /api/menu?page=1 (supports q, category_id, sort; search and category cannot be combined)
- GET /api/menu/MN06 (increments views)
- POST /api/account/register (name, email, phone, password, confirm; customer only)
- POST /api/account/login (email, password, role: customer or admin)
- GET /api/account/me and PATCH /api/account/me (customer name, phone and optional delivery address)
- POST /api/account/logout

Account me/logout require Authorization: Bearer <token>. JSON request bodies use application/json. Unknown Menu query parameters are rejected.

## Verification and limitations

The previous in-memory account version passed 11/11 CTest entries and the HTTP account smoke test on Windows. This revision extends the smoke test to cover page routing and a restart against the same database. Re-run CTest, the account smoke test and the extended commerce smoke test; manually check browser forms after pulling the revision. This is a loopback-only development preview, not production-ready. Email-based recovery and distributed rate limiting are not integrated. Local login throttling and offline recovery codes are described below. No TLS for local preview; do not expose to a network.

## TV2 commerce integration

Customer-only REST routes: GET /api/cart; POST/PATCH/DELETE /api/cart/items (JSON code, quantity, optional note for POST); GET /api/checkout/locations; POST /api/checkout/quote and /api/checkout (recipient, phone, delivery, payment, province, district, ward, street, note, simulation); GET /api/orders/{order_id} (owner only). Cart and order snapshots are persisted in api_cart and api_orders. Prices are re-read from TV1; checkout writes the order and clears the cart in one SQLite transaction. TV2 Python rules are ported to C++ rather than invoking Python at runtime. Address options are the original TV2 sample, not an up-to-date administrative directory. CASH remains UNPAID; ONLINE is simulation only, including FAILED orders (per TV2). Guests may maintain a cart, but must sign in before checkout; vouchers and inventory decrement are not integrated. Order items are stored as immutable JSON snapshots, not shared TV4 order records. Run `py tests/commerce_api_smoke.py build-api/restaurant_api.exe` on Windows after the build. Browser pages require separate manual testing.

The browser submits its confirmed expected_total with checkout; a changed server total returns 409 without clearing the cart or creating an order. Client-supplied prices are never used for calculations.

## TV3 customer order history

GET /api/orders?status=NEW&q=ORD-&page=1 lists only the authenticated customer's orders (20 per page, newest first, optional ASCII order code search/status filter). GET /api/orders/{id} reads details; POST /api/orders/{id}/cancel cancels only NEW orders, following the existing C++ OrderService rule and spelling CANCELED. Legacy CANCELLED is normalized for display/filter. Canceling preserves original items and payment record; online payment is simulated, so no real refund or inventory adjustment occurs. Customer cannot read/cancel another user's order (404). Browser Orders pages use the existing SQLite api_orders records, with no destructive migration. The commerce smoke test now covers history, cancellation, ownership and restart. Admin order processing remains a separate phase.

## TV4 admin order management

Sign in with the persisted administrator account (admin@demo.com, password chosen with NUTRIBITE_ADMIN_PASSWORD on first bootstrap). The live administrator Orders page lists all API checkout orders, searchable by code/email, filterable by status and paginated. GET /api/admin/orders, GET /api/admin/orders/{id}, PATCH /api/admin/orders/{id}/status (JSON status and expected_status) require admin role. Unlike the original permissive TV4 status setter, this integration deliberately allows only NEW -> CONFIRMED or CANCELED; CONFIRMED -> IN_TRANSIT or CANCELED; IN_TRANSIT -> COMPLETED. Terminal states cannot be reopened. Updates persist and append an admin audit row to api_order_status_log, in one transaction. Customers immediately see the same status on reload; payment status is not modified, ONLINE remains simulated. Admin user and menu management are described below. The extended commerce smoke test covers admin authorization, status transitions, stale updates, customer visibility and restart.

## TV5 admin user management

The live Users page uses UserAdminService for list/search/update, with 10 active accounts per page. GET /api/admin/users?q=...&page=1, POST /api/admin/users (create customer only), GET/PATCH/DELETE /api/admin/users/{numeric_id} require administrator role. PATCH accepts name and phone only; administrator records are read-only/protected. DELETE deliberately performs logical deletion: api_deleted_accounts records the actor and time, revokes existing sessions, blocks login and hides the account from the active list. Its email remains reserved, and original orders, cart rows and identity are retained for consistency. No reactivation or physical erasure endpoint is provided. Password hashes and tokens are never exposed in the user list. The original TV5 in-memory delete function remains unchanged; persistence requires the different delete policy. Commerce smoke now verifies authorization, search, pagination, edit, restart, deletion, and preservation of admin order history.

## TV1 live admin dishes

GET/POST /api/admin/dishes, GET/PATCH/DELETE /api/admin/dishes/{code} require admin. List filters q, status, category_id, page; 20 rows per page. POST and PATCH accept name, category_id, integer price (0 to 999999999999 VND), integer discount 0-100, status AVAILABLE/SOLD_OUT/DISCONTINUED, description, detail. POST requires code; PATCH cannot change it. Optional image_data is a JPG/PNG data URI (max 2 MB decoded); empty string clears image, omission preserves it. Uploaded bytes are stored in api_dish_images and served at /api/dish-images/{filename}; signature checks are basic, not full image decoding. The live UI uses the separate allowlisted manage_dishes_live.html template; demo HTML remains unchanged. The adapter uses prepared SQL against the existing TV1 products/categories schema; the public MenuService reads those same tables. The TV1 source ZIP was not available to the connector as text, so admin service internals could not be directly verified. Deletion discontinues dishes referenced by orders or carts, including historic sold counts, instead of deleting them; unreferenced dishes are deleted. Checkout snapshots are preserved and cart repricing reflects updated catalog. Existing categories are selectable; category CRUD is not exposed. Run `py tests/dish_admin_api_smoke.py build-api/restaurant_api.exe` on Windows. It uses a fresh temporary database, including a test PNG, and never modifies restaurant_menu.db. Local preview only.

## UI polish and customer Home

The root URL redirects to a distinct customer Home page. Home loads live categories and available featured dishes and displays account/cart state without demo localStorage. Customer navigation Home links and brand links point to Home; Menu remains separate. Category cards deep-link to the appropriate menu filter. Admin Orders, Users and Menu tables share padded rows, status chips, compact search and aligned actions. Customer history/cart and order details have improved spacing; responsive navigation and dish dialog have bounded overflow. Existing APIs and SQLite data are unchanged. Existing six static dish photos and uploaded photos are used; remaining dishes retain placeholders until suitable photos are provided.

## Customer footer and store information

Every allowlisted customer HTML page receives one shared footer from `src/presentation/customer/shared/footer.html`; the admin pages retain their compact footer. Policy and support links open anchored sections in `src/presentation/customer/info/store_info.html`. Store phone, email, address and hours supplied by the project owner appear in the footer and contact section; update both files if the contact details change. Phone and email are clickable. The policy information reflects local demo behavior and is not a verified commercial/legal policy. The account smoke test checks footer presence, information sections and exclusion from the admin page. No changes to SQLite or business APIs.

### Return to administrator panel

Every live customer page loads `customer-nav-api.js`. It requests `/api/account/me` with the current bearer token and reveals the Admin Panel link only if the server confirms administrator role. It remains hidden for guests, customers, expired sessions and failed requests. The link returns to Manage Orders without signing in again. Admin endpoints keep their existing server-side authorization. Browser role visibility still requires manual UI testing.

## Integration audit and regression testing

See `docs/BUSINESS_QA_REVIEW.md` for the specification gap matrix and test evidence. Run `python tests/run_all_checks.py build-api` (Windows: `py tests/run_all_checks.py build-api`) after building. The runner executes CTest and the three REST API smoke suites, stops on failure and uses temporary databases for the HTTP tests. It does not alter the active restaurant database. Account addresses use a new optional SQLite table without rewriting existing accounts; creating a customer from Admin shares registration validation and never grants admin rights.

## Guest cart, sold count and cash settlement

Guest cart GET /api/cart and POST/PATCH/DELETE /api/cart/items accept a random 64-hex X-Guest-Cart bearer key in lieu of an account token. Browser sessionStorage holds the key, and SQLite guest items expire after seven days of inactivity per item. POST /api/cart/merge requires a customer bearer token plus the guest key; it merges and clears guest rows in one transaction, preserving unavailable items for explicit removal and reporting capped_items when combined quantity exceeds 99. Checkout still requires a customer. Invalid account tokens never fall back to guest access. Completing an order increments products.sold once in the same transaction; historical completed orders and seed counts are not backfilled because the baseline is unknown. Failed simulated online payments can only be canceled, not fulfilled. POST /api/admin/orders/{id}/payment confirms actual receipt of cash on IN_TRANSIT or COMPLETED unpaid CASH orders; paid_at and an audit row are persisted atomically. It does not collect real payments or auto-settle on completion. New commerce smoke assertions cover isolation, merge/retry, caps, restart, counter increments, payment authorization and repeat rejection.

## Account security and order numbering (new revision)

New order IDs use ORD-YYYYMMDD-NNNN, with the date in UTC+7 and the sequence allocated within the checkout transaction. Old IDs remain readable unchanged; at 9999 orders/day checkout rejects further orders without clearing the cart. Login and password/recovery attempts are limited to five failures per normalized account/operation with a 60-second cooldown, stored in process memory (reset on restart; bounded to 4096 tracked keys). This is local-preview protection, not a distributed rate limiter. POST /api/account/password requires bearer token, current_password, password and confirm; password change invalidates all account sessions and recovery codes. Customers can generate a random single-use offline recovery code via POST /api/account/recovery-code with current_password; only its salted hash is stored. A new code replaces the old one. POST /api/account/recover requires email, recovery_code, password, confirm, and consumes the code on successful password reset. No email/OTP is sent, and an account without a saved code cannot use self-service recovery. Admin recovery is not exposed. The new account and commerce assertions require execution on the current build.

## Docker Desktop (integrated C++/SQLite)
Use Linux containers and the separate `docker-compose.api.yml`, not the legacy PHP/MySQL `docker-compose.yml`. The image builds C++ and executes the full regression runner. The runtime listens inside the container on port 8080, published to localhost:8081 only. Windows native execution still defaults to loopback. This is a local academic preview, not a public deployment.

From ProgAndTest_Group11 in PowerShell, stop any server writing the original database first:
```powershell
New-Item -ItemType Directory -Force docker-data | Out-Null
if ((Test-Path restaurant_menu.db) -and !(Test-Path docker-data/restaurant_menu.db)) { Copy-Item restaurant_menu.db docker-data/restaurant_menu.db }
docker compose -f docker-compose.api.yml up --build -d
docker compose -f docker-compose.api.yml ps
docker compose -f docker-compose.api.yml logs -f web
```
Only copy an offline database after verifying no pending SQLite WAL/journal files; if any exist, use SQLite backup instead of copying the main file alone. The copy retains accounts, orders and uploaded image blobs. Files in src/presentation/assets are copied during image build. A fresh Docker database seeds the menu and has no admin unless NUTRIBITE_ADMIN_PASSWORD is set before first startup. Choose a private local password, never commit it. Existing admin passwords remain unchanged.

Open http://127.0.0.1:8081. Stop with `docker compose -f docker-compose.api.yml down`. Data persists in docker-data/restaurant_menu.db. Never delete docker-data to stop the service; the original Windows restaurant_menu.db is not mounted. Do not use a shared live DB between Windows and Docker. The two copies diverge; no automatic sync.

Check engine availability: `docker version` and `docker compose version`. If a build fails, send the first failing step; do not reset the original database. Docker build and runtime smoke CI are defined separately; actual acceptance on Windows Docker Desktop is still required.
