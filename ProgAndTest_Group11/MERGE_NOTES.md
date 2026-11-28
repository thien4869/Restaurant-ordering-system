# Group 11 - frontend merge

- Original ProgAndTest_Group11 from Restaurant-ordering-system-main.zip: all 97 original files retained, no deletions.
- Added the approved NutriBite web frontend to src/presentation, index.html, README_WEB.md, launch instructions, and tests/frontend_smoke.cjs. Original README.md retained.
- CMakeLists.txt: accept either SQLite3::SQLite3 or SQLite::SQLite3 imported target. No existing C++ source or database script was changed.
- Linux CMake configure/build and CTest: 10/10 passing. Node frontend_smoke.cjs: PASS (mocked DOM).
- Browser rendering and Windows not verified. Web still uses localStorage; API/backend not connected. No real payment or production authentication.
- Back up any changes made after the original ZIP. Merge on a branch rather than replacing unreviewed files or pushing directly to main.
- Start the local demo: py -m http.server 8000 --bind 127.0.0.1 in ProgAndTest_Group11, then open http://localhost:8000/index.html.
