"""Made-up pages with the marks of the web of Postoj, for the simulator: python3 tools/simulator/web.py <folder>"""
import datetime
import os
import re
import sys

from PIL import Image, ImageDraw

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
now = datetime.datetime.now(datetime.timezone.utc).replace(microsecond=0)
WWW, KRES = "https://www.postoj.sk/", "https://svetkrestanstva.postoj.sk/"
TITLES = [
    ("Vymyslený rozhovor", "Ľudia v malom meste opravili starý mlyn a teraz doň chodia celé rodiny"),
    ("", "Krátka správa bez nadtitulku"),
    ("Príbeh z vymyslenej dediny pod Tatrami", "Učiteľ kúpil škole ďalekohľad. Žiaci odvtedy v noci nespia, počítajú hviezdy a píšu o nich básne do školského časopisu, ktorý má už tisíc čitateľov"),
    ("Komentár", "Prečo sa oplatí čítať pomaly"),
    ("Recept", "Čučoriedkový koláč s ďatelinovým medom"),
]


def save(url, data):
    with open(os.path.join(out, re.sub("[^0-9a-zA-Z]", "_", url)), "wb") as f:
        f.write(data if isinstance(data, bytes) else data.encode())


def picture(url, w, h, shade):
    im = Image.new("L", (w, h), 235)
    d = ImageDraw.Draw(im)
    for x in range(w):
        d.line([(x, 0), (x, h // 2)], fill=150 + x * 100 // w)
    d.polygon([(0, h), (w // 3, h // 4), (w * 2 // 3, h)], fill=shade)
    d.polygon([(w // 3, h), (w * 3 // 4, h // 3), (w, h)], fill=shade // 2)
    path = os.path.join(out, re.sub("[^0-9a-zA-Z]", "_", url))
    im.convert("RGB").save(path, "JPEG", progressive=True)


def item(i):
    return 300000 + i, *TITLES[i % len(TITLES)], now - datetime.timedelta(hours=7 * i)


def article(i, host=WWW):
    n, kicker, title, when = item(i)
    sentence = "Toto je vymyslený text na skúšku čítačky, v ktorom sú ľahké aj ťažké slová ako kôň, ďateľ a žltý vŕšok. "
    body = f"<p><strong>Tučný začiatok vymysleného článku.</strong> {sentence * 2}</p>"
    body += f'<figure class="image"><img src="https://cdn.postoj.sk/ckfinder/files/foto{i}.jpg"></figure><p class="image-description">Vymyslené hory. Foto: N. N.</p>'
    for k in range(6):
        body += f'<h3 class="otazka">Otázka číslo {k + 1}: prečo je to tak?</h3><p>{sentence * 3}</p><p>Potom <i>kurzíva</i> a <strong>tučné</strong>, &bdquo;úvodzovky&ldquo; a&nbsp;koniec. {sentence}</p>'
    body += f"<blockquote><p>{sentence}</p></blockquote><ul><li>Prvý bod</li><li>Druhý bod, {sentence}</li></ul>"
    body += '<iframe src="https://www.youtube.com/embed/x"></iframe><p>Posledný odsek.</p>'
    locked = "<p>Podporte nás</p>" if i == 3 else ""
    save(f"{host}{n}/x", f"""<script type="application/ld+json">{{"headline": "{title}", "datePublished": "{when.isoformat()}", "author": [{{"name": "Ján Vymyslený"}}]}}</script>
<h1><span>{kicker}</span> {title}</h1><div class="article-detail--caption--perex">Krátky perex, ktorý hovorí, o čom článok bude.</div>
<div class="article-detail-content">{body}<div id="cr0wdfundingToolbox-locked">{locked}</div></div><div class="article-detail-footer"></div>""")
    picture(f"https://cdn.postoj.sk/ckfinder/files/foto{i}.jpg", 1000, 666, 90)


def rss(host, numbers):
    s = "<rss><channel>"
    for i in numbers:
        n, kicker, title, when = item(i)
        full = f"{kicker} / {title}" if kicker else title
        s += f"<item><title>{full}</title><link>{host}{n}/x</link><dc:creator><![CDATA[Ján Vymyslený]]></dc:creator><pubDate>{when.strftime('%a, %d %b %Y %H:%M:%S +0000')}</pubDate>"
        s += f'<enclosure url="https://cdn.postoj.sk/{n}/foto.jpg" /></item>'
    return s + "</channel></rss>"


def section(numbers):
    s = '<div id="content-body">'
    for i in numbers:
        n, kicker, title, _ = item(i)
        span = f"<span>{kicker}</span>" if kicker else ""
        s += f'<article class="listing-article "><a href="{WWW}{n}/x" class="listing-article--cover"><img src="https://cdn.postoj.sk/{n}/conversions/list.webp"></a>'
        s += f'<h3 class="article-title"><a href="{WWW}{n}/x">{span} {title}</a></h3><span itemprop="name">Ján Vymyslený</span></article>'
    return s + "</div>"


for i in range(40):
    article(i)
    if i != 4:  # one picture is missing
        picture(f"https://cdn.postoj.sk/{300000 + i}/conversions/list.webp", 360, 240, 40 + i * 37 % 150)
for i in (1, 6):
    article(i, KRES)
save(WWW + "rss", rss(WWW, [0, 2, 3, 4, 5, 7, 8, 9]))
save(KRES + "rss", rss(KRES, [1, 6]))
save(WWW + "politika", section(range(10, 22)))
save(WWW + "politika?page=2", section(range(20, 30)))
save(WWW + "komentare-nazory", section(range(22, 28)))
# the second picture is never delivered, at the fourth Wi-Fi is lost
save(WWW + "kultura", section(range(30, 36)))
save("https://cdn.postoj.sk/ckfinder/files/foto31.jpg", "!curl 23")
save("https://cdn.postoj.sk/ckfinder/files/foto33.jpg", "!down")
save(WWW + "rodina", "<html>Iný vzhľad</html>")
