# Gera src/dictionary.h a partir do HebrewStrong.xml (Open Scriptures).
# Fonte: https://github.com/openscriptures/HebrewLexicon (CC BY 4.0;
# texto de Strong, 1890, dominio publico). Uso: python3 tools/make_dictionary.py HebrewStrong.xml
import sys, xml.etree.ElementTree as ET
NS = {'n': 'http://openscriptures.github.com/morphhb/namespace'}
FINAL = {'\u05da':'\u05db','\u05dd':'\u05de','\u05df':'\u05e0','\u05e3':'\u05e4','\u05e5':'\u05e6'}
def cons(text): return ''.join(FINAL.get(c, c) for c in text if 0x05D0 <= ord(c) <= 0x05EA)
def txt(el): return ' '.join(''.join(el.itertext()).split()) if el is not None else ''
def esc(s): return s.replace('\\', '\\\\').replace('"', '\\"')
root = ET.parse(sys.argv[1]).getroot()
best = {}
for e in root.findall('n:entry', NS):
    w = e.find('n:w', NS)
    if w is None or not w.text: continue
    word = cons(w.text)
    if len(word) < 2: continue
    meaning = txt(e.find('n:meaning', NS)) or txt(e.find('n:usage', NS))
    if not meaning: continue
    if word not in best: best[word] = (w.get('xlit') or '', meaning[:90])
words = sorted(best)
with open('src/dictionary.h', 'w', encoding='utf-8') as f:
    f.write('/* Dicionario hebraico Strong (1890, dominio publico), edicao Open\n')
    f.write('   Scriptures Hebrew Lexicon, CC BY 4.0 - https://github.com/openscriptures/HebrewLexicon\n')
    f.write('   Forma consonantal normalizada -> transliteracao, significado (ingles). */\n')
    f.write('#define NDICT %d\n' % len(words))
    for name, idx in (('DICT_WORD', None), ('DICT_TRANS', 0), ('DICT_MEAN', 1)):
        f.write('static const char *%s[] = {\n' % name)
        for word in words:
            value = word if idx is None else best[word][idx]
            f.write('"%s",\n' % esc(value))
        f.write('};\n')
print(len(words), 'verbete(s)')
