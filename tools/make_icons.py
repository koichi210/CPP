# CPP のアイコンのなかったツールのアイコンを作る。 使い方: py -3 make_icons.py <出力フォルダ> [名前…]
# <名前>.ico(9つの大きさ入り)と、確認用の <名前>.png(256x256)ができる。
# DivisionCoupling の絵は、CS_Wpf の同名ツールでも使っている。
import math
import sys
from PIL import Image, ImageDraw, ImageFilter, ImageFont

S = 1024  # 大きく描いて縮める(輪郭がなめらかになる)
SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256]
WHITE = (255, 255, 255, 255)


def tile(top, bottom):
    """上から下へ色が変わる、角の丸い土台"""
    strip = Image.new("RGBA", (1, S))
    for y in range(S):
        t = y / (S - 1)
        strip.putpixel((0, y), tuple(int(top[i] + (bottom[i] - top[i]) * t) for i in range(3)) + (255,))
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle((24, 24, S - 24, S - 24), radius=210, fill=255)
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    img.paste(strip.resize((S, S)), (0, 0), mask)
    return img


def layer(img, draw_fn, shadow=True):
    """絵を1枚重ねる。shadow なら、下にやわらかい影をつける"""
    top = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    draw_fn(ImageDraw.Draw(top))
    if shadow:
        dark = Image.new("RGBA", (S, S), (0, 0, 0, 0))
        dark.paste((0, 0, 0, 90), (0, 16), top.split()[3])
        img.alpha_composite(dark.filter(ImageFilter.GaussianBlur(16)))
    img.alpha_composite(top)


def line(d, points, width, fill):
    """端と角を丸くした太い線"""
    d.line(points, fill=fill, width=width, joint="curve")
    for x, y in points:
        d.ellipse((x - width / 2, y - width / 2, x + width / 2, y + width / 2), fill=fill)


def polar(cx, cy, r, degree):
    a = math.radians(degree)
    return cx + r * math.cos(a), cy + r * math.sin(a)


def picture(d, box, sky, hill, sun):
    """山と太陽の「写真」(白いふちつき)"""
    x1, y1, x2, y2 = box
    w, h = x2 - x1, y2 - y1
    d.rounded_rectangle(box, radius=int(w * .09), fill=WHITE)
    m = w * .07
    d.rounded_rectangle((x1 + m, y1 + m, x2 - m, y2 - m), radius=int(w * .05), fill=sky)
    r = w * .085
    d.ellipse((x1 + w * .68 - r, y1 + h * .32 - r, x1 + w * .68 + r, y1 + h * .32 + r), fill=sun)
    base = y2 - m
    d.polygon([(x1 + m, base), (x1 + m, y1 + h * .72), (x1 + w * .36, y1 + h * .40), (x1 + w * .60, y1 + h * .70),
               (x1 + w * .72, y1 + h * .58), (x2 - m, y1 + h * .78), (x2 - m, base)], fill=hill)


