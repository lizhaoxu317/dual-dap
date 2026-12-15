#!/usr/bin/env python3
"""
CMSIS-DAP 身份自检工具
Copyright (C) 2026 lizhaoxu (@lizhaoxu317)
SPDX-License-Identifier: MIT

用法:
    python tools/dap_info_check.py              # 列出所有探针并全部测试
    python tools/dap_info_check.py 499222643756 # 只测指定序列号

原理:
    CMSIS-DAP 的命令码在 DAP.h / pyocd 的 cmsis_dap_core.py 里是固定的:
        0x00 = DAP_Info        <- 主机用它读 厂商/产品/固件版本/能力
        0x04 = TransferConfigure
    响应首字节 = 命令码回显 (DAP.c: *response++ = *request)。

    所以 Info 请求必须发 [0x00, <InfoID>] 两个字节:
        0x00 0x01 -> Vendor        "XU"
        0x00 0x02 -> Product       "CMSIS-DAP"
        0x00 0x04 -> FW version    "2.1.2"
        0x00 0xF0 -> Capabilities  0x11 0x00
    只发 0x00 不带 InfoID, 按协议返回 00 00 (长度 0), 这是正确行为。

依赖: pip install hidapi
"""
import sys
import hid

VID, PID = 0xC251, 0xF001
PACKET = 64

INFO_ITEMS = [
    (0x01, "Vendor"),
    (0x02, "Product"),
    (0x03, "Serial"),
    (0x04, "Protocol version"),
    (0x09, "Product FW version"),
    (0xF0, "Capabilities"),
    (0xFE, "Max packet count"),
    (0xFF, "Max packet size"),
]


def open_dev(serial=None):
    for d in hid.enumerate(VID, PID):
        if serial and d.get("serial_number") != serial:
            continue
        dev = hid.device()
        dev.open_path(d["path"])
        return dev, d
    return None, None


def xfer(dev, payload):
    """发送一条命令，返回响应字节。

    本设备的 HID 报告不带编号（Report Descriptor 里没有 Report ID 项），
    所以 hidapi 的 read() 返回的数据首字节直接就是命令回显，没有额外前缀。
    write() 则仍需在首位补一个 0x00 作为 report ID，由 hidapi 消耗掉。
    """
    buf = [0x00] + list(payload) + [0x00] * (PACKET - len(payload))
    dev.write(buf)
    resp = dev.read(PACKET, 1000)
    return bytes(resp) if resp else b""


def test_one(serial=None):
    dev, info = open_dev(serial)
    if dev is None:
        print("  未找到设备 VID=0x%04X PID=0x%04X" % (VID, PID))
        return False

    sn = info.get("serial_number")
    mfr = info.get("manufacturer_string")
    prod = info.get("product_string")
    print("  序列号   : %s" % sn)
    print("  厂商(USB): %s" % mfr)
    print("  产品(USB): %s" % prod)
    print()

    ok = True

    # --- 正确的 Info 请求：命令码 0x00 + InfoID ---
    print("  DAP_Info  (发 [00 <id>])")
    for iid, name in INFO_ITEMS:
        r = xfer(dev, [0x00, iid])
        if len(r) < 2 or r[0] != 0x00:
            print("    %-18s 错误响应: %s" % (name, r[:8].hex(" ")))
            ok = False
            continue
        ln, data = r[1], r[2:2 + r[1]]
        if iid in (0xFE, 0xFF, 0xF0):
            val = " ".join("%02X" % b for b in data)
        elif ln == 0:
            val = '(空)'
        else:
            val = repr(data.rstrip(b"\x00").decode("utf-8", "replace"))
        print("    %-18s len=%-2d %s" % (name, ln, val))
    print()

    # --- 常见误用：把 0x04 当成 Info 命令 ---
    print("  对照：TransferConfigure (0x04) 对同一批 id 的响应")
    for iid in (0x01, 0xF0):
        r = xfer(dev, [0x04, iid])
        print("    发 [04 %02X] -> %s   (命令码 0x04 = TransferConfigure)" % (iid, r[:6].hex(" ")))
    print()

    # --- Connect / Disconnect 基本连通性 ---
    r = xfer(dev, [0x02, 0x01])
    print("  Connect(SWD)  -> %s %s" % (r[:2].hex(" "), "OK" if r[:2] == b"\x02\x01" else "FAIL"))
    xfer(dev, [0x03, 0x00])

    dev.close()
    return ok


def main():
    serial = sys.argv[1] if len(sys.argv) > 1 else None
    print("=" * 62)
    print("CMSIS-DAP 身份自检")
    print("=" * 62)
    if serial:
        return 0 if test_one(serial) else 1

    found = hid.enumerate(VID, PID)
    if not found:
        print("未找到任何 VID=0x%04X PID=0x%04X 设备" % (VID, PID))
        return 1
    all_ok = True
    for d in found:
        print()
        print("--- 探针 %s ---" % d.get("serial_number"))
        all_ok &= test_one(d.get("serial_number"))
    return 0 if all_ok else 1


if __name__ == "__main__":
    sys.exit(main())
