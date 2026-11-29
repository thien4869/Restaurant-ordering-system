# Business and QA review — NutriBite

Scope: live REST integration, branch feature/rest-api. Review date: 2026-11-29. Sources: docs/Restaurant_System_Specification_v1_2_edited.docx (v1.2, local archive copy), docs/CONVENTIONS.md, original TV2 README and services, TV4/TV5 services, current API implementation and smoke tests. UI styling and food images are out of scope in this review. A source review or a written test is not a PASS.

## Requirement traceability

| ID | Specification section | Current implementation / gap | Evidence status |
|---|---|---|---|
| QA-MENU-01 | IV.2–3 Browse/Search | Category, 20/page, sorts, diacritic-insensitive search, detail increments views, sold out visible and discontinued hidden. **Gap:** checkout does not maintain sold count for live orders; order-based sorting therefore uses seed/legacy counts. | TV1 original unit suite PASS; live self-test + HTTP suite pending |
| QA-DISH-01 | IV.4 Manage Dish | Admin CRUD, status/category filter, JPG/PNG 2 MB, referenced dishes discontinued instead of physical deletion. Status summary not currently shown in the live table. | HTTP suite written, pending |
| QA-ACC-01 | IV.5–7 Login/Register/Update Profile | Customer registration, role checks, persistent salted hashes, name/phone; delivery address now editable in profile. Address is free text, not automatic checkout location selection. | Account smoke expanded, pending |
| QA-ACC-02 | IV.8 Reset Password | Not exposed; requires verified email/code, expiry and secure delivery. Do not enable insecure prototype reset. | Open, external service/configuration required |
| QA-USR-01 | IV.9 Manage User | List/search/page/edit/disable, admin creation of customer now added. Admin accounts protected. Soft deletion retains order records, diverging from literal removal of all associated information; needs team approval. | HTTP suites written, pending |
| QA-CART-01 | IV.10 Manage Cart | Customer cart, quantities 1–99, line totals, unavailable items blocked. Guest cart missing (TV2 original supports guest session); sign-in currently required when adding. | TV2 original unit suite PASS, live suite pending |
| QA-CHK-01 | IV.11 Checkout | Server repricing, location validation, atomic order/cart update, cash/simulated success and failure, confirmation. Actual online payment not integrated; spec IV.11 names payment service only if integrated, section I describes real online connection. Cash remains UNPAID; confirm desired settlement workflow. No card details collected. Sample delivery locations need updating if required. | TV2 original unit suite PASS, live suite pending |
| QA-ORD-01 | IV.12–13 View/Cancel | Owner-only details, quantity/unit price/subtotal, only NEW customer cancellation. | TV4 original suite PASS; live suite pending |
| QA-ADM-01 | IV.14 Manage Order | Admin search/detail/status, transition guard and status audit, terminal states protected. Admin may cancel CONFIRMED by integration decision. | TV4 original suite PASS; live suite pending |
| QA-CON-01 | III Supplementary/Design constraints | REST loopback and SQLite differ from original PHP/MySQL/CentOS. Single-thread preview not a production scalability test. Confirm current platform with instructor; no production security sign-off. | Open |

Other differences: random order IDs rather than ORD-YYYYMMDD-NNNN, UNPAID instead of PENDING, TV5 user page size 10 vs shared 20-row convention. Preserve existing records, document these choices and obtain team agreement before changing contracts. Password recovery, guest cart, sold-count synchronization and payment settlement are outstanding; no destructive migration or real payment integration has been attempted.

## Actual execution evidence

Local Linux container, original uploaded Restaurant-ordering-system-main.zip (2026-11-23 archive), Debug. Patched only the local copy of the old CMake SQLite imported target name (SQLite3::SQLite3 to SQLite::SQLite3; compatibility is already addressed on feature/rest-api). Build completed. CTest 10/10 entries passed: account_checks, orders_checks, tv4_orders_checks, six TV5 tests, tv2_cart_checkout_checks. Separately built unchanged extracted TV1 with TV1_BUILD_TESTS=ON and TV1_BUILD_CONSOLE_DEMO=OFF: 1/1 CTest entry passed (tv1_menu_unit_tests). These are original modules, NOT proof of the latest live server. Direct GitHub clone from the test container was blocked by DNS; live HTTP tests are pending until a current-commit build is available. The Windows screenshots confirm visible UI only; they do not establish automatic test results.

## Release gate

1. Run a Debug build of the exact PR head and all checks via tests/run_all_checks.py build-api. Record output, revision, OS and failure details.
2. Check successful and rejected order transitions, cross-account access, stale total, unavailable items, image upload, restart, new profile address and admin-created customer. The smoke tests use temporary SQLite databases.
3. Resolve or agree scope for open gaps and confirm platform/architecture with the instructor. No PASS without execution evidence. Do not merge draft PR #20 solely on the basis of this audit.
