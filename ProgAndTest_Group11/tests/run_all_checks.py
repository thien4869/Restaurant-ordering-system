"""Run all local integration checks. Usage: python tests/run_all_checks.py build-api."""
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]

def main():
    build = Path(sys.argv[1] if len(sys.argv) > 1 else "build-api")
    if not build.is_absolute():
        build = ROOT / build
    exe = build / ("restaurant_api.exe" if os.name == "nt" else "restaurant_api")
    if not exe.is_file():
        raise SystemExit(f"Missing executable: {exe}. Build the API first.")
    checks = [
        ["ctest", "--test-dir", str(build), "--output-on-failure", "--no-tests=error"],
        *[[sys.executable, str(ROOT / "tests" / name), str(exe)]
          for name in ("account_api_smoke.py", "commerce_api_smoke.py", "dish_admin_api_smoke.py")],
    ]
    env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1")
    for command in checks:
        print("\n>>>", subprocess.list2cmdline(command), flush=True)
        subprocess.run(command, cwd=ROOT, env=env, check=True)
    print("\nALL CHECK SUITES PASSED", flush=True)

if __name__ == "__main__":
    main()
