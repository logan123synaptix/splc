"""Công thức stride/offset (bản tham chiếu Python)."""
import math

R = lambda c: math.ceil(c / 2)          # số thanh ghi chứa c ký tự

# ---------------- CÔNG THỨC: mỗi khối trả về (stride, {trường: (offset, độ dài)}) ----------------
def mb(P):      # header 16, mỗi pin 12 (giống nhau cho MB_READ và MB_WRITE)
    f = {"header": (0, 16)}
    f.update({f"pin{i}": (16 + 12*i, 12) for i in range(P)})
    return 16 + 12*P, f

def sub(P, T, K):
    pin = 4 + R(K)
    used = 8 + R(T) + P*pin
    f = {"header": (0, 8), "topic": (8, R(T))}
    f.update({f"pin{i}": (8 + R(T) + i*pin, pin) for i in range(P)})
    return (used + 63) // 64 * 64, f

def pubhttp(N, T, U, TMPL):
    D = (N + 7) // 8
    H = max(9 + N + D + R(T), 11 + N + D + R(U + 1))
    common = {"head": (0, 7), "tags": (7, N), "done": (7+N, 1), "error": (8+N, 1),
              "decimals": (9+N, D), "template": (H, TMPL//2)}
    return H + TMPL//2, dict(common, topic=(H - R(T), R(T))), dict(common, url=(11+N+D, R(U+1)))

def tcp(N, host, hb, reg, tmpl):
    f, o = {"head": (0, 11)}, 11
    for name, n in (("tags", N), ("reserved0", 1), ("host", R(host+1)), ("heartbeat", R(hb+1)),
                    ("registration", R(reg+1)), ("reserved1", 4), ("template", R(tmpl+1))):
        f[name] = (o, n); o += n
    return o, f