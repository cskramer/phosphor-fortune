#!/usr/bin/env python3
"""Convert an amateur radio exam question pool (JSON) into a fortune file.

Works with the JSON files in https://github.com/russolsen/ham_radio_question_pool,
which transcribe the official NCVEC pools (public domain). Each question object has:
  id, question, answers (list of 4), correct (0-based index), correct_letter,
  refs, figure

Output: one fortune per question, separated by '%', with an '@pause' line between
the question and the answer so the display waits before revealing it.

Usage:
  python3 tools/hampool2fortune.py POOL.json [--title "Technician"] > fortunes/ham-technician
  python3 tools/hampool2fortune.py POOL.json --include-figures > ...

Questions that need a diagram (figure T-1, G7-1, ...) are skipped by default,
since the screen can't show the drawing.
"""
import argparse, json, sys, textwrap, unicodedata

ASCII = {'‘': "'", '’': "'", '“': '"', '”': '"',
         '–': '-', '—': '--', '…': '...', ' ': ' ',
         '°': ' deg', 'Ω': ' ohm', 'µ': 'u', 'μ': 'u',
         '×': 'x', '≤': '<=', '≥': '>=', '±': '+/-'}

def clean(t):
    t = ' '.join(str(t).split())
    for a, b in ASCII.items():
        t = t.replace(a, b)
    t = unicodedata.normalize('NFKD', t).encode('ascii', 'ignore').decode()
    return t

def find_questions(node):
    """Yield question dicts wherever they sit in the JSON structure."""
    if isinstance(node, dict):
        if 'question' in node and 'answers' in node:
            yield node
        else:
            for v in node.values():
                yield from find_questions(v)
    elif isinstance(node, list):
        for v in node:
            yield from find_questions(v)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('pool')
    ap.add_argument('--title', default='', help='prefix shown before the question id, e.g. Technician')
    ap.add_argument('--include-figures', action='store_true')
    a = ap.parse_args()

    with open(a.pool, encoding='utf-8') as f:
        data = json.load(f)

    out, skipped = [], 0
    for q in find_questions(data):
        answers = q.get('answers') or []
        if len(answers) < 2:
            continue
        if q.get('figure') and not a.include_figures:
            skipped += 1
            continue
        idx = q.get('correct')
        if not isinstance(idx, int) or not 0 <= idx < len(answers):
            letter = str(q.get('correct_letter', '')).strip().upper()
            idx = 'ABCDEFGH'.find(letter) if letter else -1
        if idx < 0:
            continue
        head = ' '.join(x for x in (a.title, clean(q.get('id', '')), clean(q.get('refs', ''))) if x)
        lines = []
        if head:
            lines.append(head)
            lines.append('')
        lines.append(textwrap.fill(clean(q['question']), 72))
        for i, ans in enumerate(answers):          # indented so the display keeps each on its own line
            lines.append('  %s. %s' % ('ABCDEFGH'[i], clean(ans)))
        lines.append('@pause')
        lines.append(textwrap.fill('Answer: %s. %s' % ('ABCDEFGH'[idx], clean(answers[idx])), 72))
        out.append('\n'.join(lines))

    sys.stdout.write('\n%\n'.join(out) + '\n')
    print('%d questions written, %d figure questions skipped' % (len(out), skipped), file=sys.stderr)

if __name__ == '__main__':
    main()
