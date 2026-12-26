#!/usr/bin/env python3
"""Baixa o texto hebraico completo da Tora do Sefaria e embute no app.
Fonte: Sefaria API v3, versao 'Miqra according to the Masorah' (CC-BY-SA).
Gera resources/torah/<livro>.txt e src/torah_embedded.h (texto no binario)."""
import html, json, re, urllib.request
from pathlib import Path

BOOKS = [
    ("Genesis", "genesis", "TORAH_GENESIS", "Bereshit (Genesis)"),
    ("Exodus", "exodus", "TORAH_EXODUS", "Shemot (Exodo)"),
    ("Leviticus", "leviticus", "TORAH_LEVITICUS", "Vayikra (Levitico)"),
    ("Numbers", "numbers", "TORAH_NUMBERS", "Bemidbar (Numeros)"),
    ("Deuteronomy", "deuteronomy", "TORAH_DEUTERONOMY", "Devarim (Deuteronomio)"),
]
ROOT = Path(__file__).resolve().parent.parent

def clean(s):
    s = re.sub(r"<[^>]+>", "", s)
    s = re.sub(r'\{[\u05e4\u05e1]\}', '', s)  # marcadores de paragrafo {pe}/{samekh}
    return re.sub(r"\s+", " ", html.unescape(s)).strip()

def c_literal(text):
    out = []
    for line in text.split("\n"):
        esc = line.replace("\\", "\\\\").replace('"', '\\"')
        out.append('    "%s\\n"' % esc)
    return "\n".join(out)

def main():
    header = ["/* Texto completo da Tora (hebraico), embutido no binario.",
              "   Fonte: Sefaria (https://www.sefaria.org), API v3,",
              "   versao Miqra according to the Masorah, licenca CC-BY-SA. */",
              "#ifndef TORAH_EMBEDDED_H", "#define TORAH_EMBEDDED_H", ""]
    for ref, slug, symbol, title in BOOKS:
        url = "https://www.sefaria.org/api/v3/texts/%s?version=hebrew" % ref
        req = urllib.request.Request(url, headers={"User-Agent": "codigo-da-biblia"})
        data = json.load(urllib.request.urlopen(req))
        version = data["versions"][0]
        chapters = version["text"]
        lines = [title, "Fonte: Sefaria - %s (%s)" % (version["versionTitle"], version["license"]), ""]
        verses = 0
        for ci, chapter in enumerate(chapters, 1):
            for vi, verse in enumerate(chapter, 1):
                if verse:
                    lines.append("%d:%d %s" % (ci, vi, clean(verse)))
                    verses += 1
            lines.append("")
        text = "\n".join(lines)
        (ROOT / "resources" / "torah" / (slug + ".txt")).write_text(text, encoding="utf-8")
        header.append("static const char %s[] =" % symbol)
        header.append(c_literal(text) + ";")
        header.append("")
        print(ref, "capitulos", len(chapters), "versiculos", verses, "bytes", len(text.encode()))
    header.append("#endif")
    (ROOT / "src" / "torah_embedded.h").write_text("\n".join(header) + "\n", encoding="utf-8")

if __name__ == "__main__":
    main()
