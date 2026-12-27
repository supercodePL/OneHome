#!/usr/bin/env python3
"""Generate matching per-installation configuration headers (Python 3)."""
import argparse
import secrets
from pathlib import Path

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--uart-baud", type=int, choices=(2400, 4800, 9600), default=9600)
    parser.add_argument("--xiao-rx", type=int, default=44, help="GPIO number, not D number")
    parser.add_argument("--xiao-tx", type=int, default=43, help="GPIO number, not D number")
    args = parser.parse_args()
    if args.xiao_rx == args.xiao_tx or not all(0 <= pin <= 48 for pin in (args.xiao_rx, args.xiao_tx)):
        parser.error("Choose distinct, valid GPIO numbers; verify the XIAO pinout.")
    root = Path(__file__).resolve().parents[1] / "firmware"
    files = {name: root / name / "OneHomeLocalConfig.h"
             for name in ("Panel", "OneHome_XIAO", "OneHome_UNO")}
    if any(path.exists() for path in files.values()):
        parser.exit(1, "Local configuration exists. Back it up privately before regenerating. Nothing changed.\n")
    ap = secrets.token_urlsafe(18)
    admin = secrets.token_urlsafe(18)
    node = secrets.token_urlsafe(30)
    common = f'#define ONEHOME_AP_PASSWORD "{ap}"\n#define ONEHOME_NODE_KEY "{node}"\n'
    bodies = {
        "Panel": common + f'#define ONEHOME_ADMIN_PASSWORD "{admin}"\n',
        "OneHome_XIAO": common + f'#define ONEHOME_UART_BAUD {args.uart_baud}\n#define ONEHOME_XIAO_RX {args.xiao_rx}\n#define ONEHOME_XIAO_TX {args.xiao_tx}\n',
        "OneHome_UNO": f'#define ONEHOME_UART_BAUD {args.uart_baud}\n',
    }
    for name, path in files.items():
        with path.open("x", encoding="utf-8") as file:
            file.write("#pragma once\n// PRIVATE: do not commit, share or publish.\n" + bodies[name])
    print("Created private local configuration files.")
    print("Panel setup Wi-Fi: OneHome-Setup")
    print("Wi-Fi password:", ap)
    print("Initial login: admin")
    print("Initial admin password:", admin)
    print("Keep these values private. Existing NVS credentials are not overwritten.")

if __name__ == "__main__":
    main()
