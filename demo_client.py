import socket
import time
import tkinter as tk

HOST = "127.0.0.1"
PORT = 5201
POPUP_TIMEOUT_MS = 2000   # 切换成功提示框显示 2 秒后自动关闭

root = None
sock = None
buf = ""
cursor = "--"
current = "--"
state_label = None


def update_label():
    state_label.config(text=f"预选通道：{cursor}    当前通道：{current}")


def drain(timeout):
    global buf, cursor, current
    switched = None
    end = time.time() + timeout
    while time.time() < end:
        try:
            data = sock.recv(1024)
        except socket.timeout:
            continue
        except OSError:
            break
        if not data:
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
            update_label()
        if switched:
            end = min(end, time.time() + 0.05)
    return switched


def show_popup(text):
    """切换成功提示框：显示 2 秒后自动关闭"""
    win = tk.Toplevel(root)
    win.title("提示")
    win.resizable(False, False)
    win.transient(root)
    tk.Label(win, text=text, padx=30, pady=25).pack()

    # 相对主窗口居中
    win.update_idletasks()
    x = root.winfo_rootx() + (root.winfo_width() - win.winfo_width()) // 2
    y = root.winfo_rooty() + (root.winfo_height() - win.winfo_height()) // 2
    win.geometry(f"+{max(x, 0)}+{max(y, 0)}")

    win.after(POPUP_TIMEOUT_MS, win.destroy)
    win.wait_visibility()
    win.grab_set()
    root.wait_window(win)


def send(cmd):
    if sock is None:
        return
    try:
        sock.sendall((cmd + "\n").encode("utf-8"))
    except OSError:
        return
    switched = drain(1.0)
    if switched:
        show_popup(f"成功切换到{switched}通道")


def main():
    global root, sock, state_label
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
        sock.settimeout(0.2)
        state_label.config(text="已连接")
        drain(0.5)
    except OSError as e:
        sock = None
        state_label.config(text=f"连接失败：{e}")

    root.mainloop()
    if sock:
        sock.close()


if __name__ == "__main__":
    main()
