#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""通道切换客户端（优化版）：tkinter 默认控件 + socket + select。
与旧版的区别：
  1. drain() 用 select 等待，有数据立刻读，不再每轮卡 0.2s；
  2. 收到 SWITCHED 立即返回，不再固定多等 50ms/1s；
  3. send() 的等待时间从 1.0s 改为 0.15s，UP/DOWN 不再白等满 1 秒；
  4. 连接后的初始同步从 0.5s 改为 0.15s。
协议（端口 5201，纯文本每行一条）：
  发：HDMI / UP / OK / DOWN
  收：STATE <光标> <当前> / CURSOR <通道> / SWITCHED <通道> / ERROR <原因>
"""
import select
import socket
import time
import tkinter as tk
from tkinter import messagebox

HOST = "127.0.0.1"
PORT = 5201
DRAIN_TIMEOUT = 0.15          # 单次等待上限（秒）

sock = None
buf = ""
cursor = "--"
current = "--"
state_label = None


def update_label():
    state_label.config(text=f"光标：{cursor}    当前通道：{current}")


def drain(timeout=DRAIN_TIMEOUT):
    """读取 socket 中到达的文本行并更新界面；返回本次收到的 SWITCHED 通道名"""
    global buf, cursor, current
    switched = None
    end = time.time() + timeout
    while sock is not None:
        remain = end - time.time()
        if remain <= 0:
            break
        try:
            r, _, _ = select.select([sock], [], [], remain)
        except (OSError, ValueError):
            break
        if not r:                     # 截止前没有新数据，直接结束
            break
        try:
            data = sock.recv(4096)
        except OSError:
            break
        if not data:                  # 服务端关闭连接
            break
        buf += data.decode("utf-8", "ignore")
        while "\n" in buf:
            line, buf = buf.split("\n", 1)
            p = line.split()
            if len(p) >= 3 and p[0] == "STATE":
                cursor, current = p[1], p[2]
            elif len(p) >= 2 and p[0] == "CURSOR":
                cursor = p[1]
            elif len(p) >= 2 and p[0] == "SWITCHED":
                current = p[1]
                switched = p[1]
            elif len(p) >= 2 and p[0] == "ERROR":
                print("server error:", " ".join(p[1:]))
        update_label()
        if switched:                  # 收到 SWITCHED 立即返回
            break
    return switched


def send(cmd):
    if sock is None:
        return
    try:
        sock.sendall((cmd + "\n").encode("utf-8"))
    except OSError:
        return
    switched = drain()
    if switched:
        messagebox.showinfo("提示", f"成功切换到{switched}通道")


def main():
    global sock, state_label
    root = tk.Tk()
    root.title("客户端")
    root.geometry("240x320")

    state_label = tk.Label(root, text="未连接")
    state_label.pack(pady=(14, 6))

    # 遥控器 4 个按键
    for text, cmd in [("HDMI", "HDMI"), ("↑", "UP"), ("OK", "OK"), ("↓", "DOWN")]:
        tk.Button(root, text=text, height=2,
                  command=lambda c=cmd: send(c)).pack(fill="x", padx=24, pady=5)

    try:
        sock = socket.create_connection((HOST, PORT), timeout=2)
        sock.setblocking(False)       # 配合 select 使用，不需要再设 0.2s 超时
        state_label.config(text="已连接")
        drain()                       # 读取连接时服务端发来的 STATE
    except OSError as e:
        sock = None
        state_label.config(text=f"连接失败：{e}")

    root.mainloop()
    if sock:
        sock.close()


if __name__ == "__main__":
    main()
