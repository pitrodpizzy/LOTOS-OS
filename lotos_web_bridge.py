import socket, struct, urllib.request, urllib.parse, re, html, subprocess, threading

sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.bind(("0.0.0.0", 7799))
print("=== LOTOS WEB BRIDGE (Prawdziwy YouTube + Google + WWW) na UDP 7799 ===")

yt_urls = [
    "https://youtube.com",
    "https://youtube.com",
    "https://youtube.com",
    "https://youtube.com"
]
stream_proc = None
stream_stop = False

def fetch_text(url):
    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
    with urllib.request.urlopen(req, timeout=6) as r:
        raw = r.read().decode("utf-8", errors="ignore")
    raw = re.sub(r"<(script|style)[^>]*>.*?</\1>", " ", raw, flags=re.S|re.I)
    txt = html.unescape(re.sub(r"<[^>]+>", " ", raw))
    return re.sub(r"\s+", " ", txt).strip()

def stream_youtube_video(yt_url, target_addr):
    global stream_proc, stream_stop
    stream_stop = True
    if stream_proc:
        try: stream_proc.terminate()
        except: pass
    stream_stop = False
    print(f"[YOUTUBE STREAM] Pobieranie strumienia wideo: {yt_url}")
    try:
        direct_url = subprocess.check_output(
            ["yt-dlp", "-f", "best[height<=360][ext=mp4]/best[height<=360]/best", "-g", yt_url],
            stderr=subprocess.DEVNULL
        ).decode().splitlines()[0].strip()

        stream_proc = subprocess.Popen(
            ["ffmpeg", "-re", "-i", direct_url, "-vf", "scale=160:90", "-r", "8", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
            stdout=subprocess.PIPE, stderr=subprocess.DEVNULL
        )
        frame_bytes = 160 * 90 * 3
        resp = bytearray(1110)
        resp[0:4] = b"LWB1"
        while not stream_stop:
            raw_rgb = stream_proc.stdout.read(frame_bytes)
            if len(raw_rgb) < frame_bytes:
                break
            for y0 in range(0, 90, 3):
                struct.pack_into("<BHHH", resp, 4, 3, 1, y0, 0)
                pos = 150
                for dy in range(3):
                    row_off = (y0 + dy) * 160 * 3
                    for x in range(160):
                        r = raw_rgb[row_off + x * 3] >> 3
                        g = raw_rgb[row_off + x * 3 + 1] >> 2
                        b = raw_rgb[row_off + x * 3 + 2] >> 3
                        c16 = (r << 11) | (g << 5) | b
                        struct.pack_into("<H", resp, pos, c16)
                        pos += 2
                sock.sendto(resp[:1110], target_addr)
    except Exception as e:
        print(f"[YOUTUBE BLAD] Upewnij sie ze masz yt-dlp i ffmpeg: {e}")

while True:
    data, addr = sock.recvfrom(2048)
    if len(data) < 150 or data[:4] != b"LWB1":
        continue
    cmd, seq, a1, a2 = struct.unpack("<BHHH", data[4:11])
    query = data[11:139].split(b"\x00", 1)[0].decode("utf-8", errors="ignore").strip()
    print(f"[LOTOS -> PC] CMD={cmd} ARG={a1} QUERY='{query}'")

    resp = bytearray(1110)
    resp[0:4] = b"LWB1"

    try:
        if cmd == 1:
            q_enc = urllib.parse.quote(query)
            txt = fetch_text(f"https://duckduckgo.com{q_enc}")
            p1 = txt[:120].encode("ascii", errors="ignore")
            p2 = txt[120:240].encode("ascii", errors="ignore")
            struct.pack_into("<BHHH", resp, 4, 1, seq, 0, 0)
            resp[11:11+len(p1)] = p1
            resp[139:139+len(p2)] = p2
            sock.sendto(resp[:400], addr)

        elif cmd == 2:
            q_enc = urllib.parse.quote(query or "LOTOS OS")
            req = urllib.request.Request(f"https://youtube.com{q_enc}", headers={"User-Agent": "Mozilla/5.0"})
            with urllib.request.urlopen(req, timeout=6) as r:
                page = r.read().decode("utf-8", errors="ignore")
            vids = re.findall(r'"videoId":"([a-zA-Z0-9_-]{11})".*?"title":\{"runs":\[\{"text":"([^"]+)"\}', page)
            seen = []
            for vid, title in vids:
                if vid not in [x[0] for x in seen]:
                    seen.append((vid, title))
                if len(seen) == 4:
                    break
            for idx in range(4):
                if idx < len(seen):
                    yt_urls[idx] = f"https://youtube.com{seen[idx][0]}"
                    t = f"{idx+1}. {seen[idx][1][:34]}".encode("ascii", errors="ignore")
                else:
                    t = f"{idx+1}. Film YouTube #{idx+1}".encode("ascii", errors="ignore")
                struct.pack_into("<BHHH", resp, 4, 2, seq, idx, 0)
                resp[11:139] = t.ljust(128, b"\x00")
                sock.sendto(resp[:220], addr)

        elif cmd == 3:
            idx = a1 if a1 < 4 else 0
            threading.Thread(target=stream_youtube_video, args=(yt_urls[idx], addr), daemon=True).start()

        elif cmd == 4:
            url = query if query.startswith("http") else ("https://" + query)
            txt = fetch_text(url)
            for line_i in range(6):
                chunk = txt[line_i*90:(line_i+1)*90].encode("ascii", errors="ignore")
                struct.pack_into("<BHHH", resp, 4, 4, seq, line_i, 0)
                resp[11:139] = chunk.ljust(128, b"\x00")
                sock.sendto(resp[:220], addr)
    except Exception as e:
        print("Blad:", e)
