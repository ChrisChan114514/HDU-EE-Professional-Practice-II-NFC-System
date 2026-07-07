"""
PNG → ICO 转换脚本
将 icon.png 转换为多尺寸 .ico 文件供 C# WinForms 应用使用
"""
from PIL import Image
import os

def png_to_ico(png_path: str, ico_path: str):
    img = Image.open(png_path)
    # 保存为包含多尺寸的 .ico 文件
    # Windows 常用图标尺寸
    sizes = [(256, 256), (128, 128), (64, 64), (48, 48), (32, 32), (16, 16)]
    img.save(ico_path, format='ICO', sizes=sizes)
    print(f"OK: {png_path} → {ico_path}")

if __name__ == "__main__":
    base = os.path.dirname(os.path.abspath(__file__))
    png_path = os.path.join(base, "..", "icon.png")
    ico_path = os.path.join(base, "..", "icon.ico")
    png_to_ico(png_path, ico_path)
