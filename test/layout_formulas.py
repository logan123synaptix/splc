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

def cluster(H, C, WT, WP):
    """Cụm Broker/Will/TLS/Commit. Trả (stride, các vùng, (tổng broker, trường broker), (tổng Will, trường Will))."""
    cfg = 4 + R(H) + 3*R(C)
    broker, will = cfg + 12, 1 + R(WT) + R(WP)
    tls = broker + will
    commit = -(-(tls + 71) // 32) * 32
    top = {"broker": (0, broker), "will": (broker, will), "tls": (tls, 71), "commit": (commit, 7)}
    bf = {"control": (0, 1), "port": (1, 1), "keepalive": (2, 1), "reserved": (3, 1), "host": (4, R(H)),
          "client_id": (4 + R(H), R(C)), "username": (4 + R(H) + R(C), R(C)),
          "password": (4 + R(H) + 2*R(C), R(C)), "status": (cfg, 12)}
    wf = {"control": (0, 1), "topic": (1, R(WT)), "payload": (1 + R(WT), R(WP))}
    return commit + 7, top, (broker, bf), (will, wf)

def fb(T, C, rsv_timer=0, align=0x40):
    """Function Block window: T Timer records then C Counter records (8 registers each); the Counter
    start is aligned to `align` after the Timer span. Flash: 8 B per record (legacy image: Timer 6 B)."""
    span = T * 8
    off = -(-(span + rsv_timer) // align) * align
    return {"span": span, "counter_off": off, "regs": off + C * 8,
            "flash": 8 * (T + C), "flash_v1": 6 * T + 8 * C}


def pulse(P, window=256):
    """PULSE: P blocks of 16 registers at 0x1200; the documented window stays 256 registers (blocks <= 8 fit
    in the lower half, the rest reads 0 / refuses writes). Flash: 32 B per block; Rule record EXT = 4 B + that."""
    return {"regs": P * 16, "window": window, "flash": 32 * P, "ext": 4 + 32 * P}


def wifi(ssid_chars, pass_chars, aps=8):
    """WIFI: one block. Configuration = control (1) + SSID + password + IP/subnet/gateway/DNS (8) registers, two
    characters per register (rounded up). Window = configuration + 7 status registers, then the command area
    (16 registers, command first), then the scan table (aps x 22). Flash image = 2 bytes per configuration
    register. Host strings need two characters per register plus the NUL."""
    sr = -(-ssid_chars // 2)
    pr = -(-pass_chars // 2)
    cfg = 1 + sr + pr + 8
    cmd = cfg + 7
    table = cmd + 16
    return {"ssid_regs": sr, "pass_regs": pr, "cfg": cfg, "stride": cfg, "cmd": cmd, "table": table,
            "regs": table + aps * 22, "flash": 2 * cfg, "ssid_buf": 2 * sr + 1, "pass_buf": 2 * pr + 1}


def rule(N):
    """RULE and RULE_XFER: 16 registers per rule. Active table = N * 16 registers; Rule Transfer = 0x10 control
    registers (0x9000..0x900F on wifi-io) followed by the Staging table of N * 16 registers."""
    return {"active_regs": 16 * N, "xfer_stride": 0x10 + 16 * N, "staging_off": 0x10, "staging_regs": 16 * N}

# Block order and ALIGN of the chain (SPLC_BLOCK_MAPPING). Kept here as plain data, independent of the C macros.
CHAIN_ORDER = (("RULE", 0x100), ("TIMER", 0x100), ("COUNTER", 0x40), ("MB_READ", 0x100), ("MB_WRITE", 0x100),
               ("PULSE", 0x100), ("WIFI", 0x100), ("PORT_TABLE", 0x100), ("ZIGBEE", 0x100), ("PUB_HTTP", 0x100),
               ("SUB", 0x100), ("BROKER_CLUSTER", 0x100), ("HEADERS", 0x100), ("TCP_CLIENT", 0x100), ("RULE_XFER", 0x100))


def chain(start, counts, strides, rsv=None):
    """Address chain: BASE = round the previous end up to ALIGN, END = BASE + COUNT * STRIDE + RSV.
    Returns {name: base}. `rsv` maps a block name to its reserve (default 0). The 0x0800..0x0AFF window
    and 0xA000 are not handled here: a board without RSV simply declares a start after them (>= 0x0B00)."""
    rsv, cur, out = rsv or {}, start, {}
    for name, al in CHAIN_ORDER:
        out[name] = -(-cur // al) * al
        cur = out[name] + counts[name] * strides[name] + rsv.get(name, 0)
    out["_end"] = cur
    return out