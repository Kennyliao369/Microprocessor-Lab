#!/usr/bin/env python3
"""Lab7 項目三：持續讀取 /dev/spi_demo 顯示 MCP3008 ADC 值"""
import argparse
import time


def read_sample(adc):
    """一個換行代表一筆記錄，逐字元讀取以支援核心的短讀"""
    line = bytearray()
    while True:
        ch = adc.read(1)
        if not ch:
            raise EOFError("ADC EOF")
        if ch == b"\n":
            break
        line.extend(ch)
        if len(line) > 4:
            raise ValueError("long record")
    value = int(line.decode("ascii"))
    if not 0 <= value <= 1023:
        raise ValueError("ADC range")
    return value


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--device", default="/dev/spi_demo")
    ap.add_argument("--interval", type=float, default=0.2)
    args = ap.parse_args()

    print("MCP3008 ADC stream (0..1023). Ctrl+C to stop.")
    try:
        with open(args.device, "rb", buffering=0) as adc:
            while True:
                print("\rADC={:4d}".format(read_sample(adc)), end="", flush=True)
                time.sleep(args.interval)
    except KeyboardInterrupt:
        print()


if __name__ == "__main__":
    main()