def magic_circle(d, cx, cy, r, color, width):
    """二重の円に、三角を2つ重ねた星"""
    d.ellipse((cx - r, cy - r, cx + r, cy + r), outline=color, width=width)
    q = r * .80
    d.ellipse((cx - q, cy - q, cx + q, cy + q), outline=color, width=max(1, width // 2))
    for start in (-90, 90):
        p = [polar(cx, cy, q * .97, start + i * 120) for i in range(3)]
        line(d, p + [p[0]], int(width * .8), color)


def save(name, img, folder):
    img.resize((256, 256), Image.LANCZOS).save("%s/%s.ico" % (folder, name), format="ICO", sizes=[(s, s) for s in SIZES])


def run(icons):
    out = sys.argv[1]
    for name in sys.argv[2:] or icons:
        img = icons[name]()
        save(name, img, out)
        img.resize((256, 256), Image.LANCZOS).save("%s/%s.png" % (out, name))


INK = (40, 46, 70, 255)
GRAY = (200, 208, 224, 255)
RED, ORANGE, YELLOW = (232, 74, 74, 255), (250, 150, 50, 255), (255, 210, 80, 255)
GREEN, BLUE, PURPLE = (50, 180, 110, 255), (60, 120, 230, 255), (150, 90, 220, 255)


def art(top, bottom, *layers):
    """土台の色と、下から順に重ねる絵"""
    def make():
        img = tile(top, bottom)
        for fn in layers:
            layer(img, fn)
        return img
    return make


def text(d, x, y, s, size, fill, font="consolab.ttf"):
    """(x, y) を中心にした文字"""
    d.text((x, y), s, font=ImageFont.truetype(font, size), fill=fill, anchor="mm")


def box(d, x1, y1, x2, y2, fill, r=30, outline=None, width=0):
    d.rounded_rectangle((x1, y1, x2, y2), radius=r, fill=fill, outline=outline, width=width)


def window(d, x1, y1, x2, y2, bar=BLUE):
    """題名の帯がついた窓"""
    box(d, x1, y1, x2, y2, WHITE, 44)
    box(d, x1, y1, x2, y1 + 120, bar, 44)
    d.rectangle((x1, y1 + 70, x2, y1 + 120), fill=bar)
    for i in range(3):
        d.ellipse((x2 - 60 - i * 58, y1 + 42, x2 - 24 - i * 58, y1 + 78), fill=WHITE)


def paper(d, x1, y1, x2, y2, rows=0, color=GRAY):
    """文字の行が並んだ紙"""
    box(d, x1, y1, x2, y2, WHITE, 44)
    for i in range(rows):
        y = y1 + (y2 - y1) * (i + 1) / (rows + 1)
        box(d, x1 + 60, y - 18, x2 - (60 if i % 2 == 0 else 150), y + 18, color, 18)


def arrow(d, x1, y1, x2, y2, fill, width=60, head=110):
    """まっすぐな矢印"""
    a = math.degrees(math.atan2(y2 - y1, x2 - x1))
    line(d, [(x1, y1), polar(x2, y2, head, a + 180)], width, fill)
    d.polygon([(x2, y2), polar(x2, y2, head * 1.5, a + 150), polar(x2, y2, head * 1.5, a + 210)], fill=fill)


def gear(d, cx, cy, r, fill, hole):
    for i in range(8):
        line(d, [(cx, cy), polar(cx, cy, r, i * 45)], int(r * .36), fill)
    d.ellipse((cx - r * .78, cy - r * .78, cx + r * .78, cy + r * .78), fill=fill)
    d.ellipse((cx - r * .34, cy - r * .34, cx + r * .34, cy + r * .34), fill=hole)


def cells(d, x, y, w, h, gap, colors):
    """横一列のます目"""
    for i, c in enumerate(colors):
        box(d, x + i * (w + gap), y, x + i * (w + gap) + w, y + h, c, 22)


def tab_control(d):
    box(d, 130, 200, 380, 400, WHITE, 40)
    box(d, 400, 230, 630, 400, (190, 215, 250, 255), 40)
    box(d, 650, 230, 880, 400, (150, 190, 240, 255), 40)
    box(d, 130, 320, 894, 840, WHITE, 40)
    for i, w in enumerate((800, 640, 720)):
        box(d, 210, 430 + i * 120, w, 480 + i * 120, GRAY, 24)


def variable_argument(d):
    text(d, 512, 400, "f(…)", 330, WHITE)
    cells(d, 160, 640, 200, 170, 52, [YELLOW, (255, 160, 120, 255), (150, 230, 170, 255)])


def binary(d):
    box(d, 130, 120, 894, 904, WHITE, 60)
    for i, s in enumerate(("0110", "1011", "0010")):
        text(d, 512, 270 + i * 240, s, 270, (GREEN, INK, BLUE)[i])


def clipboard(d):
    box(d, 190, 170, 834, 914, (190, 120, 60, 255), 60)
    paper(d, 250, 260, 774, 860, 4)
    box(d, 370, 110, 654, 270, GRAY, 50)


def modules(d):
    for x, y, c in ((330, 120, YELLOW), (130, 500, (120, 200, 250, 255)), (530, 500, (150, 230, 170, 255))):
        box(d, x, y, x + 364, y + 344, c, 50)
        text(d, x + 182, y + 172, "DLL", 170, INK)


def token(d):
    d.ellipse((130, 130, 894, 894), fill=YELLOW)
    d.ellipse((200, 200, 824, 824), outline=ORANGE, width=36)
    d.ellipse((420, 330, 604, 514), fill=INK)
    d.polygon([(480, 450), (544, 450), (600, 710), (424, 710)], fill=INK)


def compare(d):
    paper(d, 100, 130, 500, 720, 4)
    paper(d, 524, 130, 924, 720, 4)


def magnifier(d):
    line(d, [(640, 760), (800, 900)], 90, ORANGE)
    d.ellipse((350, 450, 700, 800), fill=(200, 236, 255, 255), outline=INK, width=50)


def json(d):
    text(d, 512, 480, "{ }", 520, WHITE)
    for i, c in enumerate((RED, YELLOW, GREEN)):
        d.ellipse((332 + i * 140, 690, 412 + i * 140, 770), fill=c)


def threads(d):
    for i, c in enumerate((YELLOW, (130, 220, 250, 255), (160, 240, 170, 255))):
        x = 250 + i * 262
        pts = [(x + 70 * math.sin(k / 6), 150 + k * 18) for k in range(34)]
        line(d, pts, 54, c)
        d.polygon([(pts[-1][0] - 90, 750), (pts[-1][0] + 90, 750), (pts[-1][0], 890)], fill=c)


def power(d):
    d.arc((190, 210, 834, 854), 300, 240, fill=WHITE, width=96)
    line(d, [(512, 150), (512, 500)], 96, WHITE)


def pointer(d):
    box(d, 130, 180, 480, 400, YELLOW, 40)
    text(d, 305, 285, "*p", 190, INK)
    box(d, 544, 620, 894, 840, WHITE, 40)
    text(d, 719, 728, "42", 190, BLUE)
    line(d, [(305, 440), (305, 730)], 50, WHITE)
    arrow(d, 305, 730, 530, 730, WHITE, 50, 90)


def progress(rows):
    def draw(d):
        for i, (w, c) in enumerate(rows):
            y = 512 + (i - (len(rows) - 1) / 2) * 230 - 85
            box(d, 110, y, 914, y + 170, WHITE, 85)
            box(d, 136, y + 26, w, y + 144, c, 59)
    return draw


def plus_minus(d):
    text(d, 320, 340, "+", 560, WHITE)
    text(d, 704, 690, "−", 560, YELLOW, "arialbd.ttf")
    line(d, [(740, 200), (284, 824)], 40, WHITE)


def split_path(d):
    box(d, 120, 200, 420, 400, YELLOW, 40)
    box(d, 120, 260, 904, 560, YELLOW, 40)
    text(d, 512, 420, "C:\\a\\b", 180, INK)
    cells(d, 120, 660, 236, 180, 38, [(130, 220, 250, 255), (160, 240, 170, 255), (255, 170, 140, 255)])


def containers(d):
    for i, c in enumerate((RED, YELLOW, GREEN, BLUE)):
        x, y = 130 + i % 2 * 396, 130 + i // 2 * 396
        box(d, x, y, x + 368, y + 368, WHITE, 50)
        text(d, x + 184, y + 184, ("[ ]", "{ }", "< >", "( )")[i], 190, c)


def template(d):
    box(d, 130, 130, 894, 894, None, 60, WHITE, 36)
    box(d, 220, 220, 804, 380, (170, 200, 240, 255), 30)
    box(d, 220, 430, 480, 804, (170, 200, 240, 255), 30)
    box(d, 530, 430, 804, 804, YELLOW, 30)


def template_console(d):
    box(d, 110, 170, 914, 854, (28, 32, 44, 255), 60)
    box(d, 110, 170, 914, 280, GRAY, 50)
    line(d, [(230, 430), (380, 550), (230, 670)], 56, (120, 240, 150, 255))
    line(d, [(470, 680), (740, 680)], 56, WHITE)


def memcpy(d):
    cells(d, 110, 180, 180, 220, 28, [YELLOW, ORANGE, RED, PURPLE])
    cells(d, 110, 624, 180, 220, 28, [YELLOW, ORANGE, RED, PURPLE])
    for x in (200, 408, 616, 824):
        arrow(d, x, 430, x, 610, WHITE, 36, 70)


def memset(d):
    for i in range(3):
        cells(d, 110, 150 + i * 252, 180, 220, 28, [WHITE] * 4)
        for k in range(4):
            text(d, 200 + k * 208, 260 + i * 252, "0", 190, BLUE)


def macro(d):
    box(d, 100, 180, 924, 640, WHITE, 60)
    for r in range(2):
        cells(d, 160, 240 + r * 130, 100, 100, 50, [GRAY] * 5)
    box(d, 270, 510, 754, 590, GRAY, 24)


def play(d):
    d.ellipse((560, 540, 920, 900), fill=RED)
    d.polygon([(680, 630), (680, 810), (840, 720)], fill=WHITE)


def join(d):
    box(d, 90, 330, 420, 694, (150, 220, 250, 255), 40)
    box(d, 604, 330, 934, 694, YELLOW, 40)
    text(d, 255, 512, "01", 220, INK)
    text(d, 769, 512, "10", 220, INK)


def plus(d):
    d.ellipse((372, 372, 652, 652), fill=RED)
    line(d, [(512, 440), (512, 584)], 48, WHITE)
    line(d, [(440, 512), (584, 512)], 48, WHITE)


def printer(d):
    box(d, 270, 120, 754, 480, WHITE, 30)
    box(d, 120, 380, 904, 740, (70, 78, 100, 255), 60)
    d.ellipse((770, 450, 840, 520), fill=GREEN)
    paper(d, 270, 590, 754, 910, 2)


def menu(d):
    window(d, 110, 130, 914, 894)
    box(d, 160, 290, 560, 780, (225, 232, 245, 255), 30)
    box(d, 160, 400, 560, 520, BLUE, 0)
    for y, c in ((345, INK), (460, WHITE), (590, INK), (700, INK)):
        box(d, 210, y - 20, 480, y + 20, c, 20)


def nodes(d):
    for i, c in enumerate((YELLOW, (130, 220, 250, 255), (160, 240, 170, 255))):
        x, y = 100 + i * 290, 240 + i * 170
        box(d, x, y, x + 244, y + 200, c, 44)
        text(d, x + 122, y + 98, str(i + 1), 170, INK)
        if i < 2:
            line(d, [(x + 122, y + 220), (x + 122, y + 270)], 40, WHITE)
            arrow(d, x + 122, y + 270, x + 285, y + 270, WHITE, 40, 70)


def mapping(d):
    for i, c in enumerate((RED, YELLOW, GREEN)):
        y = 150 + i * 254
        d.ellipse((120, y, 330, y + 210), fill=c)
        text(d, 225, y + 102, "abc"[i], 170, INK)
        arrow(d, 370, y + 105, 610, y + 105, WHITE, 40, 80)
        box(d, 640, y, 904, y + 210, WHITE, 40)
        text(d, 772, y + 102, str(i + 1), 170, INK)


def name_space(d):
    text(d, 512, 500, "::", 760, WHITE)
    box(d, 130, 130, 894, 894, None, 120, YELLOW, 44)


def vector(d):
    cells(d, 100, 400, 190, 240, 26, [YELLOW, YELLOW, YELLOW])
    box(d, 748, 400, 930, 640, None, 26, WHITE, 28)
    arrow(d, 150, 780, 880, 780, WHITE, 50, 90)
    for i in range(3):
        text(d, 195 + i * 216, 520, str(i), 180, INK)


def shapes(d):
    d.ellipse((110, 130, 500, 520), fill=RED)
    d.rectangle((560, 160, 900, 500), fill=YELLOW)
    d.polygon([(512, 540), (780, 900), (244, 900)], fill=(120, 210, 250, 255))


def color_triangle():
    """頂点ごとに色を変えた三角形"""
    img = tile((70, 74, 96), (26, 28, 40))
    n = 256
    small = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    (x1, y1), (x2, y2), (x3, y3) = (128, 34), (26, 216), (230, 216)
    det = (y2 - y3) * (x1 - x3) + (x3 - x2) * (y1 - y3)
    for y in range(n):
        for x in range(n):
            a = ((y2 - y3) * (x - x3) + (x3 - x2) * (y - y3)) / det
            b = ((y3 - y1) * (x - x3) + (x1 - x3) * (y - y3)) / det
            c = 1 - a - b
            if min(a, b, c) >= 0:
                m = max(a, b, c)
                small.putpixel((x, y), (int(255 * a / m), int(255 * b / m), int(255 * c / m), 255))
    img.alpha_composite(small.resize((S, S), Image.LANCZOS))
    return img


def light_ball():
    """光と影のついた球"""
    img = tile((70, 74, 96), (26, 28, 40))
    ball = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(ball)
    for i in range(330, 0, -3):
        t = 1 - i / 330
        x, y = 512 - 120 * t, 540 - 130 * t
        d.ellipse((x - i, y - i, x + i, y + i), fill=(int(40 + 215 * t), int(80 + 170 * t), int(150 + 100 * t), 255))
    img.alpha_composite(ball)
    return img


def triangle(d):
    d.polygon([(512, 150), (900, 850), (124, 850)], fill=(120, 210, 250, 255))
    for x, y in ((512, 150), (900, 850), (124, 850)):
        d.ellipse((x - 50, y - 50, x + 50, y + 50), fill=YELLOW)


def cube(d):
    d.polygon([(512, 370), (720, 470), (512, 570), (304, 470)], fill=YELLOW)
    d.polygon([(304, 490), (500, 585), (500, 820), (304, 725)], fill=ORANGE)
    d.polygon([(720, 490), (524, 585), (524, 820), (720, 725)], fill=RED)


def sliders(d):
    for i, (x, c) in enumerate(((660, RED), (360, GREEN), (540, BLUE))):
        y = 270 + i * 242
        box(d, 130, y - 28, 894, y + 28, WHITE, 28)
        box(d, 130, y - 28, x, y + 28, c, 28)
        d.ellipse((x - 84, y - 84, x + 84, y + 84), fill=c, outline=WHITE, width=24)


def folder(d, x, y, w, h, back, front):
    """見出しのついたフォルダ"""
    box(d, x, y, x + w * .46, y + h * .4, back, 40)
    box(d, x, y + h * .14, x + w, y + h, back, 44)
    box(d, x, y + h * .30, x + w, y + h, front, 44)


def split_file(d):
    paper(d, 330, 90, 694, 470, 3)
    line(d, [(110, 540), (914, 540)], 30, RED)
    for i, c in enumerate((YELLOW, (130, 220, 250, 255), (160, 240, 170, 255))):
        x = 110 + i * 280
        box(d, x, 640, x + 244, 900, c, 40)
        text(d, x + 122, 770, str(i + 1), 190, INK)


ICONS = {
    "BackUp": art((90, 160, 230), (30, 80, 170),
                  lambda d: folder(d, 110, 130, 560, 450, (170, 182, 204, 255), (222, 230, 244, 255)),
                  lambda d: folder(d, 300, 350, 620, 540, (236, 160, 40, 255), YELLOW),
                  lambda d: arrow(d, 610, 480, 610, 800, GREEN, 90, 150)),
    "BinaryEdit": art((90, 100, 130), (40, 46, 70), binary),
    "Clipboard": art((130, 190, 230), (60, 110, 180), clipboard),
    "DivisionCoupling": art((120, 130, 190), (56, 60, 120), split_file),
    "EnumModule": art((120, 110, 200), (60, 50, 140), modules),
    "EnumToken": art((90, 150, 140), (30, 90, 90), token),
    "FileCompare": art((90, 170, 220), (30, 90, 160), compare, magnifier),
    "JsonIF": art((90, 96, 120), (36, 40, 58), json),
    "MultiThread": art((100, 90, 180), (50, 40, 120), threads),
    "PCHangUp": art((240, 100, 90), (180, 40, 50), power),
    "Pointer": art((110, 130, 220), (50, 60, 160), pointer),
    "ProgressBar_MultiThread": art((90, 130, 210), (40, 60, 140), progress(((820, GREEN), (560, YELLOW), (360, ORANGE)))),
    "ProgressBar_SingleThread": art((90, 130, 210), (40, 60, 140), progress(((640, GREEN),))),
    "SignedUnsigned": art((100, 180, 160), (30, 110, 100), plus_minus),
    "SplitPathOwn": art((110, 120, 180), (50, 56, 120), split_path),
    "StandardTemplateLibrarySample": art((100, 110, 150), (50, 56, 90), containers),
    "TabControl": art((90, 140, 220), (40, 70, 160), tab_control),
    "Template": art((90, 140, 210), (40, 80, 150), template),
    "TemplateConsole": art((130, 140, 160), (70, 76, 96), template_console),
    "VariableArgument": art((150, 110, 210), (80, 50, 150), variable_argument),
    "memcpy": art((90, 110, 160), (40, 50, 100), memcpy),
    "memset": art((90, 160, 200), (30, 90, 140), memset),
    "MacroTool": art((110, 180, 130), (40, 110, 80), macro, play),
    "JointMovie": art((150, 110, 200), (80, 50, 140), join, plus),
    "SendSpoolFile": art((130, 190, 220), (60, 110, 160), printer),
    "Menu": art((120, 170, 230), (50, 90, 180), menu),
    "list": art((100, 110, 180), (50, 54, 120), nodes),
    "map": art((90, 150, 170), (30, 90, 120), mapping),
    "namespace": art((130, 100, 190), (70, 46, 130), name_space),
    "vector": art((90, 130, 190), (36, 66, 130), vector),
    "2DShape": art((80, 90, 130), (36, 40, 70), shapes),
    "2DShapeColorspace": color_triangle,
    "2DShapeLightShade": light_ball,
    "2DShapeTriangle": art((80, 90, 130), (36, 40, 70), triangle),
    "CreateWindow": art((110, 160, 210), (50, 90, 150), lambda d: window(d, 110, 150, 914, 874), cube),
    "ImGuiSlider": art((80, 90, 130), (36, 40, 70), sliders),
}

if __name__ == "__main__":
    run(ICONS)
