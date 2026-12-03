#!/usr/bin/env python3
"""Lab7 項目四：依光敏 ADC 值（雙門檻遲滯）自動呼叫 Lab7 控制 LED"""
import argparse
import os
import re
import subprocess
import time

from adc_watch import read_sample

HERE = os.path.dirname(os.path.abspath(__file__))


def is_dark(value, previous, low, high, dark_high=False):
    """True = 暗（LED 開）；中間區間保留先前模式"""
    if value <= low:
        return not dark_high
    if value >= high:
        return dark_high
    return previous


def run_lab7(program, led, state=None):
    """state=None 只查詢；回傳 Lab7 讀回的 0/1"""
    command = [program, led]
    if state is not None:
        command.append("on" if state else "off")
    result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            universal_newlines=True, check=True)
    reply = result.stdout.strip()
    m = re.fullmatch(r"{} Status: ([01])".format(led), reply)
    if not m:
        raise RuntimeError("unexpected Lab7 reply: " + reply)
    return int(m.group(1))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--lab8", default=os.path.join(HERE, "led_driver", "Lab7"),
                    help="path of the Lab7 LED program")
    ap.add_argument("--device", default="/dev/spi_demo")
    ap.add_argument("--led", default="LED1", choices=["LED1", "LED2", "LED3", "LED4"])
    ap.add_argument("--low", type=int, default=400)
    ap.add_argument("--high", type=int, default=600)
    ap.add_argument("--dark-high", action="store_true",
                    help="ADC is higher when dark")
    ap.add_argument("--interval", type=float, default=0.2)
    args = ap.parse_args()
    if not args.low < args.high:
        ap.error("--low must be smaller than --high")

    print("AUTO {}: low={} high={} {}; Ctrl+C stops and turns LED off".format(
        args.led, args.low, args.high, "dark-high" if args.dark_high else "dark-low"))

    mode = False          # 初始策略：先當作亮（LED OFF）
    first = True
    try:
        with open(args.device, "rb", buffering=0) as adc:
            while True:
                value = read_sample(adc)
                new_dark = is_dark(value, mode, args.low, args.high, args.dark_high)
                if first or new_dark != mode:
                    readback = run_lab7(args.lab8, args.led, new_dark)   # 切換
                else:
                    readback = run_lab7(args.lab8, args.led)             # 只讀回
                if readback != int(new_dark):
                    raise RuntimeError("LED readback mismatch")
                mode, first = new_dark, False

                band = "HOLD" if args.low < value < args.high else ("DARK" if mode else "BRIGHT")
                print("\rADC={:4d} mode={:<6} band={:<6} {}={:<3} readback={}".format(
                    value, "DARK" if mode else "BRIGHT", band, args.led,
                    "ON" if mode else "OFF", readback), end="", flush=True)
                time.sleep(args.interval)
    except KeyboardInterrupt:
        pass
    finally:
        print()
        run_lab7(args.lab8, args.led, False)


if __name__ == "__main__":
    main()
