# Business and QA review — NutriBite

Scope: live REST integration, branch feature/rest-api. Review date: 2026-11-29. Sources: docs/Restaurant_System_Specification_v1_2_edited.docx (v1.2, local archive copy), docs/CONVENTIONS.md, original TV2 README and services, TV4/TV5 services, current API implementation and smoke tests. UI styling and food images are out of scope in this review. A source review or a written test is not a PASS.

## Requirement traceability

| ID | Specification section | Current implementation / gap | Evidence status |
|---|---|---|---|
| QA-MENU-01 | IV.2–3 Browse/Search | Category, 20/page, sorts, diacritic-insensitive search, detail increments views, sold out visible and discontinued hidden. Sold count now increments on transition to COMPLETED (Windows regression PASS); historical baseline is unchanged. | TV1 original unit suite PASS; Windows live menu self-test and dish HTTP suite PASS |
| QA-DISH-01 | IV.4 Manage Dish | Admin CRUD, status/category filter, JPG/PNG 2 MB, referenced dishes discontinued instead of physical deletion. Status summary not currently shown in the live table. | Windows dish HTTP suite PASS |
| QA-ACC-01 | IV.5–7 Login/Register/Update Profile | Customer registration, role checks, persistent salted hashes, name/phone; delivery address now editable in profile. Address is free text, not automatic checkout location selection. | Windows account HTTP suite PASS |
| QA-ACC-02 | IV.8 Reset Password | Customer offline single-use recovery code and authenticated password change implemented; email/OTP delivery not configured. | Windows account HTTP suite PASS (offline recovery); email recovery remains open |
| QA-USR-01 | IV.9 Manage User | List/search/page/edit/disable, admin creation of customer now added. Admin accounts protected. Soft deletion retains order records, diverging from literal removal of all associated information; needs team approval. | Windows commerce HTTP suite PASS |
| QA-CART-01 | IV.10 Manage Cart | Customer cart, quantities 1–99, line totals, unavailable items blocked. Guest cart and transactional sign-in merge now implemented (Windows regression PASS); checkout still requires sign-in. | TV2 original unit suite PASS; Windows commerce HTTP suite PASS (implemented scope) |
| QA-CHK-01 | IV.11 Checkout | Server repricing, location validation, atomic order/cart update, cash/simulated success and failure, confirmation. Actual online payment not integrated; spec IV.11 names payment service only if integrated, section I describes real online connection. Cash settlement by administrator now implemented for IN_TRANSIT/COMPLETED orders (Windows regression PASS). No card details collected. Sample delivery locations need updating if required. | TV2 original unit suite PASS; Windows commerce HTTP suite PASS (implemented scope) |
| QA-ORD-01 | IV.12–13 View/Cancel | Owner-only details, quantity/unit price/subtotal, only NEW customer cancellation. | TV4 original suite PASS; Windows commerce HTTP suite PASS (implemented scope) |
| QA-ADM-01 | IV.14 Manage Order | Admin search/detail/status, transition guard and status audit, terminal states protected. Admin may cancel CONFIRMED by integration decision. | TV4 original suite PASS; Windows commerce HTTP suite PASS (implemented scope) |
| QA-CON-01 | III Supplementary/Design constraints | REST loopback and SQLite differ from original PHP/MySQL/CentOS. Single-thread preview not a production scalability test. Confirm current platform with instructor; no production security sign-off. | Open |

Other differences: legacy random order IDs remain valid; new IDs use ORD-YYYYMMDD-NNNN (Windows regression PASS), UNPAID instead of PENDING, TV5 user page size 10 vs shared 20-row convention. Preserve existing records, document these choices and obtain team agreement before changing contracts. Email-based password recovery is outstanding; offline recovery has passed Windows regression testing; guest cart, sold-count synchronization and payment settlement have passed Windows regression testing. No destructive migration or real payment integration has been attempted.

## Actual execution evidence

Local Linux container, original uploaded Restaurant-ordering-system-main.zip (2026-11-23 archive), Debug. Patched only the local copy of the old CMake SQLite imported target name (SQLite3::SQLite3 to SQLite::SQLite3; compatibility is already addressed on feature/rest-api). Build completed. CTest 10/10 entries passed: account_checks, orders_checks, tv4_orders_checks, six TV5 tests, tv2_cart_checkout_checks. Separately built unchanged extracted TV1 with TV1_BUILD_TESTS=ON and TV1_BUILD_CONSOLE_DEMO=OFF: 1/1 CTest entry passed (tv1_menu_unit_tests). These are original modules, NOT proof of the latest live server. Direct GitHub clone from the test container was blocked by DNS; this container did not run the current live HTTP tests; see the Windows evidence below. The Windows screenshots confirm visible UI only; they do not establish automatic test results.

### Windows integration evidence — user-provided terminal output, 2026-11-29

Command: `py tests/run_all_checks.py build-api` (Python 3.13, Windows). Repository head at evidence recording: `7d11a73fecf5ff9618f4826b0d5a1e917e2b0fce`. The submitted log does not include a Git SHA or build transcript, so the precise tested revision and configuration are not independently established.

