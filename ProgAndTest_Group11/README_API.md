# NutriBite C++ REST API — Phase 1

This optional local API reuses the original TV1 MenuService, MenuRepository and SQLite adapter. The existing console app and web prototype remain unchanged.

## Requirements

- C++17 compiler, CMake 3.18+, SQLite development files.
- Boost headers 1.75 or newer (Boost.Beast, Asio, JSON); tested with Boost 1.83 on Linux.
- On Windows, install compatible Boost and SQLite development packages and configure CMake to find them.

From ProgAndTest_Group11:

```sh
cmake -S . -B build-api -DGROUP11_BUILD_API=ON
cmake --build build-api --config Debug
ctest --test-dir build-api -C Debug --output-on-failure
```

Run on Linux: `./build-api/restaurant_api`.
On Windows with a multi-config generator: `.\build-api\Debug\restaurant_api.exe`.

Optional arguments: database path, then port (default restaurant_menu.db and 8080). The database is initialized from TV1 scripts when the categories table does not exist. Use a fresh database or a compatible TV1 database. The API listens only on 127.0.0.1.

## Endpoints

- GET /api/health
- GET /api/categories
- GET /api/menu?page=1&sort=price_asc
- GET /api/menu?category_id=1
- GET /api/menu?q=pho%20bo
- GET /api/menu/MN06

Menu results include items, categories, page, total_pages, total_items and message. Search and category filtering cannot be combined in this version. Detail requests increment views using TV1 logic. Invalid inputs return 400; missing or discontinued dishes return 404; non-GET requests return 405.

## Verification

Linux build with Boost 1.83: 11/11 CTest entries passed, Node frontend smoke test passed, and local HTTP smoke requests passed (health, categories, pagination, search, discounted price, view count, error responses). The API self-test uses an in-memory SQLite database.

## Limitations

This is a development-only, single-connection-at-a-time local server, not production-ready. It does not serve HTML or provide CORS, authentication, account, cart, checkout, order or admin mutation APIs yet. Existing browser pages still use localStorage. Windows build and browser integration remain unverified. Boost was chosen instead of cpp-httplib/nlohmann-json because those dependencies were unavailable in the test environment.
