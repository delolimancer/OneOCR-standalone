"""Makes the self-test images (sdk/selftest/images): synthetic pages rendered with Pillow from text written for this
test (no dataset image, nothing from Microsoft). Run once on the build machine (Windows fonts); the images are
committed with the release and the expected results come from the Windows x64 build (package_release.py).

    python sdk/selftest/make_images.py
"""
import os

from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "images")
F = r"C:\Windows\Fonts"


def page(name, lines, font, size, w=1000, pad=40, gap=1.5, fmt="png", rotate=0, bg=255, fg=0):
    f = ImageFont.truetype(os.path.join(F, font), size)
    h = int(pad * 2 + len(lines) * size * gap)
    im = Image.new("RGB", (w, h), (bg, bg, bg))
    d = ImageDraw.Draw(im)
    for i, t in enumerate(lines):
        d.text((pad, pad + i * size * gap), t, font=f, fill=(fg, fg, fg))
    if rotate:
        im = im.rotate(rotate, expand=True, fillcolor=(bg, bg, bg))
    p = os.path.join(OUT, f"{name}.{fmt}")
    im.save(p, quality=92) if fmt == "jpg" else im.save(p)
    return p


def faint(name, lines, font, size, scale, blur, w=1500, h=410):
    """Small, blurred handwriting: the default mode misreads a few words, the best mode reads them."""
    im = Image.new("L", (w, h), 235)
    d = ImageDraw.Draw(im)
    f = ImageFont.truetype(os.path.join(F, font), size)
    for i, t in enumerate(lines):
        d.text((40, 30 + i * 90), t, font=f, fill=70)
    im = im.resize((int(w * scale), int(h * scale)), Image.BILINEAR).filter(ImageFilter.GaussianBlur(blur))
    im.resize((w, h), Image.BICUBIC).convert("RGB").save(os.path.join(OUT, f"{name}.png"))


def main():
    os.makedirs(OUT, exist_ok=True)
    page("en_paragraph", ["The quick brown fox jumps over the lazy dog.",
                          "OneOCR standalone self-test, page one of nine.",
                          "Invoice 2026-12-13: total 1,234.56 EUR (VAT 19%)",
                          "Contact: support@example.com, +1 (555) 010-2030"], "arial.ttf", 30)
    page("en_receipt_jpeg", ["ITEM              QTY    PRICE", "Coffee beans 1kg    2    18.90",
                             "Green tea           1     4.25", "Oat milk            3     2.10",
                             "TOTAL                    48.35"], "consola.ttf", 28, fmt="jpg")
    page("vi_accents", ["Tiếng Việt có dấu: Hà Nội, Đà Nẵng, Huế.",
                        "Người ta thường nói rằng học, học nữa, học mãi.",
                        "Phở bò tái chín giá ba mươi lăm nghìn đồng."], "times.ttf", 34)
    page("zh_simplified", ["光学字符识别引擎自检页面。", "今天天气很好，我们去公园散步。", "价格：一百二十八元"], "msyh.ttc", 36)
    page("ja_mixed", ["日本語の文字認識テストです。", "カタカナとひらがな、漢字を含みます。", "東京都千代田区一丁目二番地"],
         "YuGothM.ttc", 36)
    page("ko_hangul", ["한국어 문자 인식 테스트입니다.", "서울특별시 종로구 세종대로"], "malgun.ttf", 36)
    page("ru_cyrillic", ["Проверка распознавания текста.", "Москва, улица Тверская, дом 7."], "arial.ttf", 34)
    page("en_rotated90", ["This page is rotated by ninety degrees.", "The engine reports the page angle."],
         "arial.ttf", 32, rotate=90)
    page("en_small_line", ["Small single line 42"], "arial.ttf", 22, w=320, pad=16)
    Image.open(os.path.join(OUT, "en_small_line.png")).convert("RGB").save(os.path.join(OUT, "en_small_line.ppm"))
    page("en_inverted", ["White text on a dark background.", "Second line of light text."], "arial.ttf", 32,
         bg=30, fg=235)
    faint("en_faint_handwriting", ["The harbour office closes at half past seven in winter.",
                                   "Neighbours brought blankets and biscuits for everybody.",
                                   "Please return the borrowed ladder before Thursday morning.",
                                   "Fresh strawberries and cream are served in the garden."], "Inkfree.ttf", 40, 0.27, 0.7)
    print("\n".join(sorted(os.listdir(OUT))))


if __name__ == "__main__":
    main()