| Suite | Observed result |
|---|---|
| CTest (account_checks, orders_checks, tv4_orders_checks, six TV5 tests, tv2_cart_checkout_checks, menu_api_self_test) | 11/11 PASS, 0.33 seconds |
| Account API HTTP smoke | PASS (registration, validation, role, login, profile, logout, admin, static pages, SQLite restart, Home navigation, shared footer) |
| Commerce API HTTP smoke | PASS (auth, isolation, cart, price, shipping, checkout, simulated payment, restart, pages, order history, cancellation, admin orders, admin users) |
| Dish Admin API HTTP smoke | PASS (auth, list, filters, add, edit, image, cart repricing, safe delete, restart, page) |

Final output: `ALL CHECK SUITES PASSED`. Four of four suites passed; this is not a count of individual HTTP assertions or proof that unimplemented requirements have passed. No test failure is reported. The evidence is transcribed from the user's terminal, not independently rerun by the reviewer. Outstanding requirement gaps in the traceability table remain open.

## Release gate

1. Run a Debug build of the exact PR head and all checks via tests/run_all_checks.py build-api. Record output, revision, OS and failure details.
2. Check successful and rejected order transitions, cross-account access, stale total, unavailable items, image upload, restart, new profile address and admin-created customer. The smoke tests use temporary SQLite databases.
3. Resolve or agree scope for open gaps and confirm platform/architecture with the instructor. No PASS without execution evidence. Do not merge draft PR #20 solely on the basis of this audit.

### Guest cart, sold count and cash payment revision (Windows regression PASS)

Guest cart with transactional merge, completion-only sold counter, and administrator cash confirmation have been implemented after the passing Windows baseline. Failed simulated online payments cannot advance toward fulfillment. Existing completed orders were deliberately not backfilled to avoid changing unknown seed counts. Guest sessions are tab-scoped; per-item seven-day expiry and 99-unit cap apply. The expanded tests passed in the Windows run below; the earlier baseline did not cover these changes.

### Windows expanded regression evidence — user-provided terminal output, 2026-11-29

The user previously confirmed source revision `3f542e2`. After rebuilding, the expanded commerce assertions passed, but Windows temporary SQLite cleanup failed with WinError 32. Commit `9f3308c9b8d098b3b2112d6323e2faa5165e249c` explicitly closes the audit-query connection and prints PASS only after cleanup. The subsequent submitted terminal output reports:

| Suite | Observed result |
|---|---|
| CTest | 11/11 PASS, 0.22 seconds |
| Account API HTTP smoke | PASS (registration, validation, role, login, profile, logout, admin, static pages, SQLite restart, Home navigation, shared footer) |
| Commerce API HTTP smoke | PASS (auth, isolation, cart, price, shipping, checkout, simulated payment, restart, pages, order history, cancellation, admin orders, admin users, guest merge, sold count, cash payment) |
| Dish Admin API HTTP smoke | PASS (auth, list, filters, add, edit, image, cart repricing, safe delete, restart, page) |

Final output: `ALL CHECK SUITES PASSED`. All four suites completed without reported error, including cleanup. This evidence covers the implemented regression scope, not outstanding requirements or browser end-to-end behavior. The final log does not independently identify the Git SHA or binary build configuration; it is user-provided evidence, not a reviewer-executed run. No source or production database changes are made by recording this result.

### Account security and order numbering revision (Windows regression PASS)

New order IDs follow the specified format with UTC+7 date, atomic sequential allocation and backward-compatible old IDs. Five-failure cooldown is local/in-memory. Added authenticated password change and customer single-use offline recovery code, not email reset. Existing accounts need to generate their code while still signed in; lost credentials without a code require an authorized support procedure. Real email delivery and production protection remain out of scope pending configuration. The new tests passed on the reported Windows build below; previous Windows evidence did not cover this revision.

### Windows security and order numbering regression evidence — user-provided terminal output, 2026-11-29

Commands: `cmake --build build-api` followed by `py tests/run_all_checks.py build-api`. Branch head when evidence was recorded: `5aa77716116fdc2dd32812f1bcb8ca9b2b57fad2`. Build log confirms MenuApi.cpp recompiled, restaurant_api.exe linked, and [100%] Built target restaurant_api. Boost emitted a non-fatal _WIN32_WINNT target warning (default 0x0601). The log does not include an independently verified Git SHA.

| Suite | Observed result |
|---|---|
| C++ build | SUCCESS |
| CTest | 11/11 PASS, 0.32 seconds |
| Account API HTTP smoke | PASS (registration, validation, role, login, profile, logout, admin, static pages, SQLite restart, Home navigation, shared footer, login throttling, password change, single-use recovery) |
| Commerce API HTTP smoke | PASS (auth, isolation, cart, price, shipping, checkout, simulated payment, restart, pages, order history, cancellation, admin orders, admin users, guest merge, sold count, cash payment, sequential order IDs) |
| Dish Admin API HTTP smoke | PASS (auth, list, filters, add, edit, image, cart repricing, safe delete, restart, page) |

Final output: `ALL CHECK SUITES PASSED`. All four suites passed, with no test failure. This records user-supplied evidence rather than a reviewer-executed run; it is not a production security audit or full browser E2E result. Email delivery, real payment, specification deviations, and final acceptance remain open. PR #20 remains unmerged.
