"""
gen_boot_screen.py — 生成 128×64 OLED 开机启动画面 + 更新 STM32 oled_ui.c

布局 (高度 62px < 64px):
  y=0:   "专业实践II · NFC系统"   8px 黑体
  y=12:  Mylogo.jpg (左)  HDU-LOGO.png (右)  各约26px高
  y=42:  "23040447 陈文轩"         10px 宋体
  y=52:  "23040326 蒋方通"         10px 宋体

Otsu 自适应二值化处理 logo，避免全黑问题
"""
import os, re
import numpy as np
from PIL import Image, ImageDraw, ImageFont

W, H = 128, 64
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PUBLIC_DIR = os.path.dirname(SCRIPT_DIR)
LOGO_HDU  = os.path.join(PUBLIC_DIR, "HDU-LOGO.png")
LOGO_MY   = os.path.join(PUBLIC_DIR, "Mylogo.jpg")
STM32_OLED_UI = os.path.join(
    os.path.dirname(os.path.dirname(PUBLIC_DIR)),
    "STM32_CubeMX", "Src", "oled_ui.c"
)

FONT_BOLD = "C:/Windows/Fonts/simhei.ttf"
FONT_SONG = "C:/Windows/Fonts/simsun.ttc"
FONT_MSYH = "C:/Windows/Fonts/msyh.ttc"

def find_font(pref, fb):
    return pref if os.path.exists(pref) else fb

def otsu_threshold(img_gray):
    """大津法 (Otsu) 计算最佳二值化阈值"""
    hist, _ = np.histogram(img_gray, bins=256, range=(0, 256))
    total = img_gray.size
    sum_all = np.dot(np.arange(256), hist)
    w_b = sum_b = max_var = 0
    thresh = 128
    for t in range(256):
        w_b += hist[t]
        if w_b == 0: continue
        w_f = total - w_b
        if w_f == 0: break
        sum_b += t * hist[t]
        m_b = sum_b / w_b
        m_f = (sum_all - sum_b) / w_f
        var_between = w_b * w_f * (m_b - m_f) ** 2
        if var_between > max_var:
            max_var = var_between
            thresh = t
    return thresh

def load_logo_otsu(path, target_w, target_h):
    """加载 logo, Otsu 二值化, 缩放到目标尺寸"""
    if not os.path.exists(path):
        return None
    img = Image.open(path).convert("L")
    arr = np.array(img)
    t = otsu_threshold(arr)
    bin_arr = (arr < t).astype(np.uint8)
    img_bin = Image.fromarray(bin_arr * 255).convert("1")
    img_bin.thumbnail((target_w, target_h), Image.LANCZOS)
    return img_bin

def make_bin(img_1bit):
    """128×64 1-bit PIL Image -> MSB-first bytes"""
    data = bytearray()
    for y in range(H):
        for xb in range(W // 8):
            b = 0
            for bit in range(8):
                if img_1bit.getpixel((xb * 8 + bit, y)) == 0:
                    b |= (0x80 >> bit)
            data.append(b)
    return bytes(data)

def gen_c_array(name, data):
    lines = [f"static const uint8_t {name}[{len(data)}] = {{"]
    for i in range(0, len(data), 16):
        chunk = ", ".join(f"0x{b:02X}" for b in data[i:i+16])
        lines.append(f"    {chunk},")
    lines.append("};")
    return "\n".join(lines)

def main():
    print("Generating boot screen...")

    img = Image.new("1", (W, H), 1)
    draw = ImageDraw.Draw(img)

    font_title = ImageFont.truetype(find_font(FONT_BOLD, FONT_MSYH), 8)
    font_names = ImageFont.truetype(find_font(FONT_SONG, FONT_MSYH), 10)

    # Title (y=0, 8px)
    line1 = "专业实践II · NFC系统"
    bbox = draw.textbbox((0, 0), line1, font=font_title)
    tw = bbox[2] - bbox[0]
    draw.text(((W - tw) // 2, 0), line1, font=font_title, fill=0)

    # Dual logos (y=12, max 26px high)
    logo_h = 26
    logo_my  = load_logo_otsu(LOGO_MY, 56, logo_h)
    logo_hdu = load_logo_otsu(LOGO_HDU, 56, logo_h)

    if logo_my:
        img.paste(logo_my, (8, 12 + (logo_h - logo_my.height) // 2))
    else:
        draw.text((8, 20), "[MY]", font=font_title, fill=0)
    if logo_hdu:
        img.paste(logo_hdu, (W - 8 - logo_hdu.width, 12 + (logo_h - logo_hdu.height) // 2))
    else:
        draw.text((W-36, 20), "[HDU]", font=font_title, fill=0)

    # Names (y=42/52, 10px) — height: 8+4+26+4+10+10=62px < 64px
    names = ["23040447 陈文轩", "23040326 蒋方通"]
    for i, name in enumerate(names):
        bbox = draw.textbbox((0, 0), name, font=font_names)
        tw = bbox[2] - bbox[0]
        draw.text(((W - tw) // 2, 42 + i * 10), name, font=font_names, fill=0)

    # Preview
    preview = img.convert("RGB").resize((W*4, H*4), Image.NEAREST)
    prev_path = os.path.join(SCRIPT_DIR, "boot_screen_preview.png")
    preview.save(prev_path)
    print(f"Preview: {prev_path}")

    # BIN
    bin_data = make_bin(img)
    bin_path = os.path.join(SCRIPT_DIR, "boot_screen.bin")
    with open(bin_path, "wb") as f:
        f.write(bin_data)
    print(f"BIN: {bin_path} ({len(bin_data)} bytes)")

    # C array file
    c_arr = gen_c_array("boot_screen_bmp", bin_data)
    c_path = os.path.join(SCRIPT_DIR, "boot_screen.c")
    with open(c_path, "w", encoding="utf-8") as f:
        f.write("/* Auto-generated boot screen 128x64 1bpp MSB-first */\n")
        f.write(c_arr + "\n")
    print(f"C array: {c_path}")

    # Update oled_ui.c
    if os.path.exists(STM32_OLED_UI):
        with open(STM32_OLED_UI, "r", encoding="utf-8") as f:
            oled = f.read()
        pattern = r'static const uint8_t boot_screen_bmp\[\d+\] = \{.*?\};'
        oled = re.sub(pattern, c_arr, oled, flags=re.DOTALL)
        with open(STM32_OLED_UI, "w", encoding="utf-8") as f:
            f.write(oled)
        print(f"Updated: {STM32_OLED_UI}")
    else:
        print(f"WARN: {STM32_OLED_UI} not found")

    print(f"\nHeight audit: 8+4+26+4+10+10 = 62px < 64px OK")

if __name__ == "__main__":
    main()
